#ifndef ESP01_H
#define ESP01_H

#include <stdint.h>

uint8_t esp01_init(void);
uint8_t esp01_send_reading(const char *rtc_str,
                           int16_t temp_int, int16_t temp_dec,
                           uint16_t air_hum, uint16_t pressure,
                           uint16_t lux, uint8_t soil_pct,
                           uint16_t soil_raw, const char *mood_str);

#endif