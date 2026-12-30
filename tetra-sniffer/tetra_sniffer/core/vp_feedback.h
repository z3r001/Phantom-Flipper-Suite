/**
 * vp_feedback.h - the arithmetic behind the calibration progress bar and the sonar rhythm
 *
 * Layer: 0 (core, pure: no Furi, no notifications, no shared state)
 * Two small jobs, both integer only:
 *   * vp_sonar_interval_ms(): how long to wait between two sonar pulses at a given progress.
 *   * vp_calibration_plan() / vp_calibration_progress(): the weight of each calibration phase and the percent
 *     reached inside a phase, so that the bar covers every phase (discovery included), never moves backwards
 *     and reads 100 only when the last measurement is done.
 * The radio worker (workers/vp_calibration.c) owns the timing and the percent; platform/vp_alert.c owns the sound.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/vp_config.h"

// Linear from SONAR_START_INTERVAL_MS at 0 % to SONAR_END_INTERVAL_MS at 100 %; values above 100 count as 100.
// Never increases with the progress, never zero, no floating point.
uint32_t vp_sonar_interval_ms(uint8_t progress);

// The phases of a calibration run, in the order the worker runs them.
typedef enum {
    CalPhaseDownlink = 0,
    CalPhaseDiscovery, // full runs only
    CalPhaseUplink,
    CalPhasePmr,
    CalPhaseCount,
} CalPhase;

typedef struct {
    uint32_t units[CalPhaseCount]; // weight of each phase (one unit = one channel measurement)
    uint32_t total; // sum of the weights, > 0
} CalibrationPlan;

// Fills the plan for a quick (start-up) or a full run from the grids and strides of vp_config.h.
void vp_calibration_plan(CalibrationPlan* plan, bool full);

// Percent (0..100) when `done` of `of` measurements of `phase` are finished. `done` is clamped to `of`, an empty
// phase (of == 0) counts as complete, an unknown phase counts as the end of the run.
uint8_t vp_calibration_progress(const CalibrationPlan* plan, CalPhase phase, uint32_t done, uint32_t of);
