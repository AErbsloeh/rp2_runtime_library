#include "peri/si5351/si5351.h"
#include "hardware/gpio.h"


// Register map of the Si5351A (AN619)
#define SI5351_REG_STATUS           0
#define SI5351_REG_OUTPUT_ENABLE    3
#define SI5351_REG_OEB_MASK         9
#define SI5351_REG_PLL_SRC          15
#define SI5351_REG_CLK0_CTRL        16
#define SI5351_REG_MSNA             26
#define SI5351_REG_MSNB             34
#define SI5351_REG_MS0              42
#define SI5351_REG_MS6              90
#define SI5351_REG_MS67_RDIV        92
#define SI5351_REG_PLL_RESET        177
#define SI5351_REG_XTAL_LOAD        183

// Bits of the CLKx control registers
#define SI5351_CLK_PDN              0x80
#define SI5351_CLK_MS_INT           0x40
#define SI5351_CLK_MS_SRC_PLLB      0x20
#define SI5351_CLK_INV              0x10
#define SI5351_CLK_SRC_MS           0x0C
#define SI5351_CLK_IDRV             0x03

#define SI5351_DENOM_MAX            1048575u
#define SI5351_MS_FRAC_MIN_HZ       500000u     // lower output frequencies use the R divider
#define SI5351_MS67_MIN_HZ          2400000u    // VCO_MIN / 254 rounded up
#define SI5351_MS_DIVBY4_HZ         150000000u


// ======================= INTERNAL FUNCS =======================
static uint32_t si5351_gcd(uint32_t a, uint32_t b){
    while(b != 0){
        uint32_t t = a % b;
        a = b;
        b = t;
    }
    return a;
}


/* Divider num / den = a + b / c, c is limited to 20 bit */
static void si5351_get_divider(uint32_t num, uint32_t den, uint32_t *a, uint32_t *b, uint32_t *c){
    *a = num / den;
    uint32_t rem = num % den;
    if(rem == 0){
        *b = 0;
        *c = 1;
        return;
    }
    uint32_t g = si5351_gcd(rem, den);
    if(den / g <= SI5351_DENOM_MAX){
        *b = rem / g;
        *c = den / g;
    } else {
        *c = SI5351_DENOM_MAX;
        *b = (uint32_t)(((uint64_t)rem * SI5351_DENOM_MAX) / den);
    }
}


/* Writes the eight parameter registers of a PLL or MultiSynth (CLK0 ... CLK5) divider a + b / c */
static bool si5351_write_divider(si5351_t *config, uint8_t reg, uint32_t a, uint32_t b, uint32_t c, uint8_t r_div, bool divby4){
    uint32_t p1, p2, p3;
    if(divby4){
        p1 = 0;
        p2 = 0;
        p3 = 1;
    } else {
        uint32_t floor_128 = (uint32_t)(((uint64_t)128 * b) / c);
        p1 = 128 * a + floor_128 - 512;
        p2 = 128 * b - c * floor_128;
        p3 = c;
    }

    uint8_t buffer_tx[9];
    buffer_tx[0] = reg;
    buffer_tx[1] = (uint8_t)(p3 >> 8);
    buffer_tx[2] = (uint8_t)(p3 >> 0);
    buffer_tx[3] = (uint8_t)(((r_div & 0x07) << 4) | (divby4 ? 0x0C : 0x00) | ((p1 >> 16) & 0x03));
    buffer_tx[4] = (uint8_t)(p1 >> 8);
    buffer_tx[5] = (uint8_t)(p1 >> 0);
    buffer_tx[6] = (uint8_t)(((p3 >> 12) & 0xF0) | ((p2 >> 16) & 0x0F));
    buffer_tx[7] = (uint8_t)(p2 >> 8);
    buffer_tx[8] = (uint8_t)(p2 >> 0);
    return construct_i2c_write_data(config->i2c, config->adr, buffer_tx, sizeof(buffer_tx));
}


static bool si5351_update_bits(si5351_t *config, uint8_t reg, uint8_t mask, uint8_t value){
    uint8_t data = 0;
    if(!si5351_read_register(config, reg, &data)){
        return false;
    }
    data = (data & ~mask) | (value & mask);
    return si5351_write_register(config, reg, data);
}


/* Selects the R divider (1 ... 128) so that the MultiSynth frequency is above the minimum */
static void si5351_get_r_divider(uint32_t freq_hz, uint32_t ms_min_hz, uint8_t *r_div, uint32_t *ms_freq_hz){
    uint64_t freq = freq_hz;
    uint8_t r = 0;
    while(freq < ms_min_hz && r < 7){
        freq *= 2;
        r++;
    }
    *r_div = r;
    *ms_freq_hz = (uint32_t)freq;
}


