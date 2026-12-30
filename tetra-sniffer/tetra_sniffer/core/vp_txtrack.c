#include "core/vp_txtrack.h"

#include <string.h>

#include "core/vp_util.h"

static uint32_t tx_distance(uint32_t a, uint32_t b) {
    return (a > b) ? (a - b) : (b - a);
}

void vp_tx_reset(VpTxTrack* track) {
    memset(track, 0, sizeof(*track));
}

VpTxLane vp_tx_lane(ChannelKind kind, uint32_t freq_hz) {
    switch(kind) {
    case KindUplink:
        (void)freq_hz; // every TETRA uplink is one band
        return VpTxLaneTetra;
    case KindPmr:
        return VpTxLanePmr;
    default:
        return VpTxLaneCount;
    }
}

bool vp_tx_lane_scanned(VpTxLane lane, AppMode mode) {
    if(mode == ModeHybrid) return lane < VpTxLaneCount;
    return lane == ((mode == ModePmr) ? VpTxLanePmr : VpTxLaneTetra);
}

static VpTxSession* tx_session_of(VpTxTrack* track, const ChannelPick* pick) {
    const VpTxLane lane = vp_tx_lane(pick->kind, pick->freq);
    return (lane < VpTxLaneCount) ? &track->lane[lane] : NULL;
}

static int8_t tx_dbm(int32_t dbm) {
    return (int8_t)vp_clamp_i32(dbm, RSSI_MIN_DBM, RSSI_MAX_DBM);
}

// The session of `s` restarts as a new transmission on `pick`.
static void tx_begin(VpTxSession* s, const ChannelPick* pick, const VpTxWindow* window, uint32_t now) {
    memset(s, 0, sizeof(*s));
    s->active = true;
    s->peak_dbm = tx_dbm(window->peak_dbm);
    s->high_dbm = tx_dbm(window->high_dbm);
    s->center = *pick;
    s->anchor_hz = pick->freq;
    s->start_tick = now;
    s->last_seen_tick = now;
}

static bool tx_end(VpTxSession* s, VpTxSession* ended) {
    s->active = false;
    *ended = *s;
    return true;
}

VpTxVerdict
    vp_tx_window(VpTxTrack* track, const ChannelPick* pick, const VpTxWindow* window, uint32_t now, const VpTxSpans* spans, VpTxSession* ended) {
    ended->anchor_hz = 0U;
    // A re-alert of a channel that has been active since an earlier transmission (its end was a mute, or the scan started over) begins
    // nothing: only a first confirmation does.
    const bool begins = window->confirmed && !window->repeat;
    VpTxSession* s = tx_session_of(track, pick);
    if(s == NULL) return window->confirmed ? VpTxNew : VpTxNone; // not a band that is followed: every confirmation stands alone
    if(!s->active) {
        if(!begins) return VpTxNone;
        tx_begin(s, pick, window, now);
        return VpTxNew;
    }

    const bool anchor = (pick->freq == s->anchor_hz);
    if(!window->above) {
        if(anchor) s->anchor_quiet = true;
        return VpTxNone;
    }
    // Nothing for longer than a pause of speech: only the handset itself can go on with it. Anything further away is another one.
    const bool near = (tx_distance(pick->freq, s->center.freq) <= TX_GUARD_HZ) || (tx_distance(pick->freq, s->anchor_hz) <= TX_GUARD_HZ);
    if(!near && s->anchor_quiet && vp_ticks_elapsed(now, s->last_seen_tick, spans->hang_ticks)) {
        if(!begins) return VpTxNone;
        (void)tx_end(s, ended);
        tx_begin(s, pick, window, now);
        return VpTxNew;
    }
    s->last_seen_tick = now;
    if(anchor) s->anchor_quiet = false;
    const bool louder = (window->peak_dbm >= (int32_t)s->peak_dbm + TX_RECENTER_DB);
    // the peak is the centre's: a weaker look (its neighbours, what the overload lights) never raises the bar of a move
    if((anchor || louder) && (window->peak_dbm > s->peak_dbm)) s->peak_dbm = tx_dbm(window->peak_dbm);
    if(louder && !anchor) { // the real carrier is here: the centre (and the anchor) move
        s->center = *pick;
        s->anchor_hz = pick->freq;
        s->anchor_quiet = false;
        s->high_dbm = tx_dbm(window->high_dbm);
        return VpTxMoved;
    }
    if(louder) return VpTxLouder;
    // a confirmation on another look, or the anchor confirming again after a gap: the same transmission
    return (window->confirmed && window->repeat && anchor) ? VpTxRepeat : VpTxNone;
}

void vp_tx_center(VpTxTrack* track, const ChannelPick* channel) {
    VpTxSession* s = tx_session_of(track, channel);
    if((s != NULL) && s->active) s->center = *channel;
}

bool vp_tx_expire(VpTxTrack* track, VpTxLane lane, uint32_t now, const VpTxSpans* spans, VpTxSession* ended) {
    if(lane >= VpTxLaneCount) return false;
    VpTxSession* s = &track->lane[lane];
    if(!s->active || !s->anchor_quiet || !vp_ticks_elapsed(now, s->last_seen_tick, spans->hang_ticks + spans->guard_ticks)) return false;
    return tx_end(s, ended);
}

bool vp_tx_end_channel(VpTxTrack* track, const ChannelPick* pick, VpTxSession* ended) {
    VpTxSession* s = tx_session_of(track, pick);
    if((s == NULL) || !s->active || ((pick->freq != s->anchor_hz) && (pick->freq != s->center.freq))) return false;
    return tx_end(s, ended);
}

bool vp_tx_finish(VpTxTrack* track, VpTxLane lane, VpTxSession* ended) {
    if((lane >= VpTxLaneCount) || !track->lane[lane].active) return false;
    return tx_end(&track->lane[lane], ended);
}

const VpTxSession* vp_tx_session(const VpTxTrack* track, VpTxLane lane) {
    return ((lane < VpTxLaneCount) && track->lane[lane].active) ? &track->lane[lane] : NULL;
}
