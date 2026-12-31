#include "core/vp_prefs.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "core/vp_config.h"

#define KEY_LANGUAGE    "language"
#define KEY_CUSTOM_FILE "custom_file"

static const uint32_t auto_scan_minutes[] = {0U, 30U, 60U, 90U};
static const uint16_t auto_cal_minutes[] = {0U, 5U, 20U, 40U, 60U, 120U, 180U};

// Every setting but the language and the path of the melody is a word of a list (in the order of the values of its field) or a whole
// number. One row says all there is to know about it: how the file names it, which values it takes, where it lives.
typedef struct {
    const char* key;
    const char* comment; // the valid values, written above the key
    const char* const* words; // NULL: a number
    int8_t min, max; // the values it may have
    uint8_t offset, size; // its field in VpPrefs
} PrefRow;

#define FIELD(name)  .offset = (uint8_t)offsetof(VpPrefs, name), .size = (uint8_t)sizeof(((VpPrefs*)NULL)->name)
#define WORDS(list)  .words = (list), .min = 0, .max = (int8_t)((sizeof(list) / sizeof((list)[0])) - 1U)
#define RANGE(a, b)  .words = NULL, .min = (a), .max = (b)

static const char* const switch_words[] = {"off", "on"};
static const char* const mode_words[] = {"hybrid", "tetra", "pmr"};
_Static_assert((sizeof(mode_words) / sizeof(mode_words[0])) == (size_t)ModeCount && ModeHybrid == 0 && ModeMonitorUl == 1 && ModePmr == 2, "one word per mode");
static const char* const threshold_words[] = {"auto", "manual"};
_Static_assert(ThresholdAuto == 0 && ThresholdManual == 1, "one word per threshold");
static const char* const siren_words[] = {"off", "low", "mid", "high"};
_Static_assert((sizeof(siren_words) / sizeof(siren_words[0])) == (size_t)SirenLevelCount, "one word per siren level");
static const char* const auto_scan_words[] = {"off", "30", "60", "90"};
_Static_assert((sizeof(auto_scan_words) / sizeof(auto_scan_words[0])) == (size_t)AutoScanCount, "one word per auto scan period");
static const char* const auto_cal_words[] = {"off", "5", "20", "40", "60", "120", "180"};
_Static_assert((sizeof(auto_cal_words) / sizeof(auto_cal_words[0])) == (size_t)AutoCalCount, "one word per auto calibration period");
static const char* const sound_words[] = {"builtin", "custom"};
_Static_assert(sizeof(VpPrefs) <= UINT8_MAX, "the offset of a field fits its byte");
_Static_assert((SENSITIVITY_MIN == 0) && (SENSITIVITY_MAX == 17) && (MANUAL_THRESHOLD_MIN == -90) && (MANUAL_THRESHOLD_MAX == -60), "the comments name these ranges");

