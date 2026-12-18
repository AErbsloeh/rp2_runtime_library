#include "peri/lp873300/lp873300.h"


// Register map of the LP8733xx (datasheet SNVSBK2, chapter 7.6)
#define LP873300_REG_DEV_REV        0x00
#define LP873300_REG_OTP_REV        0x01
#define LP873300_REG_BUCK0_CTRL_1   0x02
#define LP873300_REG_BUCK0_CTRL_2   0x03
#define LP873300_REG_BUCK1_CTRL_1   0x04
#define LP873300_REG_BUCK1_CTRL_2   0x05
#define LP873300_REG_BUCK0_VOUT     0x06
#define LP873300_REG_BUCK1_VOUT     0x07
#define LP873300_REG_LDO0_CTRL      0x08
#define LP873300_REG_LDO1_CTRL      0x09
#define LP873300_REG_LDO0_VOUT      0x0A
#define LP873300_REG_LDO1_VOUT      0x0B
#define LP873300_REG_RESET          0x18
#define LP873300_REG_INT_TOP_1      0x19
#define LP873300_REG_INT_TOP_2      0x1A
#define LP873300_REG_INT_BUCK       0x1B
#define LP873300_REG_INT_LDO        0x1C
#define LP873300_REG_TOP_STAT       0x1D
#define LP873300_REG_BUCK_STAT      0x1E
#define LP873300_REG_LDO_STAT       0x1F

// Bits of the BUCKx_CTRL_1 and LDOx_CTRL registers
#define LP873300_CTRL_EN            0x01
#define LP873300_CTRL_EN_PIN_CTRL   0x02

// Bits in BUCK_STAT / LDO_STAT (lower nibble: channel 0, upper nibble: channel 1)
#define LP873300_STAT_ILIM          0x01
#define LP873300_STAT_PG_INVALID    0x04
#define LP873300_STAT_ENABLED       0x08


// ======================= INTERNAL FUNCS =======================
static bool lp873300_is_buck(uint8_t channel){
    return channel <= LP873300_CH_BUCK1;
}


static uint8_t lp873300_get_ctrl_reg(uint8_t channel){
    switch(channel){
        case LP873300_CH_BUCK0: return LP873300_REG_BUCK0_CTRL_1;
        case LP873300_CH_BUCK1: return LP873300_REG_BUCK1_CTRL_1;
        case LP873300_CH_LDO0:  return LP873300_REG_LDO0_CTRL;
        default:                return LP873300_REG_LDO1_CTRL;
    }
}


static uint8_t lp873300_get_vout_reg(uint8_t channel){
    switch(channel){
        case LP873300_CH_BUCK0: return LP873300_REG_BUCK0_VOUT;
        case LP873300_CH_BUCK1: return LP873300_REG_BUCK1_VOUT;
        case LP873300_CH_LDO0:  return LP873300_REG_LDO0_VOUT;
        default:                return LP873300_REG_LDO1_VOUT;
    }
}


static bool lp873300_buck_mv_to_code(uint16_t voltage_mv, uint8_t *code){
    if(voltage_mv < LP873300_BUCK_MIN_MV || voltage_mv > LP873300_BUCK_MAX_MV){
        return false;
    }
    if(voltage_mv < 735){
        *code = 0x14 + (voltage_mv - 700) / 10;         // 0.70 ... 0.73 V, 10 mV steps
    } else if(voltage_mv <= 1400){
        *code = 0x18 + (voltage_mv - 735) / 5;          // 0.735 ... 1.40 V, 5 mV steps
    } else if(voltage_mv < 1420){
        *code = 0x9D;                                   // 1.40 V (rounded down)
    } else {
        *code = 0x9E + (voltage_mv - 1420) / 20;        // 1.42 ... 3.36 V, 20 mV steps
    }
    return true;
}


static uint16_t lp873300_buck_code_to_mv(uint8_t code){
    if(code < 0x14){
        return 0;
    } else if(code <= 0x17){
        return 700 + (code - 0x14) * 10;
    } else if(code <= 0x9D){
        return 735 + (code - 0x18) * 5;
    } else {
        return 1420 + (code - 0x9E) * 20;
    }
}


static bool lp873300_update_bits(lp873300_t *config, uint8_t reg, uint8_t mask, uint8_t value){
    uint8_t data = 0;
    if(!lp873300_read_register(config, reg, &data)){
        return false;
    }
    data = (data & ~mask) | (value & mask);
    return lp873300_write_register(config, reg, data);
}


