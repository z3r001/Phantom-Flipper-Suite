#include "ui/vp_widgets.h"

#include "tetra_sniffer_icons.h"

// ============================================================================
// UI: 1-BIT WIDGETS
//   Text inside a control: FontSecondary, baseline 8 px below the top of the control (the capitals fill rows 1 .. 7 of
//   the 11, descenders reach row 9, inside the bottom edge). Only $ ( ) @ [ ] { | } rise to row 0, the top edge row: the
//   text of a control never holds them (tests/check_firmware_facts.py measures the font and scans the text tables).
//   Shadows and arrows are lines, knobs are discs.
// ============================================================================

#define CONTROL_BASELINE 8 // from the top of a control
#define PILL_CAP         6 // a black end cap of a pill, its rounded edge included
#define PILL_PAD         2 // white between a cap and the text
#define BUTTON_PAD       4 // from the edge of a button to its glyph / text
#define LEVEL_BARS       4U
#define SWITCH_W         22
#define SWITCH_R         4 // u8g2: 11 >= 2 * (4 + 1)
#define KNOB_R           3

// The 1 px shadow of a raised body: a line under it (from 2 px in) and one at its right (from 2 px down), meeting at the corner.
static void widget_shadow(Canvas* canvas, int32_t left, int32_t top, int32_t width, int32_t height) {
    canvas_draw_line(canvas, left + 2, top + height, left + width, top + height);
    canvas_draw_line(canvas, left + width, top + 2, left + width, top + height);
}

// A solid arrow 3 px wide and 5 px high, its tip at (tip_x, center_y), pointing left (`direction` -1) or right (+1).
static void widget_arrow(Canvas* canvas, int32_t tip_x, int32_t center_y, int32_t direction) {
    for(int32_t i = 0; i < 3; i++) {
        const int32_t x = tip_x - (direction * i);
        canvas_draw_line(canvas, x, center_y - i, x, center_y + i);
    }
}

// The width of a segmented pill that holds `text`, its shadow included.
static int32_t pill_width(Canvas* canvas, const char* text) {
    canvas_set_font(canvas, FontSecondary);
    return (int32_t)canvas_string_width(canvas, text) + (2 * (PILL_CAP + PILL_PAD)) + 1;
}

int32_t vp_widget_switch(Canvas* canvas, int32_t right, int32_t top, bool on) {
    const int32_t left = right - SWITCH_W + 1;
    const int32_t center_y = top + (VP_CONTROL_H / 2);
    if(on) {
        canvas_draw_rbox(canvas, left, top, SWITCH_W, VP_CONTROL_H, SWITCH_R);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_disc(canvas, right - 5, center_y, KNOB_R);
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_draw_rframe(canvas, left, top, SWITCH_W, VP_CONTROL_H, SWITCH_R);
        canvas_draw_disc(canvas, left + 5, center_y, KNOB_R);
    }
    return left;
}

int32_t vp_widget_pill(Canvas* canvas, int32_t right, int32_t top, const char* text, bool can_left, bool can_right) {
    const int32_t width = pill_width(canvas, text) - 1; // the body, without the shadow
    const int32_t left = right - width + 1;
    const int32_t center_y = top + (VP_CONTROL_H / 2);
    canvas_draw_rbox(canvas, left, top, (size_t)width, VP_CONTROL_H, 3);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, left + PILL_CAP, top + 1, (size_t)(width - (2 * PILL_CAP)), VP_CONTROL_H - 2);
    if(can_left) widget_arrow(canvas, left + 2, center_y, -1);
    if(can_right) widget_arrow(canvas, right - 2, center_y, 1);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_str(canvas, left + PILL_CAP + PILL_PAD, top + CONTROL_BASELINE, text);
    widget_shadow(canvas, left, top, width, VP_CONTROL_H);
    return left;
}

int32_t vp_widget_button(Canvas* canvas, int32_t right, int32_t top, const Icon* glyph, const char* text) {
    canvas_set_font(canvas, FontSecondary);
    const int32_t inner = (glyph != NULL) ? (int32_t)icon_get_width(glyph) : (int32_t)canvas_string_width(canvas, text);
    const int32_t width = inner + (2 * BUTTON_PAD);
    const int32_t left = right - width + 1;
    canvas_draw_rframe(canvas, left, top, (size_t)width, VP_CONTROL_H, 3);
    if(glyph != NULL) {
        canvas_draw_icon(canvas, left + BUTTON_PAD, top + ((VP_CONTROL_H - (int32_t)icon_get_height(glyph)) / 2), glyph);
    } else {
        canvas_draw_str(canvas, left + BUTTON_PAD, top + CONTROL_BASELINE, text);
    }
    widget_shadow(canvas, left, top, width, VP_CONTROL_H);
    return left;
}

