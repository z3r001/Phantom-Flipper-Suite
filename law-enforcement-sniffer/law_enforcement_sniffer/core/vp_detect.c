#include "core/vp_detect.h"
#include "core/vp_util.h"

// ---- thresholds and detection ----

// float dBm -> integer dBm, rounded half away from zero. Out of range and NaN inputs are
// handled before the float -> int cast (which would be undefined behavior for them).
int32_t vp_rssi_to_dbm(float rssi) {
    if(!(rssi > (float)RSSI_MIN_DBM)) return RSSI_MIN_DBM;
    if(rssi >= (float)RSSI_MAX_DBM) return RSSI_MAX_DBM;
    return (int32_t)(rssi - 0.5f);
}

int32_t vp_threshold_high_dbm(
    ThresholdMode mode,
    int32_t noise_floor_dbm,
    uint8_t sensitivity,
    int32_t manual_dbm) {
    if(mode == ThresholdManual) {
        return vp_clamp_i32(manual_dbm, MANUAL_THRESHOLD_MIN, MANUAL_THRESHOLD_MAX);
    }
    const int32_t margin =
        MARGIN_MAX_DB - vp_clamp_i32((int32_t)sensitivity, SENSITIVITY_MIN, SENSITIVITY_MAX);
    return vp_clamp_i32(noise_floor_dbm, NOISE_FLOOR_MIN, NOISE_FLOOR_MAX) + margin;
}

int32_t vp_threshold_low_dbm(int32_t high_dbm) {
    return high_dbm - HYSTERESIS_DB;
}

int32_t vp_channel_threshold_dbm(const DetectState* state, ThresholdMode mode, int32_t band_high_dbm) {
    if((state == NULL) || (mode == ThresholdManual) || !state->baseline_set) return band_high_dbm;
    const int32_t own = (int32_t)state->baseline_dbm + BASELINE_MARGIN_DB;
    return (own > band_high_dbm) ? own : band_high_dbm;
}

void vp_baseline_update(DetectState* state, int32_t peak_dbm, int32_t band_high_dbm, uint32_t now, uint32_t adopt_ticks) {
    if(state == NULL) return;
    const int32_t peak = vp_clamp_i32(peak_dbm, RSSI_MIN_DBM, RSSI_MAX_DBM);
    const int32_t capped = (peak > BASELINE_MAX_DBM) ? BASELINE_MAX_DBM : peak;
    if(!state->baseline_set) { // what is there when the channel is first seen is its background
        state->baseline_set = true;
        // ... unless it is far over the band threshold: then the band threshold judges it (and a steady one is adopted later).
        const int32_t neutral = vp_clamp_i32(band_high_dbm - BASELINE_MARGIN_DB, RSSI_MIN_DBM, BASELINE_MAX_DBM);
        state->baseline_dbm = (int8_t)((peak > band_high_dbm + BASELINE_FIRST_SPAN_DB) ? neutral : capped);
        state->steady_dbm = (int8_t)peak;
        state->steady_since = now;
        return;
    }
    // How long has the channel been holding one level?
    const int32_t drift = peak - (int32_t)state->steady_dbm;
    if((drift > BASELINE_STEADY_BAND_DB) || (drift < -BASELINE_STEADY_BAND_DB)) {
        state->steady_dbm = (int8_t)peak;
        state->steady_since = now;
    }
    const int32_t level = state->baseline_dbm;
    if(peak <= level + BASELINE_MARGIN_DB) {
        // Inside the margin (or below the level): the level follows the typical value, 1 dB per window.
        if(peak > level) state->baseline_dbm = (int8_t)(level + 1);
        if(peak < level) state->baseline_dbm = (int8_t)(level - 1);
    } else if(vp_ticks_elapsed(now, state->steady_since, adopt_ticks)) {
        // Above the margin and unchanged for the whole adoption time: a carrier that never changes is background.
        state->baseline_dbm = state->steady_dbm; // capped below: a strong signal is never background
    }
    if(state->baseline_dbm > BASELINE_MAX_DBM) state->baseline_dbm = BASELINE_MAX_DBM;
}

uint8_t vp_sensitivity_step(uint8_t current, int32_t direction) {
    return (uint8_t)vp_clamp_i32(
        (int32_t)current + direction, SENSITIVITY_MIN, SENSITIVITY_MAX);
}

// More sensitive = lower manual threshold.
int8_t vp_manual_threshold_step(int8_t current, int32_t direction) {
    return (int8_t)vp_clamp_i32(
        (int32_t)current - direction, MANUAL_THRESHOLD_MIN, MANUAL_THRESHOLD_MAX);
}

