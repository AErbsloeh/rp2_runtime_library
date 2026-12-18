#include "peri/oled_4440/ssd1306.h"
#include "peri/oled_4440/ssd1306_font.h"


// ====================== COMMAND DEFINITIONS =======================
#define SSD1306_SET_MEM_MODE        _u(0x20)
#define SSD1306_SET_COL_ADDR        _u(0x21)
#define SSD1306_SET_PAGE_ADDR       _u(0x22)
#define SSD1306_SET_HORIZ_SCROLL    _u(0x26)
#define SSD1306_SET_SCROLL          _u(0x2E)

#define SSD1306_SET_DISP_START_LINE _u(0x40)

#define SSD1306_SET_CONTRAST        _u(0x81)
#define SSD1306_SET_CHARGE_PUMP     _u(0x8D)

#define SSD1306_SET_SEG_REMAP       _u(0xA0)
#define SSD1306_SET_ENTIRE_ON       _u(0xA4)
#define SSD1306_SET_ALL_ON          _u(0xA5)
#define SSD1306_SET_NORM_DISP       _u(0xA6)
#define SSD1306_SET_INV_DISP        _u(0xA7)
#define SSD1306_SET_MUX_RATIO       _u(0xA8)
#define SSD1306_SET_DISP            _u(0xAE)
#define SSD1306_SET_COM_OUT_DIR     _u(0xC0)

#define SSD1306_SET_DISP_OFFSET     _u(0xD3)
#define SSD1306_SET_DISP_CLK_DIV    _u(0xD5)
#define SSD1306_SET_PRECHARGE       _u(0xD9)
#define SSD1306_SET_COM_PIN_CFG     _u(0xDA)
#define SSD1306_SET_VCOM_DESEL      _u(0xDB)

// Control byte of an I2C transfer: Co = 0 (only data follows), D/C# selects command (0) or display data (1)
#define SSD1306_CTRL_CMD_STREAM     _u(0x00)
#define SSD1306_CTRL_DATA_STREAM    _u(0x40)
#define SSD1306_CMD_LIST_MAX        32


// ======================= INTERNAL HELPER FUNCTIONS =======================
static inline int ssd1306_abs(int v) {
    return v < 0 ? -v : v;
}


static bool ssd1306_write(ssd1306_t* config, uint8_t *data, size_t data_len) {
    return construct_i2c_write_data(config->i2c_mod, SSD1306_I2C_ADR, data, data_len);
}


static bool ssd1306_area_valid(const render_area_t* area) {
    return area->start_col <= area->end_col && area->end_col < SSD1306_WIDTH &&
           area->start_page <= area->end_page && area->end_page < SSD1306_NUM_PAGES;
}


// ======================= CALLABLE FUNCTIONS =======================
bool ssd1306_init(ssd1306_t* config) {
    config->init_done = false;
    if(!config->i2c_mod->init_done) {
        init_i2c_module(config->i2c_mod);
    }
    if(!check_i2c_bus_for_device_specific(config->i2c_mod, SSD1306_I2C_ADR)) {
        return false;
    }

    const uint8_t cmds[] = {
        SSD1306_SET_DISP,               // set display off
        /* memory mapping */
        SSD1306_SET_MEM_MODE,           // set memory address mode 0 = horizontal, 1 = vertical, 2 = page
        0x00,                           // horizontal addressing mode
        /* resolution and layout */
        SSD1306_SET_DISP_START_LINE,    // set display start line to 0
        SSD1306_SET_SEG_REMAP | 0x01,   // set segment re-map, column address 127 is mapped to SEG0
        SSD1306_SET_MUX_RATIO,          // set multiplex ratio
        SSD1306_HEIGHT - 1,             // Display height - 1
        SSD1306_SET_COM_OUT_DIR | 0x08, // set COM (common) output scan direction. Scan from bottom up, COM[N-1] to COM0
        SSD1306_SET_DISP_OFFSET,        // set display offset
        0x00,                           // no offset
        SSD1306_SET_COM_PIN_CFG,        // set COM (common) pins hardware configuration
#if (SSD1306_HEIGHT == 64)
        0x12,                           // alternative COM pin configuration (128x64)
#else
        0x02,                           // sequential COM pin configuration (128x32)
#endif
        /* timing and driving scheme */
        SSD1306_SET_DISP_CLK_DIV,       // set display clock divide ratio
        0x80,                           // div ratio of 1, standard freq
        SSD1306_SET_PRECHARGE,          // set pre-charge period
        0xF1,                           // Vcc internally generated on our board
        SSD1306_SET_VCOM_DESEL,         // set VCOMH deselect level
        0x30,                           // 0.83xVcc
        /* display */
        SSD1306_SET_CONTRAST,           // set contrast control
        0xFF,
        SSD1306_SET_ENTIRE_ON,          // set entire display on to follow RAM content
        SSD1306_SET_NORM_DISP,          // set normal (not inverted) display
        SSD1306_SET_CHARGE_PUMP,        // set charge pump
        0x14,                           // Vcc internally generated on our board
        SSD1306_SET_SCROLL | 0x00,      // deactivate horizontal scrolling if set. This is necessary as memory writes will corrupt if scrolling was enabled
        SSD1306_SET_DISP | 0x01,        // turn display on
    };
    config->init_done = ssd1306_send_cmd_list(config, cmds, count_of(cmds));
    return config->init_done;
}


uint16_t ssd1306_calculate_render_arena_buflen(render_area_t* area) {
    // calculate how long the flattened buffer will be for a render area
    if(!ssd1306_area_valid(area)) {
        return 0;
    }
    return (uint16_t)((area->end_col - area->start_col + 1) * (area->end_page - area->start_page + 1));
}


