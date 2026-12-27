/**
 * @file ui.c
 * @brief Minimalist OLED sidebar icons and procedural 48x48 Tamagotchi sprite engine.
 *
 * Design highlights (great talking points):
 *  - Procedural rendering instead of static bitmaps: storing 6 moods x 8 frames as raw
 *    48x48 bitmaps would consume 6 * 8 * 288 = 13.8 KB of flash! Drawing the pet
 *    procedurally into a temporary 288-byte tile buffer saves kilobytes of flash and
 *    keeps RAM usage well within the ATmega328P's 2 KB SRAM.
 *  - 2x pixel scaling: all coordinates are authored on a clean 24x24 logical grid and
 *    automatically expanded into 2x2 physical pixel blocks (48x48 px = 6 pages x 48 cols).
 */

#include "ui.h"
#include "oled.h"
#include <string.h>

// 8x8 monochrome sidebar icons in SSD1306 column-byte format (bit 0 = top, bit 7 = bottom)
static const uint8_t icon_therm[8] = {0x00, 0x70, 0xFE, 0xF9, 0xFE, 0x70, 0x0A, 0x00}; // Thermometer
static const uint8_t icon_cloud[8] = {0x30, 0x7C, 0x7E, 0x7E, 0x7C, 0x78, 0x78, 0x30}; // Air humidity cloud
static const uint8_t icon_drop[8]  = {0x00, 0x78, 0xCC, 0xFF, 0xFC, 0x78, 0x00, 0x00}; // Soil moisture droplet

/**
 * Draw the static 8x8 icons along the left margin of the OLED (column 2).
 * Pages 2, 4, and 6 are used intentionally — Page 5 is left blank to work around a
 * physical dead-pixel spot on the prototype OLED panel.
 */
void ui_init_icons(void) {
    oled_draw_icon8(2, 2, icon_therm); // Row for temperature
    oled_draw_icon8(2, 4, icon_cloud); // Row for air humidity
    oled_draw_icon8(2, 6, icon_drop);  // Row for soil moisture
}

/* ============================================================================
 * Procedural Tamagotchi Engine (24x24 logical grid -> 48x48 physical pixels)
 * ============================================================================ */

/**
 * Set a single logical pixel (x, y) in [0..23] x [0..23] as a 2x2 physical block
 * inside the 6-page x 48-column SSD1306 tile buffer.
 *
 * Bit-packing math:
 *  - Each 8-px SSD1306 page holds 4 logical rows -> page = y >> 2 (y / 4).
 *  - Within that page, logical row (y & 3) occupies 2 adjacent vertical bits:
 *    mask = 0x03 << ((y & 3) << 1)  (shifts by 0, 2, 4, or 6).
 *  - Horizontally, logical column x maps to physical columns (x << 1) and (x << 1) + 1.
 */
static void tama_px(uint8_t buf[6][48], int8_t x, int8_t y) {
    if (x >= 0 && x < 24 && y >= 0 && y < 24) {
        uint8_t page = (uint8_t)(y >> 2);
        uint8_t mask = (uint8_t)(0x03 << ((y & 3) << 1));
        uint8_t px   = (uint8_t)(x << 1);
        buf[page][px]     |= mask;
        buf[page][px + 1] |= mask;
    }
}

/**
 * Clear a single logical pixel (2x2 physical block) in the tile buffer.
 * Used to punch highlights in eyes, hollow out bubbles, and erase the lower body under water.
 */
static void tama_clr(uint8_t buf[6][48], int8_t x, int8_t y) {
    if (x >= 0 && x < 24 && y >= 0 && y < 24) {
        uint8_t page = (uint8_t)(y >> 2);
        uint8_t mask = (uint8_t)(0x03 << ((y & 3) << 1));
        uint8_t px   = (uint8_t)(x << 1);
        buf[page][px]     &= (uint8_t)~mask;
        buf[page][px + 1] &= (uint8_t)~mask;
    }
}

/** Draw an inclusive horizontal line from x0 to x1 at logical row y. */
static void tama_hline(uint8_t buf[6][48], int8_t x0, int8_t x1, int8_t y) {
    for (int8_t x = x0; x <= x1; x++) tama_px(buf, x, y);
}

