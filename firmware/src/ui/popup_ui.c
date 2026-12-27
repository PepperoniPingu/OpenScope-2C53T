#include "popup_ui.h"

#include "lcd.h"
#include "theme.h"

#define POPUP_PAD_X       12u
#define POPUP_PAD_Y       6u
#define POPUP_LINE_GAP    4u
#define POPUP_MAX_WIDTH   (LCD_WIDTH - 4u)
#define POPUP_MAX_TEXT    (LCD_WIDTH - 28u)

static uint16_t popup_line_width(const ui_popup_line_t *line, const font_t **font)
{
    const char *text = line->text ? line->text : "";
    *font = ui_popup_fit_font(text, line->font);
    return font_string_width(text, *font);
}

const font_t *ui_popup_fit_font(const char *text, const font_t *font)
{
    if (!text) text = "";
    if (!font) font = &font_large;
    while (font_string_width(text, font) > POPUP_MAX_TEXT) {
        if (font == &font_large) font = &font_medium;
        else if (font == &font_medium) font = &font_small;
        else break;
    }
    return font;
}

ui_popup_box_t ui_popup_layout(const ui_popup_line_t *lines, uint8_t count,
                               uint16_t min_width, uint16_t min_height)
{
    ui_popup_box_t box = { 0, 0, 0, 0 };
    uint32_t max_text = 0;
    uint32_t content_height = 0;
    if (!lines || !count) return box;

    for (uint8_t i = 0; i < count; i++) {
        const font_t *font;
        uint16_t width = popup_line_width(&lines[i], &font);
        if (width > max_text) max_text = width;
        content_height += font->height;
        if (i) content_height += POPUP_LINE_GAP;
    }

    uint32_t width = max_text + 2u * POPUP_PAD_X;
    if (width < min_width) width = min_width;
    if (width > POPUP_MAX_WIDTH) width = POPUP_MAX_WIDTH;
    uint32_t height = content_height + 2u * POPUP_PAD_Y;
    if (height < min_height) height = min_height;
    if (height > LCD_HEIGHT) height = LCD_HEIGHT;

    box.x = (uint16_t)((LCD_WIDTH - width) / 2u);
    box.y = (uint16_t)((LCD_HEIGHT - height) / 2u);
    box.w = (uint16_t)width;
    box.h = (uint16_t)height;
    return box;
}

void ui_popup_draw(const ui_popup_line_t *lines, uint8_t count,
                   uint16_t min_width, uint16_t min_height)
{
    if (!lines || !count) return;
    const theme_t *th = theme_get();
    const ui_popup_box_t box = ui_popup_layout(lines, count, min_width, min_height);
    const uint16_t interior_w = box.w - 2u;
    uint32_t content_height = 0;

    lcd_fill_rect(box.x, box.y, box.w, 1, th->highlight);
    lcd_fill_rect(box.x, box.y + box.h - 1u, box.w, 1, th->highlight);
    lcd_fill_rect(box.x, box.y + 1u, 1, box.h - 2u, th->highlight);
    lcd_fill_rect(box.x + box.w - 1u, box.y + 1u, 1, box.h - 2u, th->highlight);

    for (uint8_t i = 0; i < count; i++) {
        const font_t *font;
        (void)popup_line_width(&lines[i], &font);
        content_height += font->height;
        if (i) content_height += POPUP_LINE_GAP;
    }

    uint16_t cursor = content_height < box.h
                    ? (uint16_t)(box.y + (box.h - content_height) / 2u)
                    : (uint16_t)(box.y + 1u);
    for (uint8_t i = 0; i < count; i++) {
        const font_t *font;
        const uint16_t text_width = popup_line_width(&lines[i], &font);
        const uint16_t line_y = cursor;
        if (i == 0 && line_y > box.y + 1u) {
            lcd_fill_rect(box.x + 1u, box.y + 1u, interior_w,
                          (uint16_t)(line_y - box.y - 1u), th->background);
        }

        uint16_t text_box_w = (uint16_t)(text_width + 2u * (POPUP_PAD_X - 1u));
        if (text_box_w > interior_w) text_box_w = interior_w;
        const uint16_t side = (uint16_t)((interior_w - text_box_w) / 2u);
        const uint16_t text_x = (uint16_t)(box.x + 1u + side);
        if (side) lcd_fill_rect(box.x + 1u, line_y, side, font->height, th->background);
        font_draw_string_box(text_x, line_y, text_box_w,
                             lines[i].text ? lines[i].text : "",
                             lines[i].color, th->background, font, FONT_ALIGN_CENTER);
        const uint16_t right = (uint16_t)(interior_w - side - text_box_w);
        if (right) {
            lcd_fill_rect((uint16_t)(text_x + text_box_w), line_y, right,
                          font->height, th->background);
        }
        cursor = (uint16_t)(line_y + font->height);
        if (i + 1u < count) {
            lcd_fill_rect(box.x + 1u, cursor, interior_w, POPUP_LINE_GAP,
                          th->background);
            cursor = (uint16_t)(cursor + POPUP_LINE_GAP);
        }
    }

    if (cursor < box.y + box.h - 1u) {
        lcd_fill_rect(box.x + 1u, cursor, interior_w,
                      (uint16_t)(box.y + box.h - 1u - cursor), th->background);
    }
}
