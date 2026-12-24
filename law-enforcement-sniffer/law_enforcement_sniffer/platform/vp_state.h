/**
 * vp_state.h - the shared application state (VineApp) and its two read helpers
 *
 * Layer: 1 (platform)
 * One struct owns every object of the app. Who may touch what is written next to each field:
 *   state_lock       the shared UI / worker state
 *   freq_list_lock   the saved uplink list (never held together with state_lock)
 *   worker private   scheduler, detector states: the radio worker only
 *   main private     the GPS handle, the About taps, the language being picked (see below)
 * The GUI types appear here only as pointers owned by the lifecycle code (app/vp_app.c).
 */
#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <notification/notification_messages.h>
#include <stdbool.h>
#include <stdint.h>

#include "core/vp_cc1101.h"
#include "core/vp_channels.h"
#include "core/vp_config.h"
#include "core/vp_detect.h"
#include "core/vp_lang.h"
#include "core/vp_prefs.h"
#include "core/vp_settings_rows.h"
#include "core/vp_siren.h"
#include "core/vp_telemetry.h"
#include "core/vp_txtrack.h"
#include "core/vp_watchdog.h"
#include "core/vp_nmea.h"
#include "platform/vp_csvlog_file.h"
#include "platform/vp_power.h"
#include "platform/vp_sound.h"

typedef enum {
    ViewIdRadar = 0,
    ViewIdSettings,
} ViewId;

// SettingsItem, the rows of the settings list in their order, is in core/vp_settings_rows.h (1.1).

typedef enum {
    CalibrateNone = 0,
    CalibrateQuick,
    CalibrateFull,
} CalibrateRequest;

typedef struct VineApp VineApp;

// The pauses between the alerts of one band. Every band has its own: a walkie-talkie next to the Flipper must not cost the police siren
// its turn.
typedef struct {
    uint32_t notify_tick; // the last LED / vibration alert
    uint32_t sound_tick; // the start of the last siren or roger beep (valid only when `sounded`)
    bool sounded; // false until the first one, which no pause may hold back
} VpAlertPause;

struct VineApp {
    FuriMutex* state_lock;
    FuriMutex* freq_list_lock;
    NotificationApp* notifier;
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    View* radar_view;
    View* settings_view; // 1.2: the settings screen, a view of the app's own (ui/vp_view_settings.c), registered as ViewIdSettings
    bool settings_shown; // main thread only: which of the two screens the ticks keep up to date
    FuriThread* radio_thread;
    VpSound sound; // 2.0: the siren, its preview and the beep, rendered by a timer of the firmware's timer service (platform/vp_sound.h)
    FuriThreadId main_thread; // the thread that allocated the app (its stack watermark in the trace); written once
    VpPower5v power5v; // 2.0: the 5 V of the header, shared by the external CC1101 and the GPS (its own lock)
    // ---- 2.0, the GPS (workers/vp_gps.h). Main thread only: its handle (NULL while it does not run), whether a start was made for
    //      the switch as it stands (one attempt per "on": a USART that another program holds is not tried again every tick) and
    //      gps_moves when it was made ----
    struct VpGps* gps;
    bool gps_started;
    uint32_t gps_moves_seen;
    uint32_t gps_start_tick; // 2.0: when the last start was made (the first $GP / $GN sentence must come within GPS_NMEA_WAIT_MS)

    // ---- uplink list: written only by the radio worker (and by main before the
    //      worker starts); every access goes through freq_list_lock ----
    FrequencyList freq_list;

    // ---- the session log on the card (2.0, platform/vp_csvlog_file.h, workers/vp_radio_log.c): radio worker private, no lock.
    //      Its buffer is on the heap only while the log is on; the other threads see csvlog_failed below, under state_lock ----
    VpSessionLog session_log;
    uint32_t session_start_tick; // written once before the workers start

    // ---- radio worker private state (no lock: touched by the radio worker only) ----
    Scheduler scheduler;
    DetectState uplink_detect[MAX_FREQUENCIES];
    DetectState pmr_detect[PMR_CHANNEL_COUNT];
    FreqWatchdog watchdog; // 1.2: the carriers that never go away (core/vp_watchdog.h): a fixed table, no allocation
    VpTxTrack tx; // 2.1: the transmissions the scan follows, one per band (core/vp_txtrack.h); radio worker only, no lock
    // 2.2 state_lock: Reset Settings: the app ends, settings.cfg is deleted after every thread stopped and the app starts again
    // (app/vp_relaunch.c). From the moment it is set no choice is written to settings.cfg any more (vp_state_request_restart).
    bool restart_requested;
    bool reports_clear_request; // 2.2 state_lock: Clear Reports (consumed by the radio worker, which owns the session log)
    int32_t reports_cleared; // 2.2 state_lock: the reports the last Clear Reports deleted (-1: not run yet)
    uint32_t reports_cleared_tick; // 2.2 state_lock: when it ran; its button shows the count for SETTINGS_RESET_DONE_MS
    VpAlertPause alert_pause[VpTxLaneCount]; // radio worker only, no lock

