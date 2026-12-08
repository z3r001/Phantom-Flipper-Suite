#include "core/vp_prefs.h"

#include <stdio.h>
#include <string.h>

#include "core/vp_config.h"

#define KEY_LANGUAGE    "language"
#define KEY_CSV_LOG     "csv_log"
#define KEY_DEBUG_TRACE "debug_trace"
#define KEY_GPS         "gps"
#define KEY_MODE        "mode"
#define KEY_SAVED_MODE  "saved_mode" // 2.0's name of KEY_MODE
#define KEY_THRESHOLD   "threshold"
#define KEY_SENSITIVITY "sensitivity"
#define KEY_MANUAL_DBM  "manual_dbm"
#define KEY_MUTE        "mute"
#define KEY_STEALTH     "stealth"
#define KEY_SIREN       "siren"
#define KEY_AUTO_SCAN   "auto_scan"
#define KEY_AUTO_CAL    "auto_calibration" // 2.2
#define KEY_SOUND_TYPE  "sound_type"
#define KEY_CUSTOM_FILE "custom_file"

static const char* const siren_tokens[] = {"off", "low", "mid", "high"};
_Static_assert(sizeof(siren_tokens) / sizeof(siren_tokens[0]) == (size_t)SirenLevelCount, "one token per siren level");
static const char* const auto_scan_tokens[] = {"off", "30", "60", "90"};
_Static_assert(sizeof(auto_scan_tokens) / sizeof(auto_scan_tokens[0]) == (size_t)AutoScanCount, "one token per auto scan period");
static const uint32_t auto_scan_minutes[] = {0U, 30U, 60U, 90U};
static const char* const auto_cal_tokens[] = {"off", "5", "20", "40", "60", "120", "180"};
_Static_assert(sizeof(auto_cal_tokens) / sizeof(auto_cal_tokens[0]) == (size_t)AutoCalCount, "one token per auto calibration period");
static const uint16_t auto_cal_minutes[] = {0U, 5U, 20U, 40U, 60U, 120U, 180U};

void vp_prefs_default(VpPrefs* prefs) {
    prefs->language = VP_LANGUAGE_DEFAULT;
    prefs->csv_log = true;
    prefs->debug_trace = false;
    prefs->gps = false;
    prefs->mode = MODE_AT_START;
    prefs->threshold_mode = ThresholdAuto;
    prefs->sensitivity = SENSITIVITY_DEFAULT;
    prefs->manual_dbm = MANUAL_THRESHOLD_DEFAULT;
    prefs->muted = false;
    prefs->stealth = false;
    prefs->siren_level = SIREN_LEVEL_DEFAULT;
    prefs->auto_scan = AutoScanOff;
    prefs->auto_calibration = AutoCalOff;
    prefs->custom_sound = false;
    memset(prefs->custom_file, 0, sizeof(prefs->custom_file));
}

uint32_t vp_auto_scan_period_ms(VpAutoScan period) {
    return ((uint32_t)period < (uint32_t)AutoScanCount) ? (auto_scan_minutes[period] * 60U * 1000U) : 0U;
}

uint32_t vp_auto_cal_period_ms(VpAutoCal period) {
    return ((uint32_t)period < (uint32_t)AutoCalCount) ? ((uint32_t)auto_cal_minutes[period] * 60U * 1000U) : 0U;
}

_Static_assert((SENSITIVITY_MIN == 0) && (SENSITIVITY_MAX == 17) && (MANUAL_THRESHOLD_MIN == -90) && (MANUAL_THRESHOLD_MAX == -60), "the comments of settings.cfg name these ranges");

static const char* on_off(bool on) {
    return on ? "on" : "off";
}

// 2.2: the image is built piece by piece; a piece that does not fit marks the whole image as too large (0 is returned).
typedef struct {
    char* buf;
    size_t cap;
    size_t at;
    bool ok;
} PrefsWriter;

static void put(PrefsWriter* w, const char* text) {
    const size_t length = strlen(text);
    if(!w->ok || ((w->at + length) >= w->cap)) {
        w->ok = false;
        return;
    }
    memcpy(&w->buf[w->at], text, length);
    w->at += length;
}

// One key: its comment (the valid values), then "key=value".
static void put_key(PrefsWriter* w, const char* comment, const char* key, const char* value) {
    put(w, "\n# ");
    put(w, comment);
    put(w, "\n");
    put(w, key);
    put(w, "=");
    put(w, value);
    put(w, "\n");
}

static const char* number(int32_t value, char* scratch, size_t cap) {
    snprintf(scratch, cap, "%ld", (long)value);
    return scratch;
}

