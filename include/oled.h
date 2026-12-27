/**
 * @file oled.h
 * @brief Bare-metal I2C driver interface for the SSD1306 128x64 monochrome OLED display.
 *        Streams pixels directly to GDDRAM (8 pages x 128 columns) without a 1 KB RAM framebuffer.
 */

#ifndef OLED_H
#define OLED_H

#include <stdint.h>

/** Send a single SSD1306 command byte over I2C (control byte 0x00). */
void oled_cmd(uint8_t cmd);

/** Run the SSD1306 power-on initialization sequence (charge pump, addressing, orientation, contrast). */
void oled_init(void);

/** Position the GDDRAM write window at column col (0-127) and page (0-7, each page is 8 px tall). */
void oled_set_cursor(uint8_t col, uint8_t page);

/** Clear all 1024 bytes of OLED GDDRAM (blank the entire 128x64 screen). */
void oled_clear(void);

/** Draw a full-width 1-pixel horizontal separator line across the middle of the specified page. */
void oled_draw_divider(uint8_t page);

/** Stream len raw vertical-byte columns to GDDRAM starting at (col, page). */
void oled_write_page(uint8_t col, uint8_t page, const uint8_t *data, uint8_t len);

/** Draw an 8x8 monochrome bitmap icon (8 column bytes) at (col, page). */
void oled_draw_icon8(uint8_t col, uint8_t page, const uint8_t icon[8]);

/** Draw one 5x7 ASCII character plus a 1-column spacer (6 px total width) at the current cursor. */
void oled_draw_char(char c);

/** Print a NUL-terminated string starting at the current OLED cursor. */
void oled_print(const char *str);

/** Print a string padded with trailing spaces to exactly width characters (prevents ghosting without clearing). */
void oled_print_padded(const char *str, uint8_t width);

#endif