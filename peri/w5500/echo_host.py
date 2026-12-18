#!/usr/bin/env python3
"""Partner on the host computer for peri/w5500/example_echo.c (data test over the W5500)

The RP2xxx with the W5500 is a TCP server. This script connects to it and chooses the mode:
  echo:   the RP2xxx sends packets, this script sends every byte back, the RP2xxx checks the echo
  mcu2pc: the RP2xxx only sends packets, this script checks them
  pc2mcu: this script only sends packets, the RP2xxx checks them and sends a status packet every second
The error and timeout counters of the RP2xxx are part of every packet header, this script prints them together
with the throughput (the RP2xxx also prints them on its USB console). The LED of the RP2xxx blinks while it
receives data from this script (echo, pc2mcu).

Usage: python3 echo_host.py 192.168.1.50 --port 5000 --mode echo [--duration 10]
Only the Python standard library is used.
"""
import argparse
import select
import socket
import struct
import sys
import time


MODES = {"echo": 0, "mcu2pc": 1, "pc2mcu": 2}
MODE_CMD = struct.Struct("<4sB3xI")     # magic "MODE", mode, padding, packet size (answer of the device)
MAGIC = b"ECHO"
HEADER = struct.Struct("<4sIIII")       # magic, sequence number, packet size, errors, timeouts (see example_echo.c)


