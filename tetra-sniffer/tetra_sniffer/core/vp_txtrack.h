/**
 * vp_txtrack.h - one transmission = one alert: the transmissions the scan is following, one per band of the radar
 *
 * Layer: 0 (core, pure: no Furi, no allocation)
 * The detector (core/vp_detect.c) confirms LOOKS (core/vp_look.h); this module turns the confirmations of a band into TRANSMISSIONS (the
 * rules and the spans are in core/vp_config.h, "one transmission = one alert"). The radio worker reports everything it hears
 * (vp_tx_window) and asks once per pass which transmission has ended (vp_tx_expire); the verdict says what the owner is told.
 *
 * Two frequencies of a transmission are kept: the CENTRE (its channel, the one the radar, the banner and the log name) and the ANCHOR
 * (where the radio was tuned when it confirmed it, or the louder look the centre moved to). The end is judged on the anchor: the centre
 * is asked for once (workers/vp_radio_tx.c), the scan does not visit it. Time is passed in as ticks, so the module is deterministic on
 * the host.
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

// The "Alert" line of a transmission in the report. Only one that was written gets an "Activity ended" line.
typedef enum {
    VpTxLineWaits = 0, // TX_NAMED_MS, or the end of the transmission
    VpTxLineWritten,
    VpTxLineNone, // the log is off, or its report was deleted
} VpTxLine;

typedef struct {
    bool active; // a transmission is on
    bool anchor_quiet; // the anchor was measured under its threshold since the last window above it
    VpTxLine line;
    int8_t peak_dbm; // the strongest window of its centre (or anchor) so far
    int8_t high_dbm; // the threshold of the look that heard it (the last one, when the centre moved)
    ChannelPick center; // the channel of the transmission; until the worker has asked for it, the look that heard it
    uint32_t anchor_hz; // the frequency its end is judged on
    uint32_t start_tick; // its first confirmation
    uint32_t last_seen_tick; // the last time any look of the band heard something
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
    VpTxLouder, // the same transmission, on the same frequency, clearly louder than before: the LAST bar follows it
    VpTxMoved, // the same transmission, but this look hears it better: its channel is to be asked for again
} VpTxVerdict;

// What was heard on one frequency.
typedef struct {
    bool above; // a transmission is on it, and not a muted carrier
    bool confirmed; // the detector returned DetectAlert for it (a first confirmation or a re-alert)
    bool repeat; // ... of one that was already active (a re-alert, not a first confirmation)
    int32_t peak_dbm;
    int32_t high_dbm; // the threshold it was judged against
} VpTxWindow;

void vp_tx_reset(VpTxTrack* track);

// The band of a channel; VpTxLaneCount for a downlink or a kind out of range.
VpTxLane vp_tx_lane(ChannelKind kind, uint32_t freq_hz);

// Does `mode` scan the band `lane`? HYBRID scans both.
bool vp_tx_lane_scanned(VpTxLane lane, AppMode mode);

// One window of `pick`, measured at `now`. `ended`: the transmission a new one (VpTxNew) takes the place of, while its end was still
// waiting; its anchor_hz is 0 when there is none.
VpTxVerdict
    vp_tx_window(VpTxTrack* track, const ChannelPick* pick, const VpTxWindow* window, uint32_t now, const VpTxSpans* spans, VpTxSession* ended);

// The worker found out the channel: it becomes the centre, the anchor stays.
void vp_tx_center(VpTxTrack* track, const ChannelPick* channel);

// The transmission of `lane` has ended (true once, a copy in `ended`): its anchor was measured quiet and nothing was heard in the band for
// the hang and the guard.
bool vp_tx_expire(VpTxTrack* track, VpTxLane lane, uint32_t now, const VpTxSpans* spans, VpTxSession* ended);

// The watchdog muted `pick`: when it is the centre or the anchor of the transmission of its band, that transmission ends now (true
// once, a copy in `ended`): a muted carrier is no activity.
bool vp_tx_end_channel(VpTxTrack* track, const ChannelPick* pick, VpTxSession* ended);

// The scan stops following the band (the new mode does not scan it, the lists were reset, the radio worker ends): the transmission of `lane` ends
// now (true once, a copy in `ended`).
bool vp_tx_finish(VpTxTrack* track, VpTxLane lane, VpTxSession* ended);

// The live transmission of `lane`, NULL when none is on.
const VpTxSession* vp_tx_session(const VpTxTrack* track, VpTxLane lane);
