#include "sens/bme680/bme680_compensation.h"
#include <stddef.h>


// Index of the parameters in the calibration data (COEFF1 from 0x8A, COEFF2 from 0xE1, COEFF3 from 0x00)
#define IDX_T2_LSB          0
#define IDX_T2_MSB          1
#define IDX_T3              2
#define IDX_P1_LSB          4
#define IDX_P1_MSB          5
#define IDX_P2_LSB          6
#define IDX_P2_MSB          7
#define IDX_P3              8
#define IDX_P4_LSB          10
#define IDX_P4_MSB          11
#define IDX_P5_LSB          12
#define IDX_P5_MSB          13
#define IDX_P7              14
#define IDX_P6              15
#define IDX_P8_LSB          18
#define IDX_P8_MSB          19
#define IDX_P9_LSB          20
#define IDX_P9_MSB          21
#define IDX_P10             22
#define IDX_H2_MSB          23
#define IDX_H2_LSB          24
#define IDX_H1_LSB          24
#define IDX_H1_MSB          25
#define IDX_H3              26
#define IDX_H4              27
#define IDX_H5              28
#define IDX_H6              29
#define IDX_H7              30
#define IDX_T1_LSB          31
#define IDX_T1_MSB          32
#define IDX_GH2_LSB         33
#define IDX_GH2_MSB         34
#define IDX_GH1             35
#define IDX_GH3             36
#define IDX_RES_HEAT_VAL    37
#define IDX_RES_HEAT_RANGE  39
#define IDX_RANGE_SW_ERR    41


static uint16_t concat(uint8_t msb, uint8_t lsb){
    return (uint16_t)(((uint16_t)msb << 8) | lsb);
}


void BME680_decode_calibration(bme680_calib_t *calib, const uint8_t raw[BME680_CALIB_LEN]){
    calib->par_t1 = concat(raw[IDX_T1_MSB], raw[IDX_T1_LSB]);
    calib->par_t2 = (int16_t)concat(raw[IDX_T2_MSB], raw[IDX_T2_LSB]);
    calib->par_t3 = (int8_t)raw[IDX_T3];
    calib->par_p1 = concat(raw[IDX_P1_MSB], raw[IDX_P1_LSB]);
    calib->par_p2 = (int16_t)concat(raw[IDX_P2_MSB], raw[IDX_P2_LSB]);
    calib->par_p3 = (int8_t)raw[IDX_P3];
    calib->par_p4 = (int16_t)concat(raw[IDX_P4_MSB], raw[IDX_P4_LSB]);
    calib->par_p5 = (int16_t)concat(raw[IDX_P5_MSB], raw[IDX_P5_LSB]);
    calib->par_p6 = (int8_t)raw[IDX_P6];
    calib->par_p7 = (int8_t)raw[IDX_P7];
    calib->par_p8 = (int16_t)concat(raw[IDX_P8_MSB], raw[IDX_P8_LSB]);
    calib->par_p9 = (int16_t)concat(raw[IDX_P9_MSB], raw[IDX_P9_LSB]);
    calib->par_p10 = raw[IDX_P10];
    calib->par_h1 = (uint16_t)(((uint16_t)raw[IDX_H1_MSB] << 4) | (raw[IDX_H1_LSB] & 0x0F));
    calib->par_h2 = (uint16_t)(((uint16_t)raw[IDX_H2_MSB] << 4) | (raw[IDX_H2_LSB] >> 4));
    calib->par_h3 = (int8_t)raw[IDX_H3];
    calib->par_h4 = (int8_t)raw[IDX_H4];
    calib->par_h5 = (int8_t)raw[IDX_H5];
    calib->par_h6 = raw[IDX_H6];
    calib->par_h7 = (int8_t)raw[IDX_H7];
    calib->par_gh1 = (int8_t)raw[IDX_GH1];
    calib->par_gh2 = (int16_t)concat(raw[IDX_GH2_MSB], raw[IDX_GH2_LSB]);
    calib->par_gh3 = (int8_t)raw[IDX_GH3];
    calib->res_heat_range = (raw[IDX_RES_HEAT_RANGE] & 0x30) >> 4;
    calib->res_heat_val = (int8_t)raw[IDX_RES_HEAT_VAL];
    calib->range_sw_err = (int8_t)(raw[IDX_RANGE_SW_ERR] & 0xF0) / 16;    // signed upper nibble
}


