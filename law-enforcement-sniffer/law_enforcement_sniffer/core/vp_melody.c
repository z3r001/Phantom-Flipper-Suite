#include "core/vp_melody.h"

#include <string.h>

#define DIRECTIVE_REPEAT "repeat_count"
#define DIRECTIVE_PAUSE  "pause_between_cycles_ms"
#define FIELD_DIGITS_MAX 5U // the largest field is 5000: five digits already say "too large" without any overflow

typedef struct {
    bool header;
    bool have_repeat;
    bool have_pause;
    uint32_t repeat;
    uint32_t pause_ms;
    uint32_t cycle_ms;
} ParseState;

static bool equals(const char* text, size_t len, const char* word) {
    return (strlen(word) == len) && (memcmp(text, word, len) == 0);
}

static bool is_digit(char c) {
    return (c >= '0') && (c <= '9');
}

// Plain decimal digits, 1 .. FIELD_DIGITS_MAX of them (so the value stays far below UINT32_MAX: no overflow is possible).
static bool parse_number(const char* text, size_t len, uint32_t* out) {
    if((len == 0U) || (len > FIELD_DIGITS_MAX)) return false;
    uint32_t value = 0U;
    for(size_t i = 0; i < len; i++) {
        if(!is_digit(text[i])) return false;
        value = (value * 10U) + (uint32_t)(text[i] - '0');
    }
    *out = value;
    return true;
}

// "# key=value" with key = [a-z_]+ right after "#" and optional blanks: a directive. Anything else after "#" is a comment.
static bool directive_split(const char* line, size_t len, const char** key, size_t* key_len, const char** value, size_t* value_len) {
    size_t i = 1U; // after '#'
    while((i < len) && (line[i] == ' ')) i++;
    const size_t start = i;
    while((i < len) && (((line[i] >= 'a') && (line[i] <= 'z')) || (line[i] == '_'))) i++;
    if((i == start) || (i >= len) || (line[i] != '=')) return false;
    *key = &line[start];
    *key_len = i - start;
    *value = &line[i + 1U];
    *value_len = len - i - 1U;
    return true;
}

// 2.2: a time to the nearest whole frame of the sound timer (55 -> 60 ms, 54 -> 50 ms; below half a frame: 0). What plays is what is kept.
static uint32_t frames_rounded(uint32_t ms) {
    return ((ms + (SIREN_FRAME_MS / 2U)) / SIREN_FRAME_MS) * SIREN_FRAME_MS;
}

static VpMelodyError parse_directive(ParseState* state, const char* line, size_t len) {
    const char* key = NULL;
    const char* value = NULL;
    size_t key_len = 0U;
    size_t value_len = 0U;
    if(!directive_split(line, len, &key, &key_len, &value, &value_len)) return MelodyOk; // a plain comment
    // 2.2: only the two directives are directives; any other "# word=..." is a comment of the author ("# category=siren"), read past
    const bool repeat = equals(key, key_len, DIRECTIVE_REPEAT);
    if(!repeat && !equals(key, key_len, DIRECTIVE_PAUSE)) return MelodyOk;
    if(state->header) return MelodyErrDirective; // the directives belong before the header
    uint32_t number = 0U;
    if(repeat) {
        if(state->have_repeat) return MelodyErrDuplicate;
        if(!parse_number(value, value_len, &number) || (number < 1U) || (number > MELODY_REPEAT_MAX)) return MelodyErrDirective;
        state->repeat = number;
        state->have_repeat = true;
        return MelodyOk;
    }
    if(state->have_pause) return MelodyErrDuplicate;
    if(!parse_number(value, value_len, &number) || (number > (MELODY_PAUSE_MAX_MS + (SIREN_FRAME_MS / 2U) - 1U))) return MelodyErrDirective;
    state->pause_ms = frames_rounded(number); // 2.2: to the nearest whole frame (225 -> 230)
    state->have_pause = true;
    return MelodyOk;
}

