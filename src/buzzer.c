/**
 * @file buzzer.c
 * @brief Hardware-timed piezo buzzer driver using ATmega328P 8-bit Timer/Counter2.
 *
 * Connected to Pin 17 (PB3 / OC2A). When BUZZER_PASSIVE == 1, Timer2 toggles OC2A
 * directly in hardware (CTC mode) to synthesize clean square-wave musical tones.
 */

#include "buzzer.h"
#include "config.h"
#include <avr/io.h>
#include <util/delay.h>
#include <stdint.h>

#define BUZZER_BIT PB3  // ATmega328P Pin 17 (hardware output compare pin OC2A)

/**
 * Runtime-variable millisecond delay helper.
 * Necessary because avr-libc's _delay_ms() requires a compile-time constant argument.
 */
static void delay_ms_var(uint16_t ms) {
    while (ms--) {
        _delay_ms(1);
    }
}

/** Configure PB3 (OC2A) as a digital output initialized LOW (buzzer off). */
void buzzer_init(void) {
    DDRB  |= (1 << BUZZER_BIT);
    PORTB &= (uint8_t)~(1 << BUZZER_BIT);
}

/**
 * Generate a single tone at `freq_hz` for `duration_ms` milliseconds.
 *
 * Timer2 CTC frequency calculation (when BUZZER_PASSIVE == 1):
 *   f_OC2A = F_CPU / (2 * Prescaler * (1 + OCR2A))
 * With Prescaler = 64 (CS22 = 1), 2 * 64 = 128, therefore:
 *   OCR2A = (F_CPU / (128 * freq_hz)) - 1
 * Minimum valid frequency for 8-bit OCR2A <= 255 is ~488 Hz, so tones >= 500 Hz
 * fit cleanly in OCR2A without changing prescalers.
 */
static void buzzer_play(uint16_t freq_hz, uint16_t duration_ms) {
#if BUZZER_PASSIVE
    if (freq_hz >= 500) {
        uint32_t ocr = (F_CPU / (128UL * freq_hz)) - 1;
        if (ocr > 255) ocr = 255;
        OCR2A  = (uint8_t)ocr;
        TCNT2  = 0;
        TCCR2A = (1 << COM2A0) | (1 << WGM21); // CTC mode (TOP = OCR2A) + hardware toggle on OC2A
        TCCR2B = (1 << CS22);                  // Start Timer2 with prescaler = 64
    }
    delay_ms_var(duration_ms);
    TCCR2A = 0;                                // Disconnect OC2A and return pin to GPIO control
    TCCR2B = 0;                                // Stop Timer2 clock
    PORTB &= (uint8_t)~(1 << BUZZER_BIT);      // Force pin LOW to prevent DC current through piezo
#else
    // Active buzzer mode: internal oscillator handles pitch, just toggle DC power
    (void)freq_hz;
    PORTB |= (1 << BUZZER_BIT);
    delay_ms_var(duration_ms);
    PORTB &= (uint8_t)~(1 << BUZZER_BIT);
#endif
}

/** Play a cheerful ascending C-major triad jingle on system boot (C6 -> E6 -> G6). */
void buzzer_beep_boot(void) {
    buzzer_play(1047, 70);  // C6
    _delay_ms(25);
    buzzer_play(1319, 70);  // E6
    _delay_ms(25);
    buzzer_play(1568, 110); // G6
}

/** Play a descending two-tone warning chime (A5 -> E5) when entering an alert mood. */
void buzzer_beep_alert(void) {
    buzzer_play(880, 120);  // A5
    _delay_ms(60);
    buzzer_play(660, 180);  // E5
}