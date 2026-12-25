#include "workers/vp_radio_tx.h"

#include <furi.h>
#include <string.h>

#include "core/vp_burst.h"
#include "core/vp_config.h"
#include "core/vp_detect.h"
#include "core/vp_telemetry.h"
#include "core/vp_util.h"
#include "core/vp_watchdog.h"
#include "platform/vp_alert.h"
#include "platform/vp_radio.h"
#include "workers/vp_radio_log.h"

static VpTxSpans tx_spans(void) {
    const VpTxSpans spans = {.hang_ticks = furi_ms_to_ticks(TX_HANG_MS), .guard_ticks = furi_ms_to_ticks(TX_POST_GUARD_MS)};
    return spans;
}

// The announcement of a new transmission: the banner, then LED + vibration, and the siren (TETRA) or the roger beep (PMR446) when it is
// due. `louder`: a transmission that is on already has come close; it gets nothing but the sound it did not have. True when it sounded.
static bool tx_alert(VineApp* app, const ChannelPick* pick, int32_t peak_dbm, bool louder) {
    const uint32_t now = furi_get_tick();
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    if(!louder) {
        app->alert_active = true;
        app->alert_start_tick = now;
        app->alert_frequency = pick->freq;
        app->alert_kind = pick->kind;
    }
    const AlertStyle style = vp_alert_style(app->muted, app->stealth);
    const SirenLevel siren_level = app->siren_level;
    furi_mutex_release(app->state_lock);

    const VpTxLane lane = vp_tx_lane(pick->kind, pick->freq);
    VpAlertPause* pause = &app->alert_pause[(lane < VpTxLaneCount) ? lane : VpTxLaneTetra];
    // The sound needs the full style (not muted, not stealth), a volume other than Off and a peak at or above RSSI_EXTREME_THRESHOLD_DBM.
    // The pause after it is SIREN_COOLDOWN_MS, counted from the start tick (the notification call does not block).
    const bool sound = (style == AlertStyleFull) && (siren_level != SirenOff) &&
                       vp_siren_due(vp_signal_is_extreme(peak_dbm), pause->sounded, now, pause->sound_tick, furi_ms_to_ticks(SIREN_COOLDOWN_MS));
    // One notification per cooldown and band; what is close enough to be heard does not wait for it.
    if(!sound && (louder || !vp_ticks_elapsed(now, pause->notify_tick, furi_ms_to_ticks(ALERT_COOLDOWN_MS)))) return false;
    pause->notify_tick = now;
    if(sound) {
        pause->sounded = true;
        pause->sound_tick = now;
    }
    vp_alert_play(app, pick->kind, style, sound, louder); // outside the lock: the notification service may take a while
    return sound;
}

// A look as the thing the tracker and the watchdog know: the frequency the radio was tuned to.
static ChannelPick tx_pick(const VpLook* look) {
    return (ChannelPick){.freq = look->freq, .kind = look->kind, .index = look->first};
}

// How loud is it just below `channel` and just above it? False when one side was not measured: that says nothing.
static bool tx_sides(VineApp* app, ChannelKind kind, uint32_t channel, int32_t* loud) {
    const bool pmr = (kind == KindPmr);
    const uint32_t freq = vp_channel_frequency(kind, channel);
    const uint32_t reach = pmr ? TX_SIDE_PMR_HZ : TX_SIDE_UL_HZ;
    const uint32_t side[2] = {freq - reach, freq + reach};
    VpHeard heard[2];
    vp_radio_watch(app, side, 2U, pmr ? 1U : TURNS, TURN_SAMPLES, heard); // a PMR carrier is continuous: one turn each
    for(uint32_t i = 0U; i < 2U; i++) {
        if(heard[i].count == 0U) return false;
        loud[i] = vp_burst_loudness(heard[i].level, heard[i].count);
    }
    return true;
}

// A carrier the watchdog has muted is on `channel`: one of the looks that cover it is.
static bool tx_muted_near(VineApp* app, ChannelKind kind, uint32_t channel) {
    if(kind == KindPmr) return vp_watchdog_is_muted(&app->watchdog, vp_look_pmr(channel / PMR_LOOK_CHANNELS).freq);
    const uint32_t freq = vp_channel_frequency(kind, channel);
    return vp_watchdog_is_muted(&app->watchdog, freq) || vp_watchdog_is_muted(&app->watchdog, freq - (DOWNLINK_STEP / 2U)) ||
           vp_watchdog_is_muted(&app->watchdog, freq + (DOWNLINK_STEP / 2U));
}

// A handset is to be expected on the uplinks of the list; PMR446 has no list, its 16 channels are all watched.
static bool tx_is_listed(VineApp* app, ChannelKind kind, uint32_t channel) {
    if(kind == KindPmr) return true;
    furi_mutex_acquire(app->freq_list_lock, FuriWaitForever);
    const bool listed = vp_frequency_list_contains(&app->freq_list, vp_channel_frequency(kind, channel));
    furi_mutex_release(app->freq_list_lock);
    return listed;
}

// The channel of the transmission that was heard in `look`. The search never goes to a carrier the watchdog has muted.
static ChannelPick tx_locate(VineApp* app, const VpLook* look) {
    VpSearch search = vp_search_begin(look);
    uint32_t at = search.channel;
    int32_t loud[2];
    while(tx_sides(app, look->kind, at, loud) && vp_search_step(&search, loud[0], loud[1], tx_is_listed(app, look->kind, at), vp_channel_count(look->kind))) {
        if(tx_muted_near(app, look->kind, search.channel)) {
            search.channel = at;
            break;
        }
        at = search.channel;
    }
    return (ChannelPick){.freq = vp_channel_frequency(look->kind, search.channel), .kind = look->kind, .index = search.channel};
}

