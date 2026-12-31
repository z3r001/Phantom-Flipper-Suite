// Scenarios: the heap of the app (sim_impl.c, "the heap of the app": the app's own blocks exactly, the firmware's objects at
// their ARM sizes). Included by scenarios.c after the GPS scenarios (it uses their helpers).
//
// Everything on at once (an external CC1101 on the 5 V, the GPS
// with sentences arriving, the debug trace, the session log, the saved mode, an alert with its siren,
// the settings with the About accordion open): the peak must stay under HEAP_ALL_ON_BUDGET, and once everything is switched off
// again the heap at rest must be the one of a start with everything off (nothing that was switched off keeps a byte).

// The most the app may hold with everything on: what is left of the heap of a Flipper Zero with Momentum (about 190 KB in all)
// once the firmware's services run and the .fap (about 77 KB of code and data) is loaded, with a wide margin for the firmware's
// own buffers while the app runs (the GUI, the storage service, the notifications).
#define HEAP_ALL_ON_BUDGET (40L * 1024L)

// The heap at rest: the least of 20 readings over a second (a write of the log, a save of settings.cfg take a buffer for a moment).
static long heap_at_rest(void) {
    long least = sim_heap_live();
    for(int i = 0; i < 20; i++) { usleep(50000); const long now = sim_heap_live(); if(now < least) least = now; }
    return least;
}

static volatile bool g_gps_feed_run;
static void* gps_feeder(void* unused) {
    (void)unused;
    for(int s = 0; g_gps_feed_run; s = (s + 1) % 60) {
        char body[128], line[160];
        snprintf(body, sizeof body, "GNGGA,2015%02d.00,4426.12345,N,02606.54321,E,1,09,0.9,80.0,M,35.0,M,,", s);
        uint8_t sum = 0;
        for(const char* p = body; *p; p++) sum ^= (uint8_t)*p;
        snprintf(line, sizeof line, "$%s*%02X\r\n", body, sum);
        (void)sim_serial_feed(line, strlen(line)); // 0 while the GPS does not listen: the module's bytes are lost, as on the wire
        usleep(500000);
    }
    return NULL;
}

static void heap_world(void) {
    sim_ext_configure(true, 0);
    sim_ext.needs_5v = true;
    write_cfg("VPL3\n381012500\n");
}

static void s_heap_all_on(void) {
    // (1) everything off (the defaults: the session log on), the same external module: the heap at rest
    heap_world();
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000) && wait_log("Radio: external CC1101", 3000), "start with everything off");
    sleep_ms(1500);
    const long rest_off = heap_at_rest();
    const long blocks_off = sim_heap_blocks();
    NOTE("everything off: %ld bytes at rest (%ld blocks of the app, %d views), the most so far %ld", rest_off, blocks_off, sim_views_live(), sim_heap_peak());
    app_quit_ms("heap_all_on (off)", 3000U);

    // (2) everything on
    reset_world("heap_all_on");
    heap_world();
    world_prefs("gps=on\ndebug_trace=on\nmode=tetra\n");
    g_gps_feed_run = true;
    pthread_t feeder; pthread_create(&feeder, NULL, gps_feeder, NULL);
    app_start();
    CHECK(wait_mode(ModeMonitorUl, 12000) && wait_log("Radio: external CC1101", 3000), "the saved mode: the start is in TETRA, on the external module");
    CHECK(wait_serial_acquired(1, 3000), "the GPS runs");
    open_settings();
    CHECK(wait_gps_status(VpGpsFixed, 3000), "the GPS has its fix");
    sim_list_select(sim_list_count() - 1);
    sim_hold(KOk, 0);
    CHECK(wait_accordion(true, 1500), "the About accordion is open");
    sim_set_carrier(0, 381012500U, -60, false, true); // a handset on the saved uplink: an alert and its siren
    CHECK(wait_notifs(TETRA_FULL, 1, 20000) && wait_notifs(SIREN_LIGHTS, 1, 3000), "the alert and its siren with everything on");
    sleep_ms(1500);
    sim_set_carrier(0, 381012500U, -60, false, false);
    const long peak_on = sim_heap_peak();
    NOTE("everything on: the most %ld bytes (budget %ld), %ld now (%ld blocks of the app, %d views)", peak_on, HEAP_ALL_ON_BUDGET, sim_heap_live(), sim_heap_blocks(), sim_views_live());
    CHECK(peak_on <= HEAP_ALL_ON_BUDGET, "with everything on the app holds %ld bytes at its most, over the budget of %ld", peak_on, HEAP_ALL_ON_BUDGET);

    // (3) everything off again: the heap at rest is the one of the start with everything off
    sim_hold(KOk, 0);
    CHECK(wait_accordion(false, 1500), "the accordion closed: its block freed");
    item_set(SettingsItemGps, 0);
    item_set(SettingsItemDebug, 0);
    item_set(SettingsItemMode, (int)ModeHybrid);
    close_settings();
    {   const uint32_t t = sim_now_ms(); while(!sim_serial_is_free() && sim_now_ms() - t < 2000U) usleep(10000); }
    sleep_ms(1500); // the GPS thread has ended; the tick reaped the last sound
    const long rest_after = heap_at_rest();
    NOTE("everything off again: %ld bytes at rest (%ld blocks, %d views), the start with everything off had %ld", rest_after, sim_heap_blocks(), sim_views_live(), rest_off);
    CHECK(rest_after == rest_off && sim_heap_blocks() == blocks_off, "what was switched off keeps %ld bytes (%ld blocks more)", rest_after - rest_off, sim_heap_blocks() - blocks_off);
    g_gps_feed_run = false;
    pthread_join(feeder, NULL);
    sim_log_errors = 0;
    app_quit_ms("heap_all_on", 3000U); // app_finish: nothing of the app is left on the heap
}

