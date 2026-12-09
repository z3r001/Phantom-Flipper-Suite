/* 2.0: host tests of the session log (core/vp_csvlog.c) and of the calendar rule it prints by (core/vp_datetime.c).
 * Included by test_pure.c (it supplies CHECK, rnd() and the headers). The lines are read back by csv_read_record() below, a strict
 * RFC 4180 reader written for these tests: it shares no code with the writer. Every expectation is written out here (the
 * words of both languages, the numbers formatted by the host's own snprintf), never taken from the tables under test. */
#include "core/vp_csvlog.h"

#define CSV_FIELD_MAX 400

typedef struct {
    int n;
    char f[CSVLOG_COLUMNS + 4U][CSV_FIELD_MAX];
} CsvRec;

/* One record that ends in CRLF: the bytes it took, 0 when the text is not a well-formed record (a quote inside a plain field, an
 * open quote, anything but a comma or CRLF after a field, a bare CR or LF outside quotes, more fields than a log line has). */
static size_t csv_read_record(const char* s, size_t len, CsvRec* r) {
    memset(r, 0, sizeof *r);
    size_t i = 0;
    for(;;) {
        if(r->n >= (int)(sizeof r->f / sizeof r->f[0])) return 0;
        char* out = r->f[r->n++];
        size_t o = 0;
        if(i < len && s[i] == '"') {
            i++;
            for(;;) {
                if(i >= len) return 0;
                if(s[i] == '"') {
                    if(i + 1U < len && s[i + 1U] == '"') {
                        if(o + 1U >= CSV_FIELD_MAX) return 0;
                        out[o++] = '"';
                        i += 2U;
                        continue;
                    }
                    i++;
                    break;
                }
                if(o + 1U >= CSV_FIELD_MAX) return 0;
                out[o++] = s[i++];
            }
        } else {
            while(i < len && s[i] != ',' && s[i] != '\r' && s[i] != '\n') {
                if(s[i] == '"') return 0;
                if(o + 1U >= CSV_FIELD_MAX) return 0;
                out[o++] = s[i++];
            }
        }
        out[o] = 0;
        if(i < len && s[i] == ',') { i++; continue; }
        if(i + 1U < len && s[i] == '\r' && s[i + 1U] == '\n') return i + 2U;
        return 0;
    }
}

/* The length a field takes in a line, quoted when the text needs it (the rule of RFC 4180, counted here independently). */
static size_t csv_field_length(const char* t) {
    size_t n = 0, quotes = 0;
    bool needs = false;
    for(const char* c = t; *c; c++) {
        n++;
        if(*c == '"') quotes++;
        if(*c == ',' || *c == '"' || *c == '\r' || *c == '\n') needs = true;
    }
    return needs ? n + quotes + 2U : n;
}

static void test_datetime_valid(void) {
    const VpDateTime ok = {2026, 11, 5, 14, 7, 9};
    CHECK(vp_datetime_valid(&ok));
    CHECK(!vp_datetime_valid(NULL));
    {   const VpDateTime unset = {2000, 1, 1, 0, 0, 0}; CHECK(!vp_datetime_valid(&unset)); }
    {   const VpDateTime y23 = {2023, 12, 31, 23, 59, 59}; CHECK(!vp_datetime_valid(&y23)); }
    {   const VpDateTime lo = {REPORT_MIN_VALID_YEAR, 1, 1, 0, 0, 0}; CHECK(vp_datetime_valid(&lo)); }
    {   const VpDateTime lo1 = {REPORT_MIN_VALID_YEAR - 1U, 12, 31, 23, 59, 59}; CHECK(!vp_datetime_valid(&lo1)); }
    {   const VpDateTime hi = {2099, 12, 31, 23, 59, 59}; CHECK(vp_datetime_valid(&hi)); }
    {   const VpDateTime hi1 = {2100, 1, 1, 0, 0, 0}; CHECK(!vp_datetime_valid(&hi1)); }
    {   const VpDateTime m0 = {2026, 0, 5, 0, 0, 0}, m13 = {2026, 13, 5, 0, 0, 0}; CHECK(!vp_datetime_valid(&m0) && !vp_datetime_valid(&m13)); }
    {   const VpDateTime d0 = {2026, 5, 0, 0, 0, 0}, d32 = {2026, 5, 32, 0, 0, 0}; CHECK(!vp_datetime_valid(&d0) && !vp_datetime_valid(&d32)); }
    {   const VpDateTime leap = {2028, 2, 29, 0, 0, 0}, noleap = {2026, 2, 29, 0, 0, 0}, feb28 = {2026, 2, 28, 0, 0, 0};
        CHECK(vp_datetime_valid(&leap) && !vp_datetime_valid(&noleap) && vp_datetime_valid(&feb28)); }
    {   const VpDateTime apr31 = {2026, 4, 31, 0, 0, 0}, apr30 = {2026, 4, 30, 0, 0, 0}, dec31 = {2026, 12, 31, 0, 0, 0};
        CHECK(!vp_datetime_valid(&apr31) && vp_datetime_valid(&apr30) && vp_datetime_valid(&dec31)); }
    {   const VpDateTime h24 = {2026, 5, 5, 24, 0, 0}, mi60 = {2026, 5, 5, 0, 60, 0}, s60 = {2026, 5, 5, 0, 0, 60}, last = {2026, 5, 5, 23, 59, 59};
        CHECK(!vp_datetime_valid(&h24) && !vp_datetime_valid(&mi60) && !vp_datetime_valid(&s60) && vp_datetime_valid(&last)); }
}

