#include "core/vp_keys.h"

// What a key of the radar does, short and held (Back apart). A held key acts once, only the sensitivity goes on while it is held.
static const struct {
    uint8_t brief;
    uint8_t held;
} radar_keys[VpKeyBack] = {
    [VpKeyUp] = {RadarActionModePrev, RadarActionShowKeys},
    [VpKeyDown] = {RadarActionModeNext, RadarActionStealthToggle},
    [VpKeyRight] = {RadarActionHitNewer, RadarActionLevelUp},
    [VpKeyLeft] = {RadarActionHitOlder, RadarActionLevelDown},
    [VpKeyOk] = {RadarActionMuteToggle, RadarActionOpenSettings},
};

RadarKeyResult vp_radar_key(VpKey key, VpPress press, bool busy, VpPage page) {
    RadarKeyResult result = {.action = RadarActionNone, .consumed = true};

    if((press == VpPressShort) && ((page == VpPageKeys) || ((page == VpPageHit) && (key >= VpKeyOk)))) {
        result.action = RadarActionTurnPage;
        return result;
    }

    if(key >= VpKeyBack) {
        // Short = full recalibration, consumed (a request while a calibration is queued or running is
        // swallowed). Long = leave the app, left to the dispatcher (hence not consumed), also while a calibration runs.
        // Repeat (the key still held) is consumed and does nothing. Press and Release are never navigation: not
        // consumed, so the dispatcher sees them as it always did.
        if(press == VpPressShort) {
            if(!busy) result.action = RadarActionCalibrateFull;
        } else if(press != VpPressRepeat) {
            result.consumed = false;
        }
        return result;
    }

    RadarAction action = RadarActionNone; // Press and Release: consumed, no action
    if(press == VpPressShort) action = (RadarAction)radar_keys[key].brief;
    if(press == VpPressLong) action = (RadarAction)radar_keys[key].held;
    if((press == VpPressRepeat) && ((key == VpKeyLeft) || (key == VpKeyRight))) action = (RadarAction)radar_keys[key].held;
    const bool always = (action == RadarActionMuteToggle) || (action == RadarActionStealthToggle) || (action == RadarActionShowKeys);
    if(!busy || always) result.action = action;
    if((page != VpPageNone) && (press == VpPressShort) && (result.action == RadarActionNone)) result.action = RadarActionTurnPage;
    return result;
}

KeysPage vp_keys_turn(KeysPage page) {
    if(page == KeysShort) return KeysLong;
    return (page == KeysFirstShort) ? KeysFirstLong : KeysHidden;
}

bool vp_keys_long(KeysPage page) {
    return (page == KeysLong) || (page == KeysFirstLong);
}

bool vp_keys_yield(KeysPage page) {
    return page < KeysFirstShort;
}

bool vp_ok_taps_step(VpOkTaps* taps, VpKey key, VpPress press, uint32_t now_tick, uint32_t window_ticks, bool muted_now, bool* restore_muted) {
    if(key != VpKeyOk) { // any other key, in any of its events, ends the sequence
        taps->count = 0U;
        return false;
    }
    if(press == VpPressLong) {
        taps->count = 0U;
        return false;
    }
    if(press != VpPressShort) return false; // Press, Release and Repeat of the OK itself: the sequence goes on
    if((taps->count > 0U) && ((uint32_t)(now_tick - taps->last_tick) > window_ticks)) taps->count = 0U;
    if(taps->count == 0U) taps->muted_at_start = muted_now;
    taps->last_tick = now_tick;
    if(++taps->count < 3U) return false;
    taps->count = 0U;
    *restore_muted = taps->muted_at_start;
    return true;
}

SettingsKeyResult vp_settings_key(VpKey key, VpPress press) {
    SettingsKeyResult result = {.action = SettingsActionNone, .repeat = (press == VpPressRepeat), .consumed = true};

    if(key == VpKeyBack) {
        result.consumed = false;
        if(press == VpPressShort) result.action = SettingsActionBack;
        return result;
    }
    if((key == VpKeyOk) && (press == VpPressLong)) {
        result.action = SettingsActionOkLong;
        return result;
    }
    if(press == VpPressShort || press == VpPressRepeat) {
        switch(key) {
        case VpKeyUp:
            result.action = SettingsActionUp;
            break;
        case VpKeyDown:
            result.action = SettingsActionDown;
            break;
        case VpKeyLeft:
            result.action = SettingsActionLeft;
            break;
        case VpKeyRight:
            result.action = SettingsActionRight;
            break;
        case VpKeyOk:
            if(press == VpPressShort) result.action = SettingsActionOk; // a held OK does not repeat a toggle or an action
            break;
        default:
            break;
        }
    }
    return result;
}
