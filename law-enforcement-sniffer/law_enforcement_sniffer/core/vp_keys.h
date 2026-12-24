/**
 * vp_keys.h - the button map of the radar screen, the settings screen as pure tables
 *
 * Layer: 0 (core, pure)
 * Keys and presses have their own enums so that this file needs no Furi header: platform/vp_input.c
 * converts a Furi InputEvent. These functions decide everything a key press does:
 *
 *   vp_radar_key()  radar screen: UP / DOWN walk the modes (the way they walk a list), LEFT / RIGHT set how much of a
 *                   signal counts as a detection (RIGHT = more sensitive), DOWN long = Stealth, RIGHT long = full
 *                   recalibration. It gives the action and whether the key is "consumed". An unconsumed Back
 *                   (short OR long) is read by the ViewDispatcher as navigation and ends the app, so the
 *                   table is the one place where "Back short = full recalibration" (consumed) and "Back
 *                   long = leave" (not consumed) are told apart (swapped in 2.3).
 *   vp_settings_key() settings screen (1.2, a view of the app's own): UP / DOWN move the selection, LEFT / RIGHT change
 *                   the value of the selected row, OK short toggles or runs it, OK long opens or closes the About accordion
 *                   (2.0); Back short closes the accordion when it is open (the view consumes it then), otherwise the
 *                   dispatcher's previous-view handler returns to the radar.
 * 2.0: the About screen is gone (it is an accordion in the settings), and with it vp_about_key().
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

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

// 2.3: three short OK in a row switch Stealth. The first two are the mute toggle they always were; the third does not toggle the
// mute: it puts the mute back to what it was before the first of the three, and Stealth is switched instead, so the two stay
// independent. The state is the radar's own; it lives in the app and is touched under state_lock.
typedef struct {
    uint8_t count; // short OK presses of the sequence so far (0..2)
    bool muted_at_start; // the mute as it was before the first press of the sequence
    uint32_t last_tick; // furi_get_tick() of the last short OK
} VpOkTaps;

// Called for every radar key event, BEFORE the action of vp_radar_key() is applied, with the mute as it is at that moment. Any
// event of another key, and a long OK, end the sequence; a short OK later than `window_ticks` after the one before starts a new one.
// True on the third short OK in time: the caller sets the mute to *restore_muted and switches Stealth, and applies no mute toggle.
bool vp_ok_taps_step(VpOkTaps* taps, VpKey key, VpPress press, uint32_t now_tick, uint32_t window_ticks, bool muted_now, bool* restore_muted);

// `busy`: a calibration is queued or running. While busy only mute and stealth keep their meaning;
// Back short is swallowed (no second request) and Back long still leaves the app.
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
// radar (the radar then reads a Back short as the recalibration, never the settings screen's own).
SettingsKeyResult vp_settings_key(VpKey key, VpPress press);