/** Draw a filled rectangle of width w and height h starting at logical (x0, y0). */
static void tama_rect(uint8_t buf[6][48], int8_t x0, int8_t y0, int8_t w, int8_t h) {
    for (int8_t y = y0; y < y0 + h; y++) {
        for (int8_t x = x0; x < x0 + w; x++) tama_px(buf, x, y);
    }
}

/**
 * Draw the rounded Tamagotchi body contour with optional animation offsets and feet.
 *
 * @param sx         Horizontal shake offset (used for shivering in MOOD_FRIO).
 * @param dy         Vertical bounce/sink offset (used in MOOD_FELIZ, MOOD_ENCHARCADO, MOOD_NOITE).
 * @param show_feet  1 to draw little feet underneath, 0 when submerged or curled up sleeping.
 */
static void tama_body(uint8_t buf[6][48], int8_t sx, int8_t dy, uint8_t show_feet) {
    // Upper rounded crown
    tama_hline(buf, 7 + sx, 16 + sx, 6 + dy);
    tama_hline(buf, 5 + sx, 6 + sx,  7 + dy);
    tama_hline(buf, 17 + sx, 18 + sx, 7 + dy);
    tama_px(buf, 4 + sx, 8 + dy);  tama_px(buf, 19 + sx, 8 + dy);
    tama_px(buf, 3 + sx, 9 + dy);  tama_px(buf, 20 + sx, 9 + dy);
    tama_px(buf, 3 + sx, 10 + dy); tama_px(buf, 20 + sx, 10 + dy);

    // Left and right vertical body sides
    for (int8_t y = 11; y <= 16; y++) {
        tama_px(buf, 2 + sx, y + dy);
        tama_px(buf, 21 + sx, y + dy);
    }

    // Lower rounded base
    tama_px(buf, 3 + sx, 17 + dy); tama_px(buf, 20 + sx, 17 + dy);
    tama_px(buf, 3 + sx, 18 + dy); tama_px(buf, 20 + sx, 18 + dy);
    tama_hline(buf, 4 + sx, 5 + sx, 19 + dy);
    tama_hline(buf, 18 + sx, 19 + sx, 19 + dy);
    tama_hline(buf, 6 + sx, 17 + sx, 20 + dy);

    if (show_feet) {
        tama_hline(buf, 7 + sx, 8 + sx, 21 + dy);
        tama_hline(buf, 15 + sx, 16 + sx, 21 + dy);
        tama_hline(buf, 6 + sx, 8 + sx, 22 + dy);
        tama_hline(buf, 15 + sx, 17 + sx, 22 + dy);
    }
}

/**
 * Draw the two-leaf plant sprout on top of the Tamagotchi head.
 *
 * @param droopy  0 = perky upright leaves; 1 = wilted/drooping leaves (thirsty or hot).
 */
static void tama_sprout(uint8_t buf[6][48], int8_t sx, int8_t dy, uint8_t droopy) {
    if (!droopy) {
        // Upright healthy sprout
        tama_hline(buf, 8 + sx, 9 + sx, 1 + dy);
        tama_hline(buf, 14 + sx, 15 + sx, 1 + dy);
        tama_hline(buf, 7 + sx, 10 + sx, 2 + dy);
        tama_hline(buf, 13 + sx, 16 + sx, 2 + dy);
        tama_hline(buf, 8 + sx, 10 + sx, 3 + dy);
        tama_hline(buf, 13 + sx, 15 + sx, 3 + dy);
        tama_hline(buf, 10 + sx, 13 + sx, 4 + dy);
        tama_hline(buf, 11 + sx, 12 + sx, 5 + dy);
    } else {
        // Wilted leaves curving downward
        tama_hline(buf, 9 + sx, 14 + sx, 2 + dy);
        tama_hline(buf, 8 + sx, 9 + sx, 3 + dy);
        tama_hline(buf, 11 + sx, 12 + sx, 3 + dy);
        tama_hline(buf, 14 + sx, 15 + sx, 3 + dy);
        tama_hline(buf, 7 + sx, 8 + sx, 4 + dy);
        tama_hline(buf, 11 + sx, 12 + sx, 4 + dy);
        tama_hline(buf, 15 + sx, 16 + sx, 4 + dy);
        tama_hline(buf, 11 + sx, 12 + sx, 5 + dy);
    }
}

