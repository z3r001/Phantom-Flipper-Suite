/**
 * vp_widgets.h - the 1-bit controls the screens are drawn with: switch, segmented pill, button, badges, telemetry
 *
 * Layer: 3 (ui)
 * One look for every screen, drawn with the firmware's own canvas primitives (boxes, rounded boxes and frames, discs, lines)
 * and the app's icons (the PNGs of images/). Every control is VP_CONTROL_H pixels high; the ones with a relief cast a 1 px shadow
 * below and to the right of their body, OUTSIDE the width they report. A control is placed by its RIGHT edge (the last pixel
 * of its body, `right`) and its `top`, and returns its LEFT edge, so a row can lay its label out in the room that is left.
 * Every function leaves the colour black and the font FontSecondary.
 *
 * The rounded shapes keep u8g2's documented rule for a radius: width and height >= 2 * (radius + 1) (u8g2_DrawRBox / u8g2_DrawRFrame).
 * The firmware's own u8g2 is exact from 2 * radius on and breaks below it (tests/check_firmware_facts.py runs it): the rule keeps a margin.
 */
#pragma once

#include <gui/gui.h>
#include <stdbool.h>
#include <stdint.h>

#define VP_CONTROL_H 11 // the height of every control

// A Classic iOS switch, 22 x 11. Off: an outline with the knob on the left. On: filled black with a white knob on the right.
int32_t vp_widget_switch(Canvas* canvas, int32_t right, int32_t top, bool on);

// A segmented pill "< text >": two black end caps hold the arrows (an arrow only where the value can still move), the
// value sits between them; 1 px shadow.
int32_t vp_widget_pill(Canvas* canvas, int32_t right, int32_t top, const char* text, bool can_left, bool can_right);

// A compact action button with a 1 px relief, holding a glyph (7 x 7) or, when `glyph` is NULL, `text`.
int32_t vp_widget_button(Canvas* canvas, int32_t right, int32_t top, const Icon* glyph, const char* text);

// A telemetry readout (inverted, no relief: it is not a button): a level indicator of `bars` (0 .. 4) bars, the number and
// the unit dBm.
int32_t vp_widget_level(Canvas* canvas, int32_t right, int32_t top, uint8_t bars, const char* number);

// A read-only readout: `text` in white on a black rounded box, without a relief (it is not a button).
int32_t vp_widget_readout(Canvas* canvas, int32_t right, int32_t top, const char* text);

// A badge with `text`: raised (black, 1 px relief) when `active`, a plain outline otherwise.
int32_t vp_widget_badge(Canvas* canvas, int32_t right, int32_t top, const char* text, bool active);

// An icon followed by a short text, both in black (the antenna row). Returns the left edge of the icon.
int32_t vp_widget_icon_text(Canvas* canvas, int32_t right, int32_t top, const Icon* icon, const char* text);

// A chevron ">" two pixels thick whose tip is at (`right`, `center_y`). Returns its left edge.
int32_t vp_widget_chevron(Canvas* canvas, int32_t right, int32_t center_y);

// A chevron "v" two pixels thick, 7 px wide, its right arm ending at `right`, its tip 2 px under `center_y` (an open
// accordion). Returns its left edge.
int32_t vp_widget_chevron_down(Canvas* canvas, int32_t right, int32_t center_y);

// A tag of one or two glyphs (5 px high, images/t_*.png, 3 px apart) on a small rounded box 9 px high: white glyphs on a black
// box, or black glyphs on a white box when `on_black` (the tag sits on a black bar). `second` may be NULL. Placed by its LEFT
// edge; returns its right edge (the last pixel of the box).
int32_t vp_widget_tag(Canvas* canvas, int32_t left, int32_t top, const Icon* first, const Icon* second, bool on_black);

// A counter pill of the radar: a black cap with the tag glyph, then the count on white, `width` wide from `left`. The count is
// written in FontSecondary.
void vp_widget_counter(Canvas* canvas, int32_t left, int32_t top, int32_t width, const Icon* tag, const char* count);

// The black header bar (y 0 .. 11, rounded): `title` centred in white (FontPrimary), `position` right aligned in white.
void vp_widget_header(Canvas* canvas, const char* title, const char* position);

// The same bar with a sentence in it: `text` on the left, `tag` and a picture 9 px wide on the right.
void vp_widget_header_note(Canvas* canvas, const char* text, const char* tag, const Icon* icon);

// A thin scroll bar on the right edge (x 125 .. 127) from `top`, `height` high: `visible` of `total` rows from `first`.
void vp_widget_scrollbar(Canvas* canvas, int32_t top, int32_t height, uint32_t first, uint32_t visible, uint32_t total);

// The focus of a row: a rounded frame `width` x `height` with a 1 px shadow below and to the right (outside the frame).
void vp_widget_focus(Canvas* canvas, int32_t left, int32_t top, int32_t width, int32_t height);
