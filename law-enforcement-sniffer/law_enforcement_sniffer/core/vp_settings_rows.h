/**
 * vp_settings_rows.h - the rows of the settings screen: their order, kind, values, texts and the effect of a key
 *
 * Layer: 0 (core, pure)
 * 1.2: the settings screen is a view of the app's own (ui/vp_view_settings.c, drawn by ui/vp_settings_draw.c): no firmware
 * list keeps rows any more. Everything that can be decided without a canvas is decided here, so the host tests reach it:
 *   - the order of the rows (SettingsItem) and the KIND of each one, which decides its control on the screen: a switch only
 *     for the real booleans, a segmented pill with < > for a value to choose, a button for an action, a telemetry badge
 *     for a measured noise floor, an icon for the antenna, two badges for RO / EN, a chevron for the About accordion;
 *   - the values of a row: how many, which one is current (SettingsValues, a copy of the state), the words it shows;
 *   - what LEFT / RIGHT / OK do to the selected row (vp_settings_effect): a new value, an action to run, the accordion;
 *   - (core/vp_settings_nav.h) the movement of the selection and of the window, in pixels (2.0: the accordion's text).
 * The labels come from core/vp_lang.c, in the language of the screens. Every label and value was measured with the
 * Flipper's fonts against the room its row leaves it, and the simulator draws every row, value and language again.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/vp_cc1101.h"
#include "core/vp_channels.h"
#include "core/vp_detect.h"
#include "core/vp_keys.h"
#include "core/vp_lang.h"
#include "core/vp_melody.h"
#include "core/vp_nmea.h"
#include "core/vp_prefs.h"
#include "core/vp_settings_text.h"

// Order = row order of the settings screen. Every row is always shown: the position indicator of the header counts them from 1.
// 2.2: five groups, the most used first, the rows that only inform last:
//   1. the radar (what is detected and how): Mode, Threshold, Sensitivity, Manual Level, Antenna, Auto Scan, Auto Calibration
//   2. the alerts and the sound: Mute Alerts, Stealth Mode, Siren Volume, Custom, Custom File
//   3. the actions on the data and the radio: Quick / Full Calibration, Clear Uplink List, Clear Reports
//   4. the log, the system, the language: CSV Log, GPS, Debug Trace, Safe Mode, Language, Reset Settings
//   5. read-only: Noise DL / UL / PMR and the About accordion, the LAST row (the disclaimer of the head stays above everything)
// The rows are always listed in the order of this enum (vp_settings_visible_rows, vp_settings_nav.c: nav_position_of).
typedef enum {
    SettingsItemMode = 0,
    SettingsItemThreshold,
    SettingsItemSensitivity,
    SettingsItemManual,
    SettingsItemAntenna, // read-only: the radio that measures (Internal / External), decided when the radio worker starts
    SettingsItemAutoScan, // 2.1: Off / 30 / 60 / 90 min (Off by default): the full calibration of BACK short, repeated by itself
    SettingsItemAutoCal, // 2.2: Off / 5 / 20 / 40 / 60 / 120 / 180 min (Off by default): a quick calibration, repeated by itself
    SettingsItemMute,
    SettingsItemStealth,
    SettingsItemSiren,
    SettingsItemCustom, // On / Off (Off by default): the siren and its preview play the melody of Custom File (when it is valid)
    SettingsItemCustomFile, // 2.2: a browser of sounds/: LEFT / RIGHT the previous / next entry ("n/N"), OK opens a folder or picks a file
    SettingsItemCalibrateQuick,
    SettingsItemCalibrateFull,
    SettingsItemClearList,
    SettingsItemClearReports, // 2.2: OK deletes every report of reports/; its button shows how many for a moment
    SettingsItemCsvLog, // 2.0: On / Off (On by default): the session log on the card (core/vp_csvlog.h), kept in settings.cfg
    SettingsItemGps, // 2.0: On / Off (Off by default): the GPS module on the USART (the log's position); a note under it: a dev board
    SettingsItemDebug, // On / Off: the debug trace on the card (trace.txt); 2.0: kept in settings.cfg, Off by default
    SettingsItemSafeMode, // On after a crash switched features off; OK (or LEFT) clears it, it cannot be switched on by hand
    SettingsItemLanguage, // the fourteen languages; every screen, the About accordion and the session log follow it
    SettingsItemResetSettings, // 2.2: OK ends the app, deletes settings.cfg and starts the app again with the defaults (uplink.cfg stays)
    SettingsItemNoiseDl, // read-only from here on
    SettingsItemNoiseUl,
    SettingsItemNoisePmr,
    // 2.0: the last row, "By Ciocanul lui Calin": the About accordion (the About screen of 1.x is gone). OK long, or OK three
    // times within ABOUT_TAP_WINDOW_MS, opens and closes it; open, its text (the facts of this build and of the Flipper, the
    // author) lies under the row and the list scrolls through it (core/vp_settings_nav.h). Back closes it.
    SettingsItemAbout,
    SettingsItemCount,
} SettingsItem;

typedef enum {
    SettingsKindChoice = 0, // a value to choose with LEFT / RIGHT: a segmented pill "< value >" (two-value rows also toggle on OK)
    SettingsKindSwitch, // a real boolean: a switch (OK toggles, LEFT = off, RIGHT = on)
    SettingsKindAction, // OK runs it: a button with its icon
    SettingsKindLevel, // read-only: a noise floor in dBm, a telemetry badge with a level indicator
    SettingsKindAntenna, // read-only: the icon of the radio that measures and its short name
    SettingsKindLanguage, // 2.0: the fourteen languages by their own names; LEFT / RIGHT pick, OK applies
    SettingsKindAbout, // 2.0: the About accordion: the emblem and a chevron, ">" closed and "v" open
    SettingsKindCount,
} SettingsKind;

#define SETTINGS_VISIBLE_ROWS 3U // rows on the screen at once (17 px each under the 12 px header)
#define SETTINGS_TEXT_CHARS   16U // the longest value text a row formats ("+20 dB", "-127"), terminator included
#define SETTINGS_RESET_DONE_MS 2500U // 2.2: the button of Clear Reports shows how many it deleted this long
#define ABOUT_TAP_WINDOW_MS   700U // 2.0: three short OK on the About row within this time open or close the accordion

// A copy of everything the rows show, taken from the shared state (and from the diagnostics: trace, safe mode).
typedef struct {
    VpLanguage language;
    VpLanguage language_pick; // 2.0: the language the Language row shows: LEFT / RIGHT move it, OK applies it (= language otherwise)
    AppMode mode;
    ThresholdMode threshold_mode;
    uint8_t sensitivity;
    int8_t manual_dbm;
    bool muted;
    bool stealth;
    VpAutoScan auto_scan; // 2.1
    VpAutoCal auto_calibration; // 2.2
    SirenLevel siren_level;
    bool csv_log; // 2.0: the session log is on
    bool csvlog_failed; // ... and its last write failed (no card, a full card): the row shows "SD!" by its switch
    bool gps; // 2.0: the GPS is switched on
    VpGpsStatus gps_status; // ... and what it does: Busy, "--", "..." or the satellites of its fix by its switch
    uint8_t gps_satellites;
    bool gps_locked; // 2.0: no dev board answered at the start (or safe mode): the GPS row is Off, ignores its keys and shows its note
    int8_t floors[KindCount];
    VpRadioSource antenna;
    bool trace_enabled;
    bool safe_mode;
    int32_t reports_cleared; // 2.2: Clear Reports ran a moment ago: how many it deleted (its button shows it); -1 otherwise
    VpMelodyChoice custom; // the Custom rows: the switch, the chosen file, the folder shown and the entry shown in it
} SettingsValues;

// The label of `which` in `language`, never NULL. A row out of range gives "?".
const char* vp_settings_label(SettingsItem which, VpLanguage language);

// The kind of a row (SettingsKindCount for a row out of range).
SettingsKind vp_settings_kind(SettingsItem which);

// How many values a row has: 1 for an action, a read-only row and the About accordion; 2 for a switch and Threshold.
uint8_t vp_settings_value_count(const SettingsValues* values, SettingsItem which);

// True when the row is on the screen now (2.1: every row of the list always is; kept so the callers do not change).
bool vp_settings_row_visible(const SettingsValues* values, SettingsItem which);

// The visible rows in order (at most SettingsItemCount): returns how many.
uint32_t vp_settings_visible_rows(const SettingsValues* values, SettingsItem* rows);

// The position of the current value of a row among its values (0 .. count - 1), from `values`.
uint8_t vp_settings_value_index(const SettingsValues* values, SettingsItem which);

// The words a row shows for its value in the language of `values`: the value of a pill ("Hibrid", "+6 dB", "-80"), the dBm
// of a noise floor ("-100"), the name of the antenna, the language name.
// A switch and a plain action show no words: "" (their value is the state of the switch, see vp_settings_value_index).
// Numbers are written into `scratch` (SETTINGS_TEXT_CHARS); the result is never NULL.
const char* vp_settings_value_text(const SettingsValues* values, SettingsItem which, char* scratch, size_t cap);

// The value text of a row whose value is `index` (the same words as vp_settings_value_text for that value). Used by the
// tests; an index out of range gives "". `values` gives the language.
const char* vp_settings_value_text_at(const SettingsValues* values, SettingsItem which, uint8_t index, char* scratch, size_t cap);

// The note under the Custom File row: the shown entry ("folder/" for a folder, ".." for the parent, the name of a file) and what OK does
// or why the file is not played; that the folder holds nothing. Written into `out` (at most `cap` bytes, always terminated).
void vp_settings_custom_note(const SettingsValues* values, char* out, size_t cap);
// True while the Custom File row shows anything but the file in use (LEFT / RIGHT moved, a folder was opened, OK has not applied it).
bool vp_settings_custom_browsing(const SettingsValues* values);

// 2.0: the readout of the GPS row by its switch: "" while it is off, "Busy" (another program holds the USART), "--" (nothing heard
// on the wire), "..." (sentences, no fix yet) or the satellites of its fix ("7").
const char* vp_settings_gps_text(const SettingsValues* values, char* scratch, size_t cap);



typedef enum {
    SettingsEffectNone = 0, // the key does nothing on this row
    SettingsEffectSet, // the row takes the value `index`
    SettingsEffectRun, // the action of the row runs (calibrations, Clear list, Reset Settings)
    SettingsEffectAboutTap, // 2.0: one short OK on the About row: the third within ABOUT_TAP_WINDOW_MS opens or closes it
    SettingsEffectAboutToggle, // 2.0: OK long on the About row: it opens or closes at once
    SettingsEffectClearSafeMode, // safe mode is switched off (it cannot be switched on by hand)
    SettingsEffectLanguagePick, // 2.0: the Language row shows the language at position `index` (nothing is applied yet)
    SettingsEffectLanguageApply, // 2.0: OK on the Language row: the language it shows becomes the language of the app
    SettingsEffectCustomFile, // the Custom File row shows the previous (index 0) / next (index 1) entry of the folder (a file is played)
    SettingsEffectCustomApply, // OK on the Custom File row: a folder opens, ".." goes up, a file becomes the siren's melody (or the error beep)
} SettingsEffectKind;

typedef struct {
    SettingsEffectKind kind;
    uint8_t index; // the new value (SettingsEffectSet)
} SettingsEffect;

// What LEFT / RIGHT / OK do on the row `which`, given the current values:
//   LEFT / RIGHT   the previous / next value; at the first / last one nothing (no wrap); a read-only row: nothing
//   OK             a two-value row (switch, Threshold) takes its other value; an action row runs; Safe Mode, when on,
//                  is cleared (LEFT does the same); the About row counts the tap (SettingsEffectAboutTap); other rows: nothing
//   OK long        the About row opens or closes (SettingsEffectAboutToggle); other rows: nothing
// Any other action gives SettingsEffectNone.
SettingsEffect vp_settings_effect(const SettingsValues* values, SettingsItem which, SettingsAction action);

// 2.0: the taps of the About row. vp_settings_about_tap() counts one short OK at `now_ms` and returns true on the third of three
// within ABOUT_TAP_WINDOW_MS (the count starts over then); a tap later than that window after the first starts a new count.
typedef struct {
    uint8_t count;
    uint32_t first_ms;
} SettingsTaps;

bool vp_settings_about_tap(SettingsTaps* taps, uint32_t now_ms);

// The level of a noise floor on its badge: 0 .. 4 bars (-120 dBm and below = 0, then one more bar every 10 dB, 4 from -80 dBm).
uint8_t vp_settings_level_bars(int32_t dbm);
