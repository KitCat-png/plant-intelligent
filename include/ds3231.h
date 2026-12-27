/**
 * @file ds3231.h
 * @brief Bare-metal I2C driver interface for the DS3231 battery-backed Real-Time Clock (RTC).
 */

#ifndef DS3231_H
#define DS3231_H

#include <stdint.h>

/** Calendar date and 24-hour time decoded from DS3231 BCD registers into plain decimal values. */
typedef struct {
    uint8_t sec, min, hour;   // Seconds (0-59), minutes (0-59), 24-hour clock (0-23)
    uint8_t day, month, year; // Day (1-31), month (1-12), 2-digit year (00-99)
} rtc_time_t;

/** Probe the I2C bus for the DS3231 at DS3231_ADDR (0x68). Returns 1 if detected. */
uint8_t ds3231_init(void);

/** Program the DS3231 clock registers with decimal time and date values (converted to BCD internally). */
void    ds3231_set_time(uint8_t sec, uint8_t min, uint8_t hour,
                        uint8_t day, uint8_t month, uint8_t year);

/** Burst-read the DS3231 timekeeping registers and populate *t. Returns 1 on success, 0 on I2C error. */
uint8_t ds3231_read_time(rtc_time_t *t);

#endif