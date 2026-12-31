#include "ui/vp_settings_draw.h"

#include <string.h>

#include "core/vp_lang.h"
#include "core/vp_util.h"
#include "ui/vp_widgets.h"
#include "tetra_sniffer_icons.h"

// ============================================================================
// UI: SETTINGS SCREEN, THE PICTURE (a list in pixels with the About accordion)
//   Every row is drawn from the model alone: label and values from core/vp_settings_rows.c, controls from ui/vp_widgets.c,
//   places from core/vp_settings_nav.c. One text buffer (SETTINGS_TEXT_CHARS) on the stack serves the whole frame. A row and a line
//   of text are drawn only whole: what the window cuts is left blank (the window always holds the selected row whole).
// ============================================================================

#define LIST_TOP      12 // under the header bar
#define ROW_H         ((int32_t)SETTINGS_ROW_H)
#define LINE_H        ((int32_t)SETTINGS_LINE_H)
#define SCREEN_BOTTOM 63 // the last row of pixels
#define ICON_X        3
#define LABEL_X       18
#define LABEL_DY      12 // baseline of the label, from the top of the row
#define CONTROL_DY    3 // top of the control, from the top of the row
#define CONTROL_RIGHT 118 // the last pixel of a control's body; its shadow is at 119
#define FOCUS_W       122 // the frame of the selected row: x 0 .. 121, its shadow at 122
#define SCROLL_TOP    (LIST_TOP + 1)
#define SCROLL_H      50
// The accordion's text: a guide line at x 2, the text from x 6, 114 px wide (x 6 .. 119: clear of the focus frame's shadow at
// x 122 and of the scroll bar at x 125). A line's capitals sit on rows 1 .. 7 of its 9 px (baseline at row 8).
#define GUIDE_X      2
#define TEXT_X       6
#define TEXT_W       114U
#define TEXT_BASE_DY 8

_Static_assert(LIST_TOP + (int)(SETTINGS_VISIBLE_ROWS * SETTINGS_ROW_H) <= 64, "The rows of the settings screen must fit under the header");
_Static_assert(LIST_TOP + (int)SETTINGS_LINE_LAST_Y + (int)TEXT_BASE_DY == SCREEN_BOTTOM, "The lowest whole line of a block has its baseline on the last row");

// The picture of each row. The siren volume shows its value in the icon itself (a speaker with as many
// waves as the level); the other rows show what the row is about.
static const Icon* const row_icons[SettingsItemCount] = {
    [SettingsItemAbout] = &I_s_about,
    [SettingsItemReadReports] = &I_s_report,
    [SettingsItemNfcReport] = &I_s_nfc,
    [SettingsItemMode] = &I_s_mode,
    [SettingsItemAutoScan] = &I_s_autoscan,
    [SettingsItemAutoCal] = &I_s_cal_quick, // the quick calibration, repeated
    [SettingsItemThreshold] = &I_s_threshold,
    [SettingsItemSensitivity] = &I_s_sens,
    [SettingsItemManual] = &I_s_manual,
    [SettingsItemMute] = &I_s_mute,
    [SettingsItemStealth] = &I_s_stealth,
    [SettingsItemSiren] = &I_s_vol2,
    [SettingsItemCustom] = &I_s_vol3, // the speaker: what the siren plays
    [SettingsItemCustomFile] = &I_s_report, // a file
    [SettingsItemCalibrateQuick] = &I_s_cal_quick,
    [SettingsItemCalibrateFull] = &I_s_cal_full,
    [SettingsItemClearList] = &I_s_list,
    [SettingsItemClearReports] = &I_s_report, // the reports
    [SettingsItemCsvLog] = &I_s_report,
    [SettingsItemGps] = &I_s_gps,
    [SettingsItemNoiseDl] = &I_s_noise,
    [SettingsItemNoiseUl] = &I_s_noise,
    [SettingsItemNoisePmr] = &I_s_noise,
    [SettingsItemAntenna] = &I_s_radio,
    [SettingsItemDebug] = &I_s_debug,
    [SettingsItemSafeMode] = &I_s_safe,
    [SettingsItemLanguage] = &I_s_lang,
    [SettingsItemResetSettings] = &I_s_safe,
};

