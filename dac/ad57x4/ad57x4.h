#ifndef AD57X4_H_
#define AD57X4_H_


#include "hal/spi/spi.h"


// More informations on: https://www.analog.com/media/en/technical-documentation/data-sheets/ad5724_5734_5754.pdf
// ================================= DEFINITIONS =================================
#define AD57x4_ADR_DAC0     0x00
#define AD57x4_ADR_DAC1     0x01
#define AD57x4_ADR_DAC2     0x02
#define AD57x4_ADR_DAC3     0x03
#define AD57x4_ADR_DAC_ALL  0x04

#define AD57x4_PWR_DAC0     0x01
#define AD57x4_PWR_DAC1     0x02
#define AD57x4_PWR_DAC2     0x04
#define AD57x4_PWR_DAC3     0x08
#define AD57x4_PWR_DAC_All  0x0F

#define AD57x4_RANGE_UNI_5V     0x00
#define AD57x4_RANGE_UNI_10V    0x01
#define AD57x4_RANGE_UNI_10V8   0x02
#define AD57x4_RANGE_BI_5V      0x03
#define AD57x4_RANGE_BI_10V     0x04
#define AD57x4_RANGE_BI_10V8    0x05


// ================================= FUNCTIONS =================================
/*! \brief Struct for handling the configuration of the Digital-Analog Converter (DAC) AD57x4 from Analog Devices
* \param spi_mod        Pointer to the SPI handler
* \param gpio_num_csn   GPIO number of the chip select line (active low)
* \param use_gpio_ldac  Boolean for using the load DAC line (active high, the outputs are updated with the falling edge)
* \param gpio_num_ldac  GPIO number of the load DAC line
* \param use_gpio_dclr  Boolean for using the data clear line (active low), it is also used for the reset of the device, otherwise the reset is done by the control register
* \param gpio_num_dclr  GPIO number of the data clear line
* \param bitwidth   Used data bitwidth of device
* \param default_data  Default output value of the device, written after power-up (right-aligned like in ad57x4_update_data, so for 12/14 bit devices without shifting)
*/
typedef struct {
    spi_rp2_t *spi_mod;
    uint8_t gpio_num_csn;
    bool use_gpio_ldac;
    uint8_t gpio_num_ldac;
    bool use_gpio_dclr;
    uint8_t gpio_num_dclr;
    uint8_t range_mode;
    uint8_t en_pwr_chnnl;
    uint8_t bitwidth;
    bool spi_sdo_disable;
    bool init_done;
    uint16_t default_data;
} ad57x4_t;


static ad57x4_t DEVICE_AD57X4_DEFAULT = {
    .spi_mod = &DEVICE_SPI_DEFAULT,
    .gpio_num_csn = PICO_DEFAULT_SPI_CSN_PIN,
    .use_gpio_ldac = false,
    .gpio_num_ldac = 0,
    .use_gpio_dclr = false,
    .gpio_num_dclr = 0,
    .range_mode = AD57x4_RANGE_UNI_5V,
    .en_pwr_chnnl = AD57x4_PWR_DAC0 | AD57x4_PWR_DAC1 | AD57x4_PWR_DAC2 | AD57x4_PWR_DAC3,
    .spi_sdo_disable = true,
    .bitwidth = 16,
    .default_data = 0x0000,
    .init_done = false
};


// ================================= FUNCTIONS =================================
/*! \brief Function for initialising the Digital-Analog Converter AD57x4 from Analog Devices 
* (resets the device and writes the power control, control, output range select register and the default output value)
* \param config     Struct type for configurating the device
* \return           Boolean if initialization is done successful
*/
bool ad57x4_init(ad57x4_t *config);


/*! \brief Function for resetting the device AD57x4 on the device bus
* \param config     Struct type for configurating the device
* \return           Boolean if reset is done successful
*/
bool ad57x4_reset(ad57x4_t *config);


/*! \brief Function for updating the DAC channel output
* \param config     Struct type for configurating the device
* \param chnnl      Selected channel (0, 1, 2, 3, ALL) using definitions
* \param data       Unsigned integer data with new output value
* \return           Integer value with number of transmitted bytes
*/
int8_t ad57x4_update_data(ad57x4_t *config, uint8_t chnnl, uint16_t data);


#endif
