// 2.0 scenarios: the GPS row locked without the dev board or in safe mode, and the start that gives up when the module is silent.
// Included by scenarios.c after scenarios_heap.inc and scenarios_lang_packs.inc (it uses heap_at_rest and the GPS helpers).

// ---- 2.0: no dev board at the start: the GPS row is locked (Off, its keys ignored, its note), whatever settings.cfg says ----
static void s_gps_locked(void) {
    sim_ext_configure(false, 0); // the suite on a module (SIM_EXT) must not put one on the header here
    world_prefs("gps=on\n");
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000) && wait_log("Radio: internal CC1101", 3000), "start on the internal chip");
    sleep_ms(1500);
    CHECK(sim_serial_acquires == 0 && sim_expansion_disabled == 0, "no GPS without the dev board: no USART, the expansion service untouched");
    open_settings();
    const int row = item_row(SettingsItemGps);
    sim_list_select(row + 1); sim_tap(KUp); // 2.1: arriving from below shows the row with its note under it
    sleep_ms(150);
    {   SimFrame f; char note[256] = "";
        CHECK(sim_get_frame(&f) && f.violations == 0, "the locked row: %s", f.violation_text);
        CHECK(!strcmp(item_text(SettingsItemGps), "Off"), "the row says Off ('%s')", item_text(SettingsItemGps));
        CHECK(gps_note_drawn(&f, note, sizeof note) >= 1 && !strcmp(note, "Needs an external dev board with a GPS module."), "the note under the locked row: '%s'", note);
        dump_frame("gps_locked"); }
    sim_tap(KOk); sleep_ms(120); sim_tap(KRight); sleep_ms(120); sim_tap(KLeft); sleep_ms(400);
    {   SimSettingsModel m; CHECK(settings_model(&m) && m.values.gps_locked && m.nav.selected == SettingsItemGps, "still locked, still selected"); }
    CHECK(!strcmp(item_text(SettingsItemGps), "Off") && sim_serial_acquires == 0, "OK, RIGHT and LEFT do nothing");
    CHECK(wait_file_contains(PREFS_REL, "\ngps=on\n", 1000), "settings.cfg keeps the owner's choice for a start with the dev board");
    // in every language the note fits under the row (at most three lines, nothing cut)
    for(int i = 0; i < (int)VpLanguageCount; i++) {
        const VpLanguage language = vp_language_at((uint32_t)i);
        lang_apply(language); g_lang = language;
        sim_list_select(item_row(SettingsItemGps));
        sleep_ms(150);
        SimSettingsModel m; CHECK(settings_model(&m) && m.gps_note.laid_out && m.gps_note.language == language && !m.gps_note.cut && m.blocks.gps_note >= 1U,
                                  "%s: the note is laid out whole (%u lines, cut %d)", vp_language_token(language), (unsigned)m.blocks.gps_note, (int)m.gps_note.cut);
        CHECK(settings_wait_fit(vp_language_token(language)), "%s: the locked row fits", vp_language_token(language));
    }
    lang_apply(VpLanguageEn); g_lang = VpLanguageEn;
    close_settings();
    app_quit("gps_locked");
}

// ---- 2.0: a module that says nothing within GPS_NMEA_WAIT_MS (a wrong wire, no module, a GLONASS-only talker): everything given
//      back (USART, thread, RAM, 5 V), the switch Off and kept ----
static void s_gps_silent_off(void) {
    sim_ext_configure(true, 0);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000) && wait_log("Radio: external CC1101", 3000), "start on the dev board");
    sleep_ms(800);
    const long heap_off = heap_at_rest();
    open_settings();
    for(int round = 0; round < 2; round++) {
        sim_log_clear();
        item_set(SettingsItemGps, 1);
        CHECK(wait_serial_acquired(round + 1, 2000), "round %d: on, the USART taken", round);
        const uint32_t started = sim_now_ms();
        for(int k = 0; round == 1 && k < 4; k++) { gps_send("GLGSV,1,1,00"); sleep_ms(500); } // round 1: a talker that is not $GP / $GN
        CHECK(wait_log("GPS: no $GP / $GN sentence within 3 s: switched off", 5000), "round %d: given up", round);
        const uint32_t took = sim_now_ms() - started;
        CHECK(took >= GPS_NMEA_WAIT_MS - 100U && took <= GPS_NMEA_WAIT_MS + 1500U, "round %d: after about 3 s (%u ms)", round, (unsigned)took);
        gps_wait_released(2000);
        CHECK(sim_serial_is_free() && sim_serial_releases == round + 1 && sim_expansion_disabled == 0, "round %d: the USART and the expansion service given back", round);
        CHECK(wait_gps_status(VpGpsOff, 1000) && !strcmp(item_text(SettingsItemGps), "Off") && wait_file_contains(PREFS_REL, "\ngps=off\n", 3000),
              "round %d: the switch is Off, and kept", round);
        sleep_ms(500);
        CHECK(sim_serial_acquires == round + 1, "round %d: no new attempt by itself", round);
    }
    close_settings();
    sleep_ms(500);
    CHECK(heap_at_rest() == heap_off, "the heap is the one before the GPS (%ld, %ld)", heap_at_rest(), heap_off);
    app_quit("gps_silent_off");
}

