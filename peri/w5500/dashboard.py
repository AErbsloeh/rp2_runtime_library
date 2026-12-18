#!/usr/bin/env python3
"""Dashboard for the W5500 data test (peri/w5500/example_echo.c) in the browser

A browser can't open a TCP connection to the RP2xxx itself. This script holds the connection (with the functions of
echo_host.py) and serves the dashboard (dashboard.html) on http://localhost:8080. In the dashboard, IP address, port,
MAC address, subnet mask and mode can be changed. IP address and port are used for the connection, MAC address and
subnet mask for checking the network (is the computer in the same subnet, does the MAC address in the ARP table match).

Usage: python3 dashboard.py [--http-port 8080] [--no-browser]
Only the Python standard library is used.
"""
import argparse
import collections
import ipaddress
import json
import re
import socket
import subprocess
import sys
import threading
import time
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import echo_host  # noqa: E402  (same folder)


HTML_FILE = Path(__file__).resolve().parent / "dashboard.html"
REPORT_INTERVAL = 0.5       # seconds between two samples
HISTORY_LENGTH = 1200       # samples (10 minutes)
MAC_PATTERN = re.compile(r"^([0-9a-fA-F]{2}[:-]){5}[0-9a-fA-F]{2}$")


def normalize_mac(mac: str) -> str:
    """Returns the MAC address as aa:bb:cc:dd:ee:ff (macOS prints 2:0:0:0:55:0)"""
    return ":".join(f"{int(part, 16):02x}" for part in re.split(r"[:-]", mac.strip()))


def validate_config(data: dict) -> tuple:
    """Checks the values from the dashboard, returns (config, errors)"""
    errors = {}
    config = {}
    try:
        config["ip"] = str(ipaddress.IPv4Address(str(data.get("ip", "")).strip()))
    except ValueError:
        errors["ip"] = "Keine gültige IPv4-Adresse"
    try:
        port = int(data.get("port", ""))
        if not 1 <= port <= 65535:
            raise ValueError
        config["port"] = port
    except (TypeError, ValueError):
        errors["port"] = "Port muss zwischen 1 und 65535 liegen"
    mac = str(data.get("mac", "")).strip()
    if MAC_PATTERN.match(mac):
        config["mac"] = normalize_mac(mac)
    else:
        errors["mac"] = "Format: 02:00:00:00:55:00"
    try:
        config["netmask"] = str(ipaddress.IPv4Network(f"0.0.0.0/{str(data.get('netmask', '')).strip()}").netmask)
    except ValueError:
        errors["netmask"] = "Keine gültige Netzmaske (z. B. 255.255.255.0)"
    mode = data.get("mode", "")
    if mode in echo_host.MODES:
        config["mode"] = mode
    else:
        errors["mode"] = "Unbekannter Modus"
    return config, errors


def local_ip_for(ip: str, port: int):
    """Returns the IP address of the computer on the route to the device (no packet is sent)"""
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            sock.connect((ip, port))
            return sock.getsockname()[0]
    except OSError:
        return None


def arp_lookup(ip: str):
    """Returns the MAC address of the IP address from the ARP table of the computer (None if unknown)"""
    for command in (["arp", "-n", ip], ["ip", "neigh", "show", ip]):
        try:
            out = subprocess.run(command, capture_output=True, text=True, timeout=2).stdout
        except (OSError, subprocess.SubprocessError):
            continue
        match = re.search(r"(([0-9a-fA-F]{1,2}[:-]){5}[0-9a-fA-F]{1,2})", out)
        if match:
            return normalize_mac(match.group(1))
    return None


def network_checks(config: dict) -> dict:
    network = ipaddress.IPv4Network(f"{config['ip']}/{config['netmask']}", strict=False)
    local_ip = local_ip_for(config["ip"], config["port"])
    device = ipaddress.IPv4Address(config["ip"])
    return {
        "network": str(network),
        "local_ip": local_ip,
        "same_subnet": (local_ip is not None and ipaddress.IPv4Address(local_ip) in network),
        "host_address": network.prefixlen >= 31 or device not in (network.network_address, network.broadcast_address),
        "arp_mac": None,
        "mac_match": None,
    }


