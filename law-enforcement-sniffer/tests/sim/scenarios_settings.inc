// 1.2 scenarios: the settings screen of the app's own, the radar's telemetry (the counters of the session and the LAST bar),
// Settings that are kept, Auto Scan, Reset Settings (2.1: the Custom band and the Custom sound are gone). Included by scenarios.c after scenarios_lang.inc.
// Every scenario drives the REAL app through its keys; the simulated file browser gives the answer the scenario chose.

// ---- the picture of the settings screen ----
// The header: the title in white on the black bar, "n/N" at its right. Returns the position text ("" when there is none).
static const char* settings_header_position(const SimFrame* f) {
    for(int i = 0; i < f->nstr; i++) if(f->y[i] == 9 && f->font[i] == SIM_FONT_SECONDARY && strchr(f->text[i], '/')) return f->text[i];
    return "";
}
static bool settings_header_is(const char* position) {
    SimFrame f; return sim_get_frame(&f) && sim_frame_has(&f, T(VpStrSettingsTitle)) && !strcmp(settings_header_position(&f), position);
}
static bool wait_settings_header(const char* position, int ms) {
    const uint32_t t = sim_now_ms();
    do { if(settings_header_is(position)) return true; usleep(5000); } while(sim_now_ms() - t < (uint32_t)ms);
    return settings_header_is(position);
}
static bool frame_has_icon(const SimFrame* f, const char* name, int x, int y) {
    for(int i = 0; i < f->nicons; i++) if(!strcmp(f->icon_name[i], name) && (x < 0 || f->icon_x[i] == x) && (y < 0 || f->icon_y[i] == y)) return true;
    return false;
}

static void s_settings_view(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "start");
    open_settings();
    CHECK(wait_settings_header("1/26", 800), "the header: 'SETTINGS' and the position '1/24'");
    SimFrame f; sleep_ms(120); CHECK(sim_get_frame(&f) && f.violations == 0, "the first page: %s", f.violation_text);
    dump_frame("settings_top");
    // 2.0: the disclaimer is the head of the list (three lines, x 3), the first row (Mode, 2.1) under it: one label at x 18,
    // y 51, its icon at x 3
    int labels = 0;
    for(int i = 0; i < f.nstr; i++) if(f.x[i] == 18) { CHECK(f.y[i] == 51, "a label at y %d", f.y[i]); labels++; }
    CHECK(labels == 1, "the first row is the only row under the head (%d labels)", labels);
    CHECK(frame_has_icon(&f, "s_mode", 3, 42), "the icon of the first row");
    CHECK(sim_frame_has(&f, "Disclaimer") && sim_frame_has(&f, "Mode"), "the disclaimer head and the first row");
    CHECK(f.px[0][0] == 0 && f.px[5][64] == 1 && f.px[40][10] == 1 && f.px[40][121] == 0 && f.px[40][1] == 0, "the black header bar and the focus frame of the first row");
    bool thumb = false; for(int y = 13; y < 63; y++) if(f.px[y][125] && f.px[y][126] && f.px[y][127]) thumb = true;
    CHECK(thumb, "the scroll bar's thumb at x 125 .. 127");
    // DOWN short moves one row; a held DOWN moves and stops at the last row (no wrap); a short DOWN there wraps to the first
    sim_tap(KDown); CHECK(wait_settings_header("2/26", 800), "DOWN: 2/26");
    sim_hold(KDown, 40); CHECK(wait_settings_header("26/26", 1500), "a held DOWN stops at the last row (26/26)");
    sleep_ms(100); CHECK(settings_position() == 25 && !strcmp(sim_list_label(25), "By Ciocanul lui Calin"), "2.1: the last row is the About accordion");
    sim_tap(KDown); CHECK(wait_settings_header("1/26", 800), "a short DOWN on the last row wraps to the first");
    sim_tap(KUp); CHECK(wait_settings_header("26/26", 800), "a short UP on the first row wraps to the last");
    sim_hold(KUp, 40); CHECK(wait_settings_header("1/26", 1500), "a held UP stops at the first row");
    // the window follows the selection: the selected row is always one of the three on the screen
    for(int pos = 0; pos < 22; pos++) {
        sim_list_select(pos);
        sleep_ms(90);
        CHECK(sim_get_frame(&f) && f.violations == 0, "row %d: %s", pos, f.violation_text);
        bool shown = false; for(int i = 0; i < f.nstr; i++) if(f.x[i] == 18 && !strcmp(f.text[i], sim_list_label(pos))) shown = true;
        CHECK(shown, "the selected row %d ('%s') is on the screen", pos, sim_list_label(pos));
        if(pos == 10) dump_frame("settings_middle");
    }
    dump_frame("settings_bottom");
    // LEFT / RIGHT change a value at once
    item_set(SettingsItemMode, 1);
    CHECK(sim_wait_frame_text("TETRA", 800) && item_value(SettingsItemMode) == 1, "RIGHT on Mode: TETRA");
    item_set(SettingsItemMode, 0);
    // the keys that mean nothing on a row do nothing: OK on a read-only row, LEFT / RIGHT on an action, LEFT / RIGHT on About
    const int noise = row_of_item(SettingsItemNoiseDl), calib = row_of_item(SettingsItemCalibrateQuick);
    const int notes = sim_notification_count;
    sim_list_enter(noise); sim_list_select(calib); sim_tap(KLeft); sim_tap(KRight); sleep_ms(300);
    CHECK(sim_current_view() == VIEW_SETTINGS && !frame_has("CALIBRATING") && sim_notification_count == notes, "OK on Noise DL or LEFT / RIGHT on Quick Calibration did something");
    sim_list_select(row_of_item(SettingsItemAbout)); sim_tap(KLeft); sim_tap(KRight); sim_hold(KLeft, 1); sim_hold(KRight, 1); sleep_ms(300);
    { SimSettingsModel m; CHECK(settings_model(&m) && m.accordion == NULL && m.blocks.about == 0U && sim_current_view() == VIEW_SETTINGS, "LEFT / RIGHT on the About row do nothing"); }
    close_settings();
    app_quit("settings_view");
}

