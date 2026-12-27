/**
 * @file bme280.h
 * @brief Bare-metal I2C driver interface for the Bosch BME280 (and BMP280 fallback)
 *        environmental sensor using integer-only fixed-point compensation.
 */

#ifndef BME280_H
#define BME280_H

#include <stdint.h>

/**
 * Compensated environmental measurements returned by bme280_read().
 * Temperature is split into integer and 0.1 C decimal parts to avoid floating-point printf overhead.
 */
typedef struct {
    int16_t  temp_int;   // Whole degrees Celsius (e.g., 23 for 23.4 C)
    int16_t  temp_dec;   // Single tenths digit (0-9, e.g., 4 for 23.4 C)
    uint16_t press_hpa;  // Atmospheric pressure in hectopascals (hPa / mbar)
    uint16_t hum_pct;    // Relative air humidity in whole percent (0-100%)
    uint8_t  has_hum;    // 1 if BME280 (humidity supported), 0 if BMP280 detected
} bme280_data_t;

/** Probe BME280 (0x76/0x77), load factory calibration data, and start normal mode. Returns chip ID (0x60/0x58) or 0. */
uint8_t bme280_init(void);

/** Burst-read raw sensor registers and fill *out with compensated values. Returns 1 on success, 0 if invalid sensor. */
uint8_t bme280_read(bme280_data_t *out);

#endif