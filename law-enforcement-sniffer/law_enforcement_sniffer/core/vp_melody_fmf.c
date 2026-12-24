#include "core/vp_melody_fmf.h"

#include <string.h>

#define FMF_TYPE       "flipper music format"
#define FMF_NOTE_MAX   128U // the longest "length" of a note (a 128th), as the firmware
#define FMF_OCTAVE_MAX 16U
#define FMF_DOTS_MAX   16U
#define FMF_DIGITS_MAX 4U // a number of a note or of the header: more digits is not a number of this format
// A note longer than 20 s (in 1/100 ms) is refused before the dots can grow it: with bpm * length <= 127872 every value of the
// arithmetic below stays far inside 32 bits (the image carries no 64-bit division: its routine alone is 0.7 KB).
#define FMF_CENTI_MAX  2000000UL

_Static_assert(((FMF_CENTI_MAX + (FMF_CENTI_MAX / 2U)) < UINT32_MAX) && ((24000000UL) < UINT32_MAX), "The note arithmetic fits 32 bits");
_Static_assert(((49388UL << (FMF_OCTAVE_MAX + 1U - 4U)) < UINT32_MAX), "The highest note fits 32 bits before the Hz are taken");

typedef struct {
    bool type;
    bool version;
    bool have_bpm, have_duration, have_octave, have_repeat, have_pause, have_notes;
    uint32_t bpm, duration, octave, repeat, pause_ms;
    const char* notes;
    size_t notes_len;
    uint32_t notes_line;
} FmfState;

typedef struct {
    uint32_t cycle_ms;
    uint32_t notes; // the notes written into the table so far
    bool full; // the next note does not fit MELODY_TOTAL_MAX_MS or MELODY_STEPS_MAX: the song is cut here
} FmfBuild;

static char lc(char c) {
    return ((c >= 'A') && (c <= 'Z')) ? (char)(c - 'A' + 'a') : c;
}

static bool is_blank(char c) {
    return (c == ' ') || (c == '\t');
}

static bool is_digit(char c) {
    return (c >= '0') && (c <= '9');
}