def pattern(size: int) -> bytes:
    """Ramp for the test pattern: byte i of packet seq is (seq * 7 + i) % 256 = ramp[(seq * 7) % 256 + i]"""
    return bytes(range(256)) * (size // 256 + 2)


class PacketParser:
    """Reads the packet headers from the received stream (TCP delivers arbitrary pieces, not whole packets)
    and checks the sequence numbers and the test pattern if verify is set"""

    def __init__(self, verify: bool = False):
        self.verify = verify
        self.header = bytearray()
        self.skip = 0           # bytes until the next header
        self.synced = True
        self.sync_lost = 0
        self.packets = 0
        self.seq = None
        self.packet_size = None
        self.errors = 0
        self.timeouts = 0
        self.host_errors = 0    # packets with a wrong pattern or sequence number (verify only)
        self._ramp = b""
        self._base = 0          # start of the current packet in the ramp
        self._index = 0         # index of the next byte in the current packet
        self._bad = False

    def feed(self, data: bytes) -> None:
        pos = 0
        while pos < len(data):
            if not self.synced:
                # Search the next header, the test pattern can't contain the magic word (it increases by one per byte)
                rest = bytes(self.header) + data[pos:]
                idx = rest.find(MAGIC)
                if idx < 0:
                    self.header = bytearray(rest[-(len(MAGIC) - 1):])
                    return
                self.header.clear()
                self.synced = True
                data, pos = rest, idx
                continue
            if self.skip:
                step = min(self.skip, len(data) - pos)
                if self.verify and not self._bad:
                    start = self._base + self._index
                    self._bad = data[pos:pos + step] != self._ramp[start:start + step]
                self.skip -= step
                self._index += step
                pos += step
                if self.skip == 0 and self._bad:
                    self.host_errors += 1
                continue
            step = HEADER.size - len(self.header)
            self.header += data[pos:pos + step]
            pos += step
            if len(self.header) < HEADER.size:
                return
            magic, seq, size, errors, timeouts = HEADER.unpack(self.header)
            if magic != MAGIC or size < HEADER.size:
                self.sync_lost += 1
                self.synced = False
                self.header = self.header[1:]
                continue
            self.header.clear()
            if self.verify and self.seq is not None and seq != self.seq + 1:
                self.host_errors += 1
            if self.verify and len(self._ramp) < size + 256:
                self._ramp = pattern(size)
            self._base = (seq * 7) % 256
            self._index = HEADER.size
            self._bad = False
            self.skip = size - HEADER.size
            self.packets += 1
            self.seq, self.packet_size, self.errors, self.timeouts = seq, size, errors, timeouts

    def status(self) -> str:
        if self.seq is None:
            return "device: no packet header yet"
        text = f"device: errors {self.errors}, timeouts {self.timeouts} (seq {self.seq})"
        if self.verify:
            text += f" | host: errors {self.host_errors}"
        if self.sync_lost:
            text += f", header lost {self.sync_lost}x"
        return text


class ProtocolError(ConnectionError):
    """The device answers, but not as example_echo.c (e.g. old firmware)"""


def recv_exact(sock: socket.socket, length: int) -> bytes:
    data = b""
    while len(data) < length:
        part = sock.recv(length - len(data))
        if not part:
            raise ConnectionError("device closed the connection")
        data += part
    return data


def connect(host: str, port: int, mode: str, timeout: float) -> tuple:
    """Connects to the device and selects the mode, returns (socket, packet size). A refused or reset connection is
    tried again until the timeout: after a disconnect, the device needs a moment until its socket waits for the next
    client again."""
    t_end = time.monotonic() + timeout
    while True:
        sock = None
        try:
            sock = socket.create_connection((host, port), timeout=timeout)
            sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            return sock, select_mode(sock, mode)
        except ProtocolError:
            sock.close()
            raise
        except ConnectionError:     # refused, reset or closed by the device
            if sock is not None:
                sock.close()
            if time.monotonic() > t_end:
                raise
            time.sleep(0.2)
        except BaseException:
            if sock is not None:
                sock.close()
            raise


def select_mode(sock: socket.socket, mode: str) -> int:
    """Sends the mode command and returns the packet size of the device"""
    sock.sendall(MODE_CMD.pack(b"MODE", MODES[mode], 0))
    try:
        magic, mode_id, size = MODE_CMD.unpack(recv_exact(sock, MODE_CMD.size))
    except socket.timeout:
        raise ProtocolError("no answer to the mode command (old firmware on the device?)") from None
    if magic != b"MODE" or mode_id != MODES[mode]:
        raise ProtocolError("wrong answer to the mode command (old firmware on the device?)")
    return size


def run_test(host: str, port: int, mode: str, duration: float, timeout: float,
             stop=None, report=None, interval: float = 1.0) -> int:
    """Connects to the device and runs the test
    :param host:        IP address of the device
    :param port:        TCP port of the device
    :param mode:        echo, mcu2pc or pc2mcu
    :param duration:    Time in seconds (0: until Ctrl+C, stop or the device closes the connection)
    :param timeout:     Timeout for connecting in seconds
    :param stop:        Optional threading.Event, the test ends when it is set
    :param report:      Optional function, gets a dict with the results every interval (instead of the console output)
    :param interval:    Time between two reports in seconds
    :return:            Number of transferred bytes (echo: echoed bytes)
    """
    total = 0
    parser = PacketParser(verify=(mode == "mcu2pc"))
    errors_reported = timeouts_reported = host_errors_reported = 0
    sock, packet_size = connect(host, port, mode, timeout)
    with sock:
        if report is None:
            print(f"Connected to {host}:{port}, mode {mode}, packet size {packet_size} bytes")

        ramp = pattern(packet_size)
        seq = 0
        sock.settimeout(0.5 if mode != "pc2mcu" else 5.0)
        t_start = time.monotonic()
        t_report = t_start + interval
        bytes_report = 0
        try:
            while stop is None or not stop.is_set():
                try:
                    if mode == "pc2mcu":
                        base = (seq * 7) % 256
                        packet = HEADER.pack(MAGIC, seq, packet_size, 0, 0) + ramp[base + HEADER.size:base + packet_size]
                        sock.sendall(packet)
                        seq += 1
                        total += len(packet)
                        bytes_report += len(packet)
                        # Status packets of the device (without waiting)
                        if select.select([sock], [], [], 0)[0]:
                            data = sock.recv(65536)
                            if not data:
                                if report is None:
                                    print("Device closed the connection")
                                break
                            parser.feed(data)
                    else:
                        data = sock.recv(65536)
                        if not data:
                            if report is None:
                                print("Device closed the connection")
                            break
                        if mode == "echo":
                            sock.sendall(data)
                        parser.feed(data)
                        total += len(data)
                        bytes_report += len(data)
                except socket.timeout:
                    if mode == "pc2mcu":
                        raise ConnectionError("sending timed out, the device doesn't take any more data") from None

                if parser.errors > errors_reported or parser.timeouts > timeouts_reported or parser.host_errors > host_errors_reported:
                    if report is None:
                        print(f"!! New errors/timeouts: {parser.status()}")
                    errors_reported, timeouts_reported, host_errors_reported = parser.errors, parser.timeouts, parser.host_errors

                now = time.monotonic()
                if now >= t_report:
                    rate = bytes_report / 1024 / (now - t_report + interval)
                    if report is None:
                        print(f"{mode}: {rate:8.1f} kB/s, total {total / 1024:10.1f} kB | {parser.status()}")
                    else:
                        report({"elapsed": now - t_start, "kbps": rate, "total_bytes": total, "packet_size": packet_size,
                                "packets": parser.packets, "device_seq": parser.seq, "device_errors": parser.errors,
                                "device_timeouts": parser.timeouts, "host_errors": parser.host_errors,
                                "header_lost": parser.sync_lost})
                    t_report = now + interval
                    bytes_report = 0
                if duration > 0 and now - t_start >= duration:
                    break
        except KeyboardInterrupt:
            pass
    if report is None:
        print(f"Result: {parser.packets} packets received, {parser.status()}")
    return total


def main() -> int:
    parser = argparse.ArgumentParser(description="Partner for the W5500 example of the rp2_runtime_library")
    parser.add_argument("host", nargs="?", default="192.168.1.50", help="IP address of the device (default: 192.168.1.50)")
    parser.add_argument("--port", type=int, default=5000, help="TCP port of the device (default: 5000)")
    parser.add_argument("--mode", choices=list(MODES), default="echo",
                        help="echo: device sends, host echoes; mcu2pc: device sends only; pc2mcu: host sends only (default: echo)")
    parser.add_argument("--duration", type=float, default=0.0, help="Duration in seconds (default: 0 = until Ctrl+C)")
    parser.add_argument("--timeout", type=float, default=5.0, help="Timeout for connecting in seconds (default: 5)")
    args = parser.parse_args()

    try:
        total = run_test(args.host, args.port, args.mode, args.duration, args.timeout)
    except (OSError, ConnectionError) as err:
        print(f"Connection to {args.host}:{args.port} failed: {err}")
        return 1
    print(f"Done, {total} bytes transferred")
    return 0


if __name__ == "__main__":
    sys.exit(main())
