// What the app does not do: look for its folders before every write, read a folder twice for one key, copy the state for a screen nobody
// sees, wait for the card to answer a question. Counted by the simulator, so a step back shows as a number.

// The report, the breadcrumb and settings.cfg are written over and over: their folders are made at the first start and never looked for
// again; deleted by the owner in the middle of a run, they come back with the next write.
static void s_card_lookups(void) {
    set_rtc(2026, 11, 5, 14, 7, 9);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(9000), "start");
    log_one_alert("card_lookups (the first report)");
    CHECK(wait_log_file(NAME_2026 ".csv", (int)CSVLOG_FLUSH_MS + 3000), "the first alert made the report");
    sleep_ms(500);
    const int folders = sim_mkdir_calls, crumbs = sim_crumb_writes;
    const long size = log_size(NAME_2026 ".csv");
    open_settings(); item_set(SettingsItemThreshold, 1); item_set(SettingsItemThreshold, 0); close_settings(); // settings.cfg
    log_one_alert("card_lookups (the second alert)");
    { const uint32_t t = sim_now_ms(); while(log_size(NAME_2026 ".csv") <= size && sim_now_ms() - t < CSVLOG_FLUSH_MS + 3000U) usleep(20000); }
    CHECK(log_size(NAME_2026 ".csv") > size && sim_crumb_writes > crumbs, "the report grew, the breadcrumb was written around it");
    NOTE("%d mkdir calls for a changed setting, an alert and a write of the report", sim_mkdir_calls - folders);
    CHECK(sim_mkdir_calls == folders, "no folder is looked for once it is there (%d mkdir calls)", sim_mkdir_calls - folders);
    // the owner deletes everything of the app over USB while it runs: the next change writes its file into a new folder
    char cmd[600]; snprintf(cmd, sizeof cmd, "rm -rf '%s/apps_data'", sim_sd_root);
    CHECK(system(cmd) == 0, "the folder of the app is deleted");
    open_settings(); item_set(SettingsItemThreshold, 1); close_settings();
    CHECK(wait_file_contains(PREFS_REL, "\nthreshold=manual\n", 3000), "settings.cfg is back, its folder too");
    app_quit_ms("card_lookups", 3000U);
}

// The Custom File row: one pass over the folder for every key, whatever the key does.
static void s_melody_one_pass(void) {
    write_cfg("VPL3\n381012500\n");
    melody_write("a.csv", MELODY_HEADER "\n880,880,100,100\n");
    melody_write("b.csv", MELODY_HEADER "\n900,900,100,100\n");
    melody_write("c.csv", MELODY_HEADER "\n920,920,100,100\n");
    char d[400]; sdpath(d, sizeof d, MELODY_DIR_REL "/more"); mkdir(d, 0755);
    write_named(MELODY_DIR_REL "/more/d.csv", MELODY_HEADER "\n940,940,100,100\n");
    app_start();
    CHECK(start_in_tetra(9000), "start");
    open_settings();
    sim_list_select(row_of_item(SettingsItemCustomFile)); sleep_ms(200);
    SimSettingsModel m = melody_model(); // more/, a.csv (the first file), b.csv, c.csv
    CHECK(!strcmp(m.values.custom.name, "a.csv") && m.values.custom.rank == 1U && m.values.custom.count == 4U && m.values.custom.has_prev && m.values.custom.has_next, "a.csv, 2 of 4");
    static const struct { int key; const char* name; unsigned rank; bool prev, next; } steps[] = {
        {KRight, "b.csv", 2U, true, true}, {KRight, "c.csv", 3U, true, false}, {KRight, "c.csv", 3U, true, false}, // the end: nothing moves
        {KLeft, "b.csv", 2U, true, true}, {KLeft, "a.csv", 1U, true, true}, {KLeft, "more", 0U, false, true}, {KLeft, "more", 0U, false, true},
        {KOk, "d.csv", 1U, true, false}, // into the folder: ".." and d.csv
        {KLeft, "..", 0U, false, true}, {KOk, "more", 0U, false, true}, // and up again, on the folder it came from
    };
    for(size_t i = 0; i < sizeof steps / sizeof steps[0]; i++) {
        const int passes = sim_dir_opens;
        sim_tap(steps[i].key); sleep_ms(250);
        m = melody_model();
        CHECK(!strcmp(m.values.custom.name, steps[i].name) && m.values.custom.rank == steps[i].rank && m.values.custom.has_prev == steps[i].prev && m.values.custom.has_next == steps[i].next,
              "key %zu: %s, place %u ('%s' %u, prev %d next %d)", i, steps[i].name, steps[i].rank, m.values.custom.name, m.values.custom.rank, m.values.custom.has_prev, m.values.custom.has_next);
        CHECK(sim_dir_opens - passes <= 1, "key %zu read the folder %d times", i, sim_dir_opens - passes);
    }
    app_quit("melody_one_pass");
}

