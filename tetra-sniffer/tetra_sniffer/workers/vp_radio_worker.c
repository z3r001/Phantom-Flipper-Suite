#include "workers/vp_radio_worker.h"

#include <furi.h>
#include <furi_hal.h>
#include <string.h>

#include "core/vp_burst.h"
#include "core/vp_config.h"
#include "core/vp_detect.h"
#include "core/vp_look.h"
#include "core/vp_telemetry.h"
#include "core/vp_util.h"
#include "core/vp_watchdog.h"
#include "platform/vp_diag.h"
#include "platform/vp_radio.h"
#include "platform/vp_radio_hal.h"
#include "platform/vp_state.h"
#include "platform/vp_storage.h"
#include "workers/vp_calibration.h"
#include "workers/vp_radio_files.h"
#include "workers/vp_radio_log.h"
#include "workers/vp_radio_tx.h"

// ============================================================================
// WORKER THREAD
// ============================================================================

// What the radio worker needs for one loop pass. One-shot requests (calibrate, reset)
// are consumed while the snapshot is taken, so they run exactly once.
typedef struct {
    bool running;
    bool rest; // a phone is reading the NFC tag
    AppMode mode;
    ThresholdMode threshold_mode;
    uint8_t sensitivity;
    int8_t manual_dbm;
    int8_t floors[KindCount];
    CalibrateRequest calibrate;
    bool reset;
    bool external_radio; // the radio that measures (the Radio column of the session log)
    bool clear_reports; // Clear Reports: the reports are deleted in this pass (consumed here)
    bool save_prefs; // the owner changed one of the choices of settings.cfg: it is written in this pass (consumed here)
    VpPrefs prefs; // what to write
} WorkerSnapshot;

static void worker_snapshot(VineApp* app, WorkerSnapshot* snap) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    snap->running = app->app_running;
    snap->mode = app->mode;
    snap->threshold_mode = app->threshold_mode;
    snap->sensitivity = app->sensitivity;
    snap->manual_dbm = app->manual_threshold_dbm;
    memcpy(snap->floors, app->noise_floor_dbm, sizeof(snap->floors));
    snap->external_radio = (app->active_radio == VpRadioExternal);
    vp_state_sync_prefs_locked(app); // every setting is kept: a changed one queues the write below
    // always consumed, whatever else is queued: it is short and must not wait. Never once Reset Settings asked for the restart
    snap->save_prefs = app->prefs_save_request && !app->restart_requested;
    snap->prefs = app->prefs;
    app->prefs_save_request = false;
    snap->clear_reports = app->reports_clear_request;
    app->reports_clear_request = false;
    snap->calibrate = app->calibrate_request;
    snap->reset = app->reset_requested;
    app->calibrate_request = CalibrateNone;
    app->reset_requested = false;
    // From the request to the end of the run there is no moment that is not "calibrating": the card may be written before it begins, and
    // a key pressed meanwhile would mean the radar again.
    if(snap->calibrate != CalibrateNone) {
        app->calibrating = true;
        app->calibrating_full = (snap->calibrate == CalibrateFull); // the screen names the run: the noise floor alone, or the floor and the discovery
        app->calibrate_percent = 0;
    }
    furi_mutex_release(app->state_lock);
    const uint32_t touch = __atomic_load_n(&app->nfc_touch, __ATOMIC_ACQUIRE);
    snap->rest = (touch != 0U) && !vp_ticks_elapsed(furi_get_tick(), touch, furi_ms_to_ticks(NFC_REST_MS));
}

static void worker_publish(VineApp* app, const VpLook* look, int32_t rssi_dbm) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->current_look = *look;
    app->current_rssi_dbm = rssi_dbm;
    furi_mutex_release(app->state_lock);
}

static DetectState* worker_detect_state(VineApp* app, const VpLook* look) {
    if(look->kind == KindPmr) return &app->pmr_detect[(look->first / PMR_LOOK_CHANNELS) % PMR_LOOKS];
    return &app->uplink_detect[vp_look_slot(look) % UPLINK_LOOKS_MAX];
}

