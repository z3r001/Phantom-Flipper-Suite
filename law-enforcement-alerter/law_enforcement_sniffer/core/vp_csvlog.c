#include "core/vp_csvlog.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "core/vp_config.h"

// The texts of the log, UTF-8 (the file is read in a spreadsheet, never on the screen). [language] in the order of VpLanguage.
static const char* const header_names[CSVLOG_COLUMNS][VP_LANGUAGE_BUILTIN] = {
    {"Data", "Date"},
    {"Ora", "Time"},
    {"Timp_s", "Uptime_s"},
    {"Eveniment", "Event"},
    {"Bandă", "Band"},
    {"Canal", "Channel"},
    {"Frecvență_MHz", "Frequency_MHz"},
    {"RSSI_dBm", "RSSI_dBm"},
    {"Prag_dBm", "Threshold_dBm"},
    {"Marjă_dB", "Margin_dB"},
    {"Durată_s", "Duration_s"},
    {"Radio", "Radio"},
    {"Mod", "Mode"},
    {"Latitudine", "Latitude"},
    {"Longitudine", "Longitude"},
    {"Sateliți", "Satellites"},
    {"Detalii", "Detail"},
};

static const char* const event_names[VpLogEventCount][VP_LANGUAGE_BUILTIN] = {
    [VpLogSessionStart] = {"Început de sesiune", "Session start"},
    [VpLogCalibration] = {"Calibrare", "Calibration"},
    [VpLogBaseStation] = {"Stație de bază", "Base station"},
    [VpLogDiscovery] = {"Descoperire", "Discovery"},
    [VpLogAlert] = {"Alertă", "Alert"},
    [VpLogStillActive] = {"Încă activ", "Still active"},
    [VpLogEnd] = {"Activitate încheiată", "Activity ended"},
    [VpLogCarrierMuted] = {"Purtătoare ignorată", "Carrier muted"},
    [VpLogCarrierReleased] = {"Purtătoare eliberată", "Carrier released"},
    [VpLogModeChange] = {"Schimbare de mod", "Mode change"},
    [VpLogFailover] = {"Comutare pe radioul intern", "Failover to the internal radio"},
    [VpLogSessionEnd] = {"Sfârșit de sesiune", "Session end"},
};

typedef enum {
    BandDownlink = 0,
    BandUplink,
    BandPmr,
    BandCount,
} LogBand;

static const char* const band_names[BandCount][VP_LANGUAGE_BUILTIN] = {
    [BandDownlink] = {"TETRA DL", "TETRA DL"},
    [BandUplink] = {"TETRA UL", "TETRA UL"},
    [BandPmr] = {"PMR446", "PMR446"},
};

static const char* const radio_names[2][VP_LANGUAGE_BUILTIN] = {
    {"Intern", "Internal"},
    {"Extern", "External"},
};

static const char* const mode_names[ModeCount][VP_LANGUAGE_BUILTIN] = {
    [ModeHybrid] = {"Hibrid", "Hybrid"},
    [ModeMonitorUl] = {"TETRA", "TETRA"},
    [ModePmr] = {"PMR", "PMR"},
};

// 2.0: the column of the tables above: the log of a pack language is written in English (its words never depend on a pack that
// the screens may unload while the file is open).
static VpLanguage log_language(VpLanguage language) {
    return (VpLanguage)vp_language_builtin(language);
}

void vp_csvlog_row_init(VpLogRow* row, VpLogEvent event) {
    memset(row, 0, sizeof(*row));
    row->event = event;
    row->kind = KindUplink;
    row->mode = MODE_AT_START;
}

uint32_t vp_csvlog_grid_channel(ChannelKind kind, uint32_t freq_hz) {
    uint32_t base = 0U;
    uint32_t step = DOWNLINK_STEP;
    uint32_t count = CHANNEL_COUNT;
    switch(kind) {
    case KindDownlink:
        base = DOWNLINK_START;
        break;
    case KindUplink:
        base = UPLINK_MIN;
        break;
    case KindPmr:
        base = PMR_START;
        step = PMR_STEP;
        count = PMR_CHANNEL_COUNT;
        break;
    default:
        return 0U;
    }
    if((freq_hz < base) || (((freq_hz - base) % step) != 0U)) return 0U;
    const uint32_t index = (freq_hz - base) / step;
    return (index < count) ? (index + 1U) : 0U;
}