// The settings screen copies the state at its tick (every UI_TICK_MS): a value changed by another view shows within one tick.
static bool wait_item_text(SettingsItem item, const char* want, int ms) {
    const uint32_t t0 = sim_now_ms();
    do { if(!strcmp(item_text(item), want)) return true; usleep(5000); } while(sim_now_ms() - t0 < (uint32_t)ms);
    return !strcmp(item_text(item), want);
}
// ---- the radar's telemetry: the counters of the session per band and the LAST bar, kept over modes and screens ----
// The count text of the pill whose tag starts at `left` (four pills: FontSecondary on the counter row, baseline 49).
static const char* pill_text(const SimFrame* f, int left, int width) {
    for(int i = 0; i < f->nstr; i++) if(f->y[i] == 49 && f->x[i] > left && f->x[i] < left + width) return f->text[i];
    return "";
}
static bool wait_pill(int left, int width, const char* want, int ms) {
    const uint32_t t = sim_now_ms();
    do { SimFrame f; if(sim_get_frame(&f) && !strcmp(pill_text(&f, left, width), want)) return true; usleep(5000); } while(sim_now_ms() - t < (uint32_t)ms);
    return false;
}
// The LAST bar: inverted (hot) or framed; its frequency text.
// Hot = the bar is a black field with white text (about 65 % black inside it); framed = a white field with black text (14 % empty,
// 40 % with the hit). The probe counts the black pixels of the inside of the bar.
static bool last_bar_hot(const SimFrame* f) {
    int black = 0;
    for(int y = 54; y < 63; y++) for(int x = 2; x < 126; x++) black += f->px[y][x] ? 1 : 0;
    return black > 580;
}
static void s_radar_telemetry(void) {
    write_cfg("VPL3\n381012500\n384012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start in TETRA");
    SimFrame f; sleep_ms(150); CHECK(sim_get_frame(&f) && f.violations == 0, "the radar: %s", f.violation_text);
    CHECK(!strcmp(pill_text(&f, 0, 42), "0") && !strcmp(pill_text(&f, 43, 42), "0") && !strcmp(pill_text(&f, 86, 42), "0"), "three counters at zero: TDL, TUL, PMR");
    CHECK(frame_has_icon(&f, "t_dl", 1, 44) && frame_has_icon(&f, "t_ul", 44, 44) && frame_has_icon(&f, "t_pmr", 87, 44), "the tags of the three pills, in the order TDL, TUL, PMR (2.1)");
    CHECK(sim_frame_has(&f, "---") && frame_has_icon(&f, "t_last", 4, 56) && !last_bar_hot(&f), "the LAST bar before the first hit: '---', framed");
    dump_frame("telemetry_zero");
    // a voice uplink: UL 1, the LAST bar inverted with the hit, its band glyph, its frequency and its peak
    sim_set_carrier(0, 381012500, -70, true, true);
    CHECK(wait_pill(43, 42, "1", 5000), "TUL counts the confirmed event");
    sim_set_carrier(0, 381012500, -70, true, false);
    CHECK(sim_wait_frame_text("381.01250", 2000), "the LAST bar shows the frequency of the hit");
    sleep_ms(1200); CHECK(sim_get_frame(&f) && last_bar_hot(&f) && frame_has_icon(&f, "t_ul", -1, 56), "the LAST bar is inverted after a hit, with the UL glyph");
    dump_frame("telemetry_hot");
    // the counters stay across a visit of the settings and a change of mode
    open_settings(); close_settings();
    CHECK(go_mode(ModePmr, 800), "PMR");
    CHECK(wait_pill(43, 42, "1", 500), "the counters are kept over the settings and the mode");
    sim_set_carrier(2, 446056250, -65, false, true);
    CHECK(wait_pill(86, 42, "1", 5000), "PMR counts the confirmed transmission (one transmission, one event)");
    sim_set_carrier(2, 446056250, -65, false, false);
    // after LAST_HIT_HOT_MS the bar is framed again, the hit stays
    sleep_ms(LAST_HIT_HOT_MS + 1500);
    CHECK(sim_get_frame(&f) && !last_bar_hot(&f) && frame_has_icon(&f, "t_pmr", -1, 56) && sim_frame_has(&f, "446.0"), "the LAST bar is framed again later, with its hit");
    dump_frame("telemetry_cold");
    // a downlink carrier confirmed by the discovery of a full calibration: DL 1
    sim_set_carrier(3, 391012500, -70, false, true);
    sim_tap(KModePrev); sim_tap(KModePrev); CHECK(wait_mode(ModeHybrid, 800), "Hybrid");
    CHECK(discover_now(40000), "the full calibration");
    CHECK(wait_pill(0, 42, "1", 1500), "TDL counts the downlink the discovery confirmed");
    sim_set_carrier(3, 391012500, -70, false, false);
    sleep_ms(200); CHECK(sim_get_frame(&f) && f.violations == 0 && !frame_has_icon(&f, "t_cu", -1, -1), "the three pills fit the radar: %s", f.violation_text);
    dump_frame("telemetry_three");
    app_quit("radar_telemetry");
}

