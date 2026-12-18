#ifndef LP873300_H_
#define LP873300_H_


#include "hal/i2c/i2c.h"


// More informations on: https://www.ti.com/lit/gpn/lp8733 (LP8733xx, the LP873300 is one OTP variant of this family)
// The LP873300 has four outputs: two buck converters (0.7 ... 3.36 V, 3 A) and two LDOs (0.8 ... 3.3 V, 300 mA).
// The start values (voltages, enable by EN pin, delays) are defined by the OTP of the variant and can be overwritten via I2C.
// ENv6 base board: PSU1 = BUCK0, PSU2 = BUCK1, PSU3 = LDO0, PSU4 = LDO1, the EN pin is not connected (use lp873300_set_en_pin_control(..., false)).
// ================================= DEFINITIONS =================================
#define LP873300_I2C_ADDR_DEFAULT   0x60

#define LP873300_CH_BUCK0           0x00
#define LP873300_CH_BUCK1           0x01
#define LP873300_CH_LDO0            0x02
#define LP873300_CH_LDO1            0x03
#define LP873300_NUM_CHANNELS       4

#define LP873300_BUCK_MIN_MV        700
#define LP873300_BUCK_MAX_MV        3360
#define LP873300_LDO_MIN_MV         800
#define LP873300_LDO_MAX_MV         3300


/*! \brief Struct for configuring the programmable power supply LP873300 (LP8733xx) from Texas Instruments
* \param i2c        Pointer to the I2C handler
* \param adr        I2C address of the device (default: 0x60)
* \param init_done  Boolean if the initialization is done
*/
typedef struct {
    i2c_rp2_t *i2c;
    uint8_t adr;
    bool init_done;
} lp873300_t;


static lp873300_t DEVICE_LP873300_DEFAULT = {
    .i2c = &DEVICE_I2C_DEFAULT,
    .adr = LP873300_I2C_ADDR_DEFAULT,
    .init_done = false
};


/*! \brief Struct with the state of one output of the LP873300
* \param enabled        Boolean if the output is enabled
* \param power_good     Boolean if the output voltage is valid
* \param current_limit  Boolean if the current limit of the output is active
*/
typedef struct {
    bool enabled;
    bool power_good;
    bool current_limit;
} lp873300_state_t;


// ================================= FUNCTIONS =================================
/*! \brief Function for initialising the LP873300 (checks the communication by reading the device revision, no output is changed)
* \param config     Pointer to the device configuration
* \return           Boolean if the device answers
*/
bool lp873300_init(lp873300_t *config);


/*! \brief Function for reading one register of the device
* \param config     Pointer to the device configuration
* \param reg        Register address
* \param data       Pointer to the read value
* \return           Boolean if the transmission was successful
*/
bool lp873300_read_register(lp873300_t *config, uint8_t reg, uint8_t *data);


/*! \brief Function for writing one register of the device
* \param config     Pointer to the device configuration
* \param reg        Register address
* \param data       Value to be written
* \return           Boolean if the transmission was successful
*/
bool lp873300_write_register(lp873300_t *config, uint8_t reg, uint8_t data);


/*! \brief Function for reading the device and OTP revision (DEV_REV and OTP_REV register)
* \param config     Pointer to the device configuration
* \param dev_rev    Pointer to the content of the DEV_REV register
* \param otp_rev    Pointer to the content of the OTP_REV register (OTP variant)
* \return           Boolean if the transmission was successful
*/
bool lp873300_read_revision(lp873300_t *config, uint8_t *dev_rev, uint8_t *otp_rev);


/*! \brief Function for setting the output voltage of one channel. Values between the steps are rounded down to the next lower step
*         (Buck: 10 mV below 0.73 V, 5 mV up to 1.4 V, 20 mV above 1.4 V; LDO: 100 mV)
* \param config     Pointer to the device configuration
* \param channel    Selected output (LP873300_CH_BUCK0, LP873300_CH_BUCK1, LP873300_CH_LDO0, LP873300_CH_LDO1)
* \param voltage_mv Output voltage in mV
* \return           Boolean if the value is in range and the transmission was successful
*/
bool lp873300_set_voltage_mv(lp873300_t *config, uint8_t channel, uint16_t voltage_mv);


/*! \brief Function for reading the programmed output voltage of one channel
* \param config     Pointer to the device configuration
* \param channel    Selected output (LP873300_CH_*)
* \return           Output voltage in mV (0 if the transmission failed or the register value is reserved)
*/
uint16_t lp873300_get_voltage_mv(lp873300_t *config, uint8_t channel);


/*! \brief Function for enabling or disabling one output via I2C (BUCKx_EN / LDOx_EN bit)
*         If the EN pin control of the output is active (see lp873300_set_en_pin_control), the output is only on if also the EN pin is high
* \param config     Pointer to the device configuration
* \param channel    Selected output (LP873300_CH_*)
* \param enable     Boolean for enabling the output
* \return           Boolean if the transmission was successful
*/
bool lp873300_enable_output(lp873300_t *config, uint8_t channel, bool enable);


/*! \brief Function for defining if the EN pin controls the output in addition to the enable bit (BUCKx_EN_PIN_CTRL / LDOx_EN_PIN_CTRL)
* \param config     Pointer to the device configuration
* \param channel    Selected output (LP873300_CH_*)
* \param use_en_pin Boolean, true: enable bit AND EN pin, false: only the enable bit controls the output
* \return           Boolean if the transmission was successful
*/
bool lp873300_set_en_pin_control(lp873300_t *config, uint8_t channel, bool use_en_pin);


/*! \brief Function for reading the actual state of one output (BUCK_STAT / LDO_STAT register)
* \param config     Pointer to the device configuration
* \param channel    Selected output (LP873300_CH_*)
* \param state      Pointer to the state of the output
* \return           Boolean if the transmission was successful
*/
bool lp873300_get_output_state(lp873300_t *config, uint8_t channel, lp873300_state_t *state);


/*! \brief Function for reading and clearing the latched interrupt flags (INT_TOP_1, INT_TOP_2, INT_BUCK, INT_LDO)
* \param config     Pointer to the device configuration
* \param flags      Array with four bytes for the content of INT_TOP_1, INT_TOP_2, INT_BUCK and INT_LDO
* \return           Boolean if the transmission was successful
*/
bool lp873300_read_and_clear_interrupts(lp873300_t *config, uint8_t flags[4]);


/*! \brief Function for doing a software reset (registers are reset to the OTP values, the outputs follow the OTP settings)
* \param config     Pointer to the device configuration
* \return           Boolean if the transmission was successful
*/
bool lp873300_software_reset(lp873300_t *config);


#endif
