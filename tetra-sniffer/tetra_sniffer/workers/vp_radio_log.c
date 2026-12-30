#include "workers/vp_radio_log.h"

#include <furi.h>
#include <stdio.h>
#include <string.h>

#include "core/vp_csvlog.h"
#include "platform/vp_diag.h"

// A line of `event` with what every line carries: the RTC, the uptime, the radio, the mode.
static void log_start_row(const VpSessionLog* log, VpLogRow* row, VpLogEvent event) {
    vp_csvlog_row_init(row, event);
    row->has_time = vp_csvlog_clock(&row->when);
    row->uptime_ms = furi_get_tick() - log->session_tick;
    row->external_radio = log->external_radio;
    row->mode = log->mode;
    row->has_fix = log->has_fix; // the GPS position of the moment, on every line
    row->lat_e7 = log->lat_e7;
    row->lon_e7 = log->lon_e7;
    row->satellites = log->satellites;
}

// The language of the details: the file keeps the language of its first line.
static VpLanguage log_lang(const VpSessionLog* log) {
    return (log->file.created || (log->file.used > 0U)) ? log->file.language : log->language;
}

static void log_put(VpSessionLog* log, const VpLogRow* row) {
    if(log->on) (void)vp_csvlog_file_add(&log->file, row, log->language);
}

static void log_set_channel(VpLogRow* row, ChannelKind kind, uint32_t freq_hz) {
    row->has_channel = true;
    row->kind = kind;
    row->freq_hz = freq_hz;
    row->channel = vp_csvlog_grid_channel(kind, freq_hz);
}

// The first line of the events (no detail: neither the app nor the firmware API, the Radio, Mode and GPS columns say the rest).
static void log_session_start(VpSessionLog* log) {
    VpLogRow row;
    log_start_row(log, &row, VpLogSessionStart);
    log_put(log, &row);
}

void vp_radio_log_restart(VpSessionLog* log) {
    vp_csvlog_file_restart(&log->file);
    log->alerts = 0U;
    log->ended = 0U;
    if(log->on) log_session_start(log); // the first line of the next report, held until its first alert
}

void vp_radio_log_begin(VpSessionLog* log, uint32_t start_tick, const VpDateTime* start, uint32_t random) {
    log->session_tick = start_tick;
    log->on = false;
    log->context_known = false;
    log->mode = MODE_AT_START;
    log->language = VP_LANGUAGE_DEFAULT;
    log->external_radio = false;
    log->alerts = 0U;
    log->ended = 0U;
    vp_csvlog_file_begin(&log->file, start, random);
}

void vp_radio_log_context(VpSessionLog* log, bool on, AppMode mode, VpLanguage language, bool external_radio) {
    on = on && !vp_diag_quarantined(VpOpLog); // a run that died inside a write of the log: no log until safe mode is cleared
    if(log->on && !on) {
        vp_csvlog_file_end(&log->file); // switched off: what waits is written, the buffer freed
    }
    const bool switched_on = on && !log->on; // the first pass with the log on, or the switch turned on again
    const bool mode_changed = log->context_known && (mode != log->mode);
    log->on = on;
    log->context_known = true;
    log->mode = mode;
    log->language = language;
    log->external_radio = external_radio;
    if(switched_on && !log->file.created && (log->file.used == 0U)) {
        log_session_start(log); // the first line of the file, whenever the log starts writing one
    } else if(mode_changed) {
        VpLogRow row;
        log_start_row(log, &row, VpLogModeChange);
        log_put(log, &row);
    }
}

void vp_radio_log_position(VpSessionLog* log, const VpGpsFix* fix) {
    log->has_fix = (fix != NULL) && fix->valid;
    log->lat_e7 = log->has_fix ? fix->lat_e7 : 0;
    log->lon_e7 = log->has_fix ? fix->lon_e7 : 0;
    log->satellites = log->has_fix ? fix->satellites : 0U;
}

// The lines of a transmission (core/vp_txtrack.h). Nothing is written while the log is off: a transmission whose "Alert" line the log did
// not write (it began while the log was off) gets no "Activity ended" line either, so the totals of the last line match the file.
bool vp_radio_log_alert(VpSessionLog* log, const ChannelPick* pick, bool first, int32_t peak_dbm, int32_t threshold_dbm) {
    if(!log->on) return false;
    VpLogRow row;
    log_start_row(log, &row, first ? VpLogAlert : VpLogStillActive);
    if(first) {
        log->alerts++;
        vp_csvlog_file_arm(&log->file); // the report exists from the first alert on (with the lines that waited for it)
    }
    row.has_threshold = true;
    row.threshold_dbm = threshold_dbm;
    row.has_rssi = true;
    row.rssi_dbm = peak_dbm;
    log_set_channel(&row, pick->kind, pick->freq);
    log_put(log, &row);
    return true;
}

