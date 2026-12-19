#include "hal/transport/transport.h"
#if defined(__has_include) && !__has_include("transport_eth_config.h")
    #error "transport_eth_config.h is missing: run CMake again, it copies the template of hal/transport/config into the folder of the program"
#endif
#include "transport_eth_config.h"
#include "hal/transport/transport_discovery.h"
#include "pico/stdio_usb.h"
#include "pico/unique_id.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Transport over Ethernet with the W5500 (peri/w5500): TCP server (hal_transport_eth_tcp) or UDP (hal_transport_eth_udp).
// The configuration (pins, network, port) comes from transport_eth_config.h of the application.
// UDP: the device answers to the address of the last received datagram, so the host has to send first.
#if TRANSPORT_ETH_USE_UDP
    #include "peri/w5500/w5500_udp.h"
#else
    #include "peri/w5500/w5500_tcp.h"
#endif

#ifndef TRANSPORT_ETH_RX_QUEUE_SIZE
#define TRANSPORT_ETH_RX_QUEUE_SIZE 2048
#endif

#ifndef TRANSPORT_ETH_USB_WAIT_MS
#define TRANSPORT_ETH_USB_WAIT_MS 8000
#endif

#ifndef TRANSPORT_ETH_PACKET_SIZE
#define TRANSPORT_ETH_PACKET_SIZE 16384
#endif

#ifndef TRANSPORT_ETH_USE_DHCP
#define TRANSPORT_ETH_USE_DHCP false
#endif

#ifndef TRANSPORT_ETH_HOSTNAME
#define TRANSPORT_ETH_HOSTNAME "rp2-runtime"
#endif

#ifndef TRANSPORT_ETH_MAC_FROM_BOARD_ID
#define TRANSPORT_ETH_MAC_FROM_BOARD_ID false
#endif

// Port of the discovery responder (hal/transport/transport_discovery.h), 0: off. With it the W5500 gives at most 8 kB to the data
#ifndef TRANSPORT_ETH_DISCOVERY_PORT
#define TRANSPORT_ETH_DISCOVERY_PORT TRANSPORT_DISCOVERY_DEFAULT_PORT
#endif

// UDP: largest datagram, which fits into one Ethernet frame (1500 bytes - IP header - UDP header)
#define UDP_DATAGRAM_MAX    1472
#define RX_CHUNK_SIZE       512
// Link and connection state are read every 10 ms only (SPI), new data is signaled by INTn (or polled without INTn)
#define STATE_POLL_US       10000

#if TRANSPORT_ETH_USE_UDP && (TRANSPORT_ETH_RX_QUEUE_SIZE <= UDP_DATAGRAM_MAX)
    #error "TRANSPORT_ETH_RX_QUEUE_SIZE has to be larger than one datagram (1472 bytes)"
#endif

static uint8_t rx_queue[TRANSPORT_ETH_RX_QUEUE_SIZE];
static size_t rx_head = 0;
static size_t rx_tail = 0;
static bool rx_restart = false;     // TCP: new connection, a started frame is discarded

static spi_rp2_t eth_spi = {
    .pin_mosi = TRANSPORT_ETH_PIN_MOSI,
    .pin_sclk = TRANSPORT_ETH_PIN_SCK,
    .pin_miso = TRANSPORT_ETH_PIN_MISO,
    .spi_mod = TRANSPORT_ETH_SPI,
    .fspi_khz = TRANSPORT_ETH_SPI_KHZ,
    .mode = 0,
    .msb_first = true,
    .init_done = false
};

/* Answer to the discovery request of the host (called by the W5500 driver for each datagram of the discovery port) */
static size_t eth_discovery_answer(w5500_t *dev, const uint8_t *request, size_t length, char *answer, size_t size)
{
    if (!transport_discovery_is_request(request, length)) {
        return 0;
    }
    return transport_discovery_build(answer, size, TRANSPORT_ETH_USE_UDP ? "udp" : "tcp", "eth", dev->ip, dev->port,
                                     dev->mac, dev->hostname);
}