static const Icon* const volume_icons[SirenLevelCount] = {
    [SirenOff] = &I_s_vol0,
    [SirenLow] = &I_s_vol1,
    [SirenMid] = &I_s_vol2,
    [SirenHigh] = &I_s_vol3,
};

static const Icon* settings_row_icon(const SettingsValues* values, SettingsItem item) {
    if(item == SettingsItemSiren) return volume_icons[vp_settings_value_index(values, item)];
    return row_icons[item];
}

// The glyph on the button of an action row: a target, a radar sweep, a bin.
static const Icon* settings_action_glyph(SettingsItem item) {
    switch(item) {
    case SettingsItemCalibrateFull:
        return &I_g_radar;
    case SettingsItemClearList:
    case SettingsItemClearReports:
    case SettingsItemResetSettings:
        return &I_g_trash;
    default: // Calibrate quick (the only other action row)
        return &I_g_target;
    }
}

static int32_t settings_floor_of(const SettingsValues* values, SettingsItem item) {
    if(item == SettingsItemNoiseDl) return values->floors[KindDownlink];
    if(item == SettingsItemNoiseUl) return values->floors[KindUplink];
    return values->floors[KindPmr];
}

// The control of a row, right aligned at CONTROL_RIGHT. Returns its left edge. `open`: the text of the row is open.
static int32_t
    settings_draw_control(Canvas* canvas, const SettingsValues* values, SettingsItem item, int32_t top, bool open, char* text, size_t cap) {
    switch(vp_settings_kind(item)) {
    case SettingsKindSwitch: {
        const int32_t left = vp_widget_switch(canvas, CONTROL_RIGHT, top, vp_settings_value_index(values, item) == 1U);
        // The session log is on but the card refused its last write (no card, a full card): said by the switch.
        if((item == SettingsItemCsvLog) && values->csvlog_failed) return vp_widget_readout(canvas, left - 3, top, "SD!");
        // The GPS is on: what it does (Busy, "--" nothing heard, "..." searching, the satellites of its fix) by the switch.
        if((item == SettingsItemGps) && values->gps && !values->gps_locked) return vp_widget_readout(canvas, left - 3, top, vp_settings_gps_text(values, text, cap));
        return left;
    }
    case SettingsKindChoice: {
        // a file shown and not applied yet (OK applies it) is drawn raised, as a language picked and not applied
        if((item == SettingsItemCustomFile) && vp_settings_custom_browsing(values)) {
            return vp_widget_badge(canvas, CONTROL_RIGHT, top, vp_settings_value_text(values, item, text, cap), true);
        }
        const uint32_t index = vp_settings_value_index(values, item);
        const uint32_t count = vp_settings_value_count(values, item);
        return vp_widget_pill(canvas, CONTROL_RIGHT, top, vp_settings_value_text(values, item, text, cap), index > 0U, (index + 1U) < count);
    }
    case SettingsKindAction: {
        const char* status = vp_settings_value_text(values, item, text, cap); // how many reports Clear Reports deleted, for a moment; "" at rest
        if(status[0] != '\0') return vp_widget_button(canvas, CONTROL_RIGHT, top, NULL, status);
        return vp_widget_button(canvas, CONTROL_RIGHT, top, settings_action_glyph(item), NULL);
    }
    case SettingsKindLevel:
        return vp_widget_level(
            canvas, CONTROL_RIGHT, top, vp_settings_level_bars(settings_floor_of(values, item)), vp_settings_value_text(values, item, text, cap));
    case SettingsKindAntenna:
        return vp_widget_icon_text(
            canvas, CONTROL_RIGHT, top, (values->antenna == VpRadioExternal) ? &I_a_external : &I_a_internal, vp_settings_value_text(values, item, text, cap));
    case SettingsKindLanguage: {
        // The language the row shows, by its own name, with the arrows LEFT / RIGHT can still go; one not applied yet (OK
        // applies it) is drawn raised
        const uint32_t at = vp_language_position(values->language_pick);
        const char* name = vp_language_name(values->language_pick);
        if(values->language_pick != values->language) return vp_widget_badge(canvas, CONTROL_RIGHT, top, name, true);
        return vp_widget_pill(canvas, CONTROL_RIGHT, top, name, at > 0U, (at + 1U) < (uint32_t)VpLanguageCount);
    }
    case SettingsKindAbout:
        return open ? vp_widget_chevron_down(canvas, CONTROL_RIGHT, top + (VP_CONTROL_H / 2)) :
                      vp_widget_chevron(canvas, CONTROL_RIGHT, top + (VP_CONTROL_H / 2));
    default:
        return CONTROL_RIGHT;
    }
}

