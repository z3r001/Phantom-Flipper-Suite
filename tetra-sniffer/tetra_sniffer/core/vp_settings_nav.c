#include "core/vp_settings_nav.h"

#include <stddef.h>

_Static_assert((SettingsItemCount * SETTINGS_ROW_H) + ((SETTINGS_BLOCK_LINES_MAX + 2U * UINT8_MAX) * SETTINGS_LINE_H) <= UINT16_MAX, "The list fits a uint16_t");

typedef struct {
    SettingsItem rows[SettingsItemCount];
    uint16_t y[SettingsItemCount];
    uint32_t count;
    uint32_t max_top;
    uint32_t head_top; // the window's stop for the first row (core/vp_settings_nav.h)
} NavGeometry;

uint32_t vp_settings_block_lines(const SettingsBlocks* blocks, SettingsItem item) {
    if(blocks == NULL) return 0U;
    uint32_t lines = 0U;
    if(item == SettingsItemAbout) lines = blocks->about;
    if(item == SettingsItemReadReports) lines = blocks->report;
    if(item == SettingsItemGps) lines = blocks->gps_note;
    if(item == SettingsItemCustomFile) lines = blocks->custom_note;
    return (lines <= SETTINGS_BLOCK_LINES_MAX) ? lines : SETTINGS_BLOCK_LINES_MAX;
}

uint32_t vp_settings_layout(
    const SettingsValues* values, const SettingsBlocks* blocks, SettingsItem* rows, uint16_t* row_y, uint32_t* total) {
    SettingsItem local[SettingsItemCount];
    SettingsItem* out = (rows != NULL) ? rows : local;
    const uint32_t count = vp_settings_visible_rows(values, out);
    uint32_t y = (blocks != NULL) ? ((uint32_t)blocks->head * SETTINGS_LINE_H) : 0U; // the head of the list
    for(uint32_t i = 0; i < count; i++) {
        if(row_y != NULL) row_y[i] = (uint16_t)y;
        y += SETTINGS_ROW_H + (vp_settings_block_lines(blocks, out[i]) * SETTINGS_LINE_H);
    }
    if(total != NULL) *total = y;
    return count;
}

static void nav_geometry(NavGeometry* g, const SettingsValues* values, const SettingsBlocks* blocks) {
    uint32_t total = 0;
    g->count = vp_settings_layout(values, blocks, g->rows, g->y, &total);
    g->max_top = (total > SETTINGS_WINDOW_H) ? (total - SETTINGS_WINDOW_H) : 0U;
    // The first row whole with its short block, as much of the head above it as fits, a whole line at the top of the window
    const uint32_t under = vp_settings_block_lines(blocks, g->rows[0]);
    const uint32_t bottom = (uint32_t)g->y[0] + SETTINGS_ROW_H + ((under <= SETTINGS_SHORT_BLOCK_LINES) ? (under * SETTINGS_LINE_H) : 0U);
    const uint32_t need = (bottom > SETTINGS_WINDOW_H) ? (bottom - SETTINGS_WINDOW_H) : 0U;
    g->head_top = ((need + SETTINGS_LINE_H - 1U) / SETTINGS_LINE_H) * SETTINGS_LINE_H;
    if(g->head_top > g->y[0]) g->head_top = g->y[0];
}

// Where the window stands for the row `pos` itself (its block not being read): the head stop for the first row.
static uint32_t nav_row_stop(const NavGeometry* g, uint32_t pos) {
    return (pos == 0U) ? g->head_top : g->y[pos];
}

// The position of `item` among the visible rows; a hidden item gives the position of the nearest visible row above it (the
// first row when there is none).
static uint32_t nav_position_of(const SettingsItem* rows, uint32_t visible, SettingsItem item) {
    uint32_t position = 0;
    for(uint32_t i = 0; i < visible; i++) {
        if((uint32_t)rows[i] <= (uint32_t)item) position = i;
    }
    return position;
}

static bool nav_long_block(const NavGeometry* g, const SettingsBlocks* blocks, uint32_t pos) {
    return vp_settings_block_lines(blocks, g->rows[pos]) > SETTINGS_SHORT_BLOCK_LINES;
}

// The first line of the long block under the row `pos` (list pixels) and its last stop: its last SETTINGS_BLOCK_SCREEN_LINES
// lines on the screen, whole, the first of them at the top of the window (a block of fewer lines: its first line at the top).
static uint32_t nav_block_start(const NavGeometry* g, uint32_t pos) {
    return (uint32_t)g->y[pos] + SETTINGS_ROW_H;
}

static uint32_t nav_last_stop(const NavGeometry* g, const SettingsBlocks* blocks, uint32_t pos) {
    const uint32_t lines = vp_settings_block_lines(blocks, g->rows[pos]);
    const uint32_t hidden = (lines > SETTINGS_BLOCK_SCREEN_LINES) ? (lines - SETTINGS_BLOCK_SCREEN_LINES) : 0U;
    const uint32_t stop = nav_block_start(g, pos) + (hidden * SETTINGS_LINE_H);
    return (stop < g->max_top) ? stop : g->max_top;
}

