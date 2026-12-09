#include "core/vp_keys.h"

RadarKeyResult vp_radar_key(VpKey key, VpPress press, bool busy) {
    RadarKeyResult result = {.action = RadarActionNone, .consumed = true};

    if(key == VpKeyBack) {
        // 2.3 (swapped): Short = full recalibration, consumed (a request while a calibration is queued or running is
        // swallowed). Long = leave the app, left to the dispatcher (hence not consumed), also while a calibration runs.
        // Repeat (the key still held) is consumed and does nothing. Press and Release are never navigation: not
        // consumed, so the dispatcher sees them as it always did.
        if(press == VpPressShort) {
            if(!busy) result.action = RadarActionCalibrateFull;
        } else if(press == VpPressLong || press == VpPressPress || press == VpPressRelease) {
            result.consumed = false;
        }
        return result;
    }

    if(press == VpPressShort) {
        switch(key) {
        case VpKeyUp:
            if(!busy) result.action = RadarActionLevelUp;
            break;
        case VpKeyDown:
            if(!busy) result.action = RadarActionLevelDown;
            break;
        case VpKeyLeft:
            if(!busy) result.action = RadarActionModePrev;
            break;
        case VpKeyRight:
            if(!busy) result.action = RadarActionModeNext;
            break;
        case VpKeyOk:
            result.action = RadarActionMuteToggle;
            break;
        default:
            break;
        }
    } else if(press == VpPressLong) {
        switch(key) {
        case VpKeyUp:
            if(!busy) result.action = RadarActionCalibrateFull;
            break;
        case VpKeyRight:
            result.action = RadarActionStealthToggle;
            break;
        case VpKeyOk:
            if(!busy) result.action = RadarActionOpenSettings;
            break;
        default: // DOWN long and LEFT long do nothing
            break;
        }
    }
    // Press, Release and Repeat: consumed, no action (a held key never repeats an action).
    return result;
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
