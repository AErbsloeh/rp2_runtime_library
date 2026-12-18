#include "peri/bq25188/bq25188.h"


// Register map of the BQ25188 (datasheet SLUSFJ3, chapter 7.6)
#define BQ25188_REG_STAT0           0x00
#define BQ25188_REG_STAT1           0x01
#define BQ25188_REG_FLAG0           0x02
#define BQ25188_REG_VBAT_CTRL       0x03
#define BQ25188_REG_ICHG_CTRL       0x04
#define BQ25188_REG_CHARGECTRL0     0x05
#define BQ25188_REG_CHARGECTRL1     0x06
#define BQ25188_REG_IC_CTRL         0x07
#define BQ25188_REG_TMR_ILIM        0x08
#define BQ25188_REG_SHIP_RST        0x09
#define BQ25188_REG_SYS_REG         0x0A
#define BQ25188_REG_TS_CONTROL      0x0B
#define BQ25188_REG_MASK_ID         0x0C


// ======================= INTERNAL FUNCS =======================
static bool bq25188_update_bits(bq25188_t *config, uint8_t reg, uint8_t mask, uint8_t value){
    uint8_t data = 0;
    if(!bq25188_read_register(config, reg, &data)){
        return false;
    }
    data = (data & ~mask) | (value & mask);
    return bq25188_write_register(config, reg, data);
}


// ======================= CALLABLE FUNCS =======================
bool bq25188_read_register(bq25188_t *config, uint8_t reg, uint8_t *data){
    uint8_t buffer_tx[1] = {reg};
    return construct_i2c_read_data(config->i2c, config->adr, buffer_tx, 1, data, 1);
}


bool bq25188_write_register(bq25188_t *config, uint8_t reg, uint8_t data){
    uint8_t buffer_tx[2] = {reg, data};
    return construct_i2c_write_data(config->i2c, config->adr, buffer_tx, 2);
}


uint8_t bq25188_get_device_id(bq25188_t *config){
    uint8_t data = 0;
    if(!bq25188_read_register(config, BQ25188_REG_MASK_ID, &data)){
        return 0xFF;
    }
    return data & 0x0F;
}


bool bq25188_init(bq25188_t *config){
    if(!config->i2c->init_done){
        configure_i2c_module(config->i2c);
    }
    config->init_done = false;
    if(bq25188_get_device_id(config) != BQ25188_DEVICE_ID){
        return false;
    }

    bool state = bq25188_set_watchdog(config, config->watchdog);
    state &= bq25188_set_battery_voltage_mv(config, config->vbat_reg_mv);
    state &= bq25188_set_charge_current_ma(config, config->ichg_ma);
    state &= bq25188_set_input_current_limit(config, config->ilim);
    state &= bq25188_enable_charging(config, config->charging_enable);
    config->init_done = state;
    return config->init_done;
}


bool bq25188_set_battery_voltage_mv(bq25188_t *config, uint16_t voltage_mv){
    if(voltage_mv < 3500 || voltage_mv > 4650){
        return false;
    }
    uint8_t code = (voltage_mv - 3500) / 10;
    return bq25188_update_bits(config, BQ25188_REG_VBAT_CTRL, 0x7F, code);
}


bool bq25188_set_charge_current_ma(bq25188_t *config, uint16_t current_ma){
    if(current_ma < 5 || current_ma > 1000){
        return false;
    }
    uint8_t code;
    if(current_ma <= 35){
        code = current_ma - 5;                  // ICHG = code + 5 mA
    } else if(current_ma < 40){
        code = 30;                              // 35 mA (rounded down)
    } else {
        code = 31 + (current_ma - 40) / 10;     // ICHG = 40 mA + (code - 31) * 10 mA
    }
    return bq25188_update_bits(config, BQ25188_REG_ICHG_CTRL, 0x7F, code);
}


bool bq25188_enable_charging(bq25188_t *config, bool enable){
    // CHG_DIS: 1 = charging disabled
    return bq25188_update_bits(config, BQ25188_REG_ICHG_CTRL, 0x80, enable ? 0x00 : 0x80);
}


bool bq25188_set_input_current_limit(bq25188_t *config, uint8_t ilim){
    return bq25188_update_bits(config, BQ25188_REG_TMR_ILIM, 0x07, ilim);
}


bool bq25188_set_watchdog(bq25188_t *config, uint8_t watchdog){
    return bq25188_update_bits(config, BQ25188_REG_IC_CTRL, 0x03, watchdog);
}


bool bq25188_set_sys_regulation(bq25188_t *config, uint8_t sys_reg){
    return bq25188_update_bits(config, BQ25188_REG_SYS_REG, 0xE0, (uint8_t)(sys_reg << 5));
}


bool bq25188_get_status(bq25188_t *config, bq25188_status_t *status){
    bool state = bq25188_read_register(config, BQ25188_REG_STAT0, &status->stat0);
    state &= bq25188_read_register(config, BQ25188_REG_STAT1, &status->stat1);
    state &= bq25188_read_register(config, BQ25188_REG_FLAG0, &status->flag0);

    status->charge_state = (status->stat0 >> 5) & 0x03;
    status->ilim_active = (status->stat0 & 0x10) != 0;
    status->thermal_reg_active = (status->stat0 & 0x02) != 0;
    status->vin_power_good = (status->stat0 & 0x01) != 0;
    status->vin_ovp = (status->stat1 & 0x80) != 0;
    status->bat_uvlo = (status->stat1 & 0x40) != 0;
    status->ts_state = (status->stat1 >> 3) & 0x03;
    return state;
}


bool bq25188_software_reset(bq25188_t *config){
    config->init_done = false;
    return bq25188_update_bits(config, BQ25188_REG_SHIP_RST, 0x80, 0x80);
}


bool bq25188_enter_ship_mode(bq25188_t *config){
    // EN_RST_SHIP = 10: enable ship mode
    return bq25188_update_bits(config, BQ25188_REG_SHIP_RST, 0x60, 0x40);
}
