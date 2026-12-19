#ifndef TRANSPORT_BT_CONFIG_H_
#define TRANSPORT_BT_CONFIG_H_

// Template of rp2_runtime_library (hal/transport/config): CMake copies it into the folder of the program, if the
// program links the transport and has no own file. Adapt the copy, it is never overwritten.

// Bluetooth Classic (serial port profile), only needed for the transport backend bt

// Name of the device ("00:00:00:00:00:00" is replaced by the Bluetooth address) and PIN of the pairing
#define TRANSPORT_BT_DEVICE_NAME "PICO RP2 00:00:00:00:00:00"
#define TRANSPORT_BT_PIN "0000"
#define TRANSPORT_BT_RFCOMM_CHANNEL 1
#define TRANSPORT_BT_RX_QUEUE_SIZE 2048

// Pins of the radio chip CYW43439 (GPIO numbers of the RP2), set at runtime before the init. Default: Pico W, Pico 2 W
// (nothing to change). Raspberry Pi Radio Module 2 on an own design: the GPIOs of WL_ON, DIO, CLK and CS (DATA, CLOCK in
// the same GPIO bank: both < 32 or both >= 16 on the RP2350B).
// A board without own CYW43 (e.g. pico, pico2 with the RM2) needs PICO_CYW43_SUPPORTED=1 before pico_sdk_init().
#define TRANSPORT_BT_GPIO_REG_ON 23
#define TRANSPORT_BT_GPIO_DATA 24
#define TRANSPORT_BT_GPIO_CLOCK 29
#define TRANSPORT_BT_GPIO_CS 25
// #define TRANSPORT_BT_PIO_CLOCK_DIV_INT 3   // divider of the PIO clock (default 2), 3 if the module does not start

#endif
