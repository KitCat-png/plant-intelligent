/**
 * @file esp01.h
 * @brief High-level ESP-01S Wi-Fi AT-command client for sending JSON telemetry over HTTP POST.
 */

#ifndef ESP01_H
#define ESP01_H

#include <stdint.h>

/** Initialize UART, configure ESP-01S as a single-connection Wi-Fi station, and join WIFI_SSID. Returns 1 on success. */
uint8_t esp01_init(void);

/** Open a TCP connection to SERVER_IP:SERVER_PORT and POST all sensor metrics as JSON to /api/readings. */
uint8_t esp01_send_reading(const char *rtc_str,
                           int16_t temp_int, int16_t temp_dec,
                           uint16_t air_hum, uint16_t pressure,
                           uint16_t lux, uint8_t soil_pct,
                           uint16_t soil_raw, const char *mood_str);

#endif