size_t vp_prefs_format(const VpPrefs* prefs, char* buf, size_t cap) {
    PrefsWriter w = {.buf = buf, .cap = cap, .at = 0U, .ok = (buf != NULL) && (cap > 0U)};
    const uint32_t siren = ((uint32_t)prefs->siren_level < (uint32_t)SirenLevelCount) ? (uint32_t)prefs->siren_level : (uint32_t)SIREN_LEVEL_DEFAULT;
    const uint32_t scan = ((uint32_t)prefs->auto_scan < (uint32_t)AutoScanCount) ? (uint32_t)prefs->auto_scan : 0U;
    const uint32_t cal = ((uint32_t)prefs->auto_calibration < (uint32_t)AutoCalCount) ? (uint32_t)prefs->auto_calibration : 0U;
    // the path is written only when it is one the parser accepts back (and terminated within its array)
    const size_t path_len = vp_melody_path_len(prefs->custom_file);
    const bool path_ok = (path_len < sizeof(prefs->custom_file)) && vp_melody_path_ok(prefs->custom_file, path_len);
    char scratch[12];
    put(&w, PREFS_MAGIC_LINE "\n# Law Enforcement Sniffer settings. Edit with the app closed: one key=value per line, \"#\" starts a comment,\n"
            "# any order. A line that is not understood is skipped; a missing key keeps its default.\n");
    put(&w, "\n# language: ");
    for(uint32_t i = 0; i < (uint32_t)VpLanguageCount; i++) {
        put(&w, (i == 0U) ? "" : ", ");
        put(&w, vp_language_token(vp_language_at(i)));
    }
    put(&w, "\n" KEY_LANGUAGE "=");
    put(&w, vp_language_token(prefs->language));
    put(&w, "\n");
    put_key(&w, "csv_log: on | off (a report in reports/ for every session with an alert)", KEY_CSV_LOG, on_off(prefs->csv_log));
    put_key(&w, "debug_trace: on | off (trace.txt, for a bug report)", KEY_DEBUG_TRACE, on_off(prefs->debug_trace));
    put_key(&w, "gps: on | off (a GPS module on the USART of the GPIO header)", KEY_GPS, on_off(prefs->gps));
    put_key(&w, "mode: hybrid | tetra | pmr", KEY_MODE, vp_mode_token(prefs->mode));
    put_key(&w, "threshold: auto | manual", KEY_THRESHOLD, (prefs->threshold_mode == ThresholdManual) ? "manual" : "auto");
    put_key(&w, "sensitivity: 0 .. 17 (the higher, the weaker a signal that alerts)", KEY_SENSITIVITY,
            number((int32_t)prefs->sensitivity, scratch, sizeof(scratch)));
    put_key(&w, "manual_dbm: -90 .. -60 (the threshold in dBm while threshold=manual)", KEY_MANUAL_DBM,
            number((int32_t)prefs->manual_dbm, scratch, sizeof(scratch)));
    put_key(&w, "mute: on | off (no sound, no vibration on an alert)", KEY_MUTE, on_off(prefs->muted));
    put_key(&w, "stealth: on | off (no LED, no vibration, no sound, backlight off)", KEY_STEALTH, on_off(prefs->stealth));
    put_key(&w, "siren: off | low | mid | high", KEY_SIREN, siren_tokens[siren]);
    put_key(&w, "auto_scan: off | 30 | 60 | 90 (minutes between two automatic full calibrations)", KEY_AUTO_SCAN, auto_scan_tokens[scan]);
    put_key(&w, "auto_calibration: off | 5 | 20 | 40 | 60 | 120 | 180 (minutes between two automatic quick calibrations)", KEY_AUTO_CAL,
            auto_cal_tokens[cal]);
    put_key(&w, "sound_type: builtin | custom (custom: the melody of custom_file)", KEY_SOUND_TYPE, prefs->custom_sound ? "custom" : "builtin");
    put_key(&w, "custom_file: a .csv in sounds/, its path relative to sounds/ (\"sirens/ro/yelp.csv\"); empty: the first file", KEY_CUSTOM_FILE,
            path_ok ? prefs->custom_file : "");
    if(!w.ok) {
        if(cap > 0U) buf[0] = '\0';
        return 0U;
    }
    buf[w.at] = '\0'; // put() always leaves room for it
    return w.at;
}

static bool is_blank(char c) {
    return (c == ' ') || (c == '\t') || (c == '\r');
}

