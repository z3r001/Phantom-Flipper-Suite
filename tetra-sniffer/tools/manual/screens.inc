
// The walk that takes the pictures of the manual (tools/manual/manual.py --screens adds it to a copy of the simulator's scenarios).
// The site shows some of them too, "radar" and "set_sound" only there (../tools/site/frame_screens.py).
static int calibration_percent(void) {
    SimFrame f;
    if(!sim_get_frame(&f)) return -1;
    for(int i = 0; i < f.nstr; i++) { // "51% noise floor", in any language
        unsigned percent; char sign;
        if(sscanf(f.text[i], "%u%c", &percent, &sign) == 2 && sign == '%') return (int)percent;
    }
    return -1;
}
static void at_percent(int percent, int ms) {
    const uint32_t t = sim_now_ms();
    while(calibration_percent() < percent && sim_now_ms() - t < (uint32_t)ms) usleep(4000);
}
static void calibration_over(int ms) {
    const uint32_t t = sim_now_ms();
    while(calibration_percent() >= 0 && sim_now_ms() - t < (uint32_t)ms) usleep(20000);
}
static void picture(const char* what, const char* tag, int settle_ms) {
    char name[64]; snprintf(name, sizeof name, "manual_%s_%s", what, tag);
    sleep_ms(settle_ms); dump_frame(name);
}

static void manual_walk(VpLanguage language, const char* tag) {
    world_language(language);
    // a first start in the language of the manual: the list of the keys, no list of uplinks yet
    { char text[64]; snprintf(text, sizeof text, "VPS1\nlanguage=%s\n", vp_language_token(language)); write_named(PREFS_REL, text); }
    app_start();
    picture("keys_short", tag, 300); sim_tap(KOk);
    picture("keys_long", tag, 300); sim_tap(KOk); sleep_ms(200);
    at_percent(51, 14000); picture("first", tag, 0);
    calibration_over(30000);
    app_quit("manual, first start");

    static char list[1024];
    size_t n = (size_t)snprintf(list, sizeof list, "VPL3\n");
    for(uint32_t i = 0; i < 31U; i++) n += (size_t)snprintf(list + n, sizeof list - n, "%u\n", (unsigned)(381012500U + i * 25000U));
    snprintf(list + n, sizeof list - n, "382512500\n383262500\n384012500\n");
    write_cfg(list);
    {   char command[900], sounds[400]; sdpath(sounds, sizeof sounds, MELODY_DIR_REL);
        snprintf(command, sizeof command, "mkdir -p '%s' && cp '%s'/*.csv '%s/'", sounds, getenv("SIM_MELODIES"), sounds);
        CHECK(system(command) == 0, "the melodies of ghid/melodii_politie were not copied"); }

    set_rtc(2026, 12, 25, 14, 32, 7);
    app_start();
    calibration_over(9000);
    sim_tap(KModeNext); sleep_ms(600);
    for(int tries = 0; tries < 200 && !frame_has("/34"); tries++) usleep(10000); // the total of the list is there when the numbers are short
    picture("radar", tag, 0);
    sim_set_carrier(0, 381212500, -58, true, true);
    CHECK(sim_wait_frame_text("TETRA 381.21250", 4000), "the banner has the channel"); // it begins with the frequency the radio was tuned to
    picture("banner", tag, 0); picture("alert", tag, 1400);
    sim_set_carrier(0, 381212500, -58, true, false); sleep_ms(2500);
    sim_tap(KModeNext); sim_set_carrier(1, 446106250, -72, false, true); picture("pmr_hit", tag, 2600);
    sim_set_carrier(1, 446106250, -72, false, false); sleep_ms(3500);
    sim_tap(KOlder); sleep_ms(300); sim_tap(KOlder); picture("hit", tag, 300); sim_tap(KOk); sleep_ms(300);
    sim_tap(KModePrev); sim_tap(KModePrev); sleep_ms(300);

    open_settings(); picture("set_mode", tag, 200);
    // a report of the day, read on the screen
    write_log_dir_file("2026-12-25_18-04-11.csv",
        "2026-12-25,18:20:09,958.0,x,x,3,446.031250,-88,-95,7,125.4,Internal,Hybrid,,,,\r\n"
        "2026-12-25,18:32:19,1688.0,x,x,49,381.212500,-58,-96,38,12.3,Internal,Hybrid,,,,\r\n");
    sim_list_select(row_of_item(SettingsItemReadReports)); sim_tap(KOk); sleep_ms(400); sim_tap(KDown); picture("report", tag, 300);
    sim_tap(KBack); sleep_ms(300);
    static const struct { SettingsItem item; const char* what; } rows[] = {
        {SettingsItemSensitivity, "set_sens"}, {SettingsItemCustomFile, "set_file"}, {SettingsItemSiren, "set_sound"}, {SettingsItemCalibrateFull, "set_full"}, {SettingsItemLanguage, "set_lang"},
    };
    for(size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
        sim_list_select(row_of_item(rows[i].item)); sleep_ms(200);
        if(rows[i].item == SettingsItemCustomFile) { sim_tap(KRight); sleep_ms(400); }
        picture(rows[i].what, tag, 200);
    }
    sim_list_select(row_of_item(SettingsItemAbout)); sleep_ms(200);
    sim_tap(KOk); sim_tap(KOk); sim_tap(KOk); picture("about", tag, 500);
    sim_tap(KBack); sleep_ms(200);
    app_quit("manual");
}
static void s_manual_en(void) { manual_walk(VpLanguageEn, "en"); }
static void s_manual_ro(void) { manual_walk(VpLanguageRo, "ro"); }
