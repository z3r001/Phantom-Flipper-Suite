/* Host tests of core/vp_sheet.c and core/vp_tag.c: a report as a page for a phone, and the NFC tag that carries it. */
#include "core/vp_sheet.h"
#include "core/vp_tag.h"

static char sheet_page[8192 + 16];

/* `count` transmissions, one second apart, read in pieces; returns the page, NUL terminated */
static const char* sheet_of(uint32_t count, uint32_t cap, size_t piece, VpLanguage language) {
    VpSheet sheet;
    memset(sheet_page, 'x', sizeof sheet_page);
    vp_sheet_begin(&sheet, sheet_page, cap, language);
    vp_reader_begin(&reader_under_test);
    for(uint32_t i = 0; i < count; i++) {
        VpLogRow row = reader_row(380012500U + (i % 100U) * 25000U, KindUplink, -58, 2000U, (uint8_t)((i / 3600U) % 24U), (uint8_t)((i / 60U) % 60U), (uint8_t)(i % 60U));
        reader_add(&row, language, piece);
        vp_sheet_take(&sheet, &reader_under_test);
    }
    const uint32_t len = vp_sheet_end(&sheet, &reader_under_test, "2026-12-25_14-07-09.csv");
    CHECK(len <= cap && sheet_page[cap] == 'x' && sheet_page[cap + 1U] == 'x');
    sheet_page[len] = '\0';
    CHECK(strlen(sheet_page) == len);
    return sheet_page;
}

static void test_sheet(void) {
    CHECK(!strcmp(sheet_of(0, 1024U, 64U, VpLanguageEn), "TETRA Sniffer\n25.12.2026 14:07\n2026-12-25_14-07-09.csv\nDetections: 0\n"));
    /* one TETRA with a position, one walkie-talkie: the newest first, everything the report says about them */
    vp_reader_begin(&reader_under_test);
    VpSheet sheet;
    vp_sheet_begin(&sheet, sheet_page, 1024U, VpLanguageRo);
    static const char lines[] = "2026-12-25,14:32:19,5.0,x,TETRA,49,381.212500,-58,-90,32,12.3,Internal,Hybrid,45.1716154,28.7914400,8,\r\n"
                                "2026-12-25,14:35:05,9.0,x,PMR,3,446.031250,-88,-95,7,125.4,Internal,Hybrid,,,,\r\n";
    vp_reader_feed(&reader_under_test, lines, sizeof lines - 1U);
    vp_sheet_take(&sheet, &reader_under_test);
    sheet_page[vp_sheet_end(&sheet, &reader_under_test, "2026-12-25_14-07-09.csv")] = '\0';
    CHECK(!strcmp(sheet_page, "TETRA Sniffer\n25.12.2026 14:07\n2026-12-25_14-07-09.csv\nDetectii: 2\n"
                              "\n14:33:00 PMR CH 3, 446.0312 MHz\n2 min 5 s, semnal slab, -88 dBm\n"
                              "\n14:32:07 TETRA 381.2125 MHz\n12 s, semnal puternic, -58 dBm\nGPS 45.1716154,28.7914400\n"));
    /* a position that is none is left out */
    static const char* const places[] = {"", "x,1", "45.1,", ",28.2", "1234567890123,1", "45.1;,2"};
    for(size_t i = 0; i < sizeof places / sizeof places[0]; i++) {
        char line[160];
        vp_reader_begin(&reader_under_test);
        snprintf(line, sizeof line, "2026-12-25,14:32:19,5.0,x,TETRA,49,381.212500,-58,-90,32,12.3,Internal,Hybrid,%s,8,\r\n", places[i]);
        vp_reader_feed(&reader_under_test, line, strlen(line));
        CHECK(reader_under_test.count == 1U && reader_under_test.hits[0].place[0] == '\0');
    }
    /* every size of page and of report: the newest are there whole, the rest is counted, nothing lies outside the page */
    for(int lang = 0; lang < (int)VpLanguageCount; lang++) {
        for(uint32_t cap = SHEET_MIN; cap <= 8192U; cap += (cap < 700U) ? 7U : 1873U) {
            for(uint32_t count = 1U; count <= 700U; count = (count * 3U) + 1U) {
                const char* page = sheet_of(count, cap, 97U, (VpLanguage)lang);
                uint32_t shown = 0U;
                const char* last = page;
                for(const char* p = strstr(page, "\n\n"); p != NULL && p[2] != '.'; p = strstr(p + 2, "\n\n")) {
                    char want[40];
                    const uint32_t s = (count - 1U - shown + 86400U - 2U) % 86400U; /* it began 2 s before its line */
                    snprintf(want, sizeof want, "\n\n%02u:%02u:%02u TETRA ", (unsigned)(s / 3600U), (unsigned)((s / 60U) % 60U), (unsigned)(s % 60U));
                    CHECK(!strncmp(p, want, strlen(want)));
                    shown++; last = p;
                    if(strstr(p + 2, "\n\n") == NULL) break;
                }
                const char* foot = strstr(last, "\n... +");
                CHECK(shown > 0U && shown <= count && (foot != NULL) == (shown < count) && (foot == NULL || strtoul(foot + 6, NULL, 10) == count - shown));
                if(cap == 8192U) CHECK(shown >= ((count < 90U) ? count : 90U));
            }
        }
    }
    /* the longest transmission of any language fits its room */
    VpReaderHit hit = {.hz100 = 3999999U, .channel = 16U, .start_s = 86399U, .seconds = 9999999U, .peak_dbm = -100};
    strcpy(hit.place, "-45.1716154,-128.791440");
    for(int lang = 0; lang < (int)VpLanguageCount; lang++) {
        char text[SHEET_HIT_MAX];
        const size_t len = vp_reader_hit(&hit, (VpLanguage)lang, text, sizeof text);
        CHECK(len + 1U < sizeof text && text[len - 1U] == '\n' && strstr(text, "GPS ") != NULL);
    }
    /* noise in the file: nothing is written outside the page */
    static const char alphabet[] = "0123456789,,,,,,,,,,..-::\"\r\n\nxT";
    for(int it = 0; it < 300; it++) {
        vp_reader_begin(&reader_under_test);
        memset(sheet_page, 'x', sizeof sheet_page);
        vp_sheet_begin(&sheet, sheet_page, SHEET_MIN, VpLanguageEn);
        for(int i = 0; i < 30; i++) {
            char noise[READER_PIECE];
            for(size_t n = 0; n < sizeof noise; n++) noise[n] = alphabet[rnd() % ((it & 1) ? (sizeof alphabet - 1U) : 12U)];
            if(it % 3 == 0) for(size_t n = 0; n + 17U <= sizeof noise; n += 17U) memcpy(&noise[n], ",,,,,,1.0,1,,,1,\n", 17U); /* more lines in a piece than the ring holds */
            vp_reader_feed(&reader_under_test, noise, sizeof noise);
            vp_sheet_take(&sheet, &reader_under_test);
        }
        CHECK(vp_sheet_end(&sheet, &reader_under_test, "a_name_that_is_longer_than_any_name_the_app_gives_to_a_report.csv") <= SHEET_MIN && sheet_page[SHEET_MIN] == 'x');
    }
}

