#include "core/vp_reader.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "core/vp_config.h"
#include "core/vp_util.h"

#define COLUMN_TIME      1U
#define COLUMN_CHANNEL   5U
#define COLUMN_FREQUENCY 6U
#define COLUMN_RSSI      7U
#define COLUMN_DURATION  10U
#define COLUMN_LATITUDE  13U
#define COLUMN_LONGITUDE 14U
#define READER_PMR_MHZ   446U // from here up the app measures only PMR446, and its lines carry a channel

void vp_reader_begin(VpReader* reader) {
    memset(reader, 0, sizeof(*reader));
}

// The digits at `*text` as a number, at most `most` of them; `*text` moves behind them. False without a digit.
static bool reader_digits(const char** text, uint32_t most, uint32_t* value) {
    const char* p = *text;
    uint32_t sum = 0U;
    while((most-- > 0U) && (*p >= '0') && (*p <= '9')) sum = (sum * 10U) + (uint32_t)(*p++ - '0');
    const bool any = p != *text;
    *text = p;
    *value = sum;
    return any;
}

// "HH:MM:SS" in seconds of the day.
static uint32_t reader_clock(const char* text) {
    uint32_t h, m, s;
    if(!reader_digits(&text, 2U, &h) || (*text++ != ':') || !reader_digits(&text, 2U, &m) || (*text++ != ':') || !reader_digits(&text, 2U, &s)) return READER_NO_TIME;
    return ((h < 24U) && (m < 60U) && (s < 60U)) ? ((h * 3600U) + (m * 60U) + s) : READER_NO_TIME;
}

// The digits, the point and the sign of a coordinate; anything else is no position.
static bool reader_is_degrees(const char* text) {
    return (text[0] != '\0') && (strspn(text, "0123456789.-") == strlen(text)) && (strlen(text) < (READER_PLACE_MAX / 2U));
}

// One whole line, NUL terminated. Only the last column is ever quoted, and the ones read here lie before it.
static void reader_line(VpReader* reader) {
    const char* field[COLUMN_LONGITUDE + 1U];
    uint32_t columns = 0U;
    char* p = reader->line;
    while(columns <= COLUMN_LONGITUDE) {
        field[columns++] = p;
        p = strchr(p, ',');
        if(p == NULL) break;
        *p++ = '\0';
    }
    if((columns <= COLUMN_DURATION + 1U)) return; // the duration has a column behind it: the line is whole up to there

    uint32_t mhz, rest, seconds, level, channel;
    const char* at = field[COLUMN_FREQUENCY];
    if(!reader_digits(&at, 4U, &mhz) || (*at++ != '.') || !reader_digits(&at, 4U, &rest)) return;
    at = field[COLUMN_DURATION];
    if(!reader_digits(&at, 7U, &seconds)) return;
    at = field[COLUMN_RSSI];
    if(*at == '-') at++;
    if(!reader_digits(&at, 3U, &level)) return;

    VpReaderHit* hit = &reader->hits[reader->count++ % READER_HITS];
    hit->hz100 = (mhz * 10000U) + rest;
    hit->place[0] = '\0';
    if((columns > COLUMN_LONGITUDE) && reader_is_degrees(field[COLUMN_LATITUDE]) && reader_is_degrees(field[COLUMN_LONGITUDE])) {
        snprintf(hit->place, sizeof(hit->place), "%s,%s", field[COLUMN_LATITUDE], field[COLUMN_LONGITUDE]);
    }
    at = field[COLUMN_CHANNEL];
    hit->channel = ((mhz >= READER_PMR_MHZ) && reader_digits(&at, 2U, &channel)) ? (uint8_t)channel : 0U;
    hit->seconds = (seconds > 0U) ? seconds : 1U; // under a second is still heard
    hit->peak_dbm = (int16_t)(-(int32_t)level);
    hit->start_s = reader_clock(field[COLUMN_TIME]); // the line is written at the end
    if(hit->start_s != READER_NO_TIME) hit->start_s = (hit->start_s + 86400U - (seconds % 86400U)) % 86400U;
}

void vp_reader_feed(VpReader* reader, const char* data, size_t len) {
    for(size_t i = 0U; i < len; i++) {
        if(data[i] == '\n') {
            reader->line[reader->used] = '\0';
            if(!reader->too_long) reader_line(reader);
            reader->used = 0U;
            reader->too_long = false;
        } else if(reader->used < (sizeof(reader->line) - 1U)) {
            reader->line[reader->used++] = data[i];
        } else {
            reader->too_long = true;
        }
    }
}

