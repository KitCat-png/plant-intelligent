/**
 * @file esp_uart.c
 * @brief Cycle-accurate software (bit-banged) 9600-baud 8N1 UART for the ESP-01S Wi-Fi module.
 *
 * Design rationale (key talking point):
 *   The ATmega328P has only one hardware USART (PD0/PD1), which is reserved for the USB-TTL
 *   programmer so firmware can be flashed without disconnecting the ESP-01S. Instead, this
 *   driver bit-bangs 9600-baud 8N1 serial on PD3 (RX) and PD4 (TX) through a 5V <-> 3.3V
 *   level shifter using compiler-exact __builtin_avr_delay_cycles().
 *
 * Bit timing math at F_CPU = 16 MHz, 9600 baud:
 *   1 bit period = 16,000,000 / 9,600 = 1666.67 CPU cycles (104.17 us).
 */

#include "esp_uart.h"
#include "config.h"
#include <avr/io.h>
#include <avr/interrupt.h>
#include <string.h>

#define ESP_RX_BIT PD3  // ATmega328P Pin 5 (receives from level-shifter HV3 <- ESP-01S TXD)
#define ESP_TX_BIT PD4  // ATmega328P Pin 6 (transmits to level-shifter HV4 -> ESP-01S RXD)

/**
 * Configure software UART pins to UART idle state:
 *  - PD3 (RX): input with internal pull-up enabled (idle line HIGH).
 *  - PD4 (TX): output driven HIGH (UART mark/idle level).
 */
void esp_uart_init(void) {
    DDRD  &= (uint8_t)~(1 << ESP_RX_BIT);
    PORTD |= (1 << ESP_RX_BIT);
    DDRD  |= (1 << ESP_TX_BIT);
    PORTD |= (1 << ESP_TX_BIT);
}

/**
 * Bit-bang one byte at 9600 baud (8 data bits, no parity, 1 stop bit, LSB-first).
 * Global interrupts are temporarily disabled around the frame so no ISR jitter can
 * skew bit timing; cycle counts subtract instruction/loop overhead from 1667 cycles.
 */
static void tx_byte_9600(uint8_t b) {
    uint8_t sreg = SREG;
    cli();                                 // Protect critical bit timing from interrupts

    // 1. Start bit (LOW for 1 bit period)
    PORTD &= (uint8_t)~(1 << ESP_TX_BIT);
    __builtin_avr_delay_cycles(1660);

    // 2. 8 data bits transmitted LSB-first
    for (uint8_t i = 0; i < 8; i++) {
        if (b & 1) PORTD |=  (1 << ESP_TX_BIT);
        else       PORTD &= (uint8_t)~(1 << ESP_TX_BIT);
        b >>= 1;
        __builtin_avr_delay_cycles(1656);  // 1667 minus ~11 cycles of loop/branch overhead
    }

    // 3. Stop bit (HIGH for 1 bit period)
    PORTD |= (1 << ESP_TX_BIT);
    __builtin_avr_delay_cycles(1666);

    SREG = sreg;                           // Restore prior interrupt enable state
}

/**
 * Wait up to `timeout_ms` for a falling edge (start bit) on PD3 and sample one 9600-baud byte.
 *
 * Sampling strategy:
 *   - Idle polling loop: 250 iterations * ~64 cycles (56 delay + ~8 loop overhead) ~= 16,000 cycles = 1 ms.
 *   - Upon detecting the start bit, waits ~1.5 bit periods (2460 cycles + overhead ~= 2500 cycles)
 *     to land right in the middle of data bit 0, maximizing tolerance to clock drift.
 *   - Samples 8 bits LSB-first every 1 bit period (~1667 cycles).
 *
 * @param out         Destination pointer for the received byte.
 * @param timeout_ms  Maximum milliseconds to wait for the start bit.
 * @return            1 if a byte was received, 0 on timeout.
 */
static uint8_t rx_byte_9600(uint8_t *out, uint16_t timeout_ms) {
    for (uint16_t ms = 0; ms < timeout_ms; ms++) {
        for (uint8_t u = 0; u < 250; u++) {
            if (!(PIND & (1 << ESP_RX_BIT))) goto start_bit; // Falling edge = start bit
            __builtin_avr_delay_cycles(56);
        }
    }
    return 0;

start_bit:;
    uint8_t sreg = SREG;
    cli();                                 // Lock timing during byte reception
    __builtin_avr_delay_cycles(2460);      // 1.5 bit periods -> center of bit 0
    uint8_t val = 0;
    for (uint8_t i = 0; i < 8; i++) {
        val >>= 1;                         // Shift previous bits right (LSB arrives first)
        if (PIND & (1 << ESP_RX_BIT)) val |= 0x80;
        __builtin_avr_delay_cycles(1658);  // Wait 1 bit period to center of next bit
    }
    SREG = sreg;
    *out = val;
    return 1;
}

/** Transmit a NUL-terminated ASCII string over the software UART. */
void esp_uart_send(const char *str) {
    while (*str) tx_byte_9600((uint8_t)*str++);
}

/**
 * Zero-buffer streaming response parser for ESP-01S AT replies.
 *
 * Instead of allocating a large RX ring buffer in the ATmega328P's 2 KB SRAM, this
 * function matches incoming bytes on-the-fly against three target substrings simultaneously:
 *   - `expected` -> success (returns 1 immediately)
 *   - `"ERROR"`  -> AT command failed (aborts early, returns 0)
 *   - `"FAIL"`   -> Wi-Fi/TCP failure (aborts early, returns 0)
 *
 * @param expected    Expected success token (e.g., "OK", ">", "SEND OK").
 * @param timeout_ms  Per-byte inter-character timeout in milliseconds.
 * @return            1 if `expected` was matched, 0 on error token or timeout.
 */
uint8_t esp_uart_wait(const char *expected, uint16_t timeout_ms) {
    static const char err1[] = "ERROR";
    static const char err2[] = "FAIL";
    uint8_t exp_len = (uint8_t)strlen(expected);
    uint8_t m_exp = 0, m_e1 = 0, m_e2 = 0; // Running match cursors for each pattern
    uint8_t b = 0;

    while (rx_byte_9600(&b, timeout_ms)) {
        // Track match against expected success token
        if (b == (uint8_t)expected[m_exp]) {
            if (++m_exp == exp_len) return 1;
        } else {
            m_exp = (b == (uint8_t)expected[0]) ? 1 : 0;
        }

        // Abort early if ESP-01S replies "ERROR"
        if (b == (uint8_t)err1[m_e1]) {
            if (++m_e1 == 5) return 0;
        } else {
            m_e1 = (b == (uint8_t)err1[0]) ? 1 : 0;
        }

        // Abort early if ESP-01S replies "FAIL"
        if (b == (uint8_t)err2[m_e2]) {
            if (++m_e2 == 4) return 0;
        } else {
            m_e2 = (b == (uint8_t)err2[0]) ? 1 : 0;
        }
    }
    return 0;
}

/** Convenience helper: transmit an AT command string and wait for `expected`. */
uint8_t esp_uart_cmd(const char *cmd, const char *expected, uint16_t timeout_ms) {
    esp_uart_send(cmd);
    return esp_uart_wait(expected, timeout_ms);
}