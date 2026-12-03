/**
 * vp_telemetry.h - the live telemetry of the radar screen (1.2): the confirmed events of the session per band and the last hit
 *
 * Layer: 0 (core, pure: no Furi, no allocation)
 *
 * WHAT IS COUNTED. 2.1: one event = one TRANSMISSION (core/vp_txtrack.h), the same moment the session log writes its "Alert"
 * line: the channels it lights, the confirmations again after a TDMA gap and the re-alerts of the detector ("Still active") are no
 * new event; they only keep the LAST bar on the transmission (vp_telemetry_touch). platform/vp_state.c adds the event to these counters
 * (vp_state_record_hit, under state_lock). A downlink is never judged by the detector (the modes watch uplinks and PMR);
 * a downlink carrier is confirmed by the discovery of the full calibration (DISCOVER_CONFIRM windows), and each
 * such confirmation is one TETRA DL event (a "Base station" line of the log). So, for one session:
 *   events_tetra_ul = the Alert lines of the uplinks (2.1: one per transmission, no data band any more)
 *   events_pmr      = the Alert lines of PMR446
 *   events_tetra_dl = the Base station lines
 * The counters saturate at 65535 (never wrap) and are cleared only when a session starts (the app starts).
 *
 * THE LAST HIT. The frequency, the RSSI peak, the band and the tick of the latest event of any band. It stays until the next
 * event replaces it: the radar keeps showing it while the scan has long moved on.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/vp_channels.h"

typedef enum {
    VpHitNone = 0, // no event yet: the LAST bar reads "---"
    VpHitTetraUl, // a TETRA uplink (2.1: every one, there is no data band any more)
    VpHitTetraDl, // a TETRA downlink carrier (a base station), confirmed by the discovery of a full calibration
    VpHitPmr, // a PMR446 channel
    VpHitBandCount,
} VpHitBand;

typedef struct {
    uint16_t events_tetra_ul;
    uint16_t events_tetra_dl;
    uint16_t events_pmr;
    uint32_t last_hit_freq_hz; // 0 until the first event
    int16_t last_hit_rssi_dbm; // the peak of the window that confirmed it
    VpHitBand last_hit_band; // VpHitNone until the first event
    uint32_t last_hit_tick; // the Furi tick of the event (wrap-safe arithmetic only)
} VpTelemetry;

#define VP_COUNT_TEXT_CHARS 4U // the longest count text ("999", "65k") plus the terminator

// Clears the counters and the last hit (the start of a session).
void vp_telemetry_reset(VpTelemetry* telemetry);

// The band of an event on `freq_hz` of a channel of `kind`: DATA is decided by the band of the frequency (vp_signal_class),
// never by a list. A kind out of range gives VpHitNone.
VpHitBand vp_hit_band(ChannelKind kind, uint32_t freq_hz);

// Adds one event of `band` and makes it the last hit. False (nothing changed) for VpHitNone or a band out of range.
// The RSSI is clamped to the range of an int16_t.
bool vp_telemetry_record(VpTelemetry* telemetry, VpHitBand band, uint32_t freq_hz, int32_t rssi_dbm, uint32_t tick);

// 2.1: the transmission that is on moved to `freq_hz` or is still on: the last hit follows it, no counter moves (nothing for VpHitNone).
void vp_telemetry_touch(VpTelemetry* telemetry, VpHitBand band, uint32_t freq_hz, int32_t rssi_dbm, uint32_t tick);

// The counter of `band` (0 for VpHitNone or a band out of range).
uint16_t vp_telemetry_count(const VpTelemetry* telemetry, VpHitBand band);

// The name of a band in the logs: "TETRA UL", "TETRA DL", "PMR"; "NONE" without a band (the alert
// line of the radio worker, "ALERT <name> <Hz> Hz, peak <dBm> dBm"). The radar draws the tags of the bands as glyphs (images/t_*).
const char* vp_hit_band_name(VpHitBand band);

// The text of a counter on its pill (at most 3 characters): exact up to 999, then whole thousands, rounded down: "1k" .. "65k".
// The exact numbers are in the report. `cap` >= VP_COUNT_TEXT_CHARS; a smaller buffer gets "" (or nothing when cap is 0).
void vp_telemetry_count_text(uint16_t count, char* out, size_t cap);

// True while the last hit is younger than `hot_ticks` (wrap-safe). False before the first hit.
bool vp_telemetry_hot(const VpTelemetry* telemetry, uint32_t now, uint32_t hot_ticks);