static VpMelodyError parse_row(ParseState* state, const char* line, size_t len, VpMelody* out) {
    uint32_t field[4];
    size_t count = 0U;
    size_t start = 0U;
    for(size_t i = 0; i <= len; i++) {
        if((i < len) && (line[i] != ',')) continue;
        if((count >= 4U) || !parse_number(&line[start], i - start, &field[count])) return MelodyErrRow;
        count++;
        start = i + 1U;
    }
    if(count != 4U) return MelodyErrRow;
    const uint32_t freq = field[0];
    const uint32_t freq_end = field[1];
    const uint32_t duration = frames_rounded(field[2]); // 2.2: 55 ms plays 60 ms (whole frames), never refused for it
    const uint32_t volume = field[3];
    const bool pause = (freq == 0U) || (freq_end == 0U);
    if(pause && ((freq != 0U) || (freq_end != 0U))) return MelodyErrFrequency;
    if(!pause && ((freq < MELODY_FREQ_MIN_HZ) || (freq > MELODY_FREQ_MAX_HZ) || (freq_end < MELODY_FREQ_MIN_HZ) || (freq_end > MELODY_FREQ_MAX_HZ))) {
        return MelodyErrFrequency;
    }
    if((field[2] > (MELODY_STEP_MAX_MS + (SIREN_FRAME_MS / 2U) - 1U)) || (duration < MELODY_STEP_MIN_MS) || (duration > MELODY_STEP_MAX_MS)) return MelodyErrDuration;
    if(volume > MELODY_VOLUME_MAX) return MelodyErrVolume;
    if(out->steps >= MELODY_STEPS_MAX) return MelodyErrSteps;
    state->cycle_ms += duration; // at most MELODY_STEPS_MAX x 5000: no overflow in 32 bits
    if(state->cycle_ms > MELODY_TOTAL_MAX_MS) return MelodyErrTooLong;
    VpMelodyStep* step = &out->step[out->steps++];
    step->freq_hz = (uint16_t)freq;
    step->freq_end_hz = (uint16_t)freq_end;
    step->duration_ms = (uint16_t)duration;
    step->end_ms = (uint16_t)state->cycle_ms;
    step->volume_pct = (uint8_t)volume;
    return MelodyOk;
}

static VpMelodyError parse_line(ParseState* state, const char* line, size_t len, VpMelody* out) {
    for(size_t i = 0; i < len; i++) {
        if((line[i] < 0x20) || (line[i] > 0x7E)) return MelodyErrNotAscii;
    }
    size_t content = 0U;
    while((content < len) && (line[content] == ' ')) content++;
    if(content == len) return MelodyOk; // blank
    if(line[content] == '#') return parse_directive(state, &line[content], len - content);
    if(equals(line, len, MELODY_HEADER)) {
        if(state->header) return MelodyErrDuplicate;
        state->header = true;
        return MelodyOk;
    }
    if(!state->header) return MelodyErrHeader;
    return parse_row(state, line, len, out);
}

static VpMelodyParse parse_fail(VpMelody* out, VpMelodyError error, uint32_t line) {
    out->steps = 0U;
    out->cycle_ms = 0U;
    out->total_ms = 0U;
    return (VpMelodyParse){.error = error, .line = line};
}