static void settings_draw_row(Canvas* canvas, const SettingsModel* model, SettingsItem item, int32_t top, bool selected, char* text, size_t cap) {
    if(selected) vp_widget_focus(canvas, 0, top + 1, FOCUS_W, ROW_H - 2);
    canvas_draw_icon(canvas, ICON_X, top + CONTROL_DY, settings_row_icon(&model->values, item));
    (void)settings_draw_control(canvas, &model->values, item, top + CONTROL_DY, (model->accordion != NULL) && (model->accordion->item == item), text, cap);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, LABEL_X, top + LABEL_DY, vp_settings_label(item, model->values.language));
}

// ---- the accordion: laid out once per content, by the GUI thread (the canvas measures) ----

typedef struct {
    Canvas* canvas;
    SettingsAccordion* accordion;
} AccordionMeasure;

static uint32_t accordion_measure(const char* text, size_t len, void* context) {
    AccordionMeasure* measure = context;
    char* piece = measure->accordion->piece;
    if(len >= ACCORDION_PIECE_CHARS) return UINT32_MAX; // wider than any line: the wrap breaks before it
    memcpy(piece, text, len);
    piece[len] = '\0';
    return canvas_string_width(measure->canvas, piece);
}

static void accordion_layout(Canvas* canvas, SettingsAccordion* accordion) {
    if(accordion->laid_out) return;
    const AboutAccordionText* content = &accordion->content;
    AccordionMeasure measure = {.canvas = canvas, .accordion = accordion};
    uint32_t count = 0;
    canvas_set_font(canvas, FontSecondary);
    for(uint32_t b = 0; (b < content->count) && (count < SETTINGS_BLOCK_LINES_MAX); b++) {
        const uint16_t start = content->start[b];
        const uint8_t kind = content->kind[b];
        if(kind == (uint8_t)AboutBlockRule) {
            accordion->lines[count] = (VpWrapLine){.start = start, .len = 0U};
            accordion->line_kind[count++] = kind;
            continue;
        }
        const uint32_t width = (kind == (uint8_t)AboutBlockHeading) ? (TEXT_W - 4U) : TEXT_W; // the inverted box: 2 px each side
        const size_t lines =
            vp_wrap_text(&content->text[start], accordion_measure, &measure, width, &accordion->lines[count], SETTINGS_BLOCK_LINES_MAX - count);
        for(size_t i = 0; i < lines; i++) {
            accordion->lines[count + i].start = (uint16_t)(accordion->lines[count + i].start + start);
            accordion->line_kind[count + i] = kind;
        }
        count += (uint32_t)lines;
    }
    accordion->line_count = (uint8_t)count;
    accordion->laid_out = true;
}

