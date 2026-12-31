#include <ctype.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core/vp_cfgtext.h"
#include "core/vp_burst.h"
#include "core/vp_channels.h"
#include "core/vp_config.h"
#include "core/vp_detect.h"
#include "core/vp_history.h"
#include "core/vp_look.h"
#include "core/vp_present.h"
#include "core/vp_siren.h"
#include "core/vp_keys.h"
#include "core/vp_feedback.h"
#include "core/vp_text.h"
#include "core/vp_about.h"
#include "core/vp_lang.h"
#include "core/vp_prefs.h"
#include "core/vp_csvlog.h"
#include "core/vp_nmea.h"
#include "core/vp_safemode.h"
#include "core/vp_settings_nav.h"
#include "core/vp_settings_rows.h"
#include "core/vp_telemetry.h"
#include "core/vp_trace.h"
#include "core/vp_txtrack.h"
#include "core/vp_util.h"
#include "core/vp_datetime.h"
#include "core/vp_watchdog.h"

static int fails = 0;
static long checks = 0;
#define CHECK(cond) do { checks++; if(!(cond)) { fails++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while(0)

static uint32_t rng_state = 12345u;
static uint32_t rnd(void) { rng_state = rng_state * 1664525u + 1013904223u; return rng_state >> 8; }

#include "test_csvlog.inc" /* the session log (CSV, RFC 4180) and the calendar rule of its dates */
#include "test_reader.inc" /* a report of the card in words (Read Reports) */
#include "test_sheet.inc" /* a report as a page for a phone, and the NFC tag that carries it */
#include "test_nmea.inc" /* the NMEA sentences of the GPS */
#include "core/vp_lang_pack.h"
#include "test_langpack.inc" /* the language packs */
#include "test_cc1101.inc" /* the radio chip: headers, status, bands, frequency word, RSSI, preset */
#include "test_safemode.inc" /* the crash breadcrumb: text format, recovery, quarantine */
#include "test_trace.inc" /* the lines of the run trace on the card: format, cut, control characters, limit */
#include "test_baseline.inc" /* the resting level of a channel: the hump measured on the device, a late carrier, a strong signal */
#include "test_lang.inc" /* the two languages, settings.cfg, the rows of the settings list */
#include "test_custom.inc" /* the telemetry, the settings screen, the About accordion, the build in words */
#include "core/vp_melody.h"
#include "core/vp_melody_fmf.h"
#include "test_melody.inc" /* the custom melody: the .csv grammar and limits, the frame of a moment, settings.cfg, the rows */
#include "test_fmf.inc" /* the Flipper Music Format: the notes, the header, the limits, the names */
#include "test_watchdog.inc" /* the continuous carrier watchdog: mute after 12 s, release after 3 s, the table, the wrap */
#include "test_look.inc" /* what one tuning covers, the order of the scan, the search for the channel */
#include "test_burst.inc" /* is there a handset in what was heard: noise, weak handsets, clicks, slots */
#include "test_history.inc" /* the last transmissions, for LEFT / RIGHT of the radar */
#include "test_tdma.inc" /* a burst cannot hide between two turns, and the short looks of the full calibration */

/* ---- the button map (core/vp_keys.c): every key x every press x busy x page, against the specification ---- */
static void test_keys(void) {
    /* what each key does on the free radar, short, held, and while it stays held; the same table is in the list of the keys and in the manuals */
    static const struct { VpKey key; RadarAction brief, held, repeat; } spec[] = {
        {VpKeyUp, RadarActionModePrev, RadarActionShowKeys, RadarActionNone},
        {VpKeyDown, RadarActionModeNext, RadarActionStealthToggle, RadarActionNone},
        {VpKeyLeft, RadarActionHitOlder, RadarActionLevelDown, RadarActionLevelDown},
        {VpKeyRight, RadarActionHitNewer, RadarActionLevelUp, RadarActionLevelUp},
        {VpKeyOk, RadarActionMuteToggle, RadarActionOpenSettings, RadarActionNone},
        {VpKeyBack, RadarActionCalibrateFull, RadarActionNone, RadarActionNone},
    };
    for(size_t i = 0; i < sizeof spec / sizeof spec[0]; i++) for(int busy = 0; busy < 2; busy++) for(VpPage page = VpPageNone; page <= VpPageKeys; page++) {
        const VpKey key = spec[i].key;
        /* while a calibration runs only the mute, Stealth and the list of the keys answer */
#define WHILE_BUSY(a) ((a) == RadarActionMuteToggle || (a) == RadarActionStealthToggle || (a) == RadarActionShowKeys)
        RadarAction brief = (!busy || WHILE_BUSY(spec[i].brief)) ? spec[i].brief : RadarActionNone;
        const RadarAction held = (!busy || WHILE_BUSY(spec[i].held)) ? spec[i].held : RadarActionNone;
        /* the list of the keys: whatever is pressed turns its page and does nothing else. A detection: OK and Back close it, the other keys do
           what they always do, and one that would do nothing closes it too: a short press never goes unanswered */
        if(page == VpPageKeys || (page == VpPageHit && (key == VpKeyOk || key == VpKeyBack || brief == RadarActionNone))) brief = RadarActionTurnPage;
        RadarKeyResult r = vp_radar_key(key, VpPressShort, busy, page);
        CHECK(r.action == brief && r.consumed);
        r = vp_radar_key(key, VpPressLong, busy, page);
        CHECK(r.action == held && r.consumed == (key != VpKeyBack)); /* Back held is left to the dispatcher: the app ends, busy or not, page or not */
        r = vp_radar_key(key, VpPressRepeat, busy, page);
        CHECK(r.action == (busy ? RadarActionNone : spec[i].repeat) && r.consumed);
        r = vp_radar_key(key, VpPressPress, busy, page);
        CHECK(r.action == RadarActionNone && r.consumed == (key != VpKeyBack));
        r = vp_radar_key(key, VpPressRelease, busy, page);
        CHECK(r.action == RadarActionNone && r.consumed == (key != VpKeyBack));
    }
    /* a full calibration has one key, asked for once per press, and none while one runs or a page is open */
    for(int busy = 0; busy < 2; busy++) for(VpPage page = VpPageNone; page <= VpPageKeys; page++) {
        int ways = 0;
        for(int k = 0; k < VpKeyCount; k++) for(int p = 0; p < VpPressCount; p++) if(vp_radar_key((VpKey)k, (VpPress)p, busy, page).action == RadarActionCalibrateFull) ways++;
        CHECK(ways == ((busy || page != VpPageNone) ? 0 : 1));
    }
    /* the list of the keys: the short presses, then the long ones, then the radar. The one of the first start does not make room for an alert */
    static const struct { KeysPage page, next; bool held, yields; } pages[] = {
        {KeysHidden, KeysHidden, false, true}, {KeysShort, KeysLong, false, true}, {KeysLong, KeysHidden, true, true},
        {KeysFirstShort, KeysFirstLong, false, false}, {KeysFirstLong, KeysHidden, true, false}};
    for(size_t i = 0; i < sizeof pages / sizeof pages[0]; i++) {
        CHECK(vp_keys_turn(pages[i].page) == pages[i].next && vp_keys_long(pages[i].page) == pages[i].held && vp_keys_yield(pages[i].page) == pages[i].yields);
    }
}

/* ---- sonar interval and calibration progress ---- */
/* ---- three short OK in a row = Stealth, the mute back to what it was (core/vp_keys.c, vp_ok_taps_step) ---- */
static bool taps(VpOkTaps* t, VpKey key, VpPress press, uint32_t now, bool muted, bool* restore) {
    return vp_ok_taps_step(t, key, press, now, 400U, muted, restore);
}

static void test_ok_taps(void) {
    VpOkTaps t = {0};
    bool restore = true;
    /* three in time: the third answers, with the mute as it was before the first (the first two toggled it twice) */
    CHECK(!taps(&t, VpKeyOk, VpPressShort, 1000U, false, &restore));
    CHECK(!taps(&t, VpKeyOk, VpPressShort, 1300U, true, &restore));
    CHECK(taps(&t, VpKeyOk, VpPressShort, 1700U, false, &restore) && restore == false); /* 400 ms is still in time (inclusive) */
    CHECK(t.count == 0U); /* a fourth press starts a new sequence */
    CHECK(!taps(&t, VpKeyOk, VpPressShort, 1800U, false, &restore));
    /* started muted: the third gives back muted */
    t = (VpOkTaps){0};
    CHECK(!taps(&t, VpKeyOk, VpPressShort, 0U, true, &restore) && !taps(&t, VpKeyOk, VpPressShort, 200U, false, &restore));
    CHECK(taps(&t, VpKeyOk, VpPressShort, 400U, true, &restore) && restore == true);
    /* a gap of 401 ms: the count starts again at that press */
    t = (VpOkTaps){0};
    CHECK(!taps(&t, VpKeyOk, VpPressShort, 0U, false, &restore) && !taps(&t, VpKeyOk, VpPressShort, 200U, true, &restore));
    CHECK(!taps(&t, VpKeyOk, VpPressShort, 601U, false, &restore)); /* 401 after the second: this is the first of a new row */
    CHECK(!taps(&t, VpKeyOk, VpPressShort, 700U, true, &restore));
    CHECK(taps(&t, VpKeyOk, VpPressShort, 800U, false, &restore) && restore == false); /* its own start state: false */
    /* a long OK, or any event of another key, ends the row */
    t = (VpOkTaps){0};
    CHECK(!taps(&t, VpKeyOk, VpPressShort, 0U, false, &restore) && !taps(&t, VpKeyOk, VpPressShort, 100U, true, &restore));
    CHECK(!taps(&t, VpKeyOk, VpPressLong, 150U, false, &restore) && t.count == 0U);
    CHECK(!taps(&t, VpKeyOk, VpPressShort, 200U, false, &restore) && !taps(&t, VpKeyOk, VpPressShort, 250U, true, &restore));
    CHECK(!taps(&t, VpKeyLeft, VpPressShort, 260U, false, &restore) && t.count == 0U);
    CHECK(!taps(&t, VpKeyOk, VpPressShort, 300U, false, &restore) && !taps(&t, VpKeyOk, VpPressShort, 350U, true, &restore));
    CHECK(!taps(&t, VpKeyBack, VpPressPress, 360U, false, &restore) && t.count == 0U); /* even a Press of another key */
    /* Press, Release and Repeat of the OK itself do not end it */
    t = (VpOkTaps){0};
    CHECK(!taps(&t, VpKeyOk, VpPressPress, 0U, false, &restore) && !taps(&t, VpKeyOk, VpPressShort, 10U, false, &restore));
    CHECK(!taps(&t, VpKeyOk, VpPressRelease, 20U, true, &restore) && !taps(&t, VpKeyOk, VpPressShort, 100U, true, &restore));
    CHECK(taps(&t, VpKeyOk, VpPressShort, 200U, false, &restore) && restore == false);
    /* the tick wraps: the unsigned difference holds */
    t = (VpOkTaps){0};
    CHECK(!taps(&t, VpKeyOk, VpPressShort, 0xFFFFFF00U, false, &restore) && !taps(&t, VpKeyOk, VpPressShort, 0xFFFFFFC0U, true, &restore));
    CHECK(taps(&t, VpKeyOk, VpPressShort, 0x40U, false, &restore));
}