// The duration and the peak of a transmission that ended (its "Activity ended" line, or the "Carrier muted" line that ended it).
static void log_set_ended(VpSessionLog* log, VpLogRow* row, const VpTxSession* tx) {
    log->ended++;
    row->has_duration = true;
    row->duration_ms = tx->last_seen_tick - tx->start_tick; // from its first confirmation to its last window above a threshold
    row->has_rssi = true;
    row->rssi_dbm = tx->peak_dbm;
}

void vp_radio_log_ended(VpSessionLog* log, const VpTxSession* tx) {
    if(!log->on || (tx->line != VpTxLineWritten)) return;
    VpLogRow row;
    log_start_row(log, &row, VpLogEnd);
    log_set_ended(log, &row, tx);
    log_set_channel(&row, tx->center.kind, tx->center.freq);
    log_put(log, &row);
}

void vp_radio_log_watchdog(VpSessionLog* log, const ChannelPick* pick, WatchdogEvent event, int32_t peak_dbm, const VpTxSession* ended) {
    if(!log->on || (event == WatchdogEventNone)) return;
    VpLogRow row;
    log_start_row(log, &row, (event == WatchdogEventMuted) ? VpLogCarrierMuted : VpLogCarrierReleased);
    row.has_rssi = true;
    row.rssi_dbm = peak_dbm;
    // A muted carrier is no activity any more: the transmission it was ends on this line (its duration and its peak); no separate
    // "Activity ended" line is written for it.
    if((ended != NULL) && (ended->line == VpTxLineWritten)) {
        log_set_ended(log, &row, ended);
        if(peak_dbm > row.rssi_dbm) row.rssi_dbm = peak_dbm;
    }
    log_set_channel(&row, pick->kind, pick->freq);
    log_put(log, &row);
}

void vp_radio_log_floor(VpSessionLog* log, ChannelKind kind, int32_t floor_dbm) {
    static const char* const band[KindCount] = {"TETRA DL", "TETRA UL", "PMR446"};
    const char* name = ((uint32_t)kind < (uint32_t)KindCount) ? band[kind] : "?";
    VpLogRow row;
    log_start_row(log, &row, VpLogCalibration);
    row.has_rssi = true;
    row.rssi_dbm = floor_dbm; // the noise floor of the band
    if(log_lang(log) == VpLanguageRo) {
        snprintf(row.detail, sizeof(row.detail), "Podeaua de zgomot %s", name);
    } else {
        snprintf(row.detail, sizeof(row.detail), "%s noise floor", name);
    }
    log_put(log, &row);
}

void vp_radio_log_base_station(VpSessionLog* log, uint32_t downlink_hz, int32_t peak_dbm, int32_t threshold_dbm) {
    VpLogRow row;
    log_start_row(log, &row, VpLogBaseStation);
    log_set_channel(&row, KindDownlink, downlink_hz);
    row.has_rssi = true;
    row.rssi_dbm = peak_dbm;
    row.has_threshold = true;
    row.threshold_dbm = threshold_dbm;
    log_put(log, &row);
}

void vp_radio_log_discovery(VpSessionLog* log, uint32_t added, uint32_t total) {
    VpLogRow row;
    log_start_row(log, &row, VpLogDiscovery);
    if(log_lang(log) == VpLanguageRo) {
        snprintf(row.detail, sizeof(row.detail), "uplinkuri adăugate: %lu, în listă: %lu", added, total);
    } else {
        snprintf(row.detail, sizeof(row.detail), "uplinks added: %lu, in the list: %lu", added, total);
    }
    log_put(log, &row);
}

void vp_radio_log_failover(VpSessionLog* log) {
    log->external_radio = false;
    VpLogRow row;
    log_start_row(log, &row, VpLogFailover);
    log_put(log, &row);
}

void vp_radio_log_tick(VpSessionLog* log) {
    if(log->on) vp_csvlog_file_tick(&log->file, furi_get_tick());
}

void vp_radio_log_end(VpSessionLog* log) {
    VpLogRow row;
    log_start_row(log, &row, VpLogSessionEnd);
    if(log_lang(log) == VpLanguageRo) {
        snprintf(row.detail, sizeof(row.detail), "alerte: %lu, încheiate: %lu, linii pierdute: %lu", log->alerts, log->ended, log->file.lost);
    } else {
        snprintf(row.detail, sizeof(row.detail), "alerts: %lu, ended: %lu, lines lost: %lu", log->alerts, log->ended, log->file.lost);
    }
    log_put(log, &row);
    vp_csvlog_file_end(&log->file);
}
