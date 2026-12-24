/**
 * vp_radio_files.h - the file work of the radio worker: the uplink list (the session log is in workers/vp_radio_log.c)
 *
 * Layer: 2 (workers)
 * Part of the radio worker thread (workers/vp_radio_worker.c calls it, nothing else does): every write and every deletion on the
 * card that a key asked for runs here, never in a key handler, and holds no lock while the card works; the results are published
 * under state_lock (the uplink list under freq_list_lock).
 */
#pragma once

#include "platform/vp_state.h"

// Deletes uplink.cfg (Clear Uplink List). The list, the detectors of the channels and the scheduler are cleared only when the file is
// really gone, so the screen never claims an empty list that the next start would bring back. False: the card refused, everything stays.
bool vp_radio_files_reset_uplinks(VineApp* app);