int32_t vp_widget_level(Canvas* canvas, int32_t right, int32_t top, uint8_t bars, const char* number) {
    canvas_set_font(canvas, FontSecondary);
    const int32_t number_w = (int32_t)canvas_string_width(canvas, number);
    const int32_t unit_w = (int32_t)icon_get_width(&I_t_dbm);
    const int32_t number_x = 11; // 2 px edge, 4 bars of 1 px with 1 px between them (7), 2 px gap
    const int32_t width = number_x + number_w + 1 + unit_w + 2;
    const int32_t left = right - width + 1;
    const int32_t bottom = top + VP_CONTROL_H - 2;
    canvas_draw_rbox(canvas, left, top, (size_t)width, VP_CONTROL_H, 2);
    canvas_set_color(canvas, ColorWhite);
    for(uint32_t i = 0; i < LEVEL_BARS; i++) {
        const int32_t x = left + 2 + (int32_t)(2U * i);
        if(i < bars) {
            canvas_draw_line(canvas, x, bottom - (int32_t)(2U * i + 1U), x, bottom); // 2, 4, 6, 8 px high
        } else {
            canvas_draw_dot(canvas, x, bottom); // an empty step keeps its foot
        }
    }
    canvas_draw_str(canvas, left + number_x, top + CONTROL_BASELINE, number);
    canvas_draw_icon(canvas, left + number_x + number_w + 1, top + CONTROL_BASELINE - (int32_t)icon_get_height(&I_t_dbm), &I_t_dbm);
    canvas_set_color(canvas, ColorBlack);
    return left;
}

int32_t vp_widget_readout(Canvas* canvas, int32_t right, int32_t top, const char* text) {
    canvas_set_font(canvas, FontSecondary);
    const int32_t width = (int32_t)canvas_string_width(canvas, text) + 6;
    const int32_t left = right - width + 1;
    canvas_draw_rbox(canvas, left, top, (size_t)width, VP_CONTROL_H, 2);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_str(canvas, left + 3, top + CONTROL_BASELINE, text);
    canvas_set_color(canvas, ColorBlack);
    return left;
}