// ABOUT (2.0): the first row of the settings, "By Ciocanul lui Calin", is an accordion. OK long, or three short OK within
// ABOUT_TAP_WINDOW_MS, open it under the row (and close it); Back closes it; leaving the settings closes it. Its text (the
// disclaimer first, the facts of the build and of the Flipper, the author) lies in the list: DOWN scrolls through it line by line
// and then selects Mode, UP reads it back. The text is ASCII (folded), wrapped to the real width of the font, drawn whole.
static bool accordion_state(bool open, int unused1, int unused2) {
    (void)unused1; (void)unused2;
    SimSettingsModel m; if(!settings_model(&m)) return false;
    return open ? (m.accordion != NULL && m.blocks.about > SETTINGS_SHORT_BLOCK_LINES) : (m.accordion == NULL && m.blocks.about == 0U);
}
static bool wait_accordion(bool open, int ms) {
    const uint32_t t = sim_now_ms();
    do { if(accordion_state(open, 0, 0)) return true; usleep(5000); } while(sim_now_ms() - t < (uint32_t)ms);
    return accordion_state(open, 0, 0);
}
// The lines of the accordion on the frame: the strings at x 6 (text) and x 8 (an inverted heading), top to bottom.
static int accordion_frame_lines(const SimFrame* f, int* order, int cap) {
    int n = 0;
    for(int i = 0; i < f->nstr && n < cap; i++) if(f->x[i] == 6 || f->x[i] == 8) order[n++] = i;
    for(int a = 0; a < n; a++) for(int b = a + 1; b < n; b++) if(f->y[order[b]] < f->y[order[a]]) { const int k = order[a]; order[a] = order[b]; order[b] = k; }
    return n;
}
// Reads the open accordion from its row down: DOWN until the selection leaves the row (Mode is selected), every line of every
// frame joined once, in reading order (a line seen on two frames is taken from its first). Returns the DOWN presses that scrolled.
static int accordion_read(char* joined, size_t cap) {
    joined[0] = 0;
    int steps = 0, last_top = -1;
    char seen[128][64]; int nseen = 0;
    for(; steps < 120; steps++) {
        sleep_ms(110);
        SimFrame f; CHECK(sim_get_frame(&f) && f.violations == 0, "accordion frame %d: %s", steps, f.violation_text);
        SimSettingsModel m; CHECK(settings_model(&m), "model");
        int order[16]; const int n = accordion_frame_lines(&f, order, 16);
        for(int k = 0; k < n; k++) {
            const int i = order[k];
            CHECK(f.y[i] >= 13 && f.y[i] <= 64, "an accordion line outside the list: '%s' at y %d", f.text[i], f.y[i]);
            CHECK(sim_text_width(SIM_FONT_SECONDARY, f.text[i]) <= 114 + (f.x[i] == 8 ? 0 : 0), "the line '%s' is wider than the text column", f.text[i]);
            bool dup = false; for(int d = 0; d < nseen; d++) if(!strcmp(seen[d], f.text[i])) dup = true;
            if(!dup && nseen < 128) { snprintf(seen[nseen++], 64, "%s", f.text[i]); strncat(joined, f.text[i], cap - strlen(joined) - 1U); strncat(joined, " ", cap - strlen(joined) - 1U); }
        }
        if(m.nav.selected != SettingsItemAbout) break;                    /* the last line was read: Mode is selected */
        CHECK((int)m.nav.top != last_top, "DOWN did not move the window (top %u)", (unsigned)m.nav.top);
        last_top = (int)m.nav.top;
        sim_tap(KDown);
    }
    return steps;
}
// Everything the owner asked for is in the text, folded the way the screen folds it.
static void accordion_check_text(const char* joined, const char* fap_kb) {
    char want[512];
    const bool ro = (g_lang == VpLanguageRo);
    // 2.0: the facts first (the disclaimer heads the settings list now, it is not in the accordion)
    CHECK(strstr(joined, "Disclaimer") == NULL && strstr(joined, "Avertisment") == NULL, "%s: no disclaimer in the accordion: %s", vp_language_token(g_lang), joined);
    snprintf(want, sizeof want, "%s: %s", T(VpStrInfoVersion), APP_VERSION_FULL);
    CHECK(strstr(joined, want) == joined, "the version '%s' first: %s", want, joined);
    char build[128]; vp_lang_build_text(g_lang, APP_BUILD_STAMP, build, sizeof build);
    CHECK(strstr(build, "Build: ") == build && strcmp(build, "Build: -") != 0 && strstr(joined, build) != NULL, "the build in words '%s': %s", build, joined);
    snprintf(want, sizeof want, "%s: %s", T(VpStrInfoAppFile), fap_kb);
    CHECK(strstr(joined, want) != NULL, "the size of the .fap '%s': %s", want, joined);
    snprintf(want, sizeof want, ro ? "Memorie: 97,7 KB libera din 175,8 KB" : "Heap: 97.7 KB free of 175.8 KB");
    CHECK(strstr(joined, want) != NULL, "the heap of the simulated Flipper '%s': %s", want, joined);
    CHECK(strstr(joined, ro ? "Minimul de memorie libera: 87,9 KB" : "Lowest free heap: 87.9 KB") != NULL, "the lowest free heap: %s", joined);
    CHECK(strstr(joined, "Firmware: mntm-012, API 87.1") != NULL, "the firmware and its API: %s", joined);
    snprintf(want, sizeof want, "%s: %s", T(VpStrInfoRadio), T(sim_ext.present ? VpStrInfoRadioExternal : VpStrInfoRadioInternal));
    CHECK(strstr(joined, want) != NULL, "the radio '%s': %s", want, joined);
    vp_ascii_fold(ABOUT_AUTHOR_NAME, want, sizeof want);
    CHECK(!strcmp(want, "Calin Catalin Alexandru") && strstr(joined, want) != NULL, "the author's name: %s", joined);
    // the address is broken before its "@" (one word wider than a line would be cut anywhere)
    CHECK(strstr(joined, "E-mail: c4talin+flipper @googlemail.com ") != NULL && strstr(joined, "Web: tulceni.ro") != NULL, "the contact lines: %s", joined);
    CHECK(strstr(joined, "DESPRE MINE") != NULL && strstr(joined, "STATUS") != NULL, "the headings: %s", joined);
    CHECK(strstr(joined, "(C, C++, Python, PHP, JS)") != NULL && strstr(joined, "Sun Tzu") != NULL, "the biography and the attribution survive the wrapping: %s", joined);
    // 2.0: the author's Romanian page in every language, nothing of the English page
    static const char* const fragments[] = {"Toate razboaiele se bazeaza pe inselaciune", "retelistica", "prietena", "relatie relaxata", "20+ ani de experienta", "adaptare"};
    for(size_t i = 0; i < sizeof fragments / sizeof fragments[0]; i++) CHECK(strstr(joined, fragments[i]) != NULL, "%s: the Romanian text lost '%s': %s", vp_language_token(g_lang), fragments[i], joined);
    CHECK(strstr(joined, "ABOUT ME") == NULL && strstr(joined, "years of experience") == NULL && strstr(joined, "Lionel Giles") == NULL, "no English page: %s", joined);
    CHECK(strchr(joined, '?') == NULL, "a character was lost to the fold: %s", joined);
    (void)ro;
}

// 2.0: the disclaimer at the head of the list as drawn: the strings at x SIM_HEAD_X, top to bottom, joined by spaces.
static int head_drawn(const SimFrame* f, char* joined, size_t cap) {
    int order[8], n = 0;
    for(int i = 0; i < f->nstr && n < 8; i++) if(f->x[i] == SIM_HEAD_X && f->y[i] > 12) order[n++] = i; // not the title in the header bar
    for(int a = 0; a < n; a++) for(int b = a + 1; b < n; b++) if(f->y[order[b]] < f->y[order[a]]) { const int k = order[a]; order[a] = order[b]; order[b] = k; }
    joined[0] = 0;
    for(int k = 0; k < n; k++) { if(k) strncat(joined, " ", cap - strlen(joined) - 1U); strncat(joined, f->text[order[k]], cap - strlen(joined) - 1U); }
    return n;
}

