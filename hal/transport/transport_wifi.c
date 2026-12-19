#include "hal/transport/transport.h"
#include "hal/wifi/wifi_tcp.h"
#include "transport_wifi_config.h"
#include "hal/transport/transport_cyw43.h"
#include "hal/transport/transport_discovery.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "lwip/udp.h"
#include "pico/stdio_usb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef TRANSPORT_WIFI_RX_QUEUE_SIZE
#define TRANSPORT_WIFI_RX_QUEUE_SIZE 2048
#endif

#ifndef TRANSPORT_WIFI_USB_WAIT_MS
#define TRANSPORT_WIFI_USB_WAIT_MS 8000
#endif

// Port of the discovery responder (hal/transport/transport_discovery.h), 0: off
#ifndef TRANSPORT_WIFI_DISCOVERY_PORT
#define TRANSPORT_WIFI_DISCOVERY_PORT TRANSPORT_DISCOVERY_DEFAULT_PORT
#endif

// Pins and PIO clock of the CYW43 (hal/transport/transport_cyw43.h), default: reference design (Pico W, Pico 2 W, RM2)
#ifndef TRANSPORT_WIFI_GPIO_REG_ON
#define TRANSPORT_WIFI_GPIO_REG_ON TRANSPORT_CYW43_DEFAULT_GPIO_REG_ON
#endif
#ifndef TRANSPORT_WIFI_GPIO_DATA
#define TRANSPORT_WIFI_GPIO_DATA TRANSPORT_CYW43_DEFAULT_GPIO_DATA  // one data pin (DIO) for DATA_OUT, DATA_IN and HOST_WAKE
#endif
#ifndef TRANSPORT_WIFI_GPIO_DATA_OUT
#define TRANSPORT_WIFI_GPIO_DATA_OUT TRANSPORT_WIFI_GPIO_DATA
#endif
#ifndef TRANSPORT_WIFI_GPIO_DATA_IN
#define TRANSPORT_WIFI_GPIO_DATA_IN TRANSPORT_WIFI_GPIO_DATA
#endif
#ifndef TRANSPORT_WIFI_GPIO_HOST_WAKE
#define TRANSPORT_WIFI_GPIO_HOST_WAKE TRANSPORT_WIFI_GPIO_DATA
#endif
#ifndef TRANSPORT_WIFI_GPIO_CLOCK
#define TRANSPORT_WIFI_GPIO_CLOCK TRANSPORT_CYW43_DEFAULT_GPIO_CLOCK
#endif
#ifndef TRANSPORT_WIFI_GPIO_CS
#define TRANSPORT_WIFI_GPIO_CS TRANSPORT_CYW43_DEFAULT_GPIO_CS
#endif
#ifndef TRANSPORT_WIFI_PIO_CLOCK_DIV_INT
#define TRANSPORT_WIFI_PIO_CLOCK_DIV_INT TRANSPORT_CYW43_DEFAULT_PIO_CLOCK_DIV_INT
#endif
#ifndef TRANSPORT_WIFI_PIO_CLOCK_DIV_FRAC8
#define TRANSPORT_WIFI_PIO_CLOCK_DIV_FRAC8 TRANSPORT_CYW43_DEFAULT_PIO_CLOCK_DIV_FRAC8
#endif

#define RX_QUEUE_SIZE (((TRANSPORT_WIFI_RX_QUEUE_SIZE) > (TCP_MSS)) ? (TRANSPORT_WIFI_RX_QUEUE_SIZE) : ((TCP_MSS) + 1))

static uint8_t rx_queue[RX_QUEUE_SIZE];
static volatile size_t rx_head = 0;
static volatile size_t rx_tail = 0;

static wifi_handler_t wifi_handler = {
    .init_done = false,
    .use_dhcp = TRANSPORT_WIFI_USE_DHCP,
    .country = TRANSPORT_WIFI_COUNTRY,
    .port = TRANSPORT_WIFI_PORT,
    .hostname = TRANSPORT_WIFI_HOSTNAME,
    .ssid = TRANSPORT_WIFI_SSID,
    .password = TRANSPORT_WIFI_PASSWORD,
    .static_ip = TRANSPORT_WIFI_STATIC_IP,
    .netmask = TRANSPORT_WIFI_NETMASK,
    .gateway = TRANSPORT_WIFI_GATEWAY,
    .on_receive = NULL,
    .on_receive_context = NULL,
    .on_receive_space = NULL
};

static bool rx_queue_push(uint8_t byte)
{
    size_t next_head = (rx_head + 1) % RX_QUEUE_SIZE;

    if (next_head == rx_tail) {
        return false;
    }

    rx_queue[rx_head] = byte;
    rx_head = next_head;
    return true;
}

static bool rx_queue_pop(uint8_t *byte)
{
    if (rx_tail == rx_head) {
        return false;
    }

    *byte = rx_queue[rx_tail];
    rx_tail = (rx_tail + 1) % RX_QUEUE_SIZE;
    return true;
}

