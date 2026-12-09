/**
 * vp_alert.h - LED / vibration alerts, the siren sound requests and stealth mode
 *
 * Layer: 1 (platform)
 * TETRA: red / blue alternating LED (+ vibration unless muted). PMR: green LED (+ vibration
 * unless muted). Stealth = nothing at all, backlight off. The buzzer is used by one alert only:
 * the police-siren yelp for an extremely strong TETRA uplink (the caller decides with
 * vp_siren_due(); muted and stealth never reach it). Called from the radio worker and the main
 * thread; the state flag is guarded by state_lock.
 */
#pragma once

#include "core/vp_detect.h"
#include "platform/vp_state.h"

typedef enum {
    StealthOff = 0,
    StealthOn,
    StealthToggle,
} StealthAction;

// `siren` is honored with the full style only: for TETRA it replaces the red / blue alert (the lights and
// the vibration come from a notification sequence, the sound from platform/vp_sound.c, same start); for PMR (2.3) it adds the roger beep.
void vp_alert_play(VineApp* app, ChannelKind kind, AlertStyle style, bool siren);

// One whoop of the siren at the chosen volume (the settings row calls it when the volume changes). Silent when
// the alerts would be silent (mute, stealth) or the volume is Off (platform/vp_sound.c decides).
void vp_alert_siren_preview(VineApp* app);
// 2.0 (an easter egg of the owner): one short beep, CONFIRM_BEEP_HZ for CONFIRM_BEEP_MS, played by platform/vp_sound.c (its timer
// owns the speaker: acquire, start, stop, release); silent in stealth.
void vp_alert_confirm_beep(VineApp* app);
// 2.0 (an easter egg of the owner): one short vibration (sequence_single_vibro) when the About accordion opens; none in stealth.
void vp_alert_vibrate_once(VineApp* app);

// One calibration sonar pulse: a short beep and a vibration pulse that start and end together. Policy: stealth =
// nothing, mute = vibration only, otherwise both. The notification service plays it from its own queue: the call
// returns at once and no lock is held. Called by the radio worker between two measurements.
void vp_alert_sonar_pulse(VineApp* app);

// Sets / toggles stealth and switches the backlight.
void vp_alert_apply_stealth(VineApp* app, StealthAction action);
