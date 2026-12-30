// One transmission = one alert (core/vp_txtrack.c, workers/vp_radio_tx.c). Included by scenarios.c after scenarios_watchdog.inc
// (it uses wait_pill of scenarios_settings.inc and the log helpers of scenarios_csvlog.inc).
// The owner's report: "I press the PTT and instead of one alert it shows 20 alerts in 3 seconds". A handset near the Flipper is seen on
// many channels (the 58 kHz filter, the overload of the front end): the simulator spreads one carrier over its neighbours with
// sim_rf_overload_db_per_khz, and the TETRA one is a TDMA burst (one slot in four), so every channel drops and confirms again.

// The nine uplinks 381.2875 .. 381.4875 MHz (CH 52 .. 60 of the grid): the PTT is on the middle one, CH 56.
static void tx_write_nine_uplinks(void) {
    char cfg[400] = "VPL3\n";
    for(int i = 0; i < 9; i++) {
        char line[24];
        snprintf(line, sizeof line, "%u\n", 381287500U + 25000U * (unsigned)i);
        strcat(cfg, line);
    }
    write_cfg(cfg);
}

static void s_ptt_one_alert(void) {
    set_rtc(2026, 11, 5, 14, 7, 9);
    tx_write_nine_uplinks();
    app_start();
    CHECK(start_in_tetra(9000), "start in TETRA");
    sleep_ms(800);
    const int before = sim_count_notifications(TETRA_FULL);
    // the PTT: -60 dBm on CH 56, 3 dB lower 25 kHz away, 12 dB lower 100 kHz away: past every threshold on all nine channels; 3 s
    sim_rf_overload_db_per_khz = 0.12;
    sim_transmit(0, 381387500U, -60, true, 3000.0);
    CHECK(wait_notifs(TETRA_FULL, before + 1, 3000), "the PTT must be announced");
    sleep_ms(3000 + TX_HANG_MS + TX_POST_GUARD_MS + 600); // the press, its end, a margin
    // The look that hears it first may be a distant one, too weak for the siren: then the lights come first and the siren follows them
    // when the scan is at the loudest look, within a tour. Nothing else is told about the press.
    CHECK(sim_count_notifications(SIREN_LIGHTS) == 1 && sim_count_notifications_exact(TETRA_FULL_EXACT) <= 1 && sim_log_count("ALERT TETRA") == 1,
          "ONE press of the PTT is ONE alert (%d sirens, %d plain ones, %d log lines)", sim_count_notifications(SIREN_LIGHTS), sim_count_notifications_exact(TETRA_FULL_EXACT), sim_log_count("ALERT TETRA"));
    CHECK(wait_pill(43, 42, "1", 500), "the radar counts ONE TUL event");
    { SimFrame f; CHECK(sim_get_frame(&f) && sim_frame_has(&f, "381.38750"), "the LAST bar names the channel of the PTT (CH 56), not a neighbour"); }
    // a second press after that is a second transmission (its siren is still in its pause)
    const int plain = sim_count_notifications_exact(TETRA_FULL_EXACT);
    sim_transmit(0, 381387500U, -60, true, 1500.0);
    CHECK(wait_notifs(TETRA_FULL, before + 2, 4000), "a second press is a second alert");
    sleep_ms(1500 + TX_HANG_MS + TX_POST_GUARD_MS + 600);
    CHECK(sim_count_notifications_exact(TETRA_FULL_EXACT) == plain + 1 && sim_log_count("ALERT TETRA") == 2 && wait_pill(43, 42, "2", 500), "two presses, two alerts (%d)", sim_log_count("ALERT TETRA"));
    app_quit_ms("ptt_one_alert", 3000U);

    if(!log_load("ptt_one_alert", NAME_2026 ".csv", "2026-11-05")) return;
    { const int a = log_find(0, VpLogAlert, NULL);
      CHECK(log_count(VpLogAlert, NULL) == 2 && log_count(VpLogAlert, "381.387500") == 2, "two Alert lines, both on CH 56 (%d, the first on %s at %s dBm)", log_count(VpLogAlert, NULL), a >= 0 ? g_log[a].f[COL_FREQ] : "-", a >= 0 ? g_log[a].f[COL_RSSI] : "-"); }
    CHECK(log_count(VpLogEnd, NULL) == 2 && log_count(VpLogStillActive, NULL) == 0, "two Activity ended lines, no Still active (%d / %d)", log_count(VpLogEnd, NULL), log_count(VpLogStillActive, NULL));
    const int end = log_find(0, VpLogEnd, "381.387500");
    CHECK(end >= 0 && atof(g_log[end].f[COL_DURATION]) >= 2.0 && atof(g_log[end].f[COL_DURATION]) < 4.5 && atoi(g_log[end].f[COL_RSSI]) >= -62,
          "the first press lasted about 3 s, at about -60 dBm (%s s, %s dBm)", end >= 0 ? g_log[end].f[COL_DURATION] : "-", end >= 0 ? g_log[end].f[COL_RSSI] : "-");
    unsigned activities = 0, ended = 0, lost = 9;
    CHECK(log_totals(g_log[g_log_rows - 1].f[COL_DETAIL], &activities, &ended, &lost) && activities == 2U && ended == 2U && lost == 0U,
          "the totals of the session ('%s')", g_log[g_log_rows - 1].f[COL_DETAIL]);
}

// PMR446: a handset on channel 8 (446.09375 MHz) is the last of the four that one look covers, and the look beside it hears it on its edge.
// Whichever confirms first, the two sides of the channel tell which one it is, and it is one alert.
static void s_pmr_splatter_centre(void) {
    set_rtc(2026, 11, 5, 14, 7, 9);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(9000), "start");
    CHECK(go_mode(ModePmr, 800), "PMR");
    sleep_ms(800);
    const int before = sim_count_notifications("green_255");
    sim_transmit(0, 446093750U, -62, false, 2500.0);
    CHECK(sim_wait_frame_text("446.09375", 3000), "the banner and the LAST bar name channel 8, the real one");
    sleep_ms(2500 + TX_HANG_MS + TX_POST_GUARD_MS + 600);
    CHECK(sim_count_notifications("green_255") == before + 1 && spk_count(3) == 1, "one PMR transmission, one alert, one roger beep (%d, %d)", sim_count_notifications("green_255") - before, spk_count(3));
    CHECK(wait_pill(86, 42, "1", 500), "the radar counts ONE PMR event");
    app_quit_ms("pmr_splatter_centre", 3000U);
    if(!log_load("pmr_splatter_centre", NAME_2026 ".csv", "2026-11-05")) return;
    CHECK(log_count(VpLogAlert, NULL) == 1 && log_count(VpLogAlert, "446.093750") == 1 && log_count(VpLogEnd, "446.093750") == 1,
          "one Alert and one Activity ended, both on channel 8 (%d alerts)", log_count(VpLogAlert, NULL));
}
