// ============================================================================
// THE OPEN REPORT IS AN NFC TAG: a phone next to the Flipper reads it, as a link to its page or as plain text (sim_nfc.inc)
// ============================================================================
static char nfc_got[40000];
static int phone_reads(void) { const int n = sim_phone_reads(nfc_got, sizeof nfc_got - 1U, -1); nfc_got[n > 0 ? n : 0] = 0; if(n < 0) printf("   the phone stopped at step %d\n", n); return n; }
// The content of the message: the text of a text record, the packed file of a link (core/vp_pack.h). "" when it is neither.
static const char* phone_got(int n, bool link) {
    static const char lead[] = "\x04z3r001.github.io/Phantom-Flipper-Suite/report/#en~";
    if(n < 12 || (uint8_t)nfc_got[0] != 0xC1 || nfc_got[1] != 1 || nfc_got[6] != (link ? 'U' : 'T')) return "";
    const size_t len = ((size_t)(uint8_t)nfc_got[4] << 8) | (uint8_t)nfc_got[5], skip = link ? sizeof lead - 1U : 3U;
    if(len + 7U != (size_t)n || memcmp(&nfc_got[7], link ? lead : "\x02" "en", skip) != 0) return "";
    return &nfc_got[7U + skip];
}
static bool wait_tag(bool on, int ms) { const uint32_t t = sim_now_ms(); do { if(sim_nfc_on() == on) return true; usleep(10000); } while(sim_now_ms() - t < (uint32_t)ms); return false; }
#define NFC_NEW "TETRA Sniffer\n25.12.2026 14:07\n2026-12-25_14-07-09.csv\nDetections: 2\n\n14:33:00 PMR CH 3, 446.0312 MHz\n2 min 5 s, weak signal, -88 dBm\n\n14:32:07 TETRA 381.2125 MHz\n12 s, strong signal, -58 dBm\nGPS 45.1716154,28.7914400\n"
#define NFC_OLD "TETRA Sniffer\n24.12.2026 20:00\n2026-12-24_20-00-00.csv\nDetections: 0\n"
#define NFC_NEW_FILE "2026-12-25_14-07-09.csv~0~%23+a+note~Date%2CTime~2026-12-25,14:32:19,5.0,x,TETRA,49,381.212500,-58,-90,32,12.3,Internal,Hybrid,45.1716154,28.7914400,8~,14:35:05,9.0,,PMR,3,446.031250,-88,-95,7,125.4,,,!,!,!"
#define NFC_OLD_FILE "2026-12-24_20-00-00.csv~0~%23+a+note~"

