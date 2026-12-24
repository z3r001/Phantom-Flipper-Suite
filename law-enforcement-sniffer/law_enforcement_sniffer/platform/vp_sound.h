/**
 * vp_sound.h - the speaker of the app: the siren, its preview and the confirmation beep, without a thread of their own (2.0)
 *
 * Layer: 1 (platform)
 * 1.x - 2.0 beta played every sound on a thread of its own (LesBuzzer, 2 KB of stack for the whole run). Now one sound at a time is
 * rendered by a periodic FuriTimer: its callback runs in the firmware's timer service, computes the frame of the moment from
 * furi_get_tick() (core/vp_siren.c: 10 ms frames for the classic whoops) and
 * drives the speaker HAL. The timer service runs at the firmware's timer priority (below the app's threads, which spend most of
 * their time waiting: a frame comes late only while they compute) on a 1 KB stack: the callback never logs and never blocks: it takes the speaker with a timeout of 0 (another program holding it costs
 * the sound, never the LED / vibration of the alert), it reads mute / stealth / the volume with a try-lock of state_lock (a busy
 * lock keeps the values of the frame before), and it owns the speaker from the first frame to the last (the HAL checks that the
 * thread that drives the speaker is the one that took it: acquire, start, set_volume, stop and release all happen in the timer
 * service).
 *
 * Who does what:
 *   vp_sound_request()  any thread (the radio worker for the siren, the main thread for the preview and the beep): starts the sound
 *                       at once when none plays, otherwise remembers it (one of each kind) for when the current one ends.
 *   vp_sound_tick()     the main thread's tick (app_tick_callback, every UI_TICK_MS): reaps a sound whose last frame has played (stops
 *                       the timer, waits until the timer service has let go of it, closes the recorded operation) and starts the
 *                       one that waited.
 *   vp_sound_deinit()   the main thread at the exit, after the radio worker is gone: a playing sound fades out (SIREN_RELEASE_MS),
 *                       the timer is freed.
 * The siren and the preview are a recorded operation (VpOpSiren, platform/vp_diag.h): entered by the caller that starts them, left
 * by the tick that reaps them, so a crash while the speaker sounds switches the sound off for the next runs.
 * The custom melody (Settings -> Custom, core/vp_melody.h): a siren or a preview that starts while Custom is On and a valid melody
 * is published plays that melody instead of the whoops, with the same rules (mute, stealth, volume, a busy speaker, the quarantine of
 * VpOpSiren, the fade-out). The melody is a heap block owned here: vp_sound_set_melody() publishes a new one (or none); while a
 * session plays, the timer reads the one it started with and the new one waits until the tick has reaped that session (after
 * furi_timer_flush() the timer service holds no callback any more): only then is the old block freed.
 */
#pragma once

#include <furi.h>
#include <stdbool.h>
#include <stdint.h>

#include "core/vp_melody.h"
#include "core/vp_siren.h"

typedef enum {
    VpSoundSiren = 0, // the alert siren (SIREN_YELPS whoops, or the custom melody while Custom is On and it is valid)
    VpSoundPreview, // one whoop (or one cycle of the custom melody), at the chosen volume (the Siren Volume row)
    VpSoundConfirm, // CONFIRM_BEEP_HZ for CONFIRM_BEEP_MS (Romanian chosen on the Language row, Reset Settings, a melody chosen)
    VpSoundAudition, // one cycle of the melody of the file the Custom File row shows (the audition slot), Custom On or Off
    VpSoundError, // two low beeps: the file the Custom File row shows is not a valid melody
    VpSoundRoger, // 2.3: the roger beep of a strong PMR446 transmission (1000 Hz, gap, 1500 Hz): built in, never replaced by the custom melody
    VpSoundSettingsOpen, // the short beep of the settings opening
    VpSoundSettingsClose, // the lower one of the settings closing, whichever way they are left
    VpSoundKindCount,
} VpSoundKind;
_Static_assert((unsigned)VpSoundKindCount <= 8U, "the pending requests are a bitmask of 8 bits");

// The two melodies the sound owns: the siren's (Custom) and the one being auditioned on the Custom File row.
typedef enum {
    VpMelodySlotActive = 0,
    VpMelodySlotAudition,
    VpMelodySlotCount,
} VpMelodySlot;

typedef struct {
    FuriMutex* lock; // requesters and the tick: `active`, `pending`, the start of a session. Never taken by the timer callback
    FuriTimer* timer;
    bool active; // a session was started and not reaped yet (lock)
    uint8_t pending; // 1 << VpSoundKind: requests that came while a sound played (lock)
    // ---- the session: written by the starter before the timer starts, then the timer callback's alone until `done` ----
    VpSoundKind kind;
    uint32_t started; // furi_get_tick() of the first frame
    uint32_t release_started; // furi_get_tick() when the fade-out began (fading)
    uint32_t playing_hz;
    uint32_t last_volume; // per mille, of the last frame that sounded
    SirenLevel level; // the live values, refreshed every frame the try-lock succeeds
    bool silent;
    bool busy; // another program held the speaker at the first frame: the session ends silent
    bool held; // the speaker was taken by the callback
    bool playing; // the PWM timer of the speaker runs
    bool fading;
    // ---- shared with the callback (atomic) ----
    bool done; // the callback played its last frame and gave the speaker back
    bool quit; // the exit: fade out now
    bool cut; // a newer request replaces this session (a siren, or another key on the settings): fade out now
    // ---- the melodies (lock): melody[slot] is what the next session of that slot plays; `session_melody` the one the current session
    //      plays (NULL: the whoops / a beep), never changed while it plays; melody_next[slot] waits for the reap while melody_waits[slot] ----
    VpMelody* melody[VpMelodySlotCount];
    VpMelody* melody_next[VpMelodySlotCount];
    bool melody_waits[VpMelodySlotCount];
    const VpMelody* session_melody;
} VpSound;

struct VineApp;

// Main thread, before any requester exists / after every requester is gone.
void vp_sound_init(struct VineApp* app);
void vp_sound_deinit(struct VineApp* app);

// Any thread. Silent (nothing starts) while the app stops, in stealth (the app's or the Flipper's own), while muted or at volume Off
// (all but the confirmation and the error beep), or in safe mode after a crash while the speaker sounded.
// Who gives way to whom: the alerts of the radio (the siren, the roger beep) cut any sound of the settings and are never cut
// themselves. The answer to a key (an audition, the error beep, the two beeps of the settings) cuts the sound of the key before it and
// replaces whatever of the settings waited. The two beeps of the settings are dropped while an alert sounds or waits: played after it
// they would answer a key nobody remembers. An audition without a melody in its slot plays nothing.
void vp_sound_request(struct VineApp* app, VpSoundKind kind);

// 2.3: the double beep of leaving the app, blocking (about EXIT_BEEP_MS), called once by the main thread after vp_sound_deinit.
// `quiet` = stealth or muted at the exit. Silent at volume Off and in the Flipper's own Stealth Mode too.
void vp_sound_exit_beep(bool quiet, SirenLevel level);

// The main thread's tick.
void vp_sound_tick(struct VineApp* app);

// Main thread: `melody` (a heap block, owned from now on; NULL = none) becomes the melody of `slot`. A melody that a playing session
// still reads is freed once that session is reaped.
void vp_sound_set_melody(struct VineApp* app, VpMelodySlot slot, VpMelody* melody);
