/**
 * vp_view_settings.h - the settings screen (a view of the app's own; its rows are in core/vp_settings_rows.h)
 *
 * Layer: 3 (ui)
 * A View with a Locking model (ui/vp_settings_draw.h: the selection and a copy of the values). The GUI thread draws the model
 * alone; the main thread moves the selection, applies a key to the shared state (under state_lock, or through the alert,
 * diagnostics and state modules) and copies the state back into the model. UP / DOWN move the selection (a held key repeats),
 * LEFT / RIGHT change the value of the selected row, OK toggles a two-value row, runs an action or opens About; Back returns to the
 * radar. A calibration and Clear list queue a request for the radio worker and return to the radar so the progress is visible. The
 * screen opens and closes with a short beep (platform/vp_sound.h).
 * Every label and value is in the language of the screens: the Language row changes them all at the next frame.
 *
 * Not the firmware's VariableItemList: its rows live BY VALUE in an array that moves when it grows, so a pointer to a row dies
 * without a warning. Here a row is a position, and everything it shows is computed from the model when it is drawn.
 */
#pragma once

#include "platform/vp_state.h"

// Builds the view (app->settings_view), its model and the Back handler, and fills the model from the state.
void vp_settings_alloc(VineApp* app);
void vp_settings_free(VineApp* app);

// Copies the live state into the model and switches to the settings screen (the selection stays where it was).
void vp_settings_open(VineApp* app);

// Main thread, every UI_TICK_MS: copies the state into the model and redraws only when a value changed (the antenna after a failover, safe mode, the
// language, the "Reset" of Reset Settings).
void vp_settings_tick(VineApp* app);
