// 2.0 scenarios: the language packs and the owner's two easter eggs. Included by scenarios.c after the heap scenarios (it uses the
// helpers of the language, settings, GPS and heap scenarios).

// ---- 2.0: the twelve languages that are not built in: their packs, read from the card while they are in use ----
static void s_lang_packs(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "start in English");
    sleep_ms(800);
    const long heap_en = heap_at_rest();
    open_settings();
    // RIGHT twice: Deutsch is shown, nothing applied yet; OK applies it, the whole screen follows
    sim_list_select(item_row(SettingsItemLanguage));
    sim_tap(KRight); sim_tap(KRight); sleep_ms(200);
    CHECK(!strcmp(item_text(SettingsItemLanguage), "Deutsch") && frame_has("SETTINGS") && !frame_has("EINSTELLUNGEN"), "Deutsch shown, not applied");
    {   SimFrame f; CHECK(sim_get_frame(&f) && f.violations == 0, "the Language row with a language not applied: %s", f.violation_text); dump_frame("lang_pick_de"); }
    sim_tap(KOk);
    CHECK(wait_log("Language pack de: 60 texts, 0 unknown keys, 0 repeated, 0 invalid", 2000), "the German pack is read");
    g_lang = VpLanguageDe;
    CHECK(sim_wait_frame_text("EINSTELLUNGEN", 1000) && !strcmp(item_text(SettingsItemMode), "Hybrid") && !strcmp(sim_list_label(item_row(SettingsItemMode)), "Modus"),
          "the screen in German at once");
    lang_check_labels("Deutsch");
    CHECK(wait_file_contains(PREFS_REL, "language=de\n", 3000), "kept in settings.cfg");
    close_settings();
    sleep_ms(500);
    const long heap_de = heap_at_rest();
    NOTE("the heap at rest: English %ld B, German %ld B (the pack)", heap_en, heap_de);
    CHECK(heap_de > heap_en && heap_de - heap_en < (long)LANG_PACK_FILE_MAX + 1024L, "the pack is one block on the heap");
    sim_tap(KOk); CHECK(sim_wait_frame_text(vp_str(VpLanguageDe, VpStrRadarMute), 800), "the radar in German: %s", vp_str(VpLanguageDe, VpStrRadarMute));
    sim_tap(KOk);
    app_quit("lang_packs (de)");
    // the next start comes in German, the pack read before the screens
    sim_log_clear();
    app_start();
    CHECK(sim_log_contains("Language pack de: 60 texts"), "the pack at the start");
    CHECK(wait_mode(ModeHybrid, 7000), "start in German");
    open_settings();
    lang_check_labels("Deutsch after the restart");
    // another pack replaces it, then English frees it: the heap is the English one again
    lang_apply(VpLanguageFr); g_lang = VpLanguageFr;
    CHECK(sim_wait_frame_text("REGLAGES", 1000), "French");
    lang_apply(VpLanguageEn); g_lang = VpLanguageEn;
    CHECK(sim_wait_frame_text("SETTINGS", 1000), "English again");
    close_settings();
    sleep_ms(500);
    CHECK(heap_at_rest() == heap_en, "back in English the pack is freed (%ld B, %ld B before)", heap_at_rest(), heap_en);
    app_quit("lang_packs (fr, en)");
    // a pack the card does not have: the language is chosen, the texts are English, the log says why
    g_assets_keep = true;
    {   char cmd[600]; snprintf(cmd, sizeof cmd, "rm -f '%s/apps_assets/law_enforcement_sniffer/lang/sv.lng'", sim_sd_root); CHECK(system(cmd) == 0, "remove the Swedish pack"); }
    sim_log_clear();
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "start");
    open_settings();
    lang_apply(VpLanguageSv);
    CHECK(wait_log("Language pack /assets/lang/sv.lng: not found", 1000) && sim_wait_frame_text("SETTINGS", 800) && !strcmp(item_text(SettingsItemLanguage), "Svenska"),
          "Svenska chosen, the texts in English");
    g_lang = VpLanguageSv;
    lang_check_labels("Svenska without its pack");
    lang_apply(VpLanguageEn); g_lang = VpLanguageEn;
    close_settings();
    app_quit("lang_packs (missing)");
}

// ---- 2.0, the owner's two easter eggs: a short beep when Romanian is applied, a short vibration when the About accordion opens ----
#define SINGLE_VIBRO "vibro_on,delay_100,vibro_off"
static int beeps_at(int from, float hz) { int n = 0; for(int i = from; i < spk_events(); i++) if(sim_speaker_log[i].op == 0 && sim_speaker_log[i].freq == hz) n++; return n; }
static void s_easter_eggs(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "start");
    open_settings();
    // the accordion: one vibration when it opens (OK long, or three short OK), none when it closes
    const int v0 = sim_count_notifications(SINGLE_VIBRO);
