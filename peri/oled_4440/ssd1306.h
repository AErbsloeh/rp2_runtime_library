#ifndef SSD1306_H
#define SSD1306_H

#include <stdio.h>
#include "pico/stdlib.h"
#include "hal/i2c/i2c.h"

// Driver for OLED displays with the controller SSD1306 on I2C, e.g. Adafruit 4440 (Monochrome 0.91" 128x32 I2C OLED,
// STEMMA QT / Qwiic). Drawing happens in a frame buffer in the RP2xxx (1 bit per pixel, SSD1306_BUF_LEN bytes),
// ssd1306_render copies it to the display.
// Frame buffer layout (same as the display RAM): 8 pixel rows form one page, one byte is one column of a page,
// bit 0 is the top pixel: buf[(y / 8) * SSD1306_WIDTH + x], bit (y % 8).

// ======================= DEFINITIONS =======================
// Size of the display: 128x32 (Adafruit 4440). For 128x64 displays:
// target_compile_definitions(<target> PRIVATE SSD1306_HEIGHT=64)
#ifndef SSD1306_WIDTH
#define SSD1306_WIDTH       128
#endif
#ifndef SSD1306_HEIGHT
#define SSD1306_HEIGHT      32
#endif
#define SSD1306_I2C_ADR     0x3C
#define SSD1306_PAGE_HEIGHT 8
#define SSD1306_NUM_PAGES   (SSD1306_HEIGHT / SSD1306_PAGE_HEIGHT)
#define SSD1306_BUF_LEN     (SSD1306_NUM_PAGES * SSD1306_WIDTH)


// ======================= TYPE DEFINITIONS =======================
/*! \brief Structure for defining an area of the display (columns 0 ... SSD1306_WIDTH - 1, pages 0 ... SSD1306_NUM_PAGES - 1).
* \param start_col      First column
* \param end_col        Last column (included)
* \param start_page     First page (one page = 8 pixel rows)
* \param end_page       Last page (included)
*/
typedef struct {
    uint8_t start_col;
    uint8_t end_col;
    uint8_t start_page;
    uint8_t end_page;
} render_area_t;


/*! \brief Structure for configuring the SSD1306 OLED display.
* \param i2c_mod       Pointer to I2C module configuration struct (the SSD1306 supports up to 400 kHz)
* \param render_area   Pointer to the default area for ssd1306_render (NULL: whole display)
* \param init_done     Initialization done flag
*/
typedef struct {
    i2c_rp2_t *i2c_mod;
    render_area_t *render_area;
    bool init_done;
} ssd1306_t;


// ======================= FUNCTION PROTOTYPES =======================
/*! \brief Initialize the SSD1306 display (I2C module, check if the display answers, configuration, display on).
* \param config Pointer to the SSD1306 configuration structure.
* \return true if initialization is successful, false otherwise.
*/
bool ssd1306_init(ssd1306_t* config);


/*! \brief Calculate the buffer length required for rendering a specific area.
* \param area Pointer to the render area structure.
* \return The required buffer length in bytes (0 for an invalid area).
*/
uint16_t ssd1306_calculate_render_arena_buflen(render_area_t* area);


/*! \brief Send a command to the SSD1306 display.
* \param config Pointer to the SSD1306 configuration structure.
* \param cmd The command to send.
* \return true if the display acknowledged the transfer.
*/
bool ssd1306_send_cmd(ssd1306_t* config, uint8_t cmd);


/*! \brief Send a list of commands (incl. their parameters) to the SSD1306 display in one I2C transfer.
* \param config Pointer to the SSD1306 configuration structure.
* \param buf Pointer to the buffer containing the commands.
* \param num The number of commands to send.
* \return true if the display acknowledged the transfer.
*/
bool ssd1306_send_cmd_list(ssd1306_t* config, const uint8_t* buf, size_t num);


/*! \brief Send a buffer of data to the display RAM (at the current address of the display).
* \param config Pointer to the SSD1306 configuration structure.
* \param buf Pointer to the buffer containing the data to send.
* \param buflen The length of the buffer (maximum: SSD1306_BUF_LEN).
* \return true if the display acknowledged the transfer, false on error or a too long buffer.
*/
bool ssd1306_send_buffer(ssd1306_t* config, const uint8_t buf[], size_t buflen);


/*! \brief Copy a buffer into an area of the display.
* \param config Pointer to the SSD1306 configuration structure.
* \param buf Pointer to the buffer with the data of the area (ssd1306_calculate_render_arena_buflen(area) bytes).
*            For the whole display, this is the frame buffer.
* \param area Pointer to the render area structure (NULL: config->render_area, if that is NULL too: whole display).
* \return true if the area is valid and the display acknowledged the transfer.
*/
bool ssd1306_render(ssd1306_t* config, const uint8_t* buf, render_area_t* area);


/*! \brief Set the horizontal scrolling of the whole display.
* \param config Pointer to the SSD1306 configuration structure.
* \param on The scroll mode (true for on, false for off). Render only while scrolling is off.
*/
void ssd1306_set_scroll(ssd1306_t* config, bool on);


/*! \brief Set a pixel in the frame buffer (pixels outside the display are ignored).
* \param buf Pointer to the frame buffer (SSD1306_BUF_LEN bytes).
* \param x The x-coordinate of the pixel.
* \param y The y-coordinate of the pixel.
* \param on The pixel state (true for on, false for off).
*/
void ssd1306_set_pixel(uint8_t* buf, int x, int y, bool on);


/*! \brief Draw a line in the frame buffer.
* \param buf Pointer to the frame buffer.
* \param x0 The x-coordinate of the starting point.
* \param y0 The y-coordinate of the starting point.
* \param x1 The x-coordinate of the ending point.
* \param y1 The y-coordinate of the ending point.
* \param on The line state (true for on, false for off).
*/
void ssd1306_draw_line(uint8_t* buf, int x0, int y0, int x1, int y1, bool on);


/*! \brief Write a character (8x8 pixels, printable ASCII 0x20 ... 0x7E, others as space) into the frame buffer.
*         Any position is possible, the parts outside the display are cut off.
* \param buf Pointer to the frame buffer.
* \param x The x-coordinate of the upper left corner.
* \param y The y-coordinate of the upper left corner.
* \param ch The character to write.
*/
void ssd1306_write_char(uint8_t* buf, int16_t x, int16_t y, uint8_t ch);


/*! \brief Write a string into the frame buffer (8 pixels per character, 16 characters per line on 128 pixels).
* \param buf Pointer to the frame buffer.
* \param x The x-coordinate of the upper left corner.
* \param y The y-coordinate of the upper left corner.
* \param str The string to write.
*/
void ssd1306_write_string(uint8_t* buf, int16_t x, int16_t y, const char* str);


#endif