static void test_feedback(void) {
    CHECK(vp_sonar_interval_ms(0) == SONAR_START_INTERVAL_MS);
    CHECK(vp_sonar_interval_ms(100) == SONAR_END_INTERVAL_MS);
    CHECK(vp_sonar_interval_ms(255) == SONAR_END_INTERVAL_MS && vp_sonar_interval_ms(101) == SONAR_END_INTERVAL_MS);
    uint32_t prev = vp_sonar_interval_ms(0);
    for(uint32_t p = 1; p <= 255; p++) {
        const uint32_t now = vp_sonar_interval_ms((uint8_t)p);
        CHECK(now <= prev);                                 /* never longer when the progress grows */
        CHECK(now >= SONAR_END_INTERVAL_MS && now <= SONAR_START_INTERVAL_MS && now > 0U);
        if(p <= 100) CHECK(now < prev || prev == SONAR_END_INTERVAL_MS || (SONAR_START_INTERVAL_MS - SONAR_END_INTERVAL_MS) < 100U);
        prev = now;
    }
    CHECK(vp_sonar_interval_ms(50) == SONAR_START_INTERVAL_MS - ((SONAR_START_INTERVAL_MS - SONAR_END_INTERVAL_MS) * 50U) / 100U);
    CHECK(vp_sonar_interval_ms(50) > SONAR_END_INTERVAL_MS && vp_sonar_interval_ms(50) < SONAR_START_INTERVAL_MS);

    /* the plan: a quick run samples every n-th channel, a full run every channel of the three grids + the discovery share (no Custom band) */
    CalibrationPlan quick, full;
    vp_calibration_plan(&quick, false);
    vp_calibration_plan(&full, true);
    CHECK(quick.units[CalPhaseDownlink] == 20U && quick.units[CalPhaseUplink] == 20U && quick.units[CalPhasePmr] == 16U && quick.units[CalPhaseDiscovery] == 0U);
    CHECK(quick.total == 56U);
    CHECK(full.units[CalPhaseDownlink] == 200U && full.units[CalPhaseUplink] == 200U && full.units[CalPhasePmr] == 16U && full.units[CalPhaseDiscovery] == CAL_DISCOVERY_UNITS);
    CHECK(full.total == 200U + 200U + 16U + CAL_DISCOVERY_UNITS);
    CHECK(CAL_FULL_DL_STRIDE == 1U && CAL_FULL_UL_STRIDE == 1U); /* a stride of 5 would measure only 40 of the 200 uplink channels */
    CHECK(CalPhasePmr + 1 == CalPhaseCount); /* PMR is measured last */

    /* progress: starts at 0, never decreases through all phases (discovery included, for any number of candidates),
       reaches 100 only with the last measurement of the last phase that has one */
    const CalibrationPlan* plans[2] = {&quick, &full};
    for(int pi = 0; pi < 2; pi++) {
        const CalibrationPlan* plan = plans[pi];
        const uint32_t last_phase = (uint32_t)CalPhasePmr;
        CHECK(vp_calibration_progress(plan, CalPhaseDownlink, 0, plan->units[CalPhaseDownlink]) == 0U);
        for(uint32_t candidates = 0; candidates <= 40U; candidates += (candidates < 4U ? 1U : 12U)) {
            uint32_t last = 0;
            uint32_t steps = 0;
            for(uint32_t phase = 0; phase < (uint32_t)CalPhaseCount; phase++) {
                const uint32_t of = (phase == (uint32_t)CalPhaseDiscovery) ? candidates : plan->units[phase];
                for(uint32_t done = 0; done <= of; done++) {
                    const uint32_t pct = vp_calibration_progress(plan, (CalPhase)phase, done, of);
                    CHECK(pct >= last && pct <= 100U);
                    if(phase >= last_phase && done == of) CHECK(pct == 100U);
                    else if(phase < last_phase && !(phase == (uint32_t)CalPhaseDiscovery && plan->units[phase] == 0U && of == 0U)) CHECK(pct < 100U);
                    last = pct;
                    steps++;
                }
            }
            CHECK(last == 100U && steps > 0U);
        }
    }
    /* a stage is never silent: the full run's downlink pass moves the bar, the discovery pass moves it, the uplink pass moves it */
    CHECK(vp_calibration_progress(&full, CalPhaseDownlink, 100, 200) > vp_calibration_progress(&full, CalPhaseDownlink, 10, 200));
    CHECK(vp_calibration_progress(&full, CalPhaseDiscovery, 3, 6) > vp_calibration_progress(&full, CalPhaseDiscovery, 0, 6));
    CHECK(vp_calibration_progress(&full, CalPhaseDiscovery, 0, 6) >= vp_calibration_progress(&full, CalPhaseDownlink, 200, 200));
    CHECK(vp_calibration_progress(&full, CalPhaseUplink, 100, 200) > vp_calibration_progress(&full, CalPhaseUplink, 10, 200));
    /* edge cases: done beyond of is clamped, an empty phase counts as complete, an unknown phase is the end */
    CHECK(vp_calibration_progress(&full, CalPhaseUplink, 999, 200) == vp_calibration_progress(&full, CalPhaseUplink, 200, 200));
    CHECK(vp_calibration_progress(&full, CalPhaseDiscovery, 0, 0) == vp_calibration_progress(&full, CalPhaseDiscovery, 5, 5));
    CHECK(vp_calibration_progress(&full, CalPhaseCount, 0, 0) == 100U);
    CalibrationPlan empty; memset(&empty, 0, sizeof empty);
    CHECK(vp_calibration_progress(&empty, CalPhaseDownlink, 3, 3) == 100U);
}

/* ---- UTF-8, ASCII fold, word wrap, About content ---- */
static uint32_t fixed_measure(const char* text, size_t len, void* ctx) {
    (void)text;
    return (uint32_t)(len * *(uint32_t*)ctx); /* a fixed pitch per BYTE is enough: wrap must work on character boundaries */
}
static uint32_t char_measure(const char* text, size_t len, void* ctx) {
    uint32_t chars = 0;
    for(size_t i = 0; i < len; i++) if(((uint8_t)text[i] & 0xC0U) != 0x80U) chars++; /* count characters, not bytes */
    return chars * *(uint32_t*)ctx;
}
static bool is_boundary(const char* text, size_t offset) { return (((uint8_t)text[offset]) & 0xC0U) != 0x80U; }

