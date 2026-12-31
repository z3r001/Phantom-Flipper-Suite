/**
 * vp_sysinfo.h - the facts of this Flipper that the About accordion shows
 *
 * Layer: 1 (platform)
 * Read when the accordion opens, on the main thread (never in a draw callback): the heap from the memory manager
 * (memmgr_get_free_heap / _minimum_free_heap / _total_heap), the firmware's version name and API version, and the size of this
 * .fap on the card: the loader gives the path the app was launched from (loader_get_application_launch_path), the storage its
 * size (storage_common_stat). A fact the firmware does not give stays 0 / "" and the accordion says "unknown" for it.
 * The radio that measures is not read here: it is in the shared state (the caller copies it).
 */
#pragma once

#include "core/vp_about.h"

// Fills `info` (heap, firmware, API, .fap size); `info->radio` and `info->ext_chip_version` are left for the caller.
void vp_sysinfo_read(VpSysInfo* info);

// Whether a block of `bytes` (plus HEAP_RESERVE_BYTES for the firmware) fits the largest free block of the heap now. Any
// thread. `what` names the feature in the log line of a refusal.
bool vp_heap_allows(size_t bytes, const char* what);

// The largest size, from `least` to `most`, that vp_heap_allows() would grant now beside `beside` bytes (`least` when even that is too much).
size_t vp_heap_room(size_t beside, size_t least, size_t most);