// The continuous carrier watchdog (core/vp_watchdog.h) judges a carrier that was confirmed: true = a muted one, no detection. Logged once
// per change (the serial log and the session log), under the channel its last transmission was on.
static bool worker_watchdog_muted(VineApp* app, const VpLook* look, const DetectState* state, bool carrier, uint32_t now, int32_t peak_dbm) {
    const FreqWatchdogSpans spans = {.continuity_ticks = furi_ms_to_ticks(WATCHDOG_CONTINUITY_MS), .mute_after_ticks = furi_ms_to_ticks(WATCHDOG_MUTE_AFTER_MS),
                                     .release_ticks = furi_ms_to_ticks(WATCHDOG_RELEASE_MS)};
    const WatchdogVerdict verdict = vp_watchdog_visit(&app->watchdog, look->freq, carrier, now, &spans);
    if(verdict.event != WatchdogEventNone) {
        // A muted carrier is no activity: the transmission it carried ends on its "Carrier muted" line
        VpTxSession ended;
        const bool ends = (verdict.event == WatchdogEventMuted) && vp_radio_tx_muted(app, look, &ended);
        const ChannelPick channel = ends ? ended.center : vp_look_channel(look, state->found);
        vp_radio_log_watchdog(&app->session_log, &channel, verdict.event, peak_dbm, ends ? &ended : NULL);
        FURI_LOG_I(
            TAG,
            "WATCHDOG %s %s %lu Hz, peak %ld dBm",
            (verdict.event == WatchdogEventMuted) ? "muted (continuous carrier)" : "released",
            vp_hit_band_name(vp_hit_band(look->kind, look->freq)),
            channel.freq,
            peak_dbm);
    }
    return verdict.muted;
}

// Is there a transmission in what was heard? `turns`: at first sight, two looks in turns; otherwise a whole frame on one frequency.
// `burst`: the tick its burst begins with, 0 when it has none (a carrier that is always on, a first sight, PMR446).
static VpBurst worker_judge(const WorkerSnapshot* snap, const VpLook* look, const VpHeard* heard, int32_t high, uint32_t* burst) {
    *burst = 0U;
    if(look->kind == KindPmr) return (vp_level_hits(heard->level, heard->count, high) >= MIN_HITS) ? VpBurstClear : VpBurstNone;
    const int32_t margin = vp_burst_margin(snap->threshold_mode == ThresholdManual, snap->sensitivity);
    if(heard->count != FRAME_SAMPLES) return vp_burst_in_turns(heard->level, high, margin);
    uint32_t at = BURST_STEADY;
    const VpBurst verdict = vp_burst_in_frame(heard->level, high, margin, &at);
    if(at != BURST_STEADY) *burst = heard->tick + at;
    return verdict;
}

