/* See scope_factory_cal.h. */
#include "scope_factory_cal.h"

#include <stddef.h>

/* Stock saved-settings layout, reverse-engineered in factory_cal_truth. */
#define CAL_BASE_OFFSET       0x038u
#define CAL_UPPER_OFFSET      0x0B0u
#define CAL_BANK_ENTRIES      10u
#define CAL_RANGE_COUNT       10u
#define CAL_DAC_DIVISOR       200.0f
#define CAL_ADC_MID_SCALE     128.0f
#define CAL_POSITION_MIN      (-100.0f)
#define CAL_POSITION_MAX      100.0f
#define CAL_DAC_MAX           4095u
#define CAL_SENTINEL_OFFSET   0x126u

static uint16_t cal_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t cal_le32(const uint8_t *p)
{
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint16_t cal_channel_endpoint(uint32_t word, uint8_t channel)
{
    return channel == 1u ? (uint16_t)(word & 0xFFFFu)
                         : (uint16_t)(word >> 16);
}

const uint8_t *scope_factory_cal_page(void)
{
#ifdef EMULATOR_BUILD
    return NULL;
#else
    /* MCU flash saved-settings page; read-only, never written here. */
    return (const uint8_t *)0x08006000u;
#endif
}

static bool cal_endpoints(const uint8_t *page, uint8_t channel,
                          uint8_t timebase_idx, uint8_t channels_on,
                          uint8_t range_idx, uint16_t *base, uint16_t *upper)
{
    if (page == NULL || base == NULL || upper == NULL ||
        (channel != 1u && channel != 2u) || range_idx >= CAL_RANGE_COUNT) {
        return false;
    }

    /* Stock accepts the normal and factory-reset signatures. The final
     * calibration entry is also its commit sentinel: blank/zero means the
     * page is not a valid calibration source. */
    if ((page[0] != 0x55u && page[0] != 0xAAu) ||
        cal_le16(page + CAL_SENTINEL_OFFSET) == 0u ||
        cal_le16(page + CAL_SENTINEL_OFFSET) == 0xFFFFu) {
        return false;
    }

    /* FUN_080018A4/FUN_08001A58 bank selection, in stock's own terms. */
    uint8_t bank;
    if (timebase_idx >= 5u) {
        bank = 0u;
    } else if (timebase_idx == 4u || channels_on == 3u) {
        bank = 1u;
    } else {
        bank = 2u;
    }

    const uint32_t i = (uint32_t)bank * CAL_BANK_ENTRIES + range_idx;
    const uint32_t base_word = cal_le32(page + CAL_BASE_OFFSET + 4u * i);
    const uint32_t upper_word = cal_le32(page + CAL_UPPER_OFFSET + 4u * i);
    const uint16_t b = cal_channel_endpoint(base_word, channel);
    const uint16_t u = cal_channel_endpoint(upper_word, channel);
    if (u <= b || u > CAL_DAC_MAX || b > CAL_DAC_MAX) return false;

    *base = b;
    *upper = u;
    return true;
}

bool scope_factory_cal_zero_q4(const uint8_t *page, uint8_t channel,
                               uint8_t timebase_idx, uint8_t channels_on,
                               uint8_t range_idx, uint16_t dac_code,
                               float *zero_q4)
{
    uint16_t base, upper;
    if (zero_q4 == NULL || dac_code > CAL_DAC_MAX ||
        !cal_endpoints(page, channel, timebase_idx, channels_on, range_idx,
                       &base, &upper)) {
        return false;
    }

    /* Invert stock's DAC interpolation to recover vertical position. The
     * position is the signed +/-100 state used by stock, not a new constant. */
    const float position = ((float)dac_code - (float)base) *
                           CAL_DAC_DIVISOR / ((float)upper - (float)base) -
                           CAL_POSITION_MAX;
    if (position < CAL_POSITION_MIN || position > CAL_POSITION_MAX) {
        return false;
    }

    /* Stock draws zero at sample 128 + vertical position. Convert that raw
     * ADC coordinate to the trigger's sixteenths-of-a-code representation. */
    *zero_q4 = (CAL_ADC_MID_SCALE + position) * 16.0f;
    return true;
}

bool scope_factory_cal_centered_dac(const uint8_t *page, uint8_t channel,
                                    uint8_t timebase_idx, uint8_t channels_on,
                                    uint8_t range_idx, uint16_t *dac_code)
{
    uint16_t base, upper;
    if (dac_code == NULL ||
        !cal_endpoints(page, channel, timebase_idx, channels_on, range_idx,
                       &base, &upper)) {
        return false;
    }

    /* Round to the nearest code; position 0 is the endpoint midpoint. */
    *dac_code = (uint16_t)(((uint32_t)base + upper + 1u) / 2u);
    return true;
}
