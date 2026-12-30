/**
 * vp_csvlog_file.h - the session log on the card: its file, its buffer of waiting lines, its writes
 *
 * Layer: 1 (platform)
 * Used by the radio worker only (workers/vp_radio_log.c): no lock. The lines of core/vp_csvlog.c wait in a buffer of
 * CSVLOG_BUFFER bytes, on the heap only while the log is on, and reach the card when the buffer is nearly full, when
 * CSVLOG_FLUSH_MS have passed since the last write, and when the session ends. A write opens the file, appends, closes it: no
 * file stays open between two writes (a pulled card costs the lines of one write, never the file system). The file is created
 * only once the session had its first alert (vp_csvlog_file_arm): the lines before it (the start, the calibrations, the base
 * stations) wait in the buffer and reach the card with the alert; a session without an alert leaves no file (a full buffer before it
 * keeps the first lines and drops the later ones). The file starts with the byte order mark, CSVLOG_NOTE and the header, under a
 * name no other file has (an existing file is never overwritten). A failed write loses the lines it carried, counts
 * them, and the next one tries again; a write that was cut short is cut back to the last whole line (no half line in the file).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/vp_channels.h"
#include "core/vp_config.h"
#include "core/vp_csvlog.h"
#include "core/vp_datetime.h"
#include "core/vp_lang.h"

typedef struct {
    char* buffer; // CSVLOG_BUFFER bytes on the heap; NULL while nothing waits and the log is off
    size_t used;
    uint32_t waiting; // lines in the buffer
    uint32_t last_write_tick;
    bool armed; // the session had an alert: the waiting lines may reach the card (before it nothing is written)
    bool created; // the file of the session exists, with its BOM, the note and its header
    uint32_t bytes; // its size as this session wrote it (a longer file holds the tail of a cut write: it is cut back)
    bool failed; // the last write failed
    VpLanguage language; // the language of the file (decided by its first write)
    char base[CSVLOG_BASE_MAX]; // the name of the session without the extension: "2026-11-24_14-01-03"
    char name[CSVLOG_NAME_MAX]; // the name of the file once created: "2026-11-24_14-01-03.csv"
    uint32_t written; // lines on the card (the header not counted)
    uint32_t lost; // lines that never reached it
} VpCsvLogFile;

// The state of the session log the radio worker keeps (workers/vp_radio_log.c): the file and the context of the next lines (the
// duration and the peak of an "Activity ended" line come from the transmission, core/vp_txtrack.h). Here, next to the file, because it
// is a field of VineApp (platform/vp_state.h); only workers/vp_radio_log.c changes it.
typedef struct {
    VpCsvLogFile file;
    uint32_t session_tick; // furi_get_tick() when the session started (the Uptime_s column)
    bool on; // the log is switched on (Settings, settings.cfg)
    bool context_known; // mode and language below were set once (the first pass writes the session's first line)
    AppMode mode; // the mode scanned (the Mode column)
    VpLanguage language; // the language of the screens (the language of a new file)
    bool external_radio; // the Radio column
    bool has_fix; // the GPS has a position (the Latitude, Longitude and Satellites columns); empty without one
    int32_t lat_e7;
    int32_t lon_e7;
    uint8_t satellites;
    uint32_t alerts; // "Alert" lines (activities that began while the log was on), for the last line of the session
    uint32_t ended; // "Activity ended" lines and the activities a mute ended
} VpSessionLog;

// The RTC now; false when it holds no valid date (a Flipper whose clock was never set reads 2000-01-01).
bool vp_csvlog_clock(VpDateTime* now);

// A new session: the name comes from `start` (a valid clock), otherwise from `random`. Nothing is written yet.
void vp_csvlog_file_begin(VpCsvLogFile* log, const VpDateTime* start, uint32_t random);

// Queues one line (written by the next write; a full buffer is written first). `language` = the language of the screens: the
// file takes the one of its first line. Returns false when the line could not be formatted (counted as lost).
bool vp_csvlog_file_add(VpCsvLogFile* log, const VpLogRow* row, VpLanguage language);

// Writes what waits when CSVLOG_FLUSH_MS have passed since the last write (`now` = furi_get_tick()).
void vp_csvlog_file_tick(VpCsvLogFile* log, uint32_t now);

// Writes what waits now; false when the card refused it (the lines are lost and counted).
bool vp_csvlog_file_flush(VpCsvLogFile* log);

// Writes what waits and frees the buffer (the log is switched off, or the session ends). Nothing is written before the first alert.
void vp_csvlog_file_end(VpCsvLogFile* log);

// The session had its first alert: from now on the waiting lines are written (the file is created by the next write).
void vp_csvlog_file_arm(VpCsvLogFile* log);

// Clear Reports: the log of this session starts over (what waits is dropped, no file is known; the next alert creates one again
// under the same name). Nothing is written.
void vp_csvlog_file_restart(VpCsvLogFile* log);

// A report of REPORT_DIR: a file ending in ".csv" or ".tmp" (any case).
bool vp_csvlog_is_report(const char* name, size_t len);

// Deletes every report of REPORT_DIR (the .csv and .tmp files; the folder and any other file stay). Returns how many were deleted.
int32_t vp_csvlog_reports_clear(void);
