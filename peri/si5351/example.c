#include <stdio.h>
#include "pico/stdlib.h"

#include "hal/i2c/i2c.h"
#include "peri/si5351/si5351.h"


int main(){
    stdio_init_all();
    sleep_ms(1000);

    // --- I2C0 of the ENv6 base board (GP0: SDA, GP1: SCL)
    static i2c_rp2_t i2c_dev = {
        .pin_sda = 0,
        .pin_scl = 1,
        .i2c_mod = i2c0,
        .fi2c_khz = 400,
        .avai_devices = 0,
        .init_done = false
    };

    // --- Clock generator on the ENv6 FPGA boards (address 0x61, 25 MHz crystal, enable line MCU-FPGA_EN_OSC on GP11)
    // Please check the polarity of the enable line on your board (OEB pin of the Si5351A: active low)
    static si5351_t clkgen = {
        .i2c = &i2c_dev,
        .adr = SI5351_I2C_ADDR_A0_HIGH,
        .xtal_freq_hz = 25000000,
        .xtal_load = SI5351_XTAL_LOAD_10PF,
        .gpio_oe = 11,
        .oe_active_low = true,
        .pll_freq_hz = {0, 0},
        .init_done = false
    };

    if(!si5351_init(&clkgen)){
        printf("Init of Si5351A failed\n");
    }

    // CLK0: system clock of the FPGA with 12 MHz (integer mode, PLLA)
    si5351_set_frequency(&clkgen, 0, SI5351_PLLA, 12000000);
    si5351_set_drive_strength(&clkgen, 0, SI5351_DRIVE_8MA);
    si5351_enable_output(&clkgen, 0, true);

    // CLK7 (test point): 1 MHz from PLLB with 800 MHz
    si5351_set_pll_frequency(&clkgen, SI5351_PLLB, 800000000);
    si5351_set_output_frequency(&clkgen, 7, SI5351_PLLB, 1000000);
    si5351_enable_output(&clkgen, 7, true);

    si5351_set_output_enable_pin(&clkgen, true);

    uint8_t status = 0;
    while(true){
        si5351_read_status(&clkgen, &status);
        printf("Si5351A status: 0x%02x (SYS_INIT = %d, LOL_B = %d, LOL_A = %d, LOS = %d), PLLA = %lu Hz, PLLB = %lu Hz\n", status,
            (status >> 7) & 1, (status >> 6) & 1, (status >> 5) & 1, (status >> 4) & 1,
            (unsigned long)clkgen.pll_freq_hz[0], (unsigned long)clkgen.pll_freq_hz[1]);
        sleep_ms(1000);
    }
}