static w5500_t eth = {
    .spi = &eth_spi,
    .gpio_csn = TRANSPORT_ETH_PIN_CSN,
    .gpio_rstn = TRANSPORT_ETH_PIN_RSTN,
    .gpio_intn = TRANSPORT_ETH_PIN_INTN,
    .mac = TRANSPORT_ETH_MAC,
    .ip = TRANSPORT_ETH_IP,
    .subnet = TRANSPORT_ETH_NETMASK,
    .gateway = TRANSPORT_ETH_GATEWAY,
    .port = TRANSPORT_ETH_PORT,
    .packet_size = TRANSPORT_ETH_PACKET_SIZE,
    .use_dhcp = TRANSPORT_ETH_USE_DHCP,
    .hostname = TRANSPORT_ETH_HOSTNAME,
    .discovery_port = TRANSPORT_ETH_DISCOVERY_PORT,
    .discovery_answer = (TRANSPORT_ETH_DISCOVERY_PORT != 0) ? eth_discovery_answer : NULL
};


// ======================= INTERNAL FUNCS =======================
/* Prints the address (at the start and after each change, e.g. a new DHCP lease) */
static void eth_print_address(void)
{
    static uint8_t ip_printed[4] = {0, 0, 0, 0};
    static bool printed = false;
    if (printed && memcmp(ip_printed, eth.ip, 4) == 0) {
        return;
    }
    memcpy(ip_printed, eth.ip, 4);
    printed = true;
    printf("Ethernet (W5500): %s %d.%d.%d.%d:%d, subnet %d.%d.%d.%d, gateway %d.%d.%d.%d (%s), MAC %02x:%02x:%02x:%02x:%02x:%02x\n",
           TRANSPORT_ETH_USE_UDP ? "UDP" : "TCP", eth.ip[0], eth.ip[1], eth.ip[2], eth.ip[3], eth.port,
           eth.subnet[0], eth.subnet[1], eth.subnet[2], eth.subnet[3], eth.gateway[0], eth.gateway[1], eth.gateway[2], eth.gateway[3],
           eth.dhcp_bound ? "DHCP" : "fixed address", eth.mac[0], eth.mac[1], eth.mac[2], eth.mac[3], eth.mac[4], eth.mac[5]);
}

static size_t rx_queue_space(void)
{
    return (rx_tail + TRANSPORT_ETH_RX_QUEUE_SIZE - rx_head - 1) % TRANSPORT_ETH_RX_QUEUE_SIZE;
}

static void rx_queue_push(const uint8_t *data, size_t len)
{
    for (size_t idx = 0; idx < len; idx++) {
        rx_queue[rx_head] = data[idx];
        rx_head = (rx_head + 1) % TRANSPORT_ETH_RX_QUEUE_SIZE;
    }
}

static bool rx_queue_pop(uint8_t *byte)
{
    if (rx_tail == rx_head) {
        return false;
    }
    *byte = rx_queue[rx_tail];
    rx_tail = (rx_tail + 1) % TRANSPORT_ETH_RX_QUEUE_SIZE;
    return true;
}

#if !TRANSPORT_ETH_USE_UDP
static void rx_queue_clear(void)
{
    rx_head = rx_tail = 0;
}
#endif

/* Reads link and connection state, at most every STATE_POLL_US (force: at once) */
static void eth_update_state(bool force)
{
    static uint64_t t_next = 0;
    uint64_t now = time_us_64();
    if (!force && now < t_next) {
        return;
    }
    t_next = now + STATE_POLL_US;
#if TRANSPORT_ETH_USE_UDP
    w5500_udp_poll(&eth);
#else
    w5500_tcp_poll(&eth);
#endif
    eth_print_address();
}

/* Updates the connection state and moves received data from the W5500 into the queue (only as much as fits) */
static void eth_poll(void)
{
    eth_update_state(false);
#if TRANSPORT_ETH_USE_UDP
    // A datagram can only be read completely, so it is read only if the queue has room for the largest one
    static uint8_t datagram[UDP_DATAGRAM_MAX];
    while (rx_queue_space() >= UDP_DATAGRAM_MAX) {
        int32_t num = w5500_udp_recv(&eth, datagram, sizeof(datagram));
        if (num <= 0) {
            break;
        }
        rx_queue_push(datagram, (size_t)num);
    }
#else
    static bool connected_last = false;
    if (eth.connected != connected_last) {
        // New client or lost connection: no bytes of the old connection are kept
        rx_queue_clear();
        rx_restart = true;
        connected_last = eth.connected;
    }
    uint8_t chunk[RX_CHUNK_SIZE];
    size_t space = rx_queue_space();
    while (eth.connected && space > 0) {
        int32_t num = w5500_tcp_recv(&eth, chunk, (space < sizeof(chunk)) ? space : sizeof(chunk));
        if (num <= 0) {
            break;
        }
        rx_queue_push(chunk, (size_t)num);
        space -= (size_t)num;
    }
#endif
}

