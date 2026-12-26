/*
 * OpenScope 2C53T - factory scope zero calibration
 *
 * The stock saved-settings page contains per-channel, per-bank, per-range
 * DAC endpoint pairs. This module turns the actual offset-DAC code into the
 * raw ADC zero used by the graph and trigger readout. It does not contain a
 * second copy of the factory numbers.
 */
#ifndef SCOPE_FACTORY_CAL_H
#define SCOPE_FACTORY_CAL_H

#include <stdbool.h>
#include <stdint.h>

#define SCOPE_FACTORY_CAL_PAGE_LEN 0x130u

/* NULL in emulator builds; the MCU saved-config page on hardware. */
const uint8_t *scope_factory_cal_page(void);

/*
 * channel is 1 or 2. channels_on uses bit 0 for CH1 and bit 1 for CH2.
 * timebase_idx and channels_on select the same calibration bank as stock.
 * dac_code is the actual offset-DAC register value, not a UI estimate.
 * On success, zero_q4 is in the raw trigger Q4 coordinate.
 */
bool scope_factory_cal_zero_q4(const uint8_t *page, uint8_t channel,
                               uint8_t timebase_idx, uint8_t channels_on,
                               uint8_t range_idx, uint16_t dac_code,
                               float *zero_q4);

#endif /* SCOPE_FACTORY_CAL_H */