// Appends to `out` like snprintf; nothing at all when it does not fit.
#define READER_PUT(...)                                                \
    do {                                                               \
        const int n = snprintf(&out[at], cap - at, __VA_ARGS__);       \
        if((n < 0) || ((size_t)n >= (cap - at))) {                     \
            out[at] = '\0';                                            \
            return at;                                                 \
        }                                                              \
        at += (size_t)n;                                               \
    } while(0)

static VpStr reader_strength(int32_t peak_dbm) {
    return (peak_dbm >= READER_STRONG_DBM) ? VpStrSignalStrong : (peak_dbm >= READER_MEDIUM_DBM) ? VpStrSignalMedium : VpStrSignalWeak;
}

size_t vp_reader_hit(const VpReaderHit* hit, VpLanguage language, char* out, size_t cap) {
    size_t at = 0U;
    READER_PUT("\n");
    if(hit->start_s != READER_NO_TIME) READER_PUT("%02" PRIu32 ":%02" PRIu32 ":%02" PRIu32 " ", hit->start_s / 3600U, (hit->start_s / 60U) % 60U, hit->start_s % 60U);
    if(hit->channel > 0U) READER_PUT("PMR CH %u, ", (unsigned)hit->channel);
    READER_PUT("%s%" PRIu32 ".%04" PRIu32 " MHz\n", (hit->channel > 0U) ? "" : "TETRA ", hit->hz100 / 10000U, hit->hz100 % 10000U);
    if(hit->seconds >= 60U) READER_PUT("%" PRIu32 " min ", hit->seconds / 60U);
    READER_PUT("%" PRIu32 " s, %s, %d dBm\n", hit->seconds % 60U, vp_str(language, reader_strength(hit->peak_dbm)), (int)hit->peak_dbm);
    if(hit->place[0] != '\0') READER_PUT("GPS %s\n", hit->place);
    return at;
}

size_t vp_reader_text(const VpReader* reader, VpLanguage language, char* out, size_t cap) {
    size_t at = 0U;
    READER_PUT("%s: %" PRIu32, vp_str(language, VpStrHits), reader->count);
    const uint32_t shown = (reader->count < READER_HITS) ? reader->count : READER_HITS;
    for(uint32_t i = 1U; i <= shown; i++) {
        const VpReaderHit* hit = &reader->hits[(reader->count - i) % READER_HITS];
        READER_PUT("\n");
        if(hit->start_s != READER_NO_TIME) READER_PUT("%02" PRIu32 ":%02" PRIu32 " ", hit->start_s / 3600U, (hit->start_s / 60U) % 60U);
        if(hit->channel > 0U) {
            READER_PUT("PMR CH %u\n", (unsigned)hit->channel); // as the radar names it
        } else {
            READER_PUT("TETRA %" PRIu32 ".%04" PRIu32 "\n", hit->hz100 / 10000U, hit->hz100 % 10000U);
        }
        if(hit->seconds >= 60U) READER_PUT("%" PRIu32 " min ", hit->seconds / 60U);
        READER_PUT("%" PRIu32 " s, %s", hit->seconds % 60U, vp_str(language, reader_strength(hit->peak_dbm)));
    }
    if(reader->count > shown) READER_PUT("\n... +%" PRIu32, reader->count - shown);
    return at;
}

void vp_reader_title(const char* name, char* out, size_t cap) {
    uint32_t part[5];
    const char* p = name;
    bool dated = true;
    for(uint32_t i = 0U; (i < 5U) && dated; i++) {
        dated = reader_digits(&p, (i == 0U) ? 4U : 2U, &part[i]);
        if(i < 4U) dated = dated && (*p++ == ((i == 2U) ? '_' : '-'));
    }
    if(dated) {
        snprintf(out, cap, "%02u.%02u.%04u %02u:%02u", (unsigned)part[2], (unsigned)part[1], (unsigned)part[0], (unsigned)part[3], (unsigned)part[4]);
    } else {
        const char* dot = strrchr(name, '.');
        const size_t len = (dot != NULL) ? (size_t)(dot - name) : strlen(name);
        snprintf(out, cap, "%.*s", (int)((len < cap) ? len : (cap - 1U)), name);
    }
}
