#include "ui/vp_view_settings.h"

#include <furi.h>
#include <gui/gui.h>
#include <stdlib.h>
#include <string.h>

#include "core/vp_config.h"
#include "core/vp_keys.h"
#include "core/vp_lang.h"
#include "core/vp_settings_nav.h"
#include "core/vp_settings_rows.h"
#include "core/vp_util.h"
#include "platform/vp_alert.h"
#include "platform/vp_diag.h"
#include "platform/vp_input.h"
#include "platform/vp_melody_store.h"
#include "platform/vp_state.h"
#include "platform/vp_sysinfo.h"
#include "ui/vp_settings_draw.h"
#include "platform/vp_lang_store.h" // 2.0: the packs of the languages that are not built in

// ============================================================================
// UI: SETTINGS VIEW (1.2, a view of the app's own; the picture is ui/vp_settings_draw.c)
//   Threads: the GUI thread draws the model (the view holds its lock around the draw callback). The main thread (keys, tick)
//   writes the model with view_get_model() / view_commit_model() and the shared state under state_lock, never both at once:
//   the state is read or written first, the model after.
//   2.0: the About accordion (2.1: the last row) lives on the heap only while it is open: the main thread builds its text (the facts
//   of the Flipper are read first, outside every lock) and hangs it on the model; the GUI thread lays it out when it draws. It
//   is freed when it closes and when the screen is left.
// ============================================================================

// GUI thread, the model locked by the view.
static void settings_draw_callback(Canvas* canvas, void* model) {
    vp_settings_draw(canvas, model);
}

// The values of the rows: the shared state (one snapshot) and the diagnostics (debug trace, safe mode).
static void settings_read_values(VineApp* app, SettingsValues* values) {
    UiSnapshot snap;
    vp_state_take_snapshot(app, &snap);
    memset(values, 0, sizeof(*values)); // padding included: the tick compares two copies byte by byte
    values->language = snap.language;
    values->language_pick = app->language_picking ? app->language_pick : snap.language;
    values->mode = snap.mode;
    values->threshold_mode = snap.threshold_mode;
    values->sensitivity = snap.sensitivity;
    values->manual_dbm = snap.manual_dbm;
    values->muted = snap.muted;
    values->stealth = snap.stealth;
    values->auto_scan = snap.auto_scan;
    values->auto_calibration = snap.auto_calibration;
    values->siren_level = snap.siren_level;
    values->csv_log = snap.csv_log;
    values->csvlog_failed = snap.csv_log && snap.csvlog_failed;
    values->gps = snap.gps;
    values->gps_status = snap.gps_status;
    values->gps_satellites = snap.gps_satellites;
    values->gps_locked = !snap.dev_board || vp_diag_safe_mode(); // 2.0: before the radio decided, too
    memcpy(values->floors, snap.floors, sizeof(values->floors));
    values->antenna = snap.antenna;
    values->trace_enabled = vp_diag_trace_enabled();
    values->safe_mode = vp_diag_safe_mode();
    values->reports_cleared = snap.reports_cleared;
    values->custom = snap.custom;
}

// The text of the accordion in `language`, from the facts read when it opened: laid out again by the GUI thread at the next
// frame. Called with the model locked (the GUI thread is not drawing then).
static void settings_accordion_fill(SettingsAccordion* accordion, VpLanguage language) {
    (void)vp_about_accordion_text(language, &accordion->info, APP_VERSION_FULL, APP_BUILD_STAMP, &accordion->content);
    accordion->language = language;
    accordion->laid_out = false;
    accordion->line_count = 0U;
}

// Copies the state into the model; redraws when a value changed, or always when `force`. A new language builds the text of an
// open accordion again.
static void settings_refresh(VineApp* app, bool force) {
    SettingsValues values;
    settings_read_values(app, &values);
    SettingsModel* model = view_get_model(app->settings_view);
    // 2.0: a language picked and not applied is forgotten once the selection leaves the Language row
    if(model->nav.selected != SettingsItemLanguage) {
        app->language_picking = false;
        values.language_pick = values.language;
    }
    const bool changed = force || (memcmp(&model->values, &values, sizeof(values)) != 0);
    if(changed) {
        if((model->accordion != NULL) && (model->accordion->language != values.language)) settings_accordion_fill(model->accordion, values.language);
        memcpy(&model->values, &values, sizeof(values));
    }
    view_commit_model(app->settings_view, changed);
}

