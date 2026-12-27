/**
 * @file main.c
 * @brief Top-level firmware entry point and super-loop for Plant Intelligent (ATmega328P-PU).
 *
 * Orchestrates all hardware subsystems without any Arduino framework or external libraries:
 *   - Timer1 hardware 1 Hz heartbeat LED (PB1 / OC1A)
 *   - Timer2 piezo buzzer alerts (PB3 / OC2A)
 *   - Hardware I2C @ 100 kHz: SSD1306 OLED, DS3231 RTC, BME280, BH1750
 *   - 10-bit ADC (16-sample avg): capacitive soil moisture sensor on PC0 (ADC0)
 *   - Software 9600-baud UART: ESP-01S Wi-Fi module posting JSON telemetry to Flask backend
 */

#include "config.h"
#include "i2c.h"
#include "adc.h"
#include "oled.h"
#include "ui.h"
#include "ds3231.h"
#include "bh1750.h"
#include "bme280.h"
#include "esp01.h"
#include "buzzer.h"

#include <avr/io.h>
#include <util/delay.h>
#include <stdio.h>

// Mood string table indexed by mood_t; matches the keys expected by Flask and app.js
static const char *const mood_names[] = {
    "FELIZ",
    "SEDE",
    "ENCHARCADO",
    "CALOR",
    "FRIO",
    "NOITE"
};

/**
 * Configure 16-bit Timer/Counter1 to blink a 1.000 Hz status LED completely in hardware
 * on Pin 15 (PB1 / OC1A) with zero CPU overhead and no interrupt service routine.
 *
 * Timing calculation (CTC mode with hardware pin toggle on compare match):
 *   f_toggle = F_CPU / (Prescaler * (1 + OCR1A))
 *            = 16,000,000 / (256 * (31249 + 1)) = 2.000 Hz (toggles every 0.500 s)
 *   f_LED    = f_toggle / 2 = 1.000 Hz exact (0.5 s ON, 0.5 s OFF).
 */
static void led_1hz_init(void) {
    DDRB   |= (1 << PB1);                 // Set Pin 15 (PB1 / OC1A) as output
    TCCR1A  = (1 << COM1A0);              // Hardware-toggle OC1A automatically on compare match
    TCCR1B  = (1 << WGM12) | (1 << CS12); // CTC mode (TOP = OCR1A), prescaler = 256
    OCR1A   = 31249;                      // Match every 0.5 s -> exact 1.000 Hz blink
    TCNT1   = 0;
}

/**
 * System initialization and infinite monitoring/UI/telemetry super-loop (~400 ms/cycle).
 */
