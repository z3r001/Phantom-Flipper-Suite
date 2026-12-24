#include "platform/vp_sound.h"

#include <furi_hal.h>
#include <stdlib.h>

#include "core/vp_config.h"
#include "platform/vp_diag.h"
#include "platform/vp_state.h"

// The exit waits at most this long for a playing sound to fade out: its release plus a second for the timer service. The speaker is
// acquired and released by the timer service's thread (the mutex has an owner), so the exit must not release it from the main thread:
// it waits for the sound's own end. A timer service blocked for longer than this leaves the speaker held until the Flipper restarts
// (KNOWN_ISSUES KI-16), which is logged.
#define SOUND_EXIT_WAIT_MS (SIREN_RELEASE_MS + 1000U)
#define SOUND_EXIT_POLL_MS 5U

static bool sound_flag(const bool* flag) {
    return __atomic_load_n(flag, __ATOMIC_ACQUIRE);
}

static void sound_set_flag(bool* flag) {
    __atomic_store_n(flag, true, __ATOMIC_RELEASE);
}

// The beeps of the settings opening and closing.
static bool sound_is_settings_beep(VpSoundKind kind) {
    return (kind == VpSoundSettingsOpen) || (kind == VpSoundSettingsClose);
}

// These obey mute and the Siren Volume (the siren, its preview, the audition of a melody, the roger beep, the beeps of the settings);
// the confirmation and the error beep only stealth.
static bool sound_is_alert(VpSoundKind kind) {
    return (kind == VpSoundSiren) || (kind == VpSoundPreview) || (kind == VpSoundAudition) || (kind == VpSoundRoger) ||
           sound_is_settings_beep(kind);
}

// What the radio raised: no key cuts it, delays it or drops it.
static bool sound_is_from_radio(VpSoundKind kind) {
    return (kind == VpSoundSiren) || (kind == VpSoundRoger);
}

// The answer to a key: only the newest one is worth hearing.
static bool sound_answers_key(VpSoundKind kind) {
    return (kind == VpSoundAudition) || (kind == VpSoundError) || sound_is_settings_beep(kind);
}

// A recorded operation (lastrun.txt): a crash while it sounds switches the sound off for the next runs. The beeps that come with every
// visit of the settings are not worth two writes to the card each.
static bool sound_is_recorded(VpSoundKind kind) {
    return (kind != VpSoundConfirm) && !sound_is_settings_beep(kind);
}

// The Flipper's own Stealth Mode (the lock menu of the desktop). The notification service obeys it by itself; the speaker is taken
// straight from the HAL here, which plays whatever it is given.
static bool sound_flipper_stealth(void) {
    return furi_hal_rtc_is_flag_set(FuriHalRtcFlagStealthMode);
}

// Milliseconds since `since`, in 32 bits (the image carries no 64-bit division; the same truncation as 1.x).
static uint32_t sound_elapsed_ms(uint32_t since) {
    const uint32_t ticks_per_second = furi_ms_to_ticks(1000U);
    const uint32_t ticks = furi_get_tick() - since;
    return ((ticks / ticks_per_second) * 1000U) + (((ticks % ticks_per_second) * 1000U) / ticks_per_second);
}

// The live values: mute / stealth stop a sound at once, a new volume follows at the next frame. A busy lock keeps
// the values of the frame before (the callback never waits).
static void sound_read_live(VineApp* app, VpSound* sound) {
    if(furi_mutex_acquire(app->state_lock, 0U) != FuriStatusOk) return;
    const bool alerts = sound_is_alert(sound->kind);
    sound->silent = !app->app_running || app->stealth || (alerts && app->muted);
    sound->level = app->siren_level;
    furi_mutex_release(app->state_lock);
}

// The last frame: the speaker stops, is given back, the tick may reap the session.
static void sound_finish(VpSound* sound) {
    if(sound->held) {
        if(sound->playing) furi_hal_speaker_stop();
        furi_hal_speaker_release(); // also stops the PWM timer
    }
    sound->held = false;
    sound->playing = false;
    sound_set_flag(&sound->done);
}

// Last volume -> 0 over SIREN_RELEASE_MS in SIREN_FRAME_MS steps (whatever the frame of the tone), then the speaker stops.
static void sound_fade_frame(VpSound* sound) {
    const uint32_t steps = SIREN_RELEASE_MS / SIREN_FRAME_MS;
    const uint32_t step = 1U + (sound_elapsed_ms(sound->release_started) / SIREN_FRAME_MS);
    const uint32_t volume = (step < steps) ? ((sound->last_volume * (steps - step)) / steps) : 0U;
    if(volume == 0U) {
        sound_finish(sound);
        return;
    }
    furi_hal_speaker_set_volume((float)volume / 1000.0f);
}

