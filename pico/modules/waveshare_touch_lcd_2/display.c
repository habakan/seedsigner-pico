/* The board's 240x320 ST7789 for _gfx, and its CST816D touch panel as SeedSigner's eight buttons: SeedSigner has
 * the top 240 rows, and the 80 below are a pad of keys, drawn once and read by _touch.key() */
#include "display.h"
#include "board_pins.h"
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "hardware/spi.h"
#include "pico/time.h"
#include "py/runtime.h"

#define TOUCH_ADDR 0x15
#define TOUCH_TIMEOUT_US 2000
#define PAD_Y 240
#define KEY_W 60
#define KEY_H 40

/* The pad, by the key SeedSigner's serial keys name (RPi/GPIO.py): press, up, KEY1, KEY2 / left, down, right, KEY3 */
static const char pad[2][4] = {{'p', 'u', '1', '2'}, {'l', 'd', 'r', '3'}};

static void send(bool data, const uint8_t *p, size_t n) {
    gpio_put(PIN_LCD_DC, data);
    gpio_put(PIN_LCD_CS, 0);
    spi_write_blocking(spi0, p, n);
    gpio_put(PIN_LCD_CS, 1);
}

static void cmd(uint8_t c, const uint8_t *data, size_t n) {
    send(false, &c, 1);
    if (n) send(true, data, n);
}

void gfx_display_window(int x0, int y0, int x1, int y1) {
    uint8_t ca[4] = {0, (uint8_t)x0, 0, (uint8_t)(x1 - 1)};
    uint8_t ra[4] = {(uint8_t)(y0 >> 8), (uint8_t)y0, (uint8_t)((y1 - 1) >> 8), (uint8_t)(y1 - 1)};
    cmd(0x2a, ca, 4);
    cmd(0x2b, ra, 4);
    cmd(0x2c, NULL, 0);
}

void gfx_display_write(const uint8_t *data, size_t n) {
    send(true, data, n);
}

/* Whether the key's sign covers (x, y), taken from the key's centre */
static bool sign(char k, int x, int y) {
    static const uint8_t digits[3][7] = {{4, 12, 4, 4, 4, 4, 14}, {14, 17, 1, 2, 4, 8, 31}, {14, 17, 1, 6, 1, 17, 14}};
    int along = k == 'u' ? y : k == 'd' ? -y : k == 'l' ? x : -x, across = k == 'u' || k == 'd' ? x : y;
    if (k == 'p') return x * x + y * y <= 81;
    if (k >= '1' && k <= '3') {
        int cx = (x + 30) / 3 - 7, cy = (y + 30) / 3 - 6; /* 5x7 dots of 3 pixels */
        return cx >= 0 && cx < 5 && cy >= 0 && cy < 7 && digits[k - '1'][cy] >> (4 - cx) & 1;
    }
    return along >= -9 && along <= 9 && 2 * (across < 0 ? -across : across) <= along + 9;
}

static void draw_pad(void) {
    uint8_t line[240 * 2];
    gfx_display_window(0, PAD_Y, 240, PAD_Y + 2 * KEY_H);
    for (int y = 0; y < 2 * KEY_H; y++) {
        for (int x = 0; x < 240; x++) {
            int kx = x % KEY_W, ky = y % KEY_H;
            bool edge = kx < 2 || kx >= KEY_W - 2 || ky < 2 || ky >= KEY_H - 2;
            uint16_t p = edge ? 0 : sign(pad[y / KEY_H][x / KEY_W], kx - KEY_W / 2, ky - KEY_H / 2) ? 0xfca0 : 0x2965;
            line[2 * x] = (uint8_t)(p >> 8), line[2 * x + 1] = (uint8_t)p;
        }
        gfx_display_write(line, sizeof line);
    }
}

static bool touch_up;

