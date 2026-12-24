/**
 * vp_app.h - application lifecycle (allocate, run, free)
 *
 * Layer: 4 (app)
 * The only place that knows every module. Teardown order is a contract (checked by
 * tests/check_source_contracts.py): stop request -> join / free the radio worker -> stop the GPS ->
 * end the sound -> remove views -> free dispatcher -> close GUI -> free views -> close
 * notification -> free locks -> free app.
 */
#pragma once

#include "platform/vp_state.h"

// `prefs` = settings.cfg as the entry point read it (`prefs_found` = the file was there: a first start writes the defaults).
VineApp* vp_app_alloc(const VpPrefs* prefs, bool prefs_found);

// Starts the radio worker, loads the melodies, then blocks in the ViewDispatcher event loop until Back leaves the app.
void vp_app_run(VineApp* app);

void vp_app_free(VineApp* app);

// Reset Settings asked for a restart (vp_state_restart_requested, read before vp_app_free): settings.cfg is deleted and the loader
// is asked to start the app again from its own launch path once the entry point returns. Called after vp_app_free (no thread is left).
void vp_app_relaunch(void);
