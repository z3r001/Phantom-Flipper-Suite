#include "workers/vp_radio_worker.h"

#include <furi.h>
#include <furi_hal.h>
#include <string.h>

#include "core/vp_channels.h"
#include "core/vp_config.h"
#include "core/vp_detect.h"
#include "core/vp_profile.h"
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
    AppMode mode;
    ThresholdMode threshold_mode;
    uint8_t sensitivity;
    int8_t manual_dbm;
    int8_t floors[KindCount];
    CalibrateRequest calibrate;
    bool reset;
    bool external_radio; // 2.0: the radio that measures (the Radio column of the session log)
    bool clear_reports; // 2.2: Clear Reports: the reports are deleted in this pass (consumed here)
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
    vp_state_sync_prefs_locked(app); // 2.1: every setting is kept: a changed one queues the write below
    // always consumed, whatever else is queued: it is short and must not wait. 2.2: never once Reset Settings asked for the restart
    snap->save_prefs = app->prefs_save_request && !app->restart_requested;
    snap->prefs = app->prefs;
    app->prefs_save_request = false;
    snap->clear_reports = app->reports_clear_request;
    app->reports_clear_request = false;
    snap->calibrate = app->calibrate_request;
    snap->reset = app->reset_requested;
    app->calibrate_request = CalibrateNone;
    app->reset_requested = false;
    furi_mutex_release(app->state_lock);
}

static int32_t snapshot_threshold_high(const WorkerSnapshot* snap, ChannelKind kind) {
    return vp_threshold_high_dbm(
        snap->threshold_mode, snap->floors[kind], snap->sensitivity, snap->manual_dbm);
}

static void worker_publish_channel(
    VineApp* app,
    ChannelKind kind,
    uint32_t index,
    uint32_t freq,
    int32_t rssi_dbm) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->current_kind = kind;
    app->current_index = index;
    app->current_frequency = freq;
    app->current_rssi_dbm = rssi_dbm;
    furi_mutex_release(app->state_lock);
}

static void worker_publish_idle(VineApp* app) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->current_frequency = 0;
    app->current_rssi_dbm = RSSI_MIN_DBM;
    furi_mutex_release(app->state_lock);
}

static DetectState*
    worker_detect_state(VineApp* app, const ChannelPick* pick, DetectState* scratch) {
    if((pick->kind == KindUplink) && (pick->index < MAX_FREQUENCIES)) {
        return &app->uplink_detect[pick->index];
    }
    if((pick->kind == KindPmr) && (pick->index < PMR_CHANNEL_COUNT)) {
        return &app->pmr_detect[pick->index];
    }
    return scratch; // not a monitored channel (the scheduler never picks one): nothing to latch
}

// The continuous carrier watchdog (core/vp_watchdog.h) judges one window: true = a muted carrier, the window is no detection. Logged once
// per change (the serial log and the session log).
static bool worker_watchdog_muted(VineApp* app, const ChannelPick* pick, bool above, uint32_t now, int32_t peak_dbm) {
    const FreqWatchdogSpans spans = {.continuity_ticks = furi_ms_to_ticks(WATCHDOG_CONTINUITY_MS), .mute_after_ticks = furi_ms_to_ticks(WATCHDOG_MUTE_AFTER_MS),
                                     .release_ticks = furi_ms_to_ticks(WATCHDOG_RELEASE_MS)};
    const WatchdogVerdict verdict = vp_watchdog_visit(&app->watchdog, pick->freq, above, now, &spans);
    if(verdict.event != WatchdogEventNone) {
        // 2.1: a muted carrier is no activity: the transmission it carried ends on its "Carrier muted" line
        VpTxSession ended;
        const bool ends = (verdict.event == WatchdogEventMuted) && vp_radio_tx_muted(app, pick, &ended);
        vp_radio_log_watchdog(&app->session_log, pick, verdict.event, peak_dbm, ends ? &ended : NULL);
        FURI_LOG_I(
            TAG,
            "WATCHDOG %s %s %lu Hz, peak %ld dBm",
            (verdict.event == WatchdogEventMuted) ? "muted (continuous carrier)" : "released",
            vp_hit_band_name(vp_hit_band(pick->kind, pick->freq)),
            pick->freq,
            peak_dbm);
    }
    return verdict.muted;
}