sim_list_select(sim_list_count() - 1);
    sim_hold(KOk, 0); CHECK(wait_accordion(true, 1500) && wait_notifs(SINGLE_VIBRO, v0 + 1, 1000), "OK long opens it: one vibration");
    sim_hold(KOk, 0); CHECK(wait_accordion(false, 1500), "closed");
    sleep_ms(400); CHECK(sim_count_notifications(SINGLE_VIBRO) == v0 + 1, "no vibration when it closes");
    sim_tap(KOk); sim_tap(KOk); sim_tap(KOk);
    CHECK(wait_accordion(true, 1500) && wait_notifs(SINGLE_VIBRO, v0 + 2, 1000), "three short OK open it: one vibration");
    sim_tap(KBack); CHECK(wait_accordion(false, 1000), "Back closes it");
    sleep_ms(400); CHECK(sim_count_notifications(SINGLE_VIBRO) == v0 + 2, "no vibration when Back closes it");
    // the Language row: a beep for Romanian only, the speaker taken and given back
    int mark = spk_events();
    lang_apply(VpLanguageDe); g_lang = VpLanguageDe; sleep_ms(400);
    CHECK(beeps_at(mark, CONFIRM_BEEP_HZ) == 0, "no beep for Deutsch");
    mark = spk_events();
    lang_apply(VpLanguageRo); g_lang = VpLanguageRo;
    CHECK(wait_spk(4, spk_count(4) + 0, 1500), "the speaker is given back");
    sleep_ms(300);
    {   int start = -1, stop = -1, acquire = -1, release = -1;
        for(int i = mark; i < spk_events(); i++) {
            const int op = sim_speaker_log[i].op;
            if(op == 3 && acquire < 0) acquire = i;
            if(op == 0 && start < 0) start = i;
            if(op == 2 && start >= 0 && stop < 0) stop = i;
            if(op == 4 && stop >= 0 && release < 0) release = i;
        }
        CHECK(acquire >= 0 && start > acquire && stop > start && release > stop && beeps_at(mark, CONFIRM_BEEP_HZ) == 1, "Romana: acquire, one beep at 1000 Hz, stop, release");
        if(start >= 0 && stop > start) {
            const uint32_t ms = sim_speaker_log[stop].t_ms - sim_speaker_log[start].t_ms;
            CHECK(ms >= 50U && ms <= 100U, "the beep lasts %u ms (50 .. 80 asked)", ms);
        } }
    CHECK(!sim_speaker_held && !sim_speaker_running, "the speaker is free after the beep");
    mark = spk_events();
    lang_apply(VpLanguageEn); g_lang = VpLanguageEn; sleep_ms(400);
    CHECK(beeps_at(mark, CONFIRM_BEEP_HZ) == 0, "no beep for English");
    close_settings();
    // stealth: silent
    sim_hold(KRight, 3); CHECK(sim_wait_frame_text("STEALTH", 800), "stealth on");
    open_settings();
    mark = spk_events();
    lang_apply(VpLanguageRo); g_lang = VpLanguageRo; sleep_ms(400);
    CHECK(beeps_at(mark, CONFIRM_BEEP_HZ) == 0, "no beep in stealth");
    lang_apply(VpLanguageEn); g_lang = VpLanguageEn;
    close_settings();
    sim_hold(KRight, 0);
    app_quit("easter_eggs");
}

// ---- 2.0: the radar, its states, the calibration screen and the frequency editor in each pack language: every frame is
// checked by the monitor (texts inside the screen, never over each other) ----
static void s_lang_radar_packs(void) {
    for(uint32_t p = 0; p < (uint32_t)VpLanguageCount; p++) {
        const VpLanguage language = vp_language_at(p);
        if(vp_language_builtin(language) == (uint32_t)language) continue; // Romanian and English: lang_radar_ro and the others
        char what[48]; snprintf(what, sizeof what, "lang_radar_packs (%s)", vp_language_token(language));
        reset_world("lang_radar_packs");
        world_language(language);
        write_cfg("VPL3\n381012500\n");
        app_start();
        CHECK(wait_any_mode(9000), "%s: start", what);
        sim_tap(KOk); CHECK(sim_wait_frame_text(vp_str(language, VpStrRadarMute), 800), "%s: %s", what, vp_str(language, VpStrRadarMute));
        sim_tap(KOk); CHECK(sim_wait_frame_text(vp_str(language, VpStrRadarLive), 800), "%s: %s", what, vp_str(language, VpStrRadarLive));
        sim_hold(KRight, 3); CHECK(sim_wait_frame_text(vp_str(language, VpStrRadarStealth), 800), "%s: %s", what, vp_str(language, VpStrRadarStealth));
        sim_hold(KRight, 0); sleep_ms(300);
        open_settings(); item_set(SettingsItemThreshold, 1); close_settings();
        CHECK(sim_wait_frame_text(vp_str(language, VpStrRadarMan), 800), "%s: the manual threshold", what);
        open_settings(); item_set(SettingsItemThreshold, 0);
        item_enter(SettingsItemCalibrateQuick);
        CHECK(wait_view(VIEW_RADAR, 800) && sim_wait_frame_text(vp_str(language, VpStrCalibrating), 1500) && sim_wait_frame_text(vp_str(language, VpStrCalFloor), 1500),
              "%s: the quick calibration", what);
        const uint32_t t = sim_now_ms();
        while(frame_has(vp_str(language, VpStrCalibrating)) && sim_now_ms() - t < 9000U) usleep(50000);
        app_quit(what); // app_finish: no frame violated the screen
    }
}
