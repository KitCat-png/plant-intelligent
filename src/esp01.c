/**
 * @file esp01.c
 * @brief ESP-01S Wi-Fi AT-command client that connects to the local network and
 *        publishes plant telemetry to the Flask backend via raw HTTP/1.1 POST.
 *
 * Uses only fixed-size stack buffers (no dynamic malloc) to guarantee deterministic
 * RAM usage on the ATmega328P's 2 KB SRAM.
 */

#include "esp01.h"
#include "esp_uart.h"
#include "config.h"
#include <util/delay.h>
#include <stdio.h>
#include <string.h>

/**
 * Initialize the software UART, configure the ESP-01S AT firmware, and join Wi-Fi.
 *
 * AT command sequence:
 *   1. ATE0          -> disable command echo to simplify parsing
 *   2. AT+CWMODE=1   -> Wi-Fi Station (client) mode
 *   3. AT+CIPMUX=0   -> single TCP connection mode
 *   4. AT+CWJAP=...  -> connect to WIFI_SSID / WIFI_PASS (up to 10 s timeout)
 *
 * @return  1 if Wi-Fi association succeeded ("OK"), 0 otherwise.
 */
uint8_t esp01_init(void) {
    char cmd[96];

    esp_uart_init();
    _delay_ms(1000); // Wait for ESP-01S power-up boot messages to finish

    esp_uart_cmd("ATE0\r\n", "OK", 1000);
    esp_uart_cmd("AT+CWMODE=1\r\n", "OK", 1000);
    esp_uart_cmd("AT+CIPMUX=0\r\n", "OK", 1000);

    snprintf(cmd, sizeof(cmd), "AT+CWJAP=\"%s\",\"%s\"\r\n", WIFI_SSID, WIFI_PASS);
    return esp_uart_cmd(cmd, "OK", 10000);
}

/**
 * Serialize all current sensor readings into JSON and send them via HTTP/1.1 POST
 * to `http://<SERVER_IP>:<SERVER_PORT>/api/readings`.
 *
 * Protocol flow over AT commands:
 *   1. Build JSON body and HTTP header (computing exact Content-Length).
 *   2. Open TCP socket with AT+CIPSTART.
 *   3. Request transmit window of `total_len` bytes with AT+CIPSEND and wait for '>'.
 *   4. Stream header + JSON body, then wait for "SEND OK".
 *   5. Close socket cleanly on any error so future uploads are not blocked.
 *
 * @return  1 if the ESP-01S confirmed "SEND OK", 0 on connection or send failure.
 */
uint8_t esp01_send_reading(const char *rtc_str,
                           int16_t temp_int, int16_t temp_dec,
                           uint16_t air_hum, uint16_t pressure,
                           uint16_t lux, uint8_t soil_pct,
                           uint16_t soil_raw, const char *mood_str) {
    char json[144];
    char hdr[144];
    char cmd[64];

    // 1. Format JSON payload using integer fields (matches Flask /api/readings schema)
    snprintf(json, sizeof(json),
             "{\"rtc\":\"%s\",\"temp\":%d.%d,\"air_hum\":%u,"
             "\"pressure\":%u,\"lux\":%u,\"soil_pct\":%u,"
             "\"soil_raw\":%u,\"mood\":\"%s\"}",
             rtc_str, temp_int, temp_dec, air_hum,
             pressure, lux, soil_pct, soil_raw, mood_str);

    // 2. Build raw HTTP/1.1 POST request header with exact body byte length
    uint16_t json_len = (uint16_t)strlen(json);
    snprintf(hdr, sizeof(hdr),
             "POST /api/readings HTTP/1.1\r\n"
             "Host: %s:%u\r\n"
             "Content-Type: application/json\r\n"
             "Content-Length: %u\r\n"
             "Connection: close\r\n\r\n",
             SERVER_IP, (unsigned int)SERVER_PORT, (unsigned int)json_len);

    uint16_t total_len = (uint16_t)strlen(hdr) + json_len;

    // 3. Open TCP connection to the Flask server
    snprintf(cmd, sizeof(cmd), "AT+CIPSTART=\"TCP\",\"%s\",%u\r\n",
             SERVER_IP, (unsigned int)SERVER_PORT);
    if (!esp_uart_cmd(cmd, "OK", 4000)) {
        esp_uart_cmd("AT+CIPCLOSE\r\n", "OK", 500);
        return 0;
    }

    // 4. Tell ESP-01S the exact byte count to expect and wait for the '>' data prompt
    snprintf(cmd, sizeof(cmd), "AT+CIPSEND=%u\r\n", (unsigned int)total_len);
    if (!esp_uart_cmd(cmd, ">", 2000)) {
        esp_uart_cmd("AT+CIPCLOSE\r\n", "OK", 500);
        return 0;
    }

    // 5. Stream the complete HTTP request (header + JSON body) and verify delivery
    _delay_ms(20);
    esp_uart_send(hdr);
    esp_uart_send(json);

    uint8_t ok = esp_uart_wait("SEND OK", 4000);
    _delay_ms(200); // Allow server response / Connection: close teardown to settle
    return ok;
}