static void s_about_accordion(void) {
    write_cfg("VPL3\n383012500\n");
    // the .fap the "loader" says the app was launched from: its size is in the accordion
    {   static char fap[12345]; memset(fap, 'F', sizeof fap - 1U); fap[sizeof fap - 1U] = 0;
        char d[400]; sdpath(d, sizeof d, "/apps"); mkdir(d, 0755); sdpath(d, sizeof d, "/apps/Sub-GHz"); mkdir(d, 0755);
        write_named("/apps/Sub-GHz/law_enforcement_sniffer.fap", fap); }
    char fap_kb[24]; vp_about_kilobytes(g_lang, 12344U, fap_kb, sizeof fap_kb);
    app_start();
    CHECK(start_in_tetra(7000), "start");
    open_settings();
    CHECK(sim_text_width(1 /* FontSecondary */, "\xC4\x83") == 0 && sim_text_width(1 /* FontSecondary */, "a") > 0, "the font is expected to have no \"a-breve\": then the ASCII fold is needed");
    const int about = sim_list_count() - 1;
    CHECK(!strcmp(sim_list_label(about), "By Ciocanul lui Calin") && !strcmp(sim_list_label(0), "Mode"), "2.1: the About accordion is the LAST row: '%s'", sim_list_label(about));
    SimFrame f; sleep_ms(120); CHECK(sim_get_frame(&f) && f.violations == 0, "settings: %s", f.violation_text);
    {   char head[256]; CHECK(head_drawn(&f, head, sizeof head) == 3 && !strcmp(head, T(VpStrDisclaimer)), "the disclaimer heads the list: '%s'", head); }
    sim_list_select(about); sleep_ms(150);
    CHECK(sim_get_frame(&f) && f.violations == 0 && frame_has_icon(&f, "s_about", 3, -1), "the emblem on the About row, at the end of the list");
    dump_frame("about_closed");
    // two OK do nothing; three slow OK (more than ABOUT_TAP_WINDOW_MS for the three) do nothing; three quick ones open it
    sim_tap(KOk); sleep_ms(120); sim_tap(KOk); sleep_ms(300);
    CHECK(accordion_state(false, 0, 0), "two OK must not open the accordion");
    sleep_ms(ABOUT_TAP_WINDOW_MS);
    sim_tap(KOk); sleep_ms(400); sim_tap(KOk); sleep_ms(400); sim_tap(KOk); sleep_ms(300);
    CHECK(accordion_state(false, 0, 0), "three OK over more than %u ms must not open the accordion", (unsigned)ABOUT_TAP_WINDOW_MS);
    sleep_ms(ABOUT_TAP_WINDOW_MS);
    sim_tap(KOk); sim_tap(KOk); sim_tap(KOk);
    CHECK(wait_accordion(true, 1000), "three quick OK open the accordion");
    sleep_ms(150); CHECK(sim_get_frame(&f) && f.violations == 0, "the open accordion: %s", f.violation_text);
    dump_frame("about_open");
    // 2.1: the row opens at the top of the window (it is the last one: the list ends with its text), three lines of the text under it
    {   SimSettingsModel m; CHECK(settings_model(&m) && m.nav.selected == SettingsItemAbout, "open: the About row selected (top %u)", (unsigned)m.nav.top);
        int order[16]; const int n = accordion_frame_lines(&f, order, 16);
        CHECK(n == (int)SETTINGS_SHORT_BLOCK_LINES, "three lines under the open row (%d)", n);
        CHECK(n > 0 && f.y[order[0]] == 37 && !strncmp(f.text[order[0]], "Version:", 8), "the version is the first line under the row ('%s' at y %d)",
              n > 0 ? f.text[order[0]] : "-", n > 0 ? f.y[order[0]] : -1);
        bool guide = true; for(int y = 29; y < 29 + 3 * 9; y++) if(!f.px[y][2]) guide = false;
        CHECK(guide, "the guide line at x 2 along the text"); }
    // read it all, line by line: DOWN scrolls until the last line is on the screen, then selects Mode
    static char joined[6144];
    const int steps = accordion_read(joined, sizeof joined);
    {   SimSettingsModel m; CHECK(settings_model(&m) && m.nav.selected == SettingsItemMode, "after the last line DOWN wraps to Mode (the first row)");
        CHECK(steps >= 20 && steps == (int)m.blocks.about - 4 + 1, "one DOWN per line after the row (%d presses, %u lines)", steps, (unsigned)m.blocks.about); }
    NOTE("about (%s): %s", vp_language_token(g_lang), joined);
    accordion_check_text(joined, fap_kb);
    dump_frame("about_after_text");
    // 2.1: the last DOWN wrapped to Mode (the first row); one UP wraps back to the About row, its text still open under it
    sim_tap(KUp); sleep_ms(200);
    {   SimSettingsModel m; CHECK(settings_model(&m) && m.nav.selected == SettingsItemAbout && m.accordion != NULL, "UP from Mode wraps back to the open About row"); }
    // OK long closes it; the list is the list again
    sim_hold(KOk, 2);
    CHECK(wait_accordion(false, 1000), "OK long closes the accordion");
    CHECK(wait_settings_header("26/26", 800), "closed: About is the last row of 26");
    // OK long opens it, Back closes it (the settings stay), Back again returns to the radar
    sim_hold(KOk, 2); CHECK(wait_accordion(true, 1000), "OK long opens the accordion");
    sim_tap(KBack); CHECK(wait_accordion(false, 1000) && sim_current_view() == VIEW_SETTINGS, "Back closes the accordion and stays in the settings");
    // the language: the row and the whole text follow it, also while it is open
    sim_hold(KOk, 2); CHECK(wait_accordion(true, 1000), "open again");
    lang_apply(VpLanguageRo);
    g_lang = VpLanguageRo;
    vp_about_kilobytes(g_lang, 12344U, fap_kb, sizeof fap_kb);
    sim_list_select(sim_list_count() - 1);
    sleep_ms(200);
    CHECK(!strcmp(sim_list_label(sim_list_count() - 1), "De Ciocanul lui Calin"), "the About row in Romanian ('%s')", sim_list_label(sim_list_count() - 1));
    {   SimSettingsModel m; CHECK(settings_model(&m) && m.accordion != NULL && m.nav.selected == SettingsItemAbout, "still open, About selected"); }
    const int steps_ro = accordion_read(joined, sizeof joined);
    CHECK(steps_ro >= 20, "the Romanian text scrolls over many lines (%d)", steps_ro);
    NOTE("about (ro): %s", joined);
    accordion_check_text(joined, fap_kb);
    dump_frame("about_ro");
    // leaving the settings (an action that returns to the radar) closes it and frees its heap
    sim_list_enter(row_of_item(SettingsItemCalibrateQuick));
    CHECK(wait_view(VIEW_RADAR, 1000), "Quick Calibration returns to the radar");
    CHECK(wait_accordion(false, 800), "leaving the settings closed the accordion");
    CHECK(wait_log("Calibration (quick) started", 3000), "the calibration runs");
    sleep_ms(3000);
    open_settings();
    CHECK(accordion_state(false, 0, 0), "the settings open with the accordion closed");
    lang_apply(VpLanguageEn);
    g_lang = VpLanguageEn;
    // a launch path the storage does not know: the size is "unknown", never invented
    snprintf(sim_launch_path, sizeof sim_launch_path, "%s", "/ext/apps/Sub-GHz/gone.fap");
    sim_list_select(sim_list_count() - 1); sim_hold(KOk, 2); CHECK(wait_accordion(true, 1000), "open once more");
    (void)accordion_read(joined, sizeof joined);
    CHECK(strstr(joined, "App file: unknown") != NULL, "a .fap the card does not have: 'unknown': %s", joined);
    snprintf(sim_launch_path, sizeof sim_launch_path, "%s", "/ext/apps/Sub-GHz/law_enforcement_sniffer.fap");
    // Back closes the open accordion even with Mode selected under it; the next Back leaves the settings
    sim_tap(KBack); CHECK(wait_accordion(false, 1000) && sim_current_view() == VIEW_SETTINGS, "Back closes the accordion first, from any row");
    close_settings();
    sim_tap(KOk); CHECK(sim_wait_frame_text("MUTE", 600), "OK short on the radar still mutes");
    sim_tap(KOk); CHECK(wait_gone("MUTE", 800), "MUTE not cleared");
    app_quit("about_accordion");
}


