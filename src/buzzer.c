#include "buzzer.h"
#include "config.h"
#include <avr/io.h>
#include <util/delay.h>
#include <stdint.h>

#define BUZZER_BIT PB3  // Pino 17 (OC2A)

static void delay_ms_var(uint16_t ms) {
    while (ms--) {
        _delay_ms(1);
    }
}

void buzzer_init(void) {
    DDRB  |= (1 << BUZZER_BIT);
    PORTB &= (uint8_t)~(1 << BUZZER_BIT);
}

static void buzzer_play(uint16_t freq_hz, uint16_t duration_ms) {
#if BUZZER_PASSIVE
    if (freq_hz >= 500) {
        uint32_t ocr = (F_CPU / (128UL * freq_hz)) - 1;
        if (ocr > 255) ocr = 255;
        OCR2A  = (uint8_t)ocr;
        TCNT2  = 0;
        TCCR2A = (1 << COM2A0) | (1 << WGM21); // CTC + toggle hardware em OC2A
        TCCR2B = (1 << CS22);                  // Prescaler 64
    }
    delay_ms_var(duration_ms);
    TCCR2A = 0;
    TCCR2B = 0;
    PORTB &= (uint8_t)~(1 << BUZZER_BIT);
#else
    (void)freq_hz;
    PORTB |= (1 << BUZZER_BIT);
    delay_ms_var(duration_ms);
    PORTB &= (uint8_t)~(1 << BUZZER_BIT);
#endif
}

void buzzer_beep_boot(void) {
    // Jingle curto de arranque (C6 -> E6 -> G6)
    buzzer_play(1047, 70);
    _delay_ms(25);
    buzzer_play(1319, 70);
    _delay_ms(25);
    buzzer_play(1568, 110);
}

void buzzer_beep_alert(void) {
    // Dois tons descendentes quando a planta entra em alerta
    buzzer_play(880, 120);
    _delay_ms(60);
    buzzer_play(660, 180);
}