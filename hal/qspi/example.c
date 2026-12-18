#include <stdio.h>
#include "pico/stdlib.h"

#include "hal/qspi/qspi.h"


// Commands of the W25Q16JV flash on the ENv6 FPGA boards
#define FLASH_WRITE_ENABLE      0x06
#define FLASH_READ_SR1          0x05
#define FLASH_READ_SR2          0x35
#define FLASH_WRITE_SR2         0x31
#define FLASH_JEDEC_ID          0x9F
#define FLASH_SECTOR_ERASE      0x20
#define FLASH_QUAD_PAGE_PROGRAM 0x32
#define FLASH_FAST_READ_QUAD    0x6B
#define FLASH_FAST_READ_QUAD_IO 0xEB

#define GPIO_CSN                13      // SPI1_CS of the ENv6 base board
#define GPIO_FPGA_CFG_RESET     19      // FPGA_CFG_1: holds the FPGA in reset, so it does not use the flash lines


static qspi_rp2_t qspi_env6 = {
    .pin_mosi = 15,     // SPI1_TX = IO0
    .pin_sclk = 14,     // SPI1_SCK
    .pin_miso = 12,     // SPI1_RX = IO1
    .pin_io2 = 16,      // QSPI_IO2
    .pin_io3 = 17,      // QSPI_IO3
    .pio_mod = pio1,
    .fqspi_khz = 10000,
    .init_done = false
};


static uint8_t flash_read_register(uint8_t cmd){
    uint8_t tx[2] = {cmd, 0x00};
    uint8_t rx[2] = {0};
    receive_data_qspi_module(&qspi_env6, GPIO_CSN, tx, rx, 2);
    return rx[1];
}


static void flash_wait_busy(void){
    while(flash_read_register(FLASH_READ_SR1) & 0x01){
        sleep_us(100);
    }
}


static void flash_write_enable(void){
    uint8_t cmd = FLASH_WRITE_ENABLE;
    send_data_qspi_module(&qspi_env6, GPIO_CSN, &cmd, 1);
}


int main(){
    stdio_init_all();
    sleep_ms(1000);

    gpio_init(GPIO_FPGA_CFG_RESET);
    gpio_set_dir(GPIO_FPGA_CFG_RESET, GPIO_OUT);
    gpio_put(GPIO_FPGA_CFG_RESET, false);

    gpio_init(GPIO_CSN);
    gpio_set_dir(GPIO_CSN, GPIO_OUT);
    gpio_put(GPIO_CSN, true);

    if(!configure_qspi_module(&qspi_env6)){
        printf("Configuration of the Quad-SPI failed\n");
    }

    // --- JEDEC ID (single mode)
    uint8_t tx_id[4] = {FLASH_JEDEC_ID, 0, 0, 0};
    uint8_t rx_id[4] = {0};
    receive_data_qspi_module(&qspi_env6, GPIO_CSN, tx_id, rx_id, 4);
    printf("JEDEC ID: %02x %02x %02x\n", rx_id[1], rx_id[2], rx_id[3]);

    // --- Enable the quad mode (QE bit in status register 2)
    if(!(flash_read_register(FLASH_READ_SR2) & 0x02)){
        flash_write_enable();
        uint8_t tx_sr2[2] = {FLASH_WRITE_SR2, 0x02};
        send_data_qspi_module(&qspi_env6, GPIO_CSN, tx_sr2, 2);
        flash_wait_busy();
    }
    printf("Status register 2: 0x%02x\n", flash_read_register(FLASH_READ_SR2));

    // --- Erase the last sector and write one page in quad mode
    const uint32_t address = 0x1FF000;
    uint8_t page[256];
    for(uint16_t idx = 0; idx < sizeof(page); idx++){
        page[idx] = (uint8_t)(idx * 7 + 3);
    }
    flash_write_enable();
    uint8_t tx_erase[4] = {FLASH_SECTOR_ERASE, (uint8_t)(address >> 16), (uint8_t)(address >> 8), (uint8_t)address};
    send_data_qspi_module(&qspi_env6, GPIO_CSN, tx_erase, 4);
    flash_wait_busy();

    const qspi_command_t cmd_program = {
        .instruction = FLASH_QUAD_PAGE_PROGRAM, .instruction_lanes = QSPI_LANES_SINGLE,
        .address = address, .address_bytes = 3, .address_lanes = QSPI_LANES_SINGLE,
        .mode_lanes = 0, .dummy_cycles = 0, .data_lanes = QSPI_LANES_QUAD
    };
    flash_write_enable();
    write_command_qspi_module(&qspi_env6, GPIO_CSN, &cmd_program, page, sizeof(page));
    flash_wait_busy();

    // --- Read back: fast read quad output (1-1-4) and fast read quad I/O (1-4-4)
    const qspi_command_t cmd_read_quad = {
        .instruction = FLASH_FAST_READ_QUAD, .instruction_lanes = QSPI_LANES_SINGLE,
        .address = address, .address_bytes = 3, .address_lanes = QSPI_LANES_SINGLE,
        .mode_lanes = 0, .dummy_cycles = 8, .data_lanes = QSPI_LANES_QUAD
    };
    const qspi_command_t cmd_read_quad_io = {
        .instruction = FLASH_FAST_READ_QUAD_IO, .instruction_lanes = QSPI_LANES_SINGLE,
        .address = address, .address_bytes = 3, .address_lanes = QSPI_LANES_QUAD,
        .mode_bits = 0x00, .mode_lanes = QSPI_LANES_QUAD, .dummy_cycles = 4, .data_lanes = QSPI_LANES_QUAD
    };
    uint8_t read_back[256];
    const qspi_command_t *cmds[2] = {&cmd_read_quad, &cmd_read_quad_io};
    for(uint8_t num = 0; num < 2; num++){
        read_command_qspi_module(&qspi_env6, GPIO_CSN, cmds[num], read_back, sizeof(read_back));
        uint16_t errors = 0;
        for(uint16_t idx = 0; idx < sizeof(page); idx++){
            errors += (read_back[idx] != page[idx]);
        }
        printf("Read 0x%02x: %d errors\n", cmds[num]->instruction, errors);
    }

    while(true){
        sleep_ms(1000);
    }
}