// The radar is shown: the settings behind it are not kept up to date (and the other way round), yet neither ever shows an old state.
static void s_only_the_shown_screen(void) {
    app_start(); // no list: a full calibration first
    CHECK(wait_startup_discovery(40000), "the start-up discovery");
    sim_tap(KModeNext); CHECK(wait_mode(ModeMonitorUl, 800), "TETRA without a list: the radio only polls");
    sleep_ms(500);
    const unsigned long locks = sim_mutex_acquires; const uint32_t t0 = sim_now_ms();
    sleep_ms(3000);
    const uint32_t ms = sim_now_ms() - t0;
    NOTE("an idle radar: %lu locks per second", (sim_mutex_acquires - locks) * 1000UL / ms);
    // a value changed on the radar is in the settings the moment they open, one changed there is on the radar the moment they close
    hold_level(KHoldMore, 1); CHECK(sim_wait_frame_text("Sens 15", 600), "RIGHT held: Sens 15");
    open_settings();
    { SimSettingsModel m; CHECK(settings_model(&m) && m.values.sensitivity == 15U, "the settings open with the radar's value"); }
    item_set(SettingsItemThreshold, 1); item_set(SettingsItemMute, 1);
    {   const int radar = sim_view_commits(VIEW_RADAR), settings = sim_view_commits(VIEW_SETTINGS);
        sleep_ms(1000);
        const int behind = sim_view_commits(VIEW_RADAR) - radar, shown = sim_view_commits(VIEW_SETTINGS) - settings;
        CHECK(behind == 0 && shown >= 5, "a second in the settings: the radar behind them was copied %d times, the settings %d times", behind, shown); }
    close_settings();
    {   SimFrame first; const uint32_t t = sim_now_ms();
        while(!sim_first_frame(VIEW_RADAR, &first) && sim_now_ms() - t < 500U) usleep(1000);
        CHECK(sim_first_frame(VIEW_RADAR, &first) && sim_frame_has(&first, "Manual -80") && sim_frame_has(&first, "MUTE"), "the radar comes back with an old picture"); }
    {   const int radar = sim_view_commits(VIEW_RADAR), settings = sim_view_commits(VIEW_SETTINGS);
        sleep_ms(1000);
        const int behind = sim_view_commits(VIEW_SETTINGS) - settings, shown = sim_view_commits(VIEW_RADAR) - radar;
        CHECK(behind == 0 && shown >= 5, "a second on the radar: the settings behind it were copied %d times, the radar %d times", behind, shown); }
    // an alert raised while the settings are open leaves no banner behind
    open_settings(); item_set(SettingsItemMute, 0); item_set(SettingsItemThreshold, 0); item_set(SettingsItemMode, 2);
    const int before = sim_count_notifications("green_255");
    sim_set_carrier(3, PMR_CH5_HZ, -70, false, true);
    CHECK(wait_notifs("green_255", before + 1, 4000), "a PMR alert while the settings are open");
    sim_set_carrier(3, PMR_CH5_HZ, -70, false, false);
    sleep_ms((int)ALERT_BANNER_MS + 400);
    close_settings();
    sleep_ms(60);
    CHECK(wait_mode(ModePmr, 200) && !frame_has("PMR 446"), "its banner is over when the radar comes back");
    app_quit("only_the_shown_screen");
}
