#ifndef BQ25188_H_
#define BQ25188_H_


#include "hal/i2c/i2c.h"


// More informations on: https://www.ti.com/lit/gpn/bq25188 (1-cell, 1 A linear battery charger with power path)
// ================================= DEFINITIONS =================================
#define BQ25188_I2C_ADDR_DEFAULT    0x6A
#define BQ25188_DEVICE_ID           0x04

// Input current limit (TMR_ILIM register)
#define BQ25188_ILIM_50MA           0x00
#define BQ25188_ILIM_100MA          0x01
#define BQ25188_ILIM_200MA          0x02
#define BQ25188_ILIM_300MA          0x03
#define BQ25188_ILIM_400MA          0x04
#define BQ25188_ILIM_500MA          0x05
#define BQ25188_ILIM_665MA          0x06
#define BQ25188_ILIM_1050MA         0x07

// Watchdog (IC_CTRL register): without I2C communication the registers are reset (160 s) or a hardware reset is done
#define BQ25188_WATCHDOG_160S_REG_RESET 0x00
#define BQ25188_WATCHDOG_160S_HW_RESET  0x01
#define BQ25188_WATCHDOG_40S_HW_RESET   0x02
#define BQ25188_WATCHDOG_DISABLED       0x03

// Regulation of the SYS output (SYS_REG register)
#define BQ25188_SYS_BAT_TRACKING    0x00
#define BQ25188_SYS_4V4             0x01
#define BQ25188_SYS_4V5             0x02
#define BQ25188_SYS_4V6             0x03
#define BQ25188_SYS_4V7             0x04
#define BQ25188_SYS_4V8             0x05
#define BQ25188_SYS_4V9             0x06
#define BQ25188_SYS_PASSTHROUGH     0x07

// Charge state (STAT0 register)
#define BQ25188_CHG_NOT_CHARGING    0x00
#define BQ25188_CHG_CONST_CURRENT   0x01
#define BQ25188_CHG_CONST_VOLTAGE   0x02
#define BQ25188_CHG_DONE            0x03


/*! \brief Struct for configuring the battery charger BQ25188 from Texas Instruments
* \param i2c                Pointer to the I2C handler
* \param adr                I2C address of the device (default: 0x6A)
* \param vbat_reg_mv        Battery regulation voltage in mV (3500 ... 4650 mV, 10 mV steps)
* \param ichg_ma            Fast charge current in mA (5 ... 1000 mA)
* \param ilim               Input current limit (BQ25188_ILIM_*)
* \param watchdog           Watchdog setting (BQ25188_WATCHDOG_*), the default of the device resets all registers after 160 s without I2C communication
* \param charging_enable    Boolean if charging is enabled
* \param init_done          Boolean if the initialization is done
*/
typedef struct {
    i2c_rp2_t *i2c;
    uint8_t adr;
    uint16_t vbat_reg_mv;
    uint16_t ichg_ma;
    uint8_t ilim;
    uint8_t watchdog;
    bool charging_enable;
    bool init_done;
} bq25188_t;


static bq25188_t DEVICE_BQ25188_DEFAULT = {
    .i2c = &DEVICE_I2C_DEFAULT,
    .adr = BQ25188_I2C_ADDR_DEFAULT,
    .vbat_reg_mv = 4200,
    .ichg_ma = 100,
    .ilim = BQ25188_ILIM_500MA,
    .watchdog = BQ25188_WATCHDOG_DISABLED,
    .charging_enable = true,
    .init_done = false
};


/*! \brief Struct with the status of the BQ25188
* \param charge_state       Charge state (BQ25188_CHG_*)
* \param vin_power_good     Boolean if the input voltage is good
* \param vin_ovp            Boolean if the input overvoltage protection is active
* \param bat_uvlo           Boolean if the battery voltage is below the undervoltage lockout (no battery or deep discharged)
* \param ts_state           State of the temperature sense input (0: normal, 1: charging suspended, 2: current reduced, 3: voltage reduced)
* \param ilim_active        Boolean if the input current limit is active
* \param thermal_reg_active Boolean if the thermal regulation is active
* \param stat0              Raw content of the STAT0 register
* \param stat1              Raw content of the STAT1 register
* \param flag0              Raw content of the FLAG0 register (cleared by reading)
*/
typedef struct {
    uint8_t charge_state;
    bool vin_power_good;
    bool vin_ovp;
    bool bat_uvlo;
    uint8_t ts_state;
    bool ilim_active;
    bool thermal_reg_active;
    uint8_t stat0;
    uint8_t stat1;
    uint8_t flag0;
} bq25188_status_t;