int32_t BME680_calc_temperature(const bme680_calib_t *calib, uint32_t temp_adc, int32_t *t_fine){
    int64_t var1 = ((int32_t)temp_adc >> 3) - ((int32_t)calib->par_t1 << 1);
    int64_t var2 = (var1 * (int32_t)calib->par_t2) >> 11;
    int64_t var3 = ((var1 >> 1) * (var1 >> 1)) >> 12;
    var3 = (var3 * ((int32_t)calib->par_t3 * 16)) >> 14;
    int32_t fine = (int32_t)(var2 + var3);
    if(t_fine != NULL){
        *t_fine = fine;
    }
    return ((fine * 5) + 128) >> 8;
}


uint32_t BME680_calc_pressure(const bme680_calib_t *calib, uint32_t pres_adc, int32_t t_fine){
    // formula of the datasheet, intermediate values in 64 bit (no overflow, also for raw values outside of the sensor range)
    int64_t var1 = ((int64_t)t_fine >> 1) - 64000;
    int64_t var2 = ((((var1 >> 2) * (var1 >> 2)) >> 11) * calib->par_p6) >> 2;
    var2 = var2 + ((var1 * calib->par_p5) * 2);
    var2 = (var2 >> 2) + ((int64_t)calib->par_p4 * 65536);
    var1 = (((((var1 >> 2) * (var1 >> 2)) >> 13) * ((int64_t)calib->par_p3 * 32)) >> 3) + ((calib->par_p2 * var1) >> 1);
    var1 = var1 >> 18;
    var1 = ((32768 + var1) * calib->par_p1) >> 15;
    if(var1 == 0){
        return 0;   // no valid calibration
    }
    // product in 32 bit unsigned like in the datasheet (fits for pres_adc in the valid range of the sensor)
    int64_t pressure = (int32_t)((uint32_t)(1048576 - (int64_t)pres_adc - (var2 >> 12)) * 3125u);
    if(pressure >= 0x40000000){
        pressure = (pressure / var1) * 2;
    } else {
        pressure = (pressure * 2) / var1;
    }
    var1 = (calib->par_p9 * (((pressure >> 3) * (pressure >> 3)) >> 13)) >> 12;
    var2 = ((pressure >> 2) * calib->par_p8) >> 13;
    int64_t var3 = ((pressure >> 8) * (pressure >> 8) * (pressure >> 8) * calib->par_p10) >> 17;
    pressure = pressure + ((var1 + var2 + var3 + ((int64_t)calib->par_p7 * 128)) >> 4);
    return (uint32_t)pressure;
}


uint32_t BME680_calc_humidity(const bme680_calib_t *calib, uint16_t hum_adc, int32_t t_fine){
    // formula of the datasheet, intermediate values in 64 bit (no overflow, also for raw values outside of the sensor range)
    int64_t temp_scaled = (((int64_t)t_fine * 5) + 128) >> 8;
    int64_t var1 = ((int64_t)hum_adc - ((int64_t)calib->par_h1 * 16)) - (((temp_scaled * calib->par_h3) / 100) >> 1);
    int64_t var2 = (calib->par_h2 * (((temp_scaled * calib->par_h4) / 100)
                   + (((temp_scaled * ((temp_scaled * calib->par_h5) / 100)) >> 6) / 100) + (1 << 14))) >> 10;
    int64_t var3 = var1 * var2;
    int64_t var4 = (((int64_t)calib->par_h6 * 128) + ((temp_scaled * calib->par_h7) / 100)) >> 4;
    int64_t var5 = ((var3 >> 14) * (var3 >> 14)) >> 10;
    int64_t var6 = (var4 * var5) >> 1;
    int64_t humidity = (((var3 + var6) >> 10) * 1000) >> 12;
    if(humidity > 100000){
        humidity = 100000;
    } else if(humidity < 0){
        humidity = 0;
    }
    return (uint32_t)humidity;
}


