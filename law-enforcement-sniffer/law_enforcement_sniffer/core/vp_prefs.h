/**
 * vp_prefs.h - every choice of the owner that survives a restart: the settings of the radar, the warnings, the session log, the
 *              GPS, the debug trace, the language, the automatic full scan, the automatic recalibration and the custom melody
 *
 * Layer: 0 (core, pure)
 * The text of settings.cfg, next to uplink.cfg in the app's data folder (the file I/O is in platform/vp_storage.c). 2.2: the app writes
 * EVERY key, each under a comment that lists its valid values, so the file can be edited by hand (vp_prefs_format):
 *     VPS1
 *     # language: en, ro, de, ...
 *     language=en
 *     ...
 *     auto_scan=off
 *     auto_calibration=off
 *     sound_type=builtin
 *     custom_file=sirens/ro/yelp.csv
 * A separate file, so that "Clear uplink list" (which deletes uplink.cfg) keeps the language, and a damaged uplink list keeps
 * the preferences.
 * 2.2, the parser takes a file edited on any device as it is: a UTF-8 byte order mark, "\n" or "\r\n", blanks around the key, the "="
 * and the value, empty lines, "#" comments on a line of their own or after a value, keys in any order and in any case (on / ON / On).
 * A line that is not understood (no "=", an unknown key, a value out of its range) is skipped and counted and changes nothing else; a
 * later line of the same key wins; a key that is missing keeps its default. The magic line VPS1 is written first; a file without it
 * (deleted by hand) is read all the same, and a file of which no line is understood gives the defaults.
 * 2.1: the live state is mirrored into these fields by vp_state_sync_prefs_locked and written by the radio worker after every change.
 * The keys of the removed Custom band and siren sound (custom, custom_source, custom_start, custom_end, siren_tone, sound_mode, wav_*)
 * and of the removed Remember Mode (remember_mode: the mode is always kept now) are read and dropped without a complaint, "saved_mode"
 * of 2.0 is the same as "mode", and saved_mode=custom reads as hybrid: a settings.cfg of 1.x / 2.0 loads as it is.
 * The custom melody: sound_type=builtin|custom and custom_file=<a path relative to MELODY_DIR that vp_melody_path_ok accepts> (2.2:
 * up to MELODY_DEPTH_MAX folders deep; an absolute path, "..", a wrong extension is a skipped line).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/vp_channels.h"
#include "core/vp_detect.h"
#include "core/vp_lang.h"
#include "core/vp_melody.h"
#include "core/vp_siren.h"

#define PREFS_MAGIC_LINE "VPS1"
#define PREFS_TEXT_MAX   1792U // 2.2: the formatted file: the magic line, fifteen keys and their comments (the longest image is checked by the tests)

// 2.1: the automatic full scan (the calibration of BACK short): its period. The order is the order of the values of the row.
typedef enum {
    AutoScanOff = 0,
    AutoScan30,
    AutoScan60,
    AutoScan90,
    AutoScanCount,
} VpAutoScan;

// 2.2: the automatic recalibration: a quick calibration (the noise floors, the uplink list kept) every N minutes of scanning.
typedef enum {
    AutoCalOff = 0,
    AutoCal5,
    AutoCal20,
    AutoCal40,
    AutoCal60,
    AutoCal120,
    AutoCal180,
    AutoCalCount,
} VpAutoCal;

typedef struct {
    VpLanguage language;
    bool csv_log; // 2.0: the session log on the card (platform/vp_csvlog_file.h)
    bool debug_trace; // 2.0: the run trace trace.txt (platform/vp_diag.c); lastrun.txt is written either way
    bool gps; // 2.0: the GPS module on the USART of the GPIO header (workers/vp_gps.c runs only while this is on)
    AppMode mode; // 2.1: the mode of the radar, kept at every change (2.0: only while Remember Mode was on)
    ThresholdMode threshold_mode; // 2.1: Auto or Manual
    uint8_t sensitivity; // 2.1: SENSITIVITY_MIN .. SENSITIVITY_MAX
    int8_t manual_dbm; // 2.1: MANUAL_THRESHOLD_MIN .. MANUAL_THRESHOLD_MAX
    bool muted; // 2.1: the alerts are muted
    bool stealth; // 2.1: no LED, no vibration, no sound, backlight off
    SirenLevel siren_level; // 2.1: the volume of the siren
    VpAutoScan auto_scan; // 2.1: the period of the automatic full scan
    VpAutoCal auto_calibration; // 2.2: the period of the automatic quick calibration
    bool custom_sound; // sound_type=custom: the siren plays the melody of custom_file (when it is valid); builtin otherwise
    char custom_file[MELODY_PATH_CHARS]; // 2.2: the path of the chosen melody relative to MELODY_DIR ("" = none chosen yet: the first file)
} VpPrefs;

typedef struct {
    bool header_ok; // 2.2: the file is a settings file: its magic line was there, or at least one line was understood
    uint32_t accepted; // lines that set a preference
    uint32_t skipped; // lines that were not understood
} VpPrefsParse;

void vp_prefs_default(VpPrefs* prefs);

// The file image (not NUL terminated); returns its length, 0 when `cap` is too small.
size_t vp_prefs_format(const VpPrefs* prefs, char* buf, size_t cap);

// Fills `prefs` from a file image: the defaults first, then every line that is understood.
VpPrefsParse vp_prefs_parse(const char* buf, size_t len, VpPrefs* prefs);

// 2.1: the mode of a start: the last one chosen (MODE_AT_START, Hybrid, when the value is not a mode).
AppMode vp_prefs_start_mode(const VpPrefs* prefs);

// 2.1: the period of an automatic full scan in ms (0 = Off, also for a value out of range).
uint32_t vp_auto_scan_period_ms(VpAutoScan period);

// 2.2: the period of the automatic quick calibration in ms (0 = Off, also for a value out of range).
uint32_t vp_auto_cal_period_ms(VpAutoCal period);
