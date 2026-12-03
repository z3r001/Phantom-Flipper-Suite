/**
 * vp_keys.h - the button map of the radar screen, the settings screen as pure tables
 *
 * Layer: 0 (core, pure)
 * Keys and presses have their own enums so that this file needs no Furi header: platform/vp_input.c
 * converts a Furi InputEvent. These functions decide everything a key press does:
 *
 *   vp_radar_key()  radar screen: which action, and whether the key is "consumed". An unconsumed Back
 *                   (short OR long) is read by the ViewDispatcher as navigation and ends the app, so the
 *                   table is the one place where "Back long = full recalibration" (consumed) and "Back
 *                   short = leave" (not consumed) are told apart.
 *   vp_settings_key() settings screen (1.2, a view of the app's own): UP / DOWN move the selection, LEFT / RIGHT change
 *                   the value of the selected row, OK short toggles or runs it, OK long opens or closes the About accordion
 *                   (2.0); Back short closes the accordion when it is open (the view consumes it then), otherwise the
 *                   dispatcher's previous-view handler returns to the radar.
 * 2.0: the About screen is gone (it is an accordion in the settings), and with it vp_about_key().
 */
#pragma once

#include <stdbool.h>

typedef enum {
    VpKeyUp = 0,
    VpKeyDown,
    VpKeyRight,
    VpKeyLeft,
    VpKeyOk,
    VpKeyBack,
    VpKeyCount,
} VpKey;

typedef enum {
    VpPressPress = 0,
    VpPressRelease,
    VpPressShort,
    VpPressLong,
    VpPressRepeat,
    VpPressCount,
} VpPress;

typedef enum {
    RadarActionNone = 0,
    RadarActionLevelUp,
    RadarActionLevelDown,
    RadarActionModePrev,
    RadarActionModeNext,
    RadarActionMuteToggle,
    RadarActionOpenSettings,
    RadarActionCalibrateFull,
    RadarActionStealthToggle,
} RadarAction;

typedef struct {
    RadarAction action;
    bool consumed;
} RadarKeyResult;

// `busy`: a calibration is queued or running. While busy only mute, stealth and Back short keep their meaning;
// Back long is swallowed (no second request).
RadarKeyResult vp_radar_key(VpKey key, VpPress press, bool busy);

typedef enum {
    SettingsActionNone = 0,
    SettingsActionUp, // the row above
    SettingsActionDown, // the row below
    SettingsActionLeft, // the previous value of the selected row
    SettingsActionRight, // the next value of the selected row
    SettingsActionOk, // toggle a two-value row, run an action row, a tap on the About row
    SettingsActionOkLong, // 2.0: open or close the About accordion
    SettingsActionBack, // 2.0: Back short: closes the About accordion when it is open (NOT consumed by the table: the view decides)
} SettingsAction;

typedef struct {
    SettingsAction action;
    bool repeat; // the event is the Repeat of a held key: UP / DOWN stop at the first and the last row instead of wrapping
    bool consumed;
} SettingsKeyResult;

// The settings screen (1.2): UP / DOWN short move the selection and wrap around the ends; held, they repeat and stop at the
// ends. LEFT / RIGHT short and repeat change the value of the selected row. OK short acts on it, OK long is
// SettingsActionOkLong (2.0). Press, Release, the other Long presses and an OK repeat are consumed without an action. Back
// (every event type) is NOT consumed by this table: Back short gives SettingsActionBack, which the view consumes only to
// close an open accordion; otherwise the dispatcher navigates through the previous-view callback of the screen, which is the
// radar, so Back long never reaches the radar's recalibration.
SettingsKeyResult vp_settings_key(VpKey key, VpPress press);
