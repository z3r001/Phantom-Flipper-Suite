// ============================================================================
// READ REPORTS: the reports of the card in words, the newest first, LEFT / RIGHT to the newer / older one
// ============================================================================
#define REPORT_TEXT_X 6 // TEXT_X of ui/vp_settings_draw.c; a heading, white on black, starts 2 px further

// The lines of the open report as drawn, one after the other: "<line>|<line>|".
static void report_drawn(char* out, size_t cap) {
    SimFrame f;
    out[0] = 0;
    if(!sim_get_frame(&f)) return;
    CHECK(f.violations == 0, "a report on the screen: %s", f.violation_text);
    for(int y = 13; y < 64; y++) for(int i = 0; i < f.nstr; i++) {
        if(f.y[i] != y || (f.x[i] != REPORT_TEXT_X && f.x[i] != REPORT_TEXT_X + 2)) continue;
        strncat(out, f.text[i], cap - strlen(out) - 1U);
        strncat(out, "|", cap - strlen(out) - 1U);
    }
}
static bool wait_report(const char* want, int ms) {
    char drawn[512];
    const uint32_t t = sim_now_ms();
    do { report_drawn(drawn, sizeof drawn); if(!strcmp(drawn, want)) return true; usleep(20000); } while(sim_now_ms() - t < (uint32_t)ms);
    printf("   the report on the screen: '%s'\n", drawn);
    return false;
}
static bool report_open(bool open, int ms) {
    const uint32_t t = sim_now_ms();
    SimSettingsModel m;
    do { if(settings_model(&m) && (m.accordion != NULL && m.nav.selected == SettingsItemReadReports && m.blocks.report > 0U) == open && (open || m.blocks.report == 0U)) return true; usleep(10000); } while(sim_now_ms() - t < (uint32_t)ms);
    return false;
}
#define REPORT_LINE(date, time, event, freq, ch, dbm, secs) date "," time ",60.0," event ",x," ch "," freq "," dbm ",-90,20," secs ",Internal,Hybrid,,,,\r\n"
static void s_reports_read(void) {
    set_rtc(2026, 11, 5, 14, 7, 9);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "start");
    // no report yet, not even the folder: said in words, LEFT and RIGHT have nothing to go to, OK closes it
    open_settings();
    CHECK(row_of_item(SettingsItemReadReports) == 0 && !strcmp(sim_list_label(0), "Read Reports") && settings_position() == 0, "Read Reports is the first row, selected");
    int buzz = sim_count_notifications(SINGLE_VIBRO);
    sim_tap(KOk);
    CHECK(report_open(true, 1500) && wait_report("No report to read.|", 1500), "no report: said in words");
    dump_frame("reports_none");
    sim_tap(KLeft); sim_tap(KRight); sleep_ms(200);
    CHECK(wait_report("No report to read.|", 500), "nothing older, nothing newer");
    sim_tap(KOk); CHECK(report_open(false, 1500) && sim_current_view() == VIEW_SETTINGS, "OK closes it");
    CHECK(sim_count_notifications(SINGLE_VIBRO) == buzz, "no report, no vibration");
    close_settings();
    // the report this session writes, read while the session goes on
    log_one_alert("reports_read");
    CHECK(wait_log_file(NAME_2026 ".csv", (int)CSVLOG_FLUSH_MS + 3000), "the report of the session");
    {   const uint32_t t = sim_now_ms(); size_t n = 0; bool ended = false; // the line of the end follows with the next write
        while(!ended && sim_now_ms() - t < CSVLOG_FLUSH_MS + 9000U) { char* text = slurp_log(NAME_2026 ".csv", &n); ended = text && strstr(text, "Activity ended"); free(text); usleep(50000); }
        CHECK(ended, "the end of the transmission is in it"); }
    open_settings(); sim_tap(KOk);
    CHECK(report_open(true, 1500) && sim_wait_frame_text("05.11.2026 14:07 (1/1)", 1500) && frame_has(NAME_2026) && frame_has("Detections: 1"), "the report of this session at once: the date, the file, one detection");
    CHECK(sim_count_notifications(SINGLE_VIBRO) == ++buzz, "one short vibration with it");
    CHECK(frame_has("TETRA 381.0125") && frame_has(" s, medium signal"), "the transmission in words");
    dump_frame("reports_session");
    sim_tap(KBack); CHECK(report_open(false, 1500) && sim_current_view() == VIEW_SETTINGS, "Back closes the report, the settings stay");
    // older ones, one with the names of another language, one without a clock, and files that are no reports
    write_log_dir_file("2026-01-02_10-00-00.csv", "Data,Ora\r\n" REPORT_LINE("2026-01-02", "10:00:30", "Activitate incheiata", "446.031250", "3", "-40", "30.0") "2026-01-02,10:01");
    write_log_dir_file("2026-01-03_09-15-00.csv", "# a note\r\n");
    write_log_dir_file("session_0A1B2C3D.csv", REPORT_LINE("", "", "Ende", "391.012500", "41", "-101", "0.4"));
    write_log_dir_file("half.tmp", "x"); write_log_dir_file("notes.txt", "the owner's own file\n");
    sim_list_select(0); sim_tap(KOk);
    CHECK(sim_wait_frame_text("05.11.2026 14:07 (1/4)", 2000), "the newest first");
    sleep_ms(150); buzz = sim_count_notifications(SINGLE_VIBRO);
    sim_tap(KLeft); sleep_ms(200); CHECK(frame_has("05.11.2026 14:07 (1/4)"), "LEFT on the first: it stays");
    CHECK(sim_count_notifications(SINGLE_VIBRO) == buzz, "and nothing vibrates: there is no newer one");
    sim_tap(KRight); CHECK(wait_report("03.01.2026 09:15 (2/4)|2026-01-03_09-15-00|Detections: 0|", 2000), "RIGHT: the older one, without a detection");
    sim_tap(KRight); CHECK(wait_report("02.01.2026 10:00 (3/4)|2026-01-02_10-00-00|Detections: 1|10:00 PMR CH 3|30 s, strong signal|", 2000), "the oldest with a date");
    sleep_ms(150); CHECK(sim_count_notifications(SINGLE_VIBRO) == buzz + 2, "a vibration for each of the two");
    dump_frame("reports_oldest");
    sim_tap(KRight); CHECK(sim_wait_frame_text("session_0A1B2C3D (4/4)", 2000) && wait_report("session_0A1B2C3D (4/4)|Detections: 1|TETRA 391.0125|1 s, weak signal|", 1000), "then the one without a clock: its name is the title, once");
    sim_tap(KRight); sleep_ms(200); CHECK(frame_has("session_0A1B2C3D (4/4)"), "RIGHT on the last: it stays");
    sim_tap(KLeft); CHECK(sim_wait_frame_text("02.01.2026 10:00 (3/4)", 2000), "LEFT: the newer one");
    sim_tap(KLeft); CHECK(sim_wait_frame_text("03.01.2026 09:15 (2/4)", 2000), "and the next");
    // the language: an open report closes, the next one is in the new language
    lang_apply(VpLanguageRo); g_lang = VpLanguageRo;
    CHECK(report_open(false, 1000), "another language closes the report");
    sim_list_select(0); CHECK(!strcmp(sim_list_label(0), "Citeste rapoarte"), "the row in Romanian ('%s')", sim_list_label(0));
    sim_tap(KOk); CHECK(sim_wait_frame_text("Detectii: 1", 2000), "the report in Romanian");
    sim_tap(KRight); sim_tap(KRight); CHECK(sim_wait_frame_text("02.01.2026 10:00 (3/4)", 2000), "the older one again");
    CHECK(frame_has("30 s, semnal puternic"), "the strength of the signal in Romanian");
    dump_frame("reports_ro");
    // a long report: 1500 transmissions, read line by line to its end, where it says how many it leaves out
    {   char* text = malloc(1500U * 128U); size_t used = 0;
        for(int i = 0; i < 1500; i++) used += (size_t)sprintf(text + used, REPORT_LINE("2026-12-30", "%02d:%02d:%02d", "Activity ended", "381.%02d2500", "41", "-70", "5.0"), 8 + i / 3600, (i / 60) % 60, i % 60, i % 100);
        write_log_dir_file("2026-12-30_08-00-00.csv", text); free(text); }
    sim_tap(KBack); CHECK(report_open(false, 1000), "closed"); sim_tap(KOk);
    CHECK(sim_wait_frame_text("30.12.2026 08:00 (1/5)", 6000) && frame_has("Detectii: 1500"), "a long report");
    {   SimSettingsModel m; int presses = 0;
        do { sim_tap(KDown); usleep(30000); presses++; CHECK(settings_model(&m), "the model"); } while(m.nav.selected == SettingsItemReadReports && presses < 120 && !frame_has("... +1476"));
        sleep_ms(200); CHECK(frame_has("... +1476") && presses > 40, "read to its end: 24 shown, 1476 more (%d presses)", presses);
        dump_frame("reports_long_end");
        while(m.nav.selected == SettingsItemReadReports && presses++ < 130) { sim_tap(KDown); usleep(30000); CHECK(settings_model(&m), "the model"); }
        CHECK(m.nav.selected == SettingsItemNfcReport, "after the last line DOWN goes to the next row"); }
    // About and a report: one text is open at a time
    sim_tap(KBack); sim_list_select(0); sim_tap(KOk); CHECK(report_open(true, 2000), "the newest again");
    sim_tap(KRight); sim_tap(KRight); CHECK(sim_wait_frame_text("03.01.2026 09:15 (3/5)", 3000), "a short one: UP and DOWN pass it like a gap");
    sim_list_select(row_of_item(SettingsItemAbout)); sim_hold(KOk, 2); sleep_ms(300);
    {   SimSettingsModel m; CHECK(settings_model(&m) && m.accordion != NULL && m.blocks.report == 0U && m.blocks.about > 20U, "About opens, the report made room for it"); }
    sim_tap(KUp); sleep_ms(200); sim_list_select(16); sim_list_select(8); sim_list_select(0); // upwards: DOWN would read the About text first
    sim_tap(KOk); CHECK(report_open(true, 2000), "the report takes its place");
    {   SimSettingsModel m; CHECK(settings_model(&m) && m.blocks.about == 0U, "About made room for it"); }
    // Clear Reports closes the open report and deletes all of them
    sim_tap(KRight); sim_tap(KRight); CHECK(sim_wait_frame_text("03.01.2026 09:15 (3/5)", 3000), "the short one again");
    sim_list_select(row_of_item(SettingsItemClearReports)); sim_tap(KOk);
    CHECK(report_open(false, 1000) && wait_item_text(SettingsItemClearReports, "6", 4000), "all deleted ('%s')", item_text(SettingsItemClearReports));
    sim_list_select(0); sim_tap(KOk); CHECK(report_open(true, 2000) && wait_report("Niciun raport de citit.|", 2000), "nothing left to read");
    // LEFT or RIGHT on the closed row: the newest report, as OK
    write_log_dir_file("2026-01-02_10-00-00.csv", "Data,Ora\r\n"); write_log_dir_file("2026-01-03_09-15-00.csv", "# a note\r\n");
    sim_tap(KBack); CHECK(report_open(false, 1000), "closed again");
    sim_tap(KRight); CHECK(sim_wait_frame_text("03.01.2026 09:15 (1/2)", 2000), "RIGHT on the closed row opens the newest");
    sim_tap(KBack); CHECK(report_open(false, 1000), "closed again"); sim_tap(KLeft); CHECK(sim_wait_frame_text("03.01.2026 09:15 (1/2)", 2000), "so does LEFT");
    // leaving the settings with a report open gives its memory back
    sim_tap(KBack); close_settings();
    app_quit_ms("reports_read", 3000U);
}