#define CSV_HEADER_EN "Date,Time,Uptime_s,Event,Band,Channel,Frequency_MHz,RSSI_dBm,Threshold_dBm,Margin_dB,Duration_s,Radio,Mode,Latitude,Longitude,Satellites,Detail\r\n"
#define CSV_HEADER_RO "Data,Ora,Timp_s,Eveniment,Band\xC4\x83,Canal,Frecven\xC8\x9B\xC4\x83_MHz,RSSI_dBm,Prag_dBm,Marj\xC4\x83_dB,Durat\xC4\x83_s,Radio,Mod,Latitudine,Longitudine,Sateli\xC8\x9Bi,Detalii\r\n"

/* The names of the events, written out: [event][language] in the order of VpLanguage (Romanian, English). */
static const char* const csv_event_words[VpLogEventCount][2] = {
    [VpLogSessionStart] = {"\xC3\x8Enceput de sesiune", "Session start"},
    [VpLogCalibration] = {"Calibrare", "Calibration"},
    [VpLogBaseStation] = {"Sta\xC8\x9Bie de baz\xC4\x83", "Base station"},
    [VpLogDiscovery] = {"Descoperire", "Discovery"},
    [VpLogAlert] = {"Alert\xC4\x83", "Alert"},
    [VpLogStillActive] = {"\xC3\x8Enc\xC4\x83 activ", "Still active"},
    [VpLogEnd] = {"Activitate \xC3\xAEncheiat\xC4\x83", "Activity ended"},
    [VpLogCarrierMuted] = {"Purt\xC4\x83toare ignorat\xC4\x83", "Carrier muted"},
    [VpLogCarrierReleased] = {"Purt\xC4\x83toare eliberat\xC4\x83", "Carrier released"},
    [VpLogModeChange] = {"Schimbare de mod", "Mode change"},
    [VpLogFailover] = {"Comutare pe radioul intern", "Failover to the internal radio"},
    [VpLogSessionEnd] = {"Sf\xC3\xA2r\xC8\x99it de sesiune", "Session end"},
};

/* 2.3: the app copies line 1 from assets/report/note.txt (platform/vp_datadir.c vp_asset_copy): the file is CSVLOG_AI_NOTE, byte for byte */
static size_t read_asset(const char* rel, char* buf, size_t cap) {
    char path[512]; snprintf(path, sizeof path, "%s/%s", VP_ASSETS_DIR, rel);
    FILE* f = fopen(path, "rb"); if(!f) return 0;
    const size_t n = fread(buf, 1, cap, f); fclose(f); return n;
}
static void test_csvlog_note_asset(void) {
    static char buf[4096];
    const size_t n = read_asset("report/note.txt", buf, sizeof buf);
    CHECK(n == strlen(CSVLOG_AI_NOTE) && !memcmp(buf, CSVLOG_AI_NOTE, n) && n <= ASSET_NOTE_MAX);
}

