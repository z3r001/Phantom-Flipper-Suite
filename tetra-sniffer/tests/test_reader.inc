/* Host tests of core/vp_reader.c, the report in words. The reports are written by the app's own writer (vp_csvlog_line), in the
 * languages it knows, and fed in pieces of every size, as the card gives them. */
#include "core/vp_reader.h"

static VpReader reader_under_test;
static char reader_out[READER_TEXT_MAX];

static VpLogRow reader_row(uint32_t freq_hz, ChannelKind kind, int32_t dbm, uint32_t lasted_ms, uint8_t h, uint8_t m, uint8_t s) {
    VpLogRow row;
    memset(&row, 0, sizeof row);
    row.has_time = true;
    row.when = (VpDateTime){.year = 2026, .month = 12, .day = 25, .hour = h, .minute = m, .second = s};
    row.event = (VpLogEvent)(VpLogEventCount - 1); /* the name of the event decides nothing */
    row.has_channel = true;
    row.kind = kind;
    row.freq_hz = freq_hz;
    row.channel = vp_csvlog_grid_channel(kind, freq_hz);
    row.has_rssi = true;
    row.rssi_dbm = dbm;
    row.has_threshold = true;
    row.threshold_dbm = -80;
    row.has_duration = lasted_ms != UINT32_MAX;
    row.duration_ms = lasted_ms;
    return row;
}

static void reader_add(const VpLogRow* row, VpLanguage language, size_t piece) {
    char line[CSVLOG_LINE_MAX];
    const size_t len = vp_csvlog_line(language, row, line, sizeof line);
    CHECK(len > 0U);
    for(size_t at = 0; at < len; at += piece) vp_reader_feed(&reader_under_test, &line[at], (len - at < piece) ? (len - at) : piece);
}

static const char* reader_say(VpLanguage language) {
    const size_t len = vp_reader_text(&reader_under_test, language, reader_out, sizeof reader_out);
    CHECK(len == strlen(reader_out) && len > 0U);
    return reader_out;
}

