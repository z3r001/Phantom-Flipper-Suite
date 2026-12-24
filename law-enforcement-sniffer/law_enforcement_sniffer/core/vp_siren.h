/**
 * vp_siren.h - the siren sound as a pure function of time
 *
 * Layer: 0 (core, pure)
 * vp_siren_frame() answers "what does the speaker do t ms after the siren started": silent, or a frequency
 * and a volume. The sound timer (platform/vp_sound.c) calls it every frame and feeds the answer
 * to the speaker HAL; the host tests and the preview renderer call the very same function, so what is tested
 * is what plays. Integer arithmetic only (no libm: the glide is an interpolated table of 2^(i/32)).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/vp_config.h"

typedef enum {
    SirenOff = 0, // no sound at all; LED and vibration still alert
    SirenLow,
    SirenMid,
    SirenHigh,
    SirenLevelCount,
} SirenLevel;

#define SIREN_LEVEL_DEFAULT SirenMid

typedef struct {
    bool sound; // false: the speaker is silent in this frame
    uint32_t freq_hz; // valid when sound
    uint32_t volume_permille; // 1..1000 when sound, 0 otherwise
} SirenFrame;

uint32_t vp_siren_level_permille(SirenLevel level); // 0 for Off and for anything out of range
SirenLevel vp_siren_level_from_index(uint32_t index); // clamps to the last level

// Frequency of the glide `pos_ms` after its start (0..SIREN_SWEEP_MS, clamped): LOW * 2^(pos / SWEEP).
uint32_t vp_siren_glide_hz(uint32_t pos_ms);

// The alert siren (SIREN_YELPS whoops). Returns false once `t_ms` is past its end (the frame is then silent).
bool vp_siren_frame(uint32_t t_ms, SirenLevel level, SirenFrame* out);
// One whoop, played when the volume row of the settings changes.
bool vp_siren_preview_frame(uint32_t t_ms, SirenLevel level, SirenFrame* out);
// The error beep of the Custom File row: ERROR_BEEP_HZ, on - gap - on. False once `t_ms` is past ERROR_BEEP_MS.
bool vp_error_beep_frame(uint32_t t_ms, SirenFrame* out);
// 2.3: the roger beep of a strong PMR446 transmission: ROGER_LOW_HZ for ROGER_LOW_MS, ROGER_GAP_MS of silence, ROGER_HIGH_HZ for
// ROGER_HIGH_MS, in the volume of `level`. False once `t_ms` is past ROGER_MS.
bool vp_roger_beep_frame(uint32_t t_ms, SirenLevel level, SirenFrame* out);
// 2.3: the exit beep (Back long leaves the app): EXIT_BEEP_HZ for EXIT_BEEP_ON_MS, EXIT_BEEP_GAP_MS of silence, again, in the
// volume of `level`. False once `t_ms` is past EXIT_BEEP_MS.
bool vp_exit_beep_frame(uint32_t t_ms, SirenLevel level, SirenFrame* out);
// The beep of the settings: SETTINGS_BEEP_OPEN_HZ when they open, SETTINGS_BEEP_CLOSE_HZ when they close, at SETTINGS_BEEP_VOLUME_PCT
// of `level`. False once `t_ms` is past SETTINGS_BEEP_MS.
bool vp_settings_beep_frame(uint32_t t_ms, bool open, SirenLevel level, SirenFrame* out);
