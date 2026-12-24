// 1.1 scenarios: the languages of the screens and settings.cfg (2.1: the language and the switches; the Custom band and the siren sound are gone).
// Included by scenarios.c. 1.2: English is the language of the first start.
// Every scenario drives the REAL app: the settings list, the radar, the calibration screen, the radio worker that
// writes settings.cfg, and the start-up that reads it.

static bool wait_file_contains(const char* rel, const char* needle, int ms) {
    const uint32_t t = sim_now_ms(); char b[4096];
    while(sim_now_ms() - t < (uint32_t)ms) { if(read_named(rel, b, sizeof b) && strstr(b, needle)) return true; usleep(20000); }
    return false;
}

// 2.2: settings.cfg holds the defaults in `language`, every key under its comment (the image of vp_prefs_format, checked key by key by
// the logic tests): byte for byte.
static bool prefs_file_is_default(const char* b, VpLanguage language) {
    VpPrefs p;
    vp_prefs_default(&p);
    p.language = language;
    char want[PREFS_TEXT_MAX];
    const size_t n = vp_prefs_format(&p, want, sizeof want);
    return (n > 0U) && !strcmp(b, want) && strstr(b, "\ncsv_log=on\n") && strstr(b, "\nauto_calibration=off\n") && strstr(b, "\nsound_type=builtin\n");
}

// The rows of the screen, in order (2.1: all of them, always).
static int lang_expected_rows(SettingsItem* rows) {
    for(int i = 0; i < (int)SettingsItemCount; i++) rows[i] = (SettingsItem)i;
    return (int)SettingsItemCount;
}
// Every row carries the label the app gives it in the world's language (the whole screen follows the Language row at once).
static void lang_check_labels(const char* what) {
    SettingsItem rows[SettingsItemCount];
    const int n = lang_expected_rows(rows);
    CHECK(sim_list_count() == n, "%s: %d rows (%d expected)", what, sim_list_count(), n);
    for(int i = 0; i < sim_list_count() && i < n; i++) {
        const char* want = vp_settings_label(rows[i], g_lang);
        CHECK(!strcmp(sim_list_label(i), want), "%s: row %d is '%s', the %s label is '%s'", what, i, sim_list_label(i), vp_language_token(g_lang), want);
    }
}
// The rows of the settings screen by the item (1.2: the position of a row depends on the rows shown above it).
static int item_row(SettingsItem which) {
    const int row = row_of_item(which);
    CHECK(row >= 0, "the row '%s' is not on the screen", vp_settings_label(which, g_lang));
    return row;
}
static const char* item_text(SettingsItem which) { return sim_list_text(item_row(which)); }
static int item_value(SettingsItem which) { return sim_list_value(item_row(which)); }
static void item_set(SettingsItem which, int value) { sim_list_set(item_row(which), value); }
static void item_enter(SettingsItem which) { sim_list_enter(item_row(which)); }