static void test_reader(void) {
    /* An empty file, only the note and the header, a line without its end: no detection */
    vp_reader_begin(&reader_under_test);
    CHECK(!strcmp(reader_say(VpLanguageEn), "Detections: 0") && !strcmp(reader_say(VpLanguageRo), "Detectii: 0"));
    char header[CSVLOG_LINE_MAX];
    const size_t header_len = vp_csvlog_header(VpLanguageEn, header, sizeof header);
    for(size_t i = 0; i < 1500U; i++) vp_reader_feed(&reader_under_test, "#,\"a", 4U); /* a first line longer than any buffer */
    vp_reader_feed(&reader_under_test, "\r\n", 2U);
    vp_reader_feed(&reader_under_test, header, header_len);
    vp_reader_feed(&reader_under_test, "\r\n\n,\n,,,,,,,,,,,,,,,,\r\n", 23U);
    CHECK(!strcmp(reader_say(VpLanguageEn), "Detections: 0"));
    const char half[] = "2026-12-25,14:32:07,5.0,x,TETRA,1,381.212500,-60,-80,20,12.3,CC1101";
    vp_reader_feed(&reader_under_test, half, sizeof half - 1U);
    CHECK(!strcmp(reader_say(VpLanguageEn), "Detections: 0"));

    /* What it says, in both languages of the writer and in pieces of every size: a report reads the same */
    for(int lang = 0; lang < (int)VpLanguageCount; lang++) {
        for(size_t piece = 1U; piece <= 130U; piece += (piece < 8U) ? 1U : 61U) {
            VpLogRow row;
            vp_reader_begin(&reader_under_test);
            row = reader_row(381212500U, KindUplink, -60, 12300U, 14, 32, 7); reader_add(&row, (VpLanguage)lang, piece);
            row = reader_row(381212500U, KindUplink, -60, UINT32_MAX, 14, 33, 0); reader_add(&row, (VpLanguage)lang, piece); /* no duration */
            row.has_channel = false; row.has_duration = true; row.duration_ms = 9000U; reader_add(&row, (VpLanguage)lang, piece); /* no frequency */
            row = reader_row(446031250U, KindPmr, -70, 125900U, 0, 1, 0); reader_add(&row, (VpLanguage)lang, piece); /* began the day before */
            row = reader_row(391012500U, KindDownlink, -99, 400U, 9, 5, 1); row.has_time = false; reader_add(&row, (VpLanguage)lang, piece);
            CHECK(reader_under_test.count == 3U);
            CHECK(!strcmp(reader_say(VpLanguageEn), "Detections: 3\nTETRA 391.0125\n1 s, weak signal\n23:58 PMR CH 3\n2 min 5 s, medium signal\n14:31 TETRA 381.2125\n12 s, strong signal"));
            CHECK(!strcmp(reader_say(VpLanguageRo), "Detectii: 3\nTETRA 391.0125\n1 s, semnal slab\n23:58 PMR CH 3\n2 min 5 s, semnal mediu\n14:31 TETRA 381.2125\n12 s, semnal puternic"));
        }
    }
    /* The borders of the three words */
    static const struct { int32_t dbm; const char* word; } words[] = {{-64, "strong"}, {-65, "strong"}, {-66, "medium"}, {-85, "medium"}, {-86, "weak"}, {-120, "weak"}};
    for(size_t i = 0; i < sizeof words / sizeof words[0]; i++) {
        vp_reader_begin(&reader_under_test);
        const VpLogRow row = reader_row(381212500U, KindUplink, words[i].dbm, 60000U, 10, 0, 0);
        reader_add(&row, VpLanguageEn, 7U);
        CHECK(strstr(reader_say(VpLanguageEn), words[i].word) != NULL && strstr(reader_out, "\n1 min 0 s, ") != NULL && strstr(reader_out, "09:59 ") != NULL);
    }
    /* A long report: all are counted, the newest are shown, the longest text of every language fits */
    for(int lang = 0; lang < (int)VpLanguageCount; lang++) {
        vp_reader_begin(&reader_under_test);
        for(uint32_t i = 0; i < 1000U; i++) {
            const VpLogRow row = reader_row(380012500U + (i % 100U) * 25000U, KindUplink, -70, 9999U * 60000U + 59000U, 23, 59, 59);
            reader_add(&row, VpLanguageEn, 128U);
        }
        const char* text = reader_say((VpLanguage)lang);
        CHECK(reader_under_test.count == 1000U && strlen(text) + 1U < sizeof reader_out && !strcmp(&text[strlen(text) - 8U], "... +976"));
        CHECK(strstr(text, "TETRA 382.4875") != NULL && strstr(text, "TETRA 381.9125") != NULL && strstr(text, "TETRA 381.8875") == NULL);
        /* a buffer that is too small: cut between two pieces, never past the end */
        for(size_t cap = 1U; cap < 90U; cap++) {
            char small[91];
            memset(small, 'x', sizeof small);
            const size_t len = vp_reader_text(&reader_under_test, (VpLanguage)lang, small, cap);
            CHECK(len < cap && small[len] == '\0' && small[cap] == 'x' && !strncmp(small, text, len));
        }
    }
    /* Anything at all in the file: no crash (the sanitizers watch), no text past its end */
    static const char alphabet[] = "0123456789,,,,,,,,,..-::\"\r\n\nxT";
    for(int it = 0; it < 4000; it++) {
        char noise[200];
        const size_t len = rnd() % sizeof noise;
        for(size_t i = 0; i < len; i++) noise[i] = (it & 1) ? alphabet[rnd() % (sizeof alphabet - 1U)] : (char)rnd();
        if((it % 50) == 0) vp_reader_begin(&reader_under_test);
        vp_reader_feed(&reader_under_test, noise, len);
        (void)reader_say((VpLanguage)(it % (int)VpLanguageCount));
    }
    /* The title of a report: its date and hour, or the name as it is */
    char title[READER_TITLE_MAX];
    vp_reader_title("2026-12-25_14-32-07.csv", title, sizeof title); CHECK(!strcmp(title, "25.12.2026 14:32"));
    vp_reader_title("2026-12-25_14-32-07_2.csv", title, sizeof title); CHECK(!strcmp(title, "25.12.2026 14:32"));
    vp_reader_title("session_0A1B2C3D.csv", title, sizeof title); CHECK(!strcmp(title, "session_0A1B2C3D"));
    vp_reader_title("2026-12.csv", title, sizeof title); CHECK(!strcmp(title, "2026-12"));
    vp_reader_title("a_name_that_is_much_longer_than_the_title_can_be.csv", title, sizeof title); CHECK(strlen(title) == sizeof title - 1U);
    vp_reader_title("", title, sizeof title); CHECK(title[0] == '\0');
}
