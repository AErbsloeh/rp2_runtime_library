#ifndef W5500_COMMON_H_
#define W5500_COMMON_H_


#include "hal/spi/spi.h"


// Driver for the Ethernet controller W5500 from WIZnet (e.g. module WIZ850io) without external libraries
// More informations on: https://docs.wiznet.io/Product/Chip/Ethernet/W5500 (datasheet, register map)
// Usage: include either peri/w5500/w5500_tcp.h (TCP server) or peri/w5500/w5500_udp.h (UDP) and link peri_w5500_tcp
// or peri_w5500_udp. This header only holds the definitions both have in common.
// The driver uses one hardware socket (socket 0) with the whole buffer memory of the W5500 (up to 16 kB per direction).
// SPI: mode 0 or 3, MSB first, up to 33 MHz (with short wires).
// ================================= DEFINITIONS =================================
#define W5500_GPIO_UNUSED           255
#define W5500_PACKET_SIZE_MAX       16384   // Buffer memory of the W5500 per direction (bytes)


/*! \brief Struct for configuring and using the Ethernet controller W5500
*
* Configuration (set by the user before the init function):
* \param spi            Pointer to the SPI handler (mode 0, MSB first)
* \param gpio_csn       GPIO number of the chip select line (active low)
* \param gpio_rstn      GPIO number of the reset line (active low, W5500_GPIO_UNUSED: software reset)
* \param gpio_intn      GPIO number of the interrupt line (active low): the driver only reads the RX buffer over SPI when INTn
*                       signals new data or a closed connection. W5500_GPIO_UNUSED: not connected, the driver polls over SPI
* \param mac            MAC address (use a locally administered address, e.g. 02:xx:xx:xx:xx:xx)
* \param ip             IPv4 address of the device
* \param subnet         Subnet mask
* \param gateway        IPv4 address of the gateway
* \param port           Local port (TCP: port of the server, UDP: receiving port)
* \param packet_size    TX and RX buffer size in bytes (1024, 2048, 4096, 8192 or 16384; 0: 16384). It is the largest amount
*                       of data the W5500 takes at once, larger data is sent in several parts. UDP: maximum datagram size.
*
* State (written by the driver, read only for the user):
* \param init_done      Boolean if the initialization is done
* \param link_up        Boolean if the Ethernet cable is connected (link to the switch or computer)
* \param speed_100mbit  Speed of the link (true: 100 Mbit/s, false: 10 Mbit/s)
* \param full_duplex    Duplex mode of the link
* \param connected      TCP: a client is connected, UDP: socket is open and the link is up
* \param remote_ip      TCP: IPv4 address of the connected client, UDP: destination of w5500_udp_send (set by w5500_udp_recv to the sender)
* \param remote_port    Port of the remote station (see remote_ip)
* \param rx_pending     Internal: data is left in the RX buffer (INTn only signals new data)
*/
typedef struct {
    spi_rp2_t *spi;
    uint8_t gpio_csn;
    uint8_t gpio_rstn;
    uint8_t gpio_intn;
    uint8_t mac[6];
    uint8_t ip[4];
    uint8_t subnet[4];
    uint8_t gateway[4];
    uint16_t port;
    uint16_t packet_size;
    // Feedback values
    bool init_done;
    bool link_up;
    bool speed_100mbit;
    bool full_duplex;
    bool connected;
    uint8_t remote_ip[4];
    uint16_t remote_port;
    bool rx_pending;
} w5500_t;


// ================================= FUNCTIONS =================================
/*! \brief Function for reading the version register (W5500: 0x04), e.g. for checking the wiring if the init fails
* \param dev        Pointer to the device configuration
* \return           Content of the version register
*/
uint8_t w5500_get_version(w5500_t *dev);


#endif