// One window counts as "above" only with enough samples over the threshold, which
// rejects single noise spikes.
bool vp_window_above(int32_t peak_dbm, uint32_t hits, int32_t high_dbm) {
    return (hits >= MIN_HITS) && (peak_dbm > high_dbm);
}

// Per-channel hysteresis + confirmation state machine.
//  - above the high threshold  : confirm counter +1; at `need` the channel latches
//                                active and one DetectAlert is returned (again every
//                                `realert_ticks` while it stays active)
//  - below the low threshold   : counter cleared, latch released (DetectRelease)
//  - in between                : latched channel keeps its state (the hysteresis band);
//                                a channel that is not latched yet loses its confirm count
DetectEvent vp_detect_update(
    DetectState* state,
    bool above,
    bool below_low,
    uint8_t need,
    uint32_t now,
    uint32_t realert_ticks) {
    if(above) {
        if(state->confirm < need) state->confirm++;
        if(state->confirm >= need) {
            if(!state->active) {
                state->active = true;
                state->last_alert_tick = now;
                return DetectAlert;
            }
            if(vp_ticks_elapsed(now, state->last_alert_tick, realert_ticks)) {
                state->last_alert_tick = now;
                return DetectAlert;
            }
        }
    } else if(below_low) {
        state->confirm = 0;
        if(state->active) {
            state->active = false;
            return DetectRelease;
        }
    } else if(!state->active) {
        // Inside the hysteresis band and not latched: the "consecutive" chain is broken.
        state->confirm = 0;
    }
    return DetectNone;
}

// Should the same channel be measured again right away (instead of waiting a full
// scan cycle) to confirm a suspicious window?
bool vp_detect_wants_dwell(const DetectState* state, bool above, uint8_t need) {
    return above && !state->active && (state->confirm < need);
}

void vp_detect_unlatch(DetectState* states, uint32_t count) {
    for(uint32_t i = 0U; i < count; i++) {
        states[i].confirm = 0U;
        states[i].active = false;
    }
}

// ---- calibration ----

// Median of `count` dBm values (count <= MAX_FREQUENCIES). 0 samples -> default floor.
int32_t vp_median_dbm(const int8_t* values, uint32_t count) {
    int8_t sorted[MAX_FREQUENCIES];
    if((count == 0U) || (count > MAX_FREQUENCIES)) return NOISE_FLOOR_DEFAULT;
    uint32_t kept = 0;
    for(uint32_t i = 0; i < count; i++) {
        const int8_t value = values[i];
        if(value == VP_PEAK_UNTUNED) continue;
        uint32_t j = kept++;
        while((j > 0U) && (sorted[j - 1U] > value)) {
            sorted[j] = sorted[j - 1U];
            j--;
        }
        sorted[j] = value;
    }
    return (kept == 0U) ? NOISE_FLOOR_DEFAULT : sorted[kept / 2U];
}

uint32_t vp_peaks_measured(const int8_t* peaks, uint32_t count) {
    uint32_t measured = 0;
    for(uint32_t i = 0; (peaks != NULL) && (i < count); i++) {
        if(peaks[i] != VP_PEAK_UNTUNED) measured++;
    }
    return measured;
}

uint32_t vp_peaks_group(int8_t* peaks, uint32_t count, uint32_t group) {
    if(group < 2U) return count;
    uint32_t groups = 0;
    for(uint32_t i = 0; i < count; i++) {
        if((i % group) == 0U) {
            peaks[groups++] = peaks[i];
        } else if(peaks[i] > peaks[groups - 1U]) { // VP_PEAK_UNTUNED is below every level: it never wins over a measured one
            peaks[groups - 1U] = peaks[i];
        }
    }
    return groups;
}

int8_t vp_noise_floor_from_peaks(const int8_t* peaks, uint32_t count) {
    return (int8_t)vp_clamp_i32(vp_median_dbm(peaks, count), NOISE_FLOOR_MIN, NOISE_FLOOR_MAX);
}

// How many channels a calibration pass visits when it takes every `stride`-th one.
uint32_t vp_calibration_samples(uint32_t channels, uint32_t stride) {
    if(stride == 0U) stride = 1U;
    return (channels + stride - 1U) / stride;
}

// ---- alerts ----

AlertStyle vp_alert_style(bool muted, bool stealth) {
    if(stealth) return AlertStyleNone;
    if(muted) return AlertStyleSilent;
    return AlertStyleFull;
}

bool vp_signal_is_extreme(int32_t peak_dbm) {
    return peak_dbm >= RSSI_EXTREME_THRESHOLD_DBM;
}

bool vp_siren_due(
    bool extreme,
    bool played_before,
    uint32_t now,
    uint32_t last_start,
    uint32_t cooldown_ticks) {
    if(!extreme) return false;
    if(!played_before) return true;
    return vp_ticks_elapsed(now, last_start, cooldown_ticks);
}