// 1.2: the settings screen as drawn: every label ends at least 3 px before the control of its row. The label is the string at
// x 18 (its baseline 12 px under the top of its row); the 3 columns after it, over the height of a control (rows top + 3 ..
// top + 13), must be white. The frame monitor checks the rest of every frame (inside the screen, ASCII, no text over another).
static bool settings_frame_fits(const SimFrame* f, char* why, size_t cap) {
    for(int i = 0; i < f->nstr; i++) {
        if(f->x[i] != 18 || f->font[i] != SIM_FONT_SECONDARY) continue;
        if(strstr(vp_str(g_lang, VpStrGpsNote), f->text[i]) != NULL) continue; // 2.0: a line of the note under the GPS row has no control beside it
        const int top = f->y[i] - 12, right = 18 + sim_text_width(SIM_FONT_SECONDARY, f->text[i]);
        for(int x = right; x < right + 3 && x < 128; x++) for(int y = top + 3; y <= top + 13 && y < 64; y++) {
            if(y >= 0 && f->px[y][x]) { snprintf(why, cap, "the label '%s' touches its control at (%d, %d)", f->text[i], x, y); return false; }
        }
    }
    return true;
}
// 1.2: every label drawn on the settings screen is the label of one of the rows in the language of the screens (g_lang). The labels are
// looked up at draw time: a screen that draws one language while the state says another cannot pass.
static bool settings_frame_language(const SimFrame* f, char* why, size_t cap) {
    for(int i = 0; i < f->nstr; i++) {
        if(f->x[i] != 18 || f->font[i] != SIM_FONT_SECONDARY) continue;
        bool known = false;
        for(int item = 0; item < SettingsItemCount && !known; item++) known = !strcmp(f->text[i], vp_settings_label((SettingsItem)item, g_lang));
        known = known || (strstr(vp_str(g_lang, VpStrGpsNote), f->text[i]) != NULL); // 2.0: a line of the note under the GPS row
        known = known || (strstr("custom_melody.csv", f->text[i]) != NULL) || (strstr(vp_str(g_lang, VpStrCustomNoFile), f->text[i]) != NULL); // the note of Custom File
        if(!known) { snprintf(why, cap, "the label '%s' is not a label of the %s screens", f->text[i], vp_language_token(g_lang)); return false; }
    }
    return true;
}
static bool settings_wait_fit(const char* what) {
    sleep_ms(120); // the next frame of the GUI thread
    SimFrame f; char why[160] = "", language[160] = "";
    const bool drawn = sim_get_frame(&f);
    CHECK(drawn && f.violations == 0, "%s: %s", what, f.violation_text);
    CHECK(drawn && settings_frame_fits(&f, why, sizeof why), "%s: %s", what, why);
    CHECK(drawn && settings_frame_language(&f, language, sizeof language), "%s: %s", what, language);
    return drawn && f.violations == 0 && why[0] == 0 && language[0] == 0;
}

// The keys of settings.cfg after the language (2.0: the session log, the trace, the GPS, the mode and every other setting), all at their defaults.

// 2.0: the Language row lists fourteen languages: LEFT / RIGHT move the one it shows (nothing is applied), OK applies it.
static bool language_is(const SimSettingsModel* m, int language, int unused) { (void)unused; return (int)m->values.language == language; }
static void lang_apply(VpLanguage language) {
    const int row = item_row(SettingsItemLanguage);
    sim_list_select(row);
    const int want = (int)vp_language_position(language);
    for(int guard = 0; guard < 32 && sim_list_value(row) != want; guard++) {
        const int now = sim_list_value(row);
        sim_tap(want > now ? KRight : KLeft);
        if(!settings_wait(has_value, row, now + (want > now ? 1 : -1), 1500)) break;
    }
    CHECK(sim_list_value(row) == want, "the Language row shows %s (%d)", vp_language_name(language), sim_list_value(row));
    sim_tap(KOk);
    CHECK(settings_wait(language_is, (int)language, 0, 3000), "OK applies %s", vp_language_name(language));
}

// ---- the very first start: no settings.cfg, the app speaks English (1.2); 2.0: settings.cfg is written with the defaults ----
static void s_lang_first_start_en(void) {
    world_first_start();
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(g_lang == VpLanguageEn && !strcmp(mode_line(ModeHybrid), "Hybrid") && wait_mode(ModeHybrid, 7000), "the first start must speak English (1.2)");
    CHECK(frame_has("LIVE") && frame_has("THR") && frame_has("Sens 14"), "the radar rows in English");
    CHECK(sim_log_contains("Preferences: language en (defaults)"), "the defaults must be logged");
    dump_frame("radar_en_first_start");
    open_settings();
    lang_check_labels("first start");
    CHECK(!strcmp(item_text(SettingsItemMode), "Hybrid") && !strcmp(item_text(SettingsItemMute), "Off") && !strcmp(item_text(SettingsItemSiren), "Mid") &&
          !strcmp(item_text(SettingsItemLanguage), "English") && item_value(SettingsItemLanguage) == 0,
          "the values in English: '%s' '%s' '%s' '%s'", item_text(SettingsItemMode), item_text(SettingsItemMute), item_text(SettingsItemSiren), item_text(SettingsItemLanguage));
    CHECK(row_of("By Ciocanul lui Calin") == sim_list_count() - 1 && row_of("Language") == row_of("Safe Mode") + 1, "2.2: the About accordion is the last row, Language follows Safe Mode");
    settings_wait_fit("the first start's settings");
    dump_frame("settings_en_first_start");
    close_settings();
    sim_tap(KOk); CHECK(sim_wait_frame_text("MUTE", 600), "mute: MUTE");
    sim_tap(KOk); CHECK(sim_wait_frame_text("LIVE", 800), "live again: LIVE");
    app_quit("lang_first_start_en");
    // 2.0: the first start writes settings.cfg with the defaults, so the owner finds every choice in the file
    {   char b[4096];
        CHECK(read_named(PREFS_REL, b, sizeof b) && prefs_file_is_default(b, VpLanguageEn) && !file_exists(PREFS_TMP_REL),
              "the first start writes settings.cfg with the defaults: '%s'", b); }
}