/**
 * Compose one 48x48 animated Tamagotchi frame for `mood` and flush all 6 pages to the OLED.
 *
 * @param col_start   Leftmost OLED column (0..80; main.c places it at column 76).
 * @param page_start  Top OLED page (0..2; main.c places it at page 2, spanning pages 2..7).
 * @param mood        Current plant mood state from main.c's threshold state machine.
 * @param frame       3-bit cyclic animation frame counter (0..7), incremented every 400 ms.
 */
void ui_draw_face48(uint8_t col_start, uint8_t page_start, mood_t mood, uint8_t frame) {
    // 288-byte local tile buffer (6 vertical pages x 48 columns) — freed upon return
    uint8_t buf[6][48];
    memset(buf, 0, sizeof(buf));

    // Derive base posture and motion offsets from the current mood and animation frame
    int8_t sx = (mood == MOOD_FRIO) ? ((frame & 1) ? 1 : -1) : 0; // Shiver left/right when cold
    int8_t dy = 0;
    uint8_t show_feet = 1;
    uint8_t droopy = (mood == MOOD_SEDE || mood == MOOD_CALOR);

    if (mood == MOOD_FELIZ) {
        dy = ((frame >> 1) & 1) ? -1 : 0; // Gentle upward hop every 2 frames
    } else if (mood == MOOD_ENCHARCADO) {
        dy = ((frame >> 1) & 1) ? 1 : 0;  // Bobbing slightly in water; feet hidden
        show_feet = 0;
    } else if (mood == MOOD_NOITE) {
        dy = 1;                           // Settled down to sleep; feet tucked away
        show_feet = 0;
    }

    tama_body(buf, sx, dy, show_feet);
    tama_sprout(buf, sx, dy, droopy);

    // Draw mood-specific facial expression and ambient particle animations
    if (mood == MOOD_FELIZ) {
        // Blink on frame 7; otherwise wide glossy eyes with top-left pixel cleared as highlight
        if (frame == 7) {
            tama_px(buf, 6, 12 + dy);  tama_hline(buf, 7, 8, 11 + dy);   tama_px(buf, 9, 12 + dy);
            tama_px(buf, 14, 12 + dy); tama_hline(buf, 15, 16, 11 + dy); tama_px(buf, 17, 12 + dy);
        } else {
            tama_rect(buf, 7, 11 + dy, 2, 3);  tama_clr(buf, 7, 11 + dy);
            tama_rect(buf, 15, 11 + dy, 2, 3); tama_clr(buf, 15, 11 + dy);
        }

        // Rosy blush cheeks
        tama_hline(buf, 4, 5, 14 + dy);
        tama_hline(buf, 18, 19, 14 + dy);

        // Open grin + corner sparkle on the upward hop, calm smile when resting
        if (dy < 0) {
            tama_hline(buf, 10, 13, 15 + dy);
            tama_hline(buf, 11, 12, 16 + dy);
            tama_px(buf, 21, 2);
            tama_hline(buf, 20, 22, 3);
            tama_px(buf, 21, 4);
        } else {
            tama_px(buf, 10, 15 + dy);
            tama_hline(buf, 11, 12, 16 + dy);
            tama_px(buf, 13, 15 + dy);
        }

    } else if (mood == MOOD_SEDE) {
        // Worried angled eyebrows + glossy pleading eyes
        tama_hline(buf, 6, 7, 10);  tama_px(buf, 8, 9);
        tama_px(buf, 15, 9);        tama_hline(buf, 16, 17, 10);

        tama_rect(buf, 7, 11, 2, 3);  tama_clr(buf, 7, 11);
        tama_rect(buf, 15, 11, 2, 3); tama_clr(buf, 15, 11);

        // Panting mouth with tongue alternating on odd frames
        tama_hline(buf, 9, 14, 15);
        tama_hline(buf, 11, 12, 16);
        if (frame & 1) tama_hline(buf, 11, 12, 17);

        // Falling water droplet indicator on the top-right
        int8_t yd = 1 + (int8_t)(frame & 3);
        tama_px(buf, 21, yd);
        tama_px(buf, 20, yd + 1); tama_px(buf, 22, yd + 1);
        tama_hline(buf, 20, 22, yd + 2);

    } else if (mood == MOOD_ENCHARCADO) {
        // Wide panicked hollow eyes (3x3 ring)
        tama_rect(buf, 6, 11 + dy, 3, 3);  tama_clr(buf, 7, 12 + dy);
        tama_rect(buf, 15, 11 + dy, 3, 3); tama_clr(buf, 16, 12 + dy);

        // Gasping "O" mouth alternating size
        if (frame & 1) {
            tama_hline(buf, 11, 12, 15 + dy);
            tama_px(buf, 10, 16 + dy);
            tama_px(buf, 13, 16 + dy);
            tama_hline(buf, 11, 12, 17 + dy);
        } else {
            tama_rect(buf, 11, 16 + dy, 2, 2);
        }

        // Clip bottom of body to draw animated scrolling water waves underneath
        for (int8_t y = 20; y <= 23; y++) {
            for (int8_t x = 0; x < 24; x++) tama_clr(buf, x, y);
        }
        for (int8_t x = 1; x <= 22; x++) {
            int8_t wy = (((uint8_t)(x + frame) & 3) < 2) ? 20 : 21;
            tama_px(buf, x, wy);
        }
        for (int8_t x = 3; x <= 20; x++) {
            if (((uint8_t)(x + 8 - frame) & 3) < 2) tama_px(buf, x, 23);
        }

        // Two rising air bubbles (large hollow right bubble, small solid left bubble)
        int8_t b1y = 5 - (int8_t)(frame & 3);
        tama_rect(buf, 20, b1y, 3, 3);
        tama_clr(buf, 21, b1y + 1);

        int8_t b2y = 6 - (int8_t)((frame + 2) & 3);
        tama_rect(buf, 1, b2y, 2, 2);

    } else if (mood == MOOD_CALOR) {
        // Exhausted half-closed eyes + sad frown
        tama_hline(buf, 6, 9, 11);   tama_hline(buf, 7, 8, 12);
        tama_hline(buf, 14, 17, 11); tama_hline(buf, 15, 16, 12);

        tama_px(buf, 9, 16);
        tama_hline(buf, 10, 13, 15);
        tama_px(buf, 14, 16);

        // Falling sweat drop on the right
        int8_t yd = 2 + (int8_t)(frame & 3);
        tama_px(buf, 21, yd);
        tama_hline(buf, 20, 22, yd + 1);
        tama_px(buf, 21, yd + 2);

        // Shimmering vertical heat wave on the top-left
        int8_t hx = (frame & 1) ? 1 : 0;
        tama_px(buf, 2 + hx, 2);
        tama_px(buf, 3 - hx, 3);
        tama_px(buf, 2 + hx, 4);
        tama_px(buf, 3 - hx, 5);

    } else if (mood == MOOD_FRIO) {
        // Tightly squinted "> <" eyes shifted by horizontal shiver `sx`
        tama_hline(buf, 6 + sx, 7 + sx, 11);
        tama_px(buf, 8 + sx, 12);
        tama_hline(buf, 6 + sx, 7 + sx, 13);

        tama_hline(buf, 16 + sx, 17 + sx, 11);
        tama_px(buf, 15 + sx, 12);
        tama_hline(buf, 16 + sx, 17 + sx, 13);

        // Zigzag chattering mouth
        for (int8_t x = 8; x <= 15; x++) {
            tama_px(buf, x + sx, (x & 1) ? 15 : 16);
        }

    } else { // MOOD_NOITE (Sleep mode)
        // Peaceful closed crescent eyes
        tama_px(buf, 6, 12 + dy);  tama_hline(buf, 7, 8, 13 + dy);   tama_px(buf, 9, 12 + dy);
        tama_px(buf, 14, 12 + dy); tama_hline(buf, 15, 16, 13 + dy); tama_px(buf, 17, 12 + dy);

        // Slow breathing mouth alternating between small "o" and flat line
        if ((frame >> 1) & 1) {
            tama_rect(buf, 11, 15 + dy, 2, 2);
        } else {
            tama_hline(buf, 11, 12, 16 + dy);
        }

        // Bobbing sleeping "Z" glyph in the top-right corner
        int8_t zy = 1 + (int8_t)((frame >> 1) & 1);
        tama_hline(buf, 19, 22, zy);
        tama_px(buf, 21, zy + 1);
        tama_px(buf, 20, zy + 2);
        tama_hline(buf, 19, 22, zy + 3);
    }

    // Flush the 6 rendered pages (6 x 48 = 288 bytes) to the OLED over I2C
    for (uint8_t p = 0; p < 6; p++) {
        oled_write_page(col_start, page_start + p, buf[p], 48);
    }
}