// One look: judged, followed by the detector, the watchdog and the tracker. What is there at first sight is listened to again at once, a
// whole frame at a time (a window of PMR446), instead of waiting for the next tour, so DETECT_CONFIRM verdicts follow one another in real
// time. A first sight decides nothing alone: the clicks of a motor pass for a handset there, and they must neither begin a transmission nor
// keep one alive that has ended, nor pass for the carrier that never goes away.
static void worker_visit(VineApp* app, const WorkerSnapshot* snap, const VpLook* look, VpHeard* heard) {
    DetectState* state = worker_detect_state(app, look);
    const int32_t band_high = vp_threshold_high_dbm(snap->threshold_mode, snap->floors[look->kind], snap->sensitivity, snap->manual_dbm);
    const int32_t margin = vp_baseline_margin_db(snap->sensitivity);
    uint32_t burst_before = 0U;

    for(uint32_t round = 0U; round < VISIT_ROUNDS; round++) {
        if(heard->count == 0U) return; // nothing was measured (no PLL lock): the look keeps its state for the next tour
        // A look is judged against its own threshold: the band threshold, raised over its resting level.
        const int32_t high = vp_channel_threshold_dbm(state, snap->threshold_mode, band_high, margin);
        const int32_t peak = vp_level_peak(heard->level, heard->count);
        const uint32_t now = furi_get_tick();
        vp_baseline_update(state, peak, band_high, margin, now, furi_ms_to_ticks(BASELINE_ADOPT_MS));
        if(round > 0U) worker_publish(app, look, peak); // the radar stays on what is being listened to

        uint32_t burst = 0U;
        const VpBurst verdict = worker_judge(snap, look, heard, high, &burst);
        const bool there = (verdict != VpBurstNone);
        const bool muted = vp_watchdog_is_muted(&app->watchdog, look->freq);
        const bool was_active = state->active;
        // A handset keeps its slot: a burst in another one is a new beginning, not a confirmation.
        if(!was_active && (burst != 0U) && (burst_before != 0U) && !vp_burst_same_slot(burst_before, burst)) state->confirm = 0U;
        if(burst != 0U) burst_before = burst;

        if((round == 0U) && there && !muted) {
            // Clear, or in a slot of its own (the only look there is gets a whole frame at once): the first of the confirmations.
            if(!was_active) state->confirm = ((verdict == VpBurstClear) || (burst != 0U)) ? 1U : 0U;
        } else {
            // A muted carrier (watchdog) is not a detection, whatever its level.
            const bool above = !worker_watchdog_muted(app, look, state, there && (was_active || muted), now, peak) && there;
            // A walkie-talkie holds its look until it falls under the low threshold. On an uplink most of a frame is silence even while
            // somebody talks, so only what is there half of the time, a carrier between the two thresholds, holds one. The clicks of a
            // motor must not, or the next press would pass for the one before it.
            const uint32_t holds = (look->kind == KindPmr) ? 1U : (heard->count / 2U);
            const bool gone = vp_level_hits(heard->level, heard->count, vp_threshold_low_dbm(high) - 1) < holds;
            const DetectEvent event = vp_detect_update(state, above, gone, DETECT_CONFIRM, now, furi_ms_to_ticks(REALERT_MS));
            // The detector confirms looks, the tracker turns them into transmissions: one alert, one radar event and one "Alert" line per
            // transmission, whatever number of looks it lights and however often they confirm again (workers/vp_radio_tx.c).
            // Only a confirmed look keeps a transmission alive: one frame that clicks have spoilt must not lengthen one that has ended.
            const VpTxWindow window = {.above = above && state->active, .confirmed = (event == DetectAlert), .repeat = was_active, .peak_dbm = peak, .high_dbm = high};
            vp_radio_tx_window(app, look, state, &window);
            if(!vp_detect_wants_dwell(state, above, DETECT_CONFIRM)) return;
        }
        vp_radio_watch(app, &look->freq, 1U, 1U, (look->kind == KindPmr) ? PMR_WINDOW_MS : FRAME_SAMPLES, heard);
    }
    state->confirm = 0U; // it never made up its mind: noise that comes and goes
}

// The next thing to listen to: two uplink looks in turns, one of them alone, or one look at PMR446. Out of line: its buffers must not
// stand on the stack of the thread while a calibration runs or a report is written.
static void __attribute__((noinline)) worker_listen(VineApp* app, const WorkerSnapshot* snap, const VpHand* hand) {
    VpHeard heard[HAND_LOOKS];
    const uint32_t freq[HAND_LOOKS] = {hand->look[0].freq, hand->look[1].freq};
    const bool turns = (hand->count > 1U);
    const uint32_t samples = turns ? TURN_SAMPLES : ((hand->look[0].kind == KindPmr) ? PMR_WINDOW_MS : FRAME_SAMPLES);
    vp_radio_watch(app, freq, hand->count, turns ? TURNS : 1U, samples, heard);
    // The radar shows the louder one of the two.
    const int32_t peak = vp_level_peak(heard[0].level, heard[0].count);
    const int32_t other = turns ? vp_level_peak(heard[1].level, heard[1].count) : RSSI_MIN_DBM;
    worker_publish(app, &hand->look[(other > peak) ? 1U : 0U], (other > peak) ? other : peak);
    for(uint32_t i = 0U; i < hand->count; i++) worker_visit(app, snap, &hand->look[i], &heard[i]);
}

// A reset and a calibration request that arrive in the same pass: the reset runs first, the calibration after it.
static void worker_requeue_calibration(VineApp* app, CalibrateRequest request) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    if(app->calibrate_request == CalibrateNone) app->calibrate_request = request;
    furi_mutex_release(app->state_lock);
}

// Auto Scan, Auto Calibration. The clock of an automatic calibration (a full scan, a quick one): it starts with the worker,
// restarts when the owner picks another period and whenever a calibration ends (the one of BACK short, the one of a start, the one of a
// row, an automatic one).
typedef struct {
    uint32_t since_tick;
    uint32_t period_ms;
} AutoClock;

