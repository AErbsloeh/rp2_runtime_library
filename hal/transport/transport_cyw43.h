#ifndef TRANSPORT_CYW43_H_
#define TRANSPORT_CYW43_H_

// Pins and PIO clock of the radio chip CYW43439 (Pico W, Pico 2 W, Raspberry Pi Radio Module 2) for the transports wifi
// and bt. The values come from the config header of the application (transport_wifi_config.h, transport_bt_config.h)
// and are set at runtime before the init of the chip (CYW43_PIN_WL_DYNAMIC and CYW43_PIO_CLOCK_DIV_DYNAMIC, set by
// hal_transport_wifi and hal_transport_bt, needs pico SDK 2.1 or newer). Reference design (Pico W, Pico 2 W, RM2):
// REG_ON 23, DATA_OUT / DATA_IN / HOST_WAKE 24 (one data pin of the module), CLOCK 29, CS 25, PIO clock divider 2.
// DATA_OUT, DATA_IN and CLOCK have to be in the same GPIO bank (all < 32 or all >= 16 on the RP2350B).

#include "pico/cyw43_driver.h"
#include "pico/error.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
    uint reg_on;
    uint data_out;
    uint data_in;
    uint host_wake;
    uint clock;
    uint cs;
    uint32_t clock_div_int;   // integer part of the PIO clock divider (e.g. 3 if a module does not start)
    uint8_t clock_div_frac8;  // fractional part in 1/256
} transport_cyw43_config_t;

// Sets the pins and the PIO clock divider of the CYW43, call it before cyw43_arch_init(), false: invalid pins
static inline bool transport_cyw43_configure(const transport_cyw43_config_t *config)
{
#if CYW43_PIN_WL_DYNAMIC
    uint pins[CYW43_PIN_INDEX_WL_COUNT] = {
        [CYW43_PIN_INDEX_WL_REG_ON] = config->reg_on,
        [CYW43_PIN_INDEX_WL_DATA_OUT] = config->data_out,
        [CYW43_PIN_INDEX_WL_DATA_IN] = config->data_in,
        [CYW43_PIN_INDEX_WL_HOST_WAKE] = config->host_wake,
        [CYW43_PIN_INDEX_WL_CLOCK] = config->clock,
        [CYW43_PIN_INDEX_WL_CS] = config->cs,
    };
    if (cyw43_set_pins_wl(pins) != PICO_OK) {
        printf("CYW43: invalid pins (REG_ON %u, DATA_OUT %u, DATA_IN %u, HOST_WAKE %u, CLOCK %u, CS %u)\n",
               config->reg_on, config->data_out, config->data_in, config->host_wake, config->clock, config->cs);
        return false;
    }
#endif
#if CYW43_PIO_CLOCK_DIV_DYNAMIC
    cyw43_set_pio_clkdiv_int_frac8(config->clock_div_int, config->clock_div_frac8);
#endif
    (void)config;
    return true;
}

// Defaults of the config headers: pins of the reference design
#define TRANSPORT_CYW43_DEFAULT_GPIO_REG_ON 23
#define TRANSPORT_CYW43_DEFAULT_GPIO_DATA 24
#define TRANSPORT_CYW43_DEFAULT_GPIO_CLOCK 29
#define TRANSPORT_CYW43_DEFAULT_GPIO_CS 25
#define TRANSPORT_CYW43_DEFAULT_PIO_CLOCK_DIV_INT 2
#define TRANSPORT_CYW43_DEFAULT_PIO_CLOCK_DIV_FRAC8 0

#endif
