/**
 * vp_burst.h - is there a transmission in what the radio heard?
 *
 * Layer: 0 (core, pure)
 * A TETRA handset sends 12.83 ms of every 56.67 ms. A single reading of the level cannot tell a weak handset from noise: noise alone
 * swings by a few dB from one reading to the next, so a threshold has to stay well above it and everything weaker is lost. Twelve
 * readings in a row that all stand out from the silence around them, in the same frame, are something noise does not do. So a frame is
 * judged as a whole, against itself: no floor and no resting level is needed, a steady hum or a noise that rises everywhere at once has
 * no silence to stand out from.
 *
 * The levels are the chip's own steps (vp_level_dbm): half a dB each, one reading per kernel tick. A frame is a ring: a burst cut by the
 * end of the frame goes on at its beginning.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/vp_config.h"

typedef enum {
    VpBurstNone = 0,
    VpBurstFaint, // under the threshold, but it stands out from its own silence the way a handset does
    VpBurstClear, // over the threshold
} VpBurst;

// A level in steps -> dBm, rounded half away from zero, within RSSI_MIN_DBM .. RSSI_MAX_DBM.
int32_t vp_level_dbm(int8_t steps);
// The strongest of `count` levels in dBm; RSSI_MIN_DBM for none.
int32_t vp_level_peak(const int8_t* level, uint32_t count);
// How many of them are above `high_dbm`.
uint32_t vp_level_hits(const int8_t* level, uint32_t count, int32_t high_dbm);

// How far a burst must stand out from its silence at this sensitivity, in steps: the margin of the AUTO threshold, never under
// FAINT_MARGIN_MIN_DB. 0 in MANUAL: the owner's threshold is absolute, nothing under it counts.
int32_t vp_burst_margin(bool manual, uint8_t sensitivity);

// First sight: two frequencies took turns, TURNS of TURN_SAMPLES levels each. A few of its levels are enough to suspect a burst, so
// about one look in fifty at plain noise is "faint" too: the frame that follows decides. `margin` 0: no faint ones.
VpBurst vp_burst_in_turns(const int8_t* level, int32_t high_dbm, int32_t margin);
// A whole frame of FRAME_SAMPLES levels on one frequency: BURST_RUN of them in a row are the burst, the rest is the silence. `at`: the
// level its run begins with, BURST_STEADY when no silence surrounds it (a carrier that is always on).
#define BURST_STEADY FRAME_SAMPLES
VpBurst vp_burst_in_frame(const int8_t* level, int32_t high_dbm, int32_t margin, uint32_t* at);
// Two runs that began at these ticks belong to one handset: it keeps its slot, so whole frames lie between them (BURST_JITTER_MS either way).
bool vp_burst_same_slot(uint32_t before, uint32_t now);

// The two strongest levels in a row, added up (a quarter of a dB per unit). Wherever the burst falls, turns hold at least two of its levels.
int32_t vp_burst_loudness(const int8_t* level, uint32_t count);