static void touch_init(void) {
    /* No sleep between touches, and reports of where the finger is */
    static const uint8_t setup[][2] = {{0xfe, 1}, {0xfa, 0x41}, {0xed, 1}, {0xee, 1}};
    i2c_init(i2c0, 400 * 1000);
    gpio_set_function(PIN_TOUCH_SDA, GPIO_FUNC_I2C);
    gpio_set_function(PIN_TOUCH_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(PIN_TOUCH_SDA);
    gpio_pull_up(PIN_TOUCH_SCL);
    for (size_t i = 0; i < sizeof setup / sizeof setup[0]; i++)
        i2c_write_timeout_us(i2c0, TOUCH_ADDR, setup[i], 2, false, TOUCH_TIMEOUT_US);
    touch_up = true;
}

void gfx_display_init(void) {
    /* Waveshare's demo's (LCD_2in.cpp): command, length, data; its panel mirrors columns and is BGR */
    static const uint8_t setup[] = {
        0x36, 1, 0x48, 0x3a, 1, 0x05, 0xf0, 1, 0xc3, 0xf0, 1, 0x96, 0xb4, 1, 0x01, 0xb7, 1, 0xc6, 0xc0, 2, 0x80, 0x45,
        0xc1, 1, 0x13, 0xc2, 1, 0xa7, 0xc5, 1, 0x0a, 0xe8, 8, 0x40, 0x8a, 0x00, 0x00, 0x29, 0x19, 0xa5, 0x33,
        0xe0, 14, 0xd0, 0x08, 0x0f, 0x06, 0x06, 0x33, 0x30, 0x33, 0x47, 0x17, 0x13, 0x13, 0x2b, 0x31,
        0xe1, 14, 0xd0, 0x0a, 0x11, 0x0b, 0x09, 0x07, 0x2f, 0x33, 0x47, 0x38, 0x15, 0x16, 0x2c, 0x32,
        0xf0, 1, 0x3c, 0xf0, 1, 0x69};
    static const uint8_t out[] = {PIN_LCD_BL, PIN_LCD_DC, PIN_LCD_CS, PIN_LCD_RES};
    for (size_t i = 0; i < sizeof out; i++) {
        gpio_init(out[i]);
        gpio_set_dir(out[i], GPIO_OUT); /* low: dark, and in reset */
    }
    gpio_put(PIN_LCD_CS, 1);
    sleep_ms(100);
    gpio_put(PIN_LCD_RES, 1);
    sleep_ms(120);
    spi_init(spi0, 62500000);
    spi_set_format(spi0, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    gpio_set_function(PIN_LCD_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_LCD_MOSI, GPIO_FUNC_SPI);
    cmd(0x11, NULL, 0);
    sleep_ms(120);
    for (const uint8_t *p = setup; p < setup + sizeof setup; p += 2 + p[1]) cmd(p[0], p + 2, p[1]);
    sleep_ms(120);
    cmd(0x21, NULL, 0);
    draw_pad();
    cmd(0x29, NULL, 0);
    gpio_put(PIN_LCD_BL, 1);
    touch_init();
}

/* Where the finger is, if there is one */
static bool finger(int *x, int *y) {
    uint8_t reg = 0x02, r[5];
    if (!touch_up || i2c_write_timeout_us(i2c0, TOUCH_ADDR, &reg, 1, true, TOUCH_TIMEOUT_US) != 1 ||
        i2c_read_timeout_us(i2c0, TOUCH_ADDR, r, sizeof r, false, TOUCH_TIMEOUT_US) != sizeof r || !r[0])
        return false;
    *x = (r[1] & 15) << 8 | r[2], *y = (r[3] & 15) << 8 | r[4];
    return true;
}

/* raw(): the finger's (x, y), or None, to check the panel */
static mp_obj_t touch_raw(void) {
    int x, y;
    if (!finger(&x, &y)) return mp_const_none;
    mp_obj_t t[2] = {MP_OBJ_NEW_SMALL_INT(x), MP_OBJ_NEW_SMALL_INT(y)};
    return mp_obj_new_tuple(2, t);
}
static MP_DEFINE_CONST_FUN_OBJ_0(touch_raw_obj, touch_raw);

/* key(): the pad's key under the finger as its character's code, or 0. Read at most every 5 ms, as SeedSigner asks
 * for its eight buttons one by one; a held finger can drop out for a moment, so a key lasts 40 ms past it */
static mp_obj_t touch_key(void) {
    static uint32_t read_ms, seen_ms;
    static char key;
    uint32_t now = to_ms_since_boot(get_absolute_time());
    int x, y;
    if (now - read_ms >= 5) {
        read_ms = now;
        if (finger(&x, &y)) {
            key = y >= PAD_Y && y < PAD_Y + 2 * KEY_H && x < 240 ? pad[(y - PAD_Y) / KEY_H][x / KEY_W] : 0;
            seen_ms = now;
        } else if (now - seen_ms >= 40) key = 0;
    }
    return MP_OBJ_NEW_SMALL_INT(key);
}
static MP_DEFINE_CONST_FUN_OBJ_0(touch_key_obj, touch_key);

static const mp_rom_map_elem_t globals[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR__touch) },
    { MP_ROM_QSTR(MP_QSTR_raw), MP_ROM_PTR(&touch_raw_obj) },
    { MP_ROM_QSTR(MP_QSTR_key), MP_ROM_PTR(&touch_key_obj) },
};
static MP_DEFINE_CONST_DICT(globals_dict, globals);

const mp_obj_module_t touch_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&globals_dict,
};
MP_REGISTER_MODULE(MP_QSTR__touch, touch_module);
