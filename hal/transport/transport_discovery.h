#ifndef TRANSPORT_DISCOVERY_H_
#define TRANSPORT_DISCOVERY_H_

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "pico/unique_id.h"

// Discovery of the devices in the network (Ethernet and WiFi transport): the host sends the request as UDP broadcast to
// TRANSPORT_DISCOVERY_PORT, each device answers to the sender with one line of text:
//   RP2RT;v=1;transport=tcp;link=eth;ip=192.168.1.50;port=4242;mac=02:00:00:00:55:00;id=E6614103E7452F2A;name=rp2-runtime
// transport: tcp or udp (protocol of the data connection), link: eth (W5500) or wifi, id: unique board ID (flash chip)
// The Python API reads it with discover_devices() (api/src/_discovery.py of rp2_runtime_example).
#define TRANSPORT_DISCOVERY_DEFAULT_PORT    4243
#define TRANSPORT_DISCOVERY_REQUEST         "RP2RT?"
#define TRANSPORT_DISCOVERY_ANSWER_MAX      200


/*! \brief Checks if a received datagram is the discovery request
* \param data       Received bytes
* \param length     Number of received bytes
* \return           true if it is the request
*/
static inline bool transport_discovery_is_request(const uint8_t *data, size_t length)
{
    size_t len_request = sizeof(TRANSPORT_DISCOVERY_REQUEST) - 1;
    return length >= len_request && memcmp(data, TRANSPORT_DISCOVERY_REQUEST, len_request) == 0;
}

/*! \brief Builds the answer to the discovery request
* \param answer     Buffer for the answer (TRANSPORT_DISCOVERY_ANSWER_MAX bytes)
* \param size       Size of the buffer
* \param transport  "tcp" or "udp"
* \param link       "eth" or "wifi"
* \param ip         IPv4 address of the device
* \param port       Port of the data connection
* \param mac        MAC address (6 bytes)
* \param hostname   Name of the device (NULL: empty)
* \return           Length of the answer (without terminating zero), 0 if it does not fit
*/
static inline size_t transport_discovery_build(char *answer, size_t size, const char *transport, const char *link,
                                               const uint8_t ip[4], uint16_t port, const uint8_t mac[6], const char *hostname)
{
    char board_id[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
    pico_get_unique_board_id_string(board_id, sizeof(board_id));
    int length = snprintf(answer, size,
                          "RP2RT;v=1;transport=%s;link=%s;ip=%u.%u.%u.%u;port=%u;mac=%02x:%02x:%02x:%02x:%02x:%02x;id=%s;name=%s",
                          transport, link, ip[0], ip[1], ip[2], ip[3], port, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
                          board_id, hostname ? hostname : "");
    return (length > 0 && (size_t)length < size) ? (size_t)length : 0;
}

#endif