static unsigned tag_ask(VpTag* tag, const char* hex, uint8_t* out, size_t* len) {
    uint8_t command[64]; size_t n = 0; unsigned byte;
    for(const char* p = hex; sscanf(p, "%2x", &byte) == 1; p += 2) command[n++] = (uint8_t)byte;
    uint8_t* exact = malloc(n ? n : 1U); memcpy(exact, command, n); /* the sanitizer sees a read past the command */
    uint8_t* room = malloc(TAG_ANSWER_MAX);
    const size_t got = vp_tag_answer(tag, exact, n, room, TAG_ANSWER_MAX);
    CHECK(got >= 2U && got <= TAG_ANSWER_MAX);
    *len = got - 2U; memcpy(out, room, *len);
    const unsigned status = ((unsigned)room[got - 2U] << 8) | room[got - 1U];
    free(exact); free(room);
    return status;
}

static void test_tag(void) {
    static char room[TAG_HEAD_MAX + 1000U];
    uint8_t out[TAG_ANSWER_MAX]; size_t n = 0;
    VpTag tag;
    /* the plain text: one text record */
    memset(room, 0, sizeof room); memcpy(&room[TAG_HEAD_MAX], "Detections: 1\n", 14U);
    vp_tag_wrap(&tag, room, 14U, "en", false);
    CHECK(tag.size == 26U && !memcmp(tag.file, "\x00\x18\xC1\x01\x00\x00\x00\x11T\x02" "enDetections: 1\n", 26U));
    /* the link: one address, what follows the "#" is the packed report as it came */
    for(size_t i = 0; i < 256U; i++) room[TAG_HEAD_MAX + i] = (char)('a' + (i % 26U));
    vp_tag_wrap(&tag, room, 256U, "ro", true);
    static const char lead[] = "z3r001.github.io/Phantom-Flipper-Suite/report/#ro~";
    const size_t lead_len = sizeof lead - 1U;
    CHECK(tag.size == 10U + lead_len + 256U && tag.file[8] == 'U' && tag.file[9] == 0x04 && !memcmp(&tag.file[10], lead, lead_len) && tag.file[10U + lead_len + 27U] == 'b');
    CHECK((((size_t)tag.file[0] << 8) | tag.file[1]) == tag.size - 2U && (((size_t)tag.file[6] << 8) | tag.file[7]) == tag.size - 9U);
    /* the way of a phone; before the application is selected there is no file */
    CHECK(tag_ask(&tag, "00A4000C02E104", out, &n) == 0x6A82U && tag_ask(&tag, "00B000000F", out, &n) == 0x6A82U && n == 0U);
    CHECK(tag_ask(&tag, "00A4040007D276000085010100", out, &n) == 0x9000U && tag_ask(&tag, "00B000000F", out, &n) == 0x6A82U);
    CHECK(tag_ask(&tag, "00A4000C02E103", out, &n) == 0x9000U && tag_ask(&tag, "00B000000F", out, &n) == 0x9000U && n == 15U);
    CHECK(!memcmp(out, "\x00\x0F\x20\x00\xF0\x00\xF0\x04\x06\xE1\x04", 11U) && (((unsigned)out[11] << 8) | out[12]) == tag.size && out[13] == 0U && out[14] == 0xFFU && !tag.read);
    CHECK(tag_ask(&tag, "00A4000C02E104", out, &n) == 0x9000U && tag_ask(&tag, "00B0000002", out, &n) == 0x9000U && n == 2U && !tag.read);
    CHECK(tag_ask(&tag, "00B00002FF", out, &n) == 0x9000U && n == TAG_READ_MAX && !tag.read); /* asks for more than was announced: gets what fits */
    CHECK(tag_ask(&tag, "00B000F000", out, &n) == 0x9000U && n == tag.size - 0xF0U && tag.read && !memcmp(out, &tag.file[0xF0], n));
    CHECK(tag_ask(&tag, "00B0000000FFFF", out, &n) == 0x9000U && n == TAG_READ_MAX); /* a length in two bytes */
    /* what a tag refuses */
    static const struct { const char* ask; unsigned status; } refused[] = {
        {"", 0x6700U}, {"00", 0x6700U}, {"00B000", 0x6700U}, {"00B00000", 0x6700U}, {"00B0000001020304", 0x6700U}, {"00B0800010", 0x6A86U}, {"00B0400010", 0x6B00U}, {"00B07FFF01", 0x6B00U},
        {"00A40400", 0x6700U}, {"00A4040007D27600", 0x6700U}, {"00A4040007D2760000850100", 0x6A82U}, {"00A4040006D27600008501", 0x6A82U}, {"00A4000C02E105", 0x6A82U}, {"00A4000C01E1", 0x6A86U},
        {"00A4020C02E104", 0x6A86U}, {"00D6000002AABB", 0x6D00U}, {"0060000000", 0x6D00U}, {"90B0000010", 0x6E00U}};
    for(size_t i = 0; i < sizeof refused / sizeof refused[0]; i++) CHECK(tag_ask(&tag, refused[i].ask, out, &n) == refused[i].status && n == 0U);
    CHECK(tag.selected == TagNdef && vp_tag_answer(&tag, (const uint8_t*)"\x00\xB0\x00\x00\x02", 5U, out, TAG_ANSWER_MAX - 1U) == 0U);
    /* anything at all from a reader: an answer of the right size, never a byte from outside the file */
    for(int it = 0; it < 40000; it++) {
        uint8_t command[24]; const size_t len = rnd() % sizeof command;
        for(size_t i = 0; i < len; i++) command[i] = (uint8_t)rnd();
        if(len > 1U && (it & 3)) { command[0] = 0U; command[1] = (it & 1) ? 0xB0U : 0xA4U; }
        if(len > 2U && (it & 1)) command[2] &= 0x01U;
        const size_t got = vp_tag_answer(&tag, command, len, out, sizeof out);
        CHECK(got >= 2U && got <= sizeof out);
    }
}