// ---- a report in every language: every line inside the screen, the three words of the strength, the number of the detections ----
static void s_reports_languages(void) {
    write_cfg("VPL3\n381012500\n");
    write_log_dir_file("2026-12-24_23-50-00.csv",
        REPORT_LINE("2026-12-25", "00:10:00", "x", "384.987500", "200", "-100", "7509.9") REPORT_LINE("2026-12-25", "00:12:00", "x", "446.193750", "16", "-70", "75.0")
        REPORT_LINE("2026-12-25", "00:14:00", "x", "384.987500", "200", "-50", "59.9"));
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "start");
    open_settings();
    for(int i = 0; i < (int)VpLanguageCount; i++) {
        const VpLanguage language = vp_language_at((uint32_t)i);
        if(language != g_lang) { lang_apply(language); g_lang = language; }
        const char* token = vp_language_token(language);
        sim_list_select(0); sim_tap(KOk);
        CHECK(sim_wait_frame_text("24.12.2026 23:50 (1/1)", 2000), "%s: the report opens", token);
        char seen[1024] = "", drawn[512], want[64];
        SimSettingsModel m;
        for(int down = 0; down < 20 && settings_model(&m) && m.nav.selected == SettingsItemReadReports; down++) {
            report_drawn(drawn, sizeof drawn); // checks the frame, too
            strncat(seen, drawn, sizeof seen - strlen(seen) - 1U);
            sim_tap(KDown); sleep_ms(90);
        }
        snprintf(want, sizeof want, "%s: 3|", vp_str(language, VpStrHits)); CHECK(strstr(seen, want) != NULL, "%s: '%s' in '%s'", token, want, seen);
        CHECK(strstr(seen, "|00:13 TETRA 384.9875|") && strstr(seen, "|00:10 PMR CH 16|") && strstr(seen, "|22:04 TETRA 384.9875|"), "%s: the three transmissions: '%s'", token, seen);
        static const VpStr words[] = {VpStrSignalStrong, VpStrSignalMedium, VpStrSignalWeak};
        for(size_t w = 0; w < 3U; w++) CHECK(strstr(seen, vp_str(language, words[w])) != NULL, "%s: '%s' on one line", token, vp_str(language, words[w]));
        sim_tap(KBack); CHECK(report_open(false, 1000), "%s: closed", token);
    }
    lang_apply(VpLanguageEn); g_lang = VpLanguageEn;
    close_settings();
    app_quit("reports_languages");
}

