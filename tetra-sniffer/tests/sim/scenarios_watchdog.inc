// The continuous carrier watchdog (core/vp_watchdog.c). Included by scenarios.c (it uses its helpers and CHECK).
// A carrier that stays up on a saved TETRA uplink: its alert and the re-alerts of the first 12 s are heard as before; then the channel is a
// muted carrier: no alert (LED, vibration, banner), no new event on the radar and no line of the session log but its "Carrier muted",
// while the live level of the radar goes on. After 3 s without the carrier it is released: a burst on the same frequency is heard again.
static bool wd_wait_log(const char* needle, int ms) {
    const uint32_t t = sim_now_ms();
    while(!sim_log_contains(needle) && sim_now_ms() - t < (uint32_t)ms) usleep(20000);
    return sim_log_contains(needle);
}

static void s_carrier_watchdog(void) {
    set_rtc(2026, 11, 5, 14, 7, 9);
    sim_set_carrier(0, 391012500, -70, false, true);
    write_cfg("VPL3\n381012500\n"); // the uplink of that carrier is saved: HYBRID monitors it and the PMR channels
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "the quick calibration must end in HYBRID");
    sleep_ms(1500);
    sim_tap(KModeNext); CHECK(wait_mode(ModeMonitorUl, 800), "DOWN -> MONITOR_UL");
    sleep_ms(500);
    CHECK(!sim_log_contains("WATCHDOG"), "nothing is muted while no carrier is there");

    // the carrier that never goes away: ONE alert at once (one transmission = one alert; the detector's re-announcements at 5 s and 10 s only log "Still active")
    sim_set_carrier(2, 381012500, -70, false, true);
    CHECK(wait_notifs(TETRA_FULL, 1, 3000), "no alert for the carrier");
    sleep_ms(8500);
    CHECK(sim_count_notifications(TETRA_FULL) == 1, "a held carrier is ONE alert, no re-alert after 5 s or 10 s (%d alerts)", sim_count_notifications(TETRA_FULL));
    CHECK(!sim_log_contains("WATCHDOG muted"), "muted before the 12 s are over");
    CHECK(wd_wait_log("WATCHDOG muted", 4000), "a carrier that has been there for 12 s must be muted");
    const uint32_t t_mute = sim_now_ms();
    CHECK(sim_log_contains("TETRA UL 381012500 Hz"), "the log must name the band and the frequency of the muted carrier");
    CHECK(sim_count_notifications("red_255") == 1 && wait_pill(43, 42, "1", 500), "one alert, one TUL event on the radar (%d LED alerts)", sim_count_notifications("red_255"));

    // 6.8 s after the mute the alert that would have been due (5 s after the last one) has not come; the counter and the banner did not move,
    // the live level of the channel is still there
    while(sim_now_ms() - t_mute < 6800U) usleep(20000);
    CHECK(sim_count_notifications("red_255") == 1 && sim_count_notifications(TETRA_FULL) == 1, "a muted carrier alerted again (%d LED alerts)", sim_count_notifications("red_255"));
    CHECK(wait_pill(43, 42, "1", 300), "a muted carrier moved the counter of the radar");
    { SimFrame f; CHECK(sim_get_frame(&f) && !sim_frame_has(&f, "TETRA 381") && sim_frame_has(&f, "381.01250 MHz"), "no banner, but the live level of the channel stays"); }

    // it drops out for a second and a half and comes back: the detector has let go of it, the watchdog has not
    sim_set_carrier(2, 381012500, -70, false, false); sleep_ms(1500);
    sim_set_carrier(2, 381012500, -70, false, true); sleep_ms(1500);
    CHECK(sim_count_notifications("red_255") == 1 && wait_pill(43, 42, "1", 300), "a muted carrier that drops out for a moment is still the muted one (%d LED alerts)", sim_count_notifications("red_255"));

    // 3 s without the carrier: released; a burst (a handset) on the same frequency is a new carrier and alerts
    sim_set_carrier(2, 381012500, -70, false, false);
    CHECK(wd_wait_log("WATCHDOG released", 6000), "gone for 3 s: the muted carrier must be released");
    sim_set_carrier(2, 381012500, -70, true, true);
    CHECK(wait_notifs(TETRA_FULL, 2, 3000), "released: a burst on the same frequency must alert again (%d)", sim_count_notifications(TETRA_FULL));
    CHECK(wait_pill(43, 42, "2", 500), "the radar counts the new event");
    sleep_ms(500);
    sim_set_carrier(2, 381012500, -70, true, false);
    sleep_ms(3000);
    app_quit_ms("carrier_watchdog", 3000U);

    // the session log: the activity, its re-alerts, the mute that ends it, the release, the burst and its end; nothing in between
    if(!log_load("carrier_watchdog", NAME_2026 ".csv", "2026-11-05")) return;
    static const VpLogEvent want[] = {VpLogAlert, VpLogStillActive, VpLogStillActive, VpLogCarrierMuted, VpLogCarrierReleased, VpLogAlert, VpLogEnd};
    int seen[8], n = 0;
    for(int i = 0; i < g_log_rows && n < 8; i++) {
        if(strcmp(g_log[i].f[COL_FREQ], "381.012500") != 0) continue;
        int e = -1;
        for(int k = 0; k < (int)VpLogEventCount; k++) if(!strcmp(g_log[i].f[COL_EVENT], ev((VpLogEvent)k))) e = k;
        seen[n++] = e;
    }
    bool same = (n == 7);
    for(int i = 0; same && i < 7; i++) same = (seen[i] == (int)want[i]);
    CHECK(same, "the lines of 381.0125 MHz: Alert, Still active x2, Carrier muted, Carrier released, Alert, Activity ended (%d lines)", n);
    const int muted = log_find(0, VpLogCarrierMuted, "381.012500");
    // the watchdog counts its 12 s from the first window above the threshold, the activity from its alert (the confirmation windows later)
    CHECK(muted >= 0 && atof(g_log[muted].f[COL_DURATION]) >= 11.0 && atof(g_log[muted].f[COL_DURATION]) < 20.0, "the mute ends the activity: its duration is the about 12 s it lasted (%s s)",
          muted >= 0 ? g_log[muted].f[COL_DURATION] : "-");
    const int end = log_find(muted, VpLogEnd, "381.012500");
    CHECK(end > muted && atof(g_log[end].f[COL_DURATION]) >= 0.3 && atof(g_log[end].f[COL_DURATION]) < 3.0, "the burst after the release is its own activity (%s s)", end >= 0 ? g_log[end].f[COL_DURATION] : "-");
    unsigned activities = 0, ended = 0, lost = 9;
    CHECK(log_totals(g_log[g_log_rows - 1].f[COL_DETAIL], &activities, &ended, &lost) && activities == 2U && ended == 2U && lost == 0U, "two activities, both ended ('%s')", g_log[g_log_rows - 1].f[COL_DETAIL]);
}
