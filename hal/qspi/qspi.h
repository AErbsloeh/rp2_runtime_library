#ifndef HAL_QSPI_H_
#define HAL_QSPI_H_


#include "pico/stdlib.h"
#include "hardware/pio.h"


// Quad-SPI master (SPI mode 0, MSB first) with a PIO state machine of the RP2xxx.
// The data lines IO0 ... IO3 have to lie in a window of at most 8 consecutive GPIOs (any order, other pins in the window are not
// changed if they are not used by the same PIO). SCK is free. The chip select line is a normal GPIO, controlled by the CPU (like hal_spi).
// All pins have to be in the range GPIO 0 ... 31.
// Throughput: one bus clock needs four PIO cycles, the maximum clock is f_sys / 4 (e.g. 37.5 MHz at 150 MHz).
// Reading: the data is sampled two PIO cycles after the falling edge of SCK. With level shifters between MCU and device
// (e.g. TXB0108 on the ENv6 GateMate board) use about 15 MHz or less, without level shifters up to f_sys / 4 is possible.
// ========================================= DEFINITION ===============================================
#define QSPI_LANES_SINGLE   1   // data on IO0 (MOSI) and IO1 (MISO), IO2 and IO3 are inputs with pull-up (WP / HOLD of a flash)
#define QSPI_LANES_QUAD     4   // data on IO0 ... IO3, one nibble per clock (high nibble first)

/*! \brief Struct handler for configuring the Quad-SPI interface (PIO) of the RP2xxx
* \param pin_mosi           GPIO num of IO0 (MOSI in single mode)
* \param pin_sclk           GPIO num of the serial clock line (SCLK)
* \param pin_miso           GPIO num of IO1 (MISO in single mode)
* \param pin_io2            GPIO num of IO2 (WP of a flash in single mode)
* \param pin_io3            GPIO num of IO3 (HOLD of a flash in single mode)
* \param pio_mod            PIO module (pio0, pio1, ...)
* \param fqspi_khz          Used SPI clock [in kHz]
* \param init_done          Boolean if initilization of the module is done
* \param sm                 Used state machine (set by configure_qspi_module)
* \param pin_base           Lowest data pin of the window (set by configure_qspi_module)
* \param width              Width of the pin window (set by configure_qspi_module)
* \param groups_per_word    Number of bus clocks in one FIFO word (set by configure_qspi_module)
* \param pos_io             Position of IO0 ... IO3 in the pin window (set by configure_qspi_module)
* \param lut_quad           Pin pattern for each nibble (set by configure_qspi_module)
* \param pindirs            Actual direction of the data pins (set by the driver)
*/
typedef struct{
    uint8_t pin_mosi;
    uint8_t pin_sclk;
    uint8_t pin_miso;
    uint8_t pin_io2;
    uint8_t pin_io3;
    PIO pio_mod;
    uint32_t fqspi_khz;
    bool init_done;
    int8_t sm;
    uint8_t pin_base;
    uint8_t width;
    uint8_t groups_per_word;
    uint8_t pos_io[4];
    uint8_t lut_quad[16];
    uint32_t pindirs;
} qspi_rp2_t;


/*! \brief Struct for a complete command of a (flash) device in one chip select frame: instruction, address, dummy cycles and data
* \param instruction        Instruction byte
* \param instruction_lanes  Lanes of the instruction (0: no instruction, QSPI_LANES_SINGLE, QSPI_LANES_QUAD)
* \param address            Address (MSB first)
* \param address_bytes      Number of address bytes (0 ... 4)
* \param address_lanes      Lanes of the address (QSPI_LANES_SINGLE, QSPI_LANES_QUAD)
* \param mode_bits          Mode byte after the address, e.g. 0xF0 for the continuous read mode of a flash (only sent if mode_lanes > 0)
* \param mode_lanes         Lanes of the mode byte (0: no mode byte, QSPI_LANES_SINGLE, QSPI_LANES_QUAD)
* \param dummy_cycles       Number of dummy clocks (data lines are inputs)
* \param data_lanes         Lanes of the data phase (QSPI_LANES_SINGLE, QSPI_LANES_QUAD)
*/
typedef struct{
    uint8_t instruction;
    uint8_t instruction_lanes;
    uint32_t address;
    uint8_t address_bytes;
    uint8_t address_lanes;
    uint8_t mode_bits;
    uint8_t mode_lanes;
    uint8_t dummy_cycles;
    uint8_t data_lanes;
} qspi_command_t;


// ========================================= FUNCTIONS (LIKE HAL_SPI) ===============================================
/*! \brief Function for configuring the Quad-SPI interface (claims a state machine, loads the PIO program, configures the pins)
* \param handler        Pointer to struct for setting-up the Quad-SPI interface module
* \return               Bool if configuration was successful (false: pins not in one window of 8 GPIOs, no free state machine or program memory)
*/
bool configure_qspi_module(qspi_rp2_t *handler);


