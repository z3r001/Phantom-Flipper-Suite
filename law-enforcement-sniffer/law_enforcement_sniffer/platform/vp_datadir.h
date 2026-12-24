/**
 * vp_datadir.h - the data folder of the app on the card
 *
 * Layer: 1 (platform)
 * 2.3: one copy of the code and of the two paths (/ext/apps_data and /ext/apps_data/law_enforcement_sniffer) for every module that writes
 * into the folder: the breadcrumb and the trace (vp_diag.c), the session log, the melodies, settings.cfg and uplink.cfg.
 * 2.3: and the copy of a file of the app's assets (assets/ next to the sources, unpacked by the firmware to APP_ASSETS_PATH when the app
 * starts) into a file of the card: the long fixed texts written to the card (the note of a report, the example melody) live there and
 * not in the image the loader copies into RAM.
 */
#pragma once

#include <stdbool.h>
#include <storage/storage.h>

// 2.3: the two assets copied to the card (assets/report/note.txt, assets/sounds/custom_melody.csv next to the sources).
#define ASSET_REPORT_NOTE    APP_ASSETS_PATH("report/note.txt") // line 1 of a report: CSVLOG_AI_NOTE, byte for byte (tests/test_csvlog.inc)
#define ASSET_MELODY_EXAMPLE APP_ASSETS_PATH("sounds/custom_melody.csv") // the example melody (MELODY_EXAMPLE_NAME), a valid file

// True when the folder exists after the call: created when it is not there.
bool vp_data_dir(Storage* storage);

// Opens `path` for writing. The file lives in the data folder, or in `folder` inside it (NULL: none). The folders are made only when the
// card refuses the file, which happens at the first start and after the owner deleted them: every other write saves the look-ups of
// two or three mkdir calls, and the radio waits for some of these writes. As after storage_file_open(), a File that was not opened
// may only be freed.
bool vp_data_file_open(Storage* storage, File* file, const char* path, FS_OpenMode mode, const char* folder);

// Copies the asset `asset_path` (an APP_ASSETS_PATH) to the open file `to`, from where `to` is. A file of 1 .. max_bytes bytes is copied
// whole and a '\n' is added when it does not end with one (an edited copy on the card still ends its line). Returns the bytes written
// to `to`; 0 when the asset is missing, empty, larger than max_bytes or a read or a write failed (what was written then stays).
uint32_t vp_asset_copy(Storage* storage, const char* asset_path, File* to, uint32_t max_bytes);
