/**
 * vp_storage.h - uplink.cfg and settings.cfg persistence (tmp file + rename, recovery from the tmp copy)
 *
 * Layer: 1 (platform)
 * /ext/apps_data/law_enforcement_sniffer/uplink.cfg: the radio worker saves (and deletes, see workers/vp_radio_worker.c); main loads once
 * before the worker starts.
 * /ext/apps_data/law_enforcement_sniffer/settings.cfg (1.1): the language of the screens and the siren tone (core/vp_prefs.h). Main loads it
 * once before the views are built; the radio worker writes it when the owner changed one of them (never a GUI callback).
 */
#pragma once

#include <stdbool.h>

#include "core/vp_channels.h"
#include "core/vp_prefs.h"
#include "platform/vp_state.h"

// Writes the list to disk. Returns true when uplink.cfg was replaced.
bool vp_storage_save_config(VineApp* app);

// 2.0: the first start of Law Enforcement Sniffer takes over the data of Vine Poliția PRO 1.x: LEGACY_STORAGE_PATH is renamed to
// STORAGE_PATH when only the old folder exists (the uplink list, settings.cfg, any old custom.cfg, the old reports and traces come
// along). Nothing is merged or overwritten: when both folders exist the old one stays where it is. Called first in the entry
// point (before the breadcrumb, which lives in the folder). Returns true when the folder was taken over.
bool vp_storage_migrate_legacy(void);

// Fills `list` from disk. Returns true when a valid file was loaded (it may be empty).
bool vp_storage_load_config(FrequencyList* list);

// Fills `prefs` from settings.cfg (settings.cfg.tmp when only that one is usable). Returns true when a file was read; the
// defaults (Romanian, the classic tone) are kept otherwise, and for every line that is not understood.
bool vp_storage_load_prefs(VpPrefs* prefs);

// Writes settings.cfg. Returns true when it was replaced; the choice stays active for this session either way.
bool vp_storage_save_prefs(const VpPrefs* prefs);

// 2.1 (Reset Settings): deletes settings.cfg and its temporary copy (uplink.cfg stays). True when neither is left.
bool vp_storage_remove_prefs(void);

// 2.3: deletes uplink.cfg and its temporary copy. True when uplink.cfg is gone.
bool vp_storage_remove_config(void);
