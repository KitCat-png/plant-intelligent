/**
 * @file adc.c
 * @brief Bare-metal 10-bit ADC driver and capacitive soil moisture linearization.
 *
 * Samples the Capacitive Soil Moisture Sensor v1.2 connected to PC0 (ADC0, Pin 23)
 * with 16-sample oversampling/averaging to suppress analog supply noise.
 */

#include "adc.h"
#include "config.h"
#include <avr/io.h>

/**
 * Initialize the ATmega328P 10-bit successive-approximation ADC.
 *
 * Key register settings:
 *  - ADMUX  = REFS0: uses AVCC (5V) as voltage reference with 100 nF decoupling cap on AREF.
 *  - ADCSRA = ADEN | ADPS2:0: enables ADC with prescaler 128 -> 16 MHz / 128 = 125 kHz,
 *    inside the datasheet's 50-200 kHz window required for full 10-bit resolution.
 *  - DIDR0  = ADC0D: disables digital input buffer on PC0 to reduce noise and leakage current.
 */
void adc_init(void) {
    ADMUX  = (1 << REFS0);
    ADCSRA = (1 << ADEN) | (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0);
    DIDR0 |= (1 << ADC0D);

    // Perform and discard one dummy conversion: the very first conversion after enabling
    // the ADC takes 25 ADC clock cycles to initialize the analog circuitry (subsequent = 13).
    ADCSRA |= (1 << ADSC);
    while (ADCSRA & (1 << ADSC));
}

/**
 * Read an analog channel 16 consecutive times and return the arithmetic mean.
 * Averaging 16 readings reduces random noise by sqrt(16) = 4x while staying safe
 * inside uint16_t (max sum = 16 * 1023 = 16,368 < 65,535).
 *
 * @param channel  ADC multiplexer channel index (0-15; 0 = PC0 / ADC0).
 * @return         Averaged 10-bit ADC value in the range 0..1023.
 */
uint16_t adc_read_avg(uint8_t channel) {
    // Keep upper 4 bits of ADMUX (reference selection) and update MUX3:0 channel bits
    ADMUX = (ADMUX & 0xF0) | (channel & 0x0F);

    uint16_t sum = 0;
    for (uint8_t i = 0; i < 16; i++) {
        ADCSRA |= (1 << ADSC);        // Start single conversion
        while (ADCSRA & (1 << ADSC)); // Wait until hardware clears ADSC on completion
        sum += ADC;                   // Read 10-bit result (ADCL then ADCH atomically)
    }
    return (sum >> 4);                // Divide by 16 via fast bit shift
}

/**
 * Linearly map a raw 10-bit capacitive soil reading into a 0..100% moisture percentage.
 *
 * Capacitive probes produce an inverted voltage curve:
 *   raw >= SOIL_DRY (dry air, higher voltage) -> 0%
 *   raw <= SOIL_WET (submerged, lower voltage) -> 100%
 * Intermediate values are scaled using 32-bit unsigned math to prevent 16-bit overflow.
 *
 * @param raw  Averaged 10-bit ADC reading from adc_read_avg(0).
 * @return     Clamped moisture percentage (0..100).
 */
uint8_t soil_raw_to_pct(uint16_t raw) {
    if (SOIL_DRY <= SOIL_WET) return 0; // Safety guard against invalid calibration bounds
    if (raw >= SOIL_DRY) return 0;
    if (raw <= SOIL_WET) return 100;
    return (uint8_t)(((uint32_t)(SOIL_DRY - raw) * 100UL) / (uint32_t)(SOIL_DRY - SOIL_WET));
}