// ---- 2.1, Reset Settings: the row above About; OK deletes settings.cfg and every choice goes back to its default ----
// 2.2: settings.cfg holds every one of `lines` ("key=value\n" ...), each as a line of its own (the keys sit under their comments now)
static bool wait_file_keys(const char* rel, const char* lines, int ms) {
    const char* at = lines;
    while(*at) {
        const char* end = strchr(at, '\n');
        const size_t len = end ? (size_t)(end - at) : strlen(at);
        char needle[96];
        snprintf(needle, sizeof needle, "\n%.*s\n", (int)len, at);
        if(!wait_file_contains(rel, needle, ms)) return false;
        at += len + (end ? 1U : 0U);
    }
    return true;
}

static __attribute__((unused)) bool wait_gone_file(const char* rel, int ms) {
    const uint32_t t = sim_now_ms();
    while(sim_now_ms() - t < (uint32_t)ms) { if(!file_exists(rel)) return true; usleep(20000); }
    return !file_exists(rel);
}
static void s_reset_settings(void) {
    world_first_start();
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "start");
    CHECK(wait_file_contains(PREFS_REL, "\nlanguage=en\n", 3000), "the defaults are in settings.cfg at the first start");
    open_settings();
    CHECK(sim_list_count() == 26 && row_of_item(SettingsItemResetSettings) == 21 && row_of_item(SettingsItemAbout) == 25, "2.2: Reset Settings (22/26) closes group 4");
    // change a choice of every kind
    item_set(SettingsItemAutoScan, 2);
    item_set(SettingsItemAutoCal, 3);
    item_set(SettingsItemThreshold, 1);
    item_set(SettingsItemSensitivity, 3);
    item_set(SettingsItemManual, 5);
    item_set(SettingsItemMute, 1);
    item_set(SettingsItemSiren, 1);
    item_set(SettingsItemCsvLog, 0);
    item_set(SettingsItemDebug, 1);
    item_set(SettingsItemMode, 2);
    static const char* const kept[] = {"\ncsv_log=off\n", "\ndebug_trace=on\n", "\nmode=pmr\n", "\nthreshold=manual\n", "\nsensitivity=3\n", "\nmanual_dbm=-85\n",
                                       "\nmute=on\n", "\nstealth=off\n", "\nsiren=low\n", "\nauto_scan=60\n", "\nauto_calibration=40\n"};
    for(size_t i = 0; i < sizeof kept / sizeof kept[0]; i++) CHECK(wait_file_contains(PREFS_REL, kept[i], 3000), "kept in settings.cfg: %s", kept[i] + 1);
    lang_apply(VpLanguageDe); g_lang = VpLanguageDe;
    CHECK(wait_file_contains(PREFS_REL, "\nlanguage=de\n", 3000), "German is kept");
    // OK on Reset Settings: the app ends by itself, settings.cfg is deleted after every thread stopped, the loader is asked to start
    // the app again from the path it was started from
    const int launches = sim_enqueued_launches;
    sim_enqueued_launch[0] = 0;
    sim_list_select(row_of_item(SettingsItemResetSettings));
    mon_run = false; pthread_join(mon_th, NULL);
    const uint32_t t = sim_now_ms();
    const int closes = settings_beeps(SETTINGS_BEEP_CLOSE_HZ);
    sim_tap(KOk);
    app_finish("reset_settings", t, 3000U);
    CHECK(settings_beeps(SETTINGS_BEEP_CLOSE_HZ) == closes, "the teardown of the app removes the settings screen: that is no closing of it, no beep");
    CHECK(!file_exists(PREFS_REL) && !file_exists(PREFS_TMP_REL), "settings.cfg (and its .tmp) deleted once the app ended");
    CHECK(sim_enqueued_launches == launches + 1 && !strcmp(sim_enqueued_launch, sim_launch_path), "the loader starts the app again from its own path ('%s')", sim_enqueued_launch);
    CHECK(file_exists("/apps_data/law_enforcement_sniffer/uplink.cfg"), "the uplink list stays");
    // the start the loader makes: every choice at its default (the first start of a world without settings.cfg)
    g_lang = VpLanguageEn;
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "the app starts again in Hybrid");
    open_settings();
    CHECK(!strcmp(item_text(SettingsItemLanguage), "English") && item_value(SettingsItemMode) == 0 && !strcmp(item_text(SettingsItemMode), "Hybrid"), "English, Hybrid");
    CHECK(item_value(SettingsItemAutoScan) == 0 && item_value(SettingsItemAutoCal) == 0 && !strcmp(item_text(SettingsItemThreshold), "Auto") &&
          !strcmp(item_text(SettingsItemSensitivity), "+6 dB") && !strcmp(item_text(SettingsItemManual), "-80"), "Auto Scan Off, Auto Calibration Off, Auto, +6 dB, -80 dBm");
    CHECK(item_value(SettingsItemMute) == 0 && item_value(SettingsItemStealth) == 0 && !strcmp(item_text(SettingsItemSiren), "Mid"), "Mute Off, Stealth Off, Siren Mid");
    CHECK(item_value(SettingsItemCsvLog) == 1 && item_value(SettingsItemDebug) == 0 && item_value(SettingsItemGps) == 0, "CSV Log On, Debug Off, GPS Off");
    item_set(SettingsItemCsvLog, 0);
    CHECK(wait_file_contains(PREFS_REL, "\ncsv_log=off\n", 3000) && wait_file_contains(PREFS_REL, "\nlanguage=en\n", 3000) && wait_file_contains(PREFS_REL, "\ngps=off\n", 3000),
          "a later change writes the file again, every key in it");
    close_settings();
    app_quit("reset_settings_2");
}