VpMelodyParse vp_melody_parse(const char* text, size_t len, VpMelody* out) {
    memset(out, 0, sizeof(*out));
    if((text == NULL) || (len == 0U)) return parse_fail(out, MelodyErrEmpty, 0U);
    if(len > MELODY_FILE_MAX) return parse_fail(out, MelodyErrTooBig, 0U);
    ParseState state = {.repeat = 1U};
    uint32_t number = 0U;
    size_t pos = 0U;
    while(pos < len) {
        number++;
        const char* line = &text[pos];
        const char* end = memchr(line, '\n', len - pos);
        size_t length = (end != NULL) ? (size_t)(end - line) : (len - pos);
        pos += length + ((end != NULL) ? 1U : 0U);
        if((length > 0U) && (line[length - 1U] == '\r')) length--; // CRLF; any other CR is refused as not printable
        const VpMelodyError error = parse_line(&state, line, length, out);
        if(error != MelodyOk) return parse_fail(out, error, number);
    }
    if(!state.header) return parse_fail(out, MelodyErrHeader, 0U);
    if(out->steps == 0U) return parse_fail(out, MelodyErrNoSteps, 0U);
    // repeat <= 10, cycle <= 10000, pause <= 5000: the sum stays below 150000, far inside 32 bits. 2.2: a melody whose repeats pass
    // MELODY_TOTAL_MAX_MS plays as many whole cycles as fit (one cycle at least: a single cycle longer than that was refused above)
    uint32_t total = (state.repeat * state.cycle_ms) + ((state.repeat - 1U) * state.pause_ms);
    while((state.repeat > 1U) && (total > MELODY_TOTAL_MAX_MS)) {
        state.repeat--;
        total = (state.repeat * state.cycle_ms) + ((state.repeat - 1U) * state.pause_ms);
    }
    out->cycle_ms = (uint16_t)state.cycle_ms;
    out->pause_ms = (uint16_t)state.pause_ms;
    out->repeat = (uint8_t)state.repeat;
    out->total_ms = (uint16_t)total;
    return (VpMelodyParse){.error = MelodyOk, .line = 0U};
}

const char* vp_melody_error_name(VpMelodyError error) {
    static const char* const names[MelodyErrCount] = {
        [MelodyOk] = "ok",
        [MelodyErrEmpty] = "empty file",
        [MelodyErrTooBig] = "file too large",
        [MelodyErrNotAscii] = "not ASCII",
        [MelodyErrDirective] = "bad directive",
        [MelodyErrDuplicate] = "given twice",
        [MelodyErrHeader] = "bad or missing header",
        [MelodyErrRow] = "bad row",
        [MelodyErrFrequency] = "frequency out of range",
        [MelodyErrDuration] = "bad duration",
        [MelodyErrVolume] = "volume above 100",
        [MelodyErrSteps] = "too many steps",
        [MelodyErrNoSteps] = "no step",
        [MelodyErrTooLong] = "sound too long",
    };
    return ((uint32_t)error < (uint32_t)MelodyErrCount) ? names[error] : "?";
}

static char lower(char c) {
    return ((c >= 'A') && (c <= 'Z')) ? (char)(c - 'A' + 'a') : c;
}

