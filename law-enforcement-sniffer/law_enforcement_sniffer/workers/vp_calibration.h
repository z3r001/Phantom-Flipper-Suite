/**
 * vp_calibration.h - noise-floor calibration and carrier discovery
 *
 * Layer: 2 (workers)
 * Runs on the radio worker thread (it owns the CC1101). The quick run (start-up) samples every
 * CAL_QUICK_*_STRIDE-th channel; the full run (BACK short / RIGHT long / settings row) measures all 200 downlink, all
 * 200 uplink and all 16 PMR channels, discovers carriers and extends and saves the uplink list (it never clears
 * it). Progress (every phase, discovery included, never decreasing) is published through the shared state, and
 * a sonar pulse is queued between two measurements at a rate that rises with it (core/vp_feedback.c).
 */
#pragma once

#include <stdbool.h>

#include "core/vp_channels.h"
#include "core/vp_detect.h"
#include "platform/vp_state.h"

// What the run needs from the worker's snapshot of the settings.
typedef struct {
    ThresholdMode threshold_mode;
    uint8_t sensitivity;
    int8_t manual_dbm;
    int8_t floors[KindCount]; // floors in force; replaced only when the whole run completes
} CalibrationParams;

// The worker has set `calibrating` with its snapshot, the run clears it. Returns how many uplinks the list grew by.
uint32_t vp_calibration_run(VineApp* app, const CalibrationParams* params, bool full);
