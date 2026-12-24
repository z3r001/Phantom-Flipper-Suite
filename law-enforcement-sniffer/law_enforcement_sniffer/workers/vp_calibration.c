#include "workers/vp_calibration.h"

#include <furi.h>
#include <furi_hal.h>
#include <string.h>

#include "core/vp_channels.h"
#include "core/vp_config.h"
#include "core/vp_detect.h"
#include "core/vp_feedback.h"
#include "core/vp_util.h"
#include "platform/vp_alert.h"
#include "platform/vp_radio.h"
#include "platform/vp_radio_hal.h"
#include "platform/vp_state.h"
#include "platform/vp_storage.h"
#include "workers/vp_radio_log.h"

// Calibration: the noise floor of each band = the median of the window peaks of many channels. The quick run
// (start-up) samples every CAL_QUICK_*_STRIDE-th channel; the full run measures all 200 downlink channels, all 200
// uplink channels (a short look at each, four neighbours together: CAL_FULL_UL_GROUP) and all 16 PMR channels. The
// uplink and PMR passes only estimate the noise floor: a peak in them is never counted as traffic. The full run also
// discovers carriers: every downlink channel above the threshold derived from the fresh floor is measured again and the
// confirmed ones are added to the uplink list. The list is never cleared by a calibration, only extended (the "Clear
// uplink list" row is the way to empty it).
//
// The radio worker thread runs all of this: it owns the CC1101, the percent below is written under state_lock,
// and the sonar pulses are queued between two measurements instead of sleeping, so the sampling cadence stays
// what it was. Nothing here holds a lock while it measures, saves or notifies.

typedef struct {
    VineApp* app;
    CalibrationPlan plan;
    uint8_t percent; // the last percent published (never decreases within a run)
    uint32_t last_pulse_tick;
    bool pulsed;
} CalibrationRun;

// One sonar pulse when it is due: the first one at the very start of the run, then every
// vp_sonar_interval_ms(percent). Wrap-safe tick arithmetic; nothing is scheduled once the run is over because
// this is only ever called from inside the run.
static void calibration_sonar_poll(CalibrationRun* run) {
    const uint32_t now = furi_get_tick();
    if(run->pulsed &&
       !vp_ticks_elapsed(now, run->last_pulse_tick, furi_ms_to_ticks(vp_sonar_interval_ms(run->percent)))) {
        return;
    }
    run->last_pulse_tick = now;
    run->pulsed = true;
    vp_alert_sonar_pulse(run->app);
}

// Publishes the progress of `phase` (state_lock), then lets the sonar react to it (lock released).
static void calibration_progress(CalibrationRun* run, CalPhase phase, uint32_t done, uint32_t of) {
    const uint8_t percent = vp_calibration_progress(&run->plan, phase, done, of);
    if(percent > run->percent) run->percent = percent; // monotonic by construction; the guard documents it

    furi_mutex_acquire(run->app->state_lock, FuriWaitForever);
    run->app->calibrate_percent = run->percent;
    furi_mutex_release(run->app->state_lock);
    calibration_sonar_poll(run);
    vp_radio_log_tick(&run->app->session_log); // a long calibration keeps the bound of CSVLOG_FLUSH_MS on the waiting lines
}

static void calibration_publish_channel(VineApp* app, ChannelKind kind, uint32_t index, uint32_t freq, int32_t rssi) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->current_kind = kind;
    app->current_index = index;
    app->current_frequency = freq;
    app->current_rssi_dbm = rssi;
    furi_mutex_release(app->state_lock);
}

// Measures every `stride`-th channel of `kind` for `window_ms` (peak only) and stores the peaks.
// Returns false when the app was asked to quit in the middle.
static bool calibration_collect_peaks(
    CalibrationRun* run,
    CalPhase phase,
    ChannelKind kind,
    uint32_t stride,
    uint32_t window_ms,
    int8_t* peaks,
    uint32_t* count) {
    const uint32_t channels = vp_channel_count(kind);
    const uint32_t step = (stride == 0U) ? 1U : stride;
    const uint32_t of = vp_calibration_samples(channels, step);
    *count = 0;

    for(uint32_t index = 0; index < channels; index += step) {
        if(!vp_state_is_running(run->app)) return false;

        const uint32_t freq = vp_channel_frequency(kind, index);
        const WindowResult window = vp_radio_measure(run->app, freq, window_ms, RSSI_MAX_DBM);
        // scanned, not judged: a calibration window feeds the noise floor only; one without a PLL lock keeps its place, empty
        peaks[*count] = window.tuned ? (int8_t)vp_clamp_i32(window.peak_dbm, RSSI_MIN_DBM, RSSI_MAX_DBM) : VP_PEAK_UNTUNED;
        (*count)++;

        calibration_publish_channel(run->app, kind, index, freq, window.peak_dbm);
        calibration_progress(run, phase, *count, of);
    }
    return true;
}

