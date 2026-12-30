/**
 * vp_settings_nav.h - the selection and the window of the settings screen (a list measured in pixels, with blocks of text)
 *
 * Layer: 0 (core, pure)
 * The list is a column of rows, SETTINGS_ROW_H px each, in the order of SettingsItem (only the visible ones, see
 * vp_settings_row_visible). Above the first row lies the head of the list, the disclaimer, SETTINGS_LINE_H px per line. A row
 * may carry a block of text right under it, SETTINGS_LINE_H px per line: the content of the About accordion under the last row
 * while it is open, the note of the GPS row while that row is locked. How many lines a block has depends on the widths of the font, which
 * only the canvas knows (an asset pack of Momentum may replace the fonts): the GUI thread counts them when it lays the text out
 * (ui/vp_settings_draw.c) and keeps the count in the model, where the keys read it (SettingsBlocks). The window shows
 * SETTINGS_WINDOW_H px of the list from `top`.
 *
 * UP / DOWN move the selection from row to row; the window follows so that the selected row is whole on the screen. A block
 * that fits on the screen together with its row (SETTINGS_SHORT_BLOCK_LINES lines at most) is passed like a gap between two
 * rows. A longer one is READ: while its row is selected, DOWN scrolls it, first the row away (SETTINGS_ROW_H px) and then one
 * line at a time, every stop with a whole line at the top of the window, until its last line is on the screen; the next DOWN
 * selects the row after it. UP reads it backwards: from the row after it, the selection goes back to its row with the last
 * lines of the block on the screen, and UP scrolls up to the row before the previous row is selected. A short press wraps
 * around the ends of the list (from the first row with the window at the top to the last row and back), a held key stops there.
 * Whenever the first row is selected and its block is not being read, the window stands at the head stop: the highest
 * whole-line position that still holds the first row whole (0, the disclaimer whole above it, for a head of up to 3 lines), together
 * with the text under it when that is short (a report without a detection).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/vp_settings_rows.h"

#define SETTINGS_ROW_H   17U // a row: icon, label, control
#define SETTINGS_LINE_H  9U // a line of text of a block: FontSecondary, a free row, 7 px of capitals, the baseline on its last row
#define SETTINGS_WINDOW_H (SETTINGS_VISIBLE_ROWS * SETTINGS_ROW_H) // 51 px under the 12 px header bar (y 12 .. 62; y 63 below it)
// A line is drawn only whole: its 9 px (baseline included) on the screen, i.e. starting between row 0 and this row of the window.
#define SETTINGS_LINE_LAST_Y (SETTINGS_WINDOW_H + 1U - SETTINGS_LINE_H) // 43: its baseline then lies on y 63, the last row of the screen
// A block of at most this many lines is on the screen whole while its row is at the top of the window (3)
#define SETTINGS_SHORT_BLOCK_LINES (((SETTINGS_LINE_LAST_Y - SETTINGS_ROW_H) / SETTINGS_LINE_H) + 1U)
// The lines of a block on the screen at once while the window stands on one of its stops (5)
#define SETTINGS_BLOCK_SCREEN_LINES ((SETTINGS_LINE_LAST_Y / SETTINGS_LINE_H) + 1U)
#define SETTINGS_BLOCK_LINES_MAX    96U // the longest block a model can count (the About texts need about 50 lines)

_Static_assert(SETTINGS_SHORT_BLOCK_LINES == 3U && SETTINGS_BLOCK_SCREEN_LINES == 5U, "The geometry of the blocks of text");

// The blocks of text of the list, in lines (0 = no block). Written by the GUI thread when it lays the texts out, read by the keys.
typedef struct {
    uint8_t head; // the disclaimer above the first row (0 until it is laid out)
    uint8_t about; // the content of the About accordion: 0 while it is closed (or not laid out yet)
    uint8_t report; // the open report under Read Reports: 0 while it is closed
    uint8_t gps_note; // the note under the GPS row (it needs an external dev board), only while the row is locked
    uint8_t custom_note; // the note under the Custom File row (the file's full name, or why not): always shown once laid out
} SettingsBlocks;

// The selected row (an item, so it stays the same row when rows above it appear or disappear) and the first pixel of the list
// the window shows (0 = the top of the first visible row).
typedef struct {
    SettingsItem selected;
    uint16_t top;
} SettingsNav;

// The visible rows in order with the pixel of the list where each one begins (`row_y`, may be NULL) and the height of the whole
// list (`total`, may be NULL): rows and blocks. Returns how many rows are visible (at most SettingsItemCount).
uint32_t vp_settings_layout(
    const SettingsValues* values, const SettingsBlocks* blocks, SettingsItem* rows, uint16_t* row_y, uint32_t* total);

// The lines of the block under `item` (0 when it has none).
uint32_t vp_settings_block_lines(const SettingsBlocks* blocks, SettingsItem item);

// One step of UP (`step` < 0) or DOWN (`step` > 0), as described above; `wrap` for a short press. A step of 0 only repairs the
// position: a hidden row gives its place to the nearest visible row above it, and the window is brought back to the selection
// (a block being read keeps its place, snapped to its nearest stop above). Returns true when the selection or the window moved.
bool vp_settings_nav_move(SettingsNav* nav, const SettingsValues* values, const SettingsBlocks* blocks, int32_t step, bool wrap);

// The position of the selected row among the visible rows (0-based) and how many rows are visible.
uint32_t vp_settings_nav_position(const SettingsNav* nav, const SettingsValues* values, uint32_t* visible);