static const PrefRow pref_rows[] = {
    {"csv_log", "on | off (a report in reports/ for every session with an alert)", WORDS(switch_words), FIELD(csv_log)},
    {"nfc_report", "on | off (a report open on the screen can be read with a phone)", WORDS(switch_words), FIELD(nfc_report)},
    {"debug_trace", "on | off (trace.txt, for a bug report)", WORDS(switch_words), FIELD(debug_trace)},
    {"gps", "on | off (a GPS module on the USART of the GPIO header)", WORDS(switch_words), FIELD(gps)},
    {"mode", "hybrid | tetra | pmr", WORDS(mode_words), FIELD(mode)},
    {"threshold", "auto | manual", WORDS(threshold_words), FIELD(threshold_mode)},
    {"sensitivity", "0 .. 17 (the higher, the weaker a signal that alerts)", RANGE(SENSITIVITY_MIN, SENSITIVITY_MAX), FIELD(sensitivity)},
    {"manual_dbm", "-90 .. -60 (the threshold in dBm while threshold=manual)", RANGE(MANUAL_THRESHOLD_MIN, MANUAL_THRESHOLD_MAX), FIELD(manual_dbm)},
    {"mute", "on | off (no sound, no vibration on an alert)", WORDS(switch_words), FIELD(muted)},
    {"stealth", "on | off (no LED, no vibration, no sound, backlight off)", WORDS(switch_words), FIELD(stealth)},
    {"siren", "off | low | mid | high", WORDS(siren_words), FIELD(siren_level)},
    {"auto_scan", "off | 30 | 60 | 90 (minutes between two automatic full calibrations)", WORDS(auto_scan_words), FIELD(auto_scan)},
    {"auto_calibration", "off | 5 | 20 | 40 | 60 | 120 | 180 (minutes between two automatic quick calibrations)", WORDS(auto_cal_words), FIELD(auto_calibration)},
    {"keys_page", "on | off (on: the next start shows what the keys do)", WORDS(switch_words), FIELD(keys_page)},
    {"sound_type", "builtin | custom (custom: the melody of custom_file)", WORDS(sound_words), FIELD(custom_sound)},
};
#define PREF_ROWS (sizeof(pref_rows) / sizeof(pref_rows[0]))

// A field is a bool, a small number or an enum: one byte on the Flipper, up to four on a host. On both the low byte comes first and holds
// the whole value.
_Static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "the low byte of a field comes first");
static int32_t row_get(const PrefRow* row, const VpPrefs* prefs) {
    const int32_t value = *((const int8_t*)prefs + row->offset);
    return ((value >= row->min) && (value <= row->max)) ? value : row->min;
}
static void row_set(const PrefRow* row, VpPrefs* prefs, int32_t value) {
    memcpy((uint8_t*)prefs + row->offset, &value, row->size);
}

void vp_prefs_default(VpPrefs* prefs) {
    prefs->language = VP_LANGUAGE_DEFAULT;
    prefs->csv_log = true;
    prefs->nfc_report = true;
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
    prefs->keys_page = true;
    prefs->custom_sound = false;
    memset(prefs->custom_file, 0, sizeof(prefs->custom_file));
}

uint32_t vp_auto_scan_period_ms(VpAutoScan period) {
    return ((uint32_t)period < (uint32_t)AutoScanCount) ? (auto_scan_minutes[period] * 60U * 1000U) : 0U;
}

uint32_t vp_auto_cal_period_ms(VpAutoCal period) {
    return ((uint32_t)period < (uint32_t)AutoCalCount) ? ((uint32_t)auto_cal_minutes[period] * 60U * 1000U) : 0U;
}

// The image is built piece by piece; a piece that does not fit marks the whole image as too large (0 is returned).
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

// One key: its comment ("# key: the valid values"), then "key=value".
static void put_key(PrefsWriter* w, const char* key, const char* comment, const char* value) {
    put(w, "\n# ");
    put(w, key);
    put(w, ": ");
    put(w, comment);
    put(w, "\n");
    put(w, key);
    put(w, "=");
    put(w, value);
    put(w, "\n");
}