// A sound that plays goes quiet over SIREN_RELEASE_MS (no click); a silent one ends at once.
static void sound_stop_now(VpSound* sound) {
    if(!sound->playing) {
        sound_finish(sound);
        return;
    }
    sound->fading = true;
    sound->release_started = furi_get_tick();
    sound_fade_frame(sound);
}

// The frame of the moment, whatever the kind: the whoops, a melody, the error beep.
static bool sound_frame(VpSound* sound, uint32_t t_ms, SirenFrame* frame) {
    if(sound->kind == VpSoundError) return vp_error_beep_frame(t_ms, frame);
    if(sound->kind == VpSoundRoger) return vp_roger_beep_frame(t_ms, sound->level, frame);
    if(sound_is_settings_beep(sound->kind)) return vp_settings_beep_frame(t_ms, sound->kind == VpSoundSettingsOpen, sound->level, frame);
    const bool preview = (sound->kind != VpSoundSiren);
    if(sound->session_melody != NULL) return vp_melody_frame(sound->session_melody, t_ms, sound->level, preview, frame);
    return preview ? vp_siren_preview_frame(t_ms, sound->level, frame) : vp_siren_frame(t_ms, sound->level, frame);
}

static void sound_tone_frame(VineApp* app, VpSound* sound) {
    sound_read_live(app, sound);
    if(sound->silent || sound_flag(&sound->quit) || sound_flag(&sound->cut)) {
        sound_stop_now(sound);
        return;
    }
    SirenFrame frame;
    const bool more = sound_frame(sound, sound_elapsed_ms(sound->started), &frame);
    if(!more && sound->playing) { // a melody may end on a tone: it fades out like a sound that is stopped
        sound_stop_now(sound);
        return;
    }
    if(frame.sound) {
        const float volume = (float)frame.volume_permille / 1000.0f;
        if(!sound->playing || (frame.freq_hz != sound->playing_hz)) {
            furi_hal_speaker_start((float)frame.freq_hz, volume);
            sound->playing = true;
            sound->playing_hz = frame.freq_hz;
        } else {
            furi_hal_speaker_set_volume(volume);
        }
        sound->last_volume = frame.volume_permille;
    } else if(sound->playing) {
        furi_hal_speaker_stop();
        sound->playing = false;
    }
    if(!more) sound_finish(sound);
}

static void sound_confirm_frame(VineApp* app, VpSound* sound) {
    sound_read_live(app, sound);
    if(sound->silent || sound_flag(&sound->quit) || sound_flag(&sound->cut) || (sound_elapsed_ms(sound->started) >= CONFIRM_BEEP_MS)) {
        sound_finish(sound);
        return;
    }
    if(!sound->playing) {
        furi_hal_speaker_start(CONFIRM_BEEP_HZ, CONFIRM_BEEP_VOLUME);
        sound->playing = true;
    }
}

// The timer service, every frame of the session.
static void sound_timer_callback(void* context) {
    VineApp* app = context;
    VpSound* sound = &app->sound;
    if(sound_flag(&sound->done)) return; // the last frame has played: the tick stops the timer
    if(!sound->held) {
        if(!furi_hal_speaker_acquire(0U)) {
            sound->busy = true; // logged by the tick: the timer service has a 1 KB stack, a log line is not for it
            sound_set_flag(&sound->done);
            return;
        }
        sound->held = true;
        sound->started = furi_get_tick();
    }
    if(sound->fading) {
        sound_fade_frame(sound);
    } else if(sound->kind == VpSoundConfirm) {
        sound_confirm_frame(app, sound);
    } else {
        sound_tone_frame(app, sound);
    }
}

// Under sound->lock, no session active: the whoops (or the beep) on the timer service.
static void sound_start_timer(VpSound* sound) {
    sound->held = false;
    sound->playing = false;
    sound->fading = false;
    sound->playing_hz = 0U;
    sound->last_volume = 0U;
    sound->started = furi_get_tick();
    sound->release_started = sound->started;
    __atomic_store_n(&sound->cut, false, __ATOMIC_RELEASE);
    __atomic_store_n(&sound->done, false, __ATOMIC_RELEASE);
    sound->active = true;
    const uint32_t frame_ms = (sound->kind == VpSoundRoger) ? ROGER_FRAME_MS : SIREN_FRAME_MS;
    furi_check(furi_timer_start(sound->timer, furi_ms_to_ticks(frame_ms)) == FuriStatusOk);
}