#ifdef VP_HOST_TESTS
const char* vp_csvlog_event_name(VpLanguage language, VpLogEvent event) {
    if((uint32_t)event >= (uint32_t)VpLogEventCount) return "";
    return event_names[event][log_language(language)];
}
#endif

const char* vp_csvlog_band_name(VpLanguage language, ChannelKind kind, uint32_t freq_hz) {
    (void)freq_hz; // 2.1: the band follows the kind only (no data band)
    LogBand band;
    switch(kind) {
    case KindDownlink:
        band = BandDownlink;
        break;
    case KindUplink:
        band = BandUplink;
        break;
    case KindPmr:
        band = BandPmr;
        break;
    default:
        return "";
    }
    return band_names[band][log_language(language)];
}

size_t vp_csvlog_field(const char* text, char* buf, size_t cap) {
    if(cap == 0U) return 0U;
    buf[0] = '\0';
    if(text == NULL) return 0U;
    bool quoted = false; // strpbrk() is not exported to the applications (targets/f7/api_symbols.csv): a plain scan
    for(const char* c = text; *c != '\0'; c++) {
        if((*c == ',') || (*c == '"') || (*c == '\r') || (*c == '\n')) quoted = true;
    }
    size_t at = 0;
    if(quoted) {
        if(at + 1U >= cap) return 0U;
        buf[at++] = '"';
    }
    for(const char* c = text; *c != '\0'; c++) {
        const size_t need = (quoted && (*c == '"')) ? 2U : 1U;
        if(at + need >= cap) {
            buf[0] = '\0';
            return 0U;
        }
        if(need == 2U) buf[at++] = '"';
        buf[at++] = *c;
    }
    if(quoted) {
        if(at + 1U >= cap) {
            buf[0] = '\0';
            return 0U;
        }
        buf[at++] = '"';
    }
    buf[at] = '\0';
    return at;
}

// Appends `text` as one field (after a comma unless it is the first); false when it does not fit.
typedef struct {
    char* buf;
    size_t cap;
    size_t used;
    uint32_t fields;
    bool ok;
} LineWriter;

static void put_raw(LineWriter* w, const char* text, size_t length) {
    if(!w->ok) return;
    if(w->used + length >= w->cap) {
        w->ok = false;
        return;
    }
    memcpy(&w->buf[w->used], text, length);
    w->used += length;
    w->buf[w->used] = '\0';
}

static void put_field(LineWriter* w, const char* text) {
    if(w->fields > 0U) put_raw(w, ",", 1U);
    w->fields++;
    char field[2U * CSVLOG_DETAIL_MAX + 3U];
    const size_t length = vp_csvlog_field(text, field, sizeof(field));
    if((length == 0U) && (text != NULL) && (text[0] != '\0')) {
        w->ok = false; // a text too long for a field: the line is refused, never cut
        return;
    }
    put_raw(w, field, length);
}

static void put_empty(LineWriter* w) {
    put_field(w, "");
}

// The numbers go through snprintf() one at a time: vsnprintf() is not exported to the applications (api_symbols.csv).
static void put_formatted(LineWriter* w, const char* text, int written, size_t cap) {
    if((written < 0) || ((size_t)written >= cap)) {
        w->ok = false;
        return;
    }
    put_field(w, text);
}

static void put_u32(LineWriter* w, uint32_t value) {
    char text[16];
    put_formatted(w, text, snprintf(text, sizeof(text), "%" PRIu32, value), sizeof(text));
}

static void put_i32(LineWriter* w, int32_t value) {
    char text[16];
    put_formatted(w, text, snprintf(text, sizeof(text), "%" PRId32, value), sizeof(text));
}

// Tenths of a second, rounded down: "12.3".
static void put_seconds(LineWriter* w, uint32_t ms) {
    char text[16];
    put_formatted(w, text, snprintf(text, sizeof(text), "%" PRIu32 ".%" PRIu32, ms / 1000U, (ms % 1000U) / 100U), sizeof(text));
}

// The exact frequency in MHz: "381.012500".
static void put_mhz(LineWriter* w, uint32_t hz) {
    char text[16];
    put_formatted(w, text, snprintf(text, sizeof(text), "%" PRIu32 ".%06" PRIu32, hz / 1000000U, hz % 1000000U), sizeof(text));
}

