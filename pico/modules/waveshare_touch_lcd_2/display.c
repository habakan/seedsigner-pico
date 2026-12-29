/* The board's 240x320 ST7789 for _gfx, and its CST816D touch panel: SeedSigner has the top 240 rows, whose taps
 * _touch.tap() gives, and the 80 below are the joystick's keys, drawn once and read by _touch.key() */
#include "display.h"
#include "board_pins.h"
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "hardware/spi.h"
#include "hardware/sync.h"
#include "pico/time.h"
#include "py/runtime.h"

#define TOUCH_ADDR 0x15
#define TOUCH_TIMEOUT_US 1000
#define TOUCH_POLL_MS 10
#define TOUCH_LIFT_MS 40 /* a held finger can drop out of the reports for less */
#define TAPS 4
#define PAD_Y 240
#define PAD_H 80
#define BORDER 6 /* a touch that starts this near the screen's edge with the pad could be meant for either */
#define EDGE 3   /* one that starts this near a side is a hand holding the board */
#define BOTTOM 8 /* the panel's last rows report x squeezed toward 0, so the pad's keys stop above them */
#define BAND_X 116 /* the panel reports ghost touches on its centre column, x 120 to 133 */
#define BAND_W 21
#define LOG 16

/* The pad's keys, named as SeedSigner's serial keys are (RPi/GPIO.py) */
static const struct { char name; uint8_t x, y, w, h; } pad[] = {
    {'l', 0, 0, 36, 80}, {'u', 36, 0, 44, 40}, {'d', 36, 40, 44, 40}, {'r', 80, 0, 36, 80},
    {'-', BAND_X, 0, BAND_W, 80}, {'p', BAND_X + BAND_W, 0, 240 - BAND_X - BAND_W, 80}};

/* The key at (x, y) of the pad: they cover all of it */
static int pad_key(int x, int y) {
    int i = 0;
    while (x < pad[i].x || x >= pad[i].x + pad[i].w || y < pad[i].y || y >= pad[i].y + pad[i].h) i++;
    return i;
}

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
    int along = k == 'u' ? y : k == 'd' ? -y : k == 'l' ? x : -x, across = k == 'u' || k == 'd' ? x : y;
    if (k == 'p') return x * x + y * y <= 225;
    return along >= -9 && along <= 9 && 2 * (across < 0 ? -across : across) <= along + 9;
}

static void draw_pad(void) {
    uint8_t line[240 * 2];
    gfx_display_window(0, PAD_Y, 240, PAD_Y + PAD_H);
    for (int y = 0; y < PAD_H; y++) {
        for (int x = 0; x < 240; x++) {
            int i = pad_key(x, y), kx = x - pad[i].x, ky = y - pad[i].y, w = pad[i].w, h = pad[i].h;
            bool edge = kx < 2 || kx >= w - 2 || ky < 2 || ky >= h - 2 || y >= PAD_H - BOTTOM || pad[i].name == '-';
            uint16_t p = edge ? 0 : sign(pad[i].name, kx - w / 2, ky - h / 2) ? 0xfca0 : 0x2965;
            line[2 * x] = (uint8_t)(p >> 8), line[2 * x + 1] = (uint8_t)p;
        }
        gfx_display_write(line, sizeof line);
    }
}

/* Where the finger is, if there is one */
static bool finger(int *x, int *y) {
    uint8_t reg = 0x02, r[5];
    if (i2c_write_timeout_us(i2c0, TOUCH_ADDR, &reg, 1, true, TOUCH_TIMEOUT_US) != 1 ||
        i2c_read_timeout_us(i2c0, TOUCH_ADDR, r, sizeof r, false, TOUCH_TIMEOUT_US) != sizeof r || r[0] != 1)
        return false; /* it tracks one finger: any other count is a read from the wrong register */
    *x = (r[1] & 15) << 8 | r[2], *y = (r[3] & 15) << 8 | r[4];
    return *x < 240 && *y < PAD_Y + PAD_H;
}

