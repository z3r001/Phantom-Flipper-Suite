/**
 * vp_radar_draw.h - the picture of the radar view: the live radar, the calibration, the telemetry, the pages over it
 *
 * Layer: 3 (ui)
 * Screen 128 x 64 (the radar and the calibration share the lower part, which stays for the whole session):
 *   y  0 .. 10  mode (FontPrimary) and the state of the alerts; an alert inverts it into a banner
 *   y 12 .. 20  where the radio listens now: the frequency, then which channels of its list (UL / CH) that covers
 *   y 22 .. 29  the S-meter (-110 dBm .. threshold) and the RSSI in dBm
 *   y 31 .. 38  the threshold in dBm and how it is set (the sensitivity, or Manual)
 *   y 41 .. 51  the confirmed events of the session: three pills TDL / TUL / PMR
 *   y 53 .. 63  the LAST bar: the band, frequency and RSSI of the last hit, inverted for LAST_HIT_HOT_MS after it, framed later
 * The calibration replaces the four upper rows with its progress, a detection of the list (LEFT / RIGHT) with what is known about it.
 * The list of the keys (the first start, UP held) covers the whole screen.
 * Every word comes from core/vp_lang.c in the language of the snapshot. What stays literal is the same in both languages:
 * units (MHz, dBm), the names of the systems (TETRA, PMR), the tags (UL, DL, CH) and RSSI.
 */
#pragma once

#include <gui/gui.h>
#include <stdbool.h>

#include "platform/vp_state.h"

// The model of the radar view: a copy of the state taken by the main thread (no pointer into it), so drawing takes no lock.
typedef struct {
    UiSnapshot snap;
    bool last_hot; // the last hit is younger than LAST_HIT_HOT_MS (decided by the main thread when it took the copy)
} RadarModel;

// Draws the whole screen from `model` alone: the GUI thread calls it with the model locked by the view.
void vp_radar_draw(Canvas* canvas, const RadarModel* model);
