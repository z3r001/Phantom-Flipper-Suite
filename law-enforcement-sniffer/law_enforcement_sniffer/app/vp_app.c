#include "app/vp_app.h"

#include <furi.h>
#include <loader/loader.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <notification/notification_messages.h>
#include <stdlib.h>
#include <string.h>

#include "core/vp_channels.h"
#include "core/vp_config.h"
#include "core/vp_util.h"
#include "platform/vp_diag.h"
#include "platform/vp_power.h"
#include "platform/vp_csvlog_file.h"
#include "platform/vp_state.h"
#include "platform/vp_storage.h"
#include "ui/vp_view_radar.h"
#include "ui/vp_view_settings.h"
#include "platform/vp_melody_store.h"
#include "platform/vp_sound.h"
#include "platform/vp_lang_store.h" // 2.0: the pack of a language that is not built in
#include "workers/vp_gps.h"
#include "workers/vp_radio_log.h"
#include "workers/vp_radio_worker.h"

// ============================================================================
// DISPATCHER CALLBACKS
// ============================================================================

// Back reaches this callback when the current view neither consumes it nor has a previous-view callback (the radar).
// Returning false stops the ViewDispatcher event loop: the app leaves at once (2.0: no report to write first; the radio worker
// writes the last lines of the session log on its way out, joined by vp_app_free()).
static bool app_navigation_callback(void* context) {
    UNUSED(context);
    return false;
}

// 2.0, main thread: the GPS runs only while its switch is on (settings.cfg, off by default), the dev board answered at the start
// (the radio's start-up decided it: the probe of the external CC1101 also decides the 5 V of the header the GPS shares,
// platform/vp_power.h) and no safe mode is in force. One start per "on"; a start that finds the USART busy, or hears no $GP / $GN
// sentence within GPS_NMEA_WAIT_MS, gives everything back and switches the GPS off (saved). The moves of the switch are counted
// (gps_moves), not sampled: an Off and an On between two ticks start it over.
static void app_gps_tick(VineApp* app) {
    const bool safe_mode = vp_diag_safe_mode(); // its own lock: never under state_lock
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    const bool wanted = app->prefs.gps && app->dev_board && app->app_running && !safe_mode;
    const bool radio_ready = app->radio_ready;
    const bool heard = app->gps_heard;
    const uint32_t moves = app->gps_moves;
    furi_mutex_release(app->state_lock);
    const bool mute = app->gps_started && !heard &&
                      ((app->gps == NULL) || vp_ticks_elapsed(furi_get_tick(), app->gps_start_tick, furi_ms_to_ticks(GPS_NMEA_WAIT_MS)));
    if(app->gps_started && (!wanted || (moves != app->gps_moves_seen) || mute)) {
        if(mute) FURI_LOG_W(TAG, "GPS: %s: switched off", (app->gps == NULL) ? "it could not start" : "no $GP / $GN sentence within 3 s");
        vp_gps_stop(app, app->gps); // a running GPS, or the "Busy" of a start the USART refused
        app->gps = NULL;
        app->gps_started = false;
        if(mute) vp_state_set_gps(app, false); // one more move: nothing starts again until the switch goes on
        return;
    }
    if(wanted && radio_ready && !app->gps_started && (moves != app->gps_moves_seen)) {
        app->gps_moves_seen = moves;
        app->gps_started = true;
        app->gps_start_tick = furi_get_tick();
        app->gps = vp_gps_start(app);
    }
}

// Main thread, every UI_TICK_MS.
static void app_tick_callback(void* context) {
    VineApp* app = context;
    vp_radar_tick(app);
    vp_settings_tick(app);
    app_gps_tick(app);
    vp_sound_tick(app); // 2.0: a sound whose last frame has played is reaped, the one that waited starts
}

// ============================================================================
// APPLICATION LIFECYCLE
// ============================================================================

