/**
 * @file bh1750.c
 * @brief Bare-metal I2C driver for the BH1750FVI digital ambient light sensor.
 *
 * Used to measure illuminance (lux) so the Tamagotchi enters sleep mode (MOOD_NOITE)
 * when ambient light falls below LUX_NOITE.
 */

#include "bh1750.h"
#include "config.h"
#include "i2c.h"
#include <util/delay.h>

// Cached 8-bit I2C write address populated by bh1750_init() (0 = sensor not detected)
static uint8_t bh_addr = 0;

/**
 * Send a single-byte opcode to the BH1750 over I2C (START -> SLA+W -> cmd -> STOP).
 */
static void bh1750_cmd(uint8_t cmd) {
    i2c_start();
    i2c_write(bh_addr);
    i2c_write(cmd);
    i2c_stop();
}

/**
 * Auto-detect the BH1750 on the I2C bus and configure continuous high-resolution sampling.
 *
 * Address selection depends on the hardware ADDR pin:
 *   0x23 -> ADDR tied LOW (GND) — default on this circuit
 *   0x5C -> ADDR tied HIGH (VCC)
 *
 * @return  1 if the sensor was found and initialized, 0 otherwise.
 */
uint8_t bh1750_init(void) {
    if (i2c_probe(0x23))      bh_addr = (0x23 << 1);
    else if (i2c_probe(0x5C)) bh_addr = (0x5C << 1);
    else return 0;

    bh1750_cmd(0x01); // Opcode 0x01: Power On (wake from power-down state)
    _delay_ms(10);
    bh1750_cmd(0x10); // Opcode 0x10: Continuously H-Resolution Mode (1 lx accuracy, 120 ms typ / 180 ms max)
    _delay_ms(180);   // Wait for the first integration cycle to finish before reading
    return 1;
}

/**
 * Read the current ambient light level from the BH1750 and convert it to lux.
 *
 * Per the BH1750 datasheet, lux = raw_16bit / 1.2.
 * We compute (raw * 10) / 12 in 32-bit integer arithmetic to avoid floating-point
 * library overhead on the 8-bit AVR and prevent 16-bit multiplication overflow.
 *
 * @param lux  Output pointer receiving illuminance in lux.
 * @return     1 on a valid I2C read, 0 if uninitialized or NACKed.
 */
uint8_t bh1750_read_lux(uint16_t *lux) {
    if (!bh_addr) return 0;
    i2c_start();
    if (!i2c_write(bh_addr | 1)) { // Send SLA+R (read bit = 1)
        i2c_stop();
        return 0;
    }
    uint8_t msb = i2c_read_ack();  // Big-endian high byte (ACK for next byte)
    uint8_t lsb = i2c_read_nack(); // Big-endian low byte (NACK to end transfer)
    i2c_stop();

    uint16_t raw = ((uint16_t)msb << 8) | lsb;
    *lux = (uint16_t)(((uint32_t)raw * 10UL) / 12UL); // Equivalent to raw / 1.2
    return 1;
}