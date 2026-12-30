/**
 * vp_keys.h - the button map of the radar screen, the settings screen as pure tables
 *
 * Layer: 0 (core, pure)
 * Keys and presses have their own enums so that this file needs no Furi header: platform/vp_input.c
 * converts a Furi InputEvent. These functions decide everything a key press does:
 *
 *   vp_radar_key()  radar screen: UP / DOWN walk the modes (the way they walk a list), LEFT / RIGHT walk the last detections;
 *                   held, LEFT / RIGHT set how weak a signal still counts (RIGHT = more sensitive, repeating), DOWN is Stealth
 *                   and UP shows this list on the screen. It gives the action and whether the key is "consumed". An unconsumed Back
 *                   (short OR long) is read by the ViewDispatcher as navigation and ends the app, so the
 *                   table is the one place where "Back short = full recalibration" (consumed) and "Back
 *                   long = leave" (not consumed) are told apart.
 *   vp_settings_key() settings screen (a view of the app's own): UP / DOWN move the selection, LEFT / RIGHT change
 *                   the value of the selected row, OK short toggles or runs it, OK long opens or closes the About accordion.
 *                   Back short closes the accordion when it is open (the view consumes it then), otherwise the
 *                   dispatcher's previous-view handler returns to the radar.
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
    RadarActionHitOlder,
    RadarActionHitNewer,
    RadarActionShowKeys,
    RadarActionMuteToggle,
    RadarActionOpenSettings,
    RadarActionCalibrateFull,
    RadarActionStealthToggle,
    RadarActionTurnPage, // the page that covers the radar: on to its next one, or closed
} RadarAction;

typedef struct {
    RadarAction action;
    bool consumed;
} RadarKeyResult;

// Three short OK in a row switch Stealth. The first two are the mute toggle they always were; the third does not toggle the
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

// What covers the radar.
typedef enum {
    VpPageNone = 0,
    VpPageHit, // a detection: LEFT / RIGHT walk on, OK and Back close it
    VpPageKeys, // the list of the keys: a short press of any key turns it and does nothing else, whoever reads it does not know them yet
} VpPage;

// The list of the keys: a page for the short presses, then one for the long ones. At the first start it comes up by itself, once,
// and only a key takes it away. Opened with UP held, it also makes room for an alert.
typedef enum {
    KeysHidden = 0,
    KeysShort,
    KeysLong,
    KeysFirstShort,
    KeysFirstLong,
} KeysPage;

KeysPage vp_keys_turn(KeysPage page); // a key was pressed: the second page, then none
bool vp_keys_long(KeysPage page); // the page of the long presses
bool vp_keys_yield(KeysPage page); // an alert may close it

// `busy`: a calibration is queued or running. While busy only the mute, Stealth and the list of the keys keep their meaning;
// Back short is swallowed (no second request) and Back long still leaves the app. A short press that would do nothing closes the page.
RadarKeyResult vp_radar_key(VpKey key, VpPress press, bool busy, VpPage page);

typedef enum {
    SettingsActionNone = 0,
    SettingsActionUp, // the row above
    SettingsActionDown, // the row below
    SettingsActionLeft, // the previous value of the selected row
    SettingsActionRight, // the next value of the selected row
    SettingsActionOk, // toggle a two-value row, run an action row, a tap on the About row
    SettingsActionOkLong, // open or close the About accordion
    SettingsActionBack, // Back short: closes the About accordion when it is open (NOT consumed by the table: the view decides)
} SettingsAction;

typedef struct {
    SettingsAction action;
    bool repeat; // the event is the Repeat of a held key: UP / DOWN stop at the first and the last row instead of wrapping
    bool consumed;
} SettingsKeyResult;

// The settings screen: UP / DOWN short move the selection and wrap around the ends; held, they repeat and stop at the
// ends. LEFT / RIGHT short and repeat change the value of the selected row. OK short acts on it, OK long is
// SettingsActionOkLong. Press, Release, the other Long presses and an OK repeat are consumed without an action. Back
// (every event type) is NOT consumed by this table: Back short gives SettingsActionBack, which the view consumes only to
// close an open accordion; otherwise the dispatcher navigates through the previous-view callback of the screen, which is the
// radar (the radar then reads a Back short as the recalibration, never the settings screen's own).
SettingsKeyResult vp_settings_key(VpKey key, VpPress press);