class Session:
    """Connection to the device in a thread, the HTTP handler reads the state"""

    def __init__(self):
        self.lock = threading.Lock()
        self.state = "idle"             # idle, connecting, running, stopped, error
        self.message = "Nicht verbunden"
        self.config = None
        self.checks = None
        self.stats = None
        self.samples = collections.deque(maxlen=HISTORY_LENGTH)
        self.sample_id = 0
        self.session_id = 0
        self.events = collections.deque(maxlen=50)
        self.stop_event = threading.Event()
        self.thread = None

    def _event(self, text: str, level: str = "info"):
        self.events.append({"time": time.strftime("%H:%M:%S"), "text": text, "level": level})

    def start(self, config: dict):
        self.stop()
        with self.lock:
            self.config = config
            self.checks = network_checks(config)
            self.stats = None
            self.samples.clear()
            self.session_id += 1
            self.state = "connecting"
            self.message = f"Verbinde mit {config['ip']}:{config['port']} …"
            self._event(f"Verbinde mit {config['ip']}:{config['port']} (Modus {config['mode']})")
            if not self.checks["same_subnet"]:
                self._event(f"Rechner-IP {self.checks['local_ip']} liegt nicht im Netz {self.checks['network']}", "warning")
            self.stop_event = threading.Event()
            self.thread = threading.Thread(target=self._run, args=(config, self.stop_event, self.session_id), daemon=True)
            self.thread.start()

    def stop(self):
        thread = self.thread
        if thread is not None and thread.is_alive():
            self.stop_event.set()
            thread.join(timeout=6)

    def _report(self, session_id: int, stats: dict):
        with self.lock:
            if session_id != self.session_id:
                return
            first = self.stats is None
            self.stats = stats
            self.sample_id += 1
            self.samples.append({"id": self.sample_id, "t": round(stats["elapsed"], 2), "kbps": round(stats["kbps"], 1)})
            if first:
                self.state = "running"
                self.message = f"Verbunden mit {self.config['ip']}:{self.config['port']}"
                self._event(f"Verbunden, Paketgröße {stats['packet_size']} Byte")
        if first:
            # The ARP table holds the MAC address now (after the first packets)
            mac = arp_lookup(self.config["ip"])
            with self.lock:
                if session_id == self.session_id:
                    self.checks["arp_mac"] = mac
                    self.checks["mac_match"] = None if mac is None else mac == self.config["mac"]
                    if mac is not None and mac != self.config["mac"]:
                        self._event(f"MAC laut ARP-Tabelle ist {mac}, eingetragen ist {self.config['mac']}", "warning")

    def _run(self, config: dict, stop_event: threading.Event, session_id: int):
        try:
            echo_host.run_test(config["ip"], config["port"], config["mode"], 0, 3.0, stop=stop_event,
                               report=lambda stats: self._report(session_id, stats), interval=REPORT_INTERVAL)
            with self.lock:
                if session_id == self.session_id:
                    self.state = "stopped"
                    self.message = "Getrennt" if stop_event.is_set() else "Der Pico hat die Verbindung beendet"
                    self._event(self.message, "info" if stop_event.is_set() else "warning")
        except (OSError, ConnectionError) as err:
            if isinstance(err, ConnectionRefusedError):
                reason = "abgelehnt (läuft die Firmware, stimmt der Port?)"
            elif isinstance(err, (socket.timeout, TimeoutError)):
                reason = "Zeitüberschreitung (Kabel, IP-Adresse und Netz des Rechners prüfen)"
            else:
                reason = str(err)
            with self.lock:
                if session_id == self.session_id:
                    self.state = "error"
                    self.message = f"Verbindung fehlgeschlagen: {reason}"
                    self._event(self.message, "error")

    def snapshot(self, since: int) -> dict:
        with self.lock:
            return {
                "state": self.state,
                "message": self.message,
                "session": self.session_id,
                "config": self.config,
                "checks": self.checks,
                "stats": self.stats,
                "samples": [s for s in self.samples if s["id"] > since],
                "events": list(self.events),
            }


SESSION = Session()


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass    # no access log on the console

    def _send(self, code: int, body: bytes, content_type: str):
        self.send_response(code)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def _json(self, code: int, data: dict):
        self._send(code, json.dumps(data).encode(), "application/json")

    def do_GET(self):
        if self.path in ("/", "/index.html"):
            self._send(200, HTML_FILE.read_bytes(), "text/html; charset=utf-8")
        elif self.path.startswith("/api/state"):
            match = re.search(r"since=(\d+)", self.path)
            self._json(200, SESSION.snapshot(int(match.group(1)) if match else 0))
        else:
            self._send(404, b"not found", "text/plain")

    def do_POST(self):
        length = int(self.headers.get("Content-Length", 0) or 0)
        try:
            data = json.loads(self.rfile.read(length) or b"{}")
        except json.JSONDecodeError:
            data = {}
        if self.path == "/api/start":
            config, errors = validate_config(data)
            if errors:
                self._json(400, {"errors": errors})
                return
            SESSION.start(config)
            self._json(200, {"ok": True})
        elif self.path == "/api/stop":
            SESSION.stop()
            self._json(200, {"ok": True})
        else:
            self._send(404, b"not found", "text/plain")


def main() -> int:
    parser = argparse.ArgumentParser(description="Dashboard for the W5500 data test of the rp2_runtime_library")
    parser.add_argument("--http-port", type=int, default=8080, help="Port of the dashboard on this computer (default: 8080)")
    parser.add_argument("--no-browser", action="store_true", help="Don't open the browser")
    args = parser.parse_args()

    server = ThreadingHTTPServer(("127.0.0.1", args.http_port), Handler)
    url = f"http://localhost:{args.http_port}"
    print(f"Dashboard: {url} (Ctrl+C to quit)")
    if not args.no_browser:
        webbrowser.open(url)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    SESSION.stop()
    server.server_close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