int main(void) {
    char buf[24];
    char rtc_str[20] = "";
    rtc_time_t agora;
    uint16_t lux = 0;
    uint8_t frame = 0;
    uint16_t send_ticks = SEND_INTERVAL_LOOPS; // Pre-loaded so the very first reading uploads immediately
    mood_t last_mood = MOOD_FELIZ;

    // --- 1. CORE PERIPHERALS INITIALIZATION ---
    led_1hz_init();     // Start 1 Hz hardware heartbeat LED on Timer1
    buzzer_init();      // Configure buzzer pin PB3 (Timer2 OC2A)
    buzzer_beep_boot(); // Audible startup jingle confirming MCU boot
    i2c_init();         // Enable hardware TWI @ 100 kHz
    adc_init();         // Configure 10-bit ADC @ 125 kHz + warm-up conversion
    oled_init();        // Initialize SSD1306 display panel
    oled_clear();
    oled_draw_divider(1);

    // --- 2. WI-FI STARTUP (ESP-01S) ---
    // Display connection progress on OLED; if Wi-Fi fails, firmware continues offline seamlessly
    oled_set_cursor(0, 2);
    oled_print("WIFI...");
    uint8_t wifi_ok = esp01_init();
    oled_set_cursor(0, 3);
    oled_print(wifi_ok ? "WIFI: ON" : "WIFI: ERRO");
    _delay_ms(2000);
    oled_clear();
    oled_draw_divider(1);

    // --- 3. I2C SENSORS AUTO-DETECTION & INIT ---
    uint8_t rtc_ok = ds3231_init();
    bme280_init();
    uint8_t bh_ok  = bh1750_init();

#if ACERTAR_HORA
    // Optional one-time RTC programming using the compiler's __TIME__ ("HH:MM:SS") macro
    if (rtc_ok) {
        uint8_t h = (uint8_t)((__TIME__[0] - '0') * 10 + (__TIME__[1] - '0'));
        uint8_t m = (uint8_t)((__TIME__[3] - '0') * 10 + (__TIME__[4] - '0'));
        uint8_t s = (uint8_t)((__TIME__[6] - '0') * 10 + (__TIME__[7] - '0'));
        ds3231_set_time(s, m, h, DIA_INICIAL, MES_INICIAL, ANO_INICIAL);
    }
#endif

#if !DEBUG_SCREEN
    // Draw the static 8x8 sensor icons once so the main loop only refreshes numeric text & sprite
    ui_init_icons();
#endif

    // --- 4. MAIN SUPER-LOOP (~2.5 FPS animation, ~15 s Wi-Fi telemetry) ---
    while (1) {
        // --- A. TOP BAR (Page 0, yellow OLED strip): Real-Time Clock ---
        oled_set_cursor(13, 0);
        if (rtc_ok && ds3231_read_time(&agora)) {
            snprintf(rtc_str, sizeof(rtc_str), "%02u/%02u/%02u %02u:%02u:%02u",
                     agora.day, agora.month, agora.year,
                     agora.hour, agora.min, agora.sec);
            oled_print(rtc_str);
        } else {
            rtc_str[0] = '\0';
            oled_print("DS3231 ERRO      ");
        }

        // --- B. SENSOR ACQUISITION ---
        bme280_data_t bme = { .temp_int = 22 }; // Safe default temperature if BME280 fails
        uint8_t bme_valid = bme280_read(&bme);
        uint8_t bh_valid  = (bh_ok && bh1750_read_lux(&lux));

        uint16_t soil_raw = adc_read_avg(0);        // 16-sample averaged ADC0 reading
        uint8_t  soil_pct = soil_raw_to_pct(soil_raw);

        // --- C. TAMAGOTCHI MOOD STATE MACHINE (strict priority order) ---
        // Priority: Night > Thirsty > Overwatered > Hot > Cold > Happy.
        // Night takes top priority so the plant rests quietly in the dark.
        mood_t mood = MOOD_FELIZ;
        if (bh_valid && lux < LUX_NOITE) {
            mood = MOOD_NOITE;
        } else if (soil_pct <= SOIL_SEDE) {
            mood = MOOD_SEDE;
        } else if (soil_pct >= SOIL_ENCHARCADO) {
            mood = MOOD_ENCHARCADO;
        } else if (bme_valid && bme.temp_int >= TEMP_CALOR) {
            mood = MOOD_CALOR;
        } else if (bme_valid && bme.temp_int <= TEMP_FRIO) {
            mood = MOOD_FRIO;
        }

        // Edge-triggered audio alert: beep once when transitioning into a new stress state
        // (avoids annoying repeated beeping on every 400 ms loop iteration)
        if (mood != last_mood) {
            if (mood != MOOD_FELIZ && mood != MOOD_NOITE) {
                buzzer_beep_alert();
            }
            last_mood = mood;
        }

        // --- D. OLED RENDERING (Debug calibration view vs. Minimalist Tamagotchi UI) ---
#if DEBUG_SCREEN
        oled_set_cursor(0, 2);
        if (bme_valid) {
            snprintf(buf, sizeof(buf), "T:%d.%d*C H:%u%%", bme.temp_int, bme.temp_dec, bme.hum_pct);
        } else {
            snprintf(buf, sizeof(buf), "BME ERRO");
        }
        oled_print_padded(buf, 21);

        oled_set_cursor(0, 3);
        if (bme_valid && bh_valid) {
            snprintf(buf, sizeof(buf), "P:%uhPa L:%ulx", bme.press_hpa, lux);
        } else if (bh_valid) {
            snprintf(buf, sizeof(buf), "P:-- L:%ulx", lux);
        } else {
            snprintf(buf, sizeof(buf), "P:%uhPa L:ERRO", bme.press_hpa);
        }
        oled_print_padded(buf, 21);

        oled_set_cursor(0, 4);
        snprintf(buf, sizeof(buf), "SOLO RAW: %u", soil_raw);
        oled_print_padded(buf, 21);

        oled_set_cursor(0, 6);
        snprintf(buf, sizeof(buf), "SOLO PCT: %u%%", soil_pct);
        oled_print_padded(buf, 21);

        oled_set_cursor(0, 7);
        oled_print_padded("DEBUG MODE", 21);
#else
        // Temperature on Page 2 (padded to 9 chars to overwrite previous digits cleanly)
        oled_set_cursor(14, 2);
        if (bme_valid) {
            snprintf(buf, sizeof(buf), "%d.%d*C", bme.temp_int, bme.temp_dec);
            oled_print_padded(buf, 9);
        } else {
            oled_print_padded("ERR", 9);
        }

        // Air humidity on Page 4 (requires BME280; BMP280 displays "--")
        oled_set_cursor(14, 4);
        if (bme_valid && bme.has_hum) {
            snprintf(buf, sizeof(buf), "%u%%", bme.hum_pct);
            oled_print_padded(buf, 9);
        } else {
            oled_print_padded("--", 9);
        }

        // Soil moisture on Page 6 (Page 5 intentionally left empty due to dead-pixel zone)
        oled_set_cursor(14, 6);
        snprintf(buf, sizeof(buf), "%u%%", soil_pct);
        oled_print_padded(buf, 9);

        // Render 48x48 animated Tamagotchi companion on the right side (cols 76..123, pages 2..7)
        ui_draw_face48(76, 2, mood, frame);
#endif

        // --- E. PERIODIC WI-FI TELEMETRY UPLOAD ---
        if (wifi_ok && ++send_ticks >= SEND_INTERVAL_LOOPS) {
            send_ticks = 0;
            esp01_send_reading(rtc_str,
                               bme_valid ? bme.temp_int : 0,
                               bme_valid ? bme.temp_dec : 0,
                               bme_valid ? bme.hum_pct : 0,
                               bme_valid ? bme.press_hpa : 0,
                               bh_valid ? lux : 0,
                               soil_pct, soil_raw, mood_names[mood]);
        }

        // Advance cyclic 0..7 animation frame counter and pace loop at ~400 ms
        frame = (frame + 1) & 0x07;
        _delay_ms(400);
    }

    return 0;
}