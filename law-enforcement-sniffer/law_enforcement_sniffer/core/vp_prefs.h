/**
 * vp_prefs.h - every choice of the owner that survives a restart: the settings of the radar, the warnings, the session log, the
 *              GPS, the debug trace, the language and the automatic full scan
 *
 * Layer: 0 (core, pure)
 * The text of settings.cfg, next to uplink.cfg in the app's data folder (the file I/O is in platform/vp_storage.c):
 *     VPS1
 *     language=en
 *     csv_log=on
 *     debug_trace=off
 *     gps=off
 *     mode=hybrid
 *     threshold=auto
 *     sensitivity=14
 *     manual_dbm=-80
 *     mute=off
 *     stealth=off
 *     siren=mid
 *     auto_scan=off
 * A separate file, so that "Clear uplink list" (which deletes uplink.cfg) keeps the language, and a damaged uplink list keeps
 * the preferences. The parser is tolerant: a missing file or a file without the magic line gives the defaults (English, the
 * session log on, the debug trace off, Hybrid, Auto threshold, the default sensitivity, the alerts and the siren on, the GPS off,
 * its USART stays free, no automatic scan); after the magic line, a line that is not "key=value", an unknown key or an unknown value
 * (a number out of its range included) is skipped and counted, everything else is kept (a later line of the same key wins). Lines
 * may end in "\n" or "\r\n"; "#" starts a comment.
 * 2.1: every row of the settings screen that holds a value is kept: the live state is mirrored into these fields by
 * vp_state_sync_prefs_locked and written by the radio worker after every change. The keys of the removed Custom band and siren sound
 * (custom*, siren_tone, sound_mode, wav_*) and of the removed Remember Mode (remember_mode: the mode is always kept now) are read and
 * dropped without a complaint, "saved_mode" of 2.0 is the same as "mode", and saved_mode=custom reads as hybrid: a settings.cfg of
 * 1.x / 2.0 loads as it is, the next save leaves the retired keys out.
 * The custom melody: sound_type=builtin|custom and custom_file=<a base name that vp_melody_name_ok accepts> (a path, "..", a wrong
 * extension is a skipped line). A file without them loads as builtin with no file chosen.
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
#define PREFS_TEXT_MAX   320U // the formatted file: the magic line and fourteen keys (the longest image is about 260 bytes)

// 2.1: the automatic full scan (the calibration of BACK long): its period. The order is the order of the values of the row.
typedef enum {
    AutoScanOff = 0,
    AutoScan30,
    AutoScan60,
    AutoScan90,
    AutoScanCount,
} VpAutoScan;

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
    bool custom_sound; // sound_type=custom: the siren plays the melody of custom_file (when it is valid); builtin otherwise
    char custom_file[MELODY_NAME_CHARS]; // the base name of the chosen melody in MELODY_DIR ("" = none chosen yet: the first file)
} VpPrefs;

typedef struct {
    bool header_ok; // the magic line was there (false: nothing was read, the defaults stay)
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
