#include <stdio.h>
#include "pico/stdlib.h"

#include "hal/i2c/i2c.h"
#include "peri/lp873300/lp873300.h"


int main(){
    stdio_init_all();
    sleep_ms(1000);

    // --- I2C0 of the ENv6 base board (GP0: SDA, GP1: SCL)
    static i2c_rp2_t i2c_env6 = {
        .pin_sda = 0,
        .pin_scl = 1,
        .i2c_mod = i2c0,
        .fi2c_khz = 400,
        .avai_devices = 0,
        .init_done = false
    };

    static lp873300_t pmic = {
        .i2c = &i2c_env6,
        .adr = LP873300_I2C_ADDR_DEFAULT,
        .init_done = false
    };

    if(!lp873300_init(&pmic)){
        printf("LP873300 not found\n");
    }

    uint8_t dev_rev = 0, otp_rev = 0;
    lp873300_read_revision(&pmic, &dev_rev, &otp_rev);
    printf("LP873300: DEV_REV = 0x%02x, OTP_REV = 0x%02x\n", dev_rev, otp_rev);

    // --- ENv6 base board: PSU1 = BUCK0, PSU2 = BUCK1, PSU3 = LDO0, PSU4 = LDO1 (the EN pin of the LP873300 is not connected,
    // so the outputs are switched by I2C only). Example for the Lattice iCE40UP5K board: PSU1 = 1.2 V (core), PSU4 = 3.3 V (IO).
    // The outputs are only switched on with ENABLE_OUTPUTS = true: wrong voltages can damage the FPGA board.
    #define ENABLE_OUTPUTS  false
    #define CH_PSU1         LP873300_CH_BUCK0
    #define CH_PSU4         LP873300_CH_LDO1
    lp873300_set_voltage_mv(&pmic, CH_PSU1, 1200);
    lp873300_set_voltage_mv(&pmic, CH_PSU4, 3300);
    lp873300_set_en_pin_control(&pmic, CH_PSU1, false);
    lp873300_set_en_pin_control(&pmic, CH_PSU4, false);
    if(ENABLE_OUTPUTS){
        lp873300_enable_output(&pmic, CH_PSU1, true);
        sleep_ms(2);
        lp873300_enable_output(&pmic, CH_PSU4, true);
    }

    const char *names[LP873300_NUM_CHANNELS] = {"BUCK0", "BUCK1", "LDO0", "LDO1"};
    uint8_t flags[4] = {0};
    lp873300_state_t state;
    while(true){
        for(uint8_t ch = 0; ch < LP873300_NUM_CHANNELS; ch++){
            lp873300_get_output_state(&pmic, ch, &state);
            printf("%s: %4d mV, enabled = %d, power good = %d, current limit = %d\n", names[ch],
                lp873300_get_voltage_mv(&pmic, ch), state.enabled, state.power_good, state.current_limit);
        }
        lp873300_read_and_clear_interrupts(&pmic, flags);
        printf("INT: 0x%02x 0x%02x 0x%02x 0x%02x\n\n", flags[0], flags[1], flags[2], flags[3]);
        sleep_ms(1000);
    }
}