// True when an automatic calibration is due now: its period has passed and nothing is going on that a calibration would spoil: no
// transmission that is being followed, no alert or siren, no calibration running or asked for. One that is due but held back runs in
// the first pass after that.
static bool worker_auto_due(VineApp* app, AutoClock* clock, uint32_t period_ms, uint32_t now) {
    if(period_ms != clock->period_ms) {
        clock->period_ms = period_ms;
        clock->since_tick = now;
    }
    if((period_ms == 0U) || ((uint32_t)(now - clock->since_tick) < furi_ms_to_ticks(period_ms))) return false; // ticks, not ms; the unsigned difference holds across the wrap
    if((vp_tx_session(&app->tx, VpTxLaneTetra) != NULL) || (vp_tx_session(&app->tx, VpTxLanePmr) != NULL)) return false;
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    const bool busy = app->alert_active || app->calibrating || (app->calibrate_request != CalibrateNone);
    furi_mutex_release(app->state_lock);
    return !busy;
}

// Clear Reports: the session log starts over (what waits is dropped, its file is one of those deleted), the reports are deleted and
// the count is shown on the button.
static void worker_clear_reports(VineApp* app) {
    vp_radio_log_restart(&app->session_log);
    vp_radio_tx_unlog(app);
    const int32_t cleared = vp_csvlog_reports_clear();
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->reports_cleared = cleared;
    app->reports_cleared_tick = furi_get_tick();
    furi_mutex_release(app->state_lock);
}

// The external module stopped answering for good (a contact lost on the road, a module pulled out): the Flipper's own chip
// measures from now on. Its noise floor is another antenna's, so a quick calibration runs first; a calibration that was already
// asked for runs instead (a full one measures the floors too). Checked before the snapshot, which would consume that request.
static bool worker_fail_over(VineApp* app) {
    if(!vp_radio_hal_fail_over(app)) return false;
    VP_STAGE("R02", "the external CC1101 was lost, the internal one measures from now on");
    vp_radio_log_failover(&app->session_log); // the moment is the Uptime_s of this line
    worker_requeue_calibration(app, CalibrateQuick);
    return true;
}

// Decides between the internal and the external CC1101 (once). The probe of the external module is the riskiest step of the
// start-up (SPI pins of the GPIO header, a GDO0 interrupt self-test), so it is a recorded operation (platform/vp_diag.h): a
// crash inside it switches the probe off for the next runs and the internal radio takes over.
static void worker_start_radio(VineApp* app) {
    const bool probe = (VP_ENABLE_EXTERNAL_CC1101_PROBE != 0) && !vp_diag_quarantined(VpOpRadioProbe);
    if(probe) vp_diag_enter(VpOpRadioProbe);
    VP_STACK("S11", "before the radio HAL init");
    const bool dev_board = vp_radio_hal_init(app, probe) == VpRadioExternal;
    VP_STACK("S12", "after the radio HAL init");
    if(probe) vp_diag_leave(VpOpRadioProbe);
    VP_STAGE("R01", "the radio is decided");
    // Only now may the GPS start: the probe decided the 5 V of the header it shares, and its operation is closed.
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->dev_board = dev_board; // decided here once: a module lost later keeps the GPS it had (it runs on its own pins)
    app->radio_ready = true;
    furi_mutex_release(app->state_lock);
}

