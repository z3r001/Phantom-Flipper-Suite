/**
 * vp_radio_log.h - what the radio worker writes in the session log (2.0, core/vp_csvlog.h): the events of the scan
 *
 * Layer: 2 (workers)
 * Called by the radio thread only (the worker and its calibration): the state below is private to that thread, no lock. It
 * turns the events of the scan into lines of the log (platform/vp_csvlog_file.c): the start and the end of the session, the
 * noise floors and the base stations of a calibration, the first alert of an activity, its re-alerts and its end (with its
 * duration and its peak), the carriers the watchdog mutes and releases, a change of mode, a failover of the radio. 2.1: an activity is
 * a TRANSMISSION (core/vp_txtrack.h), not a channel: one "Alert" line when it begins, a "Still active" line when the detector
 * re-announces its anchor, one "Activity ended" line (or the "Carrier muted" line that ends it) on its centre. With the log switched
 * off (Settings) nothing is written; the totals of the last line ("alerts: A, ended: E, lines lost: L") count the lines of the file.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/vp_channels.h"
#include "core/vp_config.h"
#include "core/vp_lang.h"
#include "core/vp_nmea.h"
#include "core/vp_txtrack.h"
#include "core/vp_watchdog.h"
#include "platform/vp_csvlog_file.h"

// The session begins (`start_tick` = the session's furi_get_tick(), `start` its RTC or NULL, `random` for a name without a clock).
void vp_radio_log_begin(VpSessionLog* log, uint32_t start_tick, const VpDateTime* start, uint32_t random);

// Each pass of the worker: the switch of the log, the mode, the language, the radio in use. The first pass with the log on
// writes the first line of the file ("Session start"); a log switched off writes what waits and frees its buffer (switched on
// again, its lines go on in the same file); a new mode is a "Mode change" line.
void vp_radio_log_context(VpSessionLog* log, bool on, AppMode mode, VpLanguage language, bool external_radio);

// 2.0, each pass of the worker: the position of the GPS for the lines that follow (NULL: no fix, the columns stay empty).
void vp_radio_log_position(VpSessionLog* log, const VpGpsFix* fix);

// 2.1: the first alert of a transmission ("Alert", `first`) or a re-alert of it ("Still active") on `pick`, its centre. False = the log
// is off, nothing was written (the transmission then gets no "Activity ended" line).
bool vp_radio_log_alert(VpSessionLog* log, const ChannelPick* pick, bool first, int32_t peak_dbm, int32_t threshold_dbm);

// 2.1: a transmission ended: its "Activity ended" line (its centre, its duration, its peak), when its "Alert" line was written.
void vp_radio_log_ended(VpSessionLog* log, const VpTxSession* tx);

// The watchdog muted or released `pick`. A mute that ended a transmission (`ended`, NULL for none) carries its duration and its peak.
void vp_radio_log_watchdog(VpSessionLog* log, const ChannelPick* pick, WatchdogEvent event, int32_t peak_dbm, const VpTxSession* ended);

// A calibration: the floor of one band; a base station it confirmed (a downlink carrier); the uplinks it saved.
void vp_radio_log_floor(VpSessionLog* log, ChannelKind kind, int32_t floor_dbm);
void vp_radio_log_base_station(VpSessionLog* log, uint32_t downlink_hz, int32_t peak_dbm, int32_t threshold_dbm);
void vp_radio_log_discovery(VpSessionLog* log, uint32_t added, uint32_t total);

// The external module was lost: the internal radio goes on.
void vp_radio_log_failover(VpSessionLog* log);

// Writes what waits when CSVLOG_FLUSH_MS have passed (every pass of the worker).
void vp_radio_log_tick(VpSessionLog* log);

// The last line of the session (its totals), then everything is written and the buffer freed.
// 2.2: Clear Reports: the log of the session starts over (nothing written yet; its first line waits for the next alert).
void vp_radio_log_restart(VpSessionLog* log);

void vp_radio_log_end(VpSessionLog* log);
