#include "platform/vp_state.h"

#include <string.h>

bool vp_state_is_running(VineApp* app) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    const bool running = app->app_running;
    furi_mutex_release(app->state_lock);
    return running;
}

void vp_state_set_language(VineApp* app, VpLanguage language) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    if(app->prefs.language != language) {
        app->prefs.language = language;
        app->prefs_save_request = true;
    }
    furi_mutex_release(app->state_lock);
}

void vp_state_request_restart(VineApp* app) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->restart_requested = true;
    app->prefs_save_request = false; // the file is to be gone, not rewritten
    furi_mutex_release(app->state_lock);
}

bool vp_state_restart_requested(VineApp* app) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    const bool restart = app->restart_requested;
    furi_mutex_release(app->state_lock);
    return restart;
}

void vp_state_request_reports_clear(VineApp* app) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->reports_clear_request = true;
    furi_mutex_release(app->state_lock);
}

// The new last hit of the radar; `count` also counts it in its band (a transmission that goes on is not counted again).
void vp_state_record_hit(VineApp* app, ChannelKind kind, uint32_t freq_hz, int32_t rssi_dbm, bool count) {
    const uint32_t now = furi_get_tick();
    const VpHitBand band = vp_hit_band(kind, freq_hz);
    VpDateTime clock;
    (void)vp_csvlog_clock(&clock); // a clock that was never set still tells one hit from the next
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    if(count) {
        (void)vp_telemetry_record(&app->telemetry, band, freq_hz, rssi_dbm, now);
        vp_history_add(&app->history, band, freq_hz, rssi_dbm, &clock);
    } else {
        vp_telemetry_touch(&app->telemetry, band, freq_hz, rssi_dbm, now);
        vp_history_follow(&app->history, band, freq_hz, rssi_dbm);
        if(app->alert_active && (app->alert_kind == kind)) app->alert_frequency = freq_hz; // the banner names the centre
    }
    furi_mutex_release(app->state_lock);
}

void vp_state_end_hit(VineApp* app, ChannelKind kind, uint32_t lasted_ms) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    vp_history_end(&app->history, vp_hit_band(kind, 0U), lasted_ms);
    furi_mutex_release(app->state_lock);
}

VpPage vp_state_page_locked(const VineApp* app) {
    if(app->keys_page != KeysHidden) return VpPageKeys;
    return (app->hit_shown > 0U) ? VpPageHit : VpPageNone;
}

void vp_state_close_pages_locked(VineApp* app) {
    app->keys_page = KeysHidden;
    app->hit_shown = 0U;
}

// state_lock held: a switch of settings.cfg changed, the radio worker writes the file in its next pass.
static void state_set_switch(VineApp* app, bool* field, bool on) {
    if(*field != on) {
        *field = on;
        app->prefs_save_request = true;
    }
}

void vp_state_set_csv_log(VineApp* app, bool on) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    state_set_switch(app, &app->prefs.csv_log, on);
    furi_mutex_release(app->state_lock);
}

void vp_state_set_nfc_report(VineApp* app, bool on) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    state_set_switch(app, &app->prefs.nfc_report, on);
    furi_mutex_release(app->state_lock);
}

void vp_state_set_debug_trace(VineApp* app, bool on) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    state_set_switch(app, &app->prefs.debug_trace, on);
    furi_mutex_release(app->state_lock);
}

void vp_state_set_gps(VineApp* app, bool on) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    if(app->prefs.gps != on) app->gps_moves++;
    state_set_switch(app, &app->prefs.gps, on);
    furi_mutex_release(app->state_lock);
}

// state_lock held: what the GPS row says now.
static VpGpsStatus state_gps_status(const VineApp* app, uint32_t now) {
    if(!app->prefs.gps) return VpGpsOff;
    if(app->gps_busy) return VpGpsBusy;
    if(!app->gps_heard || ((uint32_t)(now - app->gps_data_tick) > GPS_DATA_MAX_AGE_MS)) return VpGpsSilent;
    return vp_gps_fix_fresh(&app->gps_fix, app->gps_fix_tick, now, GPS_FIX_MAX_AGE_MS) ? VpGpsFixed : VpGpsSearching;
}

bool vp_state_gps_position(VineApp* app, VpGpsFix* fix) {
    const uint32_t now = furi_get_tick();
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    const bool fresh = app->prefs.gps && vp_gps_fix_fresh(&app->gps_fix, app->gps_fix_tick, now, GPS_FIX_MAX_AGE_MS);
    if(fresh) *fix = app->gps_fix;
    furi_mutex_release(app->state_lock);
    return fresh;
}

void vp_state_choose_mode_locked(VineApp* app, AppMode mode) {
    app->mode = ((uint32_t)mode < (uint32_t)ModeCount) ? mode : MODE_AT_START; // kept in settings.cfg by the next sync
}