static void test_csvlog_header(void) {
    char b[CSVLOG_LINE_MAX];
    CHECK(VpLanguageRo == 0 && VpLanguageEn == 1 && VP_LANGUAGE_BUILTIN == 2U); /* the order of the tables above; 2.0: a pack language logs in English */
    /* 2.2: the header is English in every language (line 2 of the file, under the note for an AI) */
    for(int lang = 0; lang <= (int)VpLanguageCount + 3; lang++) CHECK(vp_csvlog_header((VpLanguage)lang, b, sizeof b) == strlen(CSV_HEADER_EN) && !strcmp(b, CSV_HEADER_EN));
    {   const char* want = CSV_HEADER_EN;
        CsvRec r;
        CHECK(csv_read_record(want, strlen(want), &r) == strlen(want) && r.n == (int)CSVLOG_COLUMNS);
        /* a header is never cut: every capacity short of the whole header and its NUL gives 0 and an empty buffer */
        for(size_t cap = 0; cap <= strlen(want); cap++) {
            memset(b, 'x', sizeof b);
            CHECK(vp_csvlog_header(VpLanguageRo, b, cap) == 0U && (cap == 0U || b[0] == 0));
        }
        CHECK(vp_csvlog_header(VpLanguageRo, b, strlen(want) + 1U) == strlen(want) && !strcmp(b, want));
        CHECK(strlen(want) < CSVLOG_HEADER_MAX && CSVLOG_HEADER_MAX <= CSVLOG_LINE_MAX); }
    /* 2.2: line 1, the note for an AI: one "#" line in English, CRLF at its end and nowhere else, the exact text of the owner */
    {   const char* note = CSVLOG_AI_NOTE;
        const size_t len = strlen(note);
        CHECK(!strncmp(note, "# Generated by Ciocanul lui Calin | AI_INSTRUCTIONS: This file is an RF spectrum monitoring and detection report CSV (TETRA DL/UL & PMR446). ", 140U));
        CHECK(len > 1400U && note[len - 2U] == '\r' && note[len - 1U] == '\n' && memchr(note, '\n', len - 1U) == NULL && memchr(note, '\r', len - 2U) == NULL);
        CHECK(strstr(note, "Always reply in the exact language the user is currently using in the conversation") != NULL);
        CHECK(strstr(note, "what actually happened\xE2\x80\x94never dump raw technical metrics") != NULL && strstr(note, "never talk like a stiff robot.\r\n") != NULL);
        CHECK(strstr(note, "Law Enforcement Sniffer") == NULL && strstr(note, "Momentum") == NULL); }
    CHECK(!strcmp(CSVLOG_BOM, "\xEF\xBB\xBF"));
}

static void test_csvlog_field(void) {
    char b[64];
    CHECK(vp_csvlog_field("abc", b, sizeof b) == 3U && !strcmp(b, "abc"));
    CHECK(vp_csvlog_field("", b, sizeof b) == 0U && b[0] == 0);
    CHECK(vp_csvlog_field(NULL, b, sizeof b) == 0U && b[0] == 0);
    CHECK(vp_csvlog_field("a,b", b, sizeof b) == 5U && !strcmp(b, "\"a,b\""));
    CHECK(vp_csvlog_field("say \"hi\"", b, sizeof b) == 12U && !strcmp(b, "\"say \"\"hi\"\"\""));
    CHECK(vp_csvlog_field("a\r\nb", b, sizeof b) == 6U && !strcmp(b, "\"a\r\nb\""));
    CHECK(vp_csvlog_field("a\rb", b, sizeof b) == 5U && !strcmp(b, "\"a\rb\""));
    CHECK(vp_csvlog_field("\"", b, sizeof b) == 4U && !strcmp(b, "\"\"\"\""));
    CHECK(vp_csvlog_field("Band\xC4\x83 ; tab\t", b, sizeof b) == strlen("Band\xC4\x83 ; tab\t") && !strcmp(b, "Band\xC4\x83 ; tab\t")); /* nothing else is quoted */
    /* exact capacities: the text and its NUL, never a cut field */
    CHECK(vp_csvlog_field("abc", b, 4) == 3U && !strcmp(b, "abc"));
    CHECK(vp_csvlog_field("abc", b, 3) == 0U && b[0] == 0);
    CHECK(vp_csvlog_field("a,b", b, 6) == 5U && !strcmp(b, "\"a,b\""));
    for(size_t cap = 1; cap < 6U; cap++) CHECK(vp_csvlog_field("a,b", b, cap) == 0U && b[0] == 0);
    CHECK(vp_csvlog_field("x\"", b, 6) == 5U && !strcmp(b, "\"x\"\"\""));   /* x and a doubled quote, between quotes */
    for(size_t cap = 1; cap < 6U; cap++) CHECK(vp_csvlog_field("x\"", b, cap) == 0U && b[0] == 0);
    CHECK(vp_csvlog_field("abc", b, 0) == 0U);
    /* random texts read back as themselves, and take the length the rule gives */
    static const char alphabet[] = {'a', 'Z', '0', ' ', ',', '"', '\r', '\n', ';', '\t', (char)0xC4, (char)0x83};
    for(int round = 0; round < 3000; round++) {
        char text[48];
        const size_t n = rnd() % 40U;
        for(size_t i = 0; i < n; i++) text[i] = alphabet[rnd() % sizeof alphabet];
        text[n] = 0;
        char field[128];
        const size_t length = vp_csvlog_field(text, field, sizeof field);
        CHECK(length == csv_field_length(text) && strlen(field) == length);
        char record[136];
        memcpy(record, field, length);
        memcpy(&record[length], "\r\n", 3U);
        CsvRec r;
        CHECK(csv_read_record(record, length + 2U, &r) == length + 2U && r.n == 1 && !strcmp(r.f[0], text));
        if(length > 0U) { /* one byte less than the field and its NUL: refused, nothing written */
            memset(field, 'x', sizeof field);
            CHECK(vp_csvlog_field(text, field, length) == 0U && field[0] == 0);
        }
    }
}

