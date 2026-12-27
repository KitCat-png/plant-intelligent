/**
 * @file ds3231.c
 * @brief Bare-metal I2C driver for the DS3231 battery-backed Real-Time Clock (RTC).
 *
 * The DS3231 stores time and calendar fields in packed BCD (Binary-Coded Decimal),
 * where the upper nibble holds the tens digit and the lower nibble holds the ones digit.
 */

#include "ds3231.h"
#include "config.h"
#include "i2c.h"

/** Convert a plain decimal value (0..99) into packed BCD format (e.g., 45 -> 0x45). */
static uint8_t dec_to_bcd(uint8_t val) {
    return (uint8_t)(((val / 10) << 4) | (val % 10));
}

/** Convert a packed BCD byte back into plain decimal (e.g., 0x45 -> 45). */
static uint8_t bcd_to_dec(uint8_t val) {
    return (uint8_t)(((val >> 4) * 10) + (val & 0x0F));
}

/**
 * Verify that the DS3231 responds on the I2C bus at 7-bit address 0x68.
 *
 * @return  1 if detected, 0 otherwise.
 */
uint8_t ds3231_init(void) {
    return i2c_probe(DS3231_ADDR >> 1);
}

/**
 * Write time and date into the 7 sequential DS3231 timekeeping registers (0x00..0x06).
 * Bit 6 of the hour register (0x02) remains 0, keeping the chip in 24-hour mode.
 *
 * @param sec, min, hour  24-hour clock time in decimal.
 * @param day, month, year  Calendar date (2-digit year) in decimal.
 */
void ds3231_set_time(uint8_t sec, uint8_t min, uint8_t hour,
                     uint8_t day, uint8_t month, uint8_t year) {
    i2c_start();
    i2c_write(DS3231_ADDR);
    i2c_write(0x00);              // Start at register 0x00 (Seconds); chip auto-increments pointer
    i2c_write(dec_to_bcd(sec));   // 0x00: Seconds
    i2c_write(dec_to_bcd(min));   // 0x01: Minutes
    i2c_write(dec_to_bcd(hour));  // 0x02: Hours (bit 6 = 0 -> 24h format)
    i2c_write(1);                 // 0x03: Day-of-week (1..7, unused by UI)
    i2c_write(dec_to_bcd(day));   // 0x04: Day of month
    i2c_write(dec_to_bcd(month)); // 0x05: Month
    i2c_write(dec_to_bcd(year));  // 0x06: Year (00..99)
    i2c_stop();
}

/**
 * Burst-read registers 0x00..0x06 in a single I2C transaction (ensuring atomic snapshot
 * without midnight/second rollover glitches) and decode BCD fields into *t.
 *
 * @param t  Output pointer receiving decoded decimal date and time.
 * @return   1 on success, 0 if the DS3231 failed to ACK.
 */
uint8_t ds3231_read_time(rtc_time_t *t) {
    uint8_t raw[7];
    i2c_start();
    if (!i2c_write(DS3231_ADDR)) { // SLA+W to set register pointer to 0x00
        i2c_stop();
        return 0;
    }
    i2c_write(0x00);
    i2c_start();                   // Repeated START to switch to read mode
    i2c_write(DS3231_ADDR | 1);    // SLA+R
    for (uint8_t i = 0; i < 7; i++) {
        raw[i] = (i < 6) ? i2c_read_ack() : i2c_read_nack();
    }
    i2c_stop();

    // Mask out unused/flag bits (e.g., 12/24h mode bit on hours, century flag on month)
    // and skip raw[3] (day-of-week).
    t->sec   = bcd_to_dec(raw[0] & 0x7F);
    t->min   = bcd_to_dec(raw[1] & 0x7F);
    t->hour  = bcd_to_dec(raw[2] & 0x3F);
    t->day   = bcd_to_dec(raw[4] & 0x3F);
    t->month = bcd_to_dec(raw[5] & 0x1F);
    t->year  = bcd_to_dec(raw[6]);
    return 1;
}