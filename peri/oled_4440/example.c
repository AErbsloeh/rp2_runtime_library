#include <stdio.h>
#include <string.h>
#include "hal/led/led.h"
#include "hal/i2c/i2c.h"
#include "peri/oled_4440/ssd1306.h"


// Example for the Adafruit 4440 (SSD1306, 128x32) on the default I2C pins of the board
// (KB2040: STEMMA QT connector, GP12 = SDA, GP13 = SCL; Pico: GP4 = SDA, GP5 = SCL).
// Shows a text and a bar that moves from left to right.
// CMake: target_link_libraries(... pico_stdlib hal_led hal_i2c peri_oled4440)

#define BAR_WIDTH       4   /* how many columns wide the bar is */
#define STEP_DELAY_MS   30


int main(){
    // Init Phase
    init_default_led();
    stdio_init_all();
    sleep_ms(3000);     // time for opening the USB console

    static i2c_rp2_t i2c_mod = {
        .pin_sda = PICO_DEFAULT_I2C_SDA_PIN,
        .pin_scl = PICO_DEFAULT_I2C_SCL_PIN,
        .i2c_mod = i2c_default,
        .fi2c_khz = 400,
        .avai_devices = 0,
        .init_done = false
    };
    scan_i2c_bus_for_device(&i2c_mod);

    // Pre-Phase
    static ssd1306_t oled = {
        .i2c_mod = &i2c_mod,
        .render_area = NULL,    // whole display
        .init_done = false
    };
    while(!ssd1306_init(&oled)) {
        printf("Failed to Initialize SSD1306. Check I2C connection.\n");
        sleep_ms(1000);
    }
    printf("SSD1306 Initialized Successfully!\n");
    set_state_default_led(true);

    static uint8_t buf[SSD1306_BUF_LEN];
    int x = 0;
    while (true) {
        memset(buf, 0, sizeof(buf));
        ssd1306_write_string(buf, 0, 0, "Hello OLED 4440!");
        ssd1306_write_string(buf, 0, 12, "rp2_runtime_lib");
        for (int w = 0; w < BAR_WIDTH; w++) {
            ssd1306_draw_line(buf, x + w, 24, x + w, SSD1306_HEIGHT - 1, true);
        }
        ssd1306_render(&oled, buf, NULL);

        x++;
        if (x + BAR_WIDTH > SSD1306_WIDTH) {
            x = 0; /* wrap around, bar starts again from the left */
        }
        toggle_state_default_led();
        sleep_ms(STEP_DELAY_MS);
    }
}
