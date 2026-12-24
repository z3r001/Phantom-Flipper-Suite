/**
 * vp_profile.h - signal classes and the detection profile of every channel
 *
 * Layer: 0 (core, pure)
 * How one channel is measured and judged. The profile follows from the kind of the channel, never from a list of frequencies.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/vp_channels.h"
#include "core/vp_config.h"

// How one channel is measured and judged.
typedef struct {
    uint32_t window_ms; // length of one measuring window
    uint8_t need; // consecutive windows above the threshold that confirm an alert
    uint32_t min_hits; // samples above the threshold that make a window "above"
} DetectProfile;

// Profile of a channel, by its kind.
DetectProfile vp_detect_profile(ChannelKind kind, uint32_t freq);

// vp_window_above() with the profile's own number of hits.
bool vp_profile_window_above(const DetectProfile* profile, int32_t peak_dbm, uint32_t hits, int32_t high_dbm);
