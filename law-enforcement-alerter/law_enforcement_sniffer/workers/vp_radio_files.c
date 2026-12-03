#include "workers/vp_radio_files.h"

#include <furi.h>
#include <storage/storage.h>
#include <string.h>

#include "core/vp_config.h"

// ============================================================================
// THE RADIO WORKER'S FILE WORK (the session log has its own module, workers/vp_radio_log.c)
// ============================================================================

// Deletes uplink.cfg. RAM is cleared only if the file is really gone, so the screen
// never claims "empty" while the old list would come back on the next start.
void vp_radio_files_reset_uplinks(VineApp* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    const bool removed = storage_simply_remove(storage, CONFIG_FULL_PATH);
    storage_simply_remove(storage, CONFIG_TEMP_PATH);
    furi_record_close(RECORD_STORAGE);

    if(!removed) {
        FURI_LOG_E(TAG, "Could not delete %s", CONFIG_FULL_PATH);
        return;
    }

    furi_mutex_acquire(app->freq_list_lock, FuriWaitForever);
    vp_frequency_list_clear(&app->freq_list);
    furi_mutex_release(app->freq_list_lock);

    memset(app->uplink_detect, 0, sizeof(app->uplink_detect));
    memset(app->pmr_detect, 0, sizeof(app->pmr_detect));
    memset(&app->scheduler, 0, sizeof(app->scheduler));

    // The mode stays what it is (1.0: there is no discovery mode any more). MONITOR_UL has nothing to measure until the full
    // calibration discovers the stations again: BACK long, or the next start (it finds no list); HYBRID and PMR go on with PMR.
    FURI_LOG_I(TAG, "Uplink list deleted");
}
