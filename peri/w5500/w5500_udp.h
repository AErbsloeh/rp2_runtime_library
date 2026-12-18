#ifndef W5500_UDP_H_
#define W5500_UDP_H_


#include "peri/w5500/w5500_common.h"


// UDP on the W5500: the RP2xxx receives datagrams on dev->port and sends datagrams to dev->remote_ip / remote_port.
// w5500_udp_recv sets remote_ip / remote_port to the sender, so w5500_udp_send answers it.
// Usage (CMake: link peri_w5500_udp):
//     w5500_t eth = {.spi = &spi, .gpio_csn = 9, .gpio_rstn = 8, .gpio_intn = 7, .mac = {...}, .ip = {...},
//                    .subnet = {...}, .gateway = {...}, .port = 5000, .packet_size = 2048};
//     w5500_udp_init(&eth);
//     while(true){
//         w5500_udp_poll(&eth);           // updates eth.link_up, eth.speed_100mbit, eth.full_duplex, eth.connected
//         int32_t n = w5500_udp_recv(&eth, buffer, sizeof(buffer));
//         if(n > 0){
//             w5500_udp_send(&eth, buffer, n);
//         }
//     }


/*! \brief Function for initialising the W5500 and opening the UDP socket: SPI, GPIOs, reset, version check,
*          buffers (packet_size), network configuration (mac, ip, subnet, gateway) and socket on dev->port
* \param dev        Pointer to the device configuration (remote_ip / remote_port: destination for w5500_udp_send, can be set later)
* \return           Boolean if the device was found and the socket is open
*/
bool w5500_udp_init(w5500_t *dev);


/*! \brief Function for updating the state (call it regularly): link, speed, duplex. The socket is opened again if it was closed.
* \param dev        Pointer to the device configuration
* \return           Boolean if the socket is open and the link is up (same as dev->connected)
*/
bool w5500_udp_poll(w5500_t *dev);


/*! \brief Function for sending a datagram to dev->remote_ip / dev->remote_port
* \param dev        Pointer to the device configuration
* \param data       Array with the data
* \param length     Number of bytes (maximum: packet_size; recommended: up to 1472 bytes, which fits into one Ethernet frame)
* \return           Number of sent bytes or -1 on error
*/
int32_t w5500_udp_send(w5500_t *dev, const uint8_t *data, size_t length);


/*! \brief Function for reading one received datagram (does not wait), sets dev->remote_ip / remote_port to the sender
* \param dev        Pointer to the device configuration
* \param data       Array for the data (a longer datagram is truncated, the rest is discarded)
* \param max_length Size of the array
* \return           Number of read bytes (0: no datagram) or -1 if the socket is not open
*/
int32_t w5500_udp_recv(w5500_t *dev, uint8_t *data, size_t max_length);


/*! \brief Function for closing the UDP socket (w5500_udp_init opens it again)
* \param dev        Pointer to the device configuration
*/
void w5500_udp_close(w5500_t *dev);


#endif