/* Writes the control register of the output (source MultiSynth, PLL, integer mode), bit 6 of CLK6/7 is FBA_INT/FBB_INT and is kept */
static bool si5351_write_clk_control(si5351_t *config, uint8_t clk, uint8_t pll, bool ms_int){
    uint8_t value = SI5351_CLK_SRC_MS | ((pll == SI5351_PLLB) ? SI5351_CLK_MS_SRC_PLLB : 0x00);
    uint8_t mask = SI5351_CLK_PDN | SI5351_CLK_MS_SRC_PLLB | SI5351_CLK_SRC_MS;
    if(clk < 6){
        mask |= SI5351_CLK_MS_INT;
        value |= ms_int ? SI5351_CLK_MS_INT : 0x00;
    }
    return si5351_update_bits(config, SI5351_REG_CLK0_CTRL + clk, mask, value);
}


/* Writes the integer divider and the R divider of CLK6 or CLK7 */
static bool si5351_write_ms67(si5351_t *config, uint8_t clk, uint32_t divider, uint8_t r_div){
    bool state = si5351_write_register(config, SI5351_REG_MS6 + (clk - 6), (uint8_t)divider);
    if(clk == 6){
        state &= si5351_update_bits(config, SI5351_REG_MS67_RDIV, 0x07, r_div);
    } else {
        state &= si5351_update_bits(config, SI5351_REG_MS67_RDIV, 0x70, (uint8_t)(r_div << 4));
    }
    return state;
}


// ======================= CALLABLE FUNCS =======================
bool si5351_read_register(si5351_t *config, uint8_t reg, uint8_t *data){
    uint8_t buffer_tx[1] = {reg};
    return construct_i2c_read_data(config->i2c, config->adr, buffer_tx, 1, data, 1);
}


bool si5351_write_register(si5351_t *config, uint8_t reg, uint8_t data){
    uint8_t buffer_tx[2] = {reg, data};
    return construct_i2c_write_data(config->i2c, config->adr, buffer_tx, 2);
}


bool si5351_read_status(si5351_t *config, uint8_t *status){
    return si5351_read_register(config, SI5351_REG_STATUS, status);
}


void si5351_set_output_enable_pin(si5351_t *config, bool enable){
    if(config->gpio_oe != 255){
        gpio_put(config->gpio_oe, enable != config->oe_active_low);
    }
}


bool si5351_init(si5351_t *config){
    config->init_done = false;
    if(config->gpio_oe != 255){
        gpio_init(config->gpio_oe);
        gpio_set_dir(config->gpio_oe, GPIO_OUT);
        si5351_set_output_enable_pin(config, false);
    }
    if(!config->i2c->init_done){
        configure_i2c_module(config->i2c);
    }

    // Wait until the device initialization is done (SYS_INIT = 0)
    uint8_t status = 0x80;
    for(uint8_t idx = 0; idx < 100; idx++){
        if(si5351_read_status(config, &status) && !(status & 0x80)){
            break;
        }
        sleep_ms(1);
    }
    if(status & 0x80){
        return false;
    }

    bool state = si5351_write_register(config, SI5351_REG_OUTPUT_ENABLE, 0xFF);
    for(uint8_t clk = 0; clk < SI5351_NUM_CLK; clk++){
        state &= si5351_write_register(config, SI5351_REG_CLK0_CTRL + clk, SI5351_CLK_PDN | SI5351_CLK_SRC_MS);
    }
    state &= si5351_write_register(config, SI5351_REG_OEB_MASK, 0x00);
    state &= si5351_write_register(config, SI5351_REG_PLL_SRC, 0x00);
    state &= si5351_write_register(config, SI5351_REG_XTAL_LOAD, config->xtal_load);
    config->pll_freq_hz[0] = 0;
    config->pll_freq_hz[1] = 0;
    config->init_done = state;
    return config->init_done;
}


bool si5351_set_pll_frequency(si5351_t *config, uint8_t pll, uint32_t vco_hz){
    if(pll > SI5351_PLLB || vco_hz < SI5351_VCO_MIN_HZ || vco_hz > SI5351_VCO_MAX_HZ || config->xtal_freq_hz == 0){
        return false;
    }

    uint32_t a, b, c;
    si5351_get_divider(vco_hz, config->xtal_freq_hz, &a, &b, &c);
    if(a < 15 || a > 90){
        return false;
    }

    uint8_t reg = (pll == SI5351_PLLA) ? SI5351_REG_MSNA : SI5351_REG_MSNB;
    bool state = si5351_write_divider(config, reg, a, b, c, 0, false);
    state &= si5351_write_register(config, SI5351_REG_PLL_RESET, (pll == SI5351_PLLA) ? 0x20 : 0x80);
    config->pll_freq_hz[pll] = state ? vco_hz : 0;
    return state;
}