static bool is_letter(char c) {
    return ((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z'));
}

// Plain decimal digits, 1 .. FMF_DIGITS_MAX of them, nothing else.
static bool number_of(const char* text, size_t len, uint32_t* out) {
    if((len == 0U) || (len > FMF_DIGITS_MAX)) return false;
    uint32_t value = 0U;
    for(size_t i = 0; i < len; i++) {
        if(!is_digit(text[i])) return false;
        value = (value * 10U) + (uint32_t)(text[i] - '0');
    }
    *out = value;
    return true;
}

static bool key_is(const char* key, size_t len, const char* word) {
    if(strlen(word) != len) return false;
    for(size_t i = 0; i < len; i++) {
        if(lc(key[i]) != word[i]) return false;
    }
    return true;
}

// One "Key: value" line of the header; a line without ":" and an unknown key are read past.
static VpMelodyError header_line(FmfState* state, const char* line, size_t len, uint32_t number) {
    const char* colon = memchr(line, ':', len);
    if(colon == NULL) return MelodyOk;
    size_t key_len = (size_t)(colon - line);
    while((key_len > 0U) && is_blank(line[key_len - 1U])) key_len--;
    const char* value = colon + 1;
    size_t value_len = len - (size_t)(value - line);
    while((value_len > 0U) && is_blank(*value)) {
        value++;
        value_len--;
    }
    while((value_len > 0U) && is_blank(value[value_len - 1U])) value_len--;
    uint32_t n = 0U;
    if(key_is(line, key_len, "filetype")) {
        if(!state->type) state->type = (value_len == strlen(FMF_TYPE)) && key_is(value, value_len, FMF_TYPE);
    } else if(key_is(line, key_len, "version")) {
        if(!state->version) state->version = number_of(value, value_len, &n) && (n == 0U);
    } else if(key_is(line, key_len, "bpm")) {
        if(state->have_bpm) return MelodyOk;
        if(!number_of(value, value_len, &n) || (n < 1U) || (n > FMF_BPM_MAX)) return MelodyErrDirective;
        state->bpm = n;
        state->have_bpm = true;
    } else if(key_is(line, key_len, "duration")) {
        if(state->have_duration) return MelodyOk;
        if(!number_of(value, value_len, &n) || (n < 1U) || (n > FMF_NOTE_MAX)) return MelodyErrDirective;
        state->duration = n;
        state->have_duration = true;
    } else if(key_is(line, key_len, "octave")) {
        if(state->have_octave) return MelodyOk;
        if(!number_of(value, value_len, &n) || (n > FMF_OCTAVE_MAX)) return MelodyErrDirective;
        state->octave = n;
        state->have_octave = true;
    } else if(key_is(line, key_len, "repeat_count")) {
        if(state->have_repeat) return MelodyOk;
        if(!number_of(value, value_len, &n) || (n < 1U) || (n > MELODY_REPEAT_MAX)) return MelodyErrDirective;
        state->repeat = n;
        state->have_repeat = true;
    } else if(key_is(line, key_len, "pause_between_cycles_ms")) {
        if(state->have_pause) return MelodyOk;
        // as in a .csv: up to half a frame over the limit is rounded down to it
        if(!number_of(value, value_len, &n) || (n > (MELODY_PAUSE_MAX_MS + (SIREN_FRAME_MS / 2U) - 1U))) return MelodyErrDirective;
        state->pause_ms = ((n + (SIREN_FRAME_MS / 2U)) / SIREN_FRAME_MS) * SIREN_FRAME_MS;
        state->have_pause = true;
    } else if(key_is(line, key_len, "notes")) {
        if(state->have_notes) return MelodyOk;
        state->notes = value;
        state->notes_len = value_len;
        state->notes_line = number;
        state->have_notes = true;
    }
    return MelodyOk;
}

// The frequency of a note, in whole Hz: the equal-tempered scale from C4 = 261.63 Hz, kept in 1/100 Hz of octave 4 and shifted.
static uint32_t note_hz(char letter, bool sharp, uint32_t octave) {
    static const uint16_t c4_centi[12] = {26163, 27718, 29366, 31113, 32963, 34923, 36999, 39200, 41530, 44000, 46616, 49388};
    static const uint8_t base[7] = {9, 11, 0, 2, 4, 5, 7}; // A B C D E F G: the semitone above C
    uint32_t semitone = base[letter - 'A'] + (sharp ? 1U : 0U);
    uint32_t octave_shift = octave;
    if(semitone > 11U) { // B# is the C of the next octave
        semitone -= 12U;
        octave_shift++;
    }
    uint32_t centi = c4_centi[semitone];
    if(octave_shift >= 4U) {
        centi <<= (octave_shift - 4U); // at most 49388 << 13: inside 32 bits (the assertion above)
    } else {
        centi = (centi + ((1UL << (4U - octave_shift)) / 2U)) >> (4U - octave_shift);
    }
    return (centi + 50U) / 100U;
}

// Writes one step. Only called after the room was checked (add_note), so it cannot fail.
static void put_step(VpMelody* out, FmfBuild* build, uint32_t freq, uint32_t duration, uint32_t volume) {
    build->cycle_ms += duration;
    VpMelodyStep* step = &out->step[out->steps++];
    step->freq_hz = (uint16_t)freq;
    step->freq_end_hz = (uint16_t)freq;
    step->duration_ms = (uint16_t)duration;
    step->end_ms = (uint16_t)build->cycle_ms;
    step->volume_pct = (uint8_t)volume;
}

// One note: the same cut of a token as the firmware (length, letter, "#" or "_", octave, dots; the rest of the token is not read).
static VpMelodyError add_note(const FmfState* state, const char* token, size_t len, VpMelody* out, FmfBuild* build) {
    size_t at = 0U;
    uint32_t values[2] = {0U, 0U}; // the length, the octave
    uint32_t dots = 0U;
    char letter = '\0';
    bool sharp = false;
    for(int pass = 0; pass < 2; pass++) { // the length, then (after the letter and the sign) the octave
        size_t start = at;
        while((at < len) && is_digit(token[at])) at++;
        if((at - start) > FMF_DIGITS_MAX) return MelodyErrRow;
        for(size_t i = start; i < at; i++) values[pass] = (values[pass] * 10U) + (uint32_t)(token[i] - '0');
        if(pass == 0) {
            if((at < len) && is_letter(token[at])) {
                letter = (token[at] >= 'a') ? (char)(token[at] - 'a' + 'A') : token[at];
                at++;
            }
            if((at < len) && ((token[at] == '#') || (token[at] == '_'))) {
                sharp = true;
                at++;
            }
        }
    }
    while((at < len) && (token[at] == '.')) {
        dots++;
        at++;
    }
    const uint32_t length = (values[0] != 0U) ? values[0] : state->duration;
    const uint32_t octave = (values[1] != 0U) ? values[1] : state->octave;
    const bool pause = letter == 'P';
    if((length < 1U) || (length > FMF_NOTE_MAX) || !(pause || ((letter >= 'A') && (letter <= 'G'))) || (octave > FMF_OCTAVE_MAX) || (dots > FMF_DOTS_MAX)) {
        return MelodyErrRow;
    }
    uint32_t centi = 24000000UL / (state->bpm * length); // 1/100 ms; each dot adds half of what there is (as the firmware)
    for(uint32_t i = 0; (i < dots) && (centi <= FMF_CENTI_MAX); i++) centi += centi / 2U;
    if(centi > FMF_CENTI_MAX) return MelodyErrDuration;
    uint32_t duration = ((centi + 500U) / 1000U) * SIREN_FRAME_MS; // one rounding, to the nearest frame
    if(duration < MELODY_STEP_MIN_MS) duration = MELODY_STEP_MIN_MS;
    if(duration > MELODY_STEP_MAX_MS) return MelodyErrDuration;
    uint32_t freq = 0U;
    if(!pause) {
        freq = note_hz(letter, sharp, octave);
        if((freq < MELODY_FREQ_MIN_HZ) || (freq > MELODY_FREQ_MAX_HZ)) return MelodyErrFrequency;
    }
    VpMelodyStep* last = (out->steps > 0U) ? &out->step[out->steps - 1U] : NULL;
    const bool gap = !pause && (last != NULL) && (last->freq_hz == freq) && (last->duration_ms >= (2U * SIREN_FRAME_MS));
    // The room, checked before anything is written: the note does not fit the 10 s or the table: the song is cut before it.
    if(((build->cycle_ms + duration) > MELODY_TOTAL_MAX_MS) || ((out->steps + (gap ? 2U : 1U)) > MELODY_STEPS_MAX)) {
        build->full = true;
        return MelodyOk;
    }
    if(gap) {
        // the same note again: one frame of silence out of the first, so that two notes are heard as two (the cycle does not grow)
        last->duration_ms = (uint16_t)(last->duration_ms - SIREN_FRAME_MS);
        last->end_ms = (uint16_t)(last->end_ms - SIREN_FRAME_MS);
        build->cycle_ms -= SIREN_FRAME_MS;
        put_step(out, build, 0U, SIREN_FRAME_MS, 0U);
    }
    put_step(out, build, freq, duration, pause ? 0U : 100U);
    build->notes++;
    return MelodyOk;
}

static VpMelodyError add_notes(const FmfState* state, VpMelody* out, FmfBuild* build) {
    const char* text = state->notes;
    const size_t len = state->notes_len;
    size_t pos = 0U;
    while((pos < len) && !build->full) {
        const char* end = memchr(&text[pos], ',', len - pos);
        const size_t token_end = (end != NULL) ? (size_t)(end - text) : len;
        size_t start = pos;
        while((start < token_end) && is_blank(text[start])) start++;
        if(start < token_end) { // an empty token (a trailing comma) is read past
            const VpMelodyError error = add_note(state, &text[start], token_end - start, out, build);
            if(error != MelodyOk) return error;
        }
        pos = token_end + 1U;
    }
    return MelodyOk;
}

// True when the line is "Notes: ..." (the only line of a file read in part that is used when it is cut: up to its last whole note).
static bool line_is_notes(const char* line, size_t len) {
    const char* colon = memchr(line, ':', len);
    if(colon == NULL) return false;
    size_t key_len = (size_t)(colon - line);
    while((key_len > 0U) && is_blank(line[key_len - 1U])) key_len--;
    return key_is(line, key_len, "notes");
}

static VpMelodyParse fail(VpMelody* out, VpMelodyError error, uint32_t line) {
    memset(out, 0, sizeof(*out));
    return (VpMelodyParse){.error = error, .line = line, .cut_at = 0U};
}

VpMelodyParse vp_melody_parse_fmf(const char* text, size_t len, bool truncated, VpMelody* out) {
    memset(out, 0, sizeof(*out));
    if((text == NULL) || (len == 0U)) return fail(out, MelodyErrEmpty, 0U);
    if(len > MELODY_FILE_MAX) return fail(out, MelodyErrTooBig, 0U);
    if((len >= 3U) && ((uint8_t)text[0] == 0xEFU) && ((uint8_t)text[1] == 0xBBU) && ((uint8_t)text[2] == 0xBFU)) { // a byte order mark
        text += 3;
        len -= 3U;
    }
    FmfState state = {.repeat = 1U};
    bool part = false; // the Notes line runs to the end of a file that was read in part: its last note may be cut in two
    uint32_t number = 0U;
    size_t pos = 0U;
    while(pos < len) {
        number++;
        const char* line = &text[pos];
        const char* end = memchr(line, '\n', len - pos);
        size_t length = (end != NULL) ? (size_t)(end - line) : (len - pos);
        pos += length + ((end != NULL) ? 1U : 0U);
        if((length > 0U) && (line[length - 1U] == '\r')) length--;
        size_t content = 0U;
        while((content < length) && is_blank(line[content])) content++;
        if((content == length) || (line[content] == '#')) continue; // blank or a comment
        if(truncated && (end == NULL) && !line_is_notes(&line[content], length - content)) continue; // a last line cut in two: its value may be half of itself
        const bool had_notes = state.have_notes;
        const VpMelodyError error = header_line(&state, &line[content], length - content, number);
        if(error != MelodyOk) return fail(out, error, number);
        if(truncated && (end == NULL) && !had_notes && state.have_notes) {
            // drop what follows the last comma: that note may be only half of itself
            const char* comma = NULL;
            for(size_t i = 0; i < state.notes_len; i++) {
                if(state.notes[i] == ',') comma = &state.notes[i];
            }
            state.notes_len = (comma != NULL) ? (size_t)(comma - state.notes) : 0U;
            part = true;
        }
    }
    if(!state.type || !state.version || !state.have_bpm || !state.have_duration || !state.have_octave) return fail(out, MelodyErrHeader, 0U);
    if(!state.have_notes) return fail(out, MelodyErrNoSteps, 0U);
    FmfBuild build = {.cycle_ms = 0U, .notes = 0U, .full = false};
    const VpMelodyError error = add_notes(&state, out, &build);
    if(error != MelodyOk) return fail(out, error, state.notes_line);
    if(out->steps == 0U) return fail(out, MelodyErrNoSteps, state.notes_line);
    const bool cut = build.full || part;
    uint32_t repeat = cut ? 1U : state.repeat; // a song that was cut is played once
    uint32_t total = (repeat * build.cycle_ms) + ((repeat - 1U) * state.pause_ms);
    while((repeat > 1U) && (total > MELODY_TOTAL_MAX_MS)) { // as a .csv: as many whole cycles as fit in the 10 s
        repeat--;
        total = (repeat * build.cycle_ms) + ((repeat - 1U) * state.pause_ms);
    }
    out->cycle_ms = (uint16_t)build.cycle_ms;
    out->pause_ms = (uint16_t)state.pause_ms;
    out->repeat = (uint8_t)repeat;
    out->total_ms = (uint16_t)total;
    return (VpMelodyParse){.error = MelodyOk, .line = 0U, .cut_at = (uint16_t)(cut ? build.notes : 0U)};
}
