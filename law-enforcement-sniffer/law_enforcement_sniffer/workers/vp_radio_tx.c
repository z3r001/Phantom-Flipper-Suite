#include "workers/vp_radio_tx.h"

#include <furi.h>

#include "core/vp_config.h"
#include "core/vp_detect.h"
#include "core/vp_telemetry.h"
#include "core/vp_util.h"
#include "core/vp_watchdog.h"
#include "platform/vp_alert.h"
#include "platform/vp_radio.h"
#include "platform/vp_radio_hal.h"
#include "workers/vp_radio_log.h"

static VpTxSpans tx_spans(void) {
    const VpTxSpans spans = {.hang_ticks = furi_ms_to_ticks(TX_HANG_MS), .guard_ticks = furi_ms_to_ticks(TX_POST_GUARD_MS)};
    return spans;
}

// The announcement of a new transmission: the banner, then LED + vibration, and the siren when it is due.
static void tx_alert(VineApp* app, const ChannelPick* pick, int32_t peak_dbm, uint32_t now) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->alert_active = true;
    app->alert_start_tick = now;
    app->alert_frequency = pick->freq;
    app->alert_kind = pick->kind;
    const AlertStyle style = vp_alert_style(app->muted, app->stealth);
    const SirenLevel siren_level = app->siren_level;
    furi_mutex_release(app->state_lock);

    // One notification per cooldown, whichever band announced it (two bands can start a transmission at once). Outside the lock:
    // the notification service may take a while.
    bool siren = false;
    if(vp_ticks_elapsed(now, app->last_notify_tick, furi_ms_to_ticks(ALERT_COOLDOWN_MS))) {
        app->last_notify_tick = now;
        // The siren (TETRA) or the roger beep (PMR446, 2.3) needs the full style (not muted, not stealth), a volume other than Off (Off
        // keeps LED + vibration and does not start the pause) and a peak at or above RSSI_EXTREME_THRESHOLD_DBM. The pause after it is
        // SIREN_COOLDOWN_MS, counted from the start tick (the notification call does not block).
        siren = (style == AlertStyleFull) && (siren_level != SirenOff) &&
                vp_siren_due(
                    vp_signal_is_extreme(peak_dbm),
                    app->siren_played,
                    now,
                    app->last_siren_tick,
                    furi_ms_to_ticks(SIREN_COOLDOWN_MS));
        if(siren) {
            app->siren_played = true;
            app->last_siren_tick = now;
        }
        vp_alert_play(app, pick->kind, style, siren);
    }
    FURI_LOG_I(
        TAG,
        "ALERT %s %lu Hz, peak %ld dBm%s",
        vp_hit_band_name(vp_hit_band(pick->kind, pick->freq)), // TETRA UL or PMR
        pick->freq,
        peak_dbm,
        siren ? ((pick->kind == KindPmr) ? ", ROGER" : ", SIREN") : "");
}

// The grid neighbour `k` channels from `pick` inside its own band (a TETRA uplink: 25 kHz, PMR446: 12.5 kHz). False off the grid:
// nothing outside the band is ever measured (no channel 0, no channel 201, no PMR 17, never a frequency of another band).
static bool tx_neighbour(const ChannelPick* pick, int32_t k, ChannelPick* out) {
    *out = *pick;
    if(pick->kind == KindPmr) {
        const int32_t index = (int32_t)((pick->freq - PMR_START) / PMR_STEP) + k;
        if((index < 0) || (index >= (int32_t)PMR_CHANNEL_COUNT)) return false;
        out->index = (uint32_t)index;
        out->freq = vp_pmr_channel((uint32_t)index);
        return true;
    }
    if(pick->kind != KindUplink) return false;
    const uint32_t freq = (uint32_t)((int32_t)pick->freq + (k * (int32_t)DOWNLINK_STEP));
    if(!vp_uplink_is_valid(freq)) return false;
    out->freq = freq;
    out->index = MAX_FREQUENCIES; // a channel of the grid, maybe not in the list: it has no detector of its own
    return true;
}

// One measurement of a channel of the centring. A window that does not reach the threshold is taken once more: the transmission may be
// a burst (TDMA, one slot in four) that fell in the gap of that window, or the host may have starved it, and a neighbour that is
// missed leaves a weaker channel as the centre. The stronger of the two counts.
static WindowResult tx_measure(VineApp* app, uint32_t freq, uint32_t window_ms, int32_t high) {
    WindowResult w = vp_radio_measure(app, freq, window_ms, high);
    if(w.tuned && !vp_window_above(w.peak_dbm, w.hits, high)) {
        const WindowResult again = vp_radio_measure(app, freq, window_ms, high);
        if(again.tuned && (again.peak_dbm > w.peak_dbm)) w = again;
    }
    return w;
}

