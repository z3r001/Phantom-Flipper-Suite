#include "core/vp_keys.h"

RadarKeyResult vp_radar_key(VpKey key, VpPress press, bool busy) {
    RadarKeyResult result = {.action = RadarActionNone, .consumed = true};

    if(key == VpKeyBack) {
        // Short = leave the app (left to the dispatcher, hence not consumed), also while a calibration runs.
        // Long = full recalibration, consumed: the dispatcher navigates on an unconsumed long Back too, which
        // would end the app. A long press while a calibration is queued or running is swallowed without a new
        // request. Repeat (the key still held) is consumed and does nothing. Press and Release are never
        // navigation: not consumed, so the dispatcher sees them as it always did.
        if(press == VpPressShort) {
            result.consumed = false;
        } else if(press == VpPressLong) {
            if(!busy) result.action = RadarActionCalibrateFull;
        } else if(press == VpPressPress || press == VpPressRelease) {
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