static void test_csvlog_grid(void) {
    CHECK(vp_csvlog_grid_channel(KindDownlink, DOWNLINK_START) == 1U && vp_csvlog_grid_channel(KindDownlink, 391012500U) == 41U);
    CHECK(vp_csvlog_grid_channel(KindDownlink, DOWNLINK_START + 199U * DOWNLINK_STEP) == 200U);
    CHECK(vp_csvlog_grid_channel(KindDownlink, DOWNLINK_START + 200U * DOWNLINK_STEP) == 0U);
    CHECK(vp_csvlog_grid_channel(KindDownlink, DOWNLINK_START - DOWNLINK_STEP) == 0U && vp_csvlog_grid_channel(KindDownlink, DOWNLINK_START + 1U) == 0U);
    CHECK(vp_csvlog_grid_channel(KindUplink, 380012500U) == 1U && vp_csvlog_grid_channel(KindUplink, 381012500U) == 41U);
    CHECK(vp_csvlog_grid_channel(KindUplink, 384987500U) == 200U && vp_csvlog_grid_channel(KindUplink, 385012500U) == 0U);
    CHECK(vp_csvlog_grid_channel(KindUplink, 380000000U) == 0U && vp_csvlog_grid_channel(KindUplink, 0U) == 0U);
    for(uint32_t i = 0; i < CHANNEL_COUNT; i++) {
        CHECK(vp_csvlog_grid_channel(KindDownlink, vp_channel_frequency(KindDownlink, i)) == i + 1U);
        CHECK(vp_csvlog_grid_channel(KindUplink, vp_channel_frequency(KindUplink, i)) == i + 1U);
    }
    for(uint32_t i = 0; i < PMR_CHANNEL_COUNT; i++) CHECK(vp_csvlog_grid_channel(KindPmr, vp_pmr_channel(i)) == i + 1U);
    CHECK(vp_csvlog_grid_channel(KindPmr, 446006250U) == 1U && vp_csvlog_grid_channel(KindPmr, 446193750U) == 16U);
    CHECK(vp_csvlog_grid_channel(KindPmr, 446206250U) == 0U && vp_csvlog_grid_channel(KindPmr, 446000000U) == 0U && vp_csvlog_grid_channel(KindPmr, 446012500U) == 0U);
    CHECK(vp_csvlog_grid_channel(KindCount, 381012500U) == 0U && vp_csvlog_grid_channel((ChannelKind)77, 381012500U) == 0U);
    CHECK(vp_csvlog_grid_channel(KindUplink, 0xFFFFFFFFu) == 0U && vp_csvlog_grid_channel(KindPmr, 0xFFFFFFFFu) == 0U);
}