static void test_text(void) {
    uint32_t cp = 0;
    CHECK(vp_utf8_step("a", 1, &cp) == 1 && cp == 'a');
    CHECK(vp_utf8_step("\xC4\x83", 2, &cp) == 2 && cp == 0x103U);          /* ă */
    CHECK(vp_utf8_step("\xE2\x80\x9E", 3, &cp) == 3 && cp == 0x201EU);     /* „ */
    CHECK(vp_utf8_step("\xF0\x9F\x98\x80", 4, &cp) == 4 && cp == 0x1F600U);
    CHECK(vp_utf8_step("\xC4", 1, &cp) == 1 && cp == 0xFFFDU);             /* truncated */
    CHECK(vp_utf8_step("\x83", 1, &cp) == 1 && cp == 0xFFFDU);             /* stray continuation */
    CHECK(vp_utf8_step("\xC0\x80", 2, &cp) == 1 && cp == 0xFFFDU);         /* overlong */
    CHECK(vp_utf8_step("\xED\xA0\x80", 3, &cp) == 1 && cp == 0xFFFDU);     /* surrogate */
    CHECK(vp_utf8_step("\xF8\x88\x80\x80\x80", 5, &cp) == 1 && cp == 0xFFFDU);
    CHECK(vp_utf8_step("\xE2\x28\xA1", 3, &cp) == 1 && cp == 0xFFFDU);     /* bad continuation */

    char out[64];
    CHECK(vp_ascii_fold("Călin", out, sizeof out) == 5 && !strcmp(out, "Calin"));
    CHECK(!strcmp((vp_ascii_fold("ăâîșțĂÂÎȘȚşţŞŢ", out, sizeof out), out), "aaistAAISTstST"));
    CHECK(!strcmp((vp_ascii_fold("\xE2\x80\x9ETest\xE2\x80\x9D \xE2\x80\x94 \xE2\x80\x99x", out, sizeof out), out), "\"Test\" - 'x"));
    CHECK(!strcmp((vp_ascii_fold("plain ASCII 123", out, sizeof out), out), "plain ASCII 123"));
    CHECK(!strcmp((vp_ascii_fold("\xF0\x9F\x98\x80z\xC3\xA9", out, sizeof out), out), "?z?"));   /* unknown characters become one '?' each */
    CHECK(!strcmp((vp_ascii_fold("\xC4", out, sizeof out), out), "?"));                           /* truncated sequence at the end */
    CHECK(vp_ascii_fold("abcdef", out, 4) == 3 && !strcmp(out, "abc"));                           /* never past the capacity */
    CHECK(vp_ascii_fold("abc", out, 1) == 0 && out[0] == '\0');
    CHECK(vp_ascii_fold("abc", out, 0) == 0);
    CHECK(!strcmp((vp_ascii_fold("", out, sizeof out), out), ""));
    /* a multibyte character that does not fit whole is never half written: the output is plain ASCII at any capacity */
    for(size_t cap = 1; cap < 20; cap++) {
        vp_ascii_fold("Ciocanul lui Călin și ț", out, cap);
        for(size_t i = 0; out[i]; i++) CHECK(((uint8_t)out[i]) < 0x80U);
    }
    /* the brand folds to the name the first row of the settings shows ("De Ciocanul lui Calin", the About accordion) */
    CHECK(!strcmp((vp_ascii_fold("De Ciocanul lui Călin", out, sizeof out), out), vp_settings_label(SettingsItemAbout, VpLanguageRo)));

    /* wrap: fixed pitch 6 px per character, 60 px = 10 characters */
    VpWrapLine lines[16];
    uint32_t pitch = 6;
    const char* text = "the quick brown fox jumps";
    size_t n = vp_wrap_text(text, char_measure, &pitch, 60, lines, 16);
    CHECK(n == 3);
    CHECK(n == 3 && lines[0].len == 9 && !strncmp(text + lines[0].start, "the quick", 9));
    CHECK(n == 3 && lines[1].len == 9 && !strncmp(text + lines[1].start, "brown fox", 9));
    CHECK(n == 3 && lines[2].len == 5 && !strncmp(text + lines[2].start, "jumps", 5));
    CHECK(vp_wrap_text("", char_measure, &pitch, 60, lines, 16) == 0);
    CHECK(vp_wrap_text("   ", char_measure, &pitch, 60, lines, 16) == 0);
    CHECK(vp_wrap_text("a b c", char_measure, &pitch, 60, lines, 0) == 0);
    CHECK(vp_wrap_text("one two three four five six", char_measure, &pitch, 60, lines, 2) == 2);              /* max_lines respected */
    text = "ab\ncd";
    n = vp_wrap_text(text, char_measure, &pitch, 600, lines, 16);
    CHECK(n == 2 && lines[0].len == 2 && lines[1].len == 2);                                                  /* '\n' ends a line */
    /* a word wider than the line is split between characters: 25 characters in 10-character lines */
    text = "abcdefghijklmnopqrstuvwxy";
    n = vp_wrap_text(text, char_measure, &pitch, 60, lines, 16);
    CHECK(n == 3 && lines[0].len == 10 && lines[1].len == 10 && lines[2].len == 5);
    /* a width smaller than one character still makes progress (one character per line) */
    pitch = 20;
    n = vp_wrap_text("abc", char_measure, &pitch, 10, lines, 16);
    CHECK(n == 3 && lines[0].len == 1 && lines[1].len == 1 && lines[2].len == 1);
    /* multibyte text: never split inside a character, every line within the width when it can be */
    pitch = 6;
    const char* ro = "Toate războaiele se bazează pe înșelăciune. Ţ ăăăăăăăăăăăăăăăăăăăă";
    n = vp_wrap_text(ro, char_measure, &pitch, 60, lines, 16);
    CHECK(n >= 6);
    size_t covered = 0;
    for(size_t i = 0; i < n; i++) {
        CHECK(is_boundary(ro, lines[i].start) && is_boundary(ro, lines[i].start + lines[i].len));
        CHECK(char_measure(ro + lines[i].start, lines[i].len, &pitch) <= 60U);
        CHECK(lines[i].len > 0);
        CHECK(lines[i].start >= covered);                      /* in order, no overlap */
        covered = (size_t)lines[i].start + lines[i].len;
    }
    CHECK(covered == strlen(ro));                              /* nothing lost at the end */
    /* the same for a byte measure (a byte measure may cut a character in two if the wrap did not step by characters) */
    pitch = 4;
    for(uint32_t width = 3; width < 60; width++) {      /* odd and even widths: 5 bytes would be two and a half letters */
        const char* word = "ăăăăăăăăăăăăăăăăăăăă";
        n = vp_wrap_text(word, fixed_measure, &pitch, width, lines, 16);
        size_t sum = 0;
        for(size_t i = 0; i < n; i++) {
            CHECK(is_boundary(word, lines[i].start) && is_boundary(word, (size_t)lines[i].start + lines[i].len));
            CHECK(lines[i].len >= 2 && (lines[i].len % 2U) == 0U);        /* whole letters only */
            CHECK(width < 8U || fixed_measure(word + lines[i].start, lines[i].len, &pitch) <= width);
            sum += lines[i].len;
        }
        CHECK(sum == strlen(word) || n == 16U);
    }
    /* invalid UTF-8 never loops or runs past the end */
    n = vp_wrap_text("\xC4\xC4\xC4 \x83\x83 \xE2\x80", char_measure, &pitch, 25, lines, 16);
    CHECK(n >= 1);
    /* property: random printable text, every line fits, order kept, nothing lost but spaces */
    uint32_t seed = 12345U;
    for(int round = 0; round < 300; round++) {
        char buf[200]; size_t len = 0;
        const size_t want = 1U + (seed % 150U);
        for(size_t i = 0; i < want && len < sizeof buf - 3; i++) {
            seed = seed * 1664525U + 1013904223U;
            const uint32_t pick = (seed >> 16) % 12U;
            if(pick == 0) buf[len++] = ' ';
            else if(pick == 1) { buf[len++] = (char)0xC4; buf[len++] = (char)0x83; }
            else buf[len++] = (char)('a' + (seed >> 8) % 26U);
        }
        buf[len] = '\0';
        pitch = 5;
        const uint32_t width = 20U + (seed % 100U);
        VpWrapLine many[64];
        const size_t count = vp_wrap_text(buf, char_measure, &pitch, width, many, 64);
        size_t pos = 0; size_t nonspace = 0, kept = 0;
        for(size_t i = 0; i < len; i++) if(buf[i] != ' ') nonspace++;
        for(size_t i = 0; i < count; i++) {
            CHECK(many[i].len > 0 && many[i].start >= pos);
            CHECK(is_boundary(buf, many[i].start) && is_boundary(buf, (size_t)many[i].start + many[i].len));
            CHECK(char_measure(buf + many[i].start, many[i].len, &pitch) <= width || char_measure(buf + many[i].start, many[i].len, &pitch) == pitch);
            CHECK(buf[many[i].start] != ' ');                  /* no leading space */
            for(size_t k = 0; k < many[i].len; k++) if(buf[many[i].start + k] != ' ') kept++;
            pos = (size_t)many[i].start + many[i].len;
        }
        CHECK(kept == nonspace || count == 64U);               /* all non-space characters are on some line */
    }
}

static void test_about(void) {
    /* the owner's data is in: brand, name, e-mail, website (shown in the About accordion, core/vp_about.c) */
    CHECK(!strcmp(ABOUT_EMAIL, "c4talin+flipper\n@googlemail.com") && !strcmp(ABOUT_SITE, "tulceni.ro") && !strcmp(ABOUT_AUTHOR_NAME, "Călin Cătălin Alexandru"));
    CHECK(!strcmp(ABOUT_BIO_HEADING, "DESPRE MINE"));
    /* the owner's own words, as given (the biography without the "[span_N]" markers of the pasted text) */
    CHECK(!strcmp(ABOUT_BIO,
                  "Arhitect de sisteme, programator autodidact și specialist în rețelistică, securitate IT și spectrul RF. "
                  "20+ ani de experiență pe cod curat (C, C++, Python, PHP, JS) și soluții autonome. "
                  "Mă interesează exclusiv arhitectura din fundal și mecanismele ascunse, nu interfețele grafice."));
    CHECK(!strcmp(ABOUT_STATUS, "Single. Caut o prietenă (sau prietene) pentru o relație relaxată de prietenie cu beneficii."));
    CHECK(strstr(ABOUT_BIO, "span") == NULL && strstr(ABOUT_BIO, "[") == NULL && strstr(ABOUT_BIO, "start_") == NULL);
    /* One page, Romanian, in every language (the English page is gone: core/vp_about.h) */
    /* every text folds to pure ASCII and fits the block buffer of the screen (320 bytes, terminator included) */
    char folded[400];
    const char* const texts[] = {ABOUT_AUTHOR_NAME, ABOUT_EMAIL_PREFIX ABOUT_EMAIL, ABOUT_SITE_PREFIX ABOUT_SITE, ABOUT_BIO_HEADING,
                                 ABOUT_BIO, ABOUT_STATUS_HEADING, ABOUT_STATUS, ABOUT_QUOTE, ABOUT_QUOTE_SOURCE};
    for(size_t i = 0; i < sizeof texts / sizeof texts[0]; i++) {
        const size_t len = vp_ascii_fold(texts[i], folded, sizeof folded);
        CHECK(len < 320U && len == strlen(folded));
        for(size_t k = 0; k < len; k++) CHECK(((unsigned char)folded[k]) < 0x80U && folded[k] != '?');
    }
    /* the attribution names the author of the quotation and says it is an adaptation */
    CHECK(strstr(ABOUT_QUOTE_SOURCE, "Sun Tzu") && strstr(ABOUT_QUOTE_SOURCE, "cap. I") && strstr(ABOUT_QUOTE_SOURCE, "adaptare"));
    CHECK(strstr(ABOUT_QUOTE, "Toate") && strstr(ABOUT_QUOTE, "înșelăciune"));
    CHECK(sizeof(ABOUT_EMAIL_PREFIX ABOUT_EMAIL) <= 80U && sizeof(ABOUT_SITE_PREFIX ABOUT_SITE) <= 160U);
}

/* ---- no data band: every TETRA uplink is VOICE ---- */
static void test_no_data_band(void) {
    for(uint32_t i = 0; i < CHANNEL_COUNT; i++) {
        const uint32_t f = vp_channel_frequency(KindUplink, i);
        CHECK(vp_signal_class(KindUplink, f) == SignalVoice && vp_hit_band(KindUplink, f) == VpHitTetraUl && vp_tx_lane(KindUplink, f) == VpTxLaneTetra);
    }
    CHECK(vp_signal_class(KindDownlink, 394012500UL) == SignalVoice && vp_signal_class(KindPmr, 446006250UL) == SignalPmr);
}