// Opens the accordion under its row (2.1: the last one of the list), selected, at the top of the window.
static void settings_accordion_open(VineApp* app) {
    if(!vp_heap_allows(sizeof(SettingsAccordion), HEAP_NAME_ACCORDION)) return; // 2.0: it stays closed (HEAP_RESERVE_BYTES)
    SettingsAccordion* accordion = malloc(sizeof(SettingsAccordion)); // Furi's malloc never returns NULL (see vp_storage.c)
    memset(accordion, 0, sizeof(*accordion));
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    accordion->info.radio = app->active_radio;
    accordion->info.ext_chip_version = (app->active_radio == VpRadioExternal) ? app->ext_chip_version : 0U;
    const VpLanguage language = app->prefs.language;
    furi_mutex_release(app->state_lock);
    vp_sysinfo_read(&accordion->info); // after the allocation: the free heap it shows counts the accordion itself
    SettingsModel* model = view_get_model(app->settings_view);
    settings_accordion_fill(accordion, language);
    model->accordion = accordion;
    model->blocks.about = 0U; // counted by the GUI thread when it lays the text out
    SettingsItem layout_rows[SettingsItemCount];
    uint16_t layout_y[SettingsItemCount];
    const uint32_t layout_count = vp_settings_layout(&model->values, &model->blocks, layout_rows, layout_y, NULL);
    model->nav.selected = SettingsItemAbout; // 2.1: the last row: its own row at the top of the window, its text under it
    model->nav.top = layout_y[layout_count - 1U]; // (the text is laid out by the GUI thread; the draw clamps the window to the list)
    view_commit_model(app->settings_view, true);
    FURI_LOG_I(TAG, "About: %lu/%lu B free, min %lu, .fap %lu", accordion->info.heap_free, accordion->info.heap_total,
               accordion->info.heap_min_free, accordion->info.fap_size);
    vp_alert_vibrate_once(app); // 2.0, the owner's easter egg: one short vibration when it opens (never when it closes)
}

// Closes the accordion (if it is open) and frees it; the window goes back to the selected row.
static void settings_accordion_close(VineApp* app) {
    SettingsModel* model = view_get_model(app->settings_view);
    SettingsAccordion* accordion = model->accordion;
    model->accordion = NULL;
    model->blocks.about = 0U;
    (void)vp_settings_nav_move(&model->nav, &model->values, &model->blocks, 0, false);
    view_commit_model(app->settings_view, accordion != NULL);
    free(accordion);
}

static bool settings_accordion_is_open(VineApp* app) {
    SettingsModel* model = view_get_model(app->settings_view);
    const bool open = (model->accordion != NULL);
    view_commit_model(app->settings_view, false);
    return open;
}

static void settings_accordion_toggle(VineApp* app) {
    if(settings_accordion_is_open(app)) {
        settings_accordion_close(app);
    } else {
        settings_accordion_open(app);
    }
}

// The row `item` takes its value number `index` (decided by vp_settings_effect). The plain values are written under state_lock;
// stealth, the debug trace, the language and the switches kept in settings.cfg (2.0: CSV log,
// Debug) go through their own modules. A new siren volume is
// played at once (silent while the alerts are muted, in stealth, or at volume Off: platform/vp_sound.c decides).
static void settings_apply(VineApp* app, SettingsItem item, uint8_t index) {
    const bool on = (index == 1U);
    switch(item) {
    case SettingsItemStealth:
        vp_alert_apply_stealth(app, on ? StealthOn : StealthOff);
        return;
    case SettingsItemDebug:
        vp_diag_set_trace_enabled(on);
        vp_state_set_debug_trace(app, on); // 2.0: kept in settings.cfg, Off by default (the trace costs RAM and card writes)
        return;
    case SettingsItemCsvLog:
        vp_state_set_csv_log(app, on); // the radio worker writes what waits and frees its buffer when it is switched off
        return;
    case SettingsItemAutoScan:
        vp_state_set_auto_scan(app, (VpAutoScan)vp_clamp_i32(index, 0, (int32_t)AutoScanCount - 1)); // 2.1: kept in settings.cfg; the radio worker runs the scans
        return;
    case SettingsItemAutoCal: // 2.2: the same way: the radio worker runs the quick calibrations
        vp_state_set_auto_calibration(app, (VpAutoCal)vp_clamp_i32(index, 0, (int32_t)AutoCalCount - 1));
        return;
    case SettingsItemGps:
        vp_state_set_gps(app, on); // 2.0: the main thread's tick starts or stops the GPS (workers/vp_gps.c)
        return;
    case SettingsItemCustom: { // kept in settings.cfg; the folder is looked at again (a file copied in since), the melody loaded or dropped
        vp_state_set_custom_sound(app, on);
        vp_melody_store_refresh(app);
        furi_mutex_acquire(app->state_lock, FuriWaitForever);
        const bool play = on && app->custom.active_valid;
        furi_mutex_release(app->state_lock);
        if(play) vp_alert_siren_preview(app); // the melody once (silent while muted, in stealth, at volume Off)
        return;
    }
    default:
        break;
    }

    bool preview = false;
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    switch(item) {
    case SettingsItemMode:
        vp_state_choose_mode_locked(app, (AppMode)vp_clamp_i32(index, 0, (int32_t)ModeCount - 1)); // 2.1: kept in settings.cfg by the next sync
        break;
    case SettingsItemThreshold:
        app->threshold_mode = on ? ThresholdManual : ThresholdAuto;
        break;
    case SettingsItemSensitivity:
        app->sensitivity = (uint8_t)vp_clamp_i32(SENSITIVITY_MIN + (int32_t)index, SENSITIVITY_MIN, SENSITIVITY_MAX);
        break;
    case SettingsItemManual:
        app->manual_threshold_dbm = (int8_t)vp_clamp_i32(MANUAL_THRESHOLD_MIN + (int32_t)index, MANUAL_THRESHOLD_MIN, MANUAL_THRESHOLD_MAX);
        break;
    case SettingsItemMute:
        app->muted = on;
        break;
    case SettingsItemSiren:
        app->siren_level = vp_siren_level_from_index(index);
        preview = true;
        break;
    default:
        break;
    }
    furi_mutex_release(app->state_lock);
    if(preview) vp_alert_siren_preview(app);
}

