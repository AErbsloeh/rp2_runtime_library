#include "dac/ad57x4/ad57x4.h"
#include "hardware/gpio.h"


#define AD57x4_REG_DATA     0x00
#define AD57x4_REG_RANGE    0x01
#define AD57x4_REG_PWR      0x02
#define AD57x4_REG_CNTRL    0x03


int8_t ad57x4_spi_rp2_transmission(ad57x4_t *config, bool rnw, uint8_t reg, uint8_t adr, uint16_t data) {
    uint8_t buffer_tx[3];
    buffer_tx[0] = ((rnw) ? 0x80 : 0x00) | ((reg & 0x07) << 3) | ((adr & 0x07) << 0);
    buffer_tx[1] = ((data & 0xFF00) >> 8);
    buffer_tx[2] = ((data & 0x00FF) << 0);

    return send_data_spi_module(config->spi_mod, config->gpio_num_csn, buffer_tx, 3);
}


bool ad57x4_init(ad57x4_t *config){
    if(!config->spi_mod->init_done){
        configure_spi_module(config->spi_mod, false);
    }

    gpio_init(config->gpio_num_csn);
    gpio_set_dir(config->gpio_num_csn, GPIO_OUT);
    gpio_put(config->gpio_num_csn, true);
    gpio_set_drive_strength(config->gpio_num_csn, GPIO_DRIVE_STRENGTH_2MA);

    if(config->use_gpio_dclr){
        gpio_init(config->gpio_num_dclr);
        gpio_set_dir(config->gpio_num_dclr, GPIO_OUT);
        gpio_put(config->gpio_num_dclr, true);
        gpio_set_drive_strength(config->gpio_num_dclr, GPIO_DRIVE_STRENGTH_2MA);
    }

    if(config->use_gpio_ldac){
        gpio_init(config->gpio_num_ldac);
        gpio_set_dir(config->gpio_num_ldac, GPIO_OUT);
        gpio_put(config->gpio_num_ldac, false);
        gpio_set_drive_strength(config->gpio_num_ldac, GPIO_DRIVE_STRENGTH_2MA);
    }
    
    ad57x4_reset(config);
    
    uint16_t data = ((config->spi_sdo_disable) ? 0x0001 : 0x0000);
    ad57x4_spi_rp2_transmission(config, false, AD57x4_REG_CNTRL, 0x01, data);

    data = 0x0000 | config->range_mode;
    ad57x4_spi_rp2_transmission(config, false, AD57x4_REG_RANGE, AD57x4_ADR_DAC_ALL, data);

    data = config->default_data;
    ad57x4_spi_rp2_transmission(config, false, AD57x4_REG_DATA, AD57x4_ADR_DAC_ALL, data);

    data = 0x0000 | config->en_pwr_chnnl;
    ad57x4_spi_rp2_transmission(config, false, AD57x4_REG_PWR, 0x00, data);

    config->init_done = true;
    return config->init_done;
}


bool ad57x4_reset(ad57x4_t *config){
    if(config->use_gpio_dclr){
        for (uint8_t idx = 0; idx < 3; idx++) {
            gpio_put(config->gpio_num_dclr, false);
            sleep_us(10);
            gpio_put(config->gpio_num_dclr, true);
            sleep_us(10);
        }
    } else {
        ad57x4_spi_rp2_transmission(config, false, AD57x4_REG_CNTRL, 0x04, 0x0000);
    }
    return true;
}


int8_t ad57x4_update_data(ad57x4_t *config, uint8_t chnnl, uint16_t data){
    uint16_t data0 = 0;
    switch(config->bitwidth){
        case 16:    data0 = ((data & 0xFFFF) << 0);  break;
        case 14:    data0 = ((data & 0x3FFF) << 2);  break;
        case 12:    data0 = ((data & 0x0FFF) << 4);  break;
        default:    data0 = ((data & 0xFFFF) << 0);  break;
    }
    return ad57x4_spi_rp2_transmission(config, false, AD57x4_REG_DATA, chnnl, data0);
}
