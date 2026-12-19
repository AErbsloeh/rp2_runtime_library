#ifndef TRANSPORT_WIFI_CONFIG_H_
#define TRANSPORT_WIFI_CONFIG_H_

// Template of rp2_runtime_library (hal/transport/config): CMake copies it into the folder of the program, if the
// program links the transport and has no own file. Adapt the copy, it is never overwritten.

#include "pico/cyw43_arch.h"
#include <stddef.h>

#define TRANSPORT_WIFI_SSID "YOUR_WIFI_SSID"
#define TRANSPORT_WIFI_PASSWORD "YOUR_WIFI_PASSWORD"

#define TRANSPORT_WIFI_HOSTNAME "rb2-runtime"
#define TRANSPORT_WIFI_PORT 4242
#define TRANSPORT_WIFI_COUNTRY CYW43_COUNTRY_GERMANY
#define TRANSPORT_WIFI_USE_DHCP true

#define TRANSPORT_WIFI_STATIC_IP NULL
#define TRANSPORT_WIFI_NETMASK NULL
#define TRANSPORT_WIFI_GATEWAY NULL

#define TRANSPORT_WIFI_RX_QUEUE_SIZE 2048

// Pins of the radio chip CYW43439 (GPIO numbers of the RP2), set at runtime before the init. Default: Pico W, Pico 2 W
// (nothing to change). Raspberry Pi Radio Module 2 on an own design: the GPIOs of WL_ON, DIO, CLK and CS (DATA, CLOCK in
// the same GPIO bank: both < 32 or both >= 16 on the RP2350B).
#define TRANSPORT_WIFI_GPIO_REG_ON 23
#define TRANSPORT_WIFI_GPIO_DATA 24
#define TRANSPORT_WIFI_GPIO_CLOCK 29
#define TRANSPORT_WIFI_GPIO_CS 25
// #define TRANSPORT_WIFI_PIO_CLOCK_DIV_INT 3   // divider of the PIO clock (default 2), 3 if the module does not start

// Discovery: the device answers the search of the Python API / run_api (UDP broadcast) on this port, 0: off
#define TRANSPORT_WIFI_DISCOVERY_PORT 4243

#endif
