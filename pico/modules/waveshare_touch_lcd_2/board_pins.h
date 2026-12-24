#ifndef BOARD_PINS_H
#define BOARD_PINS_H

/* Waveshare RP2350-Touch-LCD-2(-C), as its demo code wires it */

#define PIN_CAM_D0 0 /* D0 to D7 on GP0 to GP7 */
#define PIN_CAM_VSYNC 8
#define PIN_CAM_HREF 9
#define PIN_CAM_PCLK 10
#define PIN_CAM_XCLK 11 /* no clock output on this pin: a PWM */
#define PIN_CAM_SIOD 22 /* I2C1 SDA */
#define PIN_CAM_SIOC 23 /* I2C1 SCL */

#define PIN_TOUCH_SDA 12 /* I2C0 */
#define PIN_TOUCH_SCL 13

#define PIN_LCD_BL 15
#define PIN_LCD_DC 16
#define PIN_LCD_CS 17
#define PIN_LCD_SCK 18 /* SPI0 */
#define PIN_LCD_MOSI 19
#define PIN_LCD_RES 20 /* resets the touch controller too */

#endif