// ---- 2.0: safe mode (an earlier crash switched a feature off) locks the GPS row, even with the dev board; cleared, it is usable ----
static void s_gps_safe_mode(void) {
    sim_ext_configure(true, 0);
    world_prefs("gps=on\n");
    write_named(DIAG_REL, "VP1 a=00 q=08 l=08 c=1\n"); // the siren was switched off by an earlier crash: the probe still runs
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000) && wait_log("Radio: external CC1101", 3000), "start on the dev board, in safe mode");
    sleep_ms(1500);
    CHECK(sim_serial_acquires == 0, "no GPS in safe mode");
    open_settings();
    {   SimSettingsModel m; CHECK(settings_model(&m) && m.values.gps_locked && m.values.safe_mode, "locked in safe mode"); }
    CHECK(!strcmp(item_text(SettingsItemGps), "Off"), "the row says Off");
    sim_list_enter(row_of_item(SettingsItemSafeMode)); // OK clears safe mode
    CHECK(wait_diag("VP1 a=00 q=00 l=00 c=0", 2000), "safe mode cleared");
    CHECK(wait_serial_acquired(1, 3000), "the GPS of settings.cfg starts once safe mode is gone");
    gps_send("GPGSV,1,1,00");
    CHECK(wait_gps_status(VpGpsSearching, 1500) && !strcmp(item_text(SettingsItemGps), "On"), "the row is On again");
    close_settings();
    app_quit("gps_safe_mode");
}

// ---- 2.0: the disclaimer heads the settings list in every language: at most three lines, nothing cut, the first row whole under it
//      with the window at the top, and UP / DOWN around it ----
static void s_settings_head(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "start");
    open_settings();
    for(int i = 0; i < (int)VpLanguageCount; i++) {
        const VpLanguage language = vp_language_at((uint32_t)i);
        if(language != g_lang) { lang_apply(language); g_lang = language; }
        sim_list_select(0);
        sleep_ms(150);
        SimSettingsModel m; SimFrame f; char head[256];
        CHECK(settings_model(&m) && m.head.laid_out && m.head.language == language && !m.head.cut && m.head.count >= 1U && m.head.count <= 3U &&
              m.blocks.head == m.head.count, "%s: the disclaimer laid out whole (%u lines, cut %d)", vp_language_token(language), (unsigned)m.head.count, (int)m.head.cut);
        CHECK(m.nav.selected == SettingsItemMode && m.nav.top == 0U, "%s: the first row selected, the window at the top (%u)", vp_language_token(language), (unsigned)m.nav.top);
        CHECK(sim_get_frame(&f) && f.violations == 0, "%s: %s", vp_language_token(language), f.violation_text);
        CHECK(head_drawn(&f, head, sizeof head) == (int)m.head.count && !strcmp(head, vp_str(language, VpStrDisclaimer)),
              "%s: the disclaimer drawn above the first row: '%s'", vp_language_token(language), head);
        CHECK(frame_has_icon(&f, "s_mode", 3, 15 + 9 * (int)m.head.count), "%s: the first row whole under it", vp_language_token(language));
        CHECK(settings_wait_fit(vp_language_token(language)), "%s: the screen fits", vp_language_token(language));
        // DOWN: the second row; UP: the head again; UP once more wraps to the last row; DOWN wraps back to the head
        sim_tap(KDown); sleep_ms(120);
        CHECK(settings_model(&m) && m.nav.selected == SettingsItemThreshold, "%s: DOWN selects Threshold (2.2: the second row)", vp_language_token(language));
        sim_tap(KUp); sleep_ms(120);
        CHECK(settings_model(&m) && m.nav.selected == SettingsItemMode && m.nav.top == 0U, "%s: UP shows the head again", vp_language_token(language));
        sim_tap(KUp); sleep_ms(120);
        CHECK(settings_model(&m) && m.nav.selected == SettingsItemAbout, "%s: UP wraps to the last row (About)", vp_language_token(language));
        sim_tap(KDown); sleep_ms(120);
        CHECK(settings_model(&m) && m.nav.selected == SettingsItemMode && m.nav.top == 0U, "%s: DOWN wraps to the head", vp_language_token(language));
        if(language == VpLanguageEn || language == VpLanguageRo || language == VpLanguageDe) {
            char name[32]; snprintf(name, sizeof name, "settings_head_%s", vp_language_token(language)); dump_frame(name);
        }
    }
    lang_apply(VpLanguageEn); g_lang = VpLanguageEn;
    close_settings();
    app_quit("settings_head");
}