// One line of the accordion whose 9 px begin at `top` (whole on the screen).
static void accordion_draw_line(Canvas* canvas, SettingsAccordion* accordion, uint32_t index, int32_t top) {
    const VpWrapLine* line = &accordion->lines[index];
    const uint8_t kind = accordion->line_kind[index];
    canvas_draw_box(canvas, GUIDE_X, top, 1, (size_t)LINE_H);
    if(kind == (uint8_t)AboutBlockRule) {
        for(int32_t x = TEXT_X; x < TEXT_X + (int32_t)TEXT_W; x += 2) canvas_draw_dot(canvas, x, top + 4);
        return;
    }
    size_t len = line->len;
    if(len >= ACCORDION_PIECE_CHARS) len = ACCORDION_PIECE_CHARS - 1U;
    memcpy(accordion->piece, &accordion->content.text[line->start], len);
    accordion->piece[len] = '\0';
    canvas_set_font(canvas, FontSecondary);
    if(kind == (uint8_t)AboutBlockHeading) {
        const int32_t width = (int32_t)canvas_string_width(canvas, accordion->piece);
        canvas_draw_rbox(canvas, TEXT_X, top, (size_t)(width + 4), (size_t)LINE_H, 1);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str(canvas, TEXT_X + 2, top + TEXT_BASE_DY, accordion->piece);
        canvas_set_color(canvas, ColorBlack);
        return;
    }
    canvas_draw_str(canvas, TEXT_X, top + TEXT_BASE_DY, accordion->piece);
}

// The lines of the open accordion under its row (list pixel `block_y`) that are whole in the window from `top`: a line starts on
// a row of the window from 0 to SETTINGS_LINE_LAST_Y (its 9 px, baseline included, on the screen); the others are not drawn.
static void accordion_draw(Canvas* canvas, SettingsAccordion* accordion, uint32_t block_y, uint32_t top) {
    for(uint32_t i = 0; i < accordion->line_count; i++) {
        const int32_t w = (int32_t)(block_y + (i * SETTINGS_LINE_H)) - (int32_t)top; // the row of the window the line starts on
        if(w < 0) continue;
        if(w > (int32_t)SETTINGS_LINE_LAST_Y) break;
        accordion_draw_line(canvas, accordion, i, LIST_TOP + w);
    }
}

// ---- the disclaimer at the head of the list and the note of the GPS row, laid out once per language by the GUI thread ----

typedef struct {
    Canvas* canvas;
    char piece[96]; // a slice of the note being measured (the longest note of any language is shorter)
} NoteMeasure;

static uint32_t note_measure(const char* text, size_t len, void* context) {
    NoteMeasure* measure = context;
    if(len >= sizeof(measure->piece)) return UINT32_MAX;
    memcpy(measure->piece, text, len);
    measure->piece[len] = '\0';
    return canvas_string_width(measure->canvas, measure->piece);
}

static void note_layout(Canvas* canvas, SettingsNote* note, VpLanguage language, const char* text, uint32_t width) {
    if(note->laid_out && (note->language == language)) return;
    NoteMeasure measure = {.canvas = canvas};
    canvas_set_font(canvas, FontSecondary);
    note->count = (uint8_t)vp_wrap_text(text, note_measure, &measure, width, note->lines, SETTINGS_SHORT_BLOCK_LINES);
    note->language = language;
    note->laid_out = true;
}

// The lines of a note (`str`, from x `x`, at list pixel `block_y`) that are whole in the window from `top`.
static void note_draw(Canvas* canvas, const SettingsNote* note, const char* text, int32_t x, uint32_t block_y, uint32_t top) {
    char line[64];
    canvas_set_font(canvas, FontSecondary);
    for(uint32_t i = 0; i < note->count; i++) {
        const int32_t w = (int32_t)(block_y + (i * SETTINGS_LINE_H)) - (int32_t)top;
        if(w < 0) continue;
        if(w > (int32_t)SETTINGS_LINE_LAST_Y) break;
        size_t len = note->lines[i].len;
        if(len >= sizeof(line)) len = sizeof(line) - 1U;
        memcpy(line, &text[note->lines[i].start], len);
        line[len] = '\0';
        canvas_draw_str(canvas, x, LIST_TOP + w + TEXT_BASE_DY, line);
    }
}

// "n/N": the position of the selected row among the visible rows, counted from 1.
static const char* settings_position(uint32_t position, uint32_t visible, char* text, size_t cap) {
    char digits[10];
    size_t at = vp_u32_to_dec(position + 1U, digits);
    if(at + 4U > cap) return "";
    memcpy(text, digits, at);
    text[at++] = '/';
    const size_t total = vp_u32_to_dec(visible, digits);
    if(at + total + 1U > cap) return "";
    memcpy(&text[at], digits, total);
    text[at + total] = '\0';
    return text;
}

