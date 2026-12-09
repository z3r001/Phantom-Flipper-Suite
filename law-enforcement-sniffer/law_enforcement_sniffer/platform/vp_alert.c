#include "platform/vp_alert.h"

static const NotificationSequence sequence_alert_tetra_full = {
    &message_display_backlight_on,
    &message_vibro_on,
    &message_red_255,
    &message_delay_250,
    &message_vibro_off,
    &message_red_0,
    &message_blue_255,
    &message_delay_250,
    &message_blue_0,
    NULL,
};

static const NotificationSequence sequence_alert_tetra_silent = {
    &message_display_backlight_on,
    &message_red_255,
    &message_delay_250,
    &message_red_0,
    &message_blue_255,
    &message_delay_250,
    &message_blue_0,
    NULL,
};

static const NotificationSequence sequence_alert_pmr_full = {
    &message_display_backlight_on,
    &message_vibro_on,
    &message_green_255,
    &message_delay_100,
    &message_vibro_off,
    &message_delay_250,
    &message_green_0,
    NULL,
};

static const NotificationSequence sequence_alert_pmr_silent = {
    &message_display_backlight_on,
    &message_green_255,
    &message_delay_250,
    &message_delay_100,
    &message_green_0,
    NULL,
};

// The lights and the vibration of the siren alert: red / blue / red LED, one color per whoop (400 ms =
// 250 + 100 + 50), vibration for the whole sequence. Delays: 3 * 400 = 1200 ms = ALERT_SEQUENCE_MS (a source
// contract and a simulation check add the delays up). The sound is NOT part of this sequence any more: it is
// played by platform/vp_sound.c (core/vp_siren.c), started at the same moment.
static const NotificationSequence sequence_police_lights = {
    &message_display_backlight_on,
    &message_vibro_on,

    &message_red_255,
    &message_delay_250,
    &message_delay_100,
    &message_delay_50,
    &message_red_0,

    &message_blue_255,
    &message_delay_250,
    &message_delay_100,
    &message_delay_50,
    &message_blue_0,

    &message_red_255,
    &message_delay_250,
    &message_delay_100,
    &message_delay_50,
    &message_vibro_off,
    &message_red_0,
    NULL,
};

// One calibration sonar pulse. The beep and the vibration start together, and the sequence ends with the sound
// off and the vibration off: no pulse can leave an output running. SONAR_PULSE_MS is the length of the delay.
static const NotificationSequence sequence_sonar_full = {
    &message_vibro_on,
    &message_note_a6,
    &message_delay_50,
    &message_sound_off,
    &message_vibro_off,
    NULL,
};

// The same pulse for MUTE: the vibration only.
static const NotificationSequence sequence_sonar_haptic = {
    &message_vibro_on,
    &message_delay_50,
    &message_vibro_off,
    NULL,
};

void vp_alert_play(VineApp* app, ChannelKind kind, AlertStyle style, bool siren) {
    if(style == AlertStyleNone) return;
    const bool full = (style == AlertStyleFull);

    // The sequences have different lengths, hence different array types: they
    // cannot share one conditional expression.
    if(kind == KindPmr) {
        if(full) {
            notification_message(app->notifier, &sequence_alert_pmr_full);
            if(siren) vp_sound_request(app, VpSoundRoger); // 2.3: a strong PMR446 transmission ends the lights with the roger beep
        } else {
            notification_message(app->notifier, &sequence_alert_pmr_silent);
        }
    } else {
        if(full && siren) {
            // Extremely close transmitter: the only alert that uses the buzzer. Lights + vibration from the
            // notification service, the sound from platform/vp_sound.c (it starts at once from this thread).
            notification_message(app->notifier, &sequence_police_lights);
            vp_sound_request(app, VpSoundSiren);
        } else if(full) {
            notification_message(app->notifier, &sequence_alert_tetra_full);
        } else {
            notification_message(app->notifier, &sequence_alert_tetra_silent);
        }
    }
}

void vp_alert_siren_preview(VineApp* app) {
    vp_sound_request(app, VpSoundPreview);
}

void vp_alert_vibrate_once(VineApp* app) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    const bool stealth = app->stealth;
    furi_mutex_release(app->state_lock);
    if(!stealth) notification_message(app->notifier, &sequence_single_vibro);
}

void vp_alert_confirm_beep(VineApp* app) {
    vp_sound_request(app, VpSoundConfirm);
}

// Stealth = no LED, no vibration, no sound, backlight off. Any key press wakes the
// backlight for a moment (notification service behavior), then it goes dark again.
void vp_alert_apply_stealth(VineApp* app, StealthAction action) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    const bool target = (action == StealthToggle) ? !app->stealth : (action == StealthOn);
    const bool changed = (target != app->stealth);
    app->stealth = target;
    furi_mutex_release(app->state_lock);

    if(!changed) return;
    if(target) {
        notification_message(app->notifier, &sequence_display_backlight_off);
    } else {
        notification_message(app->notifier, &sequence_display_backlight_on);
    }
    FURI_LOG_I(TAG, "Stealth %s", target ? "ON" : "OFF");
}

void vp_alert_sonar_pulse(VineApp* app) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    const bool muted = app->muted;
    const bool stealth = app->stealth;
    furi_mutex_release(app->state_lock);

    if(stealth) return;
    // The sequences have different lengths, hence different array types: no conditional expression.
    if(muted) {
        notification_message(app->notifier, &sequence_sonar_haptic);
    } else {
        notification_message(app->notifier, &sequence_sonar_full);
    }
}