/*! \brief Function for updating the clock frequency of the Quad-SPI interface
* \param handler        Pointer to struct of the Quad-SPI interface module
* \param frequency_khz  New SPI clock [in kHz] (maximum f_sys / 4)
* \return               Bool if the frequency was set
*/
bool update_qspi_frequency(qspi_rp2_t *handler, uint32_t frequency_khz);


/*! \brief Function for sending data in single mode (IO0) with chip select (like send_data_spi_module)
* \param handler        Pointer to struct of the Quad-SPI interface module
* \param gpio_num_csn   GPIO number of used CSN (has to be configured as output by the user)
* \param data_tx        Data array (uint8_t) for sending data
* \param length         Number of bytes to send
* \return               Number of written bytes
*/
int32_t send_data_qspi_module(qspi_rp2_t *handler, uint8_t gpio_num_csn, const uint8_t data_tx[], size_t length);


/*! \brief Function for sending and receiving data in single mode (IO0 out, IO1 in) with chip select (like receive_data_spi_module)
* \param handler        Pointer to struct of the Quad-SPI interface module
* \param gpio_num_csn   GPIO number of used CSN (has to be configured as output by the user)
* \param data_tx        Data array (uint8_t) for sending data
* \param data_rx        Data array (uint8_t) for getting data
* \param length         Number of bytes to send/receive
* \return               Number of written/read bytes
*/
int32_t receive_data_qspi_module(qspi_rp2_t *handler, uint8_t gpio_num_csn, const uint8_t data_tx[], uint8_t data_rx[], size_t length);


/*! \brief Function for a command with a write data phase (e.g. quad page program 0x32) in one chip select frame
* \param handler        Pointer to struct of the Quad-SPI interface module
* \param gpio_num_csn   GPIO number of used CSN
* \param cmd            Pointer to the command description
* \param data_tx        Data array (uint8_t) for sending data (NULL if length is 0)
* \param length         Number of data bytes
* \return               Number of written data bytes (-1 if the command is not valid)
*/
int32_t write_command_qspi_module(qspi_rp2_t *handler, uint8_t gpio_num_csn, const qspi_command_t *cmd, const uint8_t data_tx[], size_t length);


/*! \brief Function for a command with a read data phase (e.g. fast read quad output 0x6B, fast read quad I/O 0xEB) in one chip select frame
* \param handler        Pointer to struct of the Quad-SPI interface module
* \param gpio_num_csn   GPIO number of used CSN
* \param cmd            Pointer to the command description
* \param data_rx        Data array (uint8_t) for getting data
* \param length         Number of data bytes
* \return               Number of read data bytes (-1 if the command is not valid)
*/
int32_t read_command_qspi_module(qspi_rp2_t *handler, uint8_t gpio_num_csn, const qspi_command_t *cmd, uint8_t data_rx[], size_t length);


// ========================================= LOW-LEVEL FUNCTIONS (WITHOUT CHIP SELECT) ===============================================
/*! \brief Function for sending data without chip select (the data lines of the lanes are outputs)
* \param handler        Pointer to struct of the Quad-SPI interface module
* \param lanes          QSPI_LANES_SINGLE or QSPI_LANES_QUAD
* \param data_tx        Data array (uint8_t) for sending data
* \param length         Number of bytes
* \return               Bool if the transfer was done
*/
bool qspi_write(qspi_rp2_t *handler, uint8_t lanes, const uint8_t data_tx[], size_t length);


/*! \brief Function for receiving data without chip select (single: IO0 sends zeros, quad: all data lines are inputs)
* \param handler        Pointer to struct of the Quad-SPI interface module
* \param lanes          QSPI_LANES_SINGLE or QSPI_LANES_QUAD
* \param data_rx        Data array (uint8_t) for getting data
* \param length         Number of bytes
* \return               Bool if the transfer was done
*/
bool qspi_read(qspi_rp2_t *handler, uint8_t lanes, uint8_t data_rx[], size_t length);


/*! \brief Function for sending and receiving data in single mode without chip select (IO0 out, IO1 in)
* \param handler        Pointer to struct of the Quad-SPI interface module
* \param data_tx        Data array (uint8_t) for sending data
* \param data_rx        Data array (uint8_t) for getting data
* \param length         Number of bytes
* \return               Bool if the transfer was done
*/
bool qspi_write_read(qspi_rp2_t *handler, const uint8_t data_tx[], uint8_t data_rx[], size_t length);


/*! \brief Function for clocking dummy cycles without chip select (all data lines are inputs)
* \param handler        Pointer to struct of the Quad-SPI interface module
* \param cycles         Number of clocks
* \return               Bool if the transfer was done
*/
bool qspi_dummy_cycles(qspi_rp2_t *handler, uint32_t cycles);


#endif