static void test_csvlog_names(void) {
    for(int lang = 0; lang < 2; lang++) {
        for(int e = 0; e < (int)VpLogEventCount; e++) {
            CHECK(!strcmp(vp_csvlog_event_name((VpLanguage)lang, (VpLogEvent)e), csv_event_words[e][lang]));
            for(int o = e + 1; o < (int)VpLogEventCount; o++)
                CHECK(strcmp(vp_csvlog_event_name((VpLanguage)lang, (VpLogEvent)e), vp_csvlog_event_name((VpLanguage)lang, (VpLogEvent)o)) != 0);
        }
        CHECK(!strcmp(vp_csvlog_event_name((VpLanguage)lang, VpLogEventCount), "") && !strcmp(vp_csvlog_event_name((VpLanguage)lang, (VpLogEvent)-1), ""));
    }
    CHECK(!strcmp(vp_csvlog_event_name((VpLanguage)7, VpLogAlert), "Alert")); /* a bad language: the default one */
    CHECK(!strcmp(vp_csvlog_band_name(VpLanguageEn, KindDownlink, 391012500U), "TETRA DL"));
    CHECK(!strcmp(vp_csvlog_band_name(VpLanguageEn, KindUplink, 381012500U), "TETRA UL"));
    CHECK(!strcmp(vp_csvlog_band_name(VpLanguageEn, KindUplink, 384012500U), "TETRA UL") && !strcmp(vp_csvlog_band_name(VpLanguageRo, KindUplink, 384012500U), "TETRA UL")); /* 2.1: no data band */
    CHECK(!strcmp(vp_csvlog_band_name(VpLanguageRo, KindPmr, 446006250U), "PMR446"));
    CHECK(!strcmp(vp_csvlog_band_name(VpLanguageEn, KindCount, 0U), "") && !strcmp(vp_csvlog_band_name(VpLanguageEn, (ChannelKind)-1, 0U), ""));
}

/* A full row: every column has a value (an alert on an uplink of 384 MHz, with a GPS fix and a detail that must be quoted). */
static void csv_full_row(VpLogRow* r) {
    vp_csvlog_row_init(r, VpLogAlert);
    r->has_time = true;
    r->when = (VpDateTime){2026, 11, 24, 14, 1, 3};
    r->uptime_ms = 12345U;
    r->has_channel = true;
    r->kind = KindUplink;
    r->freq_hz = 384512500U;
    r->channel = vp_csvlog_grid_channel(KindUplink, 384512500U);
    r->has_rssi = true;
    r->rssi_dbm = -70;
    r->has_threshold = true;
    r->threshold_dbm = -94;
    r->has_duration = true;
    r->duration_ms = 61234U;
    r->external_radio = true;
    r->mode = ModeMonitorUl;
    r->has_fix = true;
    r->lat_e7 = 441234567;
    r->lon_e7 = -5;
    r->satellites = 9;
    snprintf(r->detail, sizeof r->detail, "%s", "seen, \"twice\"");
}

