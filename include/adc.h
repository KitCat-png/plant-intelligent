/**
 * @file adc.h
 * @brief Bare-metal 10-bit ADC driver and capacitive soil moisture conversion interface.
 *        Reads the soil moisture probe on PC0 (ADC0, Pin 23).
 */

#ifndef ADC_H
#define ADC_H

#include <stdint.h>

/** Configure the ATmega328P 10-bit ADC (AVCC reference, 125 kHz clock) and run a warm-up read. */
void     adc_init(void);

/** Sample the given ADC channel (0-15) 16 times and return the averaged 10-bit result (0-1023). */
uint16_t adc_read_avg(uint8_t channel);

/** Convert a raw 10-bit capacitive soil reading into a clamped 0-100% moisture percentage. */
uint8_t  soil_raw_to_pct(uint16_t raw);

#endif