bool si5351_set_output_frequency(si5351_t *config, uint8_t clk, uint8_t pll, uint32_t freq_hz){
    if(clk >= SI5351_NUM_CLK || pll > SI5351_PLLB || freq_hz < SI5351_FREQ_MIN_HZ || freq_hz > SI5351_FREQ_MAX_HZ){
        return false;
    }
    uint32_t vco_hz = config->pll_freq_hz[pll];
    if(vco_hz == 0){
        return false;
    }

    uint8_t r_div;
    uint32_t ms_freq_hz;
    if(clk >= 6){
        si5351_get_r_divider(freq_hz, SI5351_MS67_MIN_HZ, &r_div, &ms_freq_hz);
        if(vco_hz % ms_freq_hz != 0){
            return false;
        }
        uint32_t divider = vco_hz / ms_freq_hz;
        if(divider < 6 || divider > 254 || (divider & 0x01)){
            return false;
        }
        return si5351_write_ms67(config, clk, divider, r_div) && si5351_write_clk_control(config, clk, pll, true);
    }

    si5351_get_r_divider(freq_hz, SI5351_MS_FRAC_MIN_HZ, &r_div, &ms_freq_hz);
    uint32_t a, b, c;
    si5351_get_divider(vco_hz, ms_freq_hz, &a, &b, &c);
    if(a < 8 || a > 2048 || (a == 2048 && b > 0)){
        return false;
    }
    bool ms_int = (b == 0) && !(a & 0x01);
    bool state = si5351_write_divider(config, SI5351_REG_MS0 + 8 * clk, a, b, c, r_div, false);
    state &= si5351_write_clk_control(config, clk, pll, ms_int);
    return state;
}


bool si5351_set_frequency(si5351_t *config, uint8_t clk, uint8_t pll, uint32_t freq_hz){
    if(clk >= SI5351_NUM_CLK || pll > SI5351_PLLB || freq_hz < SI5351_FREQ_MIN_HZ || freq_hz > SI5351_FREQ_MAX_HZ){
        return false;
    }

    uint8_t r_div;
    uint32_t ms_freq_hz;
    si5351_get_r_divider(freq_hz, (clk >= 6) ? SI5351_MS67_MIN_HZ : SI5351_MS_FRAC_MIN_HZ, &r_div, &ms_freq_hz);

    // Output above 150 MHz: MultiSynth divides by 4, the VCO runs at 4 * f
    if(ms_freq_hz > SI5351_MS_DIVBY4_HZ){
        if(clk >= 6){
            return false;
        }
        bool state = si5351_set_pll_frequency(config, pll, 4 * ms_freq_hz);
        state &= si5351_write_divider(config, SI5351_REG_MS0 + 8 * clk, 4, 0, 1, r_div, true);
        state &= si5351_write_clk_control(config, clk, pll, true);
        return state;
    }

    // Even integer divider with the highest VCO frequency
    uint32_t divider = (SI5351_VCO_MAX_HZ / ms_freq_hz) & ~0x01u;
    if(clk >= 6 && divider > 254){
        divider = 254;
    }
    if(clk < 6 && divider > 2048){
        divider = 2048;
    }
    uint64_t vco_hz = (uint64_t)divider * ms_freq_hz;
    if(divider < 6 || vco_hz < SI5351_VCO_MIN_HZ || vco_hz > SI5351_VCO_MAX_HZ){
        return false;
    }

    bool state = si5351_set_pll_frequency(config, pll, (uint32_t)vco_hz);
    if(clk >= 6){
        state &= si5351_write_ms67(config, clk, divider, r_div);
    } else {
        state &= si5351_write_divider(config, SI5351_REG_MS0 + 8 * clk, divider, 0, 1, r_div, false);
    }
    state &= si5351_write_clk_control(config, clk, pll, true);
    return state;
}


bool si5351_enable_output(si5351_t *config, uint8_t clk, bool enable){
    if(clk >= SI5351_NUM_CLK){
        return false;
    }
    bool state = si5351_update_bits(config, SI5351_REG_CLK0_CTRL + clk, SI5351_CLK_PDN, enable ? 0x00 : SI5351_CLK_PDN);
    state &= si5351_update_bits(config, SI5351_REG_OUTPUT_ENABLE, (uint8_t)(1u << clk), enable ? 0x00 : (uint8_t)(1u << clk));
    return state;
}


bool si5351_set_drive_strength(si5351_t *config, uint8_t clk, uint8_t drive){
    if(clk >= SI5351_NUM_CLK){
        return false;
    }
    return si5351_update_bits(config, SI5351_REG_CLK0_CTRL + clk, SI5351_CLK_IDRV, drive);
}