// The centre of a new transmission: the confirmed channel is measured again, then its neighbours (+-1 TETRA channel, +-2 PMR
// channels), each the same way: a whole TDMA frame for TETRA (a burst cannot fall in the gap of one window and leave the real channel
// looking weaker than its neighbour), the PMR window for PMR. A neighbour wins only TX_CENTER_DB above the confirmed channel and
// past the threshold, and never when it is a muted carrier. The first channel to confirm may be several channels away from the
// carrier (the skirt of a strong handset lights a few channels, a TETRA uplink two channels away is only 3 dB down): the centre
// walks towards the strongest neighbour, at most TX_CENTER_STEPS times. Returns the peak of the centre; `pick` becomes the centre.
static int32_t tx_center(VineApp* app, ChannelPick* pick, int32_t peak_dbm, int32_t high) {
    const bool pmr = (pick->kind == KindPmr);
    if(!pmr && (pick->kind != KindUplink)) return peak_dbm;
    const uint32_t window_ms = pmr ? PMR_WINDOW_MS : TETRA_FRAME_MS;
    const int32_t reach = pmr ? 2 : 1;
    int32_t base = peak_dbm;
    for(uint32_t step = 0U; step < TX_CENTER_STEPS; step++) {
        const WindowResult own = tx_measure(app, pick->freq, window_ms, high);
        if(own.tuned && (own.peak_dbm > base)) base = own.peak_dbm;
        int32_t best = base + TX_CENTER_DB - 1; // a neighbour must reach base + TX_CENTER_DB
        ChannelPick center = *pick;
        for(int32_t k = -reach; k <= reach; k++) {
            ChannelPick next;
            if((k == 0) || !tx_neighbour(pick, k, &next) || !vp_radio_hal_is_frequency_valid(app, next.freq)) continue;
            if(vp_watchdog_is_muted(&app->watchdog, next.freq)) continue;
            const WindowResult w = tx_measure(app, next.freq, window_ms, high);
            if(w.tuned && vp_window_above(w.peak_dbm, w.hits, high) && (w.peak_dbm > best)) {
                best = w.peak_dbm;
                center = next;
            }
        }
        if(center.freq == pick->freq) break; // nothing beside it is stronger: this is the centre
        *pick = center;
        base = best;
    }
    return base;
}

void vp_radio_tx_window(VineApp* app, const ChannelPick* pick, const VpTxWindow* window, int32_t high) {
    const VpTxSpans spans = tx_spans();
    const VpTxVerdict verdict = vp_tx_window(&app->tx, pick, window, furi_get_tick(), &spans);
    if(verdict == VpTxNone) return;
    const VpTxLane lane = vp_tx_lane(pick->kind, pick->freq);
    if(verdict == VpTxNew) {
        ChannelPick center = *pick;
        const int32_t peak = tx_center(app, &center, window->peak_dbm, high);
        vp_tx_move(&app->tx, &center, peak);
        vp_state_record_hit(app, center.kind, center.freq, peak, true); // the one radar event of the transmission
        const bool logged = vp_radio_log_alert(&app->session_log, &center, true, peak, high);
        if(lane < VpTxLaneCount) app->tx.lane[lane].logged = logged;
        tx_alert(app, &center, peak, furi_get_tick());
        return;
    }
    const VpTxSession* session = vp_tx_session(&app->tx, lane);
    if(session == NULL) return;
    if(verdict == VpTxRepeat) (void)vp_radio_log_alert(&app->session_log, &session->center, false, window->peak_dbm, high);
    // Still active or moved: the LAST bar follows the centre and stays hot while the transmission lasts; nothing is counted.
    vp_state_record_hit(app, session->center.kind, session->center.freq, session->peak_dbm, false);
}

void vp_radio_tx_expire(VineApp* app) {
    const VpTxSpans spans = tx_spans();
    const uint32_t now = furi_get_tick();
    for(uint32_t lane = 0U; lane < (uint32_t)VpTxLaneCount; lane++) {
        VpTxSession ended;
        if(vp_tx_expire(&app->tx, (VpTxLane)lane, now, &spans, &ended)) vp_radio_log_ended(&app->session_log, &ended);
    }
}

void vp_radio_tx_finish(VineApp* app) {
    const uint32_t now = furi_get_tick();
    for(uint32_t lane = 0U; lane < (uint32_t)VpTxLaneCount; lane++) {
        VpTxSession ended;
        if(vp_tx_finish(&app->tx, (VpTxLane)lane, now, &ended)) vp_radio_log_ended(&app->session_log, &ended);
    }
    vp_tx_reset(&app->tx);
}

bool vp_radio_tx_muted(VineApp* app, const ChannelPick* pick, VpTxSession* ended) {
    return vp_tx_end_channel(&app->tx, pick, furi_get_tick(), ended);
}