// ---- the Language row: every screen follows at once, settings.cfg keeps it, a restart brings it back ----
static void s_lang_switch_persist(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000) && !strcmp(mode_line(ModeHybrid), "Hybrid"), "start in the English world");
    open_settings();
    lang_check_labels("English world");
    lang_apply(VpLanguageRo);
    g_lang = VpLanguageRo;
    lang_check_labels("after the switch to Romanian"); // the whole screen, at once
    CHECK(!strcmp(item_text(SettingsItemLanguage), "Romana") && !strcmp(item_text(SettingsItemMode), "Hibrid") && !strcmp(item_text(SettingsItemThreshold), "Auto") &&
          !strcmp(item_text(SettingsItemMute), "Nu") && !strcmp(item_text(SettingsItemSiren), "Mediu") && !strcmp(item_text(SettingsItemAntenna), vp_lang_antenna(VpLanguageRo, sim_ext.present ? VpRadioExternal : VpRadioInternal)),
          "every value in Romanian at once");
    CHECK(settings_wait_fit("the Romanian settings") && frame_has("SETARI") && frame_has("Limba"), "the header and the Language row in Romanian");
    CHECK(wait_file_contains(PREFS_REL, "language=ro", 3000), "the radio worker must write settings.cfg");
    CHECK(sim_log_contains("settings.cfg saved: language ro"), "the save must be logged");
    close_settings();
    CHECK(wait_mode(ModeHybrid, 800) && !strcmp(mode_line(ModeHybrid), "Hibrid") && frame_has("ACTIV"), "the radar must follow the language");
    open_settings();
    { char b[4096]; CHECK(read_named(PREFS_REL, b, sizeof b) && prefs_file_is_default(b, VpLanguageRo), "settings.cfg: '%s'", b); }
    CHECK(!file_exists(PREFS_TMP_REL), "no temporary file after a save");
    close_settings();
    app_quit("lang_switch_persist (first run)");

    // a restart: the language is back (the card is kept)
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000) && !strcmp(mode_line(ModeHybrid), "Hibrid"), "the language must survive a restart");
    CHECK(sim_log_contains("Preferences: language ro (settings.cfg)"), "the loaded preferences must be logged");
    open_settings();
    lang_check_labels("after the restart");
    CHECK(!strcmp(item_text(SettingsItemLanguage), "Romana"), "the rows after the restart");
    // back to English: the screen, the file
    lang_apply(VpLanguageEn);
    g_lang = VpLanguageEn;
    lang_check_labels("back in English");
    CHECK(!strcmp(item_text(SettingsItemLanguage), "English"), "the English values");
    CHECK(wait_file_contains(PREFS_REL, "language=en", 3000), "settings.cfg must follow the switch back");
    // "Clear Uplink List" deletes uplink.cfg, never the preferences
    item_enter(SettingsItemClearList);
    CHECK(wait_view(VIEW_RADAR, 800), "the clear row returns to the radar");
    sleep_ms(500);
    CHECK(!file_exists("/apps_data/law_enforcement_sniffer/uplink.cfg") && file_exists(PREFS_REL), "clearing the list must keep settings.cfg");
    CHECK(wait_mode(ModeHybrid, 800) && !strcmp(mode_line(ModeHybrid), "Hybrid"), "the radar in English again");
    app_quit("lang_switch_persist");
    { char b[4096]; CHECK(read_named(PREFS_REL, b, sizeof b) && prefs_file_is_default(b, VpLanguageEn), "settings.cfg at the end: '%s'", b); }
}

