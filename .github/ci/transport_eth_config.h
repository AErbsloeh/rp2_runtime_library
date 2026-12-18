#ifndef TRANSPORT_ETH_CONFIG_H
#define TRANSPORT_ETH_CONFIG_H

// Configuration of the Ethernet transport (W5500) for the import check, an application provides its own file
#include "hardware/spi.h"

#define TRANSPORT_ETH_SPI               spi0
#define TRANSPORT_ETH_PIN_SCK           2
#define TRANSPORT_ETH_PIN_MOSI          3
#define TRANSPORT_ETH_PIN_MISO          4
#define TRANSPORT_ETH_PIN_CSN           9
#define TRANSPORT_ETH_PIN_RSTN          8
#define TRANSPORT_ETH_PIN_INTN          7
#define TRANSPORT_ETH_SPI_KHZ           31250

#define TRANSPORT_ETH_USE_DHCP          true
#define TRANSPORT_ETH_HOSTNAME          "ci"
#define TRANSPORT_ETH_IP                {192, 168, 1, 50}
#define TRANSPORT_ETH_NETMASK           {255, 255, 255, 0}
#define TRANSPORT_ETH_GATEWAY           {192, 168, 1, 1}
#define TRANSPORT_ETH_PORT              4242
#define TRANSPORT_ETH_MAC_FROM_BOARD_ID true
#define TRANSPORT_ETH_MAC               {0x02, 0x00, 0x00, 0x00, 0x55, 0x00}

#define TRANSPORT_ETH_PACKET_SIZE       8192
#define TRANSPORT_ETH_RX_QUEUE_SIZE     2048
#define TRANSPORT_ETH_USB_WAIT_MS       0

#endif