int32_t vp_widget_badge(Canvas* canvas, int32_t right, int32_t top, const char* text, bool active) {
    canvas_set_font(canvas, FontSecondary);
    const int32_t width = (int32_t)canvas_string_width(canvas, text) + 6;
    const int32_t left = right - width + 1;
    if(active) {
        canvas_draw_rbox(canvas, left, top, (size_t)width, VP_CONTROL_H, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str(canvas, left + 3, top + CONTROL_BASELINE, text);
        canvas_set_color(canvas, ColorBlack);
        widget_shadow(canvas, left, top, width, VP_CONTROL_H);
    } else {
        canvas_draw_rframe(canvas, left, top, (size_t)width, VP_CONTROL_H, 2);
        canvas_draw_str(canvas, left + 3, top + CONTROL_BASELINE, text);
    }
    return left;
}

int32_t vp_widget_icon_text(Canvas* canvas, int32_t right, int32_t top, const Icon* icon, const char* text) {
    canvas_set_font(canvas, FontSecondary);
    const int32_t text_left = right - (int32_t)canvas_string_width(canvas, text) + 1;
    canvas_draw_str(canvas, text_left, top + CONTROL_BASELINE, text);
    const int32_t icon_left = text_left - 2 - (int32_t)icon_get_width(icon);
    canvas_draw_icon(canvas, icon_left, top + ((VP_CONTROL_H - (int32_t)icon_get_height(icon)) / 2), icon);
    return icon_left;
}

int32_t vp_widget_chevron(Canvas* canvas, int32_t right, int32_t center_y) {
    for(int32_t t = 0; t < 2; t++) {
        canvas_draw_line(canvas, right - 3 - t, center_y - 3, right - t, center_y);
        canvas_draw_line(canvas, right - t, center_y, right - 3 - t, center_y + 3);
    }
    return right - 4;
}

int32_t vp_widget_chevron_down(Canvas* canvas, int32_t right, int32_t center_y) {
    for(int32_t t = 0; t < 2; t++) {
        canvas_draw_line(canvas, right - 6, center_y - 2 + t, right - 3, center_y + 1 + t);
        canvas_draw_line(canvas, right - 3, center_y + 1 + t, right, center_y - 2 + t);
    }
    return right - 6;
}

int32_t vp_widget_tag(Canvas* canvas, int32_t left, int32_t top, const Icon* first, const Icon* second, bool on_black) {
    const int32_t first_w = (int32_t)icon_get_width(first);
    const int32_t second_w = (second != NULL) ? (3 + (int32_t)icon_get_width(second)) : 0;
    const int32_t width = 2 + first_w + second_w + 2;
    canvas_set_color(canvas, on_black ? ColorWhite : ColorBlack);
    canvas_draw_rbox(canvas, left, top, (size_t)width, 9, 1);
    canvas_set_color(canvas, on_black ? ColorBlack : ColorWhite);
    canvas_draw_icon(canvas, left + 2, top + 2, first);
    if(second != NULL) canvas_draw_icon(canvas, left + 2 + first_w + 3, top + 2, second);
    canvas_set_color(canvas, ColorBlack);
    return left + width - 1;
}

void vp_widget_counter(Canvas* canvas, int32_t left, int32_t top, int32_t width, const Icon* tag, const char* count) {
    const int32_t cap = (int32_t)icon_get_width(tag) + 2; // the black cap: 1 px on each side of the tag
    const int32_t glyph_top = top + CONTROL_BASELINE - (int32_t)icon_get_height(tag); // the tag and the small digits share it
    canvas_draw_rbox(canvas, left, top, (size_t)width, VP_CONTROL_H, 2);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_icon(canvas, left + 1, glyph_top, tag);
    canvas_draw_box(canvas, left + cap, top + 1, (size_t)(width - cap - 1), VP_CONTROL_H - 2);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, left + cap + 1, top + CONTROL_BASELINE, count);
}

void vp_widget_header(Canvas* canvas, const char* title, const char* position) {
    canvas_draw_rbox(canvas, 0, 0, 128, 12, 2);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);
    const int32_t position_left = 126 - (int32_t)canvas_string_width(canvas, position);
    canvas_draw_str(canvas, position_left, 9, position);
    canvas_set_font(canvas, FontPrimary);
    const int32_t title_w = (int32_t)canvas_string_width(canvas, title);
    int32_t title_left = (128 - title_w) / 2;
    if(title_left + title_w + 6 > position_left) title_left = 3; // a long title moves left, it never crowds the position
    canvas_draw_str(canvas, title_left, 10, title);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
}

void vp_widget_header_note(Canvas* canvas, const char* text, const char* tag, const Icon* icon) {
    canvas_draw_rbox(canvas, 0, 0, 128, 12, 2);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 3, 9, text);
    canvas_draw_str(canvas, 115 - (int32_t)canvas_string_width(canvas, tag), 9, tag);
    canvas_draw_icon(canvas, 117, 1, icon);
    canvas_set_color(canvas, ColorBlack);
}

void vp_widget_scrollbar(Canvas* canvas, int32_t top, int32_t height, uint32_t first, uint32_t visible, uint32_t total) {
    for(int32_t y = top; y < top + height; y += 2) canvas_draw_dot(canvas, 126, y);
    if((total == 0U) || (visible >= total)) return; // everything is on the screen: a track without a thumb
    int32_t thumb = (height * (int32_t)visible) / (int32_t)total;
    if(thumb < 4) thumb = 4;
    const uint32_t span = total - visible;
    const uint32_t at = (first > span) ? span : first;
    const int32_t y = top + (((height - thumb) * (int32_t)at) / (int32_t)span);
    canvas_draw_box(canvas, 125, y, 3, (size_t)thumb);
}

void vp_widget_focus(Canvas* canvas, int32_t left, int32_t top, int32_t width, int32_t height) {
    canvas_draw_rframe(canvas, left, top, (size_t)width, (size_t)height, 3);
    widget_shadow(canvas, left, top, width, height);
}
