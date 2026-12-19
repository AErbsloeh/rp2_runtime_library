#ifndef BME680_COMPENSATION_H_
#define BME680_COMPENSATION_H_


#include <stdbool.h>
#include <stdint.h>


// Compensation of the raw values of the BME680 from Bosch (integer formulas of the datasheet BST-BME680-DS001,
// chapter 3.3 and 3.4), without dependency on the pico SDK (testable on the host)
// --------------- DEFINITION ---------------
#define BME680_CALIB_COEFF1_ADR     0x8A    // first block of the calibration data (23 bytes)
#define BME680_CALIB_COEFF1_LEN     23
#define BME680_CALIB_COEFF2_ADR     0xE1    // second block of the calibration data (14 bytes)
#define BME680_CALIB_COEFF2_LEN     14
#define BME680_CALIB_COEFF3_ADR     0x00    // third block: res_heat_val (0x00), res_heat_range (0x02), range_sw_err (0x04)
#define BME680_CALIB_COEFF3_LEN     5
#define BME680_CALIB_LEN            (BME680_CALIB_COEFF1_LEN + BME680_CALIB_COEFF2_LEN + BME680_CALIB_COEFF3_LEN)

// Calibration parameters of the sensor (read once at the init)
typedef struct {
    uint16_t par_t1;
    int16_t  par_t2;
    int8_t   par_t3;
    uint16_t par_p1;
    int16_t  par_p2;
    int8_t   par_p3;
    int16_t  par_p4;
    int16_t  par_p5;
    int8_t   par_p6;
    int8_t   par_p7;
    int16_t  par_p8;
    int16_t  par_p9;
    uint8_t  par_p10;
    uint16_t par_h1;
    uint16_t par_h2;
    int8_t   par_h3;
    int8_t   par_h4;
    int8_t   par_h5;
    uint8_t  par_h6;
    int8_t   par_h7;
    int8_t   par_gh1;
    int16_t  par_gh2;
    int8_t   par_gh3;
    uint8_t  res_heat_range;
    int8_t   res_heat_val;
    int8_t   range_sw_err;
} bme680_calib_t;


// --------------- CALLABLE FUNCTIONS ---------------
/*! \brief Function for decoding the calibration data of the BME680
*   \param  calib       Pointer to the struct for the calibration parameters
*   \param  raw         Array with the three register blocks one after another (COEFF1, COEFF2, COEFF3)
*/
void BME680_decode_calibration(bme680_calib_t *calib, const uint8_t raw[BME680_CALIB_LEN]);


/*! \brief Function for compensating the temperature
*   \param  calib       Pointer to the calibration parameters
*   \param  temp_adc    Raw value of the temperature (20 bit)
*   \param  t_fine      Pointer for the fine temperature (needed for pressure and humidity), can be NULL
*   \return             Temperature in 0.01 °C
*/
int32_t BME680_calc_temperature(const bme680_calib_t *calib, uint32_t temp_adc, int32_t *t_fine);


/*! \brief Function for compensating the pressure
*   \param  calib       Pointer to the calibration parameters
*   \param  pres_adc    Raw value of the pressure (20 bit)
*   \param  t_fine      Fine temperature of BME680_calc_temperature()
*   \return             Pressure in Pa
*/
uint32_t BME680_calc_pressure(const bme680_calib_t *calib, uint32_t pres_adc, int32_t t_fine);


/*! \brief Function for compensating the relative humidity
*   \param  calib       Pointer to the calibration parameters
*   \param  hum_adc     Raw value of the humidity (16 bit)
*   \param  t_fine      Fine temperature of BME680_calc_temperature()
*   \return             Relative humidity in 0.001 %RH (0 ... 100000)
*/
uint32_t BME680_calc_humidity(const bme680_calib_t *calib, uint16_t hum_adc, int32_t t_fine);


/*! \brief Function for compensating the resistance of the gas sensor
*   \param  calib       Pointer to the calibration parameters
*   \param  gas_adc     Raw value of the gas resistance (10 bit)
*   \param  gas_range   Range of the measurement (4 bit)
*   \return             Gas resistance in Ohm
*/
uint32_t BME680_calc_gas_resistance(const bme680_calib_t *calib, uint16_t gas_adc, uint8_t gas_range);


/*! \brief Function for calculating the register value of the heater resistance (res_heat_x) for a target temperature
*   \param  calib       Pointer to the calibration parameters
*   \param  heater_temp Target temperature of the heater in °C (200 ... 400, larger values are limited to 400)
*   \param  amb_temp    Ambient temperature in °C
*   \return             Register value for res_heat_x
*/
uint8_t BME680_calc_heater_resistance(const bme680_calib_t *calib, uint16_t heater_temp, int16_t amb_temp);


/*! \brief Function for calculating the register value of the heating duration (gas_wait_x)
*   \param  duration_ms Heating duration in ms (1 ... 4032, larger values are limited to 4032)
*   \return             Register value for gas_wait_x
*/
uint8_t BME680_calc_heater_duration(uint16_t duration_ms);


/*! \brief Function for calculating the duration of a measurement of temperature, pressure and humidity in forced mode
*   \param  os_temp     Oversampling of the temperature (register value 0 ... 5)
*   \param  os_pres     Oversampling of the pressure (register value 0 ... 5)
*   \param  os_hum      Oversampling of the humidity (register value 0 ... 5)
*   \param  with_gas    Boolean if the gas measurement follows (without the heating duration)
*   \return             Duration in ms
*/
uint16_t BME680_calc_measurement_duration(uint8_t os_temp, uint8_t os_pres, uint8_t os_hum, bool with_gas);


#endif