static void transport_push_rx_byte(transport_rx_buffer_t *rx_buffer, uint8_t byte)
{
    rx_buffer->data[rx_buffer->position] = (char)byte;

    if (rx_buffer->position == 0) {
        rx_buffer->position = rx_buffer->length - 1;
        rx_buffer->ready = true;
    } else {
        rx_buffer->position--;
        rx_buffer->ready = false;
    }
}


// ======================= CALLABLE FUNCS =======================
bool transport_init(transport_rx_buffer_t *rx_buffer)
{
    stdio_init_all();

    absolute_time_t usb_timeout = make_timeout_time_ms(TRANSPORT_ETH_USB_WAIT_MS);
    while (!stdio_usb_connected() && !time_reached(usb_timeout)) {
        sleep_ms(10);
    }

    if (!rx_buffer || rx_buffer->length == 0) {
        return false;
    }
    if (rx_buffer->data == NULL) {
        rx_buffer->data = malloc(rx_buffer->length * sizeof(char));
        if (rx_buffer->data == NULL) {
            return false;
        }
        memset(rx_buffer->data, 0, rx_buffer->length * sizeof(char));
    }
    rx_buffer->ready = false;

#if TRANSPORT_ETH_MAC_FROM_BOARD_ID
    // Locally administered MAC address from the unique ID of the flash: each board has its own one
    pico_unique_board_id_t board_id;
    pico_get_unique_board_id(&board_id);
    eth.mac[0] = 0x02;
    for (uint8_t idx = 1; idx < 6; idx++) {
        eth.mac[idx] = board_id.id[PICO_UNIQUE_BOARD_ID_SIZE_BYTES - 6 + idx];
    }
#endif
    if (eth.use_dhcp) {
        printf("Ethernet (W5500): waiting for DHCP (up to %d ms) ...\n", W5500_DHCP_TIMEOUT_MS);
        fflush(stdout);
    }
#if TRANSPORT_ETH_USE_UDP
    bool ok = w5500_udp_init(&eth);
#else
    bool ok = w5500_tcp_init(&eth);
#endif
    if (ok) {
        eth_print_address();
        if (!eth.link_up) {
            printf("Ethernet (W5500): no link, please check the cable\n");
        }
    } else {
        printf("Ethernet (W5500): init failed (version register 0x%02x), please check the wiring\n", w5500_get_version(&eth));
    }
    fflush(stdout);
    return ok;
}

bool transport_wait_until_connected(void)
{
#if TRANSPORT_ETH_USE_UDP
    // UDP has no connection: wait for the first datagram of the host (the device answers to its address)
    while (eth.remote_port == 0) {
        eth_poll();
        sleep_ms(10);
    }
#else
    while (!eth.connected) {
        eth_poll();
        sleep_ms(10);
    }
#endif
    return true;
}

void transport_poll_rx(transport_rx_buffer_t *rx_buffer)
{
    if (!rx_buffer) {
        return;
    }

    rx_buffer->ready = false;
    eth_poll();
    if (rx_restart) {
        rx_buffer->position = rx_buffer->length - 1;
        rx_restart = false;
    }

    uint8_t byte = 0;
    while (rx_queue_pop(&byte)) {
        transport_push_rx_byte(rx_buffer, byte);
        if (rx_buffer->ready) {
            break;
        }
    }
}

size_t transport_write(char *data, size_t len)
{
#if TRANSPORT_ETH_USE_UDP
    // Without a received datagram, there is no destination yet
    if (eth.remote_port == 0) {
        return 0;
    }
    size_t max_datagram = (eth.packet_size < UDP_DATAGRAM_MAX) ? eth.packet_size : UDP_DATAGRAM_MAX;
    size_t written = 0;
    while (written < len) {
        size_t part = (len - written > max_datagram) ? max_datagram : len - written;
        if (w5500_udp_send(&eth, (const uint8_t *)data + written, part) != (int32_t)part) {
            break;
        }
        written += part;
    }
    return written;
#else
    if (!eth.connected) {
        return 0;
    }
    int32_t written = w5500_tcp_send(&eth, (const uint8_t *)data, len);
    return (written < 0) ? 0 : (size_t)written;
#endif
}
