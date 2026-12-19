#ifndef BME680_I2C_H_
#define BME680_I2C_H_


#include "hal/i2c/i2c.h"
#include "sens/bme680/bme680_compensation.h"


// More Informations from sensor: https://www.bosch-sensortec.com/products/environmental-sensors/gas-sensors/bme680/
// (datasheet BST-BME680-DS001). Temperature, pressure, humidity and the resistance of the gas sensor (with heater) are
// measured in forced mode: BME680_i2c_start_measurement() starts one measurement, the data are ready after
// BME680_i2c_get_measurement_duration_ms() (oversampling 1x without gas: 9 ms, the gas measurement adds the heating
// duration). Start, status and data read use no sleep, so they can be called in a timer interrupt (e.g. read the
// result of the last measurement and start the next one in each period). The raw values (bme680_raw_t) can be
// compensated on the device (bme680_compensation.h) or on the host with the calibration data (calib_raw).
// --------------- DEFINITION ---------------
#define BME680_I2C_ADR_LOW      0x76    // SDO at GND
#define BME680_I2C_ADR_HIGH     0x77    // SDO at VDDIO (default of many breakout boards)
#define BME680_CHIP_ID          0x61

#define BME680_OS_NONE          0x00    // measurement off
#define BME680_OS_1X            0x01
#define BME680_OS_2X            0x02
#define BME680_OS_4X            0x03
#define BME680_OS_8X            0x04
#define BME680_OS_16X           0x05

#define BME680_FILTER_OFF       0x00    // IIR filter of temperature and pressure (coefficient)
#define BME680_FILTER_1         0x01
#define BME680_FILTER_3         0x02
#define BME680_FILTER_7         0x03
#define BME680_FILTER_15        0x04
#define BME680_FILTER_31        0x05
#define BME680_FILTER_63        0x06
#define BME680_FILTER_127       0x07

#define BME680_STATUS_NEW_DATA  0x80    // bits of the status register (meas_status_0)
#define BME680_STATUS_GAS_MEAS  0x40
#define BME680_STATUS_MEASURING 0x20

// Fields of the raw gas value (registers gas_r_msb and gas_r_lsb as 16 bit value)
#define BME680_GAS_ADC(gas_raw)     ((uint16_t)((gas_raw) >> 6))        // 10 bit ADC value
#define BME680_GAS_VALID(gas_raw)   (((gas_raw) >> 5) & 0x01)           // the gas measurement is valid
#define BME680_HEAT_STAB(gas_raw)   (((gas_raw) >> 4) & 0x01)           // the heater reached the target temperature
#define BME680_GAS_RANGE(gas_raw)   ((uint8_t)((gas_raw) & 0x0F))       // range of the measurement

// Handler for configuring and controlling the device configuration
typedef struct {
    i2c_rp2_t *i2c_mod;
    uint8_t adr;
    uint8_t os_temp;
    uint8_t os_pres;
    uint8_t os_hum;
    uint8_t filter;
    bool    en_gas;
    uint16_t heater_temp;       // target temperature of the gas heater in °C (200 ... 400)
    uint16_t heater_dur_ms;     // heating duration in ms (1 ... 4032)
    int16_t amb_temp;           // ambient temperature for the heater in °C (updated by the compensated measurements)
    bme680_calib_t calib;
    uint8_t calib_raw[BME680_CALIB_LEN];
    bool    init_done;
} bme680_i2c_rp2_t;


static bme680_i2c_rp2_t BME680_I2C_DEFAULT_CONFIG = {
    .i2c_mod = &DEVICE_I2C_DEFAULT,
    .adr = BME680_I2C_ADR_HIGH,
    .os_temp = BME680_OS_2X,
    .os_pres = BME680_OS_4X,
    .os_hum = BME680_OS_2X,
    .filter = BME680_FILTER_3,
    .en_gas = true,
    .heater_temp = 320,
    .heater_dur_ms = 150,
    .amb_temp = 25,
    .init_done = false
};


// Raw data of one measurement (registers of the sensor)
typedef struct {
    uint32_t temp_adc;          // 20 bit
    uint32_t pres_adc;          // 20 bit
    uint16_t hum_adc;           // 16 bit
    uint16_t gas_raw;           // gas_r_msb, gas_r_lsb: 10 bit ADC, valid, heater stable, 4 bit range (BME680_GAS_* macros)
    uint8_t  status;            // meas_status_0 (BME680_STATUS_*)
} bme680_raw_t;

static bme680_raw_t BME680_RAW_DEFAULT = {
    .temp_adc = 0,
    .pres_adc = 0,
    .hum_adc = 0,
    .gas_raw = 0,
    .status = 0
};


// Compensated data as integer values
typedef struct {
    int32_t  temp;              // 0.01 °C
    uint32_t pres;              // Pa
    uint32_t hum;               // 0.001 %RH
    uint32_t gas_res;           // Ohm (0 if the gas measurement is not valid)
    bool     gas_valid;
    bool     heat_stable;
} bme680_int_t;