/* The touch now, or the last one, and the taps not yet taken: a tap is a touch that began and ended above the pad.
 * A touch on the pad keeps the key it began on, so a finger that rolls does not press the next key */
static volatile struct {
    bool down, on_pad, dropped, ignored, band;
    char key;
    int x, y, x0, y0;
    uint32_t seen_ms, start_ms, first, count;
    int16_t taps[TAPS][2];
} touch;

/* The last touches, for _touch.log(): start time, where they began and ended, how long, and what they were */
static volatile struct {
    uint32_t ms;
    int16_t x0, y0, x1, y1;
    uint16_t dur;
    char what; /* t: tap, a pad key's name, b: on the centre column, i: ignored, d: dropped, -: neither */
} log_[LOG];
static volatile uint32_t log_n;

static void log_touch(uint32_t now, char what) {
    volatile typeof(log_[0]) *e = &log_[log_n++ % LOG];
    e->ms = touch.start_ms, e->x0 = (int16_t)touch.x0, e->y0 = (int16_t)touch.y0;
    e->x1 = (int16_t)touch.x, e->y1 = (int16_t)touch.y, e->dur = (uint16_t)(now - touch.start_ms), e->what = what;
}

/* On a timer, so that a tap during a slow redraw is not missed; nothing else uses i2c0 once it runs */
static bool touch_poll(repeating_timer_t *t) {
    (void)t;
    uint32_t now = to_ms_since_boot(get_absolute_time());
    int x, y;
    if (finger(&x, &y)) {
        if (!touch.down) {
            touch.down = true, touch.dropped = false, touch.x0 = x, touch.y0 = y, touch.start_ms = now;
            touch.band = x >= BAND_X && x < BAND_X + BAND_W;
            touch.ignored = touch.band || x < EDGE || x >= 240 - EDGE || (y >= PAD_Y - BORDER && y < PAD_Y + BORDER) ||
                            y >= PAD_Y + PAD_H - BOTTOM;
            touch.on_pad = !touch.ignored && y >= PAD_Y;
            touch.key = touch.on_pad ? pad[pad_key(x, y - PAD_Y)].name : 0;
        }
        touch.x = x, touch.y = y, touch.seen_ms = now;
    } else if (touch.down && now - touch.seen_ms >= TOUCH_LIFT_MS) {
        touch.down = false;
        bool tap = !touch.ignored && !touch.on_pad && !touch.dropped && touch.y < PAD_Y;
        if (tap && touch.count < TAPS) {
            volatile int16_t *p = touch.taps[(touch.first + touch.count++) % TAPS];
            p[0] = (int16_t)touch.x, p[1] = (int16_t)touch.y;
        }
        log_touch(now, touch.band ? 'b' : touch.ignored ? 'i' : touch.on_pad ? touch.key : touch.dropped ? 'd' : tap ? 't' : '-');
    }
    return true;
}