// Full calibration only (`peaks[i]` = downlink channel i): every channel above the
// threshold derived from the freshly measured floor is measured again; the confirmed
// ones are added to the uplink list. Returns false when the app was asked to quit,
// otherwise true with `*added` = how many were added.
static bool calibration_discover(
    CalibrationRun* run,
    const CalibrationParams* params,
    int8_t downlink_floor,
    const int8_t* peaks,
    uint32_t count,
    uint32_t* added) {
    const int32_t high = vp_threshold_high_dbm(
        params->threshold_mode, downlink_floor, params->sensitivity, params->manual_dbm);

    uint32_t candidates = 0;
    for(uint32_t index = 0; index < count; index++) {
        if(peaks[index] > high) candidates++;
    }

    uint32_t visited = 0;
    *added = 0;
    for(uint32_t index = 0; index < count; index++) {
        if(peaks[index] <= high) continue;
        if(!vp_state_is_running(run->app)) return false;

        bool confirmed = true;
        int32_t last_peak = peaks[index];
        const uint32_t freq = vp_channel_frequency(KindDownlink, index);
        for(uint32_t round = 1; (round < DISCOVER_CONFIRM) && confirmed; round++) {
            const WindowResult window =
                vp_radio_measure(run->app, freq, vp_window_ms_for_kind(KindDownlink), high);
            last_peak = window.peak_dbm;
            confirmed = window.tuned && vp_window_above(window.peak_dbm, window.hits, high); // judged against the threshold of the fresh floor
        }
        if(confirmed) {
            // A confirmed carrier is a TETRA DL event of the radar's telemetry (counted at every discovery that confirms it)
            // and a "Base station" line of the session log.
            vp_state_record_hit(run->app, KindDownlink, freq, last_peak, true);
            vp_radio_log_base_station(&run->app->session_log, freq, last_peak, high);
            if(vp_state_add_uplink(run->app, vp_channel_frequency(KindUplink, index))) (*added)++;
        }
        visited++;
        calibration_publish_channel(run->app, KindDownlink, index, freq, last_peak);
        calibration_progress(run, CalPhaseDiscovery, visited, candidates);
    }
    // No candidate (or the last one reached): the phase is complete even when it had little or nothing to do.
    calibration_progress(run, CalPhaseDiscovery, candidates, candidates);
    return true;
}

void vp_calibration_run(VineApp* app, const CalibrationParams* params, bool full) {
    CalibrationRun run = {.app = app, .percent = 0U, .last_pulse_tick = 0U, .pulsed = false};
    vp_calibration_plan(&run.plan, full);

    int8_t floors[KindCount];
    memcpy(floors, params->floors, sizeof(floors));
    int8_t peaks[MAX_FREQUENCIES];
    uint32_t count = 0;
    uint32_t added = 0;
    bool completed = false;

    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->calibrating = true;
    app->calibrating_full = full; // the screen names the run: the noise floor alone, or the floor and the discovery
    app->calibrate_percent = 0;
    furi_mutex_release(app->state_lock);
    FURI_LOG_I(TAG, "Calibration (%s) started: %lu", full ? "full" : "quick", run.plan.total);
    calibration_sonar_poll(&run); // the first pulse tells the owner that the run has started

    do {
        // A band whose windows were all given up (no PLL lock: core/vp_cc1101.h) keeps the floor in force
        if(!calibration_collect_peaks(&run, CalPhaseDownlink, KindDownlink, full ? CAL_FULL_DL_STRIDE : CAL_QUICK_DL_STRIDE, SCAN_WINDOW_MS, peaks, &count)) break;
        if(vp_peaks_measured(peaks, count) > 0U) floors[KindDownlink] = vp_noise_floor_from_peaks(peaks, count);
        if(full) {
            if(!calibration_discover(&run, params, floors[KindDownlink], peaks, count, &added)) break;
        }

        // Short for the image size; reception at 381 MHz is confirmed on the author's Flipper
        FURI_LOG_W(
            TAG, "UL pass: below CC1101 spec (387 MHz)");
        const uint32_t uplink_group = full ? CAL_FULL_UL_GROUP : 1U;
        if(!calibration_collect_peaks(&run, CalPhaseUplink, KindUplink, full ? CAL_FULL_UL_STRIDE : CAL_QUICK_UL_STRIDE, MONITOR_WINDOW_MS / uplink_group, peaks, &count)) break;
        count = vp_peaks_group(peaks, count, uplink_group);
        if(vp_peaks_measured(peaks, count) > 0U) floors[KindUplink] = vp_noise_floor_from_peaks(peaks, count);

        if(!calibration_collect_peaks(&run, CalPhasePmr, KindPmr, 1U, PMR_WINDOW_MS, peaks, &count)) break;
        if(vp_peaks_measured(peaks, count) > 0U) floors[KindPmr] = vp_noise_floor_from_peaks(peaks, count);

        completed = true;
    } while(false);

    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    if(completed) {
        memcpy(app->noise_floor_dbm, floors, sizeof(floors));
    }
    app->calibrating = false;
    app->calibrating_full = false;
    app->calibrate_percent = 0;
    furi_mutex_release(app->state_lock);

    if(added > 0U) {
        const bool saved = vp_storage_save_config(app);
        FURI_LOG_I(TAG, "Discovery added %lu uplinks, config %s", added, saved ? "saved" : "NOT saved");
    }
    if(full && completed) {
        furi_mutex_acquire(app->freq_list_lock, FuriWaitForever);
        const uint32_t total = app->freq_list.count;
        furi_mutex_release(app->freq_list_lock);
        vp_radio_log_discovery(&app->session_log, added, total);
    }
    if(completed) {
        // One line per band in the session log
        vp_radio_log_floor(&app->session_log, KindDownlink, floors[KindDownlink]);
        vp_radio_log_floor(&app->session_log, KindUplink, floors[KindUplink]);
        vp_radio_log_floor(&app->session_log, KindPmr, floors[KindPmr]);
        FURI_LOG_I(
            TAG,
            "Noise floor DL %d / UL %d / PMR %d dBm",
            floors[KindDownlink],
            floors[KindUplink],
            floors[KindPmr]);
    }
}
