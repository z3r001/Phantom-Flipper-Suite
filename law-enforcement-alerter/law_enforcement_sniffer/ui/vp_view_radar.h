/**
 * vp_view_radar.h - the radar screen (main screen) and its key map
 *
 * Layer: 3 (ui)
 * The main thread copies the shared state into the view's model (every UI_TICK_MS and after a key); the GUI thread draws that
 * copy (ui/vp_radar_draw.c) and calls no lock. The input callback runs in the main thread and only edits state under
 * state_lock (no storage or radio call from a key handler).
 */
#pragma once

#include "platform/vp_state.h"

// Allocates the radar View (a Locking model holding the copy of the state, draw + input callbacks), stores it in
// app->radar_view and fills the model once.
View* vp_radar_alloc(VineApp* app);
void vp_radar_free(View* view);

// Main thread, every UI_TICK_MS: expires the alert banner, copies the state into the model and requests a repaint.
void vp_radar_tick(VineApp* app);
