// ---- the custom melody: a .csv of tones in sounds/ played instead of the built-in siren (core/vp_melody.h,
//      platform/vp_melody_store.c, platform/vp_sound.c) ----

#define MELODY_DIR_REL "/apps_data/law_enforcement_sniffer/sounds"

static void melody_write(const char* name, const char* text) {
    char d[400];
    sdpath(d, sizeof d, "/apps_data"); mkdir(d, 0755);
    sdpath(d, sizeof d, CFG_DIR); mkdir(d, 0755);
    sdpath(d, sizeof d, MELODY_DIR_REL); mkdir(d, 0755);
    char rel[200]; snprintf(rel, sizeof rel, "%s/%s", MELODY_DIR_REL, name);
    write_named(rel, text);
}

static bool rel_read(const char* rel, char* buf, size_t cap) {
    char p[400]; sdpath(p, sizeof p, rel);
    FILE* f = fopen(p, "rb"); if(!f) return false;
    size_t n = fread(buf, 1, cap - 1, f); buf[n] = 0; fclose(f); return true;
}

// Speaker starts at `hz` (a tone of the melody) among the events from `from` on.
static int spk_starts_at(int from, uint32_t hz) {
    const int n = spk_events(); int c = 0;
    for(int i = from; i < n; i++) if(sim_speaker_log[i].op == 0 && (uint32_t)sim_speaker_log[i].freq == hz) c++;
    return c;
}
static bool wait_starts_at(int from, uint32_t hz, int count, int ms) {
    const uint32_t t = sim_now_ms();
    while(sim_now_ms() - t < (uint32_t)ms) { if(spk_starts_at(from, hz) >= count) return true; usleep(5000); }
    return spk_starts_at(from, hz) >= count;
}
static bool wait_prefs_has(const char* needle, int ms) {
    const uint32_t t = sim_now_ms(); char buf[4096];
    while(sim_now_ms() - t < (uint32_t)ms) { if(rel_read(PREFS_REL, buf, sizeof buf) && strstr(buf, needle)) return true; usleep(20000); }
    return false;
}

static SimSettingsModel melody_model(void) { SimSettingsModel m; memset(&m, 0, sizeof m); (void)settings_model(&m); return m; }

// The first start makes sounds/ and writes the example once; a file of the owner is never overwritten; a broken file leaves the
// built-in siren (its preview is the whoop) and says why in the log, once.
static void s_melody_example_fallback(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    char buf[4096];
    CHECK(rel_read(MELODY_DIR_REL "/custom_melody.csv", buf, sizeof buf) && strstr(buf, MELODY_HEADER "\n1200,1200,120,70\n") != NULL,
          "the example is written into the new sounds/ folder");
    VpMelody check;
    CHECK(vp_melody_parse(buf, strlen(buf), &check).error == MelodyOk && check.repeat == 2U, "the example is a valid melody");
    open_settings();
    SimSettingsModel m = melody_model();
    CHECK(!m.values.custom.on && m.values.custom.count == 1U && m.values.custom.valid && !strcmp(m.values.custom.name, "custom_melody.csv"),
          "Custom Off, the example chosen and valid (on %d count %u valid %d '%s')", m.values.custom.on, m.values.custom.count, m.values.custom.valid, m.values.custom.name);
    close_settings();
    app_quit("melody_example_1");
    CHECK(!file_exists(PREFS_REL) || (rel_read(PREFS_REL, buf, sizeof buf) && strstr(buf, "\ncustom_file=\n") != NULL),
          "looking at the folder writes no choice into settings.cfg");

    // the owner's own (broken) file under the name of the example: kept as it is at the next start
    melody_write("custom_melody.csv", "not a melody\n");
    write_named(PREFS_REL, "VPS1\nlanguage=en\nsound_type=custom\ncustom_file=custom_melody.csv\n");
    sim_log_clear();
    app_start();
    CHECK(start_in_tetra(7000), "restart");
    CHECK(rel_read(MELODY_DIR_REL "/custom_melody.csv", buf, sizeof buf) && !strcmp(buf, "not a melody\n"), "the example never overwrites a file");
    CHECK(sim_log_count("Melody custom_melody.csv: bad or missing header") == 1, "one log line says why the file is not played");
    open_settings();
    m = melody_model();
    CHECK(m.values.custom.on && !m.values.custom.valid, "Custom On, the file not valid");
    const int row = row_of_item(SettingsItemSiren);
    const int before = spk_count(3);
    level_walk(row, 3); // Mid -> High: the preview of the BUILT-IN siren (the melody is not valid)
    CHECK(wait_spk(4, before + 1, 2000), "no preview at High");
    check_siren_sound(before, 1, SIREN_VOLUME_HIGH_PERMILLE);
    CHECK(sim_log_count("Melody custom_melody.csv") == 1, "the log line is not repeated by the sound");
    close_settings();
    app_quit("melody_example_2");
}