// One line without its "\n": blanks trimmed at both ends.
static void trim(const char** text, size_t* length) {
    while((*length > 0U) && is_blank((*text)[0])) {
        (*text)++;
        (*length)--;
    }
    while((*length > 0U) && is_blank((*text)[*length - 1U])) (*length)--;
}

static char lower_ascii(char c) {
    return ((c >= 'A') && (c <= 'Z')) ? (char)(c - 'A' + 'a') : c;
}

// 2.2: keys and words in any case ("ON", "Auto"): a file edited by hand is taken as it was meant.
static bool equals(const char* text, size_t length, const char* word) {
    if(strlen(word) != length) return false;
    for(size_t i = 0; i < length; i++) {
        if(lower_ascii(text[i]) != word[i]) return false;
    }
    return true;
}

// 2.2: a word of a table that is matched by its own parser (the language, the mode) in lower case: false when it is too long to be one.
static bool lower_copy(const char* value, size_t length, char* out, size_t cap) {
    if(length >= cap) return false;
    for(size_t i = 0; i < length; i++) out[i] = lower_ascii(value[i]);
    out[length] = '\0';
    return true;
}

// The keys of 1.1 .. 2.0 that no longer mean anything (the Custom band, the siren tone and its .wav file, Remember Mode, 2.1: all removed): an old
// settings.cfg that holds them loads without a complaint, they are read and dropped, and the next save does not write them.
static bool is_retired_key(const char* key, size_t key_length) {
    static const char* const retired[] = {"remember_mode", "siren_tone", "sound_mode", "wav_duration", "wav_path", "custom", "custom_source", "custom_start", "custom_end"};
    for(size_t i = 0; i < (sizeof(retired) / sizeof(retired[0])); i++) {
        if(equals(key, key_length, retired[i])) return true;
    }
    return false;
}

// An on/off switch. True when the value is one of the two words.
static bool parse_switch(const char* value, size_t value_length, bool* out) {
    if(equals(value, value_length, "on")) {
        *out = true;
        return true;
    }
    if(equals(value, value_length, "off")) {
        *out = false;
        return true;
    }
    return false;
}

// A decimal integer with an optional "-": true when the whole value is one and it lies in [min, max].
static bool parse_int(const char* value, size_t value_length, int32_t min, int32_t max, int32_t* out) {
    size_t i = 0;
    bool negative = false;
    if((value_length > 0U) && (value[0] == '-')) {
        negative = true;
        i = 1U;
    }
    if((i >= value_length) || ((value_length - i) > 4U)) return false;
    int32_t number = 0;
    for(; i < value_length; i++) {
        if((value[i] < '0') || (value[i] > '9')) return false;
        number = (number * 10) + (value[i] - '0');
    }
    if(negative) number = -number;
    if((number < min) || (number > max)) return false;
    *out = number;
    return true;
}

// The position of the word among the tokens (the order of the tokens is the order of the enum).
static bool parse_token(const char* value, size_t value_length, const char* const* tokens, size_t count, uint32_t* out) {
    for(size_t i = 0; i < count; i++) {
        if(equals(value, value_length, tokens[i])) {
            *out = (uint32_t)i;
            return true;
        }
    }
    return false;
}