// Under sound->lock, no session active. False when the sound is not played at all.
static bool sound_start(VineApp* app, VpSound* sound, VpSoundKind kind) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    const bool alerts = sound_is_alert(kind);
    const bool silent = !app->app_running || app->stealth || (alerts && app->muted) ||
                        (alerts && (vp_siren_level_permille(app->siren_level) == 0U));
    const SirenLevel level = app->siren_level;
    const bool custom = app->prefs.custom_sound;
    furi_mutex_release(app->state_lock);
    if(silent) return false;
    if(sound_flipper_stealth()) return false;
    const VpMelody* melody = NULL;
    if(kind == VpSoundAudition) {
        melody = sound->melody[VpMelodySlotAudition];
        if(melody == NULL) return false; // nothing to audition
    } else if(((kind == VpSoundSiren) || (kind == VpSoundPreview)) && custom) {
        melody = sound->melody[VpMelodySlotActive]; // no valid melody: the built-in siren
    }
    if(vp_diag_quarantined(VpOpSiren) && (kind != VpSoundConfirm)) {
        if(alerts && sound_is_recorded(kind)) FURI_LOG_W(TAG, "SOUND: the siren sound is off (safe mode after a crash)");
        return false;
    }
    if(sound_is_recorded(kind)) vp_diag_enter(VpOpSiren);
    sound->kind = kind;
    sound->session_melody = melody;
    sound->level = level;
    sound->silent = false;
    sound->busy = false;
    sound_start_timer(sound);
    return true;
}

// Under sound->lock: the session is over (its callback set `done`). After furi_timer_flush() the timer service holds no callback of
// it any more, so the next session may write the fields and a melody that waited may replace the one the session read.
static void sound_reap(VpSound* sound) {
    furi_timer_stop(sound->timer);
    furi_timer_flush();
    if(sound->busy) FURI_LOG_W(TAG, "Speaker busy: no sound (LED+vibration as usual)");
    if(sound_is_recorded(sound->kind)) vp_diag_leave(VpOpSiren);
    sound->active = false;
    sound->session_melody = NULL;
    for(uint32_t slot = 0U; slot < (uint32_t)VpMelodySlotCount; slot++) {
        if(!sound->melody_waits[slot]) continue;
        free(sound->melody[slot]);
        sound->melody[slot] = sound->melody_next[slot];
        sound->melody_next[slot] = NULL;
        sound->melody_waits[slot] = false;
    }
}

// Under sound->lock, no session active: the request that waited, by importance (the alerts of the radio first; a siren replaces a
// preview that waited, which would be the same sound again).
static void sound_start_pending(VineApp* app, VpSound* sound) {
    static const uint8_t order[] = {
        VpSoundSiren, VpSoundRoger, VpSoundPreview, VpSoundAudition, VpSoundError, VpSoundConfirm, VpSoundSettingsOpen, VpSoundSettingsClose};
    _Static_assert(sizeof(order) == (size_t)VpSoundKindCount, "every kind has its place in the order");
    if((sound->pending & (1U << VpSoundSiren)) != 0U) sound->pending &= (uint8_t)~(1U << VpSoundPreview);
    for(size_t i = 0; i < sizeof(order); i++) {
        const VpSoundKind kind = (VpSoundKind)order[i];
        if((sound->pending & (1U << kind)) == 0U) continue;
        sound->pending &= (uint8_t)~(1U << kind);
        if(sound_start(app, sound, kind)) return;
    }
}

void vp_sound_init(VineApp* app) {
    VpSound* sound = &app->sound;
    sound->lock = furi_mutex_alloc(FuriMutexTypeNormal);
    sound->timer = furi_timer_alloc(sound_timer_callback, FuriTimerTypePeriodic, app);
    sound->active = false;
    sound->pending = 0U;
    sound->done = false;
    sound->quit = false;
    sound->cut = false;
    for(uint32_t slot = 0U; slot < (uint32_t)VpMelodySlotCount; slot++) {
        sound->melody[slot] = NULL;
        sound->melody_next[slot] = NULL;
        sound->melody_waits[slot] = false;
    }
    sound->session_melody = NULL;
}

void vp_sound_set_melody(VineApp* app, VpMelodySlot slot, VpMelody* melody) {
    if((uint32_t)slot >= (uint32_t)VpMelodySlotCount) {
        free(melody);
        return;
    }
    VpSound* sound = &app->sound;
    furi_mutex_acquire(sound->lock, FuriWaitForever);
    if(sound->melody_waits[slot]) free(sound->melody_next[slot]); // never read by the timer
    sound->melody_next[slot] = NULL;
    sound->melody_waits[slot] = false;
    if(sound->active && (sound->melody[slot] != NULL) && (sound->session_melody == sound->melody[slot])) {
        sound->melody_next[slot] = melody; // the timer reads the current one: swapped at the reap
        sound->melody_waits[slot] = true;
    } else {
        free(sound->melody[slot]);
        sound->melody[slot] = melody;
    }
    furi_mutex_release(sound->lock);
}

