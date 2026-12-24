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

#include "platform/vp_state.h"

typedef struct {
    int32_t peak_dbm;
    uint32_t hits;
    uint32_t samples; // how many RSSI samples the window got: about one per millisecond, fewer when another thread held this one up
    bool tuned; // 2.0: false = nothing was measured (the external synthesizer did not lock, or the module could not be tuned)
} WindowResult;

// Tunes to `freq`, then samples RSSI for `window_ms`; counts the samples above `high_dbm`.
// A frequency outside the CC1101 bands is refused (peak = RSSI_MIN_DBM, 0 hits).
WindowResult vp_radio_measure(VineApp* app, uint32_t freq, uint32_t window_ms, int32_t high_dbm);