uint32_t BME680_calc_gas_resistance(const bme680_calib_t *calib, uint16_t gas_adc, uint8_t gas_range){
    static const uint32_t lookup_table1[16] = {
        2147483647u, 2147483647u, 2147483647u, 2147483647u, 2147483647u, 2126008810u, 2147483647u, 2130303777u,
        2147483647u, 2147483647u, 2143188679u, 2136746228u, 2147483647u, 2126008810u, 2147483647u, 2147483647u
    };
    static const uint32_t lookup_table2[16] = {
        4096000000u, 2048000000u, 1024000000u, 512000000u, 255744255u, 127110228u, 64000000u, 32258064u,
        16016016u, 8000000u, 4000000u, 2000000u, 1000000u, 500000u, 250000u, 125000u
    };
    gas_range &= 0x0F;
    int64_t var1 = (int64_t)((1340 + (5 * (int64_t)calib->range_sw_err)) * ((int64_t)lookup_table1[gas_range])) >> 16;
    uint64_t var2 = (uint64_t)(((int64_t)((int64_t)gas_adc << 15) - (int64_t)(16777216)) + var1);
    int64_t var3 = (((int64_t)lookup_table2[gas_range] * (int64_t)var1) >> 9);
    if(var2 == 0){
        return 0;
    }
    return (uint32_t)((var3 + ((int64_t)var2 >> 1)) / (int64_t)var2);
}


uint8_t BME680_calc_heater_resistance(const bme680_calib_t *calib, uint16_t heater_temp, int16_t amb_temp){
    if(heater_temp > 400){
        heater_temp = 400;
    }
    int32_t var1 = (((int32_t)amb_temp * calib->par_gh3) / 1000) * 256;
    int32_t var2 = (calib->par_gh1 + 784) * (((((calib->par_gh2 + 154009) * heater_temp * 5) / 100) + 3276800) / 10);
    int32_t var3 = var1 + (var2 / 2);
    int32_t var4 = (var3 / (calib->res_heat_range + 4));
    int32_t var5 = (131 * calib->res_heat_val) + 65536;
    int32_t heatr_res_x100 = (int32_t)(((var4 / var5) - 250) * 34);
    return (uint8_t)((heatr_res_x100 + 50) / 100);
}


uint8_t BME680_calc_heater_duration(uint16_t duration_ms){
    if(duration_ms >= 0xFC0){
        return 0xFF;    // maximum: 63 * 64 ms
    }
    uint8_t factor = 0;
    while(duration_ms > 0x3F){
        duration_ms /= 4;
        factor++;
    }
    return (uint8_t)(duration_ms + (factor * 64));
}


uint16_t BME680_calc_measurement_duration(uint8_t os_temp, uint8_t os_pres, uint8_t os_hum, bool with_gas){
    static const uint8_t os_to_cycles[6] = {0, 1, 2, 4, 8, 16};
    uint32_t cycles = (uint32_t)os_to_cycles[os_temp > 5 ? 5 : os_temp] + (uint32_t)os_to_cycles[os_pres > 5 ? 5 : os_pres]
                      + (uint32_t)os_to_cycles[os_hum > 5 ? 5 : os_hum];
    uint32_t duration_us = cycles * 1963u;
    duration_us += 477u * 4u;           // switching between the measurements of temperature, pressure and humidity
    if(with_gas){
        duration_us += 477u * 5u;       // gas measurement
    }
    duration_us += 500u;                // rounding
    return (uint16_t)(duration_us / 1000u + 1u);    // +1 ms wake up
}