int32_t vp_radio_worker(void* context) {
    VineApp* app = context;
    VP_STAGE("R00", "worker entry");
    VP_STACK("S10", "radio entry");

    // No pause may hold back the very first alert of a band: its cooldown is over already and no siren or roger beep has sounded.
    for(uint32_t lane = 0U; lane < (uint32_t)VpTxLaneCount; lane++) {
        app->alert_pause[lane] = (VpAlertPause){.notify_tick = furi_get_tick() - furi_ms_to_ticks(ALERT_COOLDOWN_MS), .sound_tick = 0U, .sounded = false};
    }

    worker_start_radio(app);

    AppMode scanned_mode = ModeCount; // the mode the watchdog has been learning in (none yet)
    bool log_failed = false; // what csvlog_failed says now
    AutoClock auto_scan = {.since_tick = furi_get_tick(), .period_ms = 0U};
    AutoClock auto_cal = {.since_tick = furi_get_tick(), .period_ms = 0U};
    while(true) {
        if(worker_fail_over(app)) continue;
        WorkerSnapshot snap;
        worker_snapshot(app, &snap);
        if(snap.clear_reports) worker_clear_reports(app);
        if(snap.save_prefs) (void)vp_storage_save_prefs(&snap.prefs); // before the exit test: a choice made just before Back is kept
        // The session log follows the switch, the mode, the language and the radio; its first call writes the first line.
        vp_radio_log_context(&app->session_log, snap.prefs.csv_log, snap.mode, snap.prefs.language, snap.external_radio);
        VpGpsFix fix;
        vp_radio_log_position(&app->session_log, vp_state_gps_position(app, &fix) ? &fix : NULL); // the GPS position, when there is one
        vp_radio_log_tick(&app->session_log); // what waits reaches the card every CSVLOG_FLUSH_MS
        if(app->session_log.file.failed != log_failed) {
            log_failed = app->session_log.file.failed;
            furi_mutex_acquire(app->state_lock, FuriWaitForever);
            app->csvlog_failed = log_failed;
            furi_mutex_release(app->state_lock);
        }
        if(!snap.running) {
            break;
        }
        vp_radio_tx_expire(app); // the transmissions that ended get their "Activity ended" line
        if(snap.mode != scanned_mode) { // other channels are scanned from now on: what the watchdog learnt about the old ones is of no use
            scanned_mode = snap.mode;
            vp_watchdog_reset(&app->watchdog);
            vp_radio_tx_mode(app, snap.mode);
        }

        if(snap.reset) {
            if(vp_radio_files_reset_uplinks(app)) {
                vp_watchdog_reset(&app->watchdog); // the lists and the detection of the channels start over, so does the watchdog
                vp_radio_tx_finish(app);
            }
            // The snapshot consumed a calibration request made in the same pass: put it back, it still runs.
            if(snap.calibrate != CalibrateNone) worker_requeue_calibration(app, snap.calibrate);
            continue;
        }
        if(snap.calibrate != CalibrateNone) {
            CalibrationParams params = {
                .threshold_mode = snap.threshold_mode,
                .sensitivity = snap.sensitivity,
                .manual_dbm = snap.manual_dbm,
            };
            memcpy(params.floors, snap.floors, sizeof(params.floors));
            const uint32_t added = vp_calibration_run(app, &params, snap.calibrate == CalibrateFull);
            if(added > 0U) vp_radio_tx_new_looks(app); // a longer list: every look covers other channels now
            auto_scan.since_tick = furi_get_tick(); // every calibration restarts the clocks of the automatic ones
            auto_cal.since_tick = auto_scan.since_tick;
            continue;
        }
        if(snap.rest) { // after a calibration that was asked for before: it is short, and the radar needs its floors
            vp_radio_hal_idle(app);
            furi_delay_ms(IDLE_POLL_MS);
            continue;
        }
        if(worker_auto_due(app, &auto_scan, vp_auto_scan_period_ms(snap.prefs.auto_scan), furi_get_tick())) {
            FURI_LOG_I(TAG, "Auto full scan");
            auto_scan.since_tick = furi_get_tick();
            worker_requeue_calibration(app, CalibrateFull); // exactly what BACK short asks for
            continue;
        }
        if(worker_auto_due(app, &auto_cal, vp_auto_cal_period_ms(snap.prefs.auto_calibration), furi_get_tick())) {
            FURI_LOG_I(TAG, "Auto quick calibration");
            auto_cal.since_tick = furi_get_tick();
            worker_requeue_calibration(app, CalibrateQuick); // the noise floors again, the uplink list kept
            continue;
        }
        VpHand hand;
        memset(&hand, 0, sizeof(hand));
        furi_mutex_acquire(app->freq_list_lock, FuriWaitForever);
        const bool have_look = vp_scheduler_next(&app->scheduler, snap.mode, &app->freq_list, &hand);
        furi_mutex_release(app->freq_list_lock);

        if(!have_look) {
            // TETRA with an empty list: nothing to measure yet. The screen says so.
            worker_publish(app, &hand.look[0], RSSI_MIN_DBM);
            furi_delay_ms(IDLE_POLL_MS);
            continue;
        }
        worker_listen(app, &snap, &hand);
        furi_thread_yield();
    }

    vp_radio_tx_finish(app);
    vp_radio_log_end(&app->session_log); // the last line of the session, then everything that waits is written
    vp_radio_hal_deinit(app);
    return 0;
}