void vp_state_set_auto_scan(VineApp* app, VpAutoScan period) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    if((uint32_t)period >= (uint32_t)AutoScanCount) period = AutoScanOff;
    if(app->prefs.auto_scan != period) {
        app->prefs.auto_scan = period;
        app->prefs_save_request = true;
    }
    furi_mutex_release(app->state_lock);
}

void vp_state_set_auto_calibration(VineApp* app, VpAutoCal period) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    if((uint32_t)period >= (uint32_t)AutoCalCount) period = AutoCalOff;
    if(app->prefs.auto_calibration != period) {
        app->prefs.auto_calibration = period;
        app->prefs_save_request = true;
    }
    furi_mutex_release(app->state_lock);
}

void vp_state_set_custom_sound(VineApp* app, bool on) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    if(app->prefs.custom_sound != on) {
        app->prefs.custom_sound = on;
        app->prefs_save_request = true;
    }
    furi_mutex_release(app->state_lock);
}

void vp_state_sync_prefs_locked(VineApp* app) {
    VpPrefs* prefs = &app->prefs;
    if(app->restart_requested) return; // Reset Settings: nothing more is written, the file is deleted at the end
    const bool threshold_changed = (prefs->threshold_mode != app->threshold_mode);
    const bool changed = (prefs->mode != app->mode) || threshold_changed || (prefs->sensitivity != app->sensitivity) ||
                         (prefs->manual_dbm != app->manual_threshold_dbm) || (prefs->muted != app->muted) ||
                         (prefs->stealth != app->stealth) || (prefs->siren_level != app->siren_level);
    if(!changed) return;
    prefs->mode = app->mode;
    prefs->threshold_mode = app->threshold_mode;
    prefs->sensitivity = app->sensitivity;
    prefs->manual_dbm = app->manual_threshold_dbm;
    prefs->muted = app->muted;
    prefs->stealth = app->stealth;
    prefs->siren_level = app->siren_level;
    app->prefs_save_request = true;
}

void vp_state_take_snapshot(VineApp* app, UiSnapshot* snap) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    // A queued request counts as "calibrating" already: the keys are ignored from the
    // moment it is queued, so the screen must not show the radar for that short time.
    snap->language = app->prefs.language;
    snap->calibrating = app->calibrating || (app->calibrate_request != CalibrateNone);
    snap->calibrating_full = app->calibrating ? app->calibrating_full : (app->calibrate_request == CalibrateFull);
    snap->calibrate_percent = app->calibrate_percent;
    snap->mode = app->mode;
    snap->threshold_mode = app->threshold_mode;
    snap->sensitivity = app->sensitivity;
    snap->manual_dbm = app->manual_threshold_dbm;
    memcpy(snap->floors, app->noise_floor_dbm, sizeof(snap->floors));
    snap->look = app->current_look;
    snap->rssi_dbm = app->current_rssi_dbm;
    snap->muted = app->muted;
    snap->stealth = app->stealth;
    snap->auto_scan = app->prefs.auto_scan;
    snap->siren_level = app->siren_level;
    snap->alert_active = app->alert_active;
    snap->alert_kind = app->alert_kind;
    snap->alert_frequency = app->alert_frequency;
    snap->csv_log = app->prefs.csv_log;
    snap->nfc_report = app->prefs.nfc_report;
    snap->csvlog_failed = app->csvlog_failed;
    snap->gps = app->prefs.gps;
    snap->dev_board = app->dev_board;
    snap->gps_status = state_gps_status(app, furi_get_tick());
    snap->gps_satellites = app->gps_fix.satellites;
    snap->antenna = app->active_radio;
    snap->telemetry = app->telemetry;
    snap->keys_page = app->keys_page;
    snap->hit_shown = app->hit_shown;
    snap->hit_count = (uint8_t)vp_history_count(&app->history);
    const VpHit* hit = vp_history_at(&app->history, app->hit_shown);
    memset(&snap->hit, 0, sizeof(snap->hit));
    if(hit != NULL) snap->hit = *hit;
    snap->custom = app->custom;
    snap->custom.on = app->prefs.custom_sound;
    snap->auto_calibration = app->prefs.auto_calibration;
    const bool cleared_shown = (app->reports_cleared >= 0) && ((uint32_t)(furi_get_tick() - app->reports_cleared_tick) < SETTINGS_RESET_DONE_MS);
    snap->reports_cleared = cleared_shown ? app->reports_cleared : -1;
    furi_mutex_release(app->state_lock);

    furi_mutex_acquire(app->freq_list_lock, FuriWaitForever);
    snap->uplink_count = app->freq_list.count;
    furi_mutex_release(app->freq_list_lock);
}

bool vp_state_add_uplink(VineApp* app, uint32_t uplink) {
    furi_mutex_acquire(app->freq_list_lock, FuriWaitForever);
    const bool added = vp_frequency_list_add(&app->freq_list, uplink);
    furi_mutex_release(app->freq_list_lock);
    return added;
}
