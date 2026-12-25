#ifndef POPUP_UI_H
#define POPUP_UI_H

#include <stdint.h>
#include "font.h"

typedef struct {
    const char *text;
    const font_t *font;
    uint16_t color;
} ui_popup_line_t;

typedef struct {
    uint16_t x;
    uint16_t y;
    uint16_t w;
    uint16_t h;
} ui_popup_box_t;

const font_t *ui_popup_fit_font(const char *text, const font_t *font);
ui_popup_box_t ui_popup_layout(const ui_popup_line_t *lines, uint8_t count,
                               uint16_t min_width, uint16_t min_height);
void ui_popup_draw(const ui_popup_line_t *lines, uint8_t count,
                   uint16_t min_width, uint16_t min_height);

#endif
