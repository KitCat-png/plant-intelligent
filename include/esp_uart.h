/**
 * @file esp_uart.h
 * @brief Cycle-accurate software (bit-banged) 9600-baud 8N1 UART driver for the ESP-01S module.
 *        Uses PD3 (RX, Pin 5) and PD4 (TX, Pin 6) so the ATmega328P hardware UART stays free for USB flashing.
 */

#ifndef ESP_UART_H
#define ESP_UART_H

#include <stdint.h>

/** Configure PD3 as RX input (pull-up enabled) and PD4 as TX output (idle HIGH). */
void    esp_uart_init(void);

/** Transmit a NUL-terminated ASCII string at 9600 baud (8N1). */
void    esp_uart_send(const char *str);

/** Stream-match incoming bytes until expected arrives (returns 1), or "ERROR"/"FAIL"/timeout occurs (returns 0). */
uint8_t esp_uart_wait(const char *expected, uint16_t timeout_ms);

/** Send an AT command string and wait up to timeout_ms for expected in the response. */
uint8_t esp_uart_cmd(const char *cmd, const char *expected, uint16_t timeout_ms);

#endif