// ---- every row of the screen, drawn by the app in both languages, ----
// Every row is selected once (the focus frame is drawn around it) and every value of the rows that have a few is shown; each
// frame is checked (tests/sim/sim_impl.c: inside the screen, ASCII, no text over another; settings_frame_fits: the label clear of
// its control). Every value of every row, in every state, is drawn by tests/sim/layout_check.c as well, without the app.
static void lang_walk_rows(const char* what) {
    const int n = sim_list_count();
    for(int i = 0; i < n; i++) {
        sim_list_select(i);
        char label[96]; snprintf(label, sizeof label, "%s: row %d '%s'", what, i, sim_list_label(i));
        settings_wait_fit(label);
    }
}
static void lang_settings_fit_one(VpLanguage language) {
    world_language(language);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "%s: start", vp_language_token(language));
    open_settings();
    char what[48];
    snprintf(what, sizeof what, "fit %s", vp_language_token(language)); lang_check_labels(what);
    snprintf(what, sizeof what, "%s, every row", vp_language_token(language)); lang_walk_rows(what);
    // every value of the rows that have a few (the previews of the siren end before the next row)
    static const SettingsItem rows[] = {SettingsItemMode, SettingsItemAutoScan, SettingsItemAutoCal, SettingsItemThreshold, SettingsItemSiren, SettingsItemMute, SettingsItemCsvLog};
    for(size_t r = 0; r < sizeof rows / sizeof rows[0]; r++) {
        const int row = item_row(rows[r]), start = sim_list_value(row);
        for(int v = 0; v < sim_list_values(row); v++) {
            sim_list_set(row, v);
            char label[96]; snprintf(label, sizeof label, "%s: '%s' = '%s'", vp_language_token(language), sim_list_label(row), sim_list_text(row));
            settings_wait_fit(label);
        }
        sim_list_set(row, start);
        sleep_ms(rows[r] == SettingsItemSiren ? 2800 : 60);
    }
    CHECK(sim_list_count() == 26, "%s: 26 rows", vp_language_token(language));
    sim_list_select(0);
    close_settings();
    snprintf(what, sizeof what, "lang_settings_fit (%s)", vp_language_token(language)); app_quit(what);
}
static void s_lang_settings_fit(void) {
    for(uint32_t p = 0; p < (uint32_t)VpLanguageCount; p++) lang_settings_fit_one(vp_language_at(p)); // 2.0: the fourteen
}

