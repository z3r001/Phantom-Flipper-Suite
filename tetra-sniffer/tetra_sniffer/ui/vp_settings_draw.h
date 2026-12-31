/**
 * vp_settings_draw.h - the picture of the settings screen (Classic iOS in 1 bit; the About accordion)
 *
 * Layer: 3 (ui)
 * Screen 128 x 64:  header bar (black, rounded)                       y  0 .. 11   title + position "n/N" (N: the visible rows)
 *                   the list, SETTINGS_WINDOW_H px of it from nav.top   y 12 .. 62   rows of 17 px: icon 12 x 12 | label | control
 *                   scroll bar                                          x 125 .. 127
 * A row: the icon at x 3, the label (FontSecondary) at x 18, the control right aligned at x 118 (its shadow at 119). The
 * selected row is framed (rounded, x 0 .. 121) with a 1 px shadow. The control of a row follows its kind
 * (core/vp_settings_rows.h): a switch for the booleans, a segmented pill for a value to choose, a button for an action
 * (its glyph, or a count for a moment), a level indicator for a noise floor, an icon and a name for the
 * antenna, a chevron for a row that opens over a text, About and Read Reports (">" closed, "v" open).
 * The list is measured in pixels (core/vp_settings_nav.h). The open accordion's text lies under its row: lines of 9 px
 * (FontSecondary) from x 6, a guide line at x 2 along them, a heading inverted, a rule dotted. The lines are wrapped to the
 * real width of the font by the GUI thread, once per content (the canvas is the only thing that knows the width of a string),
 * and the count is kept in the model, where the keys read it. A row and a line of text are drawn only whole: what the window
 * cuts is left blank.
 */
#pragma once

#include <gui/gui.h>

#include "core/vp_about.h"
#include "core/vp_settings_nav.h"
#include "core/vp_settings_rows.h"
#include "core/vp_text.h"
#include "platform/vp_reports.h"

#define ACCORDION_PIECE_CHARS 128U // a line, or a slice of a block being measured, NUL terminated for the canvas

// The open accordion (heap, only while it is open: about 2.5 KB). The main thread builds `content` when it opens and again when
// the language changes (both under the model's lock, laid_out = false); the GUI thread lays it out in the draw callback (the
// model is locked by the view then) and keeps the count of lines in SettingsModel.blocks.about.
typedef struct {
    SettingsItem item; // the row it is open under: About or Read Reports
    VpReportPlace report; // Read Reports: which one is shown
    VpSysInfo info; // the facts read when it opened (a new language builds the text again from the same facts)
    VpLanguage language; // the language of `content`
    AboutAccordionText content;
    bool laid_out;
    uint8_t line_count;
    VpWrapLine lines[SETTINGS_BLOCK_LINES_MAX]; // start: in content.text; a rule is a line of length 0
    uint8_t line_kind[SETTINGS_BLOCK_LINES_MAX]; // AboutBlockKind of each line
    char piece[ACCORDION_PIECE_CHARS]; // GUI thread scratch
} SettingsAccordion;

// A short text of the list, laid out by the GUI thread in the language of the screens (again when it changes): its lines are
// slices of the text of core/vp_lang.c (or of the language pack). Two of them: the disclaimer at the head of the list, above the
// first row ("Disclaimer: Works best with an external dev board and external antenna.", from x 3 to the frame's edge), and the note
// under the GPS row while that row is locked (it needs a dev board; under its label). No language
// needs more than SETTINGS_SHORT_BLOCK_LINES lines (the tests see to it).
#define SETTINGS_NOTE_X 18 // under the label of its row
#define SETTINGS_NOTE_W 100U // to the right edge of the controls (x 118)
#define SETTINGS_HEAD_X 3
#define SETTINGS_HEAD_W 118U // x 3 .. 120: inside the frame of a selected row (x 0 .. 121)
// The note of the Custom File row: a name (MELODY_NAME_CHARS), " - " and the longest reason of any language.
#define SETTINGS_CUSTOM_NOTE_CHARS 72U
typedef struct {
    bool laid_out;
    VpLanguage language;
    uint8_t count;
    VpWrapLine lines[SETTINGS_SHORT_BLOCK_LINES];
} SettingsNote;

// The NFC tag of the open report, in the bar at the top.
typedef enum {
    SettingsNfcOff = 0, // no report is open, or the tag could not start
    SettingsNfcWaiting, // for a phone
    SettingsNfcRead, // one has read the report
} SettingsNfc;

// The model of the settings view: what the selection is, a copy of the values (no pointer into the app's state), the lines of
// the blocks of text, the note of the GPS row and the open accordion (NULL while it is closed).
typedef struct {
    SettingsNav nav;
    SettingsValues values;
    SettingsBlocks blocks;
    SettingsNote head; // the disclaimer above the first row
    SettingsNote gps_note;
    SettingsNote custom_note; // under the Custom File row: the full name of the file, or why there is none / it is not played
    char custom_text[SETTINGS_CUSTOM_NOTE_CHARS]; // the text of custom_note (built from `values` by the GUI thread at each frame)
    SettingsAccordion* accordion;
    SettingsNfc nfc;
    bool nfc_text; // the tag holds the plain text, not the link
} SettingsModel;

// Draws the whole screen from `model` alone (no lock, no state): the GUI thread calls it with the model locked by the view. It
// lays the open accordion out when its content is new and writes the count of its lines into model->blocks.
void vp_settings_draw(Canvas* canvas, SettingsModel* model);
