/**
 * vp_radio.h - the radio as an RSSI meter
 *
 * Layer: 1 (platform)
 * Owned by the radio worker thread. Never transmits. It does not know which CC1101 it uses: every radio call goes through
 * platform/vp_radio_hal.h (the Flipper's own chip or an external module, decided once at the start of the worker).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/vp_config.h"
#include "platform/vp_state.h"

// What was heard on one frequency: one level per kernel tick, in the chip's own steps (core/vp_burst.h).
typedef struct {
    int8_t level[FRAME_SAMPLES];
    uint32_t count; // how many levels; 0 = nothing was heard (the synthesizer did not lock, or the module could not be tuned)
    uint32_t tick; // of the first one
} VpHeard;

// The scan: listens on `looks` frequencies (one or two), `turns` times in turns, for `samples` levels each time. A frequency that missed
// a turn counts as not heard: a burst could hide in the hole.
void vp_radio_watch(VineApp* app, const uint32_t* freq, uint32_t looks, uint32_t turns, uint32_t samples, VpHeard* heard);

typedef struct {
    int32_t peak_dbm;
    uint32_t hits;
    bool tuned; // false = nothing was measured
} WindowResult;

// A calibration: the peak of `window_ms` (at most a frame) on `freq` and how many of its levels are above `high_dbm`.
WindowResult vp_radio_measure(VineApp* app, uint32_t freq, uint32_t window_ms, int32_t high_dbm);