static void touch_init(void) {
    static repeating_timer_t timer;
    /* No sleep between touches, and reports of where the finger is */
    static const uint8_t setup[][2] = {{0xfe, 1}, {0xfa, 0x41}, {0xed, 1}, {0xee, 1}};
    cancel_repeating_timer(&timer); /* a soft reset comes here again */
    i2c_init(i2c0, 400 * 1000);
    gpio_set_function(PIN_TOUCH_SDA, GPIO_FUNC_I2C);
    gpio_set_function(PIN_TOUCH_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(PIN_TOUCH_SDA);
    gpio_pull_up(PIN_TOUCH_SCL);
    for (size_t i = 0; i < sizeof setup / sizeof setup[0]; i++)
        i2c_write_timeout_us(i2c0, TOUCH_ADDR, setup[i], 2, false, TOUCH_TIMEOUT_US);
    add_repeating_timer_ms(-TOUCH_POLL_MS, touch_poll, NULL, &timer);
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

static mp_obj_t point(int x, int y) {
    mp_obj_t t[2] = {MP_OBJ_NEW_SMALL_INT(x), MP_OBJ_NEW_SMALL_INT(y)};
    return mp_obj_new_tuple(2, t);
}

/* down(): the finger's (x, y), or None */
static mp_obj_t touch_down(void) {
    return touch.down ? point(touch.x, touch.y) : mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(touch_down_obj, touch_down);

/* hover(): where the finger is, if lifting it there would be a tap, or None */
static mp_obj_t touch_hover(void) {
    bool any = touch.down && !touch.ignored && !touch.on_pad && !touch.dropped && touch.y < PAD_Y;
    return any ? point(touch.x, touch.y) : mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(touch_hover_obj, touch_hover);

/* key(): the pad's key under the finger as its character's code, or 0 */
static mp_obj_t touch_key(void) {
    return MP_OBJ_NEW_SMALL_INT(touch.down && touch.on_pad ? touch.key : 0);
}
static MP_DEFINE_CONST_FUN_OBJ_0(touch_key_obj, touch_key);

/* tap(): the (x, y) of the oldest tap not yet taken, or None */
static mp_obj_t touch_tap(void) {
    uint32_t irq = save_and_disable_interrupts();
    bool any = touch.count;
    int x = touch.taps[touch.first][0], y = touch.taps[touch.first][1];
    if (any) touch.first = (touch.first + 1) % TAPS, touch.count--;
    restore_interrupts(irq);
    return any ? point(x, y) : mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(touch_tap_obj, touch_tap);

/* drop(): forgets the taps so far and the touch under way, which were meant for the screen before */
static mp_obj_t touch_drop(void) {
    uint32_t irq = save_and_disable_interrupts();
    touch.count = 0, touch.dropped = true;
    restore_interrupts(irq);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(touch_drop_obj, touch_drop);

/* log(): the last touches, oldest first, as (ms, x0, y0, x1, y1, duration_ms, what) */
static mp_obj_t touch_log(void) {
    uint32_t n = log_n, first = n > LOG ? n - LOG : 0;
    mp_obj_t list = mp_obj_new_list(0, NULL);
    for (uint32_t i = first; i < n; i++) {
        volatile typeof(log_[0]) *e = &log_[i % LOG];
        char w = e->what;
        mp_obj_t t[7] = {mp_obj_new_int_from_uint(e->ms), MP_OBJ_NEW_SMALL_INT(e->x0), MP_OBJ_NEW_SMALL_INT(e->y0),
                         MP_OBJ_NEW_SMALL_INT(e->x1), MP_OBJ_NEW_SMALL_INT(e->y1), MP_OBJ_NEW_SMALL_INT(e->dur),
                         mp_obj_new_str(&w, 1)};
        mp_obj_list_append(list, mp_obj_new_tuple(7, t));
    }
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_0(touch_log_obj, touch_log);

static const mp_rom_map_elem_t globals[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR__touch) },
    { MP_ROM_QSTR(MP_QSTR_down), MP_ROM_PTR(&touch_down_obj) },
    { MP_ROM_QSTR(MP_QSTR_hover), MP_ROM_PTR(&touch_hover_obj) },
    { MP_ROM_QSTR(MP_QSTR_key), MP_ROM_PTR(&touch_key_obj) },
    { MP_ROM_QSTR(MP_QSTR_tap), MP_ROM_PTR(&touch_tap_obj) },
    { MP_ROM_QSTR(MP_QSTR_drop), MP_ROM_PTR(&touch_drop_obj) },
    { MP_ROM_QSTR(MP_QSTR_log), MP_ROM_PTR(&touch_log_obj) },
};
static MP_DEFINE_CONST_DICT(globals_dict, globals);

const mp_obj_module_t touch_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&globals_dict,
};
MP_REGISTER_MODULE(MP_QSTR__touch, touch_module);
