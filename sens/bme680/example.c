#include <stdio.h>
#include <stdlib.h>
#include "pico/stdlib.h"
#include "pico/stdio_usb.h"

#include "sens/bme680/bme680_i2c.h"


int main(){
    static i2c_rp2_t I2C_USED = {
        .pin_sda = 10,
        .pin_scl = 19,
        .i2c_mod = i2c1,
        .fi2c_khz = 400,
        .init_done = false
    };
    static bme680_i2c_rp2_t sens_device = {
        .i2c_mod = &I2C_USED,
        .adr = BME680_I2C_ADR_HIGH,
        .os_temp = BME680_OS_2X,
        .os_pres = BME680_OS_4X,
        .os_hum = BME680_OS_2X,
        .filter = BME680_FILTER_3,
        .en_gas = true,
        .heater_temp = 320,
        .heater_dur_ms = 150,
        .amb_temp = 25,
        .init_done = false
    };

    // --- Init of Serial COM-Port
    stdio_init_all();
    // Wait until USB is connected
    while(!stdio_usb_connected()){
        sleep_ms(10);
    };
    sleep_ms(1000);

    // Init of device
    scan_i2c_bus_for_device(&I2C_USED);
    BME680_i2c_init(&sens_device);
    printf("BME680 available?: %d\n", BME680_i2c_read_id(&sens_device, true));
    printf("Duration of one measurement: %d ms\n\n", BME680_i2c_get_measurement_duration_ms(&sens_device));

    //Main Loop for communication
    while (true){
        bme680_raw_t raw = BME680_i2c_measure_raw(&sens_device);
        printf("Raw --> T: %lu, P: %lu, H: %u, Gas: 0x%04x (status 0x%02x)\n", (unsigned long)raw.temp_adc,
               (unsigned long)raw.pres_adc, raw.hum_adc, raw.gas_raw, raw.status);

        bme680_int_t data = BME680_i2c_convert_integer(&sens_device, raw);
        printf("T = %.2f °C, P = %.2f hPa, H = %.3f %%RH, Gas = %lu Ohm (valid %d, heater stable %d)\n\n",
               data.temp / 100.0, data.pres / 100.0, data.hum / 1000.0, (unsigned long)data.gas_res,
               data.gas_valid, data.heat_stable);
        sleep_ms(1000);
    };
    return 0;
}