// One "key=value" line. True when it set a preference.
static bool parse_line(const char* line, size_t length, VpPrefs* prefs) {
    const char* eq = memchr(line, '=', length);
    if(eq == NULL) return false;
    const char* key = line;
    size_t key_length = (size_t)(eq - line);
    const char* value = eq + 1;
    size_t value_length = length - key_length - 1U;
    trim(&key, &key_length);
    trim(&value, &value_length);
    char word[12];
    const bool short_word = lower_copy(value, value_length, word, sizeof(word));
    if(equals(key, key_length, KEY_LANGUAGE)) {
        VpLanguage language;
        if(!short_word || !vp_language_from_token(word, value_length, &language)) return false;
        prefs->language = language;
        return true;
    }
    if(equals(key, key_length, KEY_CSV_LOG)) return parse_switch(value, value_length, &prefs->csv_log);
    if(equals(key, key_length, KEY_DEBUG_TRACE)) return parse_switch(value, value_length, &prefs->debug_trace);
    if(equals(key, key_length, KEY_GPS)) return parse_switch(value, value_length, &prefs->gps);
    if(equals(key, key_length, KEY_MODE) || equals(key, key_length, KEY_SAVED_MODE)) {
        if(equals(value, value_length, "custom")) { // the Custom mode of 1.2 .. 2.0 is gone: the radar starts in Hybrid
            prefs->mode = MODE_AT_START;
            return true;
        }
        return short_word && vp_mode_from_token(word, value_length, &prefs->mode);
    }
    if(equals(key, key_length, KEY_THRESHOLD)) {
        if(equals(value, value_length, "auto")) prefs->threshold_mode = ThresholdAuto;
        else if(equals(value, value_length, "manual")) prefs->threshold_mode = ThresholdManual;
        else return false;
        return true;
    }
    int32_t number = 0;
    uint32_t position = 0;
    if(equals(key, key_length, KEY_SENSITIVITY)) {
        if(!parse_int(value, value_length, SENSITIVITY_MIN, SENSITIVITY_MAX, &number)) return false;
        prefs->sensitivity = (uint8_t)number;
        return true;
    }
    if(equals(key, key_length, KEY_MANUAL_DBM)) {
        if(!parse_int(value, value_length, MANUAL_THRESHOLD_MIN, MANUAL_THRESHOLD_MAX, &number)) return false;
        prefs->manual_dbm = (int8_t)number;
        return true;
    }
    if(equals(key, key_length, KEY_MUTE)) return parse_switch(value, value_length, &prefs->muted);
    if(equals(key, key_length, KEY_STEALTH)) return parse_switch(value, value_length, &prefs->stealth);
    if(equals(key, key_length, KEY_SIREN)) {
        if(!parse_token(value, value_length, siren_tokens, (size_t)SirenLevelCount, &position)) return false;
        prefs->siren_level = (SirenLevel)position;
        return true;
    }
    if(equals(key, key_length, KEY_AUTO_SCAN)) {
        if(!parse_token(value, value_length, auto_scan_tokens, (size_t)AutoScanCount, &position)) return false;
        prefs->auto_scan = (VpAutoScan)position;
        return true;
    }
    if(equals(key, key_length, KEY_AUTO_CAL)) {
        if(!parse_token(value, value_length, auto_cal_tokens, (size_t)AutoCalCount, &position)) return false;
        prefs->auto_calibration = (VpAutoCal)position;
        return true;
    }
    if(equals(key, key_length, KEY_SOUND_TYPE)) {
        if(equals(value, value_length, "builtin")) prefs->custom_sound = false;
        else if(equals(value, value_length, "custom")) prefs->custom_sound = true;
        else return false;
        return true;
    }
    if(equals(key, key_length, KEY_CUSTOM_FILE)) {
        if(value_length == 0U) { // 2.2: "custom_file=" : no file chosen (the first one of sounds/)
            memset(prefs->custom_file, 0, sizeof(prefs->custom_file));
            return true;
        }
        if(!vp_melody_path_ok(value, value_length)) return false; // no absolute path, no "..", no other extension: the line is skipped
        memcpy(prefs->custom_file, value, value_length);
        prefs->custom_file[value_length] = '\0';
        return true;
    }
    return is_retired_key(key, key_length);
}

VpPrefsParse vp_prefs_parse(const char* buf, size_t len, VpPrefs* prefs) {
    VpPrefsParse result = {.header_ok = false, .accepted = 0U, .skipped = 0U};
    vp_prefs_default(prefs);
    if(buf == NULL) return result;

    size_t pos = 0;
    if((len >= 3U) && ((uint8_t)buf[0] == 0xEFU) && ((uint8_t)buf[1] == 0xBBU) && ((uint8_t)buf[2] == 0xBFU)) pos = 3U; // 2.2: a UTF-8 BOM
    bool magic = false;
    while(pos < len) {
        const char* line = &buf[pos];
        const char* end = memchr(line, '\n', len - pos);
        size_t length = (end != NULL) ? (size_t)(end - line) : (len - pos);
        pos += length + ((end != NULL) ? 1U : 0U);
        const char* hash = memchr(line, '#', length); // 2.2: a comment after a value (no valid value holds a "#")
        if(hash != NULL) length = (size_t)(hash - line);
        trim(&line, &length);
        if(length == 0U) continue;
        if(equals(line, length, "vps1")) { // the magic line (2.2: wherever it is, in any case)
            magic = true;
            continue;
        }
        if(parse_line(line, length, prefs)) {
            result.accepted++;
        } else {
            result.skipped++;
        }
    }
    result.header_ok = magic || (result.accepted > 0U);
    if(!result.header_ok) vp_prefs_default(prefs); // nothing of it was a setting: the defaults, untouched
    return result;
}

AppMode vp_prefs_start_mode(const VpPrefs* prefs) {
    return ((uint32_t)prefs->mode < (uint32_t)ModeCount) ? prefs->mode : MODE_AT_START;
}