size_t vp_prefs_format(const VpPrefs* prefs, char* buf, size_t cap) {
    PrefsWriter w = {.buf = buf, .cap = cap, .at = 0U, .ok = (buf != NULL) && (cap > 0U)};
    put(&w, PREFS_MAGIC_LINE "\n# TETRA Sniffer settings. Edit with the app closed: one key=value per line, \"#\" starts a comment,\n"
            "# any order. A line that is not understood is skipped; a missing key keeps its default.\n");
    put(&w, "\n# " KEY_LANGUAGE ": ");
    for(uint32_t i = 0; i < (uint32_t)VpLanguageCount; i++) {
        put(&w, (i == 0U) ? "" : ", ");
        put(&w, vp_language_token(vp_language_at(i)));
    }
    put(&w, "\n" KEY_LANGUAGE "=");
    put(&w, vp_language_token(prefs->language));
    put(&w, "\n");
    for(size_t i = 0; i < PREF_ROWS; i++) {
        const PrefRow* row = &pref_rows[i];
        const int32_t value = row_get(row, prefs);
        char number[12];
        if(row->words == NULL) snprintf(number, sizeof(number), "%ld", (long)value);
        put_key(&w, row->key, row->comment, (row->words == NULL) ? number : row->words[value]);
    }
    // the path is written only when it is one the parser accepts back (and terminated within its array)
    const size_t path_len = vp_melody_path_len(prefs->custom_file);
    const bool path_ok = (path_len < sizeof(prefs->custom_file)) && vp_melody_path_ok(prefs->custom_file, path_len);
    put_key(&w, KEY_CUSTOM_FILE, "a .csv in sounds/, its path relative to sounds/ (\"sirens/ro/yelp.csv\"); empty: the first file",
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

// Keys and words in any case ("ON", "Auto"): a file edited by hand is taken as it was meant.
static bool equals(const char* text, size_t length, const char* word) {
    if(strlen(word) != length) return false;
    for(size_t i = 0; i < length; i++) {
        if(lower_ascii(text[i]) != word[i]) return false;
    }
    return true;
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

// The value of a row from its text.
static bool row_read(const PrefRow* row, const char* value, size_t value_length, int32_t* out) {
    if(row->words == NULL) return parse_int(value, value_length, row->min, row->max, out);
    for(int32_t i = 0; i <= row->max; i++) {
        if(equals(value, value_length, row->words[i])) {
            *out = i;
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
    for(size_t i = 0; i < PREF_ROWS; i++) {
        const PrefRow* row = &pref_rows[i];
        int32_t number = 0;
        if(!equals(key, key_length, row->key)) continue;
        if(!row_read(row, value, value_length, &number)) return false;
        row_set(row, prefs, number);
        return true;
    }
    if(equals(key, key_length, KEY_LANGUAGE)) {
        for(uint32_t i = 0; i < (uint32_t)VpLanguageCount; i++) {
            const VpLanguage language = vp_language_at(i);
            if(!equals(value, value_length, vp_language_token(language))) continue;
            prefs->language = language;
            return true;
        }
        return false;
    }
    // a key of an earlier version means nothing today: its line is passed over and the next save does not write it
    if(!equals(key, key_length, KEY_CUSTOM_FILE)) return false;
    // "custom_file=": no file chosen (the first one of sounds/). No absolute path, no "..", no other extension: the line is skipped
    if((value_length > 0U) && !vp_melody_path_ok(value, value_length)) return false;
    memset(prefs->custom_file, 0, sizeof(prefs->custom_file));
    memcpy(prefs->custom_file, value, value_length);
    return true;
}

VpPrefsParse vp_prefs_parse(const char* buf, size_t len, VpPrefs* prefs) {
    VpPrefsParse result = {.header_ok = false, .accepted = 0U, .skipped = 0U};
    vp_prefs_default(prefs);
    if(buf == NULL) return result;

    size_t pos = 0;
    if((len >= 3U) && ((uint8_t)buf[0] == 0xEFU) && ((uint8_t)buf[1] == 0xBBU) && ((uint8_t)buf[2] == 0xBFU)) pos = 3U; // a UTF-8 BOM
    bool magic = false;
    while(pos < len) {
        const char* line = &buf[pos];
        const char* end = memchr(line, '\n', len - pos);
        size_t length = (end != NULL) ? (size_t)(end - line) : (len - pos);
        pos += length + ((end != NULL) ? 1U : 0U);
        const char* hash = memchr(line, '#', length); // a comment after a value (no valid value holds a "#")
        if(hash != NULL) length = (size_t)(hash - line);
        trim(&line, &length);
        if(length == 0U) continue;
        if(equals(line, length, "vps1")) { // the magic line (wherever it is, in any case)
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
