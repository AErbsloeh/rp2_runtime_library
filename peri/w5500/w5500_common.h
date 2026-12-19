#ifndef W5500_COMMON_H_
#define W5500_COMMON_H_


#include "hal/spi/spi.h"


// Driver for the Ethernet controller W5500 from WIZnet (e.g. module WIZ850io) without external libraries
// More informations on: https://docs.wiznet.io/Product/Chip/Ethernet/W5500 (datasheet, register map)
// Usage: include either peri/w5500/w5500_tcp.h (TCP server) or peri/w5500/w5500_udp.h (UDP) and link peri_w5500_tcp
// or peri_w5500_udp. This header only holds the definitions both have in common.
// The driver uses one hardware socket (socket 0) for the data with the whole buffer memory of the W5500 (up to 16 kB per direction),
// with DHCP socket 1 (2 kB) and with the discovery responder socket 2 (1 kB), then the data gets at most 8 kB.
// SPI: mode 0 or 3, MSB first, up to 33 MHz (with short wires).
// ================================= DEFINITIONS =================================
#define W5500_GPIO_UNUSED           255
#define W5500_PACKET_SIZE_MAX       16384   // Buffer memory of the W5500 per direction (bytes)
#define W5500_PACKET_SIZE_DHCP_MAX  8192    // With DHCP (socket 1: 2 kB) or discovery (socket 2: 1 kB) at most 8 kB for the data
#ifndef W5500_DHCP_TIMEOUT_MS
#define W5500_DHCP_TIMEOUT_MS       6000    // Waiting time for link and DHCP lease, after it the configured values are used
#endif




/*! \brief Struct for configuring and using the Ethernet controller W5500
*
* Configuration (set by the user before the init function):
* \param spi            Pointer to the SPI handler (mode 0, MSB first)
* \param gpio_csn       GPIO number of the chip select line (active low)
* \param gpio_rstn      GPIO number of the reset line (active low, W5500_GPIO_UNUSED: software reset)
* \param gpio_intn      GPIO number of the interrupt line (active low): the driver only reads the RX buffer over SPI when INTn
*                       signals new data or a closed connection. W5500_GPIO_UNUSED: not connected, the driver polls over SPI
* \param mac            MAC address (use a locally administered address, e.g. 02:xx:xx:xx:xx:xx)
* \param ip             IPv4 address of the device (with DHCP: used if no DHCP server answers, the driver writes the address
*                       of the lease into it)
* \param subnet         Subnet mask (with DHCP: see ip)
* \param gateway        IPv4 address of the gateway (with DHCP: see ip)
* \param port           Local port (TCP: port of the server, UDP: receiving port)
* \param packet_size    TX and RX buffer size in bytes (1024, 2048, 4096, 8192 or 16384; 0: largest). It is the largest amount
*                       of data the W5500 takes at once, larger data is sent in several parts. UDP: maximum datagram size.
*                       With DHCP at most 8192 (larger values are reduced).
* \param use_dhcp       Get ip, subnet and gateway from a DHCP server (e.g. the router), only for one W5500 per firmware. The init waits up to
*                       W5500_DHCP_TIMEOUT_MS, without answer it uses the configured values and tries again in the background.
*                       The lease is renewed by the poll function. After a lost link (other cable / network), DHCP starts again.
* \param hostname       Name of the device for the DHCP server, e.g. shown in the device list of the router (NULL: "w5500")
* \param discovery_port Port of the discovery responder (socket 2, UDP, also receives broadcasts), 0: off. With it, packet_size
*                       is at most 8192 (like with DHCP)
* \param discovery_answer Function which gets each datagram of the discovery port and writes the answer (returns its length,
*                       0: no answer), the driver sends it to the sender. Called by the poll functions. NULL: off
*
* State (written by the driver, read only for the user):
* \param init_done      Boolean if the initialization is done
* \param link_up        Boolean if the Ethernet cable is connected (link to the switch or computer)
* \param speed_100mbit  Speed of the link (true: 100 Mbit/s, false: 10 Mbit/s)
* \param full_duplex    Duplex mode of the link
* \param connected      TCP: a client is connected, UDP: socket is open and the link is up
* \param remote_ip      TCP: IPv4 address of the connected client, UDP: destination of w5500_udp_send (set by w5500_udp_recv to the sender)
* \param remote_port    Port of the remote station (see remote_ip)
* \param dhcp_bound     With DHCP: true if ip, subnet and gateway come from a DHCP lease, false: configured values
* \param dhcp_lease_s   Duration of the DHCP lease in seconds
* \param rx_pending     Internal: data is left in the RX buffer (INTn only signals new data)
*/
typedef struct w5500_s w5500_t;

struct w5500_s {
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
    bool use_dhcp;
    const char *hostname;
    uint16_t discovery_port;
    size_t (*discovery_answer)(w5500_t *dev, const uint8_t *request, size_t length, char *answer, size_t size);
    // Feedback values
    bool init_done;
    bool link_up;
    bool speed_100mbit;
    bool full_duplex;
    bool connected;
    uint8_t remote_ip[4];
    uint16_t remote_port;
    bool dhcp_bound;
    uint32_t dhcp_lease_s;
    bool rx_pending;
};


// ================================= FUNCTIONS =================================
/*! \brief Function for reading the version register (W5500: 0x04), e.g. for checking the wiring if the init fails
* \param dev        Pointer to the device configuration
* \return           Content of the version register
*/
uint8_t w5500_get_version(w5500_t *dev);


#endif
