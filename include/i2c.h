/**
 * @file i2c.h
 * @brief Bare-metal hardware TWI (I2C) master driver interface for ATmega328P.
 *        Uses PC4 (SDA, Pin 27) and PC5 (SCL, Pin 28) at 100 kHz through a 5V <-> 3.3V level shifter.
 */

#ifndef I2C_H
#define I2C_H

#include <stdint.h>

/** Initialize the ATmega328P TWI hardware peripheral for 100 kHz Standard-Mode I2C. */
void    i2c_init(void);

/** Transmit an I2C START (or Repeated START) condition and wait for completion. */
void    i2c_start(void);

/** Transmit an I2C STOP condition to release the bus. */
void    i2c_stop(void);

/** Write one byte (address or data) onto the bus; returns 1 if ACK was received, 0 otherwise. */
uint8_t i2c_write(uint8_t data);

/** Read one byte from the bus and reply with ACK (requesting further bytes). */
uint8_t i2c_read_ack(void);

/** Read the final byte from the bus and reply with NACK (signaling end of read). */
uint8_t i2c_read_nack(void);

/** Check whether an I2C slave responds with ACK at the given 7-bit address (returns 1 if found). */
uint8_t i2c_probe(uint8_t addr7);

#endif