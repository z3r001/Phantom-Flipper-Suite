/**
 * vp_detect.h - RSSI -> decision: thresholds, hysteresis state machine, calibration math
 *
 * Layer: 0 (core, pure)
 * Threshold derivation (AUTO = noise floor + margin, MANUAL = absolute), the per-channel
 * confirmation / hysteresis state machine, the median-based noise floor and the alert-style
 * policy. Time is passed in as ticks, so the state machines are deterministic on the host.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/vp_config.h"

typedef enum {
    ThresholdAuto = 0,
    ThresholdManual,
} ThresholdMode;

typedef enum {
    AlertStyleNone = 0, // stealth: nothing at all
    AlertStyleSilent, // muted: LED + screen, no vibration
    AlertStyleFull, // vibration + LED + screen
} AlertStyle;

// The state of one look (core/vp_look.h). The two ticks first and the flags in one byte: 12 B instead of 16, and 104 of them live in the
// app (100 uplink + 4 PMR). Only the radio worker reads and writes them, so no other thread shares the byte of the flags.
typedef struct {
    uint32_t last_alert_tick;
    uint32_t steady_since; // the tick since which it has been holding steady_dbm
    uint8_t confirm; // consecutive windows above the high threshold
    bool active : 1; // latched until the level drops under the low threshold
    bool baseline_set : 1; // its own resting level (see BASELINE_* in vp_config.h) is known
    uint8_t found : 2; // which of its channels the last transmission was on (vp_look_channel): the name of its carrier in the report
    int8_t baseline_dbm; // its typical level when nothing transmits
    int8_t steady_dbm; // the level it has been holding
} DetectState;
_Static_assert(sizeof(DetectState) == 12U, "DetectState must stay 12 bytes (104 of them live in the app)");

typedef enum {
    DetectNone = 0,
    DetectAlert, // confirmed (or re-confirmed after REALERT_MS)
    DetectRelease, // fell under the low threshold
} DetectEvent;

int32_t vp_threshold_high_dbm(
    ThresholdMode mode,
    int32_t noise_floor_dbm,
    uint8_t sensitivity,
    int32_t manual_dbm);
int32_t vp_threshold_low_dbm(int32_t high_dbm);
// How far over its resting level one look must rise at this sensitivity: BASELINE_MARGIN_DB, less when the owner asks for less.
int32_t vp_baseline_margin_db(uint8_t sensitivity);
// The threshold of ONE look: in AUTO the higher of the band threshold and (resting level + margin); in MANUAL, and before the look
// has a resting level, the band threshold itself.
int32_t vp_channel_threshold_dbm(const DetectState* state, ThresholdMode mode, int32_t band_high_dbm, int32_t margin_db);
// Feeds the peak of one window into the resting level of its look (`band_high_dbm`: the band threshold, for the first window).
// `adopt_ticks` = BASELINE_ADOPT_MS in ticks.
void vp_baseline_update(DetectState* state, int32_t peak_dbm, int32_t band_high_dbm, int32_t margin_db, uint32_t now, uint32_t adopt_ticks);
uint8_t vp_sensitivity_step(uint8_t current, int32_t direction);
// More sensitive = lower manual threshold.
int8_t vp_manual_threshold_step(int8_t current, int32_t direction);

// One window counts as "above" only with enough samples over the threshold.
bool vp_window_above(int32_t peak_dbm, uint32_t hits, int32_t high_dbm);

DetectEvent vp_detect_update(
    DetectState* state,
    bool above,
    bool below_low,
    uint8_t need,
    uint32_t now,
    uint32_t realert_ticks);
bool vp_detect_wants_dwell(const DetectState* state, bool above, uint8_t need);
// The scan leaves these channels: the next transmission on one of them is a new one. Their resting levels are kept.
void vp_detect_unlatch(DetectState* states, uint32_t count);

// The peak of a calibration window that measured nothing (the external synthesizer did not lock): below every RSSI
// (RSSI_MIN_DBM), it keeps its place in the array of a pass, never passes a threshold and never counts for a floor.
#define VP_PEAK_UNTUNED INT8_MIN

// Median of the `count` dBm values that are not VP_PEAK_UNTUNED (count <= MAX_FREQUENCIES). No such sample -> default floor.
int32_t vp_median_dbm(const int8_t* values, uint32_t count);
// How many of the `count` peaks were measured (are not VP_PEAK_UNTUNED).
uint32_t vp_peaks_measured(const int8_t* peaks, uint32_t count);
// Puts the strongest of every `group` neighbours in their place (CAL_FULL_UL_GROUP) and returns how many values are left. The last group
// may be shorter; a group in which nothing was measured stays VP_PEAK_UNTUNED.
uint32_t vp_peaks_group(int8_t* peaks, uint32_t count, uint32_t group);
// The filter is wider than a channel, so a carrier is heard on the channels beside its own too, a little weaker. True when neither
// neighbour of `peaks[index]` is louder: this one is a carrier's own channel, not its shadow.
bool vp_peak_is_own(const int8_t* peaks, uint32_t count, uint32_t index);
int8_t vp_noise_floor_from_peaks(const int8_t* peaks, uint32_t count);
// How many channels a calibration pass visits when it takes every `stride`-th one.
uint32_t vp_calibration_samples(uint32_t channels, uint32_t stride);

AlertStyle vp_alert_style(bool muted, bool stealth);

// "Extremely close": the window peak is at or above RSSI_EXTREME_THRESHOLD_DBM (inclusive).
bool vp_signal_is_extreme(int32_t peak_dbm);
// Siren decision: the signal must be extreme and either no siren has played since start-up or at
// least `cooldown_ticks` have passed since the previous one started (wrap-safe).
bool vp_siren_due(
    bool extreme,
    bool played_before,
    uint32_t now,
    uint32_t last_start,
    uint32_t cooldown_ticks);
