#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"

#include "hal/spi/spi.h"
#include "hal/led/led.h"
#include "peri/w5500/w5500_tcp.h"


// Data test between the RP2xxx (W5500, TCP server) and the host computer (peri/w5500/echo_host.py).
// The host chooses the mode after connecting (python3 echo_host.py --mode ...):
//  - echo:   the RP2xxx sends packets, the host sends every byte back and the RP2xxx checks the echo
//  - mcu2pc: the RP2xxx only sends packets, the host checks them
//  - pc2mcu: the host only sends packets, the RP2xxx checks them and sends a short status packet every second
// The default LED blinks while data from the host arrives. Results are printed on the USB console every second.
//
// Mode command (host -> RP2xxx) and answer (RP2xxx -> host), 12 bytes little endian:
//  magic "MODE" (4 bytes), mode (1 byte: 0 echo, 1 mcu2pc, 2 pc2mcu), 3 bytes padding, packet size (4 bytes, answer only)
// Packet (both directions), little endian:
//  magic "ECHO" (4 bytes), sequence number, packet size, errors, timeouts (4 bytes each), test pattern (seq * 7 + index)
//  errors and timeouts are the counters of the RP2xxx since the host connected (results of the previous packets),
//  the host sends zeros. A status packet consists of the header only (packet size 20, sequence number = received packets).

// ---- Pins of the KB2040 with WIZ850io (SPI0)
#define PIN_SPI_SCK         2
#define PIN_SPI_MOSI        3
#define PIN_SPI_MISO        4
#define PIN_W5500_CSN       9
#define PIN_W5500_RSTN      8       // W5500_GPIO_UNUSED if not connected (software reset)
#define PIN_W5500_INTN      7       // signals new data (W5500_GPIO_UNUSED if not connected: the driver polls over SPI)

// ---- SPI clock in kHz: the RP2040 divides clk_peri (125 MHz) by an even number, possible values are e.g.
// 31250 (/4), 20833 (/6), 15625 (/8), 12500 (/10). The W5500 is specified up to 33.3 MHz, use short wires.
#ifndef W5500_SPI_KHZ
#define W5500_SPI_KHZ       31250
#endif

// ---- Network (the host computer has to be in the same subnet, e.g. 192.168.1.10 / 255.255.255.0)
#define ECHO_PORT           5000
#ifndef PACKET_SIZE
#define PACKET_SIZE         16384   // Buffer of the W5500 and size of the test packets (1024 ... 16384), larger packets spread
#endif                              // the fixed round-trip time per packet over more bytes
#define ECHO_TIMEOUT_US     2000000
#define HEADER_SIZE         20
#define MODE_SIZE           12
#define LED_BLINK_US        100000  // LED toggles every 100 ms while data arrives

_Static_assert(PACKET_SIZE >= HEADER_SIZE, "PACKET_SIZE has to hold the header");

typedef enum {
    MODE_ECHO = 0,
    MODE_MCU2PC = 1,
    MODE_PC2MCU = 2
} test_mode_t;

static const char *mode_names[] = {"echo", "mcu2pc", "pc2mcu"};


static spi_rp2_t spi_w5500 = {
    .pin_mosi = PIN_SPI_MOSI,
    .pin_sclk = PIN_SPI_SCK,
    .pin_miso = PIN_SPI_MISO,
    .spi_mod = spi0,
    .fspi_khz = W5500_SPI_KHZ,
    .mode = 0,
    .msb_first = true,
    .init_done = false
};

static w5500_t eth = {
    .spi = &spi_w5500,
    .gpio_csn = PIN_W5500_CSN,
    .gpio_rstn = PIN_W5500_RSTN,
    .gpio_intn = PIN_W5500_INTN,
    .mac = {0x02, 0x00, 0x00, 0x00, 0x55, 0x00},
    .ip = {192, 168, 1, 50},
    .subnet = {255, 255, 255, 0},
    .gateway = {192, 168, 1, 1},
    .port = ECHO_PORT,
    .packet_size = PACKET_SIZE,         // with DHCP at most 8192
    .use_dhcp = false,                  // true: address from the router (DHCP), the values above are the fallback
    .hostname = "pico-echo"
};