// One visit of one channel: measure, apply hysteresis + confirmation, log.
// A suspicious window is measured again at once (dwell) instead of waiting for the next
// scan cycle, so DETECT_CONFIRM windows are consecutive in real time.
static void worker_visit_channel(VineApp* app, const WorkerSnapshot* snap, const ChannelPick* pick) {
    const int32_t band_high = snapshot_threshold_high(snap, pick->kind);
    // Window length, confirmations and hits come from the channel's profile (core/vp_profile.h).
    const DetectProfile profile = vp_detect_profile(pick->kind, pick->freq);
    const uint8_t need = profile.need;
    const uint32_t realert_ticks = furi_ms_to_ticks(REALERT_MS);

    DetectState scratch;
    memset(&scratch, 0, sizeof(scratch));
    DetectState* state = worker_detect_state(app, pick, &scratch);
    const uint32_t adopt_ticks = furi_ms_to_ticks(BASELINE_ADOPT_MS);
    // Every channel of the three modes is a monitored one (uplink, PMR) and has its resting level. The downlinks are swept only
    // by the full calibration (workers/vp_calibration.c), where a base station is exactly the carrier that must be found.
    DetectState* resting = (state == &scratch) ? NULL : state;

    bool again;
    do {
        // The channel is judged against its own threshold: the band threshold, raised over the channel's resting level.
        const int32_t high = vp_channel_threshold_dbm(resting, snap->threshold_mode, band_high);
        const int32_t low = vp_threshold_low_dbm(high);
        const WindowResult window = vp_radio_measure(app, pick->freq, profile.window_ms, high);
        if(!window.tuned) break; // 2.0: nothing was measured (no PLL lock): the channel keeps its state for the next pass
        const uint32_t now = furi_get_tick();
        vp_baseline_update(resting, window.peak_dbm, band_high, now, adopt_ticks);
        // `above` = past the threshold AND the MIN_HITS filter; a muted carrier (watchdog) is not a detection, whatever its level.
        const bool above_raw = vp_profile_window_above(&profile, window.peak_dbm, window.hits, high);
        const bool muted = worker_watchdog_muted(app, pick, above_raw, now, window.peak_dbm);
        const bool above = above_raw && !muted;
        const bool below_low = (window.peak_dbm < low);

        const bool was_active = state->active;
        const DetectEvent current = vp_detect_update(state, above, below_low, need, now, realert_ticks);
        again = vp_detect_wants_dwell(state, above, need);
        worker_publish_channel(app, pick->kind, pick->index, pick->freq, window.peak_dbm); // the live level of the radar stays
        // 2.1: the detector confirms channels, the tracker turns them into transmissions: one alert, one radar event and one "Alert"
        // line per transmission, whatever number of channels it lights and however often they confirm again (workers/vp_radio_tx.c).
        const VpTxWindow verdict = {.above = above, .confirmed = (current == DetectAlert), .repeat = was_active, .peak_dbm = window.peak_dbm};
        vp_radio_tx_window(app, pick, &verdict, high);
    } while(again);
}

// A reset and a calibration request that arrive in the same pass: the reset runs first, the calibration after it.
static void worker_requeue_calibration(VineApp* app, CalibrateRequest request) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    if(app->calibrate_request == CalibrateNone) app->calibrate_request = request;
    furi_mutex_release(app->state_lock);
}

// 2.1: Auto Scan, 2.2: Auto Calibration. The clock of an automatic calibration (a full scan, a quick one): it starts with the worker,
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

// 2.2: Clear Reports: the session log starts over (what waits is dropped, its file is one of those deleted), the reports are deleted and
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
    vp_radio_log_failover(&app->session_log); // 2.0: the moment is the Uptime_s of this line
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
    app->dev_board = dev_board; // 2.0: decided here once: a module lost later keeps the GPS it had (it runs on its own pins)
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
    AutoClock auto_cal = {.since_tick = furi_get_tick(), .period_ms = 0U}; // 2.2
    while(true) {
        if(worker_fail_over(app)) continue;
        WorkerSnapshot snap;
        worker_snapshot(app, &snap);
        if(snap.clear_reports) worker_clear_reports(app); // 2.2
        if(snap.save_prefs) (void)vp_storage_save_prefs(&snap.prefs); // before the exit test: a choice made just before Back is kept
        // 2.0: the session log follows the switch, the mode, the language and the radio; its first call writes the first line.
        vp_radio_log_context(&app->session_log, snap.prefs.csv_log, snap.mode, snap.prefs.language, snap.external_radio);
        VpGpsFix fix;
        vp_radio_log_position(&app->session_log, vp_state_gps_position(app, &fix) ? &fix : NULL); // 2.0: the GPS position, when there is one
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
        vp_radio_tx_expire(app); // 2.1: the transmissions that ended get their "Activity ended" line
        if(snap.mode != scanned_mode) { // other channels are scanned from now on: what was learnt about the old ones is of no use
            scanned_mode = snap.mode;
            vp_watchdog_reset(&app->watchdog);
            vp_radio_tx_finish(app); // a transmission on a channel no longer scanned could never be seen to end: it ends here
        }

        if(snap.reset) {
            vp_radio_files_reset_uplinks(app);
            vp_watchdog_reset(&app->watchdog); // the lists and the detection of the channels start over, so does the watchdog
            vp_radio_tx_finish(app);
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
            vp_calibration_run(app, &params, snap.calibrate == CalibrateFull);
            auto_scan.since_tick = furi_get_tick(); // every calibration restarts the clocks of the automatic ones
            auto_cal.since_tick = auto_scan.since_tick;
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
        ChannelPick pick = {.freq = 0U, .kind = KindDownlink, .index = 0U};
        furi_mutex_acquire(app->freq_list_lock, FuriWaitForever);
        const bool have_channel = vp_scheduler_next(&app->scheduler, snap.mode, &app->freq_list, &pick);
        furi_mutex_release(app->freq_list_lock);

        if(!have_channel) {
            // MONITOR_UL with an empty list: nothing to measure yet.
            worker_publish_idle(app);
            furi_delay_ms(IDLE_POLL_MS);
            continue;
        }

        if(!vp_radio_hal_is_frequency_valid(app, pick.freq)) {
            furi_delay_ms(IDLE_POLL_MS); // a guard: the uplink grid and PMR446 are valid
            continue;
        }

        worker_visit_channel(app, &snap, &pick);
        furi_thread_yield();
    }

    vp_radio_tx_finish(app);
    vp_radio_log_end(&app->session_log); // the last line of the session, then everything that waits is written
    vp_radio_hal_deinit(app);
    return 0;
}
