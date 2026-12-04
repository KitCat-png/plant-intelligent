#ifndef ESP_UART_H
#define ESP_UART_H

#include <stdint.h>

void    esp_uart_init(void);
void    esp_uart_send(const char *str);
uint8_t esp_uart_wait(const char *expected, uint16_t timeout_ms);
uint8_t esp_uart_cmd(const char *cmd, const char *expected, uint16_t timeout_ms);

#endif