// ============================================================================
// THE OLD NAME: up to 2.5 the files lay in another folder; the first start brings them over, once
// ============================================================================
#define OLD_DATA_REL "/apps_data/law_enforcement_sniffer"
#define NEW_DATA_REL "/apps_data/tetra_sniffer"
static void write_old(const char* name, const char* text) {
    char rel[256], path[400];
    mkdir_rel("/apps_data"); mkdir_rel(OLD_DATA_REL); mkdir_rel(OLD_DATA_REL "/reports"); mkdir_rel(OLD_DATA_REL "/sounds"); mkdir_rel(OLD_DATA_REL "/sounds/mine");
    snprintf(rel, sizeof rel, OLD_DATA_REL "/%s", name); sdpath(path, sizeof path, rel);
    FILE* f = fopen(path, "w"); CHECK(f != NULL, "%s", path); if(f) { fputs(text, f); fclose(f); }
}
static void drop_new_folder(void) { char path[400], command[500]; sdpath(path, sizeof path, NEW_DATA_REL); snprintf(command, sizeof command, "rm -rf '%s'", path); CHECK(system(command) == 0, "rm"); }
static void old_files(void) {
    write_old("uplink.cfg", "VPL3\n381012500\n384012500\n");
    write_old("settings.cfg", "VPS1\nlanguage=ro\nkeys_page=off\nmode=pmr\nsiren_level=low\n");
    write_old("reports/2026-12-24_10-00-00.csv", REPORT_LINE("2026-12-24", "10:05:00", "x", "381.212500", "49", "-60", "4.0"));
    write_old("sounds/mine/one.csv", "1200,1200,120,70\n");
}
static void s_old_name(void) {
    // (1) the usual update: the whole folder moves, the app finds its settings, its uplinks and its reports
    drop_new_folder(); old_files();
    g_lang = VpLanguageRo;
    app_start();
    CHECK(wait_mode(ModePmr, 9000), "the mode of the old settings.cfg");
    CHECK(sim_log_contains("2 uplinks loaded") && sim_log_contains("Files of the old name moved: OK"), "the uplinks of the old folder, and a line that says so");
    CHECK(!file_exists(OLD_DATA_REL) && file_exists(NEW_DATA_REL "/sounds/mine/one.csv"), "the old folder is gone, the melodies have moved");
    open_settings(); sim_tap(KOk); CHECK(sim_wait_frame_text("24.12.2026 10:00 (1/1)", 2000) && frame_has("Detectii: 1"), "an old report opens");
    sim_tap(KBack); close_settings();
    app_quit("old_name, first start");
    sim_log_clear();
    app_start(); CHECK(wait_mode(ModePmr, 9000) && !sim_log_contains("old name"), "the second start has nothing to move");
    app_quit("old_name, second start");
    // (2) the owner had put a melody into the new folder first: both are kept
    drop_new_folder(); old_files(); mkdir_rel(NEW_DATA_REL); mkdir_rel(NEW_DATA_REL "/sounds");
    write_named(NEW_DATA_REL "/sounds/two.csv", "900,900,100,50\n");
    app_start(); CHECK(wait_mode(ModePmr, 9000), "the old settings again");
    CHECK(!file_exists(OLD_DATA_REL) && file_exists(NEW_DATA_REL "/sounds/two.csv") && file_exists(NEW_DATA_REL "/sounds/mine/one.csv"), "the two folders are one");
    app_quit("old_name, both folders");
    // (3) the card refuses to move it: the app starts all the same and the old files stay where they are
    drop_new_folder(); old_files(); sim_fail_rename = true; g_lang = VpLanguageEn;
    app_start(); sleep_ms(1500);
    CHECK(file_exists(OLD_DATA_REL "/settings.cfg") && file_exists(OLD_DATA_REL "/reports/2026-12-24_10-00-00.csv"), "nothing of the old folder is lost");
    sim_fail_rename = false; sim_log_errors = 0;
    app_quit("old_name, a card that refuses");
}