// OK on an action row. A calibration and Clear list queue a request for the radio worker (none while one is queued or runs)
// and return true: the radar shows the progress. 2.2: Clear Reports queues its request and stays (its button shows the count);
// Reset Settings ends the app, which starts again with settings.cfg deleted (app/vp_app.c, vp_app_relaunch).
static bool settings_run(VineApp* app, SettingsItem item) {
    if(item == SettingsItemClearReports) {
        vp_state_request_reports_clear(app);
        furi_mutex_acquire(app->state_lock, FuriWaitForever);
        const bool quiet = app->muted || app->stealth;
        furi_mutex_release(app->state_lock);
        if(!quiet) vp_alert_confirm_beep(app);
        return false;
    }
    if(item == SettingsItemResetSettings) {
        vp_state_request_restart(app); // from here nothing is written to settings.cfg
        view_dispatcher_stop(app->view_dispatcher); // the app ends cleanly: every thread stops, the session log is closed
        return false;
    }
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    const bool busy = app->calibrating || (app->calibrate_request != CalibrateNone);
    if(!busy) {
        if(item == SettingsItemCalibrateQuick) app->calibrate_request = CalibrateQuick;
        if(item == SettingsItemCalibrateFull) app->calibrate_request = CalibrateFull;
        if(item == SettingsItemClearList) app->reset_requested = true;
    }
    furi_mutex_release(app->state_lock);
    return true;
}

// LEFT / RIGHT / OK on the selected row. The effect is decided on the LIVE values (a shake can mute the alerts between two
// frames), applied, and the model is copied again so the next frame shows the result.
// 2.0: OK on the Language row. The pack of the new language is read first (outside every lock: the card is slow); it replaces the
// old one while the settings model is held, so the GUI thread, which draws this view only, cannot be reading a text of the old
// pack; the old pack is freed after. A pack that cannot be read leaves the language chosen with the English texts.
static void settings_language_apply(VineApp* app, VpLanguage language) {
    VpLangPack* pack = vp_lang_store_load(language);
    VpLangPack* old = app->lang_pack;
    app->language_picking = false;
    vp_state_set_language(app, language); // a frame drawn before the swap shows English (a pack serves only its own language)
    (void)view_get_model(app->settings_view);
    vp_lang_use_pack(pack);
    app->lang_pack = pack;
    view_commit_model(app->settings_view, false);
    vp_lang_store_free(old);
    if(language == VpLanguageRo) vp_alert_confirm_beep(app); // 2.0, the owner's easter egg: a short beep for Romanian only
}

static void settings_act(VineApp* app, SettingsAction action) {
    SettingsModel* model = view_get_model(app->settings_view);
    const SettingsItem item = (SettingsItem)model->nav.selected;
    view_commit_model(app->settings_view, false);

    SettingsValues values;
    settings_read_values(app, &values);
    const SettingsEffect effect = vp_settings_effect(&values, item, action);
    switch(effect.kind) {
    case SettingsEffectSet:
        settings_apply(app, item, effect.index);
        break;
    case SettingsEffectRun:
        if(settings_run(app, item)) {
            view_dispatcher_switch_to_view(app->view_dispatcher, ViewIdRadar);
            return;
        }
        break;
    case SettingsEffectAboutTap: // 2.0: the third short OK within ABOUT_TAP_WINDOW_MS opens or closes the accordion
        if(vp_settings_about_tap(&app->about_taps, furi_get_tick())) settings_accordion_toggle(app);
        return;
    case SettingsEffectAboutToggle: // 2.0: OK long
        app->about_taps.count = 0U;
        settings_accordion_toggle(app);
        return;
    case SettingsEffectClearSafeMode:
        vp_diag_clear_safe_mode(); // the breadcrumb is written here, in the main thread, as in 1.1
        break;
    case SettingsEffectLanguagePick: // 2.0: shown, not applied
        app->language_pick = vp_language_at(effect.index);
        app->language_picking = true;
        break;
    case SettingsEffectLanguageApply:
        settings_language_apply(app, values.language_pick);
        break;
    case SettingsEffectCustomFile: // the card is read here, in the main thread, outside every lock; the file is heard at once
        vp_melody_store_step(app, (effect.index == 0U) ? -1 : 1);
        break;
    case SettingsEffectCustomApply:
        (void)vp_melody_store_apply(app);
        break;
    default:
        return; // the key does nothing on this row
    }
    settings_refresh(app, true);
}