// The stops of a long block are its row at the top of the window, then each of its lines at the top, up to the last stop.
static uint32_t nav_next_stop(const NavGeometry* g, const SettingsBlocks* blocks, uint32_t pos, uint32_t top) {
    const uint32_t start = nav_block_start(g, pos);
    uint32_t next;
    if(top < g->y[pos]) {
        next = g->y[pos];
    } else if(top < start) {
        next = start;
    } else {
        next = start + ((((top - start) / SETTINGS_LINE_H) + 1U) * SETTINGS_LINE_H);
    }
    const uint32_t last = nav_last_stop(g, blocks, pos);
    return (next < last) ? next : last;
}

// The stop above `top` (`top` is below the row's own stop).
static uint32_t nav_prev_stop(const NavGeometry* g, uint32_t pos, uint32_t top) {
    const uint32_t start = nav_block_start(g, pos);
    if(top <= g->y[pos]) return nav_row_stop(g, pos);
    if(top <= start) return g->y[pos];
    const uint32_t lines_above = (top - start + SETTINGS_LINE_H - 1U) / SETTINGS_LINE_H; // a stop between two lines counts the cut one
    return start + ((lines_above - 1U) * SETTINGS_LINE_H);
}

// The window brought to the row `pos`, whole on the screen, as little as possible.
static uint32_t nav_show_row(const NavGeometry* g, uint32_t pos, uint32_t top) {
    if(pos == 0U) return g->head_top;
    const uint32_t row = g->y[pos];
    if(row < top) top = row;
    if(row + SETTINGS_ROW_H > top + SETTINGS_WINDOW_H) top = row + SETTINGS_ROW_H - SETTINGS_WINDOW_H;
    return (top < g->max_top) ? top : g->max_top;
}

static uint32_t nav_down(const NavGeometry* g, const SettingsBlocks* blocks, uint32_t* pos, uint32_t top, bool wrap) {
    if(nav_long_block(g, blocks, *pos) && (top < nav_last_stop(g, blocks, *pos))) return nav_next_stop(g, blocks, *pos, top);
    if(*pos + 1U < g->count) {
        (*pos)++;
        return nav_show_row(g, *pos, top);
    }
    if(!wrap) return top;
    *pos = 0U;
    return g->head_top;
}

static uint32_t nav_up(const NavGeometry* g, const SettingsBlocks* blocks, uint32_t* pos, uint32_t top, bool wrap) {
    if(nav_long_block(g, blocks, *pos) && (top > nav_row_stop(g, *pos))) return nav_prev_stop(g, *pos, top);
    if(*pos > 0U) {
        (*pos)--;
        return nav_long_block(g, blocks, *pos) ? nav_last_stop(g, blocks, *pos) : nav_show_row(g, *pos, top);
    }
    if(!wrap) return nav_show_row(g, *pos, top);
    *pos = g->count - 1U;
    return nav_show_row(g, *pos, top);
}

// A step of 0: the window back on the selection; a long block being read keeps its place on the nearest stop above.
static uint32_t nav_repair(const NavGeometry* g, const SettingsBlocks* blocks, uint32_t pos, uint32_t top) {
    if(top > g->max_top) top = g->max_top;
    if(nav_long_block(g, blocks, pos) && (top > nav_row_stop(g, pos))) {
        const uint32_t last = nav_last_stop(g, blocks, pos);
        if(top >= last) return last;
        return nav_prev_stop(g, pos, top + 1U);
    }
    return nav_show_row(g, pos, top);
}

bool vp_settings_nav_move(SettingsNav* nav, const SettingsValues* values, const SettingsBlocks* blocks, int32_t step, bool wrap) {
    NavGeometry g;
    nav_geometry(&g, values, blocks);
    const SettingsNav before = *nav;
    uint32_t pos = nav_position_of(g.rows, g.count, nav->selected); // the first rows (About, Mode ...) are always visible: count >= 1
    uint32_t top = nav->top;
    if(step > 0) {
        top = nav_down(&g, blocks, &pos, top, wrap);
    } else if(step < 0) {
        top = nav_up(&g, blocks, &pos, top, wrap);
    } else {
        top = nav_repair(&g, blocks, pos, top);
    }
    nav->selected = g.rows[pos];
    nav->top = (uint16_t)top;
    return (nav->selected != before.selected) || (nav->top != before.top);
}

uint32_t vp_settings_nav_position(const SettingsNav* nav, const SettingsValues* values, uint32_t* visible) {
    SettingsItem rows[SettingsItemCount];
    *visible = vp_settings_visible_rows(values, rows);
    return nav_position_of(rows, *visible, nav->selected);
}
