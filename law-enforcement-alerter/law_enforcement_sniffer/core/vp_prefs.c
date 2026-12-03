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
#define KEY_SOUND_TYPE  "sound_type"
#define KEY_CUSTOM_FILE "custom_file"

static const char* const siren_tokens[] = {"off", "low", "mid", "high"};
_Static_assert(sizeof(siren_tokens) / sizeof(siren_tokens[0]) == (size_t)SirenLevelCount, "one token per siren level");
static const char* const auto_scan_tokens[] = {"off", "30", "60", "90"};
_Static_assert(sizeof(auto_scan_tokens) / sizeof(auto_scan_tokens[0]) == (size_t)AutoScanCount, "one token per auto scan period");
static const uint32_t auto_scan_minutes[] = {0U, 30U, 60U, 90U};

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
    prefs->custom_sound = false;
    memset(prefs->custom_file, 0, sizeof(prefs->custom_file));
}

uint32_t vp_auto_scan_period_ms(VpAutoScan period) {
    return ((uint32_t)period < (uint32_t)AutoScanCount) ? (auto_scan_minutes[period] * 60U * 1000U) : 0U;
}

static const char* on_off(bool on) {
    return on ? "on" : "off";
}

size_t vp_prefs_format(const VpPrefs* prefs, char* buf, size_t cap) {
    const uint32_t siren = ((uint32_t)prefs->siren_level < (uint32_t)SirenLevelCount) ? (uint32_t)prefs->siren_level : (uint32_t)SIREN_LEVEL_DEFAULT;
    const uint32_t scan = ((uint32_t)prefs->auto_scan < (uint32_t)AutoScanCount) ? (uint32_t)prefs->auto_scan : 0U;
    // the name is written only when it is one the parser accepts back (and terminated within its array)
    const size_t name_len = vp_melody_name_len(prefs->custom_file);
    const bool name_ok = (name_len < sizeof(prefs->custom_file)) && vp_melody_name_ok(prefs->custom_file, name_len);
    const int total = snprintf(
        buf,
        cap,
        PREFS_MAGIC_LINE "\n" KEY_LANGUAGE "=%s\n" KEY_CSV_LOG "=%s\n" KEY_DEBUG_TRACE "=%s\n" KEY_GPS "=%s\n" KEY_MODE "=%s\n" KEY_THRESHOLD
                         "=%s\n" KEY_SENSITIVITY "=%d\n" KEY_MANUAL_DBM "=%d\n" KEY_MUTE "=%s\n" KEY_STEALTH "=%s\n" KEY_SIREN "=%s\n" KEY_AUTO_SCAN
                         "=%s\n" KEY_SOUND_TYPE "=%s\n%s%s%s",
        vp_language_token(prefs->language),
        on_off(prefs->csv_log),
        on_off(prefs->debug_trace),
        on_off(prefs->gps),
        vp_mode_token(prefs->mode),
        (prefs->threshold_mode == ThresholdManual) ? "manual" : "auto",
        (int)prefs->sensitivity,
        (int)prefs->manual_dbm,
        on_off(prefs->muted),
        on_off(prefs->stealth),
        siren_tokens[siren],
        auto_scan_tokens[scan],
        prefs->custom_sound ? "custom" : "builtin",
        name_ok ? KEY_CUSTOM_FILE "=" : "",
        name_ok ? prefs->custom_file : "",
        name_ok ? "\n" : "");
    return (total < 0 || (size_t)total >= cap) ? 0U : (size_t)total;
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

static bool equals(const char* text, size_t length, const char* word) {
    return (strlen(word) == length) && (memcmp(text, word, length) == 0);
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
    if(equals(key, key_length, KEY_LANGUAGE)) {
        VpLanguage language;
        if(!vp_language_from_token(value, value_length, &language)) return false;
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
        return vp_mode_from_token(value, value_length, &prefs->mode);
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
    if(equals(key, key_length, KEY_SOUND_TYPE)) {
        if(equals(value, value_length, "builtin")) prefs->custom_sound = false;
        else if(equals(value, value_length, "custom")) prefs->custom_sound = true;
        else return false;
        return true;
    }
    if(equals(key, key_length, KEY_CUSTOM_FILE)) {
        if(!vp_melody_name_ok(value, value_length)) return false; // no path, no "..", no other extension: the line is skipped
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
    while(pos < len) {
        const char* line = &buf[pos];
        const char* end = memchr(line, '\n', len - pos);
        size_t length = (end != NULL) ? (size_t)(end - line) : (len - pos);
        pos += length + ((end != NULL) ? 1U : 0U);
        trim(&line, &length);
        if((length == 0U) || (line[0] == '#')) continue;
        if(!result.header_ok) {
            if(!equals(line, length, PREFS_MAGIC_LINE)) return result; // not this file: the defaults stay
            result.header_ok = true;
            continue;
        }
        if(parse_line(line, length, prefs)) {
            result.accepted++;
        } else {
            result.skipped++;
        }
    }
    return result;
}

AppMode vp_prefs_start_mode(const VpPrefs* prefs) {
    return ((uint32_t)prefs->mode < (uint32_t)ModeCount) ? prefs->mode : MODE_AT_START;
}
