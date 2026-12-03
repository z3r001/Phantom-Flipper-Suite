/**
 * vp_csvlog.h - the session log on the SD card (2.0): one CSV line per event, written while the app runs
 *
 * Layer: 0 (core, pure)
 * 2.0 replaces the Markdown report of 0.9.1 .. 1.2. That report was built in RAM for the whole session (616 records of 48 B,
 * 29.6 KB of heap) and written at the exit or on request; with the 77.5 KB image of 1.2 in RAM it left the app 1.9 KB of heap
 * after the radio thread, and the start crashed (out of memory) on a device with 51.7 KB free at the entry point. The log keeps
 * nothing in RAM but the lines waiting for the next write (platform/vp_csvlog_file.c): every event is one line of the file.
 *
 * FORMAT (RFC 4180): UTF-8 with a byte order mark (so that a spreadsheet shows the diacritics), lines end in CRLF, fields are
 * separated by commas, a field that holds a comma, a double quote, a CR or a LF is quoted and its double quotes are doubled.
 * Numbers use a point for the decimals in every language. The 17 columns, the header in the language of the screens:
 *   Date (YYYY-MM-DD), Time (HH:MM:SS) of the RTC (empty without a valid clock), Uptime_s (since the session started, 0.1 s),
 *   Event, Band, Channel, Frequency_MHz (6 decimals: the exact Hz), RSSI_dBm, Threshold_dBm, Margin_dB (RSSI - threshold),
 *   Duration_s (the end of an activity: since its first alert), Radio (internal / external CC1101), Mode, Latitude, Longitude,
 *   Satellites (the GPS fix, empty without one), Detail (free text).
 * A field that does not apply to an event is empty, never zero.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/vp_channels.h"
#include "core/vp_datetime.h"
#include "core/vp_lang.h"

#define CSVLOG_COLUMNS   17U
#define CSVLOG_LINE_MAX  320U // one formatted line, CRLF included (the longest has a 96-byte detail; checked by the tests)
#define CSVLOG_HEADER_MAX 256U // the byte order mark and the header of any language, written at once (checked by the tests)
#define CSVLOG_DETAIL_MAX 96U // the detail text of one line, NUL included
#define CSVLOG_BOM       "\xEF\xBB\xBF"

typedef enum {
    VpLogSessionStart = 0, // detail: version, radio, language
    VpLogCalibration, // the noise floor of a band (RSSI column = the floor)
    VpLogBaseStation, // a downlink carrier confirmed by the full calibration (its uplink is saved)
    VpLogDiscovery, // the result of a full calibration (detail: the uplinks added)
    VpLogAlert, // a channel became active: the first alert of an activity
    VpLogStillActive, // the same activity, alerted again (ALERT_REALERT_MS)
    VpLogEnd, // the activity of a channel ended (Duration_s, RSSI = its peak)
    VpLogCarrierMuted, // 1.2: the continuous carrier watchdog muted a channel
    VpLogCarrierReleased, // ... and released it
    VpLogModeChange,
    VpLogFailover, // the external CC1101 was lost, the internal radio goes on
    VpLogSessionEnd, // detail: the totals of the session
    VpLogEventCount,
} VpLogEvent;

typedef struct {
    VpLogEvent event;
    bool has_time;
    VpDateTime when; // the RTC (has_time = valid)
    uint32_t uptime_ms;
    bool has_channel; // band, channel and frequency
    ChannelKind kind;
    uint32_t channel; // 1-based: the grid channel (DL / UL 1..200, PMR 1..16)
    uint32_t freq_hz;
    bool has_rssi;
    int32_t rssi_dbm;
    bool has_threshold; // Threshold_dBm and Margin_dB
    int32_t threshold_dbm;
    bool has_duration;
    uint32_t duration_ms;
    bool external_radio;
    AppMode mode;
    bool has_fix; // a GPS fix
    int32_t lat_e7; // degrees * 10^7
    int32_t lon_e7;
    uint8_t satellites;
    char detail[CSVLOG_DETAIL_MAX]; // "" = none
} VpLogRow;

// A row of `event` with every optional field off and an empty detail.
void vp_csvlog_row_init(VpLogRow* row, VpLogEvent event);

// The 1-based channel number of a frequency in its band (DL / UL grid 1..200, PMR 1..16); 0 when it is not on the grid.
uint32_t vp_csvlog_grid_channel(ChannelKind kind, uint32_t freq_hz);

// The header line (CRLF included, no BOM) in `language`; its length, 0 when `cap` is too small.
size_t vp_csvlog_header(VpLanguage language, char* buf, size_t cap);

// One line (CRLF included); its length, 0 when `cap` is too small (a line is never cut).
size_t vp_csvlog_line(VpLanguage language, const VpLogRow* row, char* buf, size_t cap);

// One RFC 4180 field: `text` as it is, or quoted with its double quotes doubled when it holds a comma, a double quote, a CR or
// a LF. Its length, 0 when `cap` is too small for it and a NUL (an empty text gives 0 and buf = "").
size_t vp_csvlog_field(const char* text, char* buf, size_t cap);

// The name of a band in `language` (UTF-8 with diacritics: the log is not shown on the screen).
const char* vp_csvlog_band_name(VpLanguage language, ChannelKind kind, uint32_t freq_hz);
#ifdef VP_HOST_TESTS
// Host tests only (2.0: not in the image): the name of an event in `language`.
const char* vp_csvlog_event_name(VpLanguage language, VpLogEvent event);
#endif