// ---- 2.2: Clear Reports: every report of reports/ deleted (the folder and any other file stay), the count on the button ----
static void s_clear_reports(void) {
    set_rtc(2026, 11, 5, 14, 7, 9);
    write_log_dir_file("2026-01-01_10-00-00.csv", "old\r\n");
    write_log_dir_file("2026-01-02_10-00-00.CSV", "old\r\n");
    write_log_dir_file("half.tmp", "x");
    write_log_dir_file("notes.txt", "the owner's own file\n");
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "start");
    log_one_alert("clear_reports");
    CHECK(wait_log_file(NAME_2026 ".csv", (int)CSVLOG_FLUSH_MS + 3000), "the alert created the report of this session");
    open_settings();
    const int row = row_of_item(SettingsItemClearReports);
    CHECK(row == 15 && !strcmp(sim_list_label(row), "Clear Reports") && !strcmp(sim_list_text(row), ""), "Clear Reports (16/26), a button at rest");
    sim_list_select(row);
    sim_tap(KOk);
    CHECK(wait_item_text(SettingsItemClearReports, "4", 3000), "the button shows the reports deleted ('%s')", item_text(SettingsItemClearReports));
    CHECK(sim_current_view() == VIEW_SETTINGS, "the settings stay open");
    char names[8][128];
    CHECK(log_names(names, 8) == 0 && log_entries() == 1 && file_exists(LOG_REL "/notes.txt"), "the .csv and .tmp files are gone, notes.txt and the folder stay (%d)", log_entries());
    sleep_ms(SETTINGS_RESET_DONE_MS + 600);
    CHECK(!strcmp(item_text(SettingsItemClearReports), ""), "the button is at rest again");
    close_settings();
    // the log starts over: the next alert creates a new report, from its start line
    log_one_alert("clear_reports (after)");
    CHECK(wait_log_file(NAME_2026 ".csv", (int)CSVLOG_FLUSH_MS + 3000), "the next alert creates the report again");
    app_quit_ms("clear_reports", 3000U);
    if(!log_load("clear_reports", NAME_2026 ".csv", "2026-11-05")) return;
    CHECK(!strcmp(g_log[0].f[COL_EVENT], ev(VpLogSessionStart)) && log_count(VpLogSessionStart, NULL) == 1 && log_count(VpLogAlert, NULL) == 1,
          "the new report: one start, the one alert after the clearing (%d alerts)", log_count(VpLogAlert, NULL));
}

// 2.2 (audit B3): Clear Reports with many reports: collected in batches per pass over the folder, every one deleted, the others kept.
static void s_clear_reports_many(void) {
    set_rtc(2026, 11, 5, 14, 7, 9);
    for(int i = 0; i < 50; i++) {
        char name[64]; snprintf(name, sizeof name, "2025-03-%02d_10-00-%02d.csv", 1 + i / 30, i % 30);
        write_log_dir_file(name, "old\r\n");
    }
    write_log_dir_file("keep_me.txt", "the owner's own file\n");
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "start");
    open_settings();
    const int row = row_of_item(SettingsItemClearReports);
    sim_list_select(row);
    sim_tap(KOk);
    CHECK(wait_item_text(SettingsItemClearReports, "50", 6000), "the button shows 50 reports deleted ('%s')", item_text(SettingsItemClearReports));
    char names[8][128];
    CHECK(log_names(names, 8) == 0 && file_exists(LOG_REL "/keep_me.txt"), "no report is left, the owner's file stays");
    close_settings();
    app_quit_ms("clear_reports_many", 3000U);
}

// ---- 2.2: a settings.cfg edited by hand on a phone: a byte order mark, CR LF, any case, comments, no magic line, longer than 640 B ----
static void s_prefs_hand_edit(void) {
    char file[2600];
    int at = snprintf(file, sizeof file, "\xEF\xBB\xBF# my settings, edited on the phone\r\n");
    for(int i = 0; i < 20; i++) at += snprintf(file + at, sizeof file - (size_t)at, "# a long note of the owner, line %02d, about nothing in particular\r\n", i);
    at += snprintf(file + at, sizeof file - (size_t)at, "Language = EN   # English\r\nMODE=TETRA\r\nthreshold = Manual\r\nmanual_dbm = -70 # in dBm\r\n"
                                                      "Mute=ON\r\nsiren = High\r\nauto_calibration = 20\r\nunknown_key=1\r\nsensitivity=99\r\n");
    CHECK(at > 1000 && at < (int)sizeof file, "the file is longer than the 640 B of 2.1 (%d B)", at);
    write_named(PREFS_REL, file);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(9000), "mode=TETRA is taken: the radar starts in TETRA");
    open_settings();
    CHECK(!strcmp(item_text(SettingsItemThreshold), "Manual") && !strcmp(item_text(SettingsItemManual), "-70") && item_value(SettingsItemMute) == 1, "Manual, -70 dBm, Mute On");
    CHECK(!strcmp(item_text(SettingsItemSiren), "High") && item_value(SettingsItemAutoCal) == 2 && !strcmp(item_text(SettingsItemAutoCal), "20 m"), "Siren High, Auto Calibration 20 m");
    CHECK(!strcmp(item_text(SettingsItemSensitivity), "+6 dB"), "a value out of its range keeps the default (+6 dB)");
    CHECK(sim_log_contains("settings.cfg: 7 accepted, 2 skipped"), "the log counts the lines understood and skipped");
    // the next change writes the whole file back, every key under its comment
    item_set(SettingsItemStealth, 1);
    CHECK(wait_file_contains(PREFS_REL, "VPS1\n# ", 3000) && wait_file_contains(PREFS_REL, "\nmode=tetra\n", 3000) && wait_file_contains(PREFS_REL, "\nstealth=on\n", 3000) &&
          wait_file_contains(PREFS_REL, "\nauto_calibration=20\n", 3000) && wait_file_contains(PREFS_REL, "\n# custom_file: ", 3000), "written back whole, with its comments");
    item_set(SettingsItemStealth, 0);
    close_settings();
    app_quit("prefs_hand_edit");
}