    // ---- shared state, protected by state_lock ----
    bool app_running;
    bool muted;
    bool stealth;
    VpOkTaps ok_taps; // 2.3: the triple OK of the radar (core/vp_keys.h)
    SirenLevel siren_level; // volume of the siren sound; Off = LED and vibration only
    // ---- the choices kept in settings.cfg (1.1): loaded by main before the workers start (platform/vp_storage.c), changed by the
    //      settings list, written to the card by the radio worker when prefs_save_request is set (it consumes the flag) ----
    VpPrefs prefs;
    bool prefs_save_request;
    AppMode mode;
    ThresholdMode threshold_mode;
    uint8_t sensitivity;
    int8_t manual_threshold_dbm;
    int8_t noise_floor_dbm[KindCount];
    CalibrateRequest calibrate_request;
    bool reset_requested;
    bool calibrating;
    bool calibrating_full; // the running calibration also discovers the stations (the calibration screen says which one runs)
    uint8_t calibrate_percent;
    ChannelKind current_kind;
    uint32_t current_index;
    uint32_t current_frequency; // 0 = nothing measured yet
    int32_t current_rssi_dbm;
    bool alert_active;
    uint32_t alert_start_tick;
    uint32_t alert_frequency;
    ChannelKind alert_kind;
    // ---- the radar's telemetry (1.2, state_lock): the confirmed events of the session per band and the last hit. Written by the radio
    //      worker (vp_state_record_hit) for every alert of the detector and for every base station of a full calibration; cleared when
    //      the session starts (vp_app_alloc), never afterwards ----
    VpTelemetry telemetry;
    bool csvlog_failed; // 2.0 (state_lock): the last write of the session log failed (the Settings row says so); radio worker writes
    // ---- 2.0, the GPS (state_lock): written by the GPS thread (the fix of every GGA / RMC, the ticks) and by the main thread (busy,
    //      and the reset when the GPS starts or stops) ----
    // How often the switch of the GPS moved (the start counts as one move): the main thread's tick starts the GPS once per move to
    // On, so an Off and an On between two of its ticks still restart it (vp_app.c).
    uint32_t gps_moves;
    bool gps_busy; // the last start found the USART held by another program
    bool dev_board; // 2.0: the external CC1101 (the dev board) answered at the start: the GPS row is usable (radio worker writes once)
    bool gps_heard; // a sentence since the GPS started
    uint32_t gps_data_tick; // the last sentence with a right checksum
    uint32_t gps_fix_tick; // the last valid position
    VpGpsFix gps_fix;
    VpMelodyChoice custom; // the custom melody (state_lock): the chosen file and the folder around it (platform/vp_melody_store.c);
    // `on` is not used here: prefs.custom_sound is the switch
    char melody_dir[MELODY_PATH_CHARS]; // 2.2 (state_lock): the folder the Custom File row shows, relative to MELODY_DIR ("" = sounds/)
    char melody_active[MELODY_PATH_CHARS]; // 2.2 (state_lock): the path of the file in use, relative to MELODY_DIR ("" = none)
    SettingsTaps about_taps; // 2.0, main thread only: the short OK presses on the About row (three open or close the accordion)
    // 2.0, main thread only: the pack of a language that is not built in (NULL otherwise), and the language the Language row shows
    // while LEFT / RIGHT move it (OK applies it)
    struct VpLangPack* lang_pack;
    VpLanguage language_pick;
    bool language_picking;
    // ---- the radio that measures (state_lock): written by the radio worker when it starts and at a failover (platform/vp_radio_hal.c) ----
    VpRadioSource active_radio; // VpRadioInternal until the worker has decided
    uint8_t ext_chip_version; // VERSION register read from the external CC1101 (0x14 / 0x04); 0 = no external chip answered
    // Set by the radio worker after its start-up probe is over and recorded (RADIO 01, workers/vp_radio_worker.c); the GPS waits
    // for it: the probe also decides the 5 V of the header the GPS shares.
    bool radio_ready;
};

