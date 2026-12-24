/**
 * vp_txtrack.h - one transmission = one alert: the transmissions the scan is following, one per band of the radar
 *
 * Layer: 0 (core, pure: no Furi, no allocation)
 * The detector (core/vp_detect.c) confirms CHANNELS; this module turns the confirmations of a band into TRANSMISSIONS (the rules and
 * the spans are in core/vp_config.h, "one transmission = one alert"). The radio worker reports every window it measures
 * (vp_tx_window) and asks once per pass which transmission has ended (vp_tx_expire); the verdict says what the owner is told.
 *
 * Two channels of a transmission are kept: the CENTRE (the strongest channel seen, the one the radar, the banner and the log name) and
 * the ANCHOR (the scanned channel that confirmed it, or the stronger scanned channel the centre moved to). The end is judged on the
 * anchor: the centre may be a grid neighbour the scan never visits (the worker measures the neighbours of a new transmission once).
 * Time is passed in as ticks, so the module is deterministic on the host.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/vp_channels.h"
#include "core/vp_config.h"

// The bands of the radar a transmission belongs to (a downlink is never followed: the modes do not scan downlinks).
typedef enum {
    VpTxLaneTetra = 0, // TETRA uplinks
    VpTxLanePmr, // PMR446
    VpTxLaneCount,
} VpTxLane;

typedef struct {
    bool active; // a transmission is on
    bool anchor_quiet; // the anchor was measured under its threshold since the last window above it
    bool logged; // its "Alert" line was written (only such a transmission gets an "Activity ended" line)
    int8_t peak_dbm; // the strongest window of its centre (or anchor) so far
    ChannelPick center; // the channel of the transmission (the strongest one seen)
    uint32_t anchor_hz; // the scanned channel its end is judged on
    uint32_t start_tick; // its first confirmation
    uint32_t last_seen_tick; // the last window above a threshold on any channel of the band
    uint32_t ended_tick; // when it ended (kept for the tail guard); 0 = none has ended yet
} VpTxSession;

typedef struct {
    VpTxSession lane[VpTxLaneCount];
} VpTxTrack;

// The spans in ticks (TX_HANG_MS and TX_POST_GUARD_MS through furi_ms_to_ticks).
typedef struct {
    uint32_t hang_ticks;
    uint32_t guard_ticks;
} VpTxSpans;

typedef enum {
    VpTxNone = 0, // nothing to tell
    VpTxNew, // a new transmission: the alert, the radar event, the siren, the "Alert" line
    VpTxRepeat, // the detector re-announced the anchor of a transmission that is still on: a "Still active" line only
    VpTxMoved, // the same transmission, its centre moved to this stronger channel: the LAST bar and the banner follow it
} VpTxVerdict;

// What one measured window says about its channel.
typedef struct {
    bool above; // past its threshold and the MIN_HITS filter, and not a muted carrier
    bool confirmed; // the detector returned DetectAlert for it (a first confirmation or a re-alert)
    bool repeat; // ... of a channel that was already active (a re-alert, not a first confirmation)
    int32_t peak_dbm;
} VpTxWindow;

void vp_tx_reset(VpTxTrack* track);

// The band of a channel; VpTxLaneCount for a downlink or a kind out of range.
VpTxLane vp_tx_lane(ChannelKind kind, uint32_t freq_hz);

// Does `mode` scan the band `lane`? HYBRID scans both.
bool vp_tx_lane_scanned(VpTxLane lane, AppMode mode);

// One window of `pick`, measured at `now`.
VpTxVerdict vp_tx_window(VpTxTrack* track, const ChannelPick* pick, const VpTxWindow* window, uint32_t now, const VpTxSpans* spans);

// The worker measured the grid neighbours of a new transmission: `pick` is the strongest (it becomes the centre, the anchor stays).
void vp_tx_move(VpTxTrack* track, const ChannelPick* pick, int32_t peak_dbm);

// The transmission of `lane` has ended (true once, a copy in `ended`): its anchor was measured quiet and no window of the band was
// above a threshold for the hang span.
bool vp_tx_expire(VpTxTrack* track, VpTxLane lane, uint32_t now, const VpTxSpans* spans, VpTxSession* ended);

// The watchdog muted `pick`: when it is the centre or the anchor of the transmission of its band, that transmission ends now (true
// once, a copy in `ended`): a muted carrier is no activity.
bool vp_tx_end_channel(VpTxTrack* track, const ChannelPick* pick, uint32_t now, VpTxSession* ended);

// The scan stops following the band (the new mode does not scan it, the lists were reset, the radio worker ends): the transmission of `lane` ends
// now (true once, a copy in `ended`).
bool vp_tx_finish(VpTxTrack* track, VpTxLane lane, uint32_t now, VpTxSession* ended);

// The live transmission of `lane`, NULL when none is on.
const VpTxSession* vp_tx_session(const VpTxTrack* track, VpTxLane lane);
