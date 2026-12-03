#include "core/vp_nmea.h"

#include <string.h>

#define NMEA_FIELDS_MAX   16U // GGA has 15 fields after the address, RMC 12 or 13
#define NMEA_MINUTE_DIGITS 6U // the decimals of the minutes that count (10^-6 minute = 1.9 mm); more are read and dropped

typedef struct {
    const char* text;
    size_t length;
} NmeaField;

void vp_nmea_reader_init(VpNmeaReader* reader) {
    memset(reader, 0, sizeof(*reader));
}

static int nmea_hex(char c) {
    if((c >= '0') && (c <= '9')) return c - '0';
    if((c >= 'A') && (c <= 'F')) return c - 'A' + 10;
    if((c >= 'a') && (c <= 'f')) return c - 'a' + 10;
    return -1;
}

// Exactly `length` decimal digits (1 .. 9), the value in `out`.
static bool nmea_digits(const char* text, size_t length, uint32_t* out) {
    if((length == 0U) || (length > 9U)) return false;
    uint32_t value = 0;
    for(size_t i = 0; i < length; i++) {
        if((text[i] < '0') || (text[i] > '9')) return false;
        value = (value * 10U) + (uint32_t)(text[i] - '0');
    }
    *out = value;
    return true;
}

// The fields between the address and the checksum, split at the commas (the address is field 0). Returns their count; only the
// first NMEA_FIELDS_MAX are kept.
static size_t nmea_split(const char* body, size_t length, NmeaField* fields) {
    size_t count = 0;
    size_t start = 0;
    for(size_t i = 0; i <= length; i++) {
        if((i == length) || (body[i] == ',')) {
            if(count < NMEA_FIELDS_MAX) {
                fields[count].text = &body[start];
                fields[count].length = i - start;
            }
            count++;
            start = i + 1U;
        }
    }
    return count;
}

// "hhmmss" or "hhmmss.sss": the UTC time.
static bool nmea_time(const NmeaField* f, VpGpsFix* fix) {
    uint32_t hh = 0, mm = 0, ss = 0;
    if((f->length < 6U) || !nmea_digits(f->text, 2U, &hh) || !nmea_digits(&f->text[2], 2U, &mm) || !nmea_digits(&f->text[4], 2U, &ss)) return false;
    if((f->length > 6U) && (f->text[6] != '.')) return false;
    if((hh > 23U) || (mm > 59U) || (ss > 60U)) return false; // 60: a leap second
    fix->has_time = true;
    fix->hour = (uint8_t)hh;
    fix->minute = (uint8_t)mm;
    fix->second = (uint8_t)ss;
    return true;
}

// "ddmmyy": the UTC date (RMC), the 21st century.
static bool nmea_date(const NmeaField* f, VpGpsFix* fix) {
    uint32_t dd = 0, mo = 0, yy = 0;
    if((f->length != 6U) || !nmea_digits(f->text, 2U, &dd) || !nmea_digits(&f->text[2], 2U, &mo) || !nmea_digits(&f->text[4], 2U, &yy)) return false;
    if((dd < 1U) || (dd > 31U) || (mo < 1U) || (mo > 12U)) return false;
    fix->has_date = true;
    fix->day = (uint8_t)dd;
    fix->month = (uint8_t)mo;
    fix->year = (uint16_t)(2000U + yy);
    return true;
}

// "ddmm.mmmmm" (`degree_digits` = 2, a latitude) or "dddmm.mmmmm" (3, a longitude) and its hemisphere ("N" / "S", "E" / "W"):
// degrees * 10^7. A minute = 10^7 / 60 of a degree: minutes * 10^6 / 6 = degrees * 10^7.
static bool nmea_coordinate(const NmeaField* value, const NmeaField* hemisphere, size_t degree_digits, uint32_t max_degrees, char positive,
                            char negative, int32_t* out) {
    size_t whole = 0;
    while((whole < value->length) && (value->text[whole] != '.')) whole++;
    uint32_t degrees = 0, minutes = 0;
    if((whole != degree_digits + 2U) || !nmea_digits(value->text, degree_digits, &degrees) || !nmea_digits(&value->text[degree_digits], 2U, &minutes)) {
        return false;
    }
    uint32_t fraction = 0;
    size_t used = 0;
    for(size_t i = whole + 1U; i < value->length; i++) {
        const char c = value->text[i];
        if((c < '0') || (c > '9')) return false;
        if(used < NMEA_MINUTE_DIGITS) {
            fraction = (fraction * 10U) + (uint32_t)(c - '0');
            used++;
        }
    }
    for(; used < NMEA_MINUTE_DIGITS; used++) fraction *= 10U;
    if((degrees > max_degrees) || (minutes > 59U)) return false;
    const uint32_t minutes_u6 = (minutes * 1000000U) + fraction; // 10^-6 minute
    if((degrees == max_degrees) && (minutes_u6 > 0U)) return false;
    int32_t result = (int32_t)((degrees * 10000000U) + ((minutes_u6 + 3U) / 6U));
    if(hemisphere->length != 1U) return false;
    if(hemisphere->text[0] == negative) {
        result = -result;
    } else if(hemisphere->text[0] != positive) {
        return false;
    }
    *out = result;
    return true;
}

