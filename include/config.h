/**
 * @file config.h
 * @brief Central hardware configuration, calibration constants, mood thresholds,
 *        and Wi-Fi/backend parameters for the Plant Intelligent ATmega328P firmware.
 */

#ifndef CONFIG_H
#define CONFIG_H

// CPU clock frequency (16 MHz external crystal), required by <util/delay.h> and Timer2 math
#ifndef F_CPU
#define F_CPU 16000000UL
#endif

// Fixed 8-bit I2C write addresses (7-bit address left-shifted by 1; bit 0 = R/W = 0 for write).
// Note: BME280 (0x76/0x77) and BH1750 (0x23/0x5C) are auto-detected at runtime via i2c_probe().
#define OLED_ADDR       (0x3C << 1)   // SSD1306 128x64 OLED display
#define DS3231_ADDR     (0x68 << 1)   // DS3231 battery-backed Real-Time Clock

// Display mode switch: 1 = calibration/debug screen (raw ADC, lux, pressure), 0 = minimalist Tamagotchi UI
#define DEBUG_SCREEN    0

// Compile-time RTC clock sync: keep at 0 during normal operation so resets do not overwrite DS3231 time
#define ACERTAR_HORA    0
#define DIA_INICIAL     21            // Initial day (1-31) used only when ACERTAR_HORA == 1
#define MES_INICIAL     11            // Initial month (1-12)
#define ANO_INICIAL     26            // Initial 2-digit year (e.g., 26 = 2026)

// Two-point empirical calibration for Capacitive Soil Moisture Sensor v1.2 on PC0 (ADC0).
// Capacitive probes have an inverted output: higher ADC value in dry air, lower value in water.
#define SOIL_DRY        786           // 10-bit ADC reading in open air (mapped to 0% moisture)
#define SOIL_WET        413           // 10-bit ADC reading submerged to the white line (mapped to 100%)

// Sensor thresholds driving the Tamagotchi mood state machine (evaluated in priority order in main.c)
#define LUX_NOITE       20            // < 20 lx  -> Night / Sleep mode
#define SOIL_SEDE       30            // <= 30%   -> Thirsty alert
#define SOIL_ENCHARCADO 85            // >= 85%   -> Overwatered alert
#define TEMP_CALOR      27            // >= 27 C  -> Too hot alert
#define TEMP_FRIO       17            // <= 17 C  -> Too cold alert

// Piezo buzzer connected to ATmega328P Pin 17 (PB3 / OC2A)
#define BUZZER_PASSIVE  1             // 1 = passive buzzer (Timer2 CTC melodies), 0 = active buzzer (DC on/off)

// Wi-Fi (ESP-01S) and Flask backend telemetry configuration
#define WIFI_SSID           "wifi_name"
#define WIFI_PASS           "wifi_password"
#define SERVER_IP           "ip_addresa"  // Update to match the host PC IP on the current network
#define SERVER_PORT         5001           // Flask backend TCP port
#define SEND_INTERVAL_LOOPS 37             // Main-loop iterations between HTTP uploads (~15 s at 400 ms/loop; 150 ~ 1 min)

#endif