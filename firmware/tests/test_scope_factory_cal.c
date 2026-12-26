/* Factory scope-zero decoder tests. Run: make test-scope-factory-cal */
#include "scope_factory_cal.h"
#include "trig_level.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

uint16_t g_scope_plot_bot, g_scope_vis_bot;

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; \
    printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); \
    printf("\n"); } } while (0)

static void put32(uint8_t *page, size_t offset, uint16_t ch1, uint16_t ch2)
{
    const uint32_t word = (uint32_t)ch1 | ((uint32_t)ch2 << 16);
    page[offset]     = (uint8_t)word;
    page[offset + 1] = (uint8_t)(word >> 8);
    page[offset + 2] = (uint8_t)(word >> 16);
    page[offset + 3] = (uint8_t)(word >> 24);
}

static void make_page(uint8_t *page)
{
    memset(page, 0, SCOPE_FACTORY_CAL_PAGE_LEN);
    page[0] = 0x55;
    page[0x126] = 0x01;
    page[0x127] = 0x00;
    for (uint8_t bank = 0; bank < 3; bank++) {
        for (uint8_t range = 0; range < 10; range++) {
            const uint16_t base = (uint16_t)(1000u + bank * 100u + range);
            const uint16_t upper = (uint16_t)(base + 2000u);
            const size_t i = (size_t)bank * 10u + range;
            put32(page, 0x038u + 4u * i, base, (uint16_t)(base + 10u));
            put32(page, 0x0B0u + 4u * i, upper, (uint16_t)(upper + 10u));
        }
    }
}

static void test_live_range4_example(void)
{
    uint8_t page[SCOPE_FACTORY_CAL_PAGE_LEN] = {0};
    page[0] = 0x55;
    page[0x126] = 0x01;
    page[0x127] = 0x00;
    put32(page, 0x038u + 4u * 4u, 1627u, 1643u);
    put32(page, 0x0B0u + 4u * 4u, 3201u, 3206u);

    float zero = 0.0f;
    CHECK(scope_factory_cal_zero_q4(page, 1u, 0x0Eu, 1u, 4u, 2048u, &zero),
          "range-4 factory example must decode");
    const float position = (2048.0f - 1627.0f) * 200.0f /
                           (3201.0f - 1627.0f) - 100.0f;
    const float expected = (128.0f + position) * 16.0f;
    CHECK(fabsf(zero - expected) < 0.001f,
          "zero %f, expected %f", (double)zero, (double)expected);

    char text[32];
    trig_level_format(text, sizeof text, 1280, true, zero, 0.00782f);
    CHECK(strcmp(text, "-12mV") == 0,
          "terminated trigger should be near zero, got '%s'", text);
}

static void test_banks_and_channels(void)
{
    uint8_t page[SCOPE_FACTORY_CAL_PAGE_LEN];
    make_page(page);
    const struct { uint8_t timebase, channels_on, bank; } cases[] = {
        { 5u, 1u, 0u }, { 4u, 1u, 1u }, { 3u, 3u, 1u },
        { 3u, 1u, 2u }, { 0u, 3u, 1u },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        const uint8_t bank = cases[i].bank;
        const uint8_t range = 2u;
        const uint16_t base = (uint16_t)(1000u + bank * 100u + range);
        float zero1 = 0.0f, zero2 = 0.0f;
        uint16_t dac1 = 0, dac2 = 0;
        CHECK(scope_factory_cal_zero_q4(page, 1u, cases[i].timebase,
                                        cases[i].channels_on, range,
                                        (uint16_t)(base + 500u), &zero1),
              "CH1 bank %u must decode", bank);
        CHECK(scope_factory_cal_zero_q4(page, 2u, cases[i].timebase,
                                        cases[i].channels_on, range,
                                        (uint16_t)(base + 510u), &zero2),
              "CH2 bank %u must decode", bank);
        CHECK(fabsf(zero1 - 1248.0f) < 0.001f,
              "CH1 bank %u zero %f, expected 1248", bank, (double)zero1);
        CHECK(fabsf(zero2 - 1248.0f) < 0.001f,
              "CH2 bank %u zero %f, expected 1248", bank, (double)zero2);

        CHECK(scope_factory_cal_centered_dac(page, 1u, cases[i].timebase,
                                             cases[i].channels_on, range, &dac1) &&
              scope_factory_cal_centered_dac(page, 2u, cases[i].timebase,
                                             cases[i].channels_on, range, &dac2),
              "centered DAC must decode for bank %u", bank);
        CHECK(dac1 == base + 1000u && dac2 == base + 1010u,
              "bank %u midpoint mismatch", bank);
        CHECK(scope_factory_cal_zero_q4(page, 1u, cases[i].timebase,
                                        cases[i].channels_on, range, dac1, &zero1) &&
              fabsf(zero1 - 2048.0f) < 0.001f,
              "centered bank %u must decode to position zero", bank);
    }

    uint16_t dac = 0;
    put32(page, 0x038u, 1000u, 1000u);
    put32(page, 0x0B0u, 3001u, 3001u);
    CHECK(scope_factory_cal_centered_dac(page, 1u, 5u, 1u, 0u, &dac) &&
          dac == 2001u, "odd midpoint must round to nearest code");
}

static void test_refusals(void)
{
    uint8_t page[SCOPE_FACTORY_CAL_PAGE_LEN];
    make_page(page);
    float zero = 0.0f;
    uint16_t dac = 0;
    CHECK(!scope_factory_cal_centered_dac(NULL, 1u, 5u, 1u, 0u, &dac) &&
          !scope_factory_cal_centered_dac(page, 1u, 5u, 1u, 0u, NULL),
          "centered DAC must refuse NULL page/output");
    CHECK(!scope_factory_cal_zero_q4(NULL, 1u, 5u, 1u, 0u, 2000u, &zero),
          "NULL page must refuse");
    CHECK(!scope_factory_cal_zero_q4(page, 0u, 5u, 1u, 0u, 2000u, &zero),
          "invalid channel must refuse");
    CHECK(!scope_factory_cal_zero_q4(page, 1u, 5u, 1u, 10u, 2000u, &zero),
          "invalid range must refuse");
    CHECK(!scope_factory_cal_zero_q4(page, 1u, 5u, 1u, 0u, 5000u, &zero),
          "invalid DAC code must refuse");
    page[0] = 0;
    CHECK(!scope_factory_cal_zero_q4(page, 1u, 5u, 1u, 0u, 2000u, &zero),
          "invalid signature must refuse");
    CHECK(!scope_factory_cal_centered_dac(page, 1u, 5u, 1u, 0u, &dac),
          "invalid signature must refuse centered DAC");
    page[0] = 0x55;
    put32(page, 0x038u, 2000u, 2000u);
    put32(page, 0x0B0u, 2000u, 2000u);
    CHECK(!scope_factory_cal_zero_q4(page, 1u, 5u, 1u, 0u, 2000u, &zero),
          "empty endpoint interval must refuse");
    page[0x126] = 0xFF;
    page[0x127] = 0xFF;
    CHECK(!scope_factory_cal_zero_q4(page, 1u, 5u, 1u, 0u, 2000u, &zero),
          "blank commit sentinel must refuse");
    make_page(page);
    CHECK(!scope_factory_cal_zero_q4(page, 1u, 5u, 1u, 0u, 0u, &zero),
          "position outside the calibrated domain must refuse");
}

int main(void)
{
    test_live_range4_example();
    test_banks_and_channels();
    test_refusals();
    printf("test_scope_factory_cal: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
