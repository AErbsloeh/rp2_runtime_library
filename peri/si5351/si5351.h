#ifndef SI5351_H_
#define SI5351_H_


#include "hal/i2c/i2c.h"


// More informations on: https://www.skyworksinc.com/-/media/Skyworks/SL/documents/public/data-sheets/Si5351-B.pdf
// and the register description in AN619 (Manually Generating an Si5351 Register Map).
// The Si5351A has two PLLs (PLLA, PLLB, VCO 600 ... 900 MHz) and up to eight outputs (QFN-20: CLK0 ... CLK7, MSOP-10: CLK0 ... CLK2).
// CLK0 ... CLK5 use fractional dividers (8 kHz ... 200 MHz), CLK6 and CLK7 only even integer dividers (6 ... 254).
// ================================= DEFINITIONS =================================
#define SI5351_I2C_ADDR_DEFAULT     0x60    // A0 = low (QFN-20), MSOP-10 always 0x60
#define SI5351_I2C_ADDR_A0_HIGH     0x61    // A0 = high (QFN-20, ENv6 FPGA boards)

#define SI5351_PLLA                 0x00
#define SI5351_PLLB                 0x01

#define SI5351_NUM_CLK              8

#define SI5351_DRIVE_2MA            0x00
#define SI5351_DRIVE_4MA            0x01
#define SI5351_DRIVE_6MA            0x02
#define SI5351_DRIVE_8MA            0x03

#define SI5351_XTAL_LOAD_6PF        0x52
#define SI5351_XTAL_LOAD_8PF        0x92
#define SI5351_XTAL_LOAD_10PF       0xD2

#define SI5351_FREQ_MIN_HZ          8000
#define SI5351_FREQ_MAX_HZ          200000000
#define SI5351_VCO_MIN_HZ           600000000
#define SI5351_VCO_MAX_HZ           900000000


/*! \brief Struct for configuring the clock generator Si5351A from Skyworks (Silicon Labs)
* \param i2c            Pointer to the I2C handler
* \param adr            I2C address of the device (0x60 or 0x61, depends on pin A0)
* \param xtal_freq_hz   Frequency of the crystal in Hz (25 MHz or 27 MHz)
* \param xtal_load      Internal load capacitance of the crystal (SI5351_XTAL_LOAD_*)
* \param gpio_oe        GPIO number of the output enable line of the MCU (255: not used)
* \param oe_active_low  Boolean if the output enable line is active low (OEB pin of the Si5351A)
* \param pll_freq_hz    Actual VCO frequency of PLLA and PLLB in Hz (set by the driver)
* \param init_done      Boolean if the initialization is done
*/
typedef struct {
    i2c_rp2_t *i2c;
    uint8_t adr;
    uint32_t xtal_freq_hz;
    uint8_t xtal_load;
    uint8_t gpio_oe;
    bool oe_active_low;
    uint32_t pll_freq_hz[2];
    bool init_done;
} si5351_t;


static si5351_t DEVICE_SI5351_DEFAULT = {
    .i2c = &DEVICE_I2C_DEFAULT,
    .adr = SI5351_I2C_ADDR_DEFAULT,
    .xtal_freq_hz = 25000000,
    .xtal_load = SI5351_XTAL_LOAD_10PF,
    .gpio_oe = 255,
    .oe_active_low = true,
    .pll_freq_hz = {0, 0},
    .init_done = false
};


// ================================= FUNCTIONS =================================
/*! \brief Function for initialising the Si5351A: waits for the end of the device initialization, disables and powers down all outputs,
*         selects the crystal as PLL source and writes the load capacitance. The output enable line (if used) is set to inactive
* \param config     Pointer to the device configuration
* \return           Boolean if the device answers and the initialization is done
*/
bool si5351_init(si5351_t *config);


/*! \brief Function for reading one register of the device
* \param config     Pointer to the device configuration
* \param reg        Register address
* \param data       Pointer to the read value
* \return           Boolean if the transmission was successful
*/
bool si5351_read_register(si5351_t *config, uint8_t reg, uint8_t *data);


/*! \brief Function for writing one register of the device
* \param config     Pointer to the device configuration
* \param reg        Register address
* \param data       Value to be written
* \return           Boolean if the transmission was successful
*/
bool si5351_write_register(si5351_t *config, uint8_t reg, uint8_t data);


/*! \brief Function for reading the device status (register 0: bit 7 SYS_INIT, bit 6 LOL_B, bit 5 LOL_A, bit 4 LOS)
* \param config     Pointer to the device configuration
* \param status     Pointer to the status register
* \return           Boolean if the transmission was successful
*/
bool si5351_read_status(si5351_t *config, uint8_t *status);


/*! \brief Function for setting the VCO frequency of a PLL (600 ... 900 MHz) and resetting the PLL.
*         All outputs using this PLL change their frequency, call si5351_set_output_frequency() afterwards
* \param config     Pointer to the device configuration
* \param pll        Selected PLL (SI5351_PLLA, SI5351_PLLB)
* \param vco_hz     VCO frequency in Hz
* \return           Boolean if the value is in range and the transmission was successful
*/
bool si5351_set_pll_frequency(si5351_t *config, uint8_t pll, uint32_t vco_hz);


/*! \brief Function for setting the output frequency of one output from the actual frequency of the PLL (fractional divider,
*         several outputs can use the same PLL). The PLL has to be set before with si5351_set_pll_frequency()
* \param config     Pointer to the device configuration
* \param clk        Selected output (0 ... 7, CLK6 and CLK7 only with even integer dividers)
* \param pll        Selected PLL (SI5351_PLLA, SI5351_PLLB)
* \param freq_hz    Output frequency in Hz
* \return           Boolean if the frequency can be generated and the transmission was successful
*/
bool si5351_set_output_frequency(si5351_t *config, uint8_t clk, uint8_t pll, uint32_t freq_hz);


/*! \brief Function for setting the output frequency of one output with lowest jitter: the PLL is set to an even integer
*         multiple of the frequency and the output divider runs in integer mode. The PLL should only be used by this output
* \param config     Pointer to the device configuration
* \param clk        Selected output (0 ... 7)
* \param pll        Selected PLL (SI5351_PLLA, SI5351_PLLB), it is reprogrammed
* \param freq_hz    Output frequency in Hz (8 kHz ... 200 MHz for CLK0 ... CLK5, up to 150 MHz for CLK6 and CLK7)
* \return           Boolean if the frequency can be generated and the transmission was successful
*/
bool si5351_set_frequency(si5351_t *config, uint8_t clk, uint8_t pll, uint32_t freq_hz);


/*! \brief Function for enabling or disabling one output (register 3 and power down bit of the output)
* \param config     Pointer to the device configuration
* \param clk        Selected output (0 ... 7)
* \param enable     Boolean for enabling the output
* \return           Boolean if the transmission was successful
*/
bool si5351_enable_output(si5351_t *config, uint8_t clk, bool enable);


/*! \brief Function for setting the drive strength of one output
* \param config     Pointer to the device configuration
* \param clk        Selected output (0 ... 7)
* \param drive      Drive strength (SI5351_DRIVE_*)
* \return           Boolean if the transmission was successful
*/
bool si5351_set_drive_strength(si5351_t *config, uint8_t clk, uint8_t drive);


/*! \brief Function for controlling the output enable line of the MCU (only if gpio_oe is used)
* \param config     Pointer to the device configuration
* \param enable     Boolean for enabling the outputs
*/
void si5351_set_output_enable_pin(si5351_t *config, bool enable);


#endif
