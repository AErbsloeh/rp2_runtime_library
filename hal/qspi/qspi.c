#include "hal/qspi/qspi.h"
#include "qspi.pio.h"
#include "hardware/gpio.h"
#include "hardware/clocks.h"
#include <string.h>


#define QSPI_PROGRAM_LENGTH     6u
#define QSPI_INSTR_OUT_PINS     2u      // position of "out pins, 4" in qspi.pio
#define QSPI_INSTR_IN_PINS      3u      // position of "in pins, 4" in qspi.pio
#define QSPI_CYCLES_PER_CLOCK   4u      // PIO cycles of one bus clock
#define QSPI_MAX_WIDTH          8u
#define QSPI_MAX_PIN            31u


// ======================= INTERNAL FUNCS =======================
static uint32_t qspi_get_data_mask(qspi_rp2_t *handler){
    return (1u << handler->pin_mosi) | (1u << handler->pin_miso) | (1u << handler->pin_io2) | (1u << handler->pin_io3);
}


static float qspi_get_clkdiv(uint32_t frequency_khz){
    return (float)clock_get_hz(clk_sys) / ((float)frequency_khz * 1000.0f * (float)QSPI_CYCLES_PER_CLOCK);
}


/* Changes the direction of the data lines (bit = 1: output), the state machine waits for the next transfer */
static void qspi_set_pindirs(qspi_rp2_t *handler, uint32_t pindirs){
    if(pindirs == handler->pindirs){
        return;
    }
    pio_sm_set_enabled(handler->pio_mod, handler->sm, false);
    pio_sm_set_pindirs_with_mask(handler->pio_mod, handler->sm, pindirs, qspi_get_data_mask(handler));
    pio_sm_set_enabled(handler->pio_mod, handler->sm, true);
    handler->pindirs = pindirs;
}


static void qspi_set_lanes_out(qspi_rp2_t *handler, uint8_t lanes){
    if(lanes == QSPI_LANES_QUAD){
        qspi_set_pindirs(handler, qspi_get_data_mask(handler));
    } else {
        qspi_set_pindirs(handler, 1u << handler->pin_mosi);
    }
}


/* Pin pattern of the window for one bus clock */
static uint32_t qspi_get_group(qspi_rp2_t *handler, uint8_t lanes, const uint8_t *data_tx, uint32_t clock){
    if(data_tx == NULL){
        return 0;
    }
    if(lanes == QSPI_LANES_QUAD){
        uint8_t byte = data_tx[clock / 2];
        return handler->lut_quad[(clock & 0x01) ? (byte & 0x0F) : (byte >> 4)];
    }
    uint32_t bit = (data_tx[clock / 8] >> (7 - (clock % 8))) & 0x01;
    return bit << handler->pos_io[0];
}


static void qspi_put_group(qspi_rp2_t *handler, uint8_t lanes, uint8_t *data_rx, uint32_t clock, uint32_t group){
    if(data_rx == NULL){
        return;
    }
    if(lanes == QSPI_LANES_QUAD){
        uint8_t nibble = 0;
        for(uint8_t idx = 0; idx < 4; idx++){
            nibble |= (uint8_t)(((group >> handler->pos_io[idx]) & 0x01) << idx);
        }
        data_rx[clock / 2] |= (clock & 0x01) ? nibble : (uint8_t)(nibble << 4);
    } else {
        uint8_t bit = (group >> handler->pos_io[1]) & 0x01;
        data_rx[clock / 8] |= (uint8_t)(bit << (7 - (clock % 8)));
    }
}


/* Runs a number of bus clocks: the state machine gets the number of clocks and the data words, the sampled words are read back.
   One word holds groups_per_word clocks, the last word of the RX FIFO holds the remaining clocks (or none) */
