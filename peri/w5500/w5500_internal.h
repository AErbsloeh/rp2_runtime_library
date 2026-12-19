#ifndef W5500_INTERNAL_H_
#define W5500_INTERNAL_H_

// Internal definitions shared by w5500_common.c, w5500_tcp.c and w5500_udp.c (not part of the public API)

#include "peri/w5500/w5500_common.h"


// Block select: 0 common registers, 1 + 4 * n socket n registers, 2 + 4 * n TX buffer, 3 + 4 * n RX buffer
#define W5500_SOCKET            0       // The driver uses socket 0 only
#define W5500_NUM_SOCKETS       8
#define W5500_BLOCK_COMMON      0x00
#define W5500_BLOCK_SREG        (1 + 4 * W5500_SOCKET)
#define W5500_BLOCK_TX          (2 + 4 * W5500_SOCKET)
#define W5500_BLOCK_RX          (3 + 4 * W5500_SOCKET)

// Common registers (block 0)
#define W5500_MR                0x0000
#define W5500_GAR               0x0001
#define W5500_SUBR              0x0005
#define W5500_SHAR              0x0009
#define W5500_SIPR              0x000F
#define W5500_SIMR              0x0018
#define W5500_PHYCFGR           0x002E
#define W5500_VERSIONR          0x0039
#define W5500_VERSION           0x04

// Socket registers
#define W5500_Sn_MR             0x0000
#define W5500_Sn_CR             0x0001
#define W5500_Sn_IR             0x0002
#define W5500_Sn_SR             0x0003
#define W5500_Sn_PORT           0x0004
#define W5500_Sn_DIPR           0x000C
#define W5500_Sn_DPORT          0x0010
#define W5500_Sn_RXBUF_SIZE     0x001E
#define W5500_Sn_TXBUF_SIZE     0x001F
#define W5500_Sn_TX_FSR         0x0020
#define W5500_Sn_TX_WR          0x0024
#define W5500_Sn_RX_RSR         0x0026
#define W5500_Sn_RX_RD          0x0028
#define W5500_Sn_IMR            0x002C

#define W5500_Sn_MR_TCP         0x01
#define W5500_Sn_MR_UDP         0x02

#define W5500_CMD_OPEN          0x01
#define W5500_CMD_LISTEN        0x02
#define W5500_CMD_DISCON        0x08
#define W5500_CMD_CLOSE         0x10
#define W5500_CMD_SEND          0x20
#define W5500_CMD_RECV          0x40

#define W5500_IR_CON            0x01
#define W5500_IR_DISCON         0x02
#define W5500_IR_RECV           0x04
#define W5500_IR_TIMEOUT        0x08
#define W5500_IR_SEND_OK        0x10

// Socket states (Sn_SR)
#define W5500_SOCK_CLOSED       0x00
#define W5500_SOCK_INIT         0x13
#define W5500_SOCK_LISTEN       0x14
#define W5500_SOCK_SYNRECV      0x16
#define W5500_SOCK_ESTABLISHED  0x17
#define W5500_SOCK_CLOSE_WAIT   0x1C
#define W5500_SOCK_UDP          0x22

#define W5500_TIMEOUT_US        5000000u


/* Register and buffer access */
void w5500_priv_read(w5500_t *dev, uint8_t block, uint16_t address, uint8_t *data, size_t length);
void w5500_priv_write(w5500_t *dev, uint8_t block, uint16_t address, const uint8_t *data, size_t length);
uint8_t w5500_priv_sreg_read8(w5500_t *dev, uint16_t address);
void w5500_priv_sreg_write8(w5500_t *dev, uint16_t address, uint8_t value);
uint16_t w5500_priv_sreg_read16(w5500_t *dev, uint16_t address);
void w5500_priv_sreg_write16(w5500_t *dev, uint16_t address, uint16_t value);

/* Initialises the chip (SPI, GPIOs, reset, version, buffers, network) and opens the socket with the protocol and dev->port */
bool w5500_priv_init(w5500_t *dev, uint8_t protocol, uint8_t state_expected);

/* Reads link, speed and duplex into dev */
void w5500_priv_update_link(w5500_t *dev);

/* Called by the poll functions: link state and DHCP (lease renewal, new lease after a lost link) */
void w5500_priv_maintain(w5500_t *dev);

/* Writes gateway, subnet, MAC and IP of dev into the W5500 and checks them */
bool w5500_priv_set_network(w5500_t *dev);

/* DHCP client on socket 1 (w5500_dhcp.c): prepare keeps the configured values and clears the IP, start waits for link
   and lease (blocking, W5500_DHCP_TIMEOUT_MS, then configured values), step runs the client without blocking */
void w5500_priv_dhcp_prepare(w5500_t *dev);
bool w5500_priv_dhcp_start(w5500_t *dev);
void w5500_priv_dhcp_step(w5500_t *dev);

/* Discovery responder on socket 2 (w5500_discovery.c): answers the datagrams of dev->discovery_port (without blocking,
   checked every 50 ms) */
void w5500_priv_discovery_step(w5500_t *dev);

/* Socket: state, command (waits until the W5500 has taken it), open, close */
uint8_t w5500_priv_status(w5500_t *dev);
bool w5500_priv_command(w5500_t *dev, uint8_t command);
bool w5500_priv_open(w5500_t *dev, uint8_t protocol, uint8_t state_expected);
void w5500_priv_close(w5500_t *dev);

/* Receiving with INTn: returns false if no new data can be there and the connection is unchanged (INTn high and
   nothing left), without SPI access.
   Otherwise it clears the RECV interrupt (before the RX size is read, so newer data sets it again) and returns true.
   Without INTn it always returns true (polling). */
bool w5500_priv_rx_check(w5500_t *dev);

/* Socket: received bytes in the RX buffer, free bytes in the TX buffer */
uint16_t w5500_priv_rx_size(w5500_t *dev);
uint16_t w5500_priv_tx_free(w5500_t *dev);

/* Writes data into the TX buffer at the write pointer and moves the pointer */
void w5500_priv_write_tx(w5500_t *dev, const uint8_t *data, uint16_t length);

/* Sends the TX buffer and waits for SEND_OK (false on timeout or closed socket) */
bool w5500_priv_send_and_wait(w5500_t *dev);

/* Reads data from the RX buffer at the read pointer plus offset (without moving the pointer) */
void w5500_priv_read_rx(w5500_t *dev, uint16_t offset, uint8_t *data, uint16_t length);

/* Moves the RX read pointer and confirms the reading (RECV) */
void w5500_priv_consume_rx(w5500_t *dev, uint16_t length);


#endif