static void s_nfc_report(void) {
    write_cfg("VPL3\n381012500\n");
    write_log_dir_file("2026-12-24_20-00-00.csv", "# a note\r\n");
    write_log_dir_file("2026-12-25_14-07-09.csv", "# a note\r\nDate,Time\r\n2026-12-25,14:32:19,5.0,x,TETRA,49,381.212500,-58,-90,32,12.3,Internal,Hybrid,45.1716154,28.7914400,8,\r\n"
                                                  "2026-12-25,14:35:05,9.0,x,PMR,3,446.031250,-88,-95,7,125.4,Internal,Hybrid,,,,\r\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000) && !sim_nfc_on(), "start, no tag");
    sleep_ms(3000);
    open_settings();
    CHECK(!strcmp(sim_list_label(1), "NFC Report") && !strcmp(item_text(SettingsItemNfcReport), "On"), "the switch under Read Reports, on from the factory");
    // the newest report: it is a tag at once, the bar says what to do
    sim_tap(KOk);
    CHECK(wait_tag(true, 2000) && sim_wait_frame_text("Tap with your phone", 1000) && frame_has("NFC") && !frame_has("TXT"), "the open report is a tag, and says so");
    dump_frame("nfc_waiting");
    // nobody near: the radar goes on listening
    int tunes = sim_tune_count; sleep_ms(600);
    CHECK(sim_tune_count - tunes > 8, "the radio listens on while no phone is there (%d tunes)", sim_tune_count - tunes);
    // a phone: the link with the whole report in it, a vibration and the tick in the bar; the radio rests meanwhile
    sleep_ms(200); int buzz = sim_count_notifications(SINGLE_VIBRO);
    int n = phone_reads();
    CHECK(!strcmp(phone_got(n, true), NFC_NEW_FILE), "the page of the report: '%s'", phone_got(n, true));
    CHECK(wait_notifs(SINGLE_VIBRO, buzz + 1, 1000), "felt when it has been read");
    {   SimFrame f; CHECK(sim_get_frame(&f) && frame_has_icon(&f, "h_read", 117, 1), "and seen"); }
    dump_frame("nfc_read");
    tunes = sim_tune_count; (void)phone_reads(); (void)phone_reads();
    {   const uint32_t t = sim_now_ms(); tunes = sim_tune_count; while(sim_now_ms() - t < 400U) usleep(20000);
        CHECK(sim_tune_count - tunes <= 2, "the radio rests next to the field of a phone (%d tunes)", sim_tune_count - tunes); }
    {   const uint32_t t = sim_now_ms(); tunes = sim_tune_count; while(sim_tune_count - tunes < 20 && sim_now_ms() - t < 2500U) usleep(20000);
        CHECK(sim_tune_count - tunes >= 20, "and listens again once it is gone"); }
    // a phone that goes away in the middle is no phone that has read it; the next one gets everything
    sleep_ms(200); buzz = sim_count_notifications(SINGLE_VIBRO);
    CHECK(sim_phone_reads(nfc_got, sizeof nfc_got, 100) >= 100, "taken away in the middle"); sleep_ms(400);
    CHECK(sim_count_notifications(SINGLE_VIBRO) == buzz, "nothing says it was read");
    n = phone_reads(); CHECK(!strcmp(phone_got(n, true), NFC_NEW_FILE), "the next touch reads it whole");
    // OK: the plain text, for a place without a network; OK again: the link
    sim_tap(KOk); CHECK(sim_wait_frame_text("TXT", 2000) && wait_tag(true, 1000), "OK: the plain text");
    n = phone_reads(); CHECK(!strcmp(phone_got(n, false), NFC_NEW), "the text itself: '%s'", phone_got(n, false));
    dump_frame("nfc_text");
    // another report, another tag, the same kind
    sim_tap(KRight); CHECK(sim_wait_frame_text("24.12.2026 20:00 (2/2)", 2000) && wait_tag(true, 1000), "RIGHT: the older report");
    n = phone_reads(); CHECK(!strcmp(phone_got(n, false), NFC_OLD), "its tag holds it: '%s'", phone_got(n, false));
    sim_tap(KOk); CHECK(wait_gone("TXT", 2000) && wait_tag(true, 1000), "OK: the link again");
    n = phone_reads(); CHECK(!strcmp(phone_got(n, true), NFC_OLD_FILE), "as a link");
    // closed: no tag, the usual bar
    sim_tap(KBack); CHECK(report_open(false, 1500) && !sim_nfc_on() && sim_wait_frame_text("SETTINGS", 1000), "Back: the report and its tag are gone");
    CHECK(sim_phone_reads(nfc_got, sizeof nfc_got, -1) == -1, "a phone finds nothing");
    // the row switches it off while a report is open: at once, and for good
    sim_tap(KOk); CHECK(wait_tag(true, 2000), "a tag again");
    {   SimSettingsModel m; int presses = 0; do { sim_tap(KDown); usleep(40000); CHECK(settings_model(&m), "the model"); } while(m.nav.selected == SettingsItemReadReports && ++presses < 20);
        CHECK(m.nav.selected == SettingsItemNfcReport && sim_nfc_on(), "it stays while the report is read down to the next row"); }
    CHECK(sim_wait_frame_text("SETTINGS", 1000), "the bar names the settings once another row is chosen");
    sim_tap(KOk); CHECK(wait_tag(false, 1000) && wait_file_contains(PREFS_REL, "\nnfc_report=off\n", 3000), "Off: the tag is gone, the choice is kept");
    sim_tap(KBack); CHECK(report_open(false, 1000), "closed"); sim_list_select(0); sim_tap(KOk);
    CHECK(sim_wait_frame_text("25.12.2026 14:07 (1/2)", 2000) && !sim_nfc_on() && frame_has("SETTINGS"), "a report without a tag");
    sim_tap(KOk); sleep_ms(200); CHECK(!sim_nfc_on() && report_open(true, 100), "OK has nothing to choose");
    sim_tap(KBack); sim_list_select(1); sim_tap(KOk); CHECK(wait_file_contains(PREFS_REL, "\nnfc_report=on\n", 3000), "On again");
    // another program holds the chip: the report opens without a tag
    sim_nfc_busy = true; sim_list_select(0); sim_tap(KOk);
    CHECK(sim_wait_frame_text("25.12.2026 14:07 (1/2)", 2000) && !sim_nfc_on() && frame_has("SETTINGS"), "the chip is taken: the report alone");
    sim_nfc_busy = false; sim_tap(KBack); CHECK(report_open(false, 1000), "closed");
    // more than a tag holds: the newest rows, and how many are missing
    {   char* text = malloc(1500U * 128U); size_t used = (size_t)sprintf(text, "# a note\r\nDate,Time\r\n");
        for(int i = 0; i < 1500; i++) used += (size_t)sprintf(text + used, REPORT_LINE("2026-12-30", "%02d:%02d:%02d", "x", "381.%02d2500", "41", "-70", "5.0"), 8 + i / 3600, (i / 60) % 60, i % 60, i % 100);
        write_log_dir_file("2026-12-30_08-00-00.csv", text); free(text); }
    sim_tap(KOk); CHECK(sim_wait_frame_text("30.12.2026 08:00 (1/3)", 6000) && wait_tag(true, 3000), "a long report");
    n = phone_reads();
    {   const char* got = phone_got(n, true); const size_t all = strlen(got); const char* end = &got[all > 21U ? all - 21U : 0U]; int rows = 0; for(const char* p = strstr(got, "~Date%2CTime~"); p && (p = strchr(p + 1, '~')); ) rows++;
        const int missing = (all > 30U) ? atoi(got + strlen("2026-12-30_08-00-00.csv~")) : -1; NOTE("%d of 1500 rows in %d bytes", rows, n);
        CHECK(n > (int)NFC_TEXT_MIN && missing > 0 && rows + missing == 1500 && strstr(end, ":24:59,,,,,381.99") != NULL, "the newest of 1500 rows (%d + %d, '%s')", rows, missing, end); }
    sim_tap(KBack); CHECK(report_open(false, 1500) && !sim_nfc_on(), "closed, no tag");
    // the system ends the app over an open report: the tag goes first, nothing is left behind
    sim_tap(KOk); CHECK(wait_tag(true, 3000), "on once more");
    mon_run = false; pthread_join(mon_th, NULL);
    const uint32_t t0 = sim_now_ms();
    sim_close_from_outside();
    app_finish("nfc_report", t0, 3000U);
    CHECK(!sim_nfc_on(), "no tag without the app");
}

// The bar in every language: the sentence, "TXT" and the picture beside each other
static void s_nfc_languages(void) {
    write_cfg("VPL3\n381012500\n");
    write_log_dir_file("2026-12-24_20-00-00.csv", "# a note\r\n");
    app_start(); CHECK(wait_mode(ModeHybrid, 9000), "start"); open_settings();
    sim_tap(KOk); CHECK(wait_tag(true, 2000), "a tag"); sim_tap(KOk); CHECK(sim_wait_frame_text("TXT", 2000), "the plain text"); sim_tap(KBack);
    for(int i = 0; i < (int)VpLanguageCount; i++) {
        const VpLanguage language = vp_language_at((uint32_t)i);
        if(language != g_lang) { lang_apply(language); g_lang = language; }
        const char* token = vp_language_token(language);
        CHECK(!strcmp(sim_list_label(1), vp_str(language, VpStrRowNfcReport)), "%s: the row '%s'", token, sim_list_label(1));
        sim_list_select(0); sim_tap(KOk);
        CHECK(sim_wait_frame_text(vp_str(language, VpStrNfcTouch), 2000), "%s: '%s'", token, vp_str(language, VpStrNfcTouch));
        SimFrame f; CHECK(sim_get_frame(&f) && f.violations == 0, "%s: %s", token, f.violation_text);
        int left = 0; for(int s = 0; s < f.nstr; s++) if(!strcmp(f.text[s], "TXT")) left = f.x[s];
        bool clear = left > 60; for(int x = left - 3; x < left && clear; x++) for(int y = 1; y < 11; y++) if(!f.px[y][x]) clear = false;
        CHECK(clear, "%s: the sentence runs into the tag at %d", token, left);
        dump_frame(token);
        sim_tap(KBack); CHECK(report_open(false, 1000), "%s: closed", token);
    }
    lang_apply(VpLanguageEn); g_lang = VpLanguageEn;
    close_settings(); app_quit("nfc_languages");
}