// ======================= LED =======================
static uint64_t t_led_toggle = 0;
static uint64_t t_last_rx = 0;

/* Blinks the LED while data arrives and switches it off when no data came for two blink periods */
static void led_activity(bool data_received){
    uint64_t now = time_us_64();
    if(data_received){
        t_last_rx = now;
        if(now >= t_led_toggle){
            toggle_state_default_led();
            t_led_toggle = now + LED_BLINK_US;
        }
    } else if(get_state_default_led() && now - t_last_rx > 2 * LED_BLINK_US){
        set_state_default_led(false);
    }
}


// ======================= PACKETS =======================
static void put_u32(uint8_t *data, uint32_t value){
    for(uint8_t idx = 0; idx < 4; idx++){
        data[idx] = (uint8_t)(value >> (8 * idx));
    }
}


static uint32_t get_u32(const uint8_t *data){
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}


static void fill_header(uint8_t *packet, uint32_t seq, uint32_t size, uint32_t errors, uint32_t timeouts){
    memcpy(packet, "ECHO", 4);
    put_u32(packet + 4, seq);
    put_u32(packet + 8, size);
    put_u32(packet + 12, errors);
    put_u32(packet + 16, timeouts);
}


static void fill_packet(uint8_t *packet, uint32_t seq, uint32_t errors, uint32_t timeouts){
    fill_header(packet, seq, PACKET_SIZE, errors, timeouts);
    for(uint32_t idx = HEADER_SIZE; idx < PACKET_SIZE; idx++){
        packet[idx] = (uint8_t)(seq * 7 + idx);
    }
}


/* Checks a packet from the host: magic, packet size and test pattern (the sequence number is checked by the caller) */
static bool check_packet(const uint8_t *packet){
    if(memcmp(packet, "ECHO", 4) != 0 || get_u32(packet + 8) != PACKET_SIZE){
        return false;
    }
    uint32_t seq = get_u32(packet + 4);
    for(uint32_t idx = HEADER_SIZE; idx < PACKET_SIZE; idx++){
        if(packet[idx] != (uint8_t)(seq * 7 + idx)){
            return false;
        }
    }
    return true;
}


/* Reads exactly length bytes, returns false on timeout or lost connection */
static bool receive_exact(uint8_t *data, size_t length, uint64_t timeout_us){
    size_t received = 0;
    uint64_t t_end = time_us_64() + timeout_us;
    while(received < length){
        int32_t n = w5500_tcp_recv(&eth, data + received, length - received);
        if(n < 0 || time_us_64() > t_end){
            return false;
        }
        led_activity(n > 0);
        received += (size_t)n;
    }
    return true;
}


/* Waits for the mode command of the host and answers it, returns false if no valid command arrived */
static bool receive_mode(test_mode_t *mode){
    uint8_t cmd[MODE_SIZE];
    if(!receive_exact(cmd, MODE_SIZE, ECHO_TIMEOUT_US) || memcmp(cmd, "MODE", 4) != 0 || cmd[4] > MODE_PC2MCU){
        return false;
    }
    *mode = (test_mode_t)cmd[4];
    uint8_t answer[MODE_SIZE] = {'M', 'O', 'D', 'E', cmd[4], 0, 0, 0};
    put_u32(answer + 8, PACKET_SIZE);
    return w5500_tcp_send(&eth, answer, MODE_SIZE) == MODE_SIZE;
}