VineApp* vp_app_alloc(const VpPrefs* prefs, bool prefs_found) {
    VP_BOOT("A", "allocating VineApp");
    VineApp* app = malloc(sizeof(VineApp)); // never NULL: see the note above vp_storage_save_config()
    memset(app, 0, sizeof(VineApp));
    app->main_thread = furi_thread_get_current_id();

    VP_BOOT("B", "before mutex allocation");
    app->state_lock = furi_mutex_alloc(FuriMutexTypeNormal);
    app->freq_list_lock = furi_mutex_alloc(FuriMutexTypeNormal);
    vp_power_5v_init(&app->power5v); // 2.0: the 5 V of the header, shared by the external CC1101 and the GPS
    app->gps = NULL; // 2.0: started by app_gps_tick() only while the GPS is switched on
    app->gps_started = false;
    app->gps_moves = 1U; // the start counts as a move: a switch that is on at the start starts the GPS
    app->gps_moves_seen = 0U;
    VP_BOOT("C", "mutexes allocated");

    // The diagnostics were opened by the entry point (law_enforcement_sniffer.c): an unfinished previous run is already a recorded crash.
    VP_BOOT("D", "the diagnostics are open since the entry point");
    VP_BOOT("E", "the state of the previous run is evaluated");

    // Persistence: the saved uplink list is loaded. A start begins in HYBRID (1.0), or (2.1) in the mode kept by settings.cfg. A start
    // without a usable list (no file, an empty one, or two copies that cannot be read) runs the full calibration at once, the one BACK short starts: it
    // discovers the TETRA stations and saves their uplinks. With a list the quick calibration only measures the noise floor.
    VP_BOOT("F", "before loading the uplink list");
    const bool loaded = vp_storage_load_config(&app->freq_list);
    const bool have_list = loaded && (app->freq_list.count > 0U);
    // The owner's choices (settings.cfg), read by the entry point right after the breadcrumb (the debug trace is one of them):
    // before any view is built (the settings list takes its labels from the language). 2.0: a first start (no file yet) writes the defaults at once, so the card always
    // holds the file the owner can read and edit (the radio worker writes it in its first pass).
    app->prefs = *prefs;
    app->prefs_save_request = !prefs_found;
    // 2.0: a language that is not built in: its pack, before any view takes a text (NULL: English texts, platform/vp_lang_store.h)
    app->lang_pack = vp_lang_store_load(app->prefs.language);
    vp_lang_use_pack(app->lang_pack);
    app->language_pick = app->prefs.language;
    app->language_picking = false;
    VP_BOOT("G", "uplink list and settings loaded");

    app->app_running = true;
    app->reports_cleared = -1; // 2.2: Clear Reports did not run yet
    app->mode = vp_prefs_start_mode(&app->prefs); // 2.1: every choice of the owner comes back from settings.cfg
    app->threshold_mode = app->prefs.threshold_mode;
    app->sensitivity = app->prefs.sensitivity;
    app->manual_threshold_dbm = app->prefs.manual_dbm;
    app->muted = app->prefs.muted;
    for(size_t i = 0; i < VP_ARRAY_LEN(app->noise_floor_dbm); i++) {
        app->noise_floor_dbm[i] = NOISE_FLOOR_DEFAULT;
    }
    app->siren_level = app->prefs.siren_level;
    app->stealth = app->prefs.stealth; // its backlight goes off when the notifier is open
    vp_telemetry_reset(&app->telemetry); // 1.2: the radar's counters start at zero with the session, and only here
    vp_tx_reset(&app->tx); // 2.1: no transmission is followed yet
    // 2.0: the session log. Nothing is allocated here: its file is named after the clock (a random name without a valid one, never
    // a made-up date), its buffer comes with its first line, while the log is on (the 29.6 KB report of 1.2 is gone).
    VpDateTime session_start;
    const bool clock_valid = vp_csvlog_clock(&session_start);
    app->session_start_tick = furi_get_tick();
    vp_radio_log_begin(&app->session_log, app->session_start_tick, clock_valid ? &session_start : NULL, furi_hal_random_get());
    VP_BOOT("H", "session log prepared (no buffer yet)");
    // The noise floor is measured before alerting; without a list the discovery comes with it (nothing to watch otherwise).
    app->calibrate_request = have_list ? CalibrateQuick : CalibrateFull;
    app->current_rssi_dbm = RSSI_MIN_DBM;
    app->current_kind = have_list ? KindUplink : KindPmr; // the first channel HYBRID measures
    FURI_LOG_I(
        TAG,
        "v" APP_VERSION_FULL " start: %lu uplinks loaded, mode %s, %s",
        app->freq_list.count,
        vp_mode_name(app->mode),
        (app->calibrate_request == CalibrateFull) ? "no usable uplink list: full calibration (discovery)" : "quick calibration");
    // 2.1: the log line is kept short for the image size; the full statement: reception at 381 MHz is confirmed on the author's Flipper
    FURI_LOG_W(
        TAG, "UL 380-385 MHz: below CC1101 spec (387-464), HAL accepts");

    FURI_LOG_I(TAG, "Siren: peak >= %d dBm, pause %lu ms", RSSI_EXTREME_THRESHOLD_DBM, (uint32_t)ALERT_PAUSE_MS);

    VP_BOOT("I", "before opening the notification service");
    app->notifier = furi_record_open(RECORD_NOTIFICATION);
    if(app->stealth) notification_message(app->notifier, &sequence_display_backlight_off); // 2.1: Stealth was kept: the screen starts dark
    VP_BOOT("J", "notification service open");

    app->radar_view = vp_radar_alloc(app);
    VP_BOOT("K", "radar view allocated");
    vp_settings_alloc(app);
    VP_BOOT("L", "settings view allocated"); // 2.0: the About accordion takes its heap only while it is open

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, app_navigation_callback);
    view_dispatcher_set_tick_event_callback(
        app->view_dispatcher, app_tick_callback, furi_ms_to_ticks(UI_TICK_MS));
    view_dispatcher_add_view(app->view_dispatcher, ViewIdRadar, app->radar_view);
    view_dispatcher_add_view(app->view_dispatcher, ViewIdSettings, app->settings_view);
    VP_BOOT("O", "view dispatcher configured");

    VP_BOOT("P", "before opening the GUI record");
    app->gui = furi_record_open(RECORD_GUI);
    VP_BOOT("Q", "GUI record open");
    VP_BOOT("R", "before attaching the dispatcher to the GUI");
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewIdRadar); // 2.0: no splash: the radar at once
    VP_BOOT("S", "dispatcher attached, radar shown");

    VP_BOOT("T", "before radio thread allocation");
    app->radio_thread = furi_thread_alloc_ex("LesRadio", 4096, vp_radio_worker, app);
    VP_BOOT("U", "radio thread allocated");
    vp_sound_init(app); // 2.0: no buzzer thread: a timer of the firmware's timer service renders the sounds
    VP_BOOT("V", "sound timer allocated");

    return app;
}

