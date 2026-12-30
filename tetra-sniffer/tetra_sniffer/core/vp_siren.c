#include "core/vp_siren.h"

#include <string.h>

// round(65536 * 2^(i / 32)), i = 0..32: one octave in 32 steps (Q16). Generated with python3, checked by the host tests.
static const uint32_t glide_table[33] = {
    65536, 66971, 68438, 69936, 71468, 73032, 74632, 76266, 77936, 79642, 81386, 83169, 84990,
    86851, 88752, 90696, 92682, 94711, 96785, 98905, 101070, 103283, 105545, 107856, 110218, 112631,
    115098, 117618, 120194, 122825, 125515, 128263, 131072,
};

uint32_t vp_siren_level_permille(SirenLevel level) {
    switch(level) {
    case SirenLow:
        return SIREN_VOLUME_LOW_PERMILLE;
    case SirenMid:
        return SIREN_VOLUME_MID_PERMILLE;
    case SirenHigh:
        return SIREN_VOLUME_HIGH_PERMILLE;
    default:
        return 0U;
    }
}

SirenLevel vp_siren_level_from_index(uint32_t index) {
    return (index >= (uint32_t)SirenLevelCount) ? (SirenLevel)(SirenLevelCount - 1) : (SirenLevel)index;
}

uint32_t vp_siren_glide_hz(uint32_t pos_ms) {
    if(pos_ms > SIREN_SWEEP_MS) pos_ms = SIREN_SWEEP_MS;
    // position in 1/256 of a table step: 0 .. 32 * 256
    const uint32_t scaled = (pos_ms * 32U * 256U) / SIREN_SWEEP_MS;
    const uint32_t index = scaled >> 8;
    const uint32_t frac = scaled & 255U;
    const uint32_t low = glide_table[index];
    const uint32_t high = glide_table[(index < 32U) ? (index + 1U) : 32U];
    const uint32_t q16 = low + (((high - low) * frac) >> 8);
    return ((SIREN_FREQ_LOW_HZ * q16) + 32768U) >> 16;
}

static void silent_frame(SirenFrame* out) {
    out->sound = false;
    out->freq_hz = 0U;
    out->volume_permille = 0U;
}

// A steady tone. Volume 0 is silence: the speaker is never started just to say nothing.
static void tone_frame(uint32_t freq_hz, uint32_t volume_permille, SirenFrame* out) {
    if(volume_permille == 0U) return;
    out->sound = true;
    out->freq_hz = freq_hz;
    out->volume_permille = volume_permille;
}

// One whoop at `within` ms after its start: the glide, the fades, the pause.
static void whoop_frame(uint32_t within, uint32_t level_permille, SirenFrame* out) {
    silent_frame(out);
    if((within >= SIREN_SWEEP_MS) || (level_permille == 0U)) return;

    uint32_t envelope = 1000U;
    if(within < SIREN_ATTACK_MS) envelope = (within * 1000U) / SIREN_ATTACK_MS;
    const uint32_t remaining = SIREN_SWEEP_MS - within;
    if(remaining < SIREN_RELEASE_MS) {
        const uint32_t release = (remaining * 1000U) / SIREN_RELEASE_MS;
        if(release < envelope) envelope = release;
    }
    const uint32_t volume = (envelope * level_permille) / 1000U;
    if(volume == 0U) return;

    out->sound = true;
    out->volume_permille = volume;
    out->freq_hz = vp_siren_glide_hz(within - (within % SIREN_STEP_MS));
}

bool vp_siren_frame(uint32_t t_ms, SirenLevel level, SirenFrame* out) {
    if(t_ms >= ALERT_SEQUENCE_MS) {
        silent_frame(out);
        return false;
    }
    whoop_frame(t_ms % SIREN_YELP_MS, vp_siren_level_permille(level), out);
    return true;
}

bool vp_siren_preview_frame(uint32_t t_ms, SirenLevel level, SirenFrame* out) {
    if(t_ms >= SIREN_PREVIEW_MS) {
        silent_frame(out);
        return false;
    }
    whoop_frame(t_ms, vp_siren_level_permille(level), out);
    return true;
}

bool vp_roger_beep_frame(uint32_t t_ms, SirenLevel level, SirenFrame* out) {
    silent_frame(out);
    if(t_ms >= ROGER_MS) return false;
    const bool low = (t_ms < ROGER_LOW_MS);
    if(low || (t_ms >= (ROGER_LOW_MS + ROGER_GAP_MS))) tone_frame(low ? ROGER_LOW_HZ : ROGER_HIGH_HZ, vp_siren_level_permille(level), out);
    return true;
}

bool vp_exit_beep_frame(uint32_t t_ms, SirenLevel level, SirenFrame* out) {
    silent_frame(out);
    if(t_ms >= EXIT_BEEP_MS) return false;
    if((t_ms < EXIT_BEEP_ON_MS) || (t_ms >= (EXIT_BEEP_ON_MS + EXIT_BEEP_GAP_MS))) tone_frame(EXIT_BEEP_HZ, vp_siren_level_permille(level), out);
    return true;
}

bool vp_settings_beep_frame(uint32_t t_ms, bool open, SirenLevel level, SirenFrame* out) {
    silent_frame(out);
    if(t_ms >= SETTINGS_BEEP_MS) return false;
    tone_frame(open ? SETTINGS_BEEP_OPEN_HZ : SETTINGS_BEEP_CLOSE_HZ, (vp_siren_level_permille(level) * SETTINGS_BEEP_VOLUME_PCT) / 100U, out);
    return true;
}

bool vp_error_beep_frame(uint32_t t_ms, SirenFrame* out) {
    silent_frame(out);
    if(t_ms >= ERROR_BEEP_MS) return false;
    if((t_ms < ERROR_BEEP_ON_MS) || (t_ms >= (ERROR_BEEP_ON_MS + ERROR_BEEP_GAP_MS))) tone_frame(ERROR_BEEP_HZ, ERROR_BEEP_PERMILLE, out);
    return true;
}