// Custom On with a valid file: the preview and the alert play the melody; LEFT / RIGHT walk the folder in name order (no wrap) and
// the choice is kept; Reset Settings goes back to the built-in siren and leaves the files on the card.
static void s_melody_custom(void) {
    write_cfg("VPL3\n381012500\n");
    melody_write("b_tone.csv", "# repeat_count=2\n# pause_between_cycles_ms=100\n" MELODY_HEADER "\n1234,1234,200,100\n0,0,50,0\n1500,2500,200,80\n");
    melody_write("a_tone.csv", MELODY_HEADER "\n880,880,150,100\n");
    melody_write("c_bad.csv", MELODY_HEADER "\n880,880,15,100\n");
    melody_write("notes.txt", "not a melody");
    write_named(PREFS_REL, "VPS1\nlanguage=en\nsiren=mid\nsound_type=custom\ncustom_file=b_tone.csv\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    CHECK(!file_exists(MELODY_DIR_REL "/custom_melody.csv"), "no example next to the owner's files");
    open_settings();
    const int file_row = row_of_item(SettingsItemCustomFile);
    CHECK(file_row == row_of_item(SettingsItemSiren) + 2 && row_of_item(SettingsItemCustom) == row_of_item(SettingsItemSiren) + 1,
          "Siren Volume, Custom, Custom File");
    SimSettingsModel m = melody_model();
    CHECK(m.values.custom.on && m.values.custom.valid && m.values.custom.count == 3U && m.values.custom.rank == 1U &&
          !strcmp(m.values.custom.name, "b_tone.csv") && !strcmp(sim_list_text(file_row), "2/3"),
          "the file of settings.cfg, 2 of 3 (on %d valid %d count %u rank %u '%s' '%s')", m.values.custom.on, m.values.custom.valid,
          m.values.custom.count, m.values.custom.rank, m.values.custom.name, sim_list_text(file_row));

    // the preview of a new volume plays the melody: one cycle, 1234 Hz then the glide from 1500 Hz
    const int pre = spk_events();
    level_walk(row_of_item(SettingsItemSiren), 3);
    CHECK(wait_starts_at(pre, 1234U, 1, 2000) && wait_starts_at(pre, 1500U, 1, 2000), "the preview plays the melody");
    sleep_ms(700);
    CHECK(spk_starts_at(pre, 1234U) == 1, "the preview is one cycle");
    CHECK(!sim_speaker_held, "the speaker is given back after the preview");

    // RIGHT: c_bad.csv is SHOWN (not applied): not valid, so the two low beeps sound and settings.cfg keeps b_tone
    sim_list_select(file_row);
    sleep_ms(400);
    const int pre_bad = spk_events();
    sim_tap(KRight); sleep_ms(400);
    m = melody_model();
    CHECK(!strcmp(m.values.custom.name, "c_bad.csv") && wait_prefs_has("\ncustom_file=b_tone.csv\n", 100) && !m.values.custom.valid &&
          !m.values.custom.has_next && vp_settings_custom_browsing(&m.values), "RIGHT: the next file is shown, b_tone stays in use");
    CHECK(wait_starts_at(pre_bad, ERROR_BEEP_HZ, 2, 2000), "an invalid file gives the two low beeps (%d)", spk_starts_at(pre_bad, ERROR_BEEP_HZ));
    char note[96];
    vp_settings_custom_note(&m.values, note, sizeof note);
    CHECK(!strcmp(note, "c_bad.csv - invalid, built-in siren"), "the note ('%s')", note);
    // OK on an invalid file: the error beep again, nothing changes
    const int pre_ok_bad = spk_events();
    sim_tap(KOk); sleep_ms(400);
    CHECK(wait_starts_at(pre_ok_bad, ERROR_BEEP_HZ, 1, 2000) && wait_prefs_has("\ncustom_file=b_tone.csv\n", 100) && melody_model().values.custom.active_valid, "OK on an invalid file changes nothing");
    char cfg[4096];
    CHECK(rel_read(PREFS_REL, cfg, sizeof cfg) && strstr(cfg, "custom_file=b_tone.csv\n") != NULL, "settings.cfg still names b_tone");
    sim_tap(KRight); sleep_ms(300);
    CHECK(!strcmp(melody_model().values.custom.name, "c_bad.csv"), "no wrap at the end of the folder");
    // LEFT LEFT: b_tone (in use: no hint), then a_tone, heard at once; RIGHT again before it ends cuts it
    const int pre_left = spk_events();
    sim_tap(KLeft); sleep_ms(150);
    CHECK(wait_starts_at(pre_left, 1234U, 1, 2000), "LEFT: b_tone is heard at once");
    const int pre_a = spk_events();
    sim_tap(KLeft); sleep_ms(400);
    m = melody_model();
    CHECK(!strcmp(m.values.custom.name, "a_tone.csv") && m.values.custom.valid && !m.values.custom.has_prev && !strcmp(sim_list_text(file_row), "1/3") &&
          vp_settings_custom_browsing(&m.values), "LEFT LEFT: a_tone shown ('%s' '%s')", m.values.custom.name, sim_list_text(file_row));
    CHECK(wait_starts_at(pre_a, 880U, 1, 2000), "a valid file is heard at once");
    vp_settings_custom_note(&m.values, note, sizeof note);
    CHECK(!strcmp(note, "a_tone.csv - OK = use it"), "the note says OK uses it ('%s')", note);
    // leaving the row forgets the shown file: b_tone is shown again
    sim_tap(KDown); sleep_ms(400);
    m = melody_model();
    CHECK(!strcmp(m.values.custom.name, "b_tone.csv") && !vp_settings_custom_browsing(&m.values), "leaving the row shows the file in use");
    sim_tap(KUp); sleep_ms(300);
    // LEFT (a_tone) then OK: a_tone becomes the siren's melody, kept, the confirmation beep sounds
    sim_tap(KLeft); sleep_ms(400);
    const int pre_apply = spk_events();
    sim_tap(KOk); sleep_ms(400);
    m = melody_model();
    CHECK(!strcmp(m.values.custom.name, "a_tone.csv") && m.values.custom.on && m.values.custom.active_valid && !vp_settings_custom_browsing(&m.values), "OK: a_tone is in use");
    CHECK(wait_prefs_has("\nsound_type=custom\n", 3000) && wait_prefs_has("\ncustom_file=a_tone.csv\n", 3000), "the choice is kept in settings.cfg");
    CHECK(wait_starts_at(pre_apply, (uint32_t)CONFIRM_BEEP_HZ, 1, 2000), "the confirmation beep");
    // back to b_tone for the alert: RIGHT, OK
    sim_tap(KRight); sleep_ms(300); sim_tap(KOk); sleep_ms(400);
    { const SimSettingsModel mb = melody_model(); CHECK(wait_prefs_has("\ncustom_file=b_tone.csv\n", 3000) && !vp_settings_custom_browsing(&mb.values), "RIGHT OK: b_tone in use again"); }
    close_settings();

    // the alert: the melody, both cycles (2 x 1234 Hz), the LED / vibration as always
    sleep_ms(800);
    const int pre_alert = spk_events();
    sim_set_carrier(0, 381012500, -55, true, true);
    CHECK(wait_notifs(SIREN_LIGHTS, 1, 3000), "no siren alert");
    CHECK(wait_starts_at(pre_alert, 1234U, 2, 3000), "the siren plays the melody twice (%d)", spk_starts_at(pre_alert, 1234U));
    sim_set_carrier(0, 381012500, -55, true, false);
    sleep_ms(1500);
    CHECK(!sim_speaker_held && !sim_speaker_running, "the speaker is stopped and given back");

    // muted: the melody is silent like the siren
    open_settings();
    sim_list_set(row_of_item(SettingsItemMute), 1);
    const int pre_mute = spk_events();
    level_walk(row_of_item(SettingsItemSiren), 2);
    sleep_ms(600);
    CHECK(spk_starts_at(pre_mute, 1234U) == 0, "muted: no preview of the melody");
    sim_list_set(row_of_item(SettingsItemMute), 0);

    // Custom Off: the built-in siren again
    sim_list_set(row_of_item(SettingsItemCustom), 0);
    CHECK(wait_prefs_has("sound_type=builtin\n", 3000), "Custom Off is kept");
    sim_list_select(file_row);
    const int pre_aud_off = spk_events();
    sim_tap(KLeft); sleep_ms(300);
    CHECK(wait_starts_at(pre_aud_off, 880U, 1, 2000), "Custom Off: browsing still plays the shown file");
    sim_tap(KDown); sleep_ms(300);
    const int pre_off = spk_events();
    level_walk(row_of_item(SettingsItemSiren), 3);
    sleep_ms(700);
    CHECK(spk_starts_at(pre_off, 1234U) == 0 && spk_starts_at(pre_off, SIREN_FREQ_LOW_HZ) >= 1, "Custom Off: the whoop");

    // 2.2: Reset Settings: the app ends, settings.cfg is deleted, the melodies stay on the card; the next start: Custom Off, the first file
    sim_list_set(row_of_item(SettingsItemCustom), 1);
    sim_list_select(row_of_item(SettingsItemResetSettings));
    mon_run = false; pthread_join(mon_th, NULL);
    const uint32_t t_reset = sim_now_ms();
    sim_tap(KOk);
    app_finish("melody_custom (reset)", t_reset, 3000U);
    CHECK(!file_exists(PREFS_REL), "Reset Settings deletes settings.cfg");
    CHECK(file_exists(MELODY_DIR_REL "/a_tone.csv") && file_exists(MELODY_DIR_REL "/b_tone.csv") && file_exists(MELODY_DIR_REL "/c_bad.csv"),
          "the melodies stay on the card");
    app_start();
    CHECK(start_in_tetra(9000) || wait_mode(ModeHybrid, 3000), "the app starts again");
    open_settings();
    m = melody_model();
    CHECK(!m.values.custom.on && !strcmp(m.values.custom.name, "a_tone.csv"), "after the reset: Custom Off, the first file shown ('%s')", m.values.custom.name);
    close_settings();
    app_quit("melody_custom");
}

// The chosen file was removed between two runs: the first file is chosen, nothing crashes; an empty folder: "--" and the note.
static void s_melody_missing(void) {
    write_cfg("VPL3\n381012500\n");
    melody_write("only.csv", MELODY_HEADER "\n700,700,100,100\n");
    write_named(PREFS_REL, "VPS1\nlanguage=en\nsound_type=custom\ncustom_file=gone.csv\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    open_settings();
    SimSettingsModel m = melody_model();
    CHECK(m.values.custom.on && m.values.custom.valid && !strcmp(m.values.custom.name, "only.csv") && m.values.custom.count == 1U,
          "a removed file: the first one is chosen ('%s')", m.values.custom.name);
    close_settings();
    app_quit("melody_missing_1");
    remove_rel(MELODY_DIR_REL "/only.csv");
    char d[400]; sdpath(d, sizeof d, MELODY_DIR_REL "/sub.csv"); mkdir(d, 0755); // 2.2: a folder named like a melody is a folder
    app_start();
    CHECK(start_in_tetra(7000), "restart");
    CHECK(!file_exists(MELODY_DIR_REL "/custom_melody.csv"), "2.2: a folder in sounds/ counts: no example is written next to it");
    open_settings();
    m = melody_model();
    {   char note[96]; vp_settings_custom_note(&m.values, note, sizeof note);
        CHECK(m.values.custom.kind == MelodyEntryFolder && m.values.custom.count == 1U && !strcmp(note, "sub.csv/ - OK = open"), "the folder is shown, not played ('%s')", note); }
    close_settings();
    app_quit("melody_missing_folder");
    rmdir(d);
    app_start();
    CHECK(start_in_tetra(7000), "restart");
    CHECK(file_exists(MELODY_DIR_REL "/custom_melody.csv"), "an empty folder gets the example again");
    remove_rel(MELODY_DIR_REL "/custom_melody.csv");
    open_settings();
    sim_list_set(row_of_item(SettingsItemCustom), 0);
    sim_list_set(row_of_item(SettingsItemCustom), 1); // the folder is looked at again: nothing in it now
    m = melody_model();
    char note[96];
    vp_settings_custom_note(&m.values, note, sizeof note);
    CHECK(m.values.custom.count == 0U && !m.values.custom.valid && !strcmp(sim_list_text(row_of_item(SettingsItemCustomFile)), "--") &&
          !strcmp(note, "No valid CSV in sounds/"), "an empty folder: '--' and the note ('%s')", note);
    const int pre = spk_events();
    level_walk(row_of_item(SettingsItemSiren), 3);
    CHECK(wait_starts_at(pre, SIREN_FREQ_LOW_HZ, 1, 2000), "no file: the built-in whoop");
    close_settings();
    app_quit("melody_missing_2");
}

// 2.2: sounds/ with folders: the row browses one folder at a time (".." first, the folders, the files), OK opens a folder, Back goes up,
// a file deep in a folder is kept in settings.cfg by its relative path and the row opens in its folder at the next start.
static void s_melody_folders(void) {
    static const char tone[] = MELODY_HEADER "\n1234,1234,100,100\n";
    static const char deep[] = MELODY_HEADER "\n2345,2345,100,100\n";
    melody_write("root.csv", tone);
    char d[400];
    sdpath(d, sizeof d, MELODY_DIR_REL "/Sirene RO"); mkdir(d, 0755);
    sdpath(d, sizeof d, MELODY_DIR_REL "/Sirene RO/rapid"); mkdir(d, 0755);
    sdpath(d, sizeof d, MELODY_DIR_REL "/a_empty"); mkdir(d, 0755);
    sdpath(d, sizeof d, MELODY_DIR_REL "/.hidden"); mkdir(d, 0755);
    sdpath(d, sizeof d, MELODY_DIR_REL "/l1"); mkdir(d, 0755);
    sdpath(d, sizeof d, MELODY_DIR_REL "/l1/l2"); mkdir(d, 0755);
    sdpath(d, sizeof d, MELODY_DIR_REL "/l1/l2/l3"); mkdir(d, 0755);
    sdpath(d, sizeof d, MELODY_DIR_REL "/l1/l2/l3/l4"); mkdir(d, 0755);
    write_named(MELODY_DIR_REL "/Sirene RO/yelp ro.csv", tone);
    write_named(MELODY_DIR_REL "/Sirene RO/rapid/deep.csv", deep);
    write_named(MELODY_DIR_REL "/l1/l2/l3/at3.csv", tone);
    write_named(MELODY_DIR_REL "/l1/l2/l3/l4/at4.csv", tone);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(9000), "start");
    open_settings();
    const int file_row = row_of_item(SettingsItemCustomFile);
    sim_list_select(file_row);
    SimSettingsModel m = melody_model();
    // sounds/ itself: no "..", the folders first (a_empty, l1, Sirene RO; .hidden is not one), then root.csv: the file in use
    CHECK(m.values.custom.kind == MelodyEntryFile && !strcmp(m.values.custom.name, "root.csv") && !m.values.custom.in_folder && m.values.custom.count == 4U &&
          m.values.custom.rank == 3U && !vp_settings_custom_browsing(&m.values), "sounds/: 3 folders and root.csv in use (count %u rank %u '%s')",
          m.values.custom.count, m.values.custom.rank, m.values.custom.name);
    sim_tap(KLeft); sleep_ms(200); sim_tap(KLeft); sleep_ms(200); sim_tap(KLeft); sleep_ms(200); // l1, a_empty, Sirene RO (the order of the bytes)
    m = melody_model();
    CHECK(m.values.custom.kind == MelodyEntryFolder && !strcmp(m.values.custom.name, "Sirene RO") && m.values.custom.rank == 0U && !m.values.custom.has_prev &&
          vp_settings_custom_browsing(&m.values), "LEFT x3: the folder 'Sirene RO', first ('%s')", m.values.custom.name);
    {   char note[96]; vp_settings_custom_note(&m.values, note, sizeof note);
        CHECK(!strcmp(note, "Sirene RO/ - OK = open"), "the note of a folder ('%s')", note); }
    const int pre_open = spk_events();
    sim_tap(KOk); sleep_ms(400);
    m = melody_model();
    CHECK(m.values.custom.in_folder && m.values.custom.kind == MelodyEntryFolder && !strcmp(m.values.custom.name, "rapid") && m.values.custom.count == 3U &&
          m.values.custom.rank == 1U, "OK opens it: its first entry after '..' (in %d '%s' count %u rank %u)", m.values.custom.in_folder, m.values.custom.name, m.values.custom.count, m.values.custom.rank);
    CHECK(spk_starts_at(pre_open, 1234U) == 0, "opening a folder is silent");
    const int pre_file = spk_events();
    sim_tap(KRight); sleep_ms(300);
    m = melody_model();
    CHECK(m.values.custom.kind == MelodyEntryFile && !strcmp(m.values.custom.name, "yelp ro.csv") && m.values.custom.valid && wait_starts_at(pre_file, 1234U, 1, 2000),
          "RIGHT: 'yelp ro.csv', heard at once");
    sim_tap(KLeft); sleep_ms(200); sim_tap(KOk); sleep_ms(300); // into rapid/
    m = melody_model();
    CHECK(m.values.custom.in_folder && !strcmp(m.values.custom.name, "deep.csv") && m.values.custom.valid && m.values.custom.count == 2U, "two folders deep: deep.csv ('%s')",
          m.values.custom.name);
    const int pre_ok = spk_events();
    sim_tap(KOk); sleep_ms(400);
    m = melody_model();
    CHECK(!strcmp(m.values.custom.name, "deep.csv") && m.values.custom.on && m.values.custom.active_valid && !vp_settings_custom_browsing(&m.values) &&
          spk_events() > pre_ok, "OK: the deep file is the siren's melody ('%s')", m.values.custom.name);
    CHECK(wait_prefs_has("\ncustom_file=Sirene RO/rapid/deep.csv\n", 3000) && wait_prefs_has("\nsound_type=custom\n", 1000), "kept in settings.cfg by its path");
    // Back goes up one folder at a time (the row shows the folder it came from), then leaves the screen as everywhere
    sim_tap(KBack); sleep_ms(300);
    m = melody_model();
    CHECK(sim_current_view() == VIEW_SETTINGS && m.values.custom.in_folder && !strcmp(m.values.custom.name, "rapid") && m.values.custom.kind == MelodyEntryFolder &&
          m.values.custom.count == 3U, "Back: up to 'Sirene RO', 'rapid' shown ('%s')", m.values.custom.name);
    sim_tap(KLeft); sleep_ms(200);
    m = melody_model();
    CHECK(m.values.custom.kind == MelodyEntryUp && !strcmp(m.values.custom.name, ".."), "LEFT: '..' first in a folder");
    {   char note[96]; vp_settings_custom_note(&m.values, note, sizeof note);
        CHECK(!strcmp(note, ".. - OK/Back = up"), "the note of '..' ('%s')", note); }
    sim_tap(KOk); sleep_ms(300);
    m = melody_model();
    CHECK(!m.values.custom.in_folder && !strcmp(m.values.custom.name, "Sirene RO") && m.values.custom.count == 4U, "OK on '..': sounds/, 'Sirene RO' shown");
    // the depth: l1/l2/l3 is listed, l4 under it is not (MELODY_DEPTH_MAX)
    sim_tap(KRight); sleep_ms(200); sim_tap(KRight); sleep_ms(200); sim_tap(KOk); sleep_ms(300); // a_empty, l1, into l1
    sim_tap(KOk); sleep_ms(300); // l2
    sim_tap(KOk); sleep_ms(300); // l3: at3.csv only (l4 is too deep)
    m = melody_model();
    CHECK(m.values.custom.in_folder && !strcmp(m.values.custom.name, "at3.csv") && m.values.custom.count == 2U, "three folders deep: at3.csv, l4 not listed ('%s' %u)",
          m.values.custom.name, m.values.custom.count);
    // leaving the row shows the file in use again, in its own folder
    sim_tap(KUp); sleep_ms(300);
    m = melody_model();
    CHECK(m.values.custom.in_folder && !strcmp(m.values.custom.name, "deep.csv") && !vp_settings_custom_browsing(&m.values), "UP: the file in use again");
    close_settings();
    app_quit("melody_folders");
    // the next start opens the row in the folder of the file in use; its siren is that file
    app_start();
    CHECK(start_in_tetra(9000), "start again");
    open_settings();
    m = melody_model();
    CHECK(m.values.custom.in_folder && !strcmp(m.values.custom.name, "deep.csv") && m.values.custom.active_valid && m.values.custom.on && m.values.custom.count == 2U,
          "the row opens in the folder of settings.cfg ('%s')", m.values.custom.name);
    const int pre_siren = spk_events();
    level_walk(row_of_item(SettingsItemSiren), 3);
    CHECK(wait_starts_at(pre_siren, 2345U, 1, 2000), "the siren's preview plays the deep file");
    close_settings();
    app_quit("melody_folders_2");
}
