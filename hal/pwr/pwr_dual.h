#ifndef PWR_WATCH_H_
#define PWR_WATCH_H_


#include "pico/stdlib.h"


// ============================= DECLARATIONS =============================
/*! \brief Struct handler for configuring the power watch module for dual power stage
*   \param pin_en_reg   uint with GPIO number for enabling the power modules of the DCDC regulator
*   \param pin_en_ldo   uint with GPIO number for enabling the power modules of the low dropout regulator
*   \param use_pgd      Boolean for enabling power good feedback and monitor
*   \param use_pgd_isr  Boolean for enabling the power good feedback interrupt service routine (ISR)
*   \param pin_pgd      If true, uint with GPIO number for getting power good feedback (active high: high = power is good, low = not good, the pin gets a pull-up). It has to be low after the DCDC regulator is enabled and before the LDO is enabled
*   \param wait_ms      Waiting time in ms used in enable_system_power_dual (after enabling the DCDC regulator, without power good feedback after enabling the LDO and after switching the DCDC regulator off in disable_system_power_dual) (must be greater than 0, otherwise enable_system_power_dual returns false without switching anything)
*   \param state        Boolean if power is active and running
*   \param init_done    Boolean for if power watch is initialized
*/
typedef struct {
    uint8_t pin_en_reg;
    uint8_t pin_en_ldo;
    bool use_pgd;
    bool use_pgd_isr;
    uint8_t pin_pgd;
    uint16_t wait_ms;
    bool state;
    bool init_done;
} power_dual_t;


// ============================= HELP FUNCTIONS =============================
/*! \brief Function for the handling of a lost power good signal, call it from the GPIO callback of pin_pgd (falling edge)
 * It switches the supply off and disables the interrupt without any delay, so it can be used in an interrupt service routine
 * \param gpio       GPIO number of the interrupt
 * \param events     Events of the interrupt
 * \param config     Pointer to the power configuration struct for dual power supply
*/
void gpio_isr_pwr_dual_monitor(uint gpio, uint32_t events, power_dual_t *config);


/*! \brief Function for checking that the power good signal stays high for 100 ms
 * \param pin_pgd    Pin number for monitoring the power good signal
 * \return           Boolean if the power good signal was high the whole time
*/
bool monitor_system_power_dual_pgd_start(uint8_t pin_pgd);


// ============================= FUNCTIONS FOR DUAL POWER SUPPLY =============================
/*! \brief Function for initializing the dual power supply
 * \param config    Pointer to the power configuration struct for single power supply 
 * \return          Boolean if initialization is done completely
*/
bool init_system_power_dual(power_dual_t *config);

/*! \brief Function for enabling the dual power supply
 * The DCDC regulator is enabled and the function waits wait_ms (returns false if wait_ms is 0). With power good feedback the signal has to be low now (otherwise the supply is switched off again), then the LDO is enabled and the signal has to get high within 4 s and stay high for 100 ms, otherwise the supply is switched off again.
 * Without feedback the LDO is enabled after wait_ms and the function waits another wait_ms. With use_pgd_isr a falling edge of the power good signal is detected afterwards (the GPIO callback has to call gpio_isr_pwr_dual_monitor())
 * \param config    Pointer to the power configuration struct for dual power supply 
 * \return          Boolean if the supply is enabled
*/
bool enable_system_power_dual(power_dual_t *config);

/*! \brief Function for disabling the dual power supply (waits 10 ms after the LDO and wait_ms after the DCDC regulator, so do not call it from an interrupt service routine)
 * \param config    Pointer to the power configuration struct for single power supply 
 * \return          Boolean if initialization is done completely
*/
bool disable_system_power_dual(power_dual_t *config);


#endif