// Degrees * 10^7 as "-12.3456789".
static void put_degrees(LineWriter* w, int32_t e7) {
    const uint32_t magnitude = (e7 < 0) ? (uint32_t)(-(int64_t)e7) : (uint32_t)e7;
    char text[20];
    put_formatted(
        w,
        text,
        snprintf(text, sizeof(text), "%s%" PRIu32 ".%07" PRIu32, (e7 < 0) ? "-" : "", magnitude / 10000000U, magnitude % 10000000U),
        sizeof(text));
}

static void put_date(LineWriter* w, const VpDateTime* when) {
    char text[16];
    put_formatted(
        w, text, snprintf(text, sizeof(text), "%04u-%02u-%02u", (unsigned)when->year, (unsigned)when->month, (unsigned)when->day), sizeof(text));
}

static void put_time(LineWriter* w, const VpDateTime* when) {
    char text[16];
    put_formatted(
        w, text, snprintf(text, sizeof(text), "%02u:%02u:%02u", (unsigned)when->hour, (unsigned)when->minute, (unsigned)when->second), sizeof(text));
}

size_t vp_csvlog_header(VpLanguage language, char* buf, size_t cap) {
    if(cap == 0U) return 0U;
    LineWriter w = {.buf = buf, .cap = cap, .used = 0U, .fields = 0U, .ok = true};
    buf[0] = '\0';
    const VpLanguage lang = log_language(language);
    for(uint32_t column = 0; column < CSVLOG_COLUMNS; column++) put_field(&w, header_names[column][lang]);
    put_raw(&w, "\r\n", 2U);
    if(!w.ok) {
        buf[0] = '\0';
        return 0U;
    }
    return w.used;
}

size_t vp_csvlog_line(VpLanguage language, const VpLogRow* row, char* buf, size_t cap) {
    if(cap == 0U) return 0U;
    buf[0] = '\0';
    if((uint32_t)row->event >= (uint32_t)VpLogEventCount) return 0U;
    LineWriter w = {.buf = buf, .cap = cap, .used = 0U, .fields = 0U, .ok = true};
    const VpLanguage lang = log_language(language);

    if(row->has_time && vp_datetime_valid(&row->when)) {
        put_date(&w, &row->when);
        put_time(&w, &row->when);
    } else {
        put_empty(&w);
        put_empty(&w);
    }
    put_seconds(&w, row->uptime_ms);
    put_field(&w, event_names[row->event][lang]);
    if(row->has_channel) {
        put_field(&w, vp_csvlog_band_name(lang, row->kind, row->freq_hz));
        if(row->channel > 0U) {
            put_u32(&w, row->channel);
        } else {
            put_empty(&w);
        }
        put_mhz(&w, row->freq_hz);
    } else {
        put_empty(&w);
        put_empty(&w);
        put_empty(&w);
    }
    if(row->has_rssi) {
        put_i32(&w, row->rssi_dbm);
    } else {
        put_empty(&w);
    }
    if(row->has_threshold) {
        put_i32(&w, row->threshold_dbm);
        if(row->has_rssi) {
            // In 64 bits: two levels far apart (never measured, but any int32_t is accepted) do not overflow; clamped to int32_t.
            const int64_t margin = (int64_t)row->rssi_dbm - (int64_t)row->threshold_dbm;
            put_i32(&w, (margin > INT32_MAX) ? INT32_MAX : ((margin < INT32_MIN) ? INT32_MIN : (int32_t)margin));
        } else {
            put_empty(&w);
        }
    } else {
        put_empty(&w);
        put_empty(&w);
    }
    if(row->has_duration) {
        put_seconds(&w, row->duration_ms);
    } else {
        put_empty(&w);
    }
    put_field(&w, radio_names[row->external_radio ? 1 : 0][lang]);
    put_field(&w, ((uint32_t)row->mode < (uint32_t)ModeCount) ? mode_names[row->mode][lang] : "");
    if(row->has_fix) {
        put_degrees(&w, row->lat_e7);
        put_degrees(&w, row->lon_e7);
        put_u32(&w, row->satellites);
    } else {
        put_empty(&w);
        put_empty(&w);
        put_empty(&w);
    }
    char detail[CSVLOG_DETAIL_MAX];
    memcpy(detail, row->detail, sizeof(detail));
    detail[sizeof(detail) - 1U] = '\0';
    put_field(&w, detail);
    put_raw(&w, "\r\n", 2U);

    if(!w.ok || (w.fields != CSVLOG_COLUMNS)) {
        buf[0] = '\0';
        return 0U;
    }
    return w.used;
}