// The characters of a name (2.2: an inner space too: "sound of da police.csv"); "#" never, so a comment after a value cuts nothing.
static bool name_char_ok(char c) {
    return is_digit(c) || ((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z')) || (c == '_') || (c == '-') || (c == '.') || (c == ' ');
}

// A name of the folder of `min` .. MELODY_NAME_CHARS - 1 characters: the set above, not starting with "." or a space, not ending in a
// space, no "..".
static bool component_ok(const char* name, size_t len, size_t min) {
    if((name == NULL) || (len < min) || (len >= MELODY_NAME_CHARS) || (name[0] == '.') || (name[0] == ' ') || (name[len - 1U] == ' ')) return false;
    for(size_t i = 0; i < len; i++) {
        if(!name_char_ok(name[i])) return false;
        if((name[i] == '.') && ((i + 1U) < len) && (name[i + 1U] == '.')) return false;
    }
    return true;
}

static bool name_ends_in(const char* name, size_t len, const char* ext) {
    return (len >= 5U) && (name[len - 4U] == '.') && (lower(name[len - 3U]) == ext[0]) && (lower(name[len - 2U]) == ext[1]) && (lower(name[len - 1U]) == ext[2]);
}

bool vp_melody_name_ok(const char* name, size_t len) {
    if(!component_ok(name, len, 5U)) return false;
    return name_ends_in(name, len, "csv") || name_ends_in(name, len, "fmf");
}

bool vp_melody_name_is_fmf(const char* name, size_t len) {
    return (name != NULL) && name_ends_in(name, len, "fmf");
}

bool vp_melody_dir_ok(const char* name, size_t len) {
    return component_ok(name, len, 1U);
}

bool vp_melody_path_ok(const char* path, size_t len) {
    if((path == NULL) || (len == 0U) || (len >= MELODY_PATH_CHARS)) return false;
    size_t start = 0U;
    uint32_t dirs = 0U;
    for(size_t i = 0; i < len; i++) {
        if(path[i] != '/') continue;
        if((++dirs > MELODY_DEPTH_MAX) || !vp_melody_dir_ok(&path[start], i - start)) return false;
        start = i + 1U;
    }
    return vp_melody_name_ok(&path[start], len - start);
}

size_t vp_melody_path_dir_len(const char* path, size_t len) {
    size_t dir = 0U;
    for(size_t i = 0; i < len; i++) {
        if(path[i] == '/') dir = i;
    }
    return dir;
}

uint32_t vp_melody_dir_depth(const char* dir) {
    if(dir[0] == '\0') return 0U;
    uint32_t depth = 1U;
    for(const char* c = dir; *c != '\0'; c++) {
        if(*c == '/') depth++;
    }
    return depth;
}

bool vp_melody_join(const char* dir, const char* name, char* out, size_t cap) {
    const size_t dir_len = strlen(dir);
    const size_t name_len = strlen(name);
    const size_t total = dir_len + ((dir_len > 0U) ? 1U : 0U) + name_len;
    if((cap == 0U) || (total >= cap)) {
        if(cap > 0U) out[0] = '\0';
        return false;
    }
    memmove(out, dir, dir_len);
    size_t at = dir_len;
    if(dir_len > 0U) out[at++] = '/';
    memmove(&out[at], name, name_len);
    out[total] = '\0';
    return true;
}

size_t vp_melody_name_len(const char* name) {
    size_t len = 0U;
    while((len < MELODY_NAME_CHARS) && (name[len] != '\0')) len++;
    return len;
}

size_t vp_melody_path_len(const char* path) {
    size_t len = 0U;
    while((len < MELODY_PATH_CHARS) && (path[len] != '\0')) len++;
    return len;
}

static void frame_silent(SirenFrame* out) {
    out->sound = false;
    out->freq_hz = 0U;
    out->volume_permille = 0U;
}

// The step that sounds `local` ms into the cycle (local < cycle_ms): the first whose end lies after it, found by halves.
static const VpMelodyStep* step_at(const VpMelody* melody, uint32_t local) {
    uint32_t low = 0U;
    uint32_t high = (uint32_t)melody->steps - 1U;
    while(low < high) {
        const uint32_t mid = (low + high) / 2U;
        if(melody->step[mid].end_ms > local) {
            high = mid;
        } else {
            low = mid + 1U;
        }
    }
    return &melody->step[low];
}

bool vp_melody_frame(const VpMelody* melody, uint32_t t_ms, SirenLevel level, bool preview, SirenFrame* out) {
    frame_silent(out);
    if((melody == NULL) || (melody->steps == 0U) || (melody->steps > MELODY_STEPS_MAX) || (melody->cycle_ms == 0U)) return false;
    const uint32_t end = preview ? melody->cycle_ms : melody->total_ms;
    if(t_ms >= end) return false;
    const uint32_t period = (uint32_t)melody->cycle_ms + melody->pause_ms;
    const uint32_t local = t_ms % period;
    if(local >= melody->cycle_ms) return true; // the pause between two cycles
    const VpMelodyStep* step = step_at(melody, local);
    if(step->freq_hz == 0U) return true; // a pause step
    const uint32_t volume = ((uint32_t)step->volume_pct * vp_siren_level_permille(level)) / 100U;
    if(volume == 0U) return true;
    const uint32_t within = local - ((uint32_t)step->end_ms - step->duration_ms);
    const uint32_t held = within - (within % SIREN_STEP_MS); // a new frequency every SIREN_STEP_MS, as the built-in glide
    // |end - start| <= 4900 and held < duration <= 5000: the product stays below 2^25, the result between the two frequencies
    const int32_t delta = (int32_t)step->freq_end_hz - (int32_t)step->freq_hz;
    const int32_t freq = (int32_t)step->freq_hz + ((delta * (int32_t)held) / (int32_t)step->duration_ms);
    out->sound = true;
    out->freq_hz = (uint32_t)freq;
    out->volume_permille = volume;
    return true;
}
