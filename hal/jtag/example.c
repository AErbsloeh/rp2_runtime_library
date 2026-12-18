#include <stdio.h>
#include "pico/stdlib.h"

#include "hal/jtag/jtag.h"


int main(){
    stdio_init_all();
    sleep_ms(1000);

    // --- JTAG of the ENv6 base board (TCK: GP26, TDO: GP27, TDI: GP28, TMS: GP30)
    // The FPGA board has to be powered. Do not connect an external JTAG probe (J402) at the same time.
    static jtag_t jtag_env6 = {
        .pin_tck = 26,
        .pin_tms = 30,
        .pin_tdi = 28,
        .pin_tdo = 27,
        .freq_khz = 1000,
        .half_period = 0,
        .init_done = false
    };

    uint32_t idcodes[JTAG_MAX_DEVICES] = {0};
    while(true){
        jtag_init(&jtag_env6);
        uint8_t num_devices = jtag_scan_chain(&jtag_env6, idcodes, JTAG_MAX_DEVICES);
        jtag_release(&jtag_env6);

        printf("JTAG chain: %d device(s)\n", num_devices);
        for(uint8_t idx = 0; idx < num_devices; idx++){
            printf("  #%d: IDCODE = 0x%08lx (manufacturer 0x%03lx, part 0x%04lx, version %lu)\n", idx, (unsigned long)idcodes[idx],
                (unsigned long)((idcodes[idx] >> 1) & 0x7FF), (unsigned long)((idcodes[idx] >> 12) & 0xFFFF), (unsigned long)(idcodes[idx] >> 28));
        }
        sleep_ms(2000);
    }
}
