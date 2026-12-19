#include "sens/bme680/bme680_i2c.h"
#include <stdio.h>


#define BME680_REG_STATUS       0x1D    // meas_status_0, followed by the data registers up to 0x2B
#define BME680_REG_RES_HEAT_0   0x5A
#define BME680_REG_GAS_WAIT_0   0x64
#define BME680_REG_CTRL_GAS_0   0x70
#define BME680_REG_CTRL_GAS_1   0x71
#define BME680_REG_CTRL_HUM     0x72
#define BME680_REG_CTRL_MEAS    0x74
#define BME680_REG_CONFIG       0x75
#define BME680_REG_CHIP_ID      0xD0
#define BME680_REG_RESET        0xE0
#define BME680_CMD_RESET        0xB6
#define BME680_MODE_SLEEP       0x00
#define BME680_MODE_FORCED      0x01
#define BME680_DATA_LEN         15      // 0x1D ... 0x2B


// ======================================== INTERNAL READ/WRITE FUNCTIONS ===============================================
// Direct I2C transfers with timeout and without sleep, so the data can be read in a timer interrupt. The timeout is twice
// the duration of the transfer at the clock of the bus (9 bits per byte incl. address) plus 1 ms
static uint32_t BME680_i2c_timeout_us(bme680_i2c_rp2_t *handler, size_t num_bytes){
    uint32_t khz = (handler->i2c_mod->fi2c_khz > 0) ? handler->i2c_mod->fi2c_khz : 100;
    return 1000u + (uint32_t)(2u * 9u * 1000u * (num_bytes + 1u)) / khz;
}


static bool BME680_i2c_write_data(bme680_i2c_rp2_t *handler, const uint8_t data[], size_t size){
    int ret = i2c_write_timeout_us(handler->i2c_mod->i2c_mod, handler->adr, data, size, false,
                                   BME680_i2c_timeout_us(handler, size));
    return ret == (int)size;
}


static bool BME680_i2c_write_byte(bme680_i2c_rp2_t *handler, uint8_t reg, uint8_t data){
    uint8_t buffer_tx[2] = {reg, data};
    return BME680_i2c_write_data(handler, buffer_tx, sizeof(buffer_tx));
}


static bool BME680_i2c_read_block(bme680_i2c_rp2_t *handler, uint8_t reg, uint8_t buffer_rx[], size_t size){
    uint8_t buffer_tx[1] = {reg};
    if(i2c_write_timeout_us(handler->i2c_mod->i2c_mod, handler->adr, buffer_tx, 1, true, BME680_i2c_timeout_us(handler, 1)) != 1){
        return false;
    }
    int ret = i2c_read_timeout_us(handler->i2c_mod->i2c_mod, handler->adr, buffer_rx, size, false,
                                  BME680_i2c_timeout_us(handler, size));
    return ret == (int)size;
}


// ======================================== FUNCTIONS ===============================================
bool BME680_i2c_read_id(bme680_i2c_rp2_t *handler, bool print_id){
    uint8_t id = 0x00;
    bool ok = BME680_i2c_read_block(handler, BME680_REG_CHIP_ID, &id, 1);
    if(print_id){
        printf("ID read from BME680: %x\n", id);
    }
    return ok && (id == BME680_CHIP_ID);
}


bool BME680_i2c_soft_reset(bme680_i2c_rp2_t *handler){
    bool ok = BME680_i2c_write_byte(handler, BME680_REG_RESET, BME680_CMD_RESET);
    sleep_ms(10);   // start-up time after the reset
    handler->init_done = false;
    return ok;
}


bool BME680_i2c_read_calibration(bme680_i2c_rp2_t *handler){
    uint8_t *raw = handler->calib_raw;
    bool ok = BME680_i2c_read_block(handler, BME680_CALIB_COEFF1_ADR, raw, BME680_CALIB_COEFF1_LEN);
    ok &= BME680_i2c_read_block(handler, BME680_CALIB_COEFF2_ADR, raw + BME680_CALIB_COEFF1_LEN, BME680_CALIB_COEFF2_LEN);
    ok &= BME680_i2c_read_block(handler, BME680_CALIB_COEFF3_ADR, raw + BME680_CALIB_COEFF1_LEN + BME680_CALIB_COEFF2_LEN,
                                BME680_CALIB_COEFF3_LEN);
    if(ok){
        BME680_decode_calibration(&handler->calib, raw);
    }
    return ok;
}


bool BME680_i2c_set_settings(bme680_i2c_rp2_t *handler){
    // sleep mode, as settings are only taken in sleep mode
    bool ok = BME680_i2c_write_byte(handler, BME680_REG_CTRL_MEAS, BME680_MODE_SLEEP);
    ok &= BME680_i2c_write_byte(handler, BME680_REG_CTRL_HUM, handler->os_hum & 0x07);
    ok &= BME680_i2c_write_byte(handler, BME680_REG_CONFIG, (handler->filter & 0x07) << 2);
    if(handler->en_gas){
        // heater profile 0: target temperature and duration, run_gas with nb_conv = 0, heater on
        ok &= BME680_i2c_write_byte(handler, BME680_REG_RES_HEAT_0,
                                    BME680_calc_heater_resistance(&handler->calib, handler->heater_temp, handler->amb_temp));
        ok &= BME680_i2c_write_byte(handler, BME680_REG_GAS_WAIT_0, BME680_calc_heater_duration(handler->heater_dur_ms));
        ok &= BME680_i2c_write_byte(handler, BME680_REG_CTRL_GAS_1, 0x10);
        ok &= BME680_i2c_write_byte(handler, BME680_REG_CTRL_GAS_0, 0x00);
    } else {
        ok &= BME680_i2c_write_byte(handler, BME680_REG_CTRL_GAS_1, 0x00);
        ok &= BME680_i2c_write_byte(handler, BME680_REG_CTRL_GAS_0, 0x08);
    }
    return ok;
}


