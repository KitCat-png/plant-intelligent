/**
 * @file i2c.c
 * @brief Bare-metal hardware TWI (I2C) master driver for the ATmega328P.
 *
 * Drives the shared 3.3V I2C bus (OLED, BME280, DS3231, BH1750) via PC4 (SDA)
 * and PC5 (SCL) through a 5V <-> 3.3V bidirectional level shifter at 100 kHz.
 */

#include "i2c.h"
#include <avr/io.h>

/**
 * Initialize the ATmega328P Two-Wire Interface (TWI) at 100 kHz Standard-Mode I2C.
 *
 * SCL frequency formula (ATmega328P datasheet):
 *   f_SCL = F_CPU / (16 + 2 * TWBR * Prescaler)
 * With F_CPU = 16 MHz, Prescaler = 1 (TWPS1:0 = 00), and TWBR = 72:
 *   f_SCL = 16,000,000 / (16 + 2 * 72 * 1) = 100,000 Hz (100 kHz).
 */
void i2c_init(void) {
    TWSR = 0x00;        // Prescaler bits TWPS1:0 = 00 -> prescaler = 1
    TWBR = 72;          // Bit rate register for exact 100 kHz SCL at 16 MHz F_CPU
    TWCR = (1 << TWEN); // Enable the TWI hardware peripheral
}

/**
 * Transmit an I2C START (or Repeated START) condition on the bus.
 * Writing 1 to TWINT clears the interrupt flag and launches the hardware operation;
 * we then poll TWINT until the hardware sets it back to 1 upon completion.
 */
void i2c_start(void) {
    TWCR = (1 << TWINT) | (1 << TWSTA) | (1 << TWEN);
    while (!(TWCR & (1 << TWINT)));
}

/**
 * Transmit an I2C STOP condition to release the bus.
 * Unlike START/data transfers, hardware does not set TWINT after STOP;
 * instead, TWSTO clears automatically once the STOP condition finishes.
 */
void i2c_stop(void) {
    TWCR = (1 << TWINT) | (1 << TWSTO) | (1 << TWEN);
    while (TWCR & (1 << TWSTO));
}

/**
 * Transmit a single byte (8-bit SLA+W, SLA+R, or data payload) over I2C.
 *
 * @param data  Byte to clock out on SDA.
 * @return      1 if the slave acknowledged (ACK), 0 on NACK or bus error.
 *
 * TWI status codes checked (upper 5 bits of TWSR, masked with 0xF8):
 *   0x18 -> SLA+W transmitted, ACK received
 *   0x28 -> Data byte transmitted, ACK received
 *   0x40 -> SLA+R transmitted, ACK received
 */
uint8_t i2c_write(uint8_t data) {
    TWDR = data;
    TWCR = (1 << TWINT) | (1 << TWEN);
    while (!(TWCR & (1 << TWINT)));
    uint8_t status = TWSR & 0xF8;
    return (status == 0x18 || status == 0x28 || status == 0x40);
}

/**
 * Receive one byte from the addressed slave and reply with ACK (TWEA = 1),
 * signaling that the master expects additional bytes in a burst read.
 */
uint8_t i2c_read_ack(void) {
    TWCR = (1 << TWINT) | (1 << TWEN) | (1 << TWEA);
    while (!(TWCR & (1 << TWINT)));
    return TWDR;
}

/**
 * Receive the final byte from the addressed slave and reply with NACK (TWEA = 0),
 * telling the slave to release SDA so the master can issue a STOP condition.
 */
uint8_t i2c_read_nack(void) {
    TWCR = (1 << TWINT) | (1 << TWEN);
    while (!(TWCR & (1 << TWINT)));
    return TWDR;
}

/**
 * Probe the I2C bus to check whether a device responds at the given 7-bit address.
 * Used at boot to detect sensor presence and resolve alternate addresses (e.g., 0x76 vs 0x77).
 *
 * @param addr7  7-bit I2C device address (unshifted).
 * @return       1 if a device returned ACK, 0 if no response.
 */
uint8_t i2c_probe(uint8_t addr7) {
    i2c_start();
    uint8_t ok = i2c_write((uint8_t)(addr7 << 1)); // Send SLA+W (write bit = 0)
    i2c_stop();
    return ok;
}