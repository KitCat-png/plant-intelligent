#include "esp01.h"
#include "esp_uart.h"
#include "config.h"
#include <util/delay.h>
#include <stdio.h>
#include <string.h>

uint8_t esp01_init(void) {
    char cmd[96];

    esp_uart_init();
    _delay_ms(1000);

    esp_uart_cmd("ATE0\r\n", "OK", 1000);
    esp_uart_cmd("AT+CWMODE=1\r\n", "OK", 1000);
    esp_uart_cmd("AT+CIPMUX=0\r\n", "OK", 1000);

    snprintf(cmd, sizeof(cmd), "AT+CWJAP=\"%s\",\"%s\"\r\n", WIFI_SSID, WIFI_PASS);
    return esp_uart_cmd(cmd, "OK", 10000);
}

uint8_t esp01_send_reading(const char *rtc_str,
                           int16_t temp_int, int16_t temp_dec,
                           uint16_t air_hum, uint16_t pressure,
                           uint16_t lux, uint8_t soil_pct,
                           uint16_t soil_raw, const char *mood_str) {
    char json[144];
    char hdr[144];
    char cmd[64];

    snprintf(json, sizeof(json),
             "{\"rtc\":\"%s\",\"temp\":%d.%d,\"air_hum\":%u,"
             "\"pressure\":%u,\"lux\":%u,\"soil_pct\":%u,"
             "\"soil_raw\":%u,\"mood\":\"%s\"}",
             rtc_str, temp_int, temp_dec, air_hum,
             pressure, lux, soil_pct, soil_raw, mood_str);

    uint16_t json_len = (uint16_t)strlen(json);
    snprintf(hdr, sizeof(hdr),
             "POST /api/readings HTTP/1.1\r\n"
             "Host: %s:%u\r\n"
             "Content-Type: application/json\r\n"
             "Content-Length: %u\r\n"
             "Connection: close\r\n\r\n",
             SERVER_IP, (unsigned int)SERVER_PORT, (unsigned int)json_len);

    uint16_t total_len = (uint16_t)strlen(hdr) + json_len;

    snprintf(cmd, sizeof(cmd), "AT+CIPSTART=\"TCP\",\"%s\",%u\r\n",
             SERVER_IP, (unsigned int)SERVER_PORT);
    if (!esp_uart_cmd(cmd, "OK", 4000)) {
        esp_uart_cmd("AT+CIPCLOSE\r\n", "OK", 500);
        return 0;
    }

    snprintf(cmd, sizeof(cmd), "AT+CIPSEND=%u\r\n", (unsigned int)total_len);
    if (!esp_uart_cmd(cmd, ">", 2000)) {
        esp_uart_cmd("AT+CIPCLOSE\r\n", "OK", 500);
        return 0;
    }

    _delay_ms(20);
    esp_uart_send(hdr);
    esp_uart_send(json);

    uint8_t ok = esp_uart_wait("SEND OK", 4000);
    _delay_ms(200);
    return ok;
}