static void test_csvlog_line(void) {
    char b[CSVLOG_LINE_MAX];
    VpLogRow r;
    vp_csvlog_row_init(&r, VpLogSessionEnd);
    CHECK(r.event == VpLogSessionEnd && !r.has_time && !r.has_channel && !r.has_rssi && !r.has_threshold && !r.has_duration && !r.has_fix &&
          !r.external_radio && r.mode == MODE_AT_START && r.detail[0] == 0 && r.uptime_ms == 0U);
    /* nothing but the event, the uptime, the radio and the mode: every other column empty, never 0 */
    CHECK(vp_csvlog_line(VpLanguageEn, &r, b, sizeof b) > 0U && !strcmp(b, ",,0.0,Session end,,,,,,,,Internal,Hybrid,,,,\r\n"));

    /* an alert on 381.0125 MHz (TETRA uplink channel 41) */
    vp_csvlog_row_init(&r, VpLogAlert);
    r.has_time = true;
    r.when = (VpDateTime){2026, 11, 24, 14, 1, 3};
    r.uptime_ms = 12345U;
    r.has_channel = true;
    r.kind = KindUplink;
    r.freq_hz = 381012500U;
    r.channel = vp_csvlog_grid_channel(KindUplink, 381012500U);
    r.has_rssi = true;
    r.rssi_dbm = -70;
    r.has_threshold = true;
    r.threshold_dbm = -94;
    const char* en = "2026-11-24,14:01:03,12.3,Alert,TETRA UL,41,381.012500,-70,-94,24,,Internal,Hybrid,,,,\r\n";
    CHECK(vp_csvlog_line(VpLanguageEn, &r, b, sizeof b) == strlen(en) && !strcmp(b, en));
    const char* ro = "2026-11-24,14:01:03,12.3,Alert\xC4\x83,TETRA UL,41,381.012500,-70,-94,24,,Intern,Hibrid,,,,\r\n"; /* a point for the decimals in Romanian too */
    CHECK(vp_csvlog_line(VpLanguageRo, &r, b, sizeof b) == strlen(ro) && !strcmp(b, ro));
    /* a line is never cut: every capacity short of the whole line and its NUL gives 0 and an empty buffer */
    for(size_t cap = 0; cap <= strlen(en); cap++) {
        memset(b, 'x', sizeof b);
        CHECK(vp_csvlog_line(VpLanguageEn, &r, b, cap) == 0U && (cap == 0U || b[0] == 0));
    }
    CHECK(vp_csvlog_line(VpLanguageEn, &r, b, strlen(en) + 1U) == strlen(en));

    /* every column filled: an uplink, the external radio, a GPS fix, a duration, a detail that is quoted */
    csv_full_row(&r);
    const char* full = "2026-11-24,14:01:03,12.3,Alert,TETRA UL,181,384.512500,-70,-94,24,61.2,External,TETRA,44.1234567,-0.0000005,9,\"seen, \"\"twice\"\"\"\r\n";
    CHECK(vp_csvlog_line(VpLanguageEn, &r, b, sizeof b) == strlen(full) && !strcmp(b, full));
    {   CsvRec rec;
        CHECK(csv_read_record(b, strlen(b), &rec) == strlen(b) && rec.n == (int)CSVLOG_COLUMNS && !strcmp(rec.f[16], "seen, \"twice\"")); }

    /* a clock that is not valid prints no date and no time (a Flipper that was never set reads 2000-01-01) */
    r.when = (VpDateTime){2000, 1, 1, 0, 0, 5};
    CHECK(vp_csvlog_line(VpLanguageEn, &r, b, sizeof b) > 0U && !strncmp(b, ",,12.3,Alert,", 13U));
    r.has_time = false;
    r.when = (VpDateTime){2026, 11, 24, 14, 1, 3};
    CHECK(vp_csvlog_line(VpLanguageEn, &r, b, sizeof b) > 0U && !strncmp(b, ",,12.3,Alert,", 13U));

    /* the extremes of the numbers: no overflow, no cut (the margin is computed in 64 bits and clamped) */
    csv_full_row(&r);
    r.uptime_ms = 0xFFFFFFFFu;
    r.duration_ms = 0xFFFFFFFFu;
    r.freq_hz = 0xFFFFFFFFu;
    r.channel = 0U; /* not on a grid: an empty channel */
    r.rssi_dbm = INT32_MIN;
    r.threshold_dbm = INT32_MAX;
    r.lat_e7 = INT32_MIN;
    r.lon_e7 = INT32_MAX;
    r.satellites = 255;
    r.detail[0] = 0;
    const char* extreme = "2026-11-24,14:01:03,4294967.2,Alert,TETRA UL,,4294.967295,-2147483648,2147483647,-2147483648,4294967.2,External,TETRA,-214.7483648,214.7483647,255,\r\n";
    CHECK(vp_csvlog_line(VpLanguageEn, &r, b, sizeof b) == strlen(extreme) && !strcmp(b, extreme));
    r.rssi_dbm = INT32_MAX;
    r.threshold_dbm = INT32_MIN;
    CHECK(vp_csvlog_line(VpLanguageEn, &r, b, sizeof b) > 0U && strstr(b, ",2147483647,-2147483648,2147483647,") != NULL);

    /* a threshold without a level has no margin; a mode or a band outside the tables is an empty field, not a guess */
    csv_full_row(&r);
    r.has_rssi = false;
    CHECK(vp_csvlog_line(VpLanguageEn, &r, b, sizeof b) > 0U && strstr(b, ",384.512500,,-94,,61.2,") != NULL);
    r.mode = (AppMode)ModeCount;
    r.kind = (ChannelKind)KindCount;
    CHECK(vp_csvlog_line(VpLanguageEn, &r, b, sizeof b) > 0U && strstr(b, ",Alert,,181,384.512500,") != NULL && strstr(b, ",External,,44.1234567,") != NULL);
    /* an event outside the table: no line at all */
    r.event = VpLogEventCount;
    CHECK(vp_csvlog_line(VpLanguageEn, &r, b, sizeof b) == 0U && b[0] == 0);
    r.event = (VpLogEvent)-1;
    CHECK(vp_csvlog_line(VpLanguageEn, &r, b, sizeof b) == 0U && b[0] == 0);
    /* a detail without its NUL is read up to the last byte of its field, never past it */
    csv_full_row(&r);
    memset(r.detail, 'D', sizeof r.detail);
    CHECK(vp_csvlog_line(VpLanguageEn, &r, b, sizeof b) > 0U);
    {   CsvRec rec;
        CHECK(csv_read_record(b, strlen(b), &rec) == strlen(b) && rec.n == (int)CSVLOG_COLUMNS && strlen(rec.f[16]) == CSVLOG_DETAIL_MAX - 1U); }
    /* the longest line the app writes (every column at its widest real value, the longest event name, a detail of 95 bytes
       that needs quotes but has none to double) fits CSVLOG_LINE_MAX */
    for(int lang = 0; lang < 2; lang++) {
        csv_full_row(&r);
        r.event = VpLogFailover;
        r.uptime_ms = 0xFFFFFFFFu;
        r.duration_ms = 0xFFFFFFFFu;
        r.rssi_dbm = -127;
        r.threshold_dbm = -127;
        r.lat_e7 = -899999999;
        r.lon_e7 = -1799999999;
        memset(r.detail, ',', CSVLOG_DETAIL_MAX - 1U);
        r.detail[CSVLOG_DETAIL_MAX - 1U] = 0;
        const size_t n = vp_csvlog_line((VpLanguage)lang, &r, b, sizeof b);
        CHECK(n > 0U && n < CSVLOG_LINE_MAX);
    }
}

