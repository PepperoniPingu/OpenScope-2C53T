#include "scope_state.h"
#include <stdio.h>

uint16_t g_scope_plot_bot = SCOPE_PLOT_BOT_SHORT;
uint16_t g_scope_vis_bot = SCOPE_PLOT_BOT_SHORT;

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void test_steps(void)
{
    channel_state_t ch = {0};
    scope_adjust_position(&ch, +1, 102, 18, 186);
    CHECK(ch.position == 4, "UP: position %d, want +4", ch.position);
    CHECK(102 - ch.position == 98, "UP: marker moved to %d, want 98", 102 - ch.position);

    ch.position = 0;
    scope_adjust_position(&ch, -1, 102, 18, 186);
    CHECK(ch.position == -4, "DOWN: position %d, want -4", ch.position);
    CHECK(102 - ch.position == 106, "DOWN: marker moved to %d, want 106", 102 - ch.position);
}

static void test_short_plot_clamp(void)
{
    channel_state_t ch = {0};
    for (int i = 0; i < 100; i++) scope_adjust_position(&ch, +1, 102, 18, 186);
    CHECK(ch.position == 82, "UP clamp: position %d, want 82", ch.position);
    CHECK(102 - ch.position == 20, "UP clamp: marker %d, want plot top + 2", 102 - ch.position);

    ch.position = 80;
    scope_adjust_position(&ch, +1, 102, 18, 186);
    CHECK(ch.position == 82, "UP clamp overshot to %d", ch.position);
    scope_adjust_position(&ch, +1, 102, 18, 186);
    CHECK(ch.position == 82, "UP clamp moved again to %d", ch.position);

    for (int i = 0; i < 100; i++) scope_adjust_position(&ch, -1, 102, 18, 186);
    CHECK(ch.position == -81, "DOWN clamp: position %d, want -81", ch.position);
    CHECK(102 - ch.position == 183, "DOWN clamp: marker %d, want plot bottom - 3", 102 - ch.position);

    ch.position = -80;
    scope_adjust_position(&ch, -1, 102, 18, 186);
    CHECK(ch.position == -81, "DOWN clamp overshot to %d", ch.position);
}

static void test_tall_plot_clamp(void)
{
    CHECK(scope_position_clamp(1000, 126, 18, 234) == 106,
          "tall UP clamp: got %d, want 106", scope_position_clamp(1000, 126, 18, 234));
    CHECK(scope_position_clamp(-1000, 126, 18, 234) == -105,
          "tall DOWN clamp: got %d, want -105", scope_position_clamp(-1000, 126, 18, 234));
    CHECK(126 - 106 == 20, "tall UP marker is not plot top + 2");
    CHECK(126 - (-105) == 231, "tall DOWN marker is not plot bottom - 3");
}

static void test_existing_position_normalizes(void)
{
    channel_state_t ch = { .position = 1000 };
    scope_adjust_position(&ch, 0, 102, 18, 186);
    CHECK(ch.position == 82, "zero direction did not clamp high position: %d", ch.position);
    ch.position = -1000;
    scope_adjust_position(&ch, 0, 102, 18, 186);
    CHECK(ch.position == -81, "zero direction did not clamp low position: %d", ch.position);
}

static void test_fixed_scale(void)
{
    /* A 25-count step is one division (21 px on the 168 px plot). */
    CHECK(scope_fixed_y_unclamped(128 * 256, 128 * 256, 18, 186, 168) == 102,
          "fixed centre must stay at the band midpoint");
    CHECK(scope_fixed_y_unclamped(153 * 256, 128 * 256, 18, 186, 168) == 81,
          "+25 counts must move up one division");
    CHECK(scope_fixed_y_unclamped(103 * 256, 128 * 256, 18, 186, 168) == 123,
          "-25 counts must move down one division");
    CHECK(scope_fixed_y_unclamped(153 * 256, 128 * 256, 18, 101, 168) == 38,
          "split bands must retain the full-plot volts/div slope");
    CHECK(scope_fixed_counts_per_pixel(168) == 200.0f / 168.0f,
          "cursor inverse must use the fixed plot slope");
}

static void test_trace_transform(void)
{
    CHECK(scope_position_trace_y(102, 0, 18, 186) == 102,
          "position zero must be the screen center");
    CHECK(scope_position_trace_y(102, 4, 18, 186) == 98,
          "positive position must move the trace up");
    CHECK(scope_position_trace_y(102, -4, 18, 186) == 106,
          "negative position must move the trace down");
    CHECK(scope_position_trace_y(100, 4, 18, 186) == 96,
          "positive position moved trace to %d, want 96",
          scope_position_trace_y(100, 4, 18, 186));
    CHECK(scope_position_trace_y(100, -4, 18, 186) == 104,
          "negative position moved trace to %d, want 104",
          scope_position_trace_y(100, -4, 18, 186));
    CHECK(scope_position_trace_y(20, 4, 18, 186) == 18,
          "top clip: got %d, want 18", scope_position_trace_y(20, 4, 18, 186));
    CHECK(scope_position_trace_y(183, -4, 18, 186) == 185,
          "bottom clip: got %d, want 185", scope_position_trace_y(183, -4, 18, 186));
    CHECK(scope_position_trace_y(90, -20, 18, 102) == 101,
          "split-band bottom clip: got %d, want 101",
          scope_position_trace_y(90, -20, 18, 102));
}

int main(void)
{
    test_steps();
    test_short_plot_clamp();
    test_tall_plot_clamp();
    test_existing_position_normalizes();
    test_fixed_scale();
    test_trace_transform();
    printf("test_scope_position: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
