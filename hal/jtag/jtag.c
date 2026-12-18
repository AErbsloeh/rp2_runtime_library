#include "hal/jtag/jtag.h"
#include "hardware/gpio.h"
#include "hardware/clocks.h"


// ======================= INTERNAL FUNCS =======================
static inline void jtag_delay(jtag_t *config){
    busy_wait_at_least_cycles(config->half_period);
}


static void jtag_init_output(uint8_t pin, bool value){
    gpio_init(pin);
    gpio_put(pin, value);
    gpio_set_dir(pin, GPIO_OUT);
}


static bool jtag_get_bit(const uint8_t *data, uint32_t idx){
    return (data[idx / 8] >> (idx % 8)) & 0x01;
}


static void jtag_set_bit(uint8_t *data, uint32_t idx, bool value){
    if(value){
        data[idx / 8] |= (uint8_t)(1u << (idx % 8));
    } else {
        data[idx / 8] &= (uint8_t)~(1u << (idx % 8));
    }
}


/* Shift-xR: shifts num_bits, the last bit is shifted with TMS = 1 (Exit1), then Update and Run-Test/Idle */
static void jtag_shift_bits(jtag_t *config, const uint8_t *data_tdi, bool tdi_default, uint8_t *data_tdo, uint32_t num_bits){
    for(uint32_t idx = 0; idx < num_bits; idx++){
        bool tdi = (data_tdi != NULL) ? jtag_get_bit(data_tdi, idx) : tdi_default;
        bool tdo = jtag_clock(config, idx == num_bits - 1, tdi);
        if(data_tdo != NULL){
            jtag_set_bit(data_tdo, idx, tdo);
        }
    }
    jtag_clock(config, true, false);    // Exit1 -> Update
    jtag_clock(config, false, false);   // Update -> Run-Test/Idle
}


// ======================= CALLABLE FUNCS =======================
void jtag_set_frequency(jtag_t *config, uint32_t freq_khz){
    if(freq_khz == 0){
        freq_khz = 1;
    }
    config->freq_khz = freq_khz;
    config->half_period = clock_get_hz(clk_sys) / (2000u * freq_khz);
}


bool jtag_init(jtag_t *config){
    jtag_set_frequency(config, config->freq_khz);

    jtag_init_output(config->pin_tck, false);
    jtag_init_output(config->pin_tms, true);
    jtag_init_output(config->pin_tdi, false);
    gpio_init(config->pin_tdo);
    gpio_set_dir(config->pin_tdo, GPIO_IN);
    gpio_pull_up(config->pin_tdo);

    config->init_done = true;
    jtag_reset_tap(config);
    return config->init_done;
}


void jtag_release(jtag_t *config){
    const uint8_t pins[4] = {config->pin_tck, config->pin_tms, config->pin_tdi, config->pin_tdo};
    for(uint8_t idx = 0; idx < 4; idx++){
        gpio_set_dir(pins[idx], GPIO_IN);
        gpio_disable_pulls(pins[idx]);
    }
    config->init_done = false;
}


bool jtag_clock(jtag_t *config, bool tms, bool tdi){
    gpio_put(config->pin_tms, tms);
    gpio_put(config->pin_tdi, tdi);
    jtag_delay(config);
    bool tdo = gpio_get(config->pin_tdo);
    gpio_put(config->pin_tck, true);
    jtag_delay(config);
    gpio_put(config->pin_tck, false);
    return tdo;
}


void jtag_reset_tap(jtag_t *config){
    for(uint8_t idx = 0; idx < 5; idx++){
        jtag_clock(config, true, false);
    }
    jtag_clock(config, false, false);
}


void jtag_run_idle(jtag_t *config, uint32_t cycles){
    for(uint32_t idx = 0; idx < cycles; idx++){
        jtag_clock(config, false, false);
    }
}


void jtag_shift_ir(jtag_t *config, const uint8_t *data_tdi, uint8_t *data_tdo, uint32_t num_bits){
    if(num_bits == 0){
        return;
    }
    // Run-Test/Idle -> Select-DR -> Select-IR -> Capture-IR -> Shift-IR
    jtag_clock(config, true, false);
    jtag_clock(config, true, false);
    jtag_clock(config, false, false);
    jtag_clock(config, false, false);
    jtag_shift_bits(config, data_tdi, true, data_tdo, num_bits);
}


void jtag_shift_dr(jtag_t *config, const uint8_t *data_tdi, uint8_t *data_tdo, uint32_t num_bits){
    if(num_bits == 0){
        return;
    }
    // Run-Test/Idle -> Select-DR -> Capture-DR -> Shift-DR
    jtag_clock(config, true, false);
    jtag_clock(config, false, false);
    jtag_clock(config, false, false);
    jtag_shift_bits(config, data_tdi, false, data_tdo, num_bits);
}


uint8_t jtag_scan_chain(jtag_t *config, uint32_t *idcodes, uint8_t max_devices){
    // After the reset all devices have IDCODE (bit 0 = 1) or BYPASS (one 0 bit) in the data register
    jtag_reset_tap(config);
    jtag_clock(config, true, false);
    jtag_clock(config, false, false);
    jtag_clock(config, false, false);

    // In Shift-DR TDI = 1 is shifted in: the chain ends when 32 ones are read
    uint8_t num_devices = 0;
    bool chain_end = false;
    while(!chain_end && num_devices < max_devices){
        if(!jtag_clock(config, false, true)){
            idcodes[num_devices++] = 0;
            continue;
        }
        uint32_t idcode = 0x01;
        for(uint8_t idx = 1; idx < 32; idx++){
            idcode |= (uint32_t)jtag_clock(config, false, true) << idx;
        }
        if(idcode == 0xFFFFFFFFu){
            chain_end = true;
        } else {
            idcodes[num_devices++] = idcode;
        }
    }

    // Shift-DR -> Exit1 -> Update -> Run-Test/Idle
    jtag_clock(config, true, true);
    jtag_clock(config, true, false);
    jtag_clock(config, false, false);
    return chain_end ? num_devices : 0;
}
