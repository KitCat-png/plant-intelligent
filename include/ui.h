/**
 * @file ui.h
 * @brief OLED user-interface icons and procedural 48x48 Tamagotchi sprite engine interface.
 */

#ifndef UI_H
#define UI_H

#include <stdint.h>

/** Plant companion emotional states driven by sensor thresholds (order matches mood_names[] in main.c). */
typedef enum {
    MOOD_FELIZ = 0,   // Optimal environment (happy, bouncing)
    MOOD_SEDE,        // Low soil moisture (thirsty, droopy sprout + falling drop)
    MOOD_ENCHARCADO,  // Excess soil moisture (overwatered, waves + rising bubbles)
    MOOD_CALOR,       // High temperature (hot, sweat drop + heat wave)
    MOOD_FRIO,        // Low temperature (cold, shivering)
    MOOD_NOITE        // Low ambient light (sleeping with floating 'Z')
} mood_t;

/** Draw the static 8x8 temperature, air-humidity, and soil-moisture icons on the left OLED column. */
void ui_init_icons(void);

/** Render a 48x48 (24x24 scaled 2x) animated Tamagotchi frame at (col_start, page_start) for the given mood. */
void ui_draw_face48(uint8_t col_start, uint8_t page_start, mood_t mood, uint8_t frame);

#endif