/* ---- one transmission = one alert (core/vp_txtrack.c) ---- */
static VpTxSession tx_before; /* what the last tx_win() put an end to (anchor_hz 0: nothing) */
static VpTxVerdict tx_win(VpTxTrack* t, ChannelKind kind, uint32_t freq, bool above, bool confirmed, bool repeat, int32_t peak, uint32_t now) {
    const ChannelPick p = {.freq = freq, .kind = kind, .index = 0U};
    const VpTxWindow w = {.above = above, .confirmed = confirmed, .repeat = repeat, .peak_dbm = peak};
    const VpTxSpans sp = {.hang_ticks = TX_HANG_MS, .guard_ticks = TX_POST_GUARD_MS};
    return vp_tx_window(t, &p, &w, now, &sp, &tx_before);
}
static bool tx_exp(VpTxTrack* t, VpTxLane lane, uint32_t now, VpTxSession* out) {
    const VpTxSpans sp = {.hang_ticks = TX_HANG_MS, .guard_ticks = TX_POST_GUARD_MS};
    return vp_tx_expire(t, lane, now, &sp, out);
}
static void test_txtrack(void) {
    VpTxTrack t; memset(&t, 0x5A, sizeof t); vp_tx_reset(&t);
    VpTxSession e;
    for(int l = 0; l < (int)VpTxLaneCount; l++) CHECK(vp_tx_session(&t, (VpTxLane)l) == NULL && !tx_exp(&t, (VpTxLane)l, 99999U, &e));
    CHECK(vp_tx_lane(KindDownlink, 391012500UL) == VpTxLaneCount && vp_tx_lane(KindPmr, 446006250UL) == VpTxLanePmr);
    /* the bands of a mode: HYBRID scans both, the others one; a lane that does not exist is scanned by none */
    CHECK(vp_tx_lane_scanned(VpTxLaneTetra, ModeHybrid) && vp_tx_lane_scanned(VpTxLanePmr, ModeHybrid) && !vp_tx_lane_scanned(VpTxLaneCount, ModeHybrid));
    CHECK(vp_tx_lane_scanned(VpTxLaneTetra, ModeMonitorUl) && !vp_tx_lane_scanned(VpTxLanePmr, ModeMonitorUl) && !vp_tx_lane_scanned(VpTxLaneCount, ModeMonitorUl));
    CHECK(!vp_tx_lane_scanned(VpTxLaneTetra, ModePmr) && vp_tx_lane_scanned(VpTxLanePmr, ModePmr) && !vp_tx_lane_scanned(VpTxLaneCount, ModePmr));
    CHECK(vp_tx_lane((ChannelKind)77, 1U) == VpTxLaneCount && vp_tx_session(&t, VpTxLaneCount) == NULL && !tx_exp(&t, VpTxLaneCount, 1U, &e));
    /* windows above a threshold without a confirmation start nothing */
    CHECK(tx_win(&t, KindUplink, 381387500UL, true, false, false, -80, 100U) == VpTxNone && vp_tx_session(&t, VpTxLaneTetra) == NULL);
    /* the PTT (the user's case): CH56 confirms, its neighbours and the far channels the overload lights confirm too, TDMA gaps let
       CH56 drop and confirm again, the detector re-alerts: ONE new transmission, everything else is the same one */
    CHECK(tx_win(&t, KindUplink, 381387500UL, true, true, false, -70, 1000U) == VpTxNew);
    const VpTxSession* s = vp_tx_session(&t, VpTxLaneTetra);
    CHECK(s != NULL && s->center.freq == 381387500UL && s->anchor_hz == 381387500UL && s->peak_dbm == -70 && s->start_tick == 1000U);
    uint32_t news = 1;
    for(uint32_t ms = 1010U; ms < 4000U; ms += 10U) {
        const uint32_t ch = 381287500UL + 25000UL * ((ms / 10U) % 9U); /* CH52 .. CH60, every one weaker than CH56 */
        const int32_t pk = (ch == 381387500UL) ? -70 : -78;
        const bool gap = ((ms / 10U) % 6U) == 0U; /* a TDMA gap now and then */
        const VpTxVerdict v = tx_win(&t, KindUplink, ch, !gap, !gap && ((ms / 10U) % 3U) == 0U, false, pk, ms);
        if(v == VpTxNew) news++;
        CHECK(v != VpTxMoved && v != VpTxLouder);
        CHECK(!tx_exp(&t, VpTxLaneTetra, ms, &e));
    }
    CHECK(news == 1U && vp_tx_session(&t, VpTxLaneTetra)->center.freq == 381387500UL);
    /* a re-alert of the anchor is a "Still active"; of another channel, nothing; a first confirmation of the anchor again, nothing */
    CHECK(tx_win(&t, KindUplink, 381387500UL, true, true, true, -71, 4000U) == VpTxRepeat);
    CHECK(tx_win(&t, KindUplink, 381412500UL, true, true, true, -79, 4010U) == VpTxNone);
    CHECK(tx_win(&t, KindUplink, 381387500UL, true, true, false, -71, 4020U) == VpTxNone);
    /* the PTT is released: the anchor is quiet, nothing above in the band; the end is told once, TX_HANG_MS + TX_POST_GUARD_MS after the last
       thing that was heard, and that is where the transmission ends */
    const uint32_t over = TX_HANG_MS + TX_POST_GUARD_MS;
    CHECK(tx_win(&t, KindUplink, 381387500UL, false, false, false, -104, 4100U) == VpTxNone);
    CHECK(!tx_exp(&t, VpTxLaneTetra, 4020U + over - 1U, &e));
    CHECK(tx_exp(&t, VpTxLaneTetra, 4020U + over, &e) && !e.active && e.center.freq == 381387500UL && e.peak_dbm == -70);
    CHECK(e.start_tick == 1000U && e.last_seen_tick == 4020U && vp_tx_session(&t, VpTxLaneTetra) == NULL);
    CHECK(!tx_exp(&t, VpTxLaneTetra, 19000U, &e)); /* said once */
    /* a breath between two presses, longer than the hang and shorter than both: the same handset (or a look beside its own) goes on, with its
       first start and one end */
    CHECK(tx_win(&t, KindUplink, 381387500UL, true, true, false, -75, 20000U) == VpTxNew && tx_win(&t, KindUplink, 381387500UL, false, false, false, -104, 20100U) == VpTxNone);
    CHECK(tx_win(&t, KindUplink, 381412500UL, true, true, false, -75, 20000U + over - 1U) == VpTxNone && tx_before.anchor_hz == 0U);
    CHECK(vp_tx_session(&t, VpTxLaneTetra)->start_tick == 20000U && vp_tx_session(&t, VpTxLaneTetra)->last_seen_tick == 20000U + over - 1U);
    /* another handset 625 kHz away: while the first one is still talking (or only just stopped) it is taken for its overload, whatever it
       confirms; once the hang has passed it does not keep the first one alive, and its confirmation is a new alert that ends the first one */
    CHECK(tx_win(&t, KindUplink, 381387500UL, false, false, false, -104, 23000U) == VpTxNone);
    const uint32_t last = 20000U + over - 1U;
    CHECK(tx_win(&t, KindUplink, 382012500UL, true, true, false, -75, last + TX_HANG_MS - 1U) == VpTxNone && tx_before.anchor_hz == 0U);
    const uint32_t seen = last + TX_HANG_MS - 1U;
    CHECK(tx_win(&t, KindUplink, 382012500UL, true, false, false, -75, seen + TX_HANG_MS) == VpTxNone); /* not confirmed yet */
    CHECK(tx_win(&t, KindUplink, 382012500UL, true, true, true, -75, seen + TX_HANG_MS + 1U) == VpTxNone); /* a re-alert begins nothing */
    CHECK(vp_tx_session(&t, VpTxLaneTetra)->last_seen_tick == seen);
    CHECK(tx_win(&t, KindUplink, 382012500UL, true, true, false, -74, seen + TX_HANG_MS + 60U) == VpTxNew);
    CHECK(tx_before.anchor_hz == 381387500UL && !tx_before.active && tx_before.start_tick == 20000U && tx_before.last_seen_tick == seen && tx_before.peak_dbm == -75);
    s = vp_tx_session(&t, VpTxLaneTetra);
    CHECK(s->center.freq == 382012500UL && s->start_tick == seen + TX_HANG_MS + 60U && s->peak_dbm == -74);
    CHECK(tx_win(&t, KindUplink, 382012500UL, false, false, false, -104, seen + TX_HANG_MS + 90U) == VpTxNone && tx_before.anchor_hz == 0U && tx_exp(&t, VpTxLaneTetra, seen + TX_HANG_MS + 60U + over, &e));
    CHECK(tx_win(&t, KindUplink, 382012500UL, true, true, false, -75, seen + 20000U) == VpTxNew && tx_before.anchor_hz == 0U); /* nothing was waiting */
    /* a re-alert of a channel active since before (its transmission ended by a mute) never starts one */
    vp_tx_reset(&t);
    CHECK(tx_win(&t, KindUplink, 381012500UL, true, true, true, -70, 100U) == VpTxNone && vp_tx_session(&t, VpTxLaneTetra) == NULL);
    /* the centre moves to a window TX_RECENTER_DB stronger (the real carrier), not to one a little stronger */
    CHECK(tx_win(&t, KindPmr, 446068750UL, true, true, false, -70, 100U) == VpTxNew);
    CHECK(tx_win(&t, KindPmr, 446081250UL, true, false, false, -70 + TX_RECENTER_DB - 1, 110U) == VpTxNone && vp_tx_session(&t, VpTxLanePmr)->center.freq == 446068750UL);
    CHECK(tx_win(&t, KindPmr, 446093750UL, true, false, false, -70 + TX_RECENTER_DB, 120U) == VpTxMoved);
    s = vp_tx_session(&t, VpTxLanePmr);
    CHECK(s->center.freq == 446093750UL && s->anchor_hz == 446093750UL && s->peak_dbm == -70 + TX_RECENTER_DB);
    /* the same place, clearly louder (the handset comes closer): no move, its channel is known; a little louder only raises the peak */
    CHECK(tx_win(&t, KindPmr, 446093750UL, true, false, false, -60, 122U) == VpTxLouder && s->peak_dbm == -60 && s->center.freq == 446093750UL && s->anchor_hz == 446093750UL);
    CHECK(tx_win(&t, KindPmr, 446093750UL, true, false, false, -59, 124U) == VpTxNone && s->peak_dbm == -59);
    /* bands are independent: a PMR transmission does not hide a TETRA one */
    CHECK(tx_win(&t, KindUplink, 381012500UL, true, true, false, -80, 130U) == VpTxNew);
    /* the worker found out the channel: it is the centre, the anchor stays, the end is judged on it */
    { const ChannelPick n = {.freq = 381037500UL, .kind = KindUplink, .index = 1U}; vp_tx_center(&t, &n); }
    s = vp_tx_session(&t, VpTxLaneTetra);
    CHECK(s->center.freq == 381037500UL && s->center.index == 1U && s->anchor_hz == 381012500UL && s->peak_dbm == -80);
    CHECK(tx_win(&t, KindUplink, 381012500UL, false, false, false, -104, 200U) == VpTxNone && tx_exp(&t, VpTxLaneTetra, 130U + over, &e) && e.center.freq == 381037500UL);
    { const ChannelPick n = {.freq = 381062500UL, .kind = KindUplink, .index = 0U}; vp_tx_center(&t, &n); } /* no transmission on: nothing */
    CHECK(vp_tx_session(&t, VpTxLaneTetra) == NULL);
    /* an anchor never measured quiet never ends (it was not seen to end): the mode change resets the tracker instead */
    CHECK(tx_win(&t, KindUplink, 381012500UL, true, true, false, -80, 5000000U) == VpTxNew);
    CHECK(!tx_exp(&t, VpTxLaneTetra, 9999999U, &e) && vp_tx_session(&t, VpTxLaneTetra) != NULL);
    /* the watchdog mutes the centre or the anchor: the transmission ends now, once; another channel of the band: nothing */
    { const ChannelPick other = {.freq = 381062500UL, .kind = KindUplink, .index = 1U}, own = {.freq = 381012500UL, .kind = KindUplink, .index = 0U};
      CHECK(!vp_tx_end_channel(&t, &other, &e) && vp_tx_end_channel(&t, &own, &e) && e.start_tick == 5000000U && !vp_tx_end_channel(&t, &own, &e)); }
    { const ChannelPick dl = {.freq = 391012500UL, .kind = KindDownlink, .index = 0U}; CHECK(!vp_tx_end_channel(&t, &dl, &e)); }
    /* the scan stops following the band (mode change, reset, end of the worker): the live transmission ends now, once; none live: nothing */
    CHECK(tx_win(&t, KindUplink, 381012500UL, true, true, false, -80, 6000000U) == VpTxNew);
    CHECK(vp_tx_finish(&t, VpTxLaneTetra, &e) && e.start_tick == 6000000U && !vp_tx_finish(&t, VpTxLaneTetra, &e) && !vp_tx_finish(&t, VpTxLaneCount, &e));
    /* a downlink is never followed: every confirmation stands alone */
    CHECK(tx_win(&t, KindDownlink, 391012500UL, true, true, false, -70, 1U) == VpTxNew && tx_win(&t, KindDownlink, 391012500UL, true, false, false, -70, 2U) == VpTxNone);
    /* the peak is clamped to the dBm range; the ticks wrap */
    vp_tx_reset(&t);
    CHECK(tx_win(&t, KindPmr, 446006250UL, true, true, false, -100000, 0xFFFFFF00U) == VpTxNew && vp_tx_session(&t, VpTxLanePmr)->peak_dbm == RSSI_MIN_DBM);
    CHECK(tx_win(&t, KindPmr, 446006250UL, false, false, false, -110, 0xFFFFFF10U) == VpTxNone && !tx_exp(&t, VpTxLanePmr, 0xFFFFFF00U + over - 1U, &e));
    CHECK(tx_exp(&t, VpTxLanePmr, 0xFFFFFF00U + over, &e) && e.last_seen_tick == 0xFFFFFF00U);
    /* random windows: the invariants hold, at most one transmission per band, a verdict New only on a first confirmation, and as many ends as
       beginnings: every "Alert" line of the report gets its "Activity ended" */
    vp_tx_reset(&t);
    uint32_t begun = 0U, ends = 0U;
    for(uint32_t i = 0; i < 200000U; i++) {
        const ChannelKind k = (rnd() & 1U) ? KindPmr : KindUplink;
        const uint32_t f = (k == KindPmr) ? vp_pmr_channel(rnd() % 16U) : vp_channel_frequency(KindUplink, ((rnd() % 4U) * 60U) + (rnd() % 5U));
        const uint32_t now = i * 7U;
        const bool busy = (now % 4500U) < ((((now / 4500U) % 2U) == 0U) ? 2500U : 1400U); /* people who talk, with pauses of 2.0 and 3.1 s */
        const bool above = busy && (rnd() % 3U) != 0U, conf = above && (rnd() % 4U) == 0U, rep = (rnd() % 2U) == 0U;
        const VpTxVerdict v = tx_win(&t, k, f, above, conf, rep, -110 + (int32_t)(rnd() % 60U), now);
        if(v == VpTxNew) { CHECK(conf && !rep); begun++; }
        if(tx_before.anchor_hz != 0U) { CHECK(v == VpTxNew); ends++; }
        if(v == VpTxRepeat) CHECK(conf && rep);
        for(int l = 0; l < (int)VpTxLaneCount; l++) {
            const VpTxSession* x = vp_tx_session(&t, (VpTxLane)l);
            if(x != NULL) CHECK(x->peak_dbm >= RSSI_MIN_DBM && x->peak_dbm <= RSSI_MAX_DBM && vp_tx_lane(x->center.kind, x->center.freq) == (VpTxLane)l);
            if(tx_exp(&t, (VpTxLane)l, now, &e)) ends++;
        }
    }
    for(int l = 0; l < (int)VpTxLaneCount; l++) if(vp_tx_finish(&t, (VpTxLane)l, &e)) ends++;
    CHECK(begun > 200U && begun == ends);
}

