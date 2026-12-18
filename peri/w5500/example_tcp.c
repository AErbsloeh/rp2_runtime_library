#include <stdio.h>
#include "pico/stdlib.h"

#include "hal/spi/spi.h"
#include "peri/w5500/w5500_tcp.h"


// Minimal example: the RP2xxx (TCP server) sends a line with a counter to the host computer every 100 ms.
// On the host computer (same subnet, e.g. 192.168.1.10 / 255.255.255.0):  nc 192.168.1.50 5000
// CMake: target_link_libraries(... pico_stdlib hal_spi peri_w5500_tcp)


static spi_rp2_t spi_w5500 = {
    .pin_mosi = 3,
    .pin_sclk = 2,
    .pin_miso = 4,
    .spi_mod = spi0,
    .fspi_khz = 31250,
    .mode = 0,
    .msb_first = true,
    .init_done = false
};

static w5500_t eth = {
    .spi = &spi_w5500,
    .gpio_csn = 9,
    .gpio_rstn = 8,
    .gpio_intn = 7,
    .mac = {0x02, 0x00, 0x00, 0x00, 0x55, 0x00},
    .ip = {192, 168, 1, 50},
    .subnet = {255, 255, 255, 0},
    .gateway = {192, 168, 1, 1},
    .port = 5000,
    .use_dhcp = false,                  // true: address from the router (DHCP), the values above are the fallback
    .hostname = "pico-tcp",
    .packet_size = 2048
};


int main(){
    stdio_init_all();
    while(!w5500_tcp_init(&eth)){
        printf("W5500 not found\n");
        sleep_ms(1000);
    }
    printf("IP %d.%d.%d.%d (%s)\n", eth.ip[0], eth.ip[1], eth.ip[2], eth.ip[3], eth.dhcp_bound ? "DHCP" : "fixed");

    uint32_t counter = 0;
    while(true){
        if(w5500_tcp_poll(&eth)){
            char line[32];
            int length = snprintf(line, sizeof(line), "counter: %lu\n", (unsigned long)counter++);
            w5500_tcp_send(&eth, (const uint8_t *)line, (size_t)length);
        }
        sleep_ms(100);
    }
}