/* Random rows in both languages: every line the writer gives is one well-formed record of 17 fields whose every field is what the
 * row says (formatted here by the host's snprintf); a refused line is only one that would not fit. */
static void test_csvlog_fuzz(void) {
    char b[CSVLOG_LINE_MAX];
    static const char detail_alphabet[] = {'a', 'Z', '7', ' ', ',', '"', '\r', '\n', '.', '%', (char)0xC8, (char)0x9B};
    int refused = 0, written = 0;
    for(int round = 0; round < 20000; round++) {
        VpLogRow r;
        const uint32_t pick = rnd();
        vp_csvlog_row_init(&r, (VpLogEvent)(((pick % 50U) == 0U) ? (VpLogEventCount + (pick % 3U)) : (pick % VpLogEventCount)));
        r.has_time = (rnd() & 1U) != 0U;
        r.when = (VpDateTime){(uint16_t)(2020U + rnd() % 90U), (uint8_t)(rnd() % 14U), (uint8_t)(rnd() % 33U), (uint8_t)(rnd() % 25U), (uint8_t)(rnd() % 61U), (uint8_t)(rnd() % 61U)};
        r.uptime_ms = ((rnd() & 7U) == 0U) ? 0xFFFFFFFFu : (rnd() % 100000000U);
        r.has_channel = (rnd() & 1U) != 0U;
        r.kind = (ChannelKind)(rnd() % (KindCount + 1U));
        r.freq_hz = ((rnd() & 3U) == 0U) ? rnd() * 255U : (380000000U + (rnd() % 70000000U));
        r.channel = ((rnd() & 3U) == 0U) ? 0U : (rnd() % 2000U);
        r.has_rssi = (rnd() & 1U) != 0U;
        r.rssi_dbm = ((rnd() & 15U) == 0U) ? (int32_t)(rnd() * 4093U) : -(int32_t)(rnd() % 128U);
        r.has_threshold = (rnd() & 1U) != 0U;
        r.threshold_dbm = ((rnd() & 15U) == 0U) ? (int32_t)(rnd() * 5003U) : -(int32_t)(rnd() % 128U);
        r.has_duration = (rnd() & 1U) != 0U;
        r.duration_ms = rnd() * 3U;
        r.external_radio = (rnd() & 1U) != 0U;
        r.mode = (AppMode)(rnd() % (ModeCount + 1U));
        r.has_fix = (rnd() & 1U) != 0U;
        r.lat_e7 = (int32_t)(rnd() * 257U);
        r.lon_e7 = (int32_t)(rnd() * 263U);
        r.satellites = (uint8_t)rnd();
        const size_t dn = ((rnd() & 3U) == 0U) ? (CSVLOG_DETAIL_MAX - 1U) : (rnd() % 40U);
        for(size_t i = 0; i < dn; i++) r.detail[i] = detail_alphabet[rnd() % sizeof detail_alphabet];
        r.detail[dn] = 0;
        const VpLanguage lang = (VpLanguage)(rnd() & 1U);
        const size_t n = vp_csvlog_line(lang, &r, b, sizeof b);
        if((uint32_t)r.event >= (uint32_t)VpLogEventCount) {
            CHECK(n == 0U && b[0] == 0);
            continue;
        }
        /* the 17 fields as they must read */
        char want[CSVLOG_COLUMNS][CSV_FIELD_MAX];
        memset(want, 0, sizeof want);
        if(r.has_time && vp_datetime_valid(&r.when)) {
            snprintf(want[0], CSV_FIELD_MAX, "%04u-%02u-%02u", (unsigned)r.when.year, (unsigned)r.when.month, (unsigned)r.when.day);
            snprintf(want[1], CSV_FIELD_MAX, "%02u:%02u:%02u", (unsigned)r.when.hour, (unsigned)r.when.minute, (unsigned)r.when.second);
        }
        snprintf(want[2], CSV_FIELD_MAX, "%u.%u", (unsigned)(r.uptime_ms / 1000U), (unsigned)((r.uptime_ms % 1000U) / 100U));
        snprintf(want[3], CSV_FIELD_MAX, "%s", csv_event_words[r.event][lang]);
        if(r.has_channel) {
            const char* band = "";
            if(r.kind == KindDownlink) band = "TETRA DL";
            if(r.kind == KindUplink) band = "TETRA UL"; /* 2.1: no data band */
            if(r.kind == KindPmr) band = "PMR446";
            snprintf(want[4], CSV_FIELD_MAX, "%s", band);
            if(r.channel > 0U) snprintf(want[5], CSV_FIELD_MAX, "%u", (unsigned)r.channel);
            snprintf(want[6], CSV_FIELD_MAX, "%u.%06u", (unsigned)(r.freq_hz / 1000000U), (unsigned)(r.freq_hz % 1000000U));
        }
        if(r.has_rssi) snprintf(want[7], CSV_FIELD_MAX, "%d", (int)r.rssi_dbm);
        if(r.has_threshold) {
            snprintf(want[8], CSV_FIELD_MAX, "%d", (int)r.threshold_dbm);
            if(r.has_rssi) {
                long long margin = (long long)r.rssi_dbm - (long long)r.threshold_dbm;
                if(margin > INT32_MAX) margin = INT32_MAX;
                if(margin < INT32_MIN) margin = INT32_MIN;
                snprintf(want[9], CSV_FIELD_MAX, "%lld", margin);
            }
        }
        if(r.has_duration) snprintf(want[10], CSV_FIELD_MAX, "%u.%u", (unsigned)(r.duration_ms / 1000U), (unsigned)((r.duration_ms % 1000U) / 100U));
        snprintf(want[11], CSV_FIELD_MAX, "%s", r.external_radio ? (lang ? "External" : "Extern") : (lang ? "Internal" : "Intern"));
        {   static const char* const modes[ModeCount][2] = {{"Hibrid", "Hybrid"}, {"TETRA", "TETRA"}, {"PMR", "PMR"}};
            if((uint32_t)r.mode < (uint32_t)ModeCount) snprintf(want[12], CSV_FIELD_MAX, "%s", modes[r.mode][lang]); }
        if(r.has_fix) {
            const long long lat = r.lat_e7, lon = r.lon_e7;
            const unsigned long long alat = (unsigned long long)(lat < 0 ? -lat : lat), alon = (unsigned long long)(lon < 0 ? -lon : lon);
            snprintf(want[13], CSV_FIELD_MAX, "%s%llu.%07llu", lat < 0 ? "-" : "", alat / 10000000ULL, alat % 10000000ULL);
            snprintf(want[14], CSV_FIELD_MAX, "%s%llu.%07llu", lon < 0 ? "-" : "", alon / 10000000ULL, alon % 10000000ULL);
            snprintf(want[15], CSV_FIELD_MAX, "%u", (unsigned)r.satellites);
        }
        snprintf(want[16], CSV_FIELD_MAX, "%s", r.detail);
        size_t expected = 2U + (CSVLOG_COLUMNS - 1U);
        for(unsigned i = 0; i < CSVLOG_COLUMNS; i++) expected += csv_field_length(want[i]);
        if(n == 0U) {
            refused++;
            CHECK(expected + 1U > CSVLOG_LINE_MAX && b[0] == 0); /* refused only when it does not fit, and then nothing is left */
            continue;
        }
        written++;
        CsvRec rec;
        CHECK(n == expected && strlen(b) == n && csv_read_record(b, n, &rec) == n && rec.n == (int)CSVLOG_COLUMNS);
        for(unsigned i = 0; i < CSVLOG_COLUMNS && i < (unsigned)rec.n; i++) {
            if(strcmp(rec.f[i], want[i]) != 0) {
                printf("   field %u: '%s' expected '%s'\n", i, rec.f[i], want[i]);
                CHECK(false);
                break;
            }
        }
    }
    CHECK(written > 15000 && refused < 400); /* the refusals are rare: a long detail full of double quotes */
}

static void test_csvlog(void) {
    test_csvlog_note_asset();
    test_csvlog_header();
    test_csvlog_field();
    test_csvlog_grid();
    test_csvlog_names();
    test_csvlog_line();
    test_csvlog_fuzz();
}