bool BME680_i2c_init(bme680_i2c_rp2_t *handler){
    init_i2c_module(handler->i2c_mod);
    handler->init_done = false;
    if(!BME680_i2c_read_id(handler, false)){
        // the other address (SDO at GND: 0x76, at VDDIO: 0x77), boards differ
        handler->adr = (handler->adr == BME680_I2C_ADR_HIGH) ? BME680_I2C_ADR_LOW : BME680_I2C_ADR_HIGH;
    }
    if(BME680_i2c_read_id(handler, false) && BME680_i2c_soft_reset(handler) && BME680_i2c_read_id(handler, false)){
        handler->init_done = BME680_i2c_read_calibration(handler) && BME680_i2c_set_settings(handler);
    }
    return handler->init_done;
}


uint16_t BME680_i2c_get_measurement_duration_ms(bme680_i2c_rp2_t *handler){
    uint16_t duration = BME680_calc_measurement_duration(handler->os_temp, handler->os_pres, handler->os_hum, handler->en_gas);
    if(handler->en_gas){
        duration += handler->heater_dur_ms;
    }
    return duration;
}


bool BME680_i2c_start_measurement(bme680_i2c_rp2_t *handler){
    // ctrl_hum and ctrl_meas in one transfer (pairs of register and data): the oversampling of the humidity is only taken
    // with the following write of ctrl_meas, so it is set again with each start
    uint8_t buffer_tx[4] = {
        BME680_REG_CTRL_HUM, (uint8_t)(handler->os_hum & 0x07),
        BME680_REG_CTRL_MEAS, (uint8_t)(((handler->os_temp & 0x07) << 5) | ((handler->os_pres & 0x07) << 2) | BME680_MODE_FORCED)
    };
    return BME680_i2c_write_data(handler, buffer_tx, sizeof(buffer_tx));
}


uint8_t BME680_i2c_get_status_register(bme680_i2c_rp2_t *handler){
    uint8_t data = 0x00;
    BME680_i2c_read_block(handler, BME680_REG_STATUS, &data, 1);
    return data;
}


bool BME680_i2c_is_data_ready(bme680_i2c_rp2_t *handler){
    uint8_t status = BME680_i2c_get_status_register(handler);
    return (status & BME680_STATUS_NEW_DATA) && !(status & (BME680_STATUS_MEASURING | BME680_STATUS_GAS_MEAS));
}


bme680_raw_t BME680_i2c_get_data_raw(bme680_i2c_rp2_t *handler){
    uint8_t buffer[BME680_DATA_LEN] = {0};
    bme680_raw_t raw = BME680_RAW_DEFAULT;
    if(!BME680_i2c_read_block(handler, BME680_REG_STATUS, buffer, sizeof(buffer))){
        return raw;
    }
    raw.status = buffer[0];
    raw.pres_adc = ((uint32_t)buffer[2] << 12) | ((uint32_t)buffer[3] << 4) | ((uint32_t)buffer[4] >> 4);
    raw.temp_adc = ((uint32_t)buffer[5] << 12) | ((uint32_t)buffer[6] << 4) | ((uint32_t)buffer[7] >> 4);
    raw.hum_adc = (uint16_t)(((uint16_t)buffer[8] << 8) | buffer[9]);
    raw.gas_raw = (uint16_t)(((uint16_t)buffer[13] << 8) | buffer[14]);
    return raw;
}


bme680_raw_t BME680_i2c_measure_raw(bme680_i2c_rp2_t *handler){
    if(!BME680_i2c_start_measurement(handler)){
        return BME680_RAW_DEFAULT;
    }
    sleep_ms(BME680_i2c_get_measurement_duration_ms(handler));
    for(uint8_t attempts = 0; attempts < 10 && !BME680_i2c_is_data_ready(handler); attempts++){
        sleep_ms(5);
    }
    return BME680_i2c_get_data_raw(handler);
}


bme680_int_t BME680_i2c_convert_integer(bme680_i2c_rp2_t *handler, bme680_raw_t raw){
    bme680_int_t data = BME680_INT_DEFAULT;
    int32_t t_fine = 0;
    data.temp = BME680_calc_temperature(&handler->calib, raw.temp_adc, &t_fine);
    data.pres = BME680_calc_pressure(&handler->calib, raw.pres_adc, t_fine);
    data.hum = BME680_calc_humidity(&handler->calib, raw.hum_adc, t_fine);
    data.gas_valid = BME680_GAS_VALID(raw.gas_raw);
    data.heat_stable = BME680_HEAT_STAB(raw.gas_raw);
    if(data.gas_valid && data.heat_stable){
        data.gas_res = BME680_calc_gas_resistance(&handler->calib, BME680_GAS_ADC(raw.gas_raw), BME680_GAS_RANGE(raw.gas_raw));
    }
    handler->amb_temp = (int16_t)(data.temp / 100);
    return data;
}


bme680_int_t BME680_i2c_get_data_integer(bme680_i2c_rp2_t *handler){
    return BME680_i2c_convert_integer(handler, BME680_i2c_measure_raw(handler));
}


bme680_double_t BME680_i2c_get_data(bme680_i2c_rp2_t *handler){
    bme680_int_t data = BME680_i2c_get_data_integer(handler);
    bme680_double_t result = BME680_DOUBLE_DEFAULT;
    result.temp = data.temp / 100.0;
    result.pres = data.pres / 100.0;
    result.hum = data.hum / 1000.0;
    result.gas_res = (double)data.gas_res;
    return result;
}