static bool qspi_transfer(qspi_rp2_t *handler, uint8_t lanes, const uint8_t *data_tx, uint8_t *data_rx, uint32_t clocks){
    if(!handler->init_done){
        return false;
    }
    if(clocks == 0){
        return true;
    }

    const uint32_t width = handler->width;
    const uint32_t groups = handler->groups_per_word;
    const uint32_t mask = (1u << width) - 1u;
    const uint32_t tx_words = (clocks + groups - 1) / groups;
    const uint32_t rx_words = clocks / groups + 1;
    uint32_t tx_sent = 0, rx_got = 0, tx_clock = 0, rx_clock = 0;

    pio_sm_put_blocking(handler->pio_mod, handler->sm, clocks - 1);
    while(tx_sent < tx_words || rx_got < rx_words){
        if(tx_sent < tx_words && !pio_sm_is_tx_fifo_full(handler->pio_mod, handler->sm)){
            uint32_t word = 0;
            for(uint32_t idx = 0; idx < groups && tx_clock < clocks; idx++, tx_clock++){
                word |= qspi_get_group(handler, lanes, data_tx, tx_clock) << (idx * width);
            }
            pio_sm_put(handler->pio_mod, handler->sm, word);
            tx_sent++;
        }
        if(rx_got < rx_words && !pio_sm_is_rx_fifo_empty(handler->pio_mod, handler->sm)){
            uint32_t word = pio_sm_get(handler->pio_mod, handler->sm);
            uint32_t num_groups = (rx_got < clocks / groups) ? groups : (clocks % groups);
            uint32_t shift = 32 - num_groups * width;
            for(uint32_t idx = 0; idx < num_groups; idx++, rx_clock++){
                qspi_put_group(handler, lanes, data_rx, rx_clock, (word >> (shift + idx * width)) & mask);
            }
            rx_got++;
        }
    }
    return true;
}


static bool qspi_command_is_valid(const qspi_command_t *cmd){
    bool valid = (cmd->instruction_lanes == 0) || (cmd->instruction_lanes == QSPI_LANES_SINGLE) || (cmd->instruction_lanes == QSPI_LANES_QUAD);
    valid &= cmd->address_bytes <= 4;
    valid &= (cmd->address_bytes == 0) || (cmd->address_lanes == QSPI_LANES_SINGLE) || (cmd->address_lanes == QSPI_LANES_QUAD);
    valid &= (cmd->mode_lanes == 0) || (cmd->mode_lanes == QSPI_LANES_SINGLE) || (cmd->mode_lanes == QSPI_LANES_QUAD);
    valid &= (cmd->data_lanes == QSPI_LANES_SINGLE) || (cmd->data_lanes == QSPI_LANES_QUAD);
    return valid;
}


/* Instruction, address, mode byte and dummy cycles of a command (chip select is already active) */
static bool qspi_command_header(qspi_rp2_t *handler, const qspi_command_t *cmd){
    bool state = true;
    if(cmd->instruction_lanes > 0){
        state &= qspi_write(handler, cmd->instruction_lanes, &cmd->instruction, 1);
    }
    if(cmd->address_bytes > 0){
        uint8_t address[4];
        for(uint8_t idx = 0; idx < cmd->address_bytes; idx++){
            address[idx] = (uint8_t)(cmd->address >> (8 * (cmd->address_bytes - 1 - idx)));
        }
        state &= qspi_write(handler, cmd->address_lanes, address, cmd->address_bytes);
    }
    if(cmd->mode_lanes > 0){
        state &= qspi_write(handler, cmd->mode_lanes, &cmd->mode_bits, 1);
    }
    if(cmd->dummy_cycles > 0){
        state &= qspi_dummy_cycles(handler, cmd->dummy_cycles);
    }
    return state;
}


