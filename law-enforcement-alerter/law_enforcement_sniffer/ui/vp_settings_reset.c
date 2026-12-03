#include "ui/vp_settings_reset.h"

#include <furi.h>

#include "core/vp_config.h"
#include "platform/vp_alert.h"
#include "platform/vp_diag.h"
#include "platform/vp_melody_store.h"

void vp_settings_reset_defaults(VineApp* app) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    const bool quiet = app->muted || app->stealth; // what the owner had chosen: a muted or stealthy radar confirms silently
    furi_mutex_release(app->state_lock);

    // the switches that other threads follow, through their own setters
    vp_alert_apply_stealth(app, StealthOff);
    vp_diag_set_trace_enabled(false);
    vp_state_set_debug_trace(app, false);
    vp_state_set_csv_log(app, true);
    vp_state_set_auto_scan(app, AutoScanOff);
    vp_state_set_gps(app, false);
    vp_state_set_custom_sound(app, false); // the built-in siren; the .csv files on the card are never touched

    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    vp_state_choose_mode_locked(app, ModeHybrid);
    app->threshold_mode = ThresholdAuto;
    app->sensitivity = SENSITIVITY_DEFAULT;
    app->manual_threshold_dbm = MANUAL_THRESHOLD_DEFAULT;
    app->muted = false;
    app->siren_level = SIREN_LEVEL_DEFAULT;
    furi_mutex_release(app->state_lock);

    vp_state_finish_settings_reset(app); // clears custom_file too: the first file of the folder is the choice again
    vp_melody_store_refresh(app); // the melody block is dropped (Custom Off); writes nothing to settings.cfg (remember = false)
    if(!quiet) vp_alert_confirm_beep(app);
}