static bool nmea_position(const NmeaField* f, size_t lat_at, int32_t* lat, int32_t* lon) {
    return nmea_coordinate(&f[lat_at], &f[lat_at + 1U], 2U, 90U, 'N', 'S', lat) &&
           nmea_coordinate(&f[lat_at + 2U], &f[lat_at + 3U], 3U, 180U, 'E', 'W', lon);
}

// $..GGA,time,lat,N,lon,E,quality,satellites,hdop,altitude,M,geoid,M,age,station
static VpNmeaResult nmea_gga(const NmeaField* f, size_t count, VpGpsFix* fix) {
    if(count < 8U) return VpNmeaBad;
    uint32_t quality = 0, satellites = 0;
    if(!nmea_digits(f[6].text, f[6].length, &quality) || (quality > 9U)) return VpNmeaBad;
    if((f[7].length > 0U) && (!nmea_digits(f[7].text, f[7].length, &satellites) || (satellites > 99U))) return VpNmeaBad;
    int32_t lat = 0, lon = 0;
    if((quality > 0U) && !nmea_position(f, 2U, &lat, &lon)) return VpNmeaBad;
    (void)nmea_time(&f[1], fix);
    fix->quality = (uint8_t)quality;
    fix->satellites = (uint8_t)satellites;
    fix->valid = (quality > 0U);
    if(fix->valid) {
        fix->lat_e7 = lat;
        fix->lon_e7 = lon;
    }
    return VpNmeaGga;
}

// $..RMC,time,status,lat,N,lon,E,speed,course,date,variation,E[,mode]
static VpNmeaResult nmea_rmc(const NmeaField* f, size_t count, VpGpsFix* fix) {
    if((count < 10U) || (f[2].length != 1U) || ((f[2].text[0] != 'A') && (f[2].text[0] != 'V'))) return VpNmeaBad;
    const bool active = (f[2].text[0] == 'A');
    int32_t lat = 0, lon = 0;
    if(active && !nmea_position(f, 3U, &lat, &lon)) return VpNmeaBad;
    (void)nmea_time(&f[1], fix);
    (void)nmea_date(&f[9], fix);
    fix->valid = active;
    if(active) {
        fix->lat_e7 = lat;
        fix->lon_e7 = lon;
    }
    return VpNmeaRmc;
}

VpNmeaResult vp_nmea_parse(const char* sentence, size_t length, VpGpsFix* fix) {
    // "$" + body + "*" + two hex digits; the body printable ASCII
    if((length < 9U) || (sentence[0] != '$') || (sentence[length - 3U] != '*')) return VpNmeaBad;
    const int high = nmea_hex(sentence[length - 2U]);
    const int low = nmea_hex(sentence[length - 1U]);
    if((high < 0) || (low < 0)) return VpNmeaBad;
    const char* body = &sentence[1];
    const size_t body_length = length - 4U;
    uint8_t sum = 0;
    for(size_t i = 0; i < body_length; i++) {
        const unsigned char c = (unsigned char)body[i];
        if((c < 0x20U) || (c > 0x7EU) || (c == '$') || (c == '*')) return VpNmeaBad;
        sum ^= c;
    }
    if(sum != (uint8_t)((high << 4) | low)) return VpNmeaBad;
    NmeaField fields[NMEA_FIELDS_MAX];
    const size_t total = nmea_split(body, body_length, fields);
    const size_t count = (total < NMEA_FIELDS_MAX) ? total : NMEA_FIELDS_MAX;
    // the address: two letters of the talker and three of the sentence ("GPGGA"); "$P..." is a maker's own sentence
    if((fields[0].length == 5U) && (fields[0].text[0] != 'P')) {
        if(!memcmp(&fields[0].text[2], "GGA", 3U)) return nmea_gga(fields, count, fix);
        if(!memcmp(&fields[0].text[2], "RMC", 3U)) return nmea_rmc(fields, count, fix);
    }
    return VpNmeaOther;
}

bool vp_nmea_gnss_talker(const VpNmeaReader* reader) {
    return (reader->line[0] == '$') && (reader->line[1] == 'G') && ((reader->line[2] == 'P') || (reader->line[2] == 'N'));
}

VpNmeaResult vp_nmea_feed(VpNmeaReader* reader, char byte, VpGpsFix* fix) {
    if(byte == '\n') {
        VpNmeaResult result = VpNmeaNone;
        if(reader->skipping) {
            result = VpNmeaBad;
        } else if(reader->length > 0U) {
            result = vp_nmea_parse(reader->line, reader->length, fix);
        }
        reader->length = 0U;
        reader->skipping = false;
        return result;
    }
    if(byte == '\r') return VpNmeaNone;
    if(byte == '$') {
        reader->length = 0U; // a new sentence: what came before it (a line whose LF was lost) is dropped
        reader->skipping = false;
    }
    if(reader->skipping) return VpNmeaNone;
    if(reader->length >= NMEA_LINE_MAX) {
        reader->length = 0U;
        reader->skipping = true;
        return VpNmeaNone;
    }
    reader->line[reader->length++] = byte;
    return VpNmeaNone;
}

bool vp_gps_fix_fresh(const VpGpsFix* fix, uint32_t fix_ms, uint32_t now_ms, uint32_t max_age_ms) {
    return fix->valid && ((uint32_t)(now_ms - fix_ms) <= max_age_ms);
}