bool ssd1306_send_cmd(ssd1306_t* config, uint8_t cmd) {
    // Co = 1, D/C = 0 => one command byte follows
    uint8_t buf[2] = {0x80, cmd};
    return ssd1306_write(config, buf, sizeof(buf));
}


bool ssd1306_send_cmd_list(ssd1306_t* config, const uint8_t *buf, size_t num) {
    // Command stream: one control byte, then all commands and their parameters (in parts of SSD1306_CMD_LIST_MAX bytes)
    uint8_t tx[SSD1306_CMD_LIST_MAX + 1];
    bool ok = true;
    tx[0] = SSD1306_CTRL_CMD_STREAM;
    for(size_t pos = 0; pos < num; pos += SSD1306_CMD_LIST_MAX) {
        size_t len = (num - pos > SSD1306_CMD_LIST_MAX) ? SSD1306_CMD_LIST_MAX : num - pos;
        for(size_t i = 0; i < len; i++) {
            tx[i + 1] = buf[pos + i];
        }
        ok &= ssd1306_write(config, tx, len + 1);
    }
    return ok;
}


bool ssd1306_send_buffer(ssd1306_t* config, const uint8_t buf[], size_t buflen) {
    // in horizontal addressing mode, the column address pointer auto-increments and then wraps around to the next page,
    // so the whole area is sent in one transfer. The static buffer has the size of the whole display.
    static uint8_t temp_buf[SSD1306_BUF_LEN + 1];
    if(buflen == 0 || buflen > SSD1306_BUF_LEN) {
        return false;
    }

    temp_buf[0] = SSD1306_CTRL_DATA_STREAM;
    for(size_t i = 0; i < buflen; i++) {
        temp_buf[i + 1] = buf[i];
    }
    return ssd1306_write(config, temp_buf, buflen + 1);
}


void ssd1306_set_scroll(ssd1306_t* config, bool on) {
    // configure horizontal scrolling
    const uint8_t cmds[] = {
        SSD1306_SET_HORIZ_SCROLL | 0x00,
        0x00,                           // dummy byte
        0x00,                           // start page 0
        0x00,                           // time interval
        SSD1306_NUM_PAGES - 1,          // end page
        0x00,                           // dummy byte
        0xFF,                           // dummy byte
        SSD1306_SET_SCROLL | (on ? 0x01 : 0) // Start/stop scrolling
    };
    ssd1306_send_cmd_list(config, cmds, count_of(cmds));
}


bool ssd1306_render(ssd1306_t* config, const uint8_t *buf, render_area_t *area) {
    render_area_t full = {0, SSD1306_WIDTH - 1, 0, SSD1306_NUM_PAGES - 1};
    if(area == NULL) {
        area = (config->render_area != NULL) ? config->render_area : &full;
    }
    uint16_t buflen = ssd1306_calculate_render_arena_buflen(area);
    if(buflen == 0) {
        return false;
    }

    const uint8_t cmds[] = {
        SSD1306_SET_COL_ADDR,
        area->start_col,
        area->end_col,
        SSD1306_SET_PAGE_ADDR,
        area->start_page,
        area->end_page
    };
    return ssd1306_send_cmd_list(config, cmds, count_of(cmds)) && ssd1306_send_buffer(config, buf, buflen);
}


void ssd1306_set_pixel(uint8_t* buf, int x, int y, bool on) {
    if (x < 0 || x >= SSD1306_WIDTH || y < 0 || y >= SSD1306_HEIGHT) {
        return;
    }
    // One page holds 8 pixel rows, each byte is one column of a page (bit 0 = top row)
    int byte_idx = (y / SSD1306_PAGE_HEIGHT) * SSD1306_WIDTH + x;
    if (on)
        buf[byte_idx] |=  (uint8_t)(1u << (y % SSD1306_PAGE_HEIGHT));
    else
        buf[byte_idx] &= (uint8_t)~(1u << (y % SSD1306_PAGE_HEIGHT));
}


void ssd1306_draw_line(uint8_t* buf, int x0, int y0, int x1, int y1, bool on) {
    int dx =  ssd1306_abs(x1-x0);
    int sx = x0<x1 ? 1 : -1;
    int dy = -ssd1306_abs(y1-y0);
    int sy = y0<y1 ? 1 : -1;
    int err = dx+dy;
    int e2;

    while (true) {
        ssd1306_set_pixel(buf, x0, y0, on);
        if (x0 == x1 && y0 == y1)
            break;
        e2 = 2*err;

        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}


void ssd1306_write_char(uint8_t* buf, int16_t x, int16_t y, uint8_t ch) {
    if (ch < SSD1306_FONT_FIRST || ch > SSD1306_FONT_LAST) {
        ch = ' ';
    }
    const uint8_t *glyph = ssd1306_font[ch - SSD1306_FONT_FIRST];
    // The whole 8x8 cell is written (background off), pixels outside the display are cut off
    for (int col = 0; col < SSD1306_FONT_WIDTH; col++) {
        for (int row = 0; row < SSD1306_FONT_HEIGHT; row++) {
            ssd1306_set_pixel(buf, x + col, y + row, (glyph[col] >> row) & 0x01);
        }
    }
}


void ssd1306_write_string(uint8_t* buf, int16_t x, int16_t y, const char* str) {
    while (*str && x < SSD1306_WIDTH) {
        ssd1306_write_char(buf, x, y, (uint8_t)*str++);
        x += SSD1306_FONT_WIDTH;
    }
}
