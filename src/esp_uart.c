#include "esp_uart.h"
#include "config.h"
#include <avr/io.h>
#include <avr/interrupt.h>
#include <string.h>

#define ESP_RX_BIT PD3  // Pino 5 (recebe de HV3 <- ESP TXD)
#define ESP_TX_BIT PD4  // Pino 6 (envia para HV4 -> ESP RXD)

void esp_uart_init(void) {
    DDRD  &= (uint8_t)~(1 << ESP_RX_BIT);
    PORTD |= (1 << ESP_RX_BIT);
    DDRD  |= (1 << ESP_TX_BIT);
    PORTD |= (1 << ESP_TX_BIT);
}

static void tx_byte_9600(uint8_t b) {
    uint8_t sreg = SREG;
    cli();
    PORTD &= (uint8_t)~(1 << ESP_TX_BIT);
    __builtin_avr_delay_cycles(1660);
    for (uint8_t i = 0; i < 8; i++) {
        if (b & 1) PORTD |=  (1 << ESP_TX_BIT);
        else       PORTD &= (uint8_t)~(1 << ESP_TX_BIT);
        b >>= 1;
        __builtin_avr_delay_cycles(1656);
    }
    PORTD |= (1 << ESP_TX_BIT);
    __builtin_avr_delay_cycles(1666);
    SREG = sreg;
}

static uint8_t rx_byte_9600(uint8_t *out, uint16_t timeout_ms) {
    for (uint16_t ms = 0; ms < timeout_ms; ms++) {
        for (uint8_t u = 0; u < 250; u++) {
            if (!(PIND & (1 << ESP_RX_BIT))) goto start_bit;
            __builtin_avr_delay_cycles(56);
        }
    }
    return 0;

start_bit:;
    uint8_t sreg = SREG;
    cli();
    __builtin_avr_delay_cycles(2460);
    uint8_t val = 0;
    for (uint8_t i = 0; i < 8; i++) {
        val >>= 1;
        if (PIND & (1 << ESP_RX_BIT)) val |= 0x80;
        __builtin_avr_delay_cycles(1658);
    }
    SREG = sreg;
    *out = val;
    return 1;
}

void esp_uart_send(const char *str) {
    while (*str) tx_byte_9600((uint8_t)*str++);
}

uint8_t esp_uart_wait(const char *expected, uint16_t timeout_ms) {
    static const char err1[] = "ERROR";
    static const char err2[] = "FAIL";
    uint8_t exp_len = (uint8_t)strlen(expected);
    uint8_t m_exp = 0, m_e1 = 0, m_e2 = 0;
    uint8_t b = 0;

    while (rx_byte_9600(&b, timeout_ms)) {
        if (b == (uint8_t)expected[m_exp]) {
            if (++m_exp == exp_len) return 1;
        } else {
            m_exp = (b == (uint8_t)expected[0]) ? 1 : 0;
        }

        if (b == (uint8_t)err1[m_e1]) {
            if (++m_e1 == 5) return 0;
        } else {
            m_e1 = (b == (uint8_t)err1[0]) ? 1 : 0;
        }

        if (b == (uint8_t)err2[m_e2]) {
            if (++m_e2 == 4) return 0;
        } else {
            m_e2 = (b == (uint8_t)err2[0]) ? 1 : 0;
        }
    }
    return 0;
}

uint8_t esp_uart_cmd(const char *cmd, const char *expected, uint16_t timeout_ms) {
    esp_uart_send(cmd);
    return esp_uart_wait(expected, timeout_ms);
}