// ======================= CALLABLE FUNCS =======================
bool configure_qspi_module(qspi_rp2_t *handler){
    handler->init_done = false;
    const uint8_t pins_io[4] = {handler->pin_mosi, handler->pin_miso, handler->pin_io2, handler->pin_io3};

    // --- Window of the data pins
    uint8_t pin_low = 0xFF, pin_high = 0;
    uint32_t used = 1u << (handler->pin_sclk & 0x1F);
    if(handler->pin_sclk > QSPI_MAX_PIN || handler->fqspi_khz == 0){
        return false;
    }
    for(uint8_t idx = 0; idx < 4; idx++){
        if(pins_io[idx] > QSPI_MAX_PIN || (used & (1u << pins_io[idx]))){
            return false;
        }
        used |= 1u << pins_io[idx];
        pin_low = (pins_io[idx] < pin_low) ? pins_io[idx] : pin_low;
        pin_high = (pins_io[idx] > pin_high) ? pins_io[idx] : pin_high;
    }
    handler->pin_base = pin_low;
    handler->width = pin_high - pin_low + 1;
    if(handler->width > QSPI_MAX_WIDTH){
        return false;
    }
    handler->groups_per_word = 32 / handler->width;
    for(uint8_t idx = 0; idx < 4; idx++){
        handler->pos_io[idx] = pins_io[idx] - pin_low;
    }
    for(uint8_t nibble = 0; nibble < 16; nibble++){
        handler->lut_quad[nibble] = 0;
        for(uint8_t idx = 0; idx < 4; idx++){
            handler->lut_quad[nibble] |= (uint8_t)(((nibble >> idx) & 0x01) << handler->pos_io[idx]);
        }
    }

    // --- PIO program with the bit count of the window
    uint16_t instructions[QSPI_PROGRAM_LENGTH];
    memcpy(instructions, qspi_program_instructions, sizeof(instructions));
    instructions[QSPI_INSTR_OUT_PINS] = (uint16_t)((instructions[QSPI_INSTR_OUT_PINS] & ~0x1Fu) | handler->width);
    instructions[QSPI_INSTR_IN_PINS] = (uint16_t)((instructions[QSPI_INSTR_IN_PINS] & ~0x1Fu) | handler->width);
    const pio_program_t program = {
        .instructions = instructions,
        .length = QSPI_PROGRAM_LENGTH,
        .origin = -1
    };
    if(!pio_can_add_program(handler->pio_mod, &program)){
        return false;
    }
    int sm = pio_claim_unused_sm(handler->pio_mod, false);
    if(sm < 0){
        return false;
    }
    handler->sm = (int8_t)sm;
    uint offset = (uint)pio_add_program(handler->pio_mod, &program);

    // --- Pins: SCK and IO0 are outputs, IO1 ... IO3 inputs with pull-up
    const uint32_t mask_all = qspi_get_data_mask(handler) | (1u << handler->pin_sclk);
    for(uint8_t idx = 0; idx < 4; idx++){
        pio_gpio_init(handler->pio_mod, pins_io[idx]);
        gpio_set_slew_rate(pins_io[idx], GPIO_SLEW_RATE_FAST);
    }
    pio_gpio_init(handler->pio_mod, handler->pin_sclk);
    gpio_set_slew_rate(handler->pin_sclk, GPIO_SLEW_RATE_FAST);
    gpio_pull_up(handler->pin_miso);
    gpio_pull_up(handler->pin_io2);
    gpio_pull_up(handler->pin_io3);
    // SPI is synchronous: bypass the input synchroniser of the data lines to reduce the input delay (like the PIO SPI example of the SDK)
    hw_set_bits(&handler->pio_mod->input_sync_bypass, qspi_get_data_mask(handler));

    handler->pindirs = 1u << handler->pin_mosi;
    pio_sm_set_pins_with_mask(handler->pio_mod, handler->sm, 0, mask_all);
    pio_sm_set_pindirs_with_mask(handler->pio_mod, handler->sm, handler->pindirs | (1u << handler->pin_sclk), mask_all);

    // --- State machine
    float clkdiv = qspi_get_clkdiv(handler->fqspi_khz);
    pio_sm_config config = qspi_program_get_default_config(offset);
    sm_config_set_sideset_pins(&config, handler->pin_sclk);
    sm_config_set_out_pins(&config, handler->pin_base, handler->width);
    sm_config_set_in_pins(&config, handler->pin_base);
    sm_config_set_out_shift(&config, true, true, handler->groups_per_word * handler->width);
    sm_config_set_in_shift(&config, true, true, handler->groups_per_word * handler->width);
    sm_config_set_clkdiv(&config, (clkdiv < 1.0f) ? 1.0f : clkdiv);
    pio_sm_init(handler->pio_mod, handler->sm, offset, &config);
    pio_sm_set_enabled(handler->pio_mod, handler->sm, true);

    handler->init_done = true;
    return handler->init_done;
}