// ---- 2.1: every setting is persistent: kept in settings.cfg at every change, and back at the next start ----
static void s_settings_persist(void) {
    world_first_start();
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "the first start is in Hybrid");
    CHECK(wait_file_keys(PREFS_REL, "mode=hybrid\nthreshold=auto\nsensitivity=14\nmanual_dbm=-80\nmute=off\nstealth=off\nsiren=mid\nauto_scan=off\nauto_calibration=off\n", 3000), "the defaults are in settings.cfg at the first start");
    open_settings();
    CHECK(!strcmp(item_text(SettingsItemAutoScan), "Off") && item_row(SettingsItemAutoScan) == item_row(SettingsItemAntenna) + 1, "2.2: Auto Scan follows Antenna in group 1, Off");
    item_set(SettingsItemMode, 2);
    item_set(SettingsItemThreshold, 1);
    item_set(SettingsItemSensitivity, 3);
    item_set(SettingsItemManual, 5);
    item_set(SettingsItemMute, 1);
    item_set(SettingsItemStealth, 1);
    item_set(SettingsItemSiren, 1);
    item_set(SettingsItemAutoScan, 3);
    CHECK(!strcmp(item_text(SettingsItemAutoScan), "90 m"), "Auto Scan 90 m");
    CHECK(wait_file_keys(PREFS_REL, "mode=pmr\nthreshold=manual\nsensitivity=3\nmanual_dbm=-85\nmute=on\nstealth=on\nsiren=low\nauto_scan=90\n", 3000), "every change is in the file");
    close_settings();
    CHECK(wait_mode(ModePmr, 6000), "the radar in PMR");
    // a mode chosen on the radar is kept too
    sim_tap(KModePrev);
    CHECK(wait_mode(ModeMonitorUl, 1500), "UP: TETRA");
    CHECK(wait_file_contains(PREFS_REL, "mode=tetra\n", 3000), "the radar's choice is kept");
    app_quit("settings_persist (changed)");
    // the next start: everything is back
    sim_log_clear();
    app_start();
    CHECK(wait_mode(ModeMonitorUl, 7000), "the start is in TETRA, the mode it was left in");
    CHECK(sim_log_contains("start: 1 uplinks loaded, mode MONITOR_UL"), "the start's log names the saved mode");
    open_settings();
    CHECK(!strcmp(item_text(SettingsItemThreshold), "Manual") && !strcmp(item_text(SettingsItemSensitivity), "+17 dB") && !strcmp(item_text(SettingsItemManual), "-85"), "Manual, +17 dB, -85 dBm are back");
    CHECK(item_value(SettingsItemMute) == 1 && item_value(SettingsItemStealth) == 1 && !strcmp(item_text(SettingsItemSiren), "Low") && !strcmp(item_text(SettingsItemAutoScan), "90 m"), "Mute, Stealth, Siren Low and Auto Scan 90 m are back");
    close_settings();
    app_quit("settings_persist (restored)");
    // a file written by hand (or by 2.0 with Remember Mode off: that key is retired, the saved mode is used): the values are taken as written
    world_prefs("remember_mode=off\nsaved_mode=pmr\nsensitivity=7\nauto_scan=30\n");
    app_start();
    CHECK(wait_mode(ModePmr, 7000), "a file of 2.0: the saved mode is the start, the retired switch is dropped");
    open_settings();
    CHECK(!strcmp(item_text(SettingsItemSensitivity), "+13 dB") && !strcmp(item_text(SettingsItemAutoScan), "30 m") && !strcmp(item_text(SettingsItemThreshold), "Auto"), "+13 dB, 30 m, Auto");
    close_settings();
    app_quit("settings_persist (hand written)");
    // 2.1: a settings.cfg of 1.2 .. 2.0 that remembers the Custom mode (saved_mode=custom, with its retired keys) starts in Hybrid, with no complaint
    world_prefs("custom=on\ncustom_source=csv\nsiren_tone=orga\nremember_mode=on\nsaved_mode=custom\n");
    sim_log_clear();
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "a saved CUSTOM (a file of 2.0): Hybrid, the mode does not exist any more");
    CHECK(sim_log_contains("settings.cfg: 6 accepted, 0 skipped"), "the retired keys are accepted, none is skipped");
    app_quit("settings_persist (a file of 2.0)");
    // damaged values are skipped: the defaults stay
    world_prefs("mode=warp\nsensitivity=99\nauto_scan=7\n");
    sim_log_clear();
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "a saved mode the app does not know: Hybrid");
    CHECK(sim_log_contains("settings.cfg: 1 accepted, 3 skipped"), "the three damaged values are skipped (language is the one accepted)");
    open_settings();
    CHECK(!strcmp(item_text(SettingsItemSensitivity), "+6 dB") && !strcmp(item_text(SettingsItemAutoScan), "Off"), "the defaults stay");
    close_settings();
    app_quit("settings_persist (damaged)");
}

