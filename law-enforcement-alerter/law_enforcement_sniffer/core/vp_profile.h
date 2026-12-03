/**
 * vp_profile.h - signal classes and the detection profile of every channel
 *
 * Layer: 0 (core, pure)
 * How one channel is measured and judged. The signal class (vp_signal_class in vp_channels.h) follows
 * from the channel kind and the BAND of its frequency, never from a list of frequencies; the profile
 * follows from the class: DATA uses one whole-frame window that decides at once, everything else keeps
 * the 0.8 voice / PMR / discovery values.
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

// Profile of a channel (2.1: by its kind only; there is no data profile any more).
DetectProfile vp_detect_profile(ChannelKind kind, uint32_t freq);

// vp_window_above() with the profile's own number of hits.
bool vp_profile_window_above(const DetectProfile* profile, int32_t peak_dbm, uint32_t hits, int32_t high_dbm);