/* ---- Task D: the siren sound as a pure function of time (core/vp_siren.c) ---- */
static void test_siren(void) {
    /* levels */
    /* the names of the levels are texts of core/vp_lang.c (test_lang.inc) */
    CHECK(vp_siren_level_permille(SirenOff) == 0U && vp_siren_level_permille(SirenLow) == 450U && vp_siren_level_permille(SirenMid) == 700U && vp_siren_level_permille(SirenHigh) == 1000U);
    CHECK(vp_siren_level_permille(SirenLevelCount) == 0U && vp_siren_level_permille((SirenLevel)99) == 0U);
    CHECK(vp_siren_level_from_index(0) == SirenOff && vp_siren_level_from_index(3) == SirenHigh && vp_siren_level_from_index(4) == SirenHigh && vp_siren_level_from_index(0xFFFFFFFFu) == SirenHigh);
    CHECK(SIREN_LEVEL_DEFAULT == SirenMid);

    /* the glide: one octave, exponential, monotonic, within one Hz of the exact curve, clamped */
    CHECK(vp_siren_glide_hz(0) == 1600U && vp_siren_glide_hz(SIREN_SWEEP_MS) == 3200U && vp_siren_glide_hz(SIREN_SWEEP_MS + 1U) == 3200U && vp_siren_glide_hz(0xFFFFFFFFu) == 3200U);
    uint32_t prev = 0;
    for(uint32_t pos = 0; pos <= SIREN_SWEEP_MS; pos++) {
        const uint32_t hz = vp_siren_glide_hz(pos);
        const double exact = 1600.0 * pow(2.0, (double)pos / (double)SIREN_SWEEP_MS);
        CHECK(hz >= prev && fabs((double)hz - exact) <= 1.0);
        prev = hz;
    }
    CHECK(vp_siren_glide_hz(150) > 2200U && vp_siren_glide_hz(150) < 2300U);     /* the middle of an octave is 1600 * sqrt(2) = 2263 Hz */

    /* the alert siren, every millisecond, every level */
    for(int lv = 0; lv < (int)SirenLevelCount; lv++) {
        const SirenLevel level = (SirenLevel)lv;
        const uint32_t cap = vp_siren_level_permille(level);
        uint32_t starts = 0, sound_ms = 0, last_freq = 0, last_vol = 0; bool was_sound = false;
        for(uint32_t tm = 0; tm <= ALERT_SEQUENCE_MS + 200U; tm++) {
            SirenFrame f; f.sound = true; f.freq_hz = 7; f.volume_permille = 7;
            const bool more = vp_siren_frame(tm, level, &f);
            CHECK(more == (tm < ALERT_SEQUENCE_MS));
            if(!more) { CHECK(!f.sound && f.volume_permille == 0U); continue; }
            const uint32_t within = tm % SIREN_YELP_MS;
            if(f.sound) {
                CHECK(f.volume_permille >= 1U && f.volume_permille <= cap && cap > 0U);
                CHECK(f.freq_hz >= SIREN_FREQ_LOW_HZ && f.freq_hz <= SIREN_FREQ_HIGH_HZ);
                CHECK(within > 0U && within < SIREN_SWEEP_MS);                  /* no sound in the pause, none at the very first ms */
                CHECK(f.freq_hz == vp_siren_glide_hz(within - (within % SIREN_STEP_MS)));   /* held for SIREN_STEP_MS */
                if(within >= SIREN_ATTACK_MS && within <= SIREN_SWEEP_MS - SIREN_RELEASE_MS) CHECK(f.volume_permille == cap);   /* the plateau */
                if(was_sound && within > 0U) { CHECK(f.freq_hz >= last_freq); }  /* the glide only rises */
                /* no click: the volume never jumps more than one fade slope per ms (+1 for rounding) */
                const uint32_t slope = cap * 1000U / ((SIREN_ATTACK_MS < SIREN_RELEASE_MS ? SIREN_ATTACK_MS : SIREN_RELEASE_MS) * 1000U) + 1U;
                if(was_sound) CHECK((f.volume_permille > last_vol ? f.volume_permille - last_vol : last_vol - f.volume_permille) <= slope);
                else CHECK(f.volume_permille <= slope);                          /* the first sound of a whoop starts at ~0 */
                if(!was_sound) starts++;
                sound_ms++; last_freq = f.freq_hz; last_vol = f.volume_permille;
            } else {
                CHECK(f.volume_permille == 0U);
                if(was_sound) CHECK(last_vol <= cap * 1000U / (SIREN_RELEASE_MS * 1000U) + 1U);   /* the last sound of a whoop is at the end of the fade */
            }
            if(within >= SIREN_SWEEP_MS) CHECK(!f.sound);                        /* the pause */
            if(tm % SIREN_YELP_MS == 0U) CHECK(!f.sound);                        /* every whoop starts silent */
            was_sound = f.sound;
        }
        if(level == SirenOff) CHECK(starts == 0U && sound_ms == 0U);
        else { CHECK(starts == SIREN_YELPS); CHECK(sound_ms >= SIREN_YELPS * (SIREN_SWEEP_MS - 2U) && sound_ms <= SIREN_YELPS * SIREN_SWEEP_MS); }
        /* the three whoops are the same sound */
        for(uint32_t tm = 0; tm < SIREN_YELP_MS; tm++) {
            SirenFrame a, b, c; vp_siren_frame(tm, level, &a); vp_siren_frame(tm + SIREN_YELP_MS, level, &b); vp_siren_frame(tm + 2U * SIREN_YELP_MS, level, &c);
            CHECK(a.sound == b.sound && b.sound == c.sound && a.freq_hz == b.freq_hz && b.freq_hz == c.freq_hz && a.volume_permille == b.volume_permille && b.volume_permille == c.volume_permille);
        }
    }

    /* an out-of-range level is silent (never a wild volume) */
    { SirenFrame f; CHECK(vp_siren_frame(100, (SirenLevel)99, &f) && !f.sound); CHECK(vp_siren_frame(100, SirenLevelCount, &f) && !f.sound); }

    /* the preview is the first whoop, then stops; shorter than the alert */
    for(int lv = 1; lv < (int)SirenLevelCount; lv++) {
        for(uint32_t tm = 0; tm <= SIREN_PREVIEW_MS + 50U; tm++) {
            SirenFrame a, b; const bool more_a = vp_siren_preview_frame(tm, (SirenLevel)lv, &a); const bool more_b = vp_siren_frame(tm, (SirenLevel)lv, &b);
            CHECK(more_a == (tm < SIREN_PREVIEW_MS) && more_b);
            if(more_a) CHECK(a.sound == b.sound && a.freq_hz == b.freq_hz && a.volume_permille == b.volume_permille); else CHECK(!a.sound);
        }
    }
    CHECK(SIREN_PREVIEW_MS < ALERT_SEQUENCE_MS);
}

