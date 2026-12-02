#include "hal/pwr/pwr_dual.h"
#include <stdio.h>


// ============================== ISR ROUTINES ==============================
void gpio_isr_pwr_dual_monitor(uint gpio, uint32_t events, power_dual_t *config) {
    (void)gpio;
    (void)events;
    gpio_set_irq_enabled(config->pin_pgd, GPIO_IRQ_EDGE_FALL, false);
    gpio_put(config->pin_en_ldo, false);
    gpio_put(config->pin_en_reg, false);
    config->state = false;
}


// ============================== HELP FUNCTIONS ==============================
bool monitor_system_power_dual_pgd_start(uint8_t pin_pgd){
    for(uint16_t idx=0; idx < 10000; idx++){
        sleep_us(10);
        if(!gpio_get(pin_pgd)){
            return false;
        }
    }
    return true;
}


// ============================== ROUTINES FOR DUAL POWER SUPPLY ==============================
bool init_system_power_dual(power_dual_t *config){
    gpio_init(config->pin_en_reg);
    gpio_set_dir(config->pin_en_reg, GPIO_OUT);    
    gpio_put(config->pin_en_reg, false);

    gpio_init(config->pin_en_ldo);
    gpio_set_dir(config->pin_en_ldo, GPIO_OUT);    
    gpio_put(config->pin_en_ldo, false);

    if(config->use_pgd){
        gpio_init(config->pin_pgd);
        gpio_set_dir(config->pin_pgd, GPIO_IN);
        gpio_pull_up(config->pin_pgd);
    }
    config->init_done = true;
    return config->init_done;
}


bool enable_system_power_dual(power_dual_t *config){
    if(!config->init_done){
        init_system_power_dual(config);
    }
    if(config->state){
        return true;
    }
    if(config->wait_ms == 0){
        return false;
    }

    gpio_put(config->pin_en_reg, true);
    gpio_put(config->pin_en_ldo, false);

    sleep_ms(config->wait_ms);
    // Proves if LDOs is really disabled but powered (otherwise it is high due to the pull-up)
    if (config->use_pgd && gpio_get(config->pin_pgd)){
        disable_system_power_dual(config);
        return false;
    }

    gpio_put(config->pin_en_ldo, true);
    sleep_us(10);

    if(!config->use_pgd){
        sleep_ms(config->wait_ms);
        config->state = true;
        return config->state;
    }

    absolute_time_t t_end = make_timeout_time_ms(4000);
    while(!gpio_get(config->pin_pgd)){
        if(time_reached(t_end)){
            disable_system_power_dual(config);
            return false;
        }
        sleep_ms(1);
    }

    if(!monitor_system_power_dual_pgd_start(config->pin_pgd)){
        disable_system_power_dual(config);
        return false;
    }

    if(config->use_pgd_isr){
        gpio_set_slew_rate(config->pin_pgd, GPIO_SLEW_RATE_FAST);
        gpio_set_irq_enabled(config->pin_pgd, GPIO_IRQ_EDGE_FALL, true);
    }
    config->state = true;
    return config->state;
}


bool disable_system_power_dual(power_dual_t *config){
    if(config->use_pgd_isr){
        gpio_set_irq_enabled(config->pin_pgd, GPIO_IRQ_EDGE_FALL, false);
    }

    gpio_put(config->pin_en_ldo, false);
    sleep_ms(10);
    gpio_put(config->pin_en_reg, false);
    sleep_ms(config->wait_ms);

    config->state = false;
    return config->state;
}