static size_t wifi_space_callback(void *context)
{
    (void)context;
    return (rx_tail + RX_QUEUE_SIZE - rx_head - 1) % RX_QUEUE_SIZE;
}

static void wifi_receive_callback(void *context, const uint8_t *data, size_t len)
{
    (void)context;

    for (size_t idx = 0; idx < len; idx++) {
        rx_queue_push(data[idx]);
    }
}

#if TRANSPORT_WIFI_DISCOVERY_PORT
/* Answers the discovery request of the host (lwIP callback, called by cyw43_arch_poll in wifi_handler_poll) */
static void discovery_receive_callback(void *arg, struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *addr, u16_t port)
{
    (void)arg;
    if (p == NULL) {
        return;
    }
    uint8_t request[32];
    u16_t length = pbuf_copy_partial(p, request, sizeof(request), 0);
    pbuf_free(p);
    if (!transport_discovery_is_request(request, length) || netif_list == NULL) {
        return;
    }
    const ip4_addr_t *ip_netif = netif_ip4_addr(netif_list);
    uint32_t ip_value = ip4_addr_get_u32(ip_netif);     // network byte order
    const uint8_t *ip_bytes = (const uint8_t *)&ip_value;
    uint8_t ip[4] = {ip_bytes[0], ip_bytes[1], ip_bytes[2], ip_bytes[3]};
    char answer[TRANSPORT_DISCOVERY_ANSWER_MAX];
    size_t length_answer = transport_discovery_build(answer, sizeof(answer), "tcp", "wifi", ip, wifi_handler.port,
                                                     netif_list->hwaddr, wifi_handler.hostname);
    if (length_answer == 0) {
        return;
    }
    struct pbuf *reply = pbuf_alloc(PBUF_TRANSPORT, (u16_t)length_answer, PBUF_RAM);
    if (reply == NULL) {
        return;
    }
    memcpy(reply->payload, answer, length_answer);
    udp_sendto(pcb, reply, addr, port);
    pbuf_free(reply);
}

static void discovery_start(void)
{
    struct udp_pcb *pcb = udp_new();
    if (pcb == NULL) {
        return;
    }
    if (udp_bind(pcb, IP_ADDR_ANY, TRANSPORT_WIFI_DISCOVERY_PORT) != ERR_OK) {
        udp_remove(pcb);
        return;
    }
    udp_recv(pcb, discovery_receive_callback, NULL);
}
#endif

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

bool transport_init(transport_rx_buffer_t *rx_buffer)
{
    stdio_init_all();

    absolute_time_t usb_timeout = make_timeout_time_ms(TRANSPORT_WIFI_USB_WAIT_MS);
    while (!stdio_usb_connected() && !time_reached(usb_timeout)) {
        sleep_ms(10);
    }
    fflush(stdout);

    if (!rx_buffer || rx_buffer->length == 0) {
        fflush(stdout);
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

    wifi_handler.on_receive = wifi_receive_callback;
    wifi_handler.on_receive_space = wifi_space_callback;
    wifi_handler.on_receive_context = rx_buffer;

    const transport_cyw43_config_t cyw43_config = {
        .reg_on = TRANSPORT_WIFI_GPIO_REG_ON,
        .data_out = TRANSPORT_WIFI_GPIO_DATA_OUT,
        .data_in = TRANSPORT_WIFI_GPIO_DATA_IN,
        .host_wake = TRANSPORT_WIFI_GPIO_HOST_WAKE,
        .clock = TRANSPORT_WIFI_GPIO_CLOCK,
        .cs = TRANSPORT_WIFI_GPIO_CS,
        .clock_div_int = TRANSPORT_WIFI_PIO_CLOCK_DIV_INT,
        .clock_div_frac8 = TRANSPORT_WIFI_PIO_CLOCK_DIV_FRAC8,
    };
    if (!transport_cyw43_configure(&cyw43_config)) {
        fflush(stdout);
        return false;
    }

    bool ok = wifi_handler_init(&wifi_handler);
#if TRANSPORT_WIFI_DISCOVERY_PORT
    if (ok) {
        discovery_start();
    }
#endif
    fflush(stdout);
    return ok;
}

bool transport_wait_until_connected(void)
{
    while (!wifi_handler_has_clients(&wifi_handler)) {
        wifi_handler_poll(&wifi_handler);
        sleep_ms(10);
    }

    return true;
}

void transport_poll_rx(transport_rx_buffer_t *rx_buffer)
{
    if (!rx_buffer) {
        return;
    }

    rx_buffer->ready = false;
    wifi_handler_poll(&wifi_handler);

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
    wifi_handler_poll(&wifi_handler);
    size_t written = wifi_handler_send_data(&wifi_handler, (const uint8_t*)data, len);
    wifi_handler_poll(&wifi_handler);
    return written;
}
