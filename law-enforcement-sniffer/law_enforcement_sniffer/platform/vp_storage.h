/**
 * vp_storage.h - uplink.cfg and settings.cfg persistence (tmp file + rename, recovery from the tmp copy)
 *
 * Layer: 1 (platform)
 * /ext/apps_data/law_enforcement_sniffer/uplink.cfg: the radio worker saves (and deletes, see workers/vp_radio_worker.c); main loads once
 * before the worker starts.
 * /ext/apps_data/law_enforcement_sniffer/settings.cfg: every choice of the owner (core/vp_prefs.h). Main loads it once before the
 * views are built; the radio worker writes it when a choice changed (never a GUI callback).
 */
#pragma once

#include <stdbool.h>

#include "core/vp_channels.h"
#include "core/vp_prefs.h"
#include "platform/vp_state.h"

// Writes the list to disk. Returns true when uplink.cfg was replaced.
bool vp_storage_save_config(VineApp* app);

// Fills `list` from disk. Returns true when a valid file was loaded (it may be empty).
bool vp_storage_load_config(FrequencyList* list);

// Fills `prefs` from settings.cfg (settings.cfg.tmp when only that one is usable): the defaults without a file, and for every line
// that is not there or not understood.
void vp_storage_load_prefs(VpPrefs* prefs);

// Writes settings.cfg. Returns true when it was replaced; the choice stays active for this session either way.
bool vp_storage_save_prefs(const VpPrefs* prefs);

// Reset Settings: deletes settings.cfg and its temporary copy (uplink.cfg stays). True when neither is left.
bool vp_storage_remove_prefs(void);

// Deletes uplink.cfg and its temporary copy. True when uplink.cfg is gone.
bool vp_storage_remove_config(void);