bool update_qspi_frequency(qspi_rp2_t *handler, uint32_t frequency_khz){
    if(!handler->init_done || frequency_khz == 0){
        return false;
    }
    float clkdiv = qspi_get_clkdiv(frequency_khz);
    if(clkdiv < 1.0f || clkdiv > 65535.0f){
        return false;
    }
    handler->fqspi_khz = frequency_khz;
    pio_sm_set_clkdiv(handler->pio_mod, handler->sm, clkdiv);
    return true;
}


bool qspi_write(qspi_rp2_t *handler, uint8_t lanes, const uint8_t data_tx[], size_t length){
    if(lanes != QSPI_LANES_SINGLE && lanes != QSPI_LANES_QUAD){
        return false;
    }
    qspi_set_lanes_out(handler, lanes);
    return qspi_transfer(handler, lanes, data_tx, NULL, (uint32_t)length * (8u / lanes));
}


bool qspi_read(qspi_rp2_t *handler, uint8_t lanes, uint8_t data_rx[], size_t length){
    if(lanes != QSPI_LANES_SINGLE && lanes != QSPI_LANES_QUAD){
        return false;
    }
    if(lanes == QSPI_LANES_QUAD){
        qspi_set_pindirs(handler, 0);
    } else {
        qspi_set_lanes_out(handler, QSPI_LANES_SINGLE);
    }
    memset(data_rx, 0, length);
    return qspi_transfer(handler, lanes, NULL, data_rx, (uint32_t)length * (8u / lanes));
}


bool qspi_write_read(qspi_rp2_t *handler, const uint8_t data_tx[], uint8_t data_rx[], size_t length){
    qspi_set_lanes_out(handler, QSPI_LANES_SINGLE);
    memset(data_rx, 0, length);
    return qspi_transfer(handler, QSPI_LANES_SINGLE, data_tx, data_rx, (uint32_t)length * 8u);
}


bool qspi_dummy_cycles(qspi_rp2_t *handler, uint32_t cycles){
    qspi_set_pindirs(handler, 0);
    return qspi_transfer(handler, QSPI_LANES_QUAD, NULL, NULL, cycles);
}


int32_t send_data_qspi_module(qspi_rp2_t *handler, uint8_t gpio_num_csn, const uint8_t data_tx[], size_t length){
    gpio_put(gpio_num_csn, false);
    bool state = qspi_write(handler, QSPI_LANES_SINGLE, data_tx, length);
    gpio_put(gpio_num_csn, true);
    return state ? (int32_t)length : -1;
}


int32_t receive_data_qspi_module(qspi_rp2_t *handler, uint8_t gpio_num_csn, const uint8_t data_tx[], uint8_t data_rx[], size_t length){
    gpio_put(gpio_num_csn, false);
    bool state = qspi_write_read(handler, data_tx, data_rx, length);
    gpio_put(gpio_num_csn, true);
    return state ? (int32_t)length : -1;
}


int32_t write_command_qspi_module(qspi_rp2_t *handler, uint8_t gpio_num_csn, const qspi_command_t *cmd, const uint8_t data_tx[], size_t length){
    if(!handler->init_done || !qspi_command_is_valid(cmd)){
        return -1;
    }
    gpio_put(gpio_num_csn, false);
    bool state = qspi_command_header(handler, cmd);
    if(length > 0){
        state &= qspi_write(handler, cmd->data_lanes, data_tx, length);
    }
    gpio_put(gpio_num_csn, true);
    return state ? (int32_t)length : -1;
}


int32_t read_command_qspi_module(qspi_rp2_t *handler, uint8_t gpio_num_csn, const qspi_command_t *cmd, uint8_t data_rx[], size_t length){
    if(!handler->init_done || !qspi_command_is_valid(cmd)){
        return -1;
    }
    gpio_put(gpio_num_csn, false);
    bool state = qspi_command_header(handler, cmd);
    if(length > 0){
        state &= qspi_read(handler, cmd->data_lanes, data_rx, length);
    }
    gpio_put(gpio_num_csn, true);
    return state ? (int32_t)length : -1;
}
