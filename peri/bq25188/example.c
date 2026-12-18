#include <stdio.h>
#include "pico/stdlib.h"

#include "hal/i2c/i2c.h"
#include "peri/bq25188/bq25188.h"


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

    // --- Charger: 4.2 V, 200 mA charge current, 500 mA from USB, watchdog disabled
    static bq25188_t charger = {
        .i2c = &i2c_env6,
        .adr = BQ25188_I2C_ADDR_DEFAULT,
        .vbat_reg_mv = 4200,
        .ichg_ma = 200,
        .ilim = BQ25188_ILIM_500MA,
        .watchdog = BQ25188_WATCHDOG_DISABLED,
        .charging_enable = true,
        .init_done = false
    };

    if(bq25188_init(&charger)){
        printf("Init of BQ25188 done\n");
    } else {
        printf("Init of BQ25188 failed (device ID: 0x%02x)\n", bq25188_get_device_id(&charger));
    }

    const char *chg_state[4] = {"not charging", "constant current", "constant voltage", "done"};
    bq25188_status_t status;
    while(true){
        if(bq25188_get_status(&charger, &status)){
            printf("State: %s, VIN good = %d, VIN OVP = %d, BAT UVLO = %d, TS = %d, ILIM = %d, TREG = %d, FLAG0 = 0x%02x\n",
                chg_state[status.charge_state], status.vin_power_good, status.vin_ovp, status.bat_uvlo,
                status.ts_state, status.ilim_active, status.thermal_reg_active, status.flag0);
        } else {
            printf("Reading the status failed\n");
        }
        sleep_ms(1000);
    }
}