int main(){
    stdio_init_all();
    init_default_led();
    sleep_ms(2000);

    while(!w5500_tcp_init(&eth)){
        printf("W5500 init failed (version register: 0x%02x, expected 0x04), please check the wiring\n", w5500_get_version(&eth));
        sleep_ms(1000);
    }
    printf("W5500 found, IP %d.%d.%d.%d (%s), SPI clock %lu kHz, packet size %u bytes\n", eth.ip[0], eth.ip[1], eth.ip[2], eth.ip[3],
        eth.dhcp_bound ? "DHCP" : "fixed", (unsigned long)(spi_get_baudrate(spi_w5500.spi_mod) / 1000), eth.packet_size);

    while(w5500_tcp_poll(&eth), !eth.link_up){
        printf("Waiting for the Ethernet link ...\n");
        sleep_ms(1000);
    }
    printf("Link up: %s Mbit/s, %s duplex\n", eth.speed_100mbit ? "100" : "10", eth.full_duplex ? "full" : "half");
    printf("Waiting for the host: python3 echo_host.py %d.%d.%d.%d --port %d --mode echo|mcu2pc|pc2mcu\n",
        eth.ip[0], eth.ip[1], eth.ip[2], eth.ip[3], eth.port);

    static uint8_t packet_tx[PACKET_SIZE];
    static uint8_t packet_rx[PACKET_SIZE];
    uint8_t status[HEADER_SIZE];
    bool connected = false;
    test_mode_t mode = MODE_ECHO;
    uint32_t seq = 0, packets = 0, packets_total = 0, errors = 0, timeouts = 0;    // counters since the host connected
    uint64_t t_report = 0;

    while(true){
        if(!w5500_tcp_poll(&eth)){
            if(connected){
                printf("Host disconnected (mode %s, packets: %lu, errors: %lu, timeouts: %lu)\n", mode_names[mode],
                    (unsigned long)packets_total, (unsigned long)errors, (unsigned long)timeouts);
                connected = false;
            }
            led_activity(false);
            sleep_ms(10);
            continue;
        }
        if(!connected){
            printf("Host %d.%d.%d.%d:%d connected\n", eth.remote_ip[0], eth.remote_ip[1], eth.remote_ip[2], eth.remote_ip[3], eth.remote_port);
            connected = true;
            if(!receive_mode(&mode)){
                printf("No valid mode command from the host, closing the connection (old echo_host.py?)\n");
                w5500_tcp_disconnect(&eth);
                connected = false;
                continue;
            }
            printf("Mode: %s\n", mode_names[mode]);
            seq = packets = packets_total = errors = timeouts = 0;
            t_report = time_us_64() + 1000000;
        }

        // ---- One packet per loop
        bool done = false;
        if(mode == MODE_ECHO){
            fill_packet(packet_tx, seq, errors, timeouts);
            if(w5500_tcp_send(&eth, packet_tx, PACKET_SIZE) != PACKET_SIZE){
                timeouts += w5500_tcp_poll(&eth) ? 1 : 0;
            } else if(!receive_exact(packet_rx, PACKET_SIZE, ECHO_TIMEOUT_US)){
                timeouts += w5500_tcp_poll(&eth) ? 1 : 0;
            } else {
                errors += (memcmp(packet_tx, packet_rx, PACKET_SIZE) != 0) ? 1 : 0;
                done = true;
            }
        } else if(mode == MODE_MCU2PC){
            fill_packet(packet_tx, seq, errors, timeouts);
            if(w5500_tcp_send(&eth, packet_tx, PACKET_SIZE) != PACKET_SIZE){
                timeouts += w5500_tcp_poll(&eth) ? 1 : 0;
            } else {
                done = true;
            }
        } else {
            if(!receive_exact(packet_rx, PACKET_SIZE, ECHO_TIMEOUT_US)){
                timeouts += w5500_tcp_poll(&eth) ? 1 : 0;
            } else {
                if(!check_packet(packet_rx) || get_u32(packet_rx + 4) != seq){
                    errors++;
                }
                seq = get_u32(packet_rx + 4);   // follow the host after a gap
                done = true;
            }
        }
        if(done){
            packets++;
            packets_total++;
            seq++;
        }
        led_activity(false);

        // ---- Report every second (pc2mcu: also as status packet to the host)
        if(time_us_64() >= t_report){
            printf("%s: %lu packets, %lu kB/s, errors: %lu, timeouts: %lu\n", mode_names[mode], (unsigned long)packets,
                (unsigned long)(packets * PACKET_SIZE / 1024), (unsigned long)errors, (unsigned long)timeouts);
            if(mode == MODE_PC2MCU){
                fill_header(status, packets_total, HEADER_SIZE, errors, timeouts);
                w5500_tcp_send(&eth, status, HEADER_SIZE);
            }
            packets = 0;
            t_report += 1000000;
        }
    }
}