void vp_sound_request(VineApp* app, VpSoundKind kind) {
    if((unsigned)kind >= (unsigned)VpSoundKindCount) return;
    const uint8_t from_radio = (uint8_t)((1U << VpSoundSiren) | (1U << VpSoundRoger));
    VpSound* sound = &app->sound;
    furi_mutex_acquire(sound->lock, FuriWaitForever);
    if(sound->active && sound_flag(&sound->done)) sound_reap(sound); // its last frame has played, only the tick has not come by yet
    const bool radio_sounds = sound->active && sound_is_from_radio(sound->kind);
    if(sound_is_settings_beep(kind) && (radio_sounds || ((sound->pending & from_radio) != 0U))) {
        furi_mutex_release(sound->lock);
        return;
    }
    if(sound->active) {
        const bool gives_way = !radio_sounds && (sound_is_from_radio(kind) || sound_answers_key(kind));
        if(gives_way) __atomic_store_n(&sound->cut, true, __ATOMIC_RELEASE);
        if(sound_answers_key(kind)) sound->pending &= from_radio; // browsing never queues up melodies
    }
    sound->pending |= (uint8_t)(1U << kind);
    if(!sound->active) sound_start_pending(app, sound);
    furi_mutex_release(sound->lock);
}

void vp_sound_tick(VineApp* app) {
    VpSound* sound = &app->sound;
    furi_mutex_acquire(sound->lock, FuriWaitForever);
    if(sound->active && sound_flag(&sound->done)) {
        sound_reap(sound);
        sound_start_pending(app, sound);
    }
    furi_mutex_release(sound->lock);
}

void vp_sound_deinit(VineApp* app) {
    VpSound* sound = &app->sound;
    sound_set_flag(&sound->quit); // a playing sound fades out, nothing new starts (app_running is false already)
    furi_mutex_acquire(sound->lock, FuriWaitForever);
    sound->pending = 0U;
    for(uint32_t waited = 0U; sound->active && !sound_flag(&sound->done) && (waited < SOUND_EXIT_WAIT_MS);
        waited += SOUND_EXIT_POLL_MS) {
        furi_delay_ms(SOUND_EXIT_POLL_MS);
    }
    if(sound->active) {
        if(!sound_flag(&sound->done)) FURI_LOG_E(TAG, "SOUND: last sound over %u ms", SOUND_EXIT_WAIT_MS);
        sound_reap(sound);
    }
    for(uint32_t slot = 0U; slot < (uint32_t)VpMelodySlotCount; slot++) { // no session is left: nothing reads any block
        if(sound->melody_waits[slot]) free(sound->melody_next[slot]);
        free(sound->melody[slot]);
        sound->melody[slot] = NULL;
        sound->melody_next[slot] = NULL;
        sound->melody_waits[slot] = false;
    }
    furi_mutex_release(sound->lock);
    furi_timer_free(sound->timer);
    furi_mutex_free(sound->lock);
}

// 2.3: the double beep of leaving the app (Back long). Main thread, after vp_sound_deinit (the timer service no longer owns the
// speaker): blocks for EXIT_BEEP_MS, frame by frame from the same pure function the tests run. Nothing in stealth, while muted,
// at volume Off, in safe mode after a crash while the speaker sounded, or when the speaker is held by another app.
void vp_sound_exit_beep(bool quiet, SirenLevel level) {
    if(quiet || (vp_siren_level_permille(level) == 0U) || sound_flipper_stealth() || vp_diag_quarantined(VpOpSiren)) return;
    if(!furi_hal_speaker_acquire(0U)) return;
    SirenFrame frame;
    bool playing = false;
    for(uint32_t t = 0U; vp_exit_beep_frame(t, level, &frame); t += EXIT_BEEP_FRAME_MS) {
        if(frame.sound && !playing) {
            furi_hal_speaker_start((float)frame.freq_hz, (float)frame.volume_permille / 1000.0f);
            playing = true;
        } else if(!frame.sound && playing) {
            furi_hal_speaker_stop();
            playing = false;
        }
        furi_delay_ms(EXIT_BEEP_FRAME_MS);
    }
    if(playing) furi_hal_speaker_stop();
    furi_hal_speaker_release();
}