// ---- 2.1, Auto Scan: the full calibration of BACK short, by itself, every 30 / 60 / 90 mutes (the tick is moved forward: the minutes are not waited for) ----
#define MIN_MS 60000U
// A scan that was started has run to its end: its last line (the noise floors) is in the log, and the radar shows its mode again.
static bool scan_done(void) {
    const bool logged = wait_log("Noise floor DL", 40000);
    sleep_ms(400);
    return logged && wait_mode(ModeHybrid, 3000);
}
static void s_auto_scan(void) {
    world_first_start();
    write_cfg("VPL3\n381012500\n");
    world_prefs("auto_scan=30\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "start (the quick calibration of every start ran)");
    sim_log_clear();
    sim_tick_jump(29U * MIN_MS);
    sleep_ms(1500);
    CHECK(!sim_log_contains("Auto full scan") && !sim_log_contains("Calibration (full) started"), "29 minutes after the start: no scan yet");
    sim_tick_jump(2U * MIN_MS);
    CHECK(wait_log("Auto full scan", 3000) && wait_log("Calibration (full) started", 3000), "31 minutes: the full scan starts by itself, the one of BACK short");
    CHECK(scan_done(), "the scan ran to its end, the radar is back");
    // the scan restarted the clock: 19 minutes later nothing, 2 more and the next one
    sim_log_clear();
    sim_tick_jump(29U * MIN_MS);
    sleep_ms(1500);
    CHECK(!sim_log_contains("Auto full scan"), "the clock restarted at the end of the scan: nothing after 29 minutes");
    // a key of the owner (BACK short) restarts the clock too
    sim_tick_jump(2U * MIN_MS);
    CHECK(wait_log("Auto full scan", 3000), "and the second scan comes");
    CHECK(scan_done(), "the second scan ends");
    // Off: never, however long it takes
    open_settings();
    item_set(SettingsItemAutoScan, 0);
    close_settings();
    sleep_ms(600);
    sim_log_clear();
    sim_tick_jump(200U * MIN_MS);
    sleep_ms(1500);
    CHECK(!sim_log_contains("Auto full scan"), "Off: no scan after 200 minutes");
    // 45 and 90: not before their time
    open_settings();
    item_set(SettingsItemAutoScan, 2);
    close_settings();
    sleep_ms(600);
    sim_log_clear();
    sim_tick_jump(59U * MIN_MS);
    sleep_ms(1500);
    CHECK(!sim_log_contains("Auto full scan"), "60 m: nothing after 44 minutes");
    sim_tick_jump(2U * MIN_MS);
    CHECK(wait_log("Auto full scan", 3000), "60 m: the scan after 46");
    CHECK(scan_done(), "the scan ends");
    open_settings();
    item_set(SettingsItemAutoScan, 3);
    close_settings();
    sleep_ms(600);
    sim_log_clear();
    sim_tick_jump(89U * MIN_MS);
    sleep_ms(1500);
    CHECK(!sim_log_contains("Auto full scan"), "90 m: nothing after 89 minutes");
    sim_tick_jump(2U * MIN_MS);
    CHECK(wait_log("Auto full scan", 3000), "90 m: the scan after 91");
    CHECK(scan_done(), "the scan ends");
    // BACK short by the owner restarts the clock too: 30 m, 19 minutes, the owner's full calibration, 2 more minutes: nothing
    open_settings();
    item_set(SettingsItemAutoScan, 1);
    close_settings();
    sleep_ms(600);
    sim_log_clear();
    sim_tick_jump(29U * MIN_MS);
    sleep_ms(800);
    CHECK(discover_now(40000), "the owner's full calibration (BACK short) ran");
    sleep_ms(400);
    sim_tick_jump(2U * MIN_MS);
    sleep_ms(1500);
    CHECK(!sim_log_contains("Auto full scan"), "the calibration of the owner restarted the clock: nothing 2 minutes after it");
    app_quit("auto_scan");
}

// ---- 2.0: the data of Vine Politia PRO 1.x (/ext/apps_data/vine_politia) is taken over once, at the first start of 2.0 ----
#define LEGACY_DIR_REL "/apps_data/vine_politia"
static void s_legacy_migration(void) {
    char d[400], b[512];
    sdpath(d, sizeof d, "/apps_data"); mkdir(d, 0755);
    sdpath(d, sizeof d, LEGACY_DIR_REL); mkdir(d, 0755);
    write_named(LEGACY_DIR_REL "/uplink.cfg", "VPL3\n381012500\n383012500\n");
    write_named(LEGACY_DIR_REL "/settings.cfg", "VPS1\nlanguage=ro\nsiren_tone=orga\n");
    // write_named() makes the app's folder; the card of a first start of 2.0 has none: removed after the files of 1.x are written
    sdpath(d, sizeof d, CFG_DIR); { char cmd[480]; snprintf(cmd, sizeof cmd, "rm -rf '%s'", d); CHECK(system(cmd) == 0, "rm"); }
    CHECK(!file_exists(CFG_DIR) && file_exists(LEGACY_DIR_REL "/uplink.cfg"), "the card of a 1.x user");
    g_lang = VpLanguageRo;
    app_start();
    CHECK(wait_log("The data of 1.x was taken over", 3000), "the old folder is taken over");
    CHECK(!file_exists(LEGACY_DIR_REL) && file_exists("/apps_data/law_enforcement_sniffer/uplink.cfg"), "the folder moved whole");
    CHECK(wait_mode(ModeHybrid, 8000), "start (in Romanian, the choice of 1.x)");
    CHECK(frame_has("ACTIV") && sim_log_contains("2 uplinks loaded"), "the language and the two uplinks of 1.x are in use");
    CHECK(wait_file_contains(PREFS_REL, "siren_tone=orga\n", 3000), "settings.cfg of 1.x moved as it was (2.1 reads its organ as Classic)");
    app_quit("legacy_migration (moved)");
    // both folders: the new one is used, the old one is left alone (never merged)
    sdpath(d, sizeof d, LEGACY_DIR_REL); mkdir(d, 0755);
    write_named(LEGACY_DIR_REL "/uplink.cfg", "VPL3\n385012500\n");
    sim_log_clear();
    app_start();
    CHECK(wait_log("exist: old one kept", 3000), "both folders: the old one is left alone");
    CHECK(wait_mode(ModeHybrid, 8000) && sim_log_contains("2 uplinks loaded"), "the new folder's list is the one in use");
    CHECK(file_exists(LEGACY_DIR_REL "/uplink.cfg") && read_named(LEGACY_DIR_REL "/uplink.cfg", b, sizeof b) && !strcmp(b, "VPL3\n385012500\n"), "the old folder is untouched");
    app_quit("legacy_migration (both)");
    g_lang = VpLanguageEn;
}

// ---- 2.2: Auto Calibration: a quick calibration by itself (the floors, the uplink list kept), the clock shared with every calibration ----
static void s_auto_calibration(void) {
    world_first_start();
    write_cfg("VPL3\n381012500\n");
    world_prefs("auto_calibration=5\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "start (the quick calibration of every start ran)");
    open_settings();
    CHECK(item_value(SettingsItemAutoCal) == 1 && !strcmp(item_text(SettingsItemAutoCal), "5 m"), "settings.cfg gave 5 m ('%s')", item_text(SettingsItemAutoCal));
    close_settings();
    sim_log_clear();
    sim_tick_jump(4U * MIN_MS);
    sleep_ms(1500);
    CHECK(!sim_log_contains("Auto quick calibration"), "4 minutes after the start: nothing yet");
    sim_tick_jump(2U * MIN_MS);
    CHECK(wait_log("Auto quick calibration", 3000), "6 minutes: the quick calibration starts by itself");
    CHECK(scan_done(), "it ran to its end, the radar is back");
    CHECK(!sim_log_contains("Auto full scan"), "a quick calibration, not the full scan");
    char cfg[512];
    CHECK(read_cfg(cfg, sizeof cfg) && strstr(cfg, "381012500"), "the uplink list is kept");
    // the clock restarted with it: nothing 4 minutes later, then the next one
    sim_log_clear();
    sim_tick_jump(4U * MIN_MS);
    sleep_ms(1500);
    CHECK(!sim_log_contains("Auto quick calibration"), "the clock restarted at its end");
    sim_tick_jump(2U * MIN_MS);
    CHECK(wait_log("Auto quick calibration", 3000) && scan_done(), "and the next one comes");
    // 180 m: not before its time; Off: never
    open_settings();
    item_set(SettingsItemAutoCal, 6);
    close_settings();
    CHECK(wait_file_contains(PREFS_REL, "\nauto_calibration=180\n", 3000), "180 m kept in settings.cfg");
    sim_log_clear();
    sim_tick_jump(170U * MIN_MS);
    sleep_ms(1500);
    CHECK(!sim_log_contains("Auto quick calibration"), "180 m: nothing after 170 minutes");
    sim_tick_jump(12U * MIN_MS);
    CHECK(wait_log("Auto quick calibration", 3000) && scan_done(), "182 minutes: the quick calibration");
    open_settings();
    item_set(SettingsItemAutoCal, 0);
    close_settings();
    sleep_ms(600);
    sim_log_clear();
    sim_tick_jump(400U * MIN_MS);
    sleep_ms(1500);
    CHECK(!sim_log_contains("Auto quick calibration"), "Off: never");
    app_quit("auto_calibration");
}