// A heap with little left (another app, a fragmented heap): every feature the owner switches on asks the heap first and stays
// off with a log line (HEAP_RESERVE_BYTES left for the firmware) instead of stopping the Flipper; with the heap back, they work.
static void s_heap_low(void) {
    sim_ext_configure(true, 0); // the GPS row is usable only with the external dev board
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000) && wait_log("Radio: external CC1101", 3000), "start with a normal heap, on the dev board");
    sim_heap_max_block = 3000U; // less than HEAP_RESERVE_BYTES: nothing optional may be taken now
    sim_log_clear();
    open_settings();
    sim_list_select(sim_list_count() - 1);
    sim_hold(KOk, 0);
    sleep_ms(400);
    CHECK(accordion_state(false, 0, 0) && wait_log("Heap: a text of the settings needs", 1000), "the accordion stays closed, the log says why");
    sim_list_select(0); sim_log_clear(); sim_tap(KOk); sleep_ms(400);
    CHECK(report_open(false, 100) && wait_log("Heap: a text of the settings needs", 1000), "a report stays closed too, the log says why");
    item_set(SettingsItemGps, 1);
    CHECK(wait_log("Heap: the GPS needs", 2000) && wait_gps_status(VpGpsBusy, 1000) && sim_serial_acquires == 0 && sim_expansion_disabled == 0,
          "the GPS does not start: Busy, nothing taken");
    sleep_ms(1500);
    CHECK(sim_log_count("Heap: the GPS needs") == 1, "one refusal per switch-on (%d)", sim_log_count("Heap: the GPS needs"));
    // the heap is back: off and on again, and every feature works
    sim_heap_max_block = 80000U;
    item_set(SettingsItemGps, 0);
    item_set(SettingsItemGps, 1);
    CHECK(wait_serial_acquired(1, 2000) && wait_gps_status(VpGpsSilent, 1000), "the GPS starts");
    sim_list_select(sim_list_count() - 1);
    sim_hold(KOk, 0);
    CHECK(wait_accordion(true, 1500), "the accordion opens");
    sim_hold(KOk, 0);
    CHECK(wait_accordion(false, 1500), "and closes");
    // a report opens, there is none yet: OK closes the line that says so
    sim_list_select(0); sim_tap(KOk); CHECK(report_open(true, 1500), "a report opens"); sim_tap(KOk); CHECK(report_open(false, 1500), "and closes");
    // its NFC tag takes what the others can spare: a small one, none at all, and the largest
    {   char* text = malloc(600U * 128U); size_t used = (size_t)sprintf(text, "# a note\r\nDate,Time\r\n");
        for(int i = 0; i < 600; i++) used += (size_t)sprintf(text + used, "2026-12-30,%02d:%02d:%02d,%d.0,x,x,41,381.%02d2500,-%d,-90,20,5.0,Internal,Hybrid,,,,\r\n", 8 + i / 3600, (i / 60) % 60, i % 60, i, i % 100, 60 + i % 30);
        write_log_dir_file("2026-12-30_08-00-00.csv", text); free(text); }
    static const struct { size_t block; int least, most; } heaps[] = {{30000U, 9000, 10600}, {20000U, -1, -1}, {80000U, 11000, (int)NFC_TEXT_MAX + 100}};
    for(size_t i = 0; i < sizeof heaps / sizeof heaps[0]; i++) {
        sim_heap_max_block = heaps[i].block;
        sim_tap(KOk); CHECK(report_open(true, 1500) && sim_wait_frame_text("30.12.2026 08:00 (1/1)", 3000), "the report opens with %zu bytes", heaps[i].block);
        sleep_ms(500);
        char got[40000]; const int n = sim_phone_reads(got, sizeof got, -1);
        CHECK(n >= heaps[i].least && n <= heaps[i].most, "a tag of %d bytes with a block of %zu", n, heaps[i].block);
        NOTE("a free block of %zu: a tag of %d bytes, the app holds %ld", heaps[i].block, n, sim_heap_live());
        sim_tap(KBack); CHECK(report_open(false, 1500), "closed");
    }
    close_settings();
    app_quit_ms("heap_low", 3000U);
}