void vp_app_free(VineApp* app) {
    vp_diag_enter(VpOpExit); // a crash in the teardown is recorded (not quarantined: there is no feature to switch off)
    // Stop and join both workers first: they use the locks, the notifier and the storage.
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->app_running = false;
    const bool was_stealth = app->stealth;
    const bool exit_quiet = app->stealth || app->muted;
    const SirenLevel exit_level = app->siren_level;
    furi_mutex_release(app->state_lock);

    furi_thread_join(app->radio_thread);
    furi_thread_free(app->radio_thread);
    vp_gps_stop(app, app->gps); // 2.0: the GPS (when it runs): its USART, the expansion service and its share of the 5 V given back
    app->gps = NULL;
    app->gps_started = false;
    vp_sound_deinit(app); // a sound that still plays fades out (SIREN_RELEASE_MS); every requester is gone
    vp_sound_exit_beep(exit_quiet, exit_level); // 2.3: the short double beep of leaving the app

    // Leave the display the way the user's own backlight setting wants it.
    if(was_stealth) {
        notification_message(app->notifier, &sequence_display_backlight_on);
    }

    // The dispatcher detaches its viewport from the GUI inside _free(), so the GUI
    // record must be closed only after it.
    view_dispatcher_remove_view(app->view_dispatcher, ViewIdRadar);
    view_dispatcher_remove_view(app->view_dispatcher, ViewIdSettings);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_GUI);

    vp_radar_free(app->radar_view);
    vp_settings_free(app);
    vp_lang_use_pack(NULL); // 2.0: no view is left to read it
    vp_lang_store_free(app->lang_pack);
    app->lang_pack = NULL;

    furi_record_close(RECORD_NOTIFICATION);

    vp_power_5v_deinit(&app->power5v); // every user of the 5 V is gone (the radio worker, the GPS)
    furi_mutex_free(app->state_lock);
    furi_mutex_free(app->freq_list_lock);
    free(app);
    vp_diag_close(); // last: a clean end, every worker is gone
}

void vp_app_run(VineApp* app) {
    // The radio first: looking for a module and measuring the noise floors takes about two seconds, and nothing in it waits for the
    // melodies (the folder is read, the example written when there is none, the chosen file checked).
    furi_thread_start(app->radio_thread);
    vp_melody_store_init(app);
    vp_diag_leave(VpOpBoot); // the start-up is over: from here the operations enter and leave on their own

    // Blocks until the navigation callback (Back on the radar) stops the event
    // loop. Input events and the repaint tick are only delivered while this call is running.
    view_dispatcher_run(app->view_dispatcher);
}

void vp_app_relaunch(void) {
    // 2.2: Reset Settings. Every thread of the app is gone (vp_app_free): nothing can write settings.cfg again. The file is deleted, then
    // the loader starts this same .fap again once this entry point has returned, from the path it was started from (no path is
    // written into the program: the owner may keep the .fap in any folder).
    (void)vp_storage_remove_prefs();
    Loader* loader = furi_record_open(RECORD_LOADER);
    FuriString* path = furi_string_alloc();
    if(loader_get_application_launch_path(loader, path)) {
        loader_enqueue_launch(loader, furi_string_get_cstr(path), NULL, LoaderDeferredLaunchFlagGui);
        FURI_LOG_I(TAG, "Reset Settings: %s starts again", furi_string_get_cstr(path));
    } else {
        FURI_LOG_W(TAG, "Reset Settings: the launch path is unknown, start the app again by hand");
    }
    furi_string_free(path);
    furi_record_close(RECORD_LOADER);
}
