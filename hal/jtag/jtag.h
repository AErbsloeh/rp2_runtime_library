#ifndef HAL_JTAG_H_
#define HAL_JTAG_H_


#include "pico/stdlib.h"


// JTAG master (IEEE 1149.1) with GPIO bit-banging. All shift functions start and end in the state Run-Test/Idle.
// Data is shifted LSB first: bit 0 of the first byte of the array is the first bit on TDI / from TDO.
// ================================= DEFINITIONS =================================
#define JTAG_MAX_DEVICES        8

/*! \brief Struct for configuring the JTAG interface
* \param pin_tck        GPIO number of the test clock (output)
* \param pin_tms        GPIO number of the test mode select (output)
* \param pin_tdi        GPIO number of the test data in of the target (output of the MCU)
* \param pin_tdo        GPIO number of the test data out of the target (input of the MCU, with pull-up)
* \param freq_khz       TCK frequency in kHz (maximum value depends on the system clock, about 5 ... 10 MHz)
* \param half_period    Number of CPU cycles for a half period of TCK (set by the driver)
* \param init_done      Boolean if the interface is initialized and the pins are driven
*/
typedef struct {
    uint8_t pin_tck;
    uint8_t pin_tms;
    uint8_t pin_tdi;
    uint8_t pin_tdo;
    uint32_t freq_khz;
    uint32_t half_period;
    bool init_done;
} jtag_t;


// ================================= FUNCTIONS =================================
/*! \brief Function for initialising the JTAG interface: configures the pins and resets the TAP controller (Run-Test/Idle afterwards)
* \param config     Pointer to the JTAG configuration
* \return           Boolean if the initialization is done
*/
bool jtag_init(jtag_t *config);


/*! \brief Function for releasing all JTAG pins (high-impedance inputs without pulls), e.g. for an external JTAG probe or before switching off the target
* \param config     Pointer to the JTAG configuration
*/
void jtag_release(jtag_t *config);


/*! \brief Function for changing the TCK frequency
* \param config     Pointer to the JTAG configuration
* \param freq_khz   TCK frequency in kHz
*/
void jtag_set_frequency(jtag_t *config, uint32_t freq_khz);


/*! \brief Function for one TCK cycle (TMS and TDI are applied, TDO is sampled before the rising edge of TCK)
* \param config     Pointer to the JTAG configuration
* \param tms        Value of TMS
* \param tdi        Value of TDI
* \return           Value of TDO
*/
bool jtag_clock(jtag_t *config, bool tms, bool tdi);


/*! \brief Function for resetting the TAP controller (5x TMS = 1) and going to Run-Test/Idle. The instruction register holds IDCODE or BYPASS afterwards
* \param config     Pointer to the JTAG configuration
*/
void jtag_reset_tap(jtag_t *config);


/*! \brief Function for staying in Run-Test/Idle for a number of TCK cycles
* \param config     Pointer to the JTAG configuration
* \param cycles     Number of TCK cycles
*/
void jtag_run_idle(jtag_t *config, uint32_t cycles);


/*! \brief Function for shifting the instruction register (Run-Test/Idle -> Shift-IR -> Update-IR -> Run-Test/Idle)
* \param config     Pointer to the JTAG configuration
* \param data_tdi   Data to be shifted in (NULL: all bits 1, BYPASS)
* \param data_tdo   Array for the shifted out data (NULL: not used)
* \param num_bits   Number of bits to be shifted (> 0)
*/
void jtag_shift_ir(jtag_t *config, const uint8_t *data_tdi, uint8_t *data_tdo, uint32_t num_bits);


/*! \brief Function for shifting the data register (Run-Test/Idle -> Shift-DR -> Update-DR -> Run-Test/Idle)
* \param config     Pointer to the JTAG configuration
* \param data_tdi   Data to be shifted in (NULL: all bits 0)
* \param data_tdo   Array for the shifted out data (NULL: not used)
* \param num_bits   Number of bits to be shifted (> 0)
*/
void jtag_shift_dr(jtag_t *config, const uint8_t *data_tdi, uint8_t *data_tdo, uint32_t num_bits);


/*! \brief Function for scanning the JTAG chain: resets the TAP controller and reads the IDCODE of all devices
*         (devices without IDCODE are in BYPASS and are reported with the value 0)
* \param config     Pointer to the JTAG configuration
* \param idcodes    Array for the IDCODEs (the first entry is the device next to TDO)
* \param max_devices Size of the array
* \return           Number of devices in the chain (0: no device or TDO is stuck)
*/
uint8_t jtag_scan_chain(jtag_t *config, uint32_t *idcodes, uint8_t max_devices);


#endif