// ---- the radar, the calibration screens and the alert banners in Romanian: every frame is checked by the monitor ----
static void s_lang_radar_ro(void) {
    world_language(VpLanguageRo);
    write_cfg("VPL3\n381012500\n384012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "start");
    // the quick calibration names the noise floor alone
    open_settings(); item_enter(SettingsItemCalibrateQuick);
    CHECK(wait_view(VIEW_RADAR, 800) && sim_wait_frame_text("CALIBRARE", 800) && sim_wait_frame_text("zgomot de fond", 800), "the quick calibration in Romanian");
    CHECK(!frame_has("descoperire"), "a quick calibration discovers nothing: the screen must not say so");
    dump_frame("calibrating_quick_ro");
    uint32_t t = sim_now_ms();
    while(frame_has("CALIBRARE") && sim_now_ms() - t < 9000U) usleep(50000);
    CHECK(wait_mode(ModeHybrid, 1500), "the radar after the quick calibration");
    // the full calibration names the discovery
    sim_hold(KHoldCalibrate, 3);
    CHECK(sim_wait_frame_text("CALIBRARE", 800) && sim_wait_frame_text("zgomot + descoperire", 800), "the full calibration in Romanian");
    dump_frame("calibrating_full_ro");
    t = sim_now_ms();
    while(frame_has("CALIBRARE") && sim_now_ms() - t < 40000U) usleep(50000);
    CHECK(wait_mode(ModeHybrid, 1500), "the radar after the full calibration");
    // the states of the status row
    sim_tap(KOk); CHECK(sim_wait_frame_text("MUT", 600), "MUT");
    sim_tap(KOk); CHECK(sim_wait_frame_text("ACTIV", 800), "ACTIV");
    sim_hold(KHoldStealth, 3); CHECK(sim_wait_frame_text("DISCRET", 600), "DISCRET");
    sim_hold(KHoldStealth, 0); CHECK(wait_gone("DISCRET", 800), "stealth off");
    CHECK(!frame_has("ACC:"), "2.0: no accelerometer field on the radar");
    // the manual threshold and the TETRA mode
    open_settings(); item_set(SettingsItemThreshold, 1); close_settings();
    CHECK(sim_wait_frame_text("Manual -80", 600), "the manual threshold on the radar: 'Manual -80'");
    sim_tap(KModeNext); CHECK(wait_mode(ModeMonitorUl, 800) && !strcmp(mode_line(ModeMonitorUl), "TETRA"), "the TETRA mode on the Romanian radar");
    // the banners: a TETRA voice uplink, a PMR channel
    sim_set_carrier(1, 381012500, -70, true, true);
    CHECK(sim_wait_frame_text("TETRA 381.01250", 8000), "the TETRA banner");
    sim_set_carrier(1, 381012500, -70, true, false);
    CHECK(go_mode(ModePmr, 800), "PMR");
    sim_set_carrier(2, 446056250, -65, false, true); // PMR channel 5, a steady handset
    // The receive filter of the model (+-12.5 kHz) sees the handset on channels 4, 5 and 6, as a real CC1101 sees a strong one on
    // its neighbours (PMR channels are 12.5 kHz apart); each of them alerts, and the banner names the one that alerted last. The
    // three alerts come a few ms apart, so the banner of channel 5 alone may never reach a frame: any of the three is the banner.
    bool pmr_banner = false;
    for(uint32_t t0 = sim_now_ms(); !pmr_banner && sim_now_ms() - t0 < 8000U; sleep_ms(20)) {
        SimFrame banner;
        pmr_banner = sim_get_frame(&banner) &&
                     (sim_frame_has(&banner, "PMR 446.04375") || sim_frame_has(&banner, "PMR 446.05625") || sim_frame_has(&banner, "PMR 446.06875"));
    }
    CHECK(pmr_banner, "the PMR banner (one of the three channels on which the filter of the model sees the handset)");
    sim_set_carrier(2, 446056250, -65, false, false);
    // an empty list in TETRA mode: "fara uplink-uri"
    CHECK(go_mode(ModeMonitorUl, 800), "back to TETRA");
    open_settings(); item_enter(SettingsItemClearList); CHECK(wait_view(VIEW_RADAR, 800), "clear");
    CHECK(sim_wait_frame_text("--- (fara uplink-uri)", 1500), "the empty list in Romanian");
    dump_frame("no_uplinks_ro");
    app_quit("lang_radar_ro");
}

// ---- settings.cfg damaged, cut or partly understood: the app starts with what it can read, never stops ----
static void s_prefs_damaged(void) {
    // nothing in it is a setting: the defaults; 2.2: the file is kept as settings.cfg.bad, the defaults are written under its name
    remove_rel(PREFS_REL ".bad");
    write_named(PREFS_REL, "VPX9\nhello world\n");
    g_lang = VpLanguageEn;
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "a foreign settings.cfg: English (the default, 1.2)");
    CHECK(sim_log_contains("settings.cfg: 0 accepted, 2 skipped (no setting in it: ignored)") && sim_log_contains("Preferences: language en (defaults)"), "the ignored file must be logged");
    char kept[64] = "";
    CHECK(wait_prefs_has("VPS1", 3000) && read_named(PREFS_REL ".bad", kept, sizeof kept) && !strcmp(kept, "VPX9\nhello world\n") && sim_log_contains("kept as settings.cfg.bad"),
          "the foreign file is kept whole as settings.cfg.bad and the defaults are written");
    app_quit("prefs_damaged (foreign)");
    // 2.2: its magic line damaged by hand, its settings whole: they are applied (the line that is not one is skipped)
    write_named(PREFS_REL, "VPX9\nlanguage=ro\n");
    g_lang = VpLanguageRo;
    sim_log_clear();
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "a damaged magic line: the language is read all the same");
    CHECK(sim_log_contains("settings.cfg: 1 accepted, 1 skipped") && sim_log_contains("Preferences: language ro (settings.cfg)"), "the partly understood file must be logged");
    app_quit("prefs_damaged (no magic)");
    // a save cut between the delete and the rename: only settings.cfg.tmp, complete -> recovered and moved back
    remove_rel(PREFS_REL);
    write_named(PREFS_TMP_REL, "VPS1\nlanguage=ro\nsiren_tone=orga\n");
    g_lang = VpLanguageRo;
    sim_log_clear();
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "the recovered preferences: Romanian");
    CHECK(sim_log_contains("settings.cfg unusable: recovered from settings.cfg.tmp (moved back to settings.cfg)") && sim_log_contains("Preferences: language ro (settings.cfg)"), "the recovery must be logged (2.1: the retired siren_tone key is read and dropped)");
    CHECK(file_exists(PREFS_REL) && !file_exists(PREFS_TMP_REL), "the temporary copy is moved back, not copied");
    app_quit("prefs_damaged (recovered)");
    // a file written by hand: comments, CR LF, an unknown key, a wrong value -> what is understood is kept
    write_named(PREFS_REL, "# mine\r\nVPS1\r\nlanguage=xx\r\nsiren_tone = orga\r\nbacklight=on\r\ncustom=maybe\r\ncustom_end=440000000\r\n");
    g_lang = VpLanguageEn;
    sim_log_clear();
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "a wrong language: the default one");
    CHECK(sim_log_contains("settings.cfg: 3 accepted, 2 skipped") && sim_log_contains("Preferences: language en (settings.cfg)"), "the partly understood file must be logged (2.1: the retired keys are accepted and dropped)");
    app_quit("prefs_damaged (by hand)");
    // 2.2: larger than PREFS_FILE_MAX: read up to its last whole line within it, never refused whole
    char big[PREFS_FILE_MAX + 64U]; memset(big, '#', sizeof big - 1U); big[sizeof big - 1U] = 0; memcpy(big, "VPS1\nlanguage=ro\n", 17U);
    write_named(PREFS_REL, big);
    g_lang = VpLanguageRo;
    sim_log_clear();
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000) && sim_log_contains("B, the first 17 read") && sim_log_contains("Preferences: language ro (settings.cfg)"),
          "an oversized settings.cfg is read up to its last whole line");
    app_quit("prefs_damaged (oversized)");
}

