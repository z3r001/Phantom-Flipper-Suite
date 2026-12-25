#include "ui/vp_view_radar.h"

#include <furi.h>
#include <gui/gui.h>

#include "core/vp_config.h"
#include "core/vp_detect.h"
#include "core/vp_history.h"
#include "core/vp_keys.h"
#include "core/vp_telemetry.h"
#include "core/vp_util.h"
#include "platform/vp_alert.h"
#include "platform/vp_input.h"
#include "platform/vp_state.h"
#include "ui/vp_radar_draw.h"
#include "ui/vp_view_settings.h"

// ============================================================================
// UI: RADAR VIEW (the view keeps a copy of the state)
//   The main thread copies the shared state into the view's model (vp_radar_tick, every UI_TICK_MS, and right after a key)
//   and the GUI thread draws that copy (ui/vp_radar_draw.c). The model is ViewModelTypeLocking: the firmware's view_draw()
//   holds its lock around the draw callback and the copy is written under the same lock, so the draw callback itself calls
//   no lock and reads no shared field. The main thread never holds the model lock and state_lock together: the copy is
//   taken first (state_lock, freq_list_lock, one after the other), the model is written after.
// ============================================================================

// GUI thread, the model locked by the view.
static void radar_draw_callback(Canvas* canvas, void* model) {
    vp_radar_draw(canvas, model);
}

// Main thread: a fresh copy of the state into the model, then a redraw.
static void radar_refresh(VineApp* app) {
    RadarModel fresh;
    vp_state_take_snapshot(app, &fresh.snap);
    fresh.last_hot = vp_telemetry_hot(&fresh.snap.telemetry, furi_get_tick(), furi_ms_to_ticks(LAST_HIT_HOT_MS));

    RadarModel* model = view_get_model(app->radar_view);
    *model = fresh;
    view_commit_model(app->radar_view, true);
}

// Main thread, every UI_TICK_MS (called by the dispatcher tick callback in app/vp_app.c): expire the alert banner, then copy the
// state for the next frame. Expiring here (instead of comparing deadlines while drawing) keeps the tick arithmetic safe across
// the 32-bit tick wraparound.
void vp_radar_tick(VineApp* app) {
    const uint32_t now = furi_get_tick();

    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    if(app->alert_active &&
       vp_ticks_elapsed(now, app->alert_start_tick, furi_ms_to_ticks(ALERT_BANNER_MS))) {
        app->alert_active = false;
    }
    // An alert is what the owner waits for: the pages make room for it, but for the list of the keys of the first start, which comes
    // only once. A detection that was opened goes back to the radar by itself.
    const bool old = (app->hit_shown > 0U) && vp_ticks_elapsed(now, app->hit_shown_tick, furi_ms_to_ticks(HIT_SHOWN_MS));
    if((app->alert_active && vp_keys_yield(app->keys_page)) || old) vp_state_close_pages_locked(app);
    furi_mutex_release(app->state_lock);

    if(!app->settings_shown) radar_refresh(app);
}

// Main thread: the radar is shown (again): its copy is as old as the visit of the settings.
static void radar_enter_callback(void* context) {
    radar_refresh(context);
}

// ============================================================================
// UI: RADAR INPUT
// ============================================================================

// Runs in the main thread (ViewDispatcher event loop). What a key does is decided by the pure table in
// core/vp_keys.c (vp_radar_key); this function only applies the action under state_lock.
//   Short = released before the long-press threshold, Long = held. They never both fire,
//   and the Repeat events that follow a Long press do nothing.
// The return value is the table's "consumed" flag: an unconsumed Back long leaves the app (the dispatcher
// reads it as navigation); Back short is consumed because it queues a full recalibration.
static bool radar_input_callback(InputEvent* event, void* context) {
    VineApp* app = context;
    VpKey key;
    VpPress press;
    if(!vp_input_decode(event, &key, &press)) return false;

    bool open_settings = false;
    bool toggle_stealth = false;

    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    const bool busy = app->calibrating || (app->calibrate_request != CalibrateNone);
    RadarKeyResult result = vp_radar_key(key, press, busy, vp_state_page_locked(app));
    // The third short OK of a row switches Stealth instead of the mute (the mute goes back to what it was before the first). An OK that
    // turned a page is none of the three.
    bool restore_muted = false;
    if(result.action == RadarActionTurnPage) {
        app->ok_taps.count = 0U;
    } else if(vp_ok_taps_step(&app->ok_taps, key, press, furi_get_tick(), furi_ms_to_ticks(OK_TRIPLE_WINDOW_MS), app->muted, &restore_muted)) {
        app->muted = restore_muted;
        result.action = RadarActionStealthToggle;
    }

    const uint8_t hit_shown = app->hit_shown;
    const KeysPage keys_page = app->keys_page;
    if(result.action != RadarActionNone) vp_state_close_pages_locked(app); // whatever a key does, the owner is to see it
    switch(result.action) {
    case RadarActionHitOlder:
    case RadarActionHitNewer:
        app->hit_shown = (uint8_t)vp_history_step(hit_shown, vp_history_count(&app->history), result.action == RadarActionHitOlder);
        app->hit_shown_tick = furi_get_tick();
        break;
    case RadarActionShowKeys:
        app->keys_page = (keys_page == KeysHidden) ? KeysShort : KeysHidden;
        break;
    case RadarActionTurnPage:
        app->keys_page = vp_keys_turn(keys_page);
        break;
    case RadarActionLevelUp:
    case RadarActionLevelDown: {
        const int32_t direction = (result.action == RadarActionLevelUp) ? 1 : -1;
        if(app->threshold_mode == ThresholdAuto) {
            app->sensitivity = vp_sensitivity_step(app->sensitivity, direction);
        } else {
            app->manual_threshold_dbm = vp_manual_threshold_step(app->manual_threshold_dbm, direction);
        }
        break;
    }
    case RadarActionModePrev:
        vp_state_choose_mode_locked(app, vp_mode_prev(app->mode));
        break;
    case RadarActionModeNext:
        vp_state_choose_mode_locked(app, vp_mode_next(app->mode));
        break;
    case RadarActionMuteToggle:
        app->muted = !app->muted;
        break;
    case RadarActionOpenSettings:
        open_settings = true;
        break;
    case RadarActionCalibrateFull:
        app->calibrate_request = CalibrateFull;
        break;
    case RadarActionStealthToggle:
        toggle_stealth = true;
        break;
    default:
        break;
    }
    furi_mutex_release(app->state_lock);

    if(toggle_stealth) {
        vp_alert_apply_stealth(app, StealthToggle);
    }
    if(open_settings) {
        vp_settings_open(app);
    } else if(result.action != RadarActionNone) {
        radar_refresh(app); // the change is on the screen at once, not at the next tick
    }
    return result.consumed;
}

View* vp_radar_alloc(VineApp* app) {
    // The draw callback of a View receives the view MODEL (not the context): the model is the copy of the state it draws.
    View* view = view_alloc();
    view_allocate_model(view, ViewModelTypeLocking, sizeof(RadarModel));
    view_set_context(view, app);
    view_set_draw_callback(view, radar_draw_callback);
    view_set_input_callback(view, radar_input_callback);
    view_set_enter_callback(view, radar_enter_callback);
    app->radar_view = view;
    radar_refresh(app); // the first frame already has a copy (the state is complete before the views are built)
    return view;
}

void vp_radar_free(View* view) {
    view_free(view);
}
