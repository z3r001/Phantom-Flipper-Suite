/**
 * vp_watchdog.h - the continuous carrier watchdog: a carrier that never goes away is muted
 *
 * Layer: 0 (core, pure)
 * A stuck relay, a local interferer or a beacon stays above the threshold for ever: it is not an event, and it would alert again
 * and again. The watchdog follows every frequency that is found above the threshold (the window already passed the MIN_HITS
 * filter) in a fixed table and mutes the frequency whose run of sightings has lasted longer than the mute span. A muted
 * frequency is released when it has not been seen above the threshold for longer than the release span, and it counts as a
 * new carrier from its next sighting on. Time comes in as ticks and nothing allocates, so the whole thing is deterministic on
 * the host and safe in the scan loop.
 *
 * The caller reports EVERY window it measures on a frequency, "above the threshold" or not. A carrier is absent when a window
 * found it absent, not when a long time went by between two windows: the scan comes back to a channel once per rotation (a few
 * seconds with a long list), and that return time is no absence. Only a stop of the whole scan (no window of any frequency for
 * longer than the release span: a calibration, a report written to the card) releases everything.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/vp_config.h"

typedef struct {
    uint32_t frequency; // Hz; 0 = the entry is free
    uint32_t first_seen_tick; // the tick of the first sighting above the threshold of the run that is going now
    uint32_t last_seen_tick; // the tick of the last sighting above the threshold
    bool is_muted; // the run lasted longer than the mute span: nothing of this frequency is a detection
} FreqWatchdogEntry;

typedef struct {
    FreqWatchdogEntry entry[WATCHDOG_ENTRIES];
    uint32_t last_visit_tick; // the last window of ANY frequency: the heartbeat of the scan
} FreqWatchdog;

// The three spans, in ticks (WATCHDOG_*_MS through furi_ms_to_ticks).
typedef struct {
    uint32_t continuity_ticks; // a window without the carrier this long after its last sighting ends the run (WATCHDOG_CONTINUITY_MS)
    uint32_t mute_after_ticks; // a run longer than this mutes the frequency (WATCHDOG_MUTE_AFTER_MS)
    uint32_t release_ticks; // a muted frequency not seen above the threshold for longer than this is released (WATCHDOG_RELEASE_MS)
} FreqWatchdogSpans;

typedef enum {
    WatchdogEventNone = 0,
    WatchdogEventMuted, // this window made the frequency a muted one (said once, for the log)
    WatchdogEventReleased, // a muted frequency has been gone for longer than the release span: it counts again (said once)
} WatchdogEvent;

typedef struct {
    bool muted; // the window is not a detection: no alert, no radar event, no line in the report
    WatchdogEvent event;
} WatchdogVerdict;

// Forgets everything: the channels that are scanned changed, or the owner cleared the lists.
void vp_watchdog_reset(FreqWatchdog* watchdog);

// Reports one window of `frequency` (Hz) measured at `now`: `above` = it passed the threshold and the MIN_HITS filter.
// Returns whether the window is muted. A frequency that is not followed (a full table whose entries are all muted carriers that
// are still there) is never muted: the pre-watchdog behavior is the worst case. `frequency` 0 is ignored.
WatchdogVerdict vp_watchdog_visit(
    FreqWatchdog* watchdog,
    uint32_t frequency,
    bool above,
    uint32_t now,
    const FreqWatchdogSpans* spans);

// 2.1: `frequency` is a muted carrier now (the centring of a transmission never moves onto one).
bool vp_watchdog_is_muted(FreqWatchdog* watchdog, uint32_t frequency);