// A consistent copy of everything a screen shows, taken under both locks (one after the other).
typedef struct {
    VpLanguage language;
    bool calibrating;
    bool calibrating_full;
    uint8_t calibrate_percent;
    AppMode mode;
    ThresholdMode threshold_mode;
    uint8_t sensitivity;
    int8_t manual_dbm;
    int8_t floors[KindCount];
    ChannelKind kind;
    uint32_t index;
    uint32_t frequency;
    int32_t rssi_dbm;
    bool muted;
    bool stealth;
    VpAutoScan auto_scan; // prefs.auto_scan (2.1)
    SirenLevel siren_level;
    bool alert_active;
    ChannelKind alert_kind;
    uint32_t alert_frequency;
    uint32_t uplink_count;
    bool csv_log; // 2.0: the session log is on
    bool csvlog_failed; // ... and its last write failed
    bool gps; // 2.0: the GPS is switched on
    VpGpsStatus gps_status; // ... and what it does (Busy, nothing heard, searching, a fix)
    uint8_t gps_satellites;
    bool dev_board; // 2.0: the dev board answered at the start (the GPS row is locked without it)
    VpRadioSource antenna;
    VpTelemetry telemetry; // 1.2: the counters and the last hit of the radar
    int32_t reports_cleared; // 2.2: the count of the last Clear Reports while its button shows it, -1 otherwise
    VpAutoCal auto_calibration; // prefs.auto_calibration (2.2)
    VpMelodyChoice custom; // the Custom rows (`on` = prefs.custom_sound)
} UiSnapshot;

// Adds an uplink to the shared list (under freq_list_lock). Returns true only when the list changed.
bool vp_state_add_uplink(VineApp* app, uint32_t uplink);

// True until the app is asked to quit (Back). Used by every worker loop.
bool vp_state_is_running(VineApp* app);



// Settings: a new language (state_lock). When the value really changed, the radio worker is asked to write
// settings.cfg; it does so in its next pass (and before it ends), never in a GUI callback.
void vp_state_set_language(VineApp* app, VpLanguage language);

// True while a measurement may go on: the app is running. A calibration checks this between two channels, so leaving the app
// during one stops it at once.
bool vp_state_keep_measuring(VineApp* app);

// One confirmed event of the radar's telemetry (1.2): an alert of the detector (radio worker), or a downlink carrier the discovery
// of a full calibration confirmed (workers/vp_calibration.c). Counted in its band and made the last hit, under state_lock.
// `count`: a new event of the radar (a new transmission, a base station); false: the transmission that is on moved or is still on: the
// LAST bar (and the banner of its alert) follow it, no counter moves (2.1).
void vp_state_record_hit(VineApp* app, ChannelKind kind, uint32_t freq_hz, int32_t rssi_dbm, bool count);

// 2.2: Reset Settings (main thread, takes state_lock): the app is to end and start again with settings.cfg deleted. Nothing is written
// to settings.cfg from now on (a write queued or a choice changed while the app winds down is dropped).
void vp_state_request_restart(VineApp* app);
// 2.2: true once Reset Settings asked for the restart (state_lock taken).
bool vp_state_restart_requested(VineApp* app);
// 2.2: Clear Reports (main thread, takes state_lock): the radio worker deletes the reports in its next pass.
void vp_state_request_reports_clear(VineApp* app);
// 2.0: the switches of settings.cfg that are not the language (main thread, state_lock): the session
// log, the debug trace. A real change asks the radio worker to write settings.cfg.
void vp_state_set_csv_log(VineApp* app, bool on);
void vp_state_set_debug_trace(VineApp* app, bool on);
void vp_state_set_gps(VineApp* app, bool on); // 2.0: the main thread's tick starts or stops the GPS

// 2.0: the position for the session log (radio worker): true and `fix` when the GPS has a fix not older than GPS_FIX_MAX_AGE_MS.
bool vp_state_gps_position(VineApp* app, VpGpsFix* fix);

// 2.1: the owner chose `mode` (the radar's LEFT / RIGHT, the Mode row): state_lock HELD by the caller. The mode is set; the sync below
// keeps it in settings.cfg.
void vp_state_choose_mode_locked(VineApp* app, AppMode mode);
// 2.1: the Auto Scan row (main thread, takes state_lock): a real change asks the radio worker to write settings.cfg.
void vp_state_set_auto_scan(VineApp* app, VpAutoScan period);
// 2.2: the Auto Calibration row, the same way.
void vp_state_set_auto_calibration(VineApp* app, VpAutoCal period);
// 2.1: every setting is persistent. The live fields (mode, threshold, sensitivity, manual level, mute, stealth, siren volume) are copied
// into `prefs` and settings.cfg is queued when one differs: state_lock HELD by the caller, called once per pass of the radio worker
// (whoever changed a field, a view or an alert, needs no setter of its own) and by the end of Reset Settings.
void vp_state_sync_prefs_locked(VineApp* app);
// The Custom switch (main thread, takes state_lock): kept in settings.cfg (sound_type). The melody itself is loaded or dropped by
// platform/vp_melody_store.c.
void vp_state_set_custom_sound(VineApp* app, bool on);

// Copies the live state for drawing. Never holds both locks at once.
void vp_state_take_snapshot(VineApp* app, UiSnapshot* snap);