// ================================= FUNCTIONS =================================
/*! \brief Function for initialising the BQ25188 (checks the device ID and writes battery voltage, charge current, input current limit, watchdog and charge enable)
* \param config     Pointer to the device configuration
* \return           Boolean if the device was found and configured
*/
bool bq25188_init(bq25188_t *config);


/*! \brief Function for reading one register of the device
* \param config     Pointer to the device configuration
* \param reg        Register address
* \param data       Pointer to the read value
* \return           Boolean if the transmission was successful
*/
bool bq25188_read_register(bq25188_t *config, uint8_t reg, uint8_t *data);


/*! \brief Function for writing one register of the device
* \param config     Pointer to the device configuration
* \param reg        Register address
* \param data       Value to be written
* \return           Boolean if the transmission was successful
*/
bool bq25188_write_register(bq25188_t *config, uint8_t reg, uint8_t data);


/*! \brief Function for reading the device ID (BQ25188: 0x04)
* \param config     Pointer to the device configuration
* \return           Device ID (0xFF if the transmission failed)
*/
uint8_t bq25188_get_device_id(bq25188_t *config);


/*! \brief Function for setting the battery regulation voltage (values between the steps are rounded down)
* \param config     Pointer to the device configuration
* \param voltage_mv Battery regulation voltage in mV (3500 ... 4650 mV, 10 mV steps)
* \return           Boolean if the value is in range and the transmission was successful
*/
bool bq25188_set_battery_voltage_mv(bq25188_t *config, uint16_t voltage_mv);


/*! \brief Function for setting the fast charge current (1 mA steps up to 35 mA, 10 mA steps from 40 mA, values between are rounded down)
* \param config     Pointer to the device configuration
* \param current_ma Charge current in mA (5 ... 1000 mA)
* \return           Boolean if the value is in range and the transmission was successful
*/
bool bq25188_set_charge_current_ma(bq25188_t *config, uint16_t current_ma);


/*! \brief Function for enabling or disabling the charging of the battery
* \param config     Pointer to the device configuration
* \param enable     Boolean for enabling the charging
* \return           Boolean if the transmission was successful
*/
bool bq25188_enable_charging(bq25188_t *config, bool enable);


/*! \brief Function for setting the input current limit
* \param config     Pointer to the device configuration
* \param ilim       Input current limit (BQ25188_ILIM_*)
* \return           Boolean if the transmission was successful
*/
bool bq25188_set_input_current_limit(bq25188_t *config, uint8_t ilim);


/*! \brief Function for setting the watchdog
* \param config     Pointer to the device configuration
* \param watchdog   Watchdog setting (BQ25188_WATCHDOG_*)
* \return           Boolean if the transmission was successful
*/
bool bq25188_set_watchdog(bq25188_t *config, uint8_t watchdog);


/*! \brief Function for setting the regulation of the SYS output
* \param config     Pointer to the device configuration
* \param sys_reg    SYS regulation (BQ25188_SYS_*)
* \return           Boolean if the transmission was successful
*/
bool bq25188_set_sys_regulation(bq25188_t *config, uint8_t sys_reg);


/*! \brief Function for reading the status of the charger (the flags in FLAG0 are cleared by reading)
* \param config     Pointer to the device configuration
* \param status     Pointer to the status struct
* \return           Boolean if the transmission was successful
*/
bool bq25188_get_status(bq25188_t *config, bq25188_status_t *status);


/*! \brief Function for resetting all registers to their default values (REG_RST), the configuration has to be written again
* \param config     Pointer to the device configuration
* \return           Boolean if the transmission was successful
*/
bool bq25188_software_reset(bq25188_t *config);


/*! \brief Function for enabling the ship mode (lowest battery current, SYS is switched off). If an input voltage is present,
*         the ship mode starts when it is removed. The device wakes up with the push button (MR) or when an input voltage is applied
* \param config     Pointer to the device configuration
* \return           Boolean if the transmission was successful
*/
bool bq25188_enter_ship_mode(bq25188_t *config);


#endif