// 2.2: a settings.cfg that is there but cannot be read as one (5000 bytes, no line end) is never overwritten blind: it is moved to
// settings.cfg.bad first, an older .bad is replaced, and the defaults are written as a new settings.cfg.
static void s_prefs_unusable_kept(void) {
    char big[5001]; memset(big, 'x', sizeof big - 1U); big[sizeof big - 1U] = 0;
    write_named(PREFS_REL, big);
    write_named(PREFS_REL ".bad", "an older copy\n");
    g_lang = VpLanguageEn;
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "the app starts with the defaults");
    CHECK(wait_prefs_has("VPS1", 3000), "the defaults are written as a new settings.cfg");
    static char got[5100];
    CHECK(read_named(PREFS_REL ".bad", got, sizeof got) && strlen(got) == 5000U && got[0] == 'x' && got[4999] == 'x', "settings.cfg.bad holds the original 5000 bytes, the older copy is replaced");
    CHECK(sim_log_contains("kept as settings.cfg.bad"), "the move is logged");
    app_quit("prefs_unusable_kept");
}

// ---- the card refuses the save: the choice holds for the session, the error is logged, the next start has the old one ----
static void s_prefs_save_fails(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "start");
    sim_fail_write = 1;
    open_settings();
    lang_apply(VpLanguageRo);
    g_lang = VpLanguageRo;
    CHECK(wait_log("settings.cfg NOT saved: the choice holds until the app is left", 3000), "the failed save must be logged");
    close_settings();
    CHECK(wait_mode(ModeHybrid, 800) && !strcmp(mode_line(ModeHybrid), "Hibrid"), "the choice holds in the session");
    sim_fail_write = 0;
    sim_log_errors = 0; // the refused save is the expected error line
    app_quit("prefs_save_fails");
    { char b[4096]; CHECK(read_named(PREFS_REL, b, sizeof b) && strstr(b, "language=en") && !file_exists(PREFS_TMP_REL), "the old settings.cfg stays, no temporary file: '%s'", b); }
    g_lang = VpLanguageEn;
    sim_log_clear();
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000) && !strcmp(mode_line(ModeHybrid), "Hybrid"), "the next start has the saved (old) language");
    app_quit("prefs_save_fails (restart)");
}