void vp_settings_draw(Canvas* canvas, SettingsModel* model) {
    char text[SETTINGS_TEXT_CHARS];
    SettingsItem rows[SettingsItemCount];
    uint16_t row_y[SettingsItemCount];
    const SettingsValues* values = &model->values;
    SettingsAccordion* accordion = model->accordion;
    if(accordion != NULL) accordion_layout(canvas, accordion);
    const SettingsItem open = (accordion != NULL) ? accordion->item : SettingsItemCount;
    model->blocks.about = (open == SettingsItemAbout) ? accordion->line_count : 0U; // the keys read the count from here
    model->blocks.report = (open == SettingsItemReadReports) ? accordion->line_count : 0U;
    note_layout(canvas, &model->head, values->language, vp_str(values->language, VpStrDisclaimer), SETTINGS_HEAD_W);
    model->blocks.head = model->head.count;
    note_layout(canvas, &model->gps_note, values->language, vp_str(values->language, VpStrGpsNote), SETTINGS_NOTE_W);
    char custom_text[SETTINGS_CUSTOM_NOTE_CHARS];
    vp_settings_custom_note(values, custom_text, sizeof(custom_text));
    if(strcmp(custom_text, model->custom_text) != 0) { // a new file, a new state: laid out again
        memcpy(model->custom_text, custom_text, sizeof(custom_text));
        model->custom_note.laid_out = false;
    }
    note_layout(canvas, &model->custom_note, values->language, model->custom_text, SETTINGS_NOTE_W);
    model->blocks.custom_note = model->custom_note.count;
    model->blocks.gps_note = values->gps_locked ? model->gps_note.count : 0U; // the note only while the row is locked
    SettingsNav nav = model->nav;
    (void)vp_settings_nav_move(&nav, values, &model->blocks, 0, false); // a hidden or out-of-range selection is drawn on its nearest visible row
    uint32_t total = 0;
    const uint32_t visible = vp_settings_layout(values, &model->blocks, rows, row_y, &total);
    uint32_t ignored = 0;
    const uint32_t position = vp_settings_nav_position(&nav, values, &ignored);

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    note_draw(canvas, &model->head, vp_str(values->language, VpStrDisclaimer), SETTINGS_HEAD_X, 0U, nav.top);
    for(uint32_t at = 0; at < visible; at++) {
        // A row is drawn only whole (a cut control is no control): the window always holds the selected row whole.
        const int32_t y = LIST_TOP + (int32_t)row_y[at] - (int32_t)nav.top;
        if((y >= LIST_TOP) && (y + ROW_H - 1 <= SCREEN_BOTTOM)) settings_draw_row(canvas, model, rows[at], y, at == position, text, sizeof(text));
        if((accordion != NULL) && (rows[at] == open)) accordion_draw(canvas, accordion, row_y[at] + SETTINGS_ROW_H, nav.top);
        if((rows[at] == SettingsItemGps) && values->gps_locked) {
            note_draw(canvas, &model->gps_note, vp_str(values->language, VpStrGpsNote), SETTINGS_NOTE_X, row_y[at] + SETTINGS_ROW_H, nav.top);
        }
        if(rows[at] == SettingsItemCustomFile) {
            note_draw(canvas, &model->custom_note, model->custom_text, SETTINGS_NOTE_X, row_y[at] + SETTINGS_ROW_H, nav.top);
        }
    }
    if((model->nfc != SettingsNfcOff) && (nav.selected == SettingsItemReadReports)) {
        vp_widget_header_note(canvas, vp_str(values->language, VpStrNfcTouch), model->nfc_text ? "TXT" : "NFC", (model->nfc == SettingsNfcRead) ? &I_h_read : &I_h_nfc);
    } else {
        vp_widget_header(canvas, vp_str(values->language, VpStrSettingsTitle), settings_position(position, visible, text, sizeof(text)));
    }
    vp_widget_scrollbar(canvas, SCROLL_TOP, SCROLL_H, nav.top, SETTINGS_WINDOW_H, total);
}
