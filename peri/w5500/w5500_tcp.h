#ifndef W5500_TCP_H_
#define W5500_TCP_H_


#include "peri/w5500/w5500_common.h"


// TCP server on the W5500: the RP2xxx waits on dev->port, one client (e.g. the host computer) can connect.
// Usage (CMake: link peri_w5500_tcp):
//     w5500_t eth = {.spi = &spi, .gpio_csn = 9, .gpio_rstn = 8, .gpio_intn = 7, .mac = {...}, .ip = {...},
//                    .subnet = {...}, .gateway = {...}, .port = 5000, .packet_size = 16384};
//     w5500_tcp_init(&eth);
//     while(true){
//         if(w5500_tcp_poll(&eth)){       // updates eth.link_up, eth.speed_100mbit, eth.full_duplex, eth.connected
//             int32_t n = w5500_tcp_recv(&eth, buffer, sizeof(buffer));
//             w5500_tcp_send(&eth, buffer, n);
//         }
//     }


/*! \brief Function for initialising the W5500 and starting the TCP server: SPI, GPIOs, reset, version check,
*          buffers (packet_size), network configuration (mac, ip, subnet, gateway) and server on dev->port
* \param dev        Pointer to the device configuration
* \return           Boolean if the device was found and the server is running
*/
bool w5500_tcp_init(w5500_t *dev);


/*! \brief Function for updating the state (call it regularly): link, speed, duplex and connection. A closed
*          connection is cleaned up and the server waits for the next client.
* \param dev        Pointer to the device configuration
* \return           Boolean if a client is connected (same as dev->connected)
*/
bool w5500_tcp_poll(w5500_t *dev);


/*! \brief Function for sending data to the client, blocks until the W5500 has sent everything (larger data than
*          packet_size is sent in several parts)
* \param dev        Pointer to the device configuration
* \param data       Array with the data
* \param length     Number of bytes
* \return           Number of sent bytes or -1 on error (no client, timeout)
*/
int32_t w5500_tcp_send(w5500_t *dev, const uint8_t *data, size_t length);


/*! \brief Function for reading received data (does not wait)
* \param dev        Pointer to the device configuration
* \param data       Array for the data
* \param max_length Size of the array
* \return           Number of read bytes (0: no data yet) or -1 if no client is connected
*/
int32_t w5500_tcp_recv(w5500_t *dev, uint8_t *data, size_t max_length);


/*! \brief Function for getting the number of received bytes which can be read
* \param dev        Pointer to the device configuration
* \return           Number of bytes
*/
uint16_t w5500_tcp_available(w5500_t *dev);


/*! \brief Function for closing the connection to the client, the server waits for the next client
* \param dev        Pointer to the device configuration
*/
void w5500_tcp_disconnect(w5500_t *dev);


#endif