// The "Alert" line of the report, when it has waited long enough (TX_NAMED_MS, or the transmission has ended meanwhile).
static void tx_log_alert(VineApp* app, VpTxSession* s) {
    if(s->line != VpTxLineWaits) return;
    s->line = vp_radio_log_alert(&app->session_log, &s->center, true, s->peak_dbm, s->high_dbm) ? VpTxLineWritten : VpTxLineNone;
}

void vp_radio_tx_window(VineApp* app, const VpLook* look, DetectState* state, const VpTxWindow* window) {
    const VpTxSpans spans = tx_spans();
    const ChannelPick pick = tx_pick(look);
    VpTxSession before; // another handset, whose end was still waiting
    const VpTxVerdict verdict = vp_tx_window(&app->tx, &pick, window, furi_get_tick(), &spans, &before);
    const VpTxSession* session = vp_tx_session(&app->tx, vp_tx_lane(look->kind, look->freq));
    if((verdict == VpTxNone) || (session == NULL)) return;
    const bool first = (verdict == VpTxNew);
    if(before.anchor_hz != 0U) vp_state_end_hit(app, look->kind, before.last_seen_tick - before.start_tick);
    // The owner first: which channel it is takes the radio another frame or two, and a line of the report may have to write the card.
    if(first) vp_state_record_hit(app, pick.kind, pick.freq, window->peak_dbm, true); // the one radar event of the transmission
    const bool sounded = (verdict != VpTxRepeat) && tx_alert(app, &pick, window->peak_dbm, !first);
    if(before.anchor_hz != 0U) vp_radio_log_ended(&app->session_log, &before);
    if(first || (verdict == VpTxMoved)) {
        const ChannelPick center = tx_locate(app, look);
        vp_tx_center(&app->tx, &center);
        const uint32_t offset = center.index - look->first; // past the look (a stronger one beside it): the name stays the first
        state->found = (offset < look->count) ? (uint8_t)(offset & 3U) : 0U;
    }
    // Still active, louder or moved: the LAST bar follows the centre and stays hot while the transmission lasts; nothing is counted.
    vp_state_record_hit(app, session->center.kind, session->center.freq, session->peak_dbm, false);
    if(verdict == VpTxRepeat) (void)vp_radio_log_alert(&app->session_log, &session->center, false, window->peak_dbm, window->high_dbm);
    if(!first) return;
    FURI_LOG_I(
        TAG,
        "ALERT %s %lu Hz, peak %ld dBm%s",
        vp_hit_band_name(vp_hit_band(look->kind, look->freq)), // TETRA UL or PMR
        session->center.freq,
        window->peak_dbm,
        sounded ? ((look->kind == KindPmr) ? ", ROGER" : ", SIREN") : "");
}

// The end of a transmission, for the report and for the list on the radar.
static void tx_ended(VineApp* app, VpTxSession* ended) {
    tx_log_alert(app, ended); // one that was shorter than TX_NAMED_MS
    vp_radio_log_ended(&app->session_log, ended);
    vp_state_end_hit(app, ended->center.kind, ended->last_seen_tick - ended->start_tick);
}

void vp_radio_tx_expire(VineApp* app) {
    const VpTxSpans spans = tx_spans();
    const uint32_t now = furi_get_tick();
    for(uint32_t lane = 0U; lane < (uint32_t)VpTxLaneCount; lane++) {
        VpTxSession* s = &app->tx.lane[lane];
        if(s->active && vp_ticks_elapsed(now, s->start_tick, furi_ms_to_ticks(TX_NAMED_MS))) tx_log_alert(app, s);
        VpTxSession ended;
        if(vp_tx_expire(&app->tx, (VpTxLane)lane, now, &spans, &ended)) tx_ended(app, &ended);
    }
}

void vp_radio_tx_unlog(VineApp* app) {
    for(uint32_t lane = 0U; lane < (uint32_t)VpTxLaneCount; lane++) {
        VpTxSession* s = &app->tx.lane[lane];
        if(s->line == VpTxLineWritten) s->line = VpTxLineNone; // one that still waits is written to the new report
    }
}

static void tx_finish_lane(VineApp* app, VpTxLane lane) {
    VpTxSession ended;
    if(vp_tx_finish(&app->tx, lane, &ended)) tx_ended(app, &ended);
}

void vp_radio_tx_mode(VineApp* app, AppMode mode) {
    if(!vp_tx_lane_scanned(VpTxLaneTetra, mode)) {
        tx_finish_lane(app, VpTxLaneTetra);
        vp_detect_unlatch(app->uplink_detect, UPLINK_LOOKS_MAX);
    }
    if(!vp_tx_lane_scanned(VpTxLanePmr, mode)) {
        tx_finish_lane(app, VpTxLanePmr);
        vp_detect_unlatch(app->pmr_detect, PMR_LOOKS);
    }
}

void vp_radio_tx_new_looks(VineApp* app) {
    tx_finish_lane(app, VpTxLaneTetra);
    memset(app->uplink_detect, 0, sizeof(app->uplink_detect));
}

void vp_radio_tx_finish(VineApp* app) {
    for(uint32_t lane = 0U; lane < (uint32_t)VpTxLaneCount; lane++) tx_finish_lane(app, (VpTxLane)lane);
    vp_tx_reset(&app->tx);
}

bool vp_radio_tx_muted(VineApp* app, const VpLook* look, VpTxSession* ended) {
    const ChannelPick pick = tx_pick(look);
    if(!vp_tx_end_channel(&app->tx, &pick, ended)) return false;
    vp_state_end_hit(app, look->kind, ended->last_seen_tick - ended->start_tick); // its line in the report is the one of the mute
    return true;
}