// Main thread (ViewDispatcher event loop). What a key does is decided by the pure table vp_settings_key() (core/vp_keys.c)
// and, for the selected row, by vp_settings_effect() (core/vp_settings_rows.c).
static bool settings_input_callback(InputEvent* event, void* context) {
    VineApp* app = context;
    VpKey key;
    VpPress press;
    if(!vp_input_decode(event, &key, &press)) return false;
    const SettingsKeyResult result = vp_settings_key(key, press);

    if((result.action == SettingsActionUp) || (result.action == SettingsActionDown)) {
        SettingsModel* model = view_get_model(app->settings_view);
        const bool was_file_row = (model->nav.selected == SettingsItemCustomFile);
        const bool moved = vp_settings_nav_move(
            &model->nav, &model->values, &model->blocks, (result.action == SettingsActionUp) ? -1 : 1, !result.repeat);
        const bool left_file_row = was_file_row && (model->nav.selected != SettingsItemCustomFile);
        view_commit_model(app->settings_view, moved);
        // a file shown on the Custom File row and not applied is forgotten once the selection leaves the row (the card is read
        // here, outside the model's lock; the refresh shows the file in use again)
        if(left_file_row) {
            vp_melody_store_browse_end(app);
            settings_refresh(app, false);
        }
    } else if(result.action == SettingsActionBack) {
        // 2.0: Back closes an open accordion first (consumed); otherwise the dispatcher returns to the radar.
        if(settings_accordion_is_open(app)) {
            settings_accordion_close(app);
            return true;
        }
        // 2.2: on the Custom File row in a folder of sounds/, Back goes up one folder first (consumed)
        SettingsModel* model = view_get_model(app->settings_view);
        const bool on_file_row = (model->nav.selected == SettingsItemCustomFile);
        view_commit_model(app->settings_view, false);
        if(on_file_row && !result.repeat && vp_melody_store_back(app)) {
            settings_refresh(app, true);
            return true;
        }
    } else if(result.action != SettingsActionNone) {
        settings_act(app, result.action);
    }
    return result.consumed;
}

// Back on the settings screen returns to the radar instead of leaving the app.
static uint32_t settings_previous_callback(void* context) {
    UNUSED(context);
    return ViewIdRadar;
}

// Main thread: the screen is left (the radar, the frequency editor): an open accordion is closed and its heap returned.
static void settings_exit_callback(void* context) {
    VineApp* app = context;
    app->settings_shown = false;
    // first of all, so the beep does not wait for the card. The teardown of the app removes this view too, when the sound is already gone.
    if(vp_state_is_running(app)) vp_sound_request(app, VpSoundSettingsClose);
    app->language_picking = false; // 2.0: a language picked and not applied is forgotten with the screen
    vp_melody_store_browse_end(app); // so is a melody shown and not applied
    settings_accordion_close(app);
}

void vp_settings_alloc(VineApp* app) {
    View* view = view_alloc();
    view_allocate_model(view, ViewModelTypeLocking, sizeof(SettingsModel));
    SettingsModel* model = view_get_model(view);
    memset(model, 0, sizeof(*model)); // the first row selected and at the top; zero padding for the comparisons of the tick
    view_commit_model(view, false);
    view_set_context(view, app);
    view_set_draw_callback(view, settings_draw_callback);
    view_set_input_callback(view, settings_input_callback);
    view_set_previous_callback(view, settings_previous_callback);
    view_set_exit_callback(view, settings_exit_callback);
    app->settings_view = view;
    settings_refresh(app, true);
}

void vp_settings_free(VineApp* app) {
    settings_accordion_close(app);
    view_free(app->settings_view);
    app->settings_view = NULL;
}

void vp_settings_open(VineApp* app) {
    vp_sound_request(app, VpSoundSettingsOpen);
    app->settings_shown = true;
    settings_refresh(app, true);
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewIdSettings);
}

void vp_settings_tick(VineApp* app) {
    if(app->settings_shown) settings_refresh(app, false);
}
