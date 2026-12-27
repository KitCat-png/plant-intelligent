/**
 * @file buzzer.h
 * @brief Audio feedback driver interface for the piezo buzzer on PB3 (OC2A, Pin 17).
 *        Uses Timer2 hardware CTC toggle for passive buzzers or simple GPIO for active buzzers.
 */

#ifndef BUZZER_H
#define BUZZER_H

/** Configure PB3 (OC2A) as an output pin initialized LOW (silent). */
void buzzer_init(void);

/** Play a short ascending 3-note startup jingle (C6 -> E6 -> G6). */
void buzzer_beep_boot(void);

/** Play a descending 2-note warning tone (A5 -> E5) when the plant enters an alert mood. */
void buzzer_beep_alert(void);

#endif