// ======================= CALLABLE FUNCS =======================
bool lp873300_read_register(lp873300_t *config, uint8_t reg, uint8_t *data){
    uint8_t buffer_tx[1] = {reg};
    return construct_i2c_read_data(config->i2c, config->adr, buffer_tx, 1, data, 1);
}


bool lp873300_write_register(lp873300_t *config, uint8_t reg, uint8_t data){
    uint8_t buffer_tx[2] = {reg, data};
    return construct_i2c_write_data(config->i2c, config->adr, buffer_tx, 2);
}


bool lp873300_init(lp873300_t *config){
    if(!config->i2c->init_done){
        configure_i2c_module(config->i2c);
    }
    config->init_done = check_i2c_bus_for_device_specific(config->i2c, config->adr);
    return config->init_done;
}


bool lp873300_read_revision(lp873300_t *config, uint8_t *dev_rev, uint8_t *otp_rev){
    bool state = lp873300_read_register(config, LP873300_REG_DEV_REV, dev_rev);
    state &= lp873300_read_register(config, LP873300_REG_OTP_REV, otp_rev);
    return state;
}


bool lp873300_set_voltage_mv(lp873300_t *config, uint8_t channel, uint16_t voltage_mv){
    if(channel >= LP873300_NUM_CHANNELS){
        return false;
    }

    uint8_t code = 0;
    if(lp873300_is_buck(channel)){
        if(!lp873300_buck_mv_to_code(voltage_mv, &code)){
            return false;
        }
        return lp873300_write_register(config, lp873300_get_vout_reg(channel), code);
    } else {
        if(voltage_mv < LP873300_LDO_MIN_MV || voltage_mv > LP873300_LDO_MAX_MV){
            return false;
        }
        code = (voltage_mv - LP873300_LDO_MIN_MV) / 100;
        return lp873300_update_bits(config, lp873300_get_vout_reg(channel), 0x1F, code);
    }
}


uint16_t lp873300_get_voltage_mv(lp873300_t *config, uint8_t channel){
    if(channel >= LP873300_NUM_CHANNELS){
        return 0;
    }

    uint8_t code = 0;
    if(!lp873300_read_register(config, lp873300_get_vout_reg(channel), &code)){
        return 0;
    }
    if(lp873300_is_buck(channel)){
        return lp873300_buck_code_to_mv(code);
    }
    code &= 0x1F;
    return (code <= 0x19) ? (LP873300_LDO_MIN_MV + 100 * code) : 0;
}


bool lp873300_enable_output(lp873300_t *config, uint8_t channel, bool enable){
    if(channel >= LP873300_NUM_CHANNELS){
        return false;
    }
    return lp873300_update_bits(config, lp873300_get_ctrl_reg(channel), LP873300_CTRL_EN, enable ? LP873300_CTRL_EN : 0x00);
}


bool lp873300_set_en_pin_control(lp873300_t *config, uint8_t channel, bool use_en_pin){
    if(channel >= LP873300_NUM_CHANNELS){
        return false;
    }
    return lp873300_update_bits(config, lp873300_get_ctrl_reg(channel), LP873300_CTRL_EN_PIN_CTRL, use_en_pin ? LP873300_CTRL_EN_PIN_CTRL : 0x00);
}


bool lp873300_get_output_state(lp873300_t *config, uint8_t channel, lp873300_state_t *state){
    if(channel >= LP873300_NUM_CHANNELS){
        return false;
    }

    uint8_t data = 0;
    uint8_t reg = lp873300_is_buck(channel) ? LP873300_REG_BUCK_STAT : LP873300_REG_LDO_STAT;
    if(!lp873300_read_register(config, reg, &data)){
        return false;
    }
    if(channel == LP873300_CH_BUCK1 || channel == LP873300_CH_LDO1){
        data >>= 4;
    }
    state->enabled = (data & LP873300_STAT_ENABLED) != 0;
    state->power_good = (data & LP873300_STAT_PG_INVALID) == 0;
    state->current_limit = (data & LP873300_STAT_ILIM) != 0;
    return true;
}


bool lp873300_read_and_clear_interrupts(lp873300_t *config, uint8_t flags[4]){
    bool state = true;
    for(uint8_t idx = 0; idx < 4; idx++){
        state &= lp873300_read_register(config, LP873300_REG_INT_TOP_1 + idx, &flags[idx]);
    }
    // The flags are cleared by writing 1
    for(uint8_t idx = 0; idx < 4; idx++){
        if(flags[idx] != 0x00){
            state &= lp873300_write_register(config, LP873300_REG_INT_TOP_1 + idx, flags[idx]);
        }
    }
    return state;
}


bool lp873300_software_reset(lp873300_t *config){
    return lp873300_write_register(config, LP873300_REG_RESET, 0x01);
}