static bme680_int_t BME680_INT_DEFAULT = {
    .temp = 0,
    .pres = 0,
    .hum = 0,
    .gas_res = 0,
    .gas_valid = false,
    .heat_stable = false
};


// Compensated data in physical units
typedef struct {
    double temp;                // °C
    double pres;                // hPa
    double hum;                 // %RH
    double gas_res;             // Ohm (0 if the gas measurement is not valid)
} bme680_double_t;

static bme680_double_t BME680_DOUBLE_DEFAULT = {
    .temp = 0.0,
    .pres = 0.0,
    .hum = 0.0,
    .gas_res = 0.0
};


// --------------- CALLABLE FUNCTIONS ---------------
/*! \brief Function for reading the Chip ID of the environmental sensor BME680 from Bosch
*   \param  handler     Handler for setting the device
*   \param  print_id    Boolean to print the sensor ID
*   \return             Boolean if right Chip ID of sensor is available (0x61)
*/
bool BME680_i2c_read_id(bme680_i2c_rp2_t *handler, bool print_id);


/*! \brief Function for software-based reset of the BME680 from Bosch
*   \param  handler     Handler for setting the device
*   \return             Boolean if the reset command was sent
*/
bool BME680_i2c_soft_reset(bme680_i2c_rp2_t *handler);


/*! \brief Function for initialisation of the BME680 from Bosch (reset, calibration data and settings). If the sensor does
*   not answer on handler->adr, the other address (0x76 / 0x77) is tried and stored in handler->adr
*   \param  handler     Handler for setting the device
*   \return             Boolean if init is done
*/
bool BME680_i2c_init(bme680_i2c_rp2_t *handler);


/*! \brief Function for reading the calibration data of the BME680 (stored in calib_raw and decoded into calib)
*   \param  handler     Handler for setting the device
*   \return             Boolean if the data were read
*/
bool BME680_i2c_read_calibration(bme680_i2c_rp2_t *handler);


/*! \brief Function for writing the settings of the BME680 (oversampling, filter, heater of the gas sensor)
*   \param  handler     Handler for setting the device
*   \return             Boolean if setting is done
*/
bool BME680_i2c_set_settings(bme680_i2c_rp2_t *handler);


/*! \brief Function for getting the duration of one measurement in forced mode (incl. heating duration)
*   \param  handler     Handler for setting the device
*   \return             Duration in ms
*/
uint16_t BME680_i2c_get_measurement_duration_ms(bme680_i2c_rp2_t *handler);


/*! \brief Function for starting one measurement in forced mode (returns at once, the sensor goes to sleep afterwards)
*   \param  handler     Handler for setting the device
*   \return             Boolean if the measurement was started
*/
bool BME680_i2c_start_measurement(bme680_i2c_rp2_t *handler);


/*! \brief Function for getting the content of the status register (meas_status_0) of the BME680
*   \param  handler     Handler for setting the device
*   \return             Data from register (bit 7: new data, 6: gas measuring, 5: measuring, 3..0: gas measurement index)
*/
uint8_t BME680_i2c_get_status_register(bme680_i2c_rp2_t *handler);


/*! \brief Function for checking if new data of a measurement are available
*   \param  handler     Handler for setting the device
*   \return             Boolean if new data are available and no measurement is running
*/
bool BME680_i2c_is_data_ready(bme680_i2c_rp2_t *handler);


/*! \brief Function for reading the raw data of the last measurement
*   \param  handler     Handler for setting the device
*   \return             Raw data in struct
*/
bme680_raw_t BME680_i2c_get_data_raw(bme680_i2c_rp2_t *handler);


/*! \brief Function for one complete measurement (start, wait, read), blocking for BME680_i2c_get_measurement_duration_ms()
*   \param  handler     Handler for setting the device
*   \return             Raw data in struct (status without BME680_STATUS_NEW_DATA if no data came)
*/
bme680_raw_t BME680_i2c_measure_raw(bme680_i2c_rp2_t *handler);


/*! \brief Function for compensating raw data on the device (updates amb_temp for the heater)
*   \param  handler     Handler for setting the device
*   \param  raw         Raw data of a measurement
*   \return             Integer values in struct
*/
bme680_int_t BME680_i2c_convert_integer(bme680_i2c_rp2_t *handler, bme680_raw_t raw);


/*! \brief Function for one complete measurement with compensation as integer values (blocking)
*   \param  handler     Handler for setting the device
*   \return             Integer values in struct
*/
bme680_int_t BME680_i2c_get_data_integer(bme680_i2c_rp2_t *handler);


/*! \brief Function for one complete measurement with compensation in physical units (blocking)
*   \param  handler     Handler for setting the device
*   \return             Values in °C, hPa, %RH and Ohm in struct
*/
bme680_double_t BME680_i2c_get_data(bme680_i2c_rp2_t *handler);


#endif