int main(void) {
    test_keys();
    test_ok_taps();
    test_feedback();
    test_text();
    test_about();
    test_siren();
    test_no_data_band();
    test_txtrack();
    test_datetime_valid();
    test_csvlog();
    test_reader();
    test_sheet();
    test_tag();
    test_nmea();
    test_langpack();
    test_cc1101();
    test_safemode();
    test_trace();
    test_baseline();
    test_lang();
    test_custom();
    test_watchdog();
    test_tdma();
    test_peaks_group();
    test_melody();
    test_fmf();
    /* ---- grid ---- */
    CHECK(CHANNEL_COUNT == 200UL);
    CHECK(vp_scan_channel_downlink(0) == 390012500UL);
    CHECK(vp_scan_channel_downlink(199) == 394987500UL);
    CHECK(vp_scan_channel_downlink(200) == 390012500UL);
    for(uint32_t i = 0; i < 200; i++) {
        uint32_t dl = vp_scan_channel_downlink(i);
        CHECK(dl >= DOWNLINK_START && dl <= DOWNLINK_END);
        CHECK(vp_uplink_is_valid(dl - UPLINK_OFFSET));
        CHECK(vp_channel_frequency(KindDownlink, i) == dl);
        CHECK(vp_channel_frequency(KindUplink, i) == dl - UPLINK_OFFSET);
    }
    CHECK(vp_channel_count(KindDownlink) == 200U && vp_channel_count(KindUplink) == 200U && vp_channel_count(KindPmr) == 16U);
    CHECK(!vp_uplink_is_valid(380000000UL) && !vp_uplink_is_valid(380025000UL) && !vp_uplink_is_valid(0) && !vp_uplink_is_valid(0xFFFFFFFFu));
    CHECK(!vp_uplink_is_valid(394987500UL));

    /* ---- PMR446 ---- */
    CHECK(vp_pmr_channel(0) == 446006250UL);
    CHECK(vp_pmr_channel(1) == 446018750UL);
    CHECK(vp_pmr_channel(15) == 446193750UL);
    CHECK(vp_pmr_channel(16) == 446006250UL);
    CHECK(vp_channel_frequency(KindPmr, 7) == 446093750UL);

    /* ---- list ---- */
    FrequencyList L; vp_frequency_list_clear(&L);
    CHECK(vp_frequency_list_add(&L, 380012500UL));
    CHECK(!vp_frequency_list_add(&L, 380012500UL));
    CHECK(!vp_frequency_list_add(&L, 380012501UL));
    CHECK(!vp_frequency_list_add(&L, 390012500UL));
    CHECK(L.count == 1 && vp_frequency_list_contains(&L, 380012500UL) && !vp_frequency_list_contains(&L, 380037500UL));
    vp_frequency_list_clear(&L);
    for(uint32_t i = 0; i < 200; i++) CHECK(vp_frequency_list_add(&L, vp_channel_frequency(KindUplink, i)));
    CHECK(L.count == 200);
    CHECK(!vp_frequency_list_add(&L, vp_channel_frequency(KindUplink, 0)));

    /* ---- modes: HYBRID, MONITOR_UL ("Tetra"), PMR, in this order, no wrap; every start in HYBRID (the Custom mode is gone) ---- */
    CHECK(ModeHybrid == 0 && ModeMonitorUl == 1 && ModePmr == 2 && ModeCount == 3 && MODE_AT_START == ModeHybrid);
    CHECK(vp_mode_next(ModeHybrid) == ModeMonitorUl && vp_mode_next(ModeMonitorUl) == ModePmr);
    CHECK(vp_mode_next(ModePmr) == ModePmr && vp_mode_prev(ModeHybrid) == ModeHybrid); /* DOWN on the last / UP on the first mode do nothing */
    CHECK(vp_mode_prev(ModePmr) == ModeMonitorUl && vp_mode_prev(ModeMonitorUl) == ModeHybrid);
    {   AppMode m = ModeHybrid;
        for(int i = 0; i < 10; i++) m = vp_mode_next(m);
        CHECK(m == ModePmr);                          /* many DOWN presses end at the last mode, never back at the start */
        for(int i = 0; i < 10; i++) m = vp_mode_prev(m);
        CHECK(m == ModeHybrid); }                     /* many UP presses end at HYBRID */
    CHECK(vp_mode_next((AppMode)99) == MODE_AT_START && vp_mode_prev((AppMode)99) == MODE_AT_START && vp_mode_next(ModeCount) == MODE_AT_START); /* not a mode */
    CHECK(vp_mode_prev(vp_mode_next(ModeMonitorUl)) == ModeMonitorUl && vp_mode_next(vp_mode_prev(ModeMonitorUl)) == ModeMonitorUl);
    for(int i = 0; i < ModeCount; i++) CHECK(strcmp(vp_mode_name((AppMode)i), "?") != 0);
    CHECK(!strcmp(vp_mode_name(ModeHybrid), "HYBRID") && !strcmp(vp_mode_name(ModeMonitorUl), "MONITOR_UL") && !strcmp(vp_mode_name(ModePmr), "PMR"));
    CHECK(strcmp(vp_mode_name((AppMode)99), "?") == 0);
    /* the screens name the modes in core/vp_lang.c (test_lang.inc); vp_mode_name is the fixed English name of the logs */
    CHECK(vp_window_ms_for_kind(KindUplink) == 52U && vp_window_ms_for_kind(KindPmr) == 6U && vp_window_ms_for_kind(KindDownlink) == 16U);

    test_looks();
    test_visiting_order();
    test_search();
    test_burst();
    test_history();

    /* ---- thresholds ---- */
    CHECK(vp_threshold_high_dbm(ThresholdAuto, -100, 14, 0) == -94);
    CHECK(vp_threshold_high_dbm(ThresholdAuto, -100, 17, 0) == -97);
    CHECK(vp_threshold_high_dbm(ThresholdAuto, -100, 0, 0) == -80);
    CHECK(vp_threshold_high_dbm(ThresholdAuto, -100, 255, 0) == -97);     /* sens clamped */
    CHECK(vp_threshold_high_dbm(ThresholdAuto, -300, 14, 0) == -125 + 6); /* floor clamped */
    CHECK(vp_threshold_high_dbm(ThresholdAuto, 50, 0, 0) == -55 + 20);
    CHECK(vp_threshold_high_dbm(ThresholdManual, -100, 14, -75) == -75);
    CHECK(vp_threshold_high_dbm(ThresholdManual, -100, 14, -200) == -90);
    CHECK(vp_threshold_high_dbm(ThresholdManual, -100, 14, 10) == -60);
    CHECK(vp_threshold_low_dbm(-80) == -83);
    CHECK(vp_sensitivity_step(0, -1) == 0 && vp_sensitivity_step(17, 1) == 17 && vp_sensitivity_step(5, 1) == 6 && vp_sensitivity_step(5, -1) == 4);
    CHECK(vp_manual_threshold_step(-80, 1) == -81 && vp_manual_threshold_step(-90, 1) == -90 && vp_manual_threshold_step(-60, -1) == -60 && vp_manual_threshold_step(-80, -1) == -79);
    CHECK(vp_window_above(-70, 2, -80) && !vp_window_above(-70, 1, -80) && !vp_window_above(-80, 5, -80) && !vp_window_above(-90, 9, -80));

    /* ---- vp_ticks_elapsed wraparound ---- */
    CHECK(vp_ticks_elapsed(100, 50, 50) && !vp_ticks_elapsed(100, 50, 51));
    CHECK(vp_ticks_elapsed(5, 0xFFFFFFF0u, 21) && !vp_ticks_elapsed(5, 0xFFFFFFF0u, 22));
    CHECK(vp_ticks_elapsed(0, 0, 0));

    /* ---- detection state machine ---- */
    DetectState d; memset(&d, 0, sizeof d);
    /* 3 above -> alert exactly at the third; confirm saturates */
    CHECK(vp_detect_update(&d, true, false, 3, 1000, 5000) == DetectNone);
    CHECK(vp_detect_wants_dwell(&d, true, 3));
    CHECK(vp_detect_update(&d, true, false, 3, 1001, 5000) == DetectNone);
    CHECK(vp_detect_wants_dwell(&d, true, 3));
    CHECK(vp_detect_update(&d, true, false, 3, 1002, 5000) == DetectAlert);
    CHECK(d.active && !vp_detect_wants_dwell(&d, true, 3));
    /* latched: no repeat before 5000 ticks, then re-alert */
    CHECK(vp_detect_update(&d, true, false, 3, 3000, 5000) == DetectNone);
    CHECK(vp_detect_update(&d, true, false, 3, 6001, 5000) == DetectNone);
    CHECK(vp_detect_update(&d, true, false, 3, 6002, 5000) == DetectAlert);
    CHECK(vp_detect_update(&d, true, false, 3, 6003, 5000) == DetectNone);
    {   /* the scan leaves the channel: what it hears when it comes back is a first confirmation, the resting level is kept */
        DetectState left[3]; memset(left, 0, sizeof left);
        left[0] = d; left[0].baseline_set = true; left[0].baseline_dbm = -90; left[0].steady_dbm = -90; left[1].confirm = 2U; left[2] = left[0];
        vp_detect_unlatch(left, 2U);
        CHECK(!left[0].active && left[0].confirm == 0U && left[0].baseline_set && left[0].baseline_dbm == -90 && left[0].steady_dbm == -90);
        CHECK(left[1].confirm == 0U && left[2].active); /* exactly `count` of them */
        CHECK(vp_detect_update(&left[0], true, false, 3, 6004, 5000) == DetectNone && vp_detect_update(&left[0], true, false, 3, 6005, 5000) == DetectNone);
        CHECK(vp_detect_update(&left[0], true, false, 3, 6006, 5000) == DetectAlert && left[0].active);
    }
    /* hysteresis band keeps the latch */
    CHECK(vp_detect_update(&d, false, false, 3, 6100, 5000) == DetectNone && d.active);
    CHECK(vp_detect_update(&d, true, false, 3, 6200, 5000) == DetectNone);       /* still latched, no new alert */
    /* below low releases once */
    CHECK(vp_detect_update(&d, false, true, 3, 6300, 5000) == DetectRelease && !d.active && d.confirm == 0);
    CHECK(vp_detect_update(&d, false, true, 3, 6400, 5000) == DetectNone);
    /* after release, a new alert needs a fresh confirm run */
    CHECK(vp_detect_update(&d, true, false, 3, 7000, 5000) == DetectNone);
    CHECK(vp_detect_update(&d, true, false, 3, 7001, 5000) == DetectNone);
    CHECK(vp_detect_update(&d, true, false, 3, 7002, 5000) == DetectAlert);
    /* band window breaks the consecutive chain of an unlatched channel */
    memset(&d, 0, sizeof d);
    CHECK(vp_detect_update(&d, true, false, 3, 1, 5000) == DetectNone);
    CHECK(vp_detect_update(&d, true, false, 3, 2, 5000) == DetectNone);
    CHECK(vp_detect_update(&d, false, false, 3, 3, 5000) == DetectNone && d.confirm == 0);
    CHECK(vp_detect_update(&d, true, false, 3, 4, 5000) == DetectNone && d.confirm == 1);
    /* need == 1 alerts immediately; need == 2 (discovery) at the second */
    memset(&d, 0, sizeof d);
    CHECK(vp_detect_update(&d, true, false, 1, 10, 5000) == DetectAlert);
    memset(&d, 0, sizeof d);
    CHECK(vp_detect_update(&d, true, false, 2, 10, 5000) == DetectNone);
    CHECK(vp_detect_update(&d, true, false, 2, 11, 5000) == DetectAlert);
    /* tick wraparound inside the re-alert timer */
    memset(&d, 0, sizeof d);
    CHECK(vp_detect_update(&d, true, false, 1, 0xFFFFFF00u, 5000) == DetectAlert);
    CHECK(vp_detect_update(&d, true, false, 1, 0x00000500u, 5000) == DetectNone);   /* 1280 ticks elapsed */
    CHECK(vp_detect_update(&d, true, false, 1, 0x00001500u, 5000) == DetectAlert);

    /* ---- median / noise floor ---- */
    int8_t v[MAX_FREQUENCIES];
    CHECK(vp_median_dbm(v, 0) == NOISE_FLOOR_DEFAULT);
    CHECK(vp_median_dbm(v, MAX_FREQUENCIES + 1) == NOISE_FLOOR_DEFAULT);
    v[0] = -90; CHECK(vp_median_dbm(v, 1) == -90);
    int8_t w5[5] = {-80, -100, -95, -60, -99}; CHECK(vp_median_dbm(w5, 5) == -95);
    int8_t w4[4] = {-80, -100, -95, -60}; CHECK(vp_median_dbm(w4, 4) == -80); /* upper median, count/2 */
    for(int it = 0; it < 200; it++) {
        uint32_t n = 1 + (rnd() % MAX_FREQUENCIES);
        int8_t arr[MAX_FREQUENCIES]; int8_t cp[MAX_FREQUENCIES];
        for(uint32_t i = 0; i < n; i++) arr[i] = (int8_t)(-127 + (int)(rnd() % 128));
        memcpy(cp, arr, n);
        int32_t med = vp_median_dbm(arr, n);
        CHECK(memcmp(cp, arr, n) == 0); /* input untouched */
        uint32_t lower = 0, higher = 0;
        for(uint32_t i = 0; i < n; i++) { if(arr[i] < med) lower++; if(arr[i] > med) higher++; }
        CHECK(lower <= n / 2 && higher <= n - n / 2 - 1);
    }
    /* carriers on 10 of 50 channels must not move the floor */
    { int8_t a[50]; for(int i = 0; i < 50; i++) a[i] = (int8_t)(-100 + (i % 3)); for(int i = 0; i < 10; i++) a[i * 5] = -40;
      int32_t nf = vp_noise_floor_from_peaks(a, 50); CHECK(nf >= -101 && nf <= -98); }
    { int8_t a[3] = {-10, -5, 0}; CHECK(vp_noise_floor_from_peaks(a, 3) == -55); }   /* clamped to NOISE_FLOOR_MAX */
    { int8_t a[3] = {-127, -127, -127}; CHECK(vp_noise_floor_from_peaks(a, 3) == -125); }
    CHECK(vp_noise_floor_from_peaks(NULL, 0) == NOISE_FLOOR_DEFAULT);
    /* A window without a PLL lock keeps its place in the pass and counts for nothing */
    CHECK(VP_PEAK_UNTUNED < RSSI_MIN_DBM && VP_PEAK_UNTUNED == INT8_MIN);
    { int8_t a[6] = {VP_PEAK_UNTUNED, -80, VP_PEAK_UNTUNED, -100, -95, VP_PEAK_UNTUNED};
      CHECK(vp_peaks_measured(a, 6) == 3U && vp_median_dbm(a, 6) == -95 && vp_noise_floor_from_peaks(a, 6) == -95); }
    { int8_t a[4] = {VP_PEAK_UNTUNED, VP_PEAK_UNTUNED, VP_PEAK_UNTUNED, VP_PEAK_UNTUNED};
      CHECK(vp_peaks_measured(a, 4) == 0U && vp_median_dbm(a, 4) == NOISE_FLOOR_DEFAULT); }
    CHECK(vp_peaks_measured(NULL, 5) == 0U && vp_peaks_measured(v, 0) == 0U);
    for(int it = 0; it < 2000; it++) {   /* the median of the measured peaks only, whatever lies between them */
        int8_t mixed[MAX_FREQUENCIES], clean[MAX_FREQUENCIES];
        const uint32_t n = 1U + (rnd() % MAX_FREQUENCIES);
        uint32_t kept = 0;
        for(uint32_t i = 0; i < n; i++) {
            if((rnd() % 3U) == 0U) { mixed[i] = VP_PEAK_UNTUNED; continue; }
            mixed[i] = (int8_t)(RSSI_MIN_DBM + (int32_t)(rnd() % 100U));
            clean[kept++] = mixed[i];
        }
        CHECK(vp_peaks_measured(mixed, n) == kept && vp_median_dbm(mixed, n) == (kept ? vp_median_dbm(clean, kept) : NOISE_FLOOR_DEFAULT));
    }

    /* ---- progress / calibration sizes ---- */
    CHECK(vp_calibration_samples(200, 4) == 50 && vp_calibration_samples(200, 10) == 20 && vp_calibration_samples(200, 1) == 200 && vp_calibration_samples(200, 5) == 40);
    CHECK(vp_calibration_samples(16, 1) == 16 && vp_calibration_samples(200, 0) == 200 && vp_calibration_samples(0, 3) == 0 && vp_calibration_samples(7, 3) == 3);
    for(uint32_t stride = 1; stride < 12; stride++) {
        uint32_t n = 0; for(uint32_t i = 0; i < 200; i += stride) n++;
        CHECK(n == vp_calibration_samples(200, stride));
    }

    /* ---- alert style ---- */
    CHECK(vp_alert_style(false, false) == AlertStyleFull && vp_alert_style(true, false) == AlertStyleSilent);
    CHECK(vp_alert_style(false, true) == AlertStyleNone && vp_alert_style(true, true) == AlertStyleNone);

    /* ---- S-meter ---- */
    CHECK(vp_meter_px(-110, -80, 124) == 0 && vp_meter_px(-127, -80, 124) == 0 && vp_meter_px(-80, -80, 124) == 124 && vp_meter_px(0, -80, 124) == 124);
    CHECK(vp_meter_px(-95, -80, 124) == 62);
    CHECK(vp_meter_px(-105, -120, 124) == 62);   /* span forced to 10 dB: top = -100, (5*124)/10 */
    for(int32_t hi = -127; hi <= 0; hi++) for(int32_t r = -140; r <= 10; r++) {
        uint32_t px = vp_meter_px(r, hi, 124); CHECK(px <= 124);
        if(r < -110) CHECK(px == 0);
        if(r >= hi && hi >= -100) CHECK(px == 124);
    }
    for(int32_t r = -127; r < 0; r++) CHECK(vp_meter_px(r, -80, 124) <= vp_meter_px(r + 1, -80, 124));  /* monotonic */

    /* ---- formatting ---- */
    CHECK(vp_freq_whole_mhz(446006250UL) == 446 && vp_freq_frac_5(446006250UL) == 625 && vp_freq_frac_5(390012500UL) == 1250 && vp_freq_frac_5(380000000UL) == 0);
    { char b[16]; CHECK(vp_u32_to_dec(0, b) == 1 && b[0] == '0'); CHECK(vp_u32_to_dec(7, b) == 1 && b[0] == '7');
      size_t n = vp_u32_to_dec(4294967295u, b); CHECK(n == 10 && memcmp(b, "4294967295", 10) == 0);
      n = vp_u32_to_dec(380012500u, b); CHECK(n == 9 && memcmp(b, "380012500", 9) == 0);
      n = vp_u32_to_dec(1000000000u, b); CHECK(n == 10 && memcmp(b, "1000000000", 10) == 0); }

    /* ---- config round trip ---- */
    {
        char buf[CONFIG_BUFFER_SIZE];
        FrequencyList in, out; vp_frequency_list_clear(&in);
        size_t n0 = vp_config_format(&in, buf, sizeof buf);
        CHECK(n0 > 0);
        ConfigParseResult r = vp_config_parse(buf, n0, &out);
        CHECK(r.header_ok && r.accepted == 0 && r.skipped == 0 && out.count == 0);
        for(uint32_t i = 0; i < 200; i += 3) vp_frequency_list_add(&in, vp_channel_frequency(KindUplink, 199 - i));
        size_t n = vp_config_format(&in, buf, sizeof buf);
        CHECK(n > 0 && n < sizeof buf);
        r = vp_config_parse(buf, n, &out);
        CHECK(r.header_ok && r.accepted == in.count && r.skipped == 0 && out.count == in.count);
        CHECK(memcmp(in.uplink, out.uplink, in.count) == 0);
        /* full list fits */
        vp_frequency_list_clear(&in); for(uint32_t i = 0; i < 200; i++) vp_frequency_list_add(&in, vp_channel_frequency(KindUplink, i));
        n = vp_config_format(&in, buf, sizeof buf);
        CHECK(n > 0 && n <= sizeof buf);
        r = vp_config_parse(buf, n, &out);
        CHECK(r.header_ok && r.accepted == 200 && out.count == 200 && memcmp(in.uplink, out.uplink, 200) == 0);
        /* The save buffer of vp_storage_save_config (CONFIG_TEXT_MAX) holds the longest list the app can write */
        CHECK(n <= CONFIG_TEXT_MAX);
        for(uint32_t i = 0; i < 200; i++) CHECK(vp_frequency_list_at(&in, i) == vp_channel_frequency(KindUplink, i));
        CHECK(!vp_frequency_list_contains(&in, 380012501UL) && vp_frequency_list_contains(&in, vp_channel_frequency(KindUplink, 199)));
        /* too small buffers fail cleanly, never overflow */
        char* tight = malloc(n);
        CHECK(vp_config_format(&in, tight, n) == n);
        for(size_t cap = 0; cap < n; cap += 7) { char* t2 = malloc(cap ? cap : 1); CHECK(vp_config_format(&in, t2, cap) == 0); free(t2); }
        free(tight);
        /* parse from an exactly sized heap block (ASan catches overreads) */
        char* exact = malloc(n); memcpy(exact, buf, n); r = vp_config_parse(exact, n, &out); CHECK(r.accepted == 200); free(exact);
    }
    {
        FrequencyList out;
        const char* a = "# c\n\nVPL3\r\n380012500\r\n  380037500  \n\t380062500\n";
        ConfigParseResult r = vp_config_parse(a, strlen(a), &out);
        CHECK(r.header_ok && r.accepted == 3 && r.skipped == 0 && out.count == 3 && vp_frequency_list_at(&out, 2) == 380062500u);
        const char* b = "VPL3\n380012500\nabc\n380012500\n380012501\n99999999999\n-5\n\n390012500\n380037500";   /* no final newline */
        r = vp_config_parse(b, strlen(b), &out);
        CHECK(r.header_ok && r.accepted == 2 && r.skipped == 6 && out.count == 2);
        const char* c = "380012500\nVPL3\n";                       /* magic must be first */
        r = vp_config_parse(c, strlen(c), &out);
        CHECK(!r.header_ok && out.count == 0 && r.accepted == 0);
        r = vp_config_parse("", 0, &out); CHECK(!r.header_ok && out.count == 0);
        r = vp_config_parse("VPL3", 4, &out); CHECK(r.header_ok && out.count == 0);
        r = vp_config_parse("VPL4\n380012500\n", 15, &out); CHECK(!r.header_ok && out.count == 0);
        r = vp_config_parse("VPL3 \n", 6, &out); CHECK(r.header_ok);          /* trailing blank trimmed */
        r = vp_config_parse("VPL33\n", 6, &out); CHECK(!r.header_ok);
        r = vp_config_parse("\n\n\n", 3, &out); CHECK(!r.header_ok);
        /* 00000380012500 style (10+ digits) rejected; leading zeros within 10 digits accepted as the same value */
        const char* e = "VPL3\n0380012500\n380012500\n"; r = vp_config_parse(e, strlen(e), &out);
        CHECK(r.accepted == 1 && r.skipped == 1);
        const char* f = "VPL3\n4294967296\n4294967295\n"; r = vp_config_parse(f, strlen(f), &out); CHECK(r.accepted == 0 && r.skipped == 2);
        /* >200 distinct valid lines: list is capped (only 200 distinct valid values exist) */
        static char big[40000]; size_t bp = 0; memcpy(big, "VPL3\n", 5); bp = 5;
        for(int rep = 0; rep < 3; rep++) for(uint32_t i = 0; i < 200; i++) { bp += vp_u32_to_dec(vp_channel_frequency(KindUplink, i), big + bp); big[bp++] = '\n'; }
        r = vp_config_parse(big, bp, &out); CHECK(r.accepted == 200 && r.skipped == 400 && out.count == 200);
        /* fuzz: random bytes / random mutation of valid files never crash and keep the list valid */
        for(int it = 0; it < 20000; it++) {
            static char fz[600]; size_t fl = rnd() % sizeof fz;
            for(size_t i = 0; i < fl; i++) fz[i] = (char)(rnd() & 0xFF);
            if(it & 1) { memcpy(fz, "VPL3\n", fl >= 5 ? 5 : fl); }
            char* ex = malloc(fl ? fl : 1); memcpy(ex, fz, fl);
            r = vp_config_parse(ex, fl, &out); free(ex);
            CHECK(out.count <= MAX_FREQUENCIES);
            for(uint32_t i = 0; i < out.count; i++) CHECK(vp_uplink_is_valid(vp_frequency_list_at(&out, i)));
            CHECK(r.accepted == out.count);
            if(!r.header_ok) CHECK(out.count == 0);
        }
    }

    /* ---- siren decision ---- */
    {
        /* threshold: inclusive at -65 dBm, exact around it; rounding comes from vp_level_dbm(), in steps of half a dB from -74 dBm */
        CHECK(RSSI_EXTREME_THRESHOLD_DBM == -65);
        CHECK(vp_signal_is_extreme(-65) && vp_signal_is_extreme(-64) && vp_signal_is_extreme(0));
        CHECK(!vp_signal_is_extreme(-66) && !vp_signal_is_extreme(-100) && !vp_signal_is_extreme(RSSI_MIN_DBM));
        CHECK(vp_signal_is_extreme(vp_level_dbm(18)) && !vp_signal_is_extreme(vp_level_dbm(17)) && !vp_signal_is_extreme(vp_level_dbm(8))); /* -65, -65.5, -70 dBm */
        for(int32_t d = RSSI_MIN_DBM; d <= RSSI_MAX_DBM; d++) CHECK(vp_signal_is_extreme(d) == (d >= -65));

        /* timing constants: 1200 ms of sound, 30 s of silence after it, a margin for the unmeasured start / end */
        CHECK(ALERT_SEQUENCE_MS == 1200U && ALERT_PAUSE_MS == 30000U);
        CHECK(SIREN_COOLDOWN_MS == ALERT_SEQUENCE_MS + SIREN_END_SLACK_MS + ALERT_PAUSE_MS);
        CHECK(SIREN_COOLDOWN_MS >= 31200U);
        CHECK(ALERT_COOLDOWN_MS == 1500U); /* the LED / vibration cooldown is NOT the siren cooldown */

        const uint32_t cd = SIREN_COOLDOWN_MS; /* the tests use ticks == ms (1 kHz) */
        /* not extreme: never, whatever the history */
        CHECK(!vp_siren_due(false, false, 5000U, 0U, cd) && !vp_siren_due(false, true, 5000U + cd * 4U, 0U, cd));
        /* first siren: immediately, also when `last_start` is 0 and the device has just booted */
        CHECK(vp_siren_due(true, false, 0U, 0U, cd) && vp_siren_due(true, false, 12U, 0U, cd));
        /* after a siren: silent until exactly `cd` ticks have passed since it started */
        CHECK(!vp_siren_due(true, true, 1000U, 1000U, cd));
        CHECK(!vp_siren_due(true, true, 1000U + ALERT_SEQUENCE_MS, 1000U, cd));              /* sound just ended */
        CHECK(!vp_siren_due(true, true, 1000U + ALERT_SEQUENCE_MS + ALERT_PAUSE_MS, 1000U, cd)); /* 30 s without the margin */
        CHECK(!vp_siren_due(true, true, 1000U + cd - 1U, 1000U, cd));
        CHECK(vp_siren_due(true, true, 1000U + cd, 1000U, cd));
        CHECK(vp_siren_due(true, true, 1000U + cd + 1U, 1000U, cd));
        /* at least ALERT_PAUSE_MS of silence between the end of one siren and the start of the next */
        CHECK((cd - ALERT_SEQUENCE_MS) >= ALERT_PAUSE_MS);
        /* wrap-safe */
        {
            const uint32_t starts[] = {0U, 1U, 0x7FFFFFFFu, 0xFFFFFFFFu - cd, 0xFFFFFFFFu - cd / 2U, 0xFFFFFFFFu, 0xFFFFFF00u};
            for(size_t i = 0; i < sizeof starts / sizeof starts[0]; i++) {
                const uint32_t st = starts[i];
                CHECK(!vp_siren_due(true, true, st + cd - 1U, st, cd));
                CHECK(vp_siren_due(true, true, st + cd, st, cd));
                CHECK(vp_siren_due(true, true, st + cd + 7U, st, cd));
                CHECK(!vp_siren_due(true, true, st, st, cd));
            }
        }
        /* randomized: the decision equals its definition */
        for(int it = 0; it < 200000; it++) {
            const bool ex = (rnd() & 1u) != 0u, played = (rnd() & 3u) != 0u;
            const uint32_t st = rnd() * 7919u, el = (uint32_t)((uint64_t)rnd() * 97u % (2ULL * cd));
            const bool want = ex && (!played || el >= cd);
            CHECK(vp_siren_due(ex, played, st + el, st, cd) == want);
        }
    }

    printf("%ld checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
