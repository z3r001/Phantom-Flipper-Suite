// The walk of the short film on the front page (../../../tools/site/film_screens.py). It goes on where screens.inc ends and uses its helpers.
static int film_frames = 0;
static void film(const char* scene, int frames, int every_ms) {
    uint32_t next = sim_now_ms();
    for(int i = 0; i < frames; i++) {
        char name[64]; snprintf(name, sizeof name, "film_%03d_%s", film_frames++, scene);
        dump_frame(name);
        next += (uint32_t)every_ms;
        while(sim_now_ms() < next) usleep(2000);
    }
}
static void s_film(void) {
    world_language(VpLanguageEn);
    write_named(PREFS_REL, "VPS1\nlanguage=en\n");
    app_start(); sleep_ms(300);
    film("press", 28, 100); sim_tap(KOk); sleep_ms(120);
    film("hold", 28, 100); sim_tap(KOk); sleep_ms(120);
    while(calibration_percent() >= 0 && film_frames < 120) film("calibration", 1, 260); // seven seconds, shown in under three
    app_quit("film, first start");

    static char list[1024];
    size_t n = (size_t)snprintf(list, sizeof list, "VPL3\n");
    for(uint32_t i = 0; i < 31U; i++) n += (size_t)snprintf(list + n, sizeof list - n, "%u\n", (unsigned)(381012500U + i * 25000U));
    snprintf(list + n, sizeof list - n, "382512500\n383262500\n384012500\n");
    write_cfg(list);
    set_rtc(2026, 12, 25, 14, 32, 7);
    app_start();
    calibration_over(9000);
    sim_tap(KModeNext); sleep_ms(700);
    film("radar", 20, 100);
    sim_set_carrier(0, 381212500, -58, true, true);
    CHECK(wait_notifs(TETRA_FULL, 1, 4000), "the handset is heard");
    film("alert", 32, 100);
    sim_set_carrier(0, 381212500, -58, true, false); sleep_ms(3500);
    sim_tap(KOlder); sleep_ms(200);
    film("older", 24, 100); sim_tap(KOk); sleep_ms(300);
    open_settings(); film("settings", 8, 100);
    for(int i = 0; i < 6; i++) { sim_tap(KDown); film("settings", 3, 100); }
    close_settings();
    app_quit("film");
}
