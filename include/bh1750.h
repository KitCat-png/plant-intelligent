/**
 * @file bh1750.h
 * @brief I2C driver interface for the BH1750FVI digital ambient light sensor (lux).
 */

#ifndef BH1750_H
#define BH1750_H

#include <stdint.h>

/** Auto-detect the BH1750 (0x23 or 0x5C) and start continuous 1-lx high-resolution mode. Returns 1 on success. */
uint8_t bh1750_init(void);

/** Read the latest illuminance value in lux into *lux. Returns 1 on success, 0 on I2C/init error. */
uint8_t bh1750_read_lux(uint16_t *lux);

#endif