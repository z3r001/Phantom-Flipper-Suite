// How long the owner waits for an alert, and what may not stand in its way: the search for the channel, the card, the other band, a radio
// without a lock. The times are those of the simulator (it tunes and listens as long as the chip, its card is as slow as a scenario makes it).

// The ticks from the moment a handset comes on the air to the lights of its alert, and how often the radio was tuned beside `freq` before.
static uint32_t alert_wait(int slot, uint32_t freq, int dbm, const char* lights, int* tunes_beside) {
    const int before = sim_count_notifications(lights), tunes = sim_tune_count;
    const uint32_t t0 = sim_now_ms();
    sim_set_carrier(slot, freq, dbm, true, true);
    CHECK(wait_notifs(lights, before + 1, 4000), "no alert on %u Hz", freq);
    uint32_t t_alert = t0;
    (void)nth_notification(lights, before, &t_alert);
    int beside = 0;
    for(int i = tunes; i < sim_tune_count && sim_tunes[i].t_ms < t_alert; i++) {
        if(sim_tunes[i].freq != freq) beside++;
    }
    sim_set_carrier(slot, freq, dbm, true, false);
    if(tunes_beside) *tunes_beside = beside;
    return t_alert - t0;
}

// One uplink in the list: it is listened to all the time, a frame of 57 ms and the tune before it, so what is left of the wait is the frame
// the press falls into and the DETECT_CONFIRM frames after it. Which channel it is, is looked for after the alert.
static void s_alert_latency(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    uint32_t worst = 0, best = UINT32_MAX;
    // The first sight counts when it held a whole burst, a little more than half the time; then two frames after it are enough.
    const uint32_t fast = DETECT_CONFIRM * (FRAME_SAMPLES + RSSI_SETTLE_TICKS + 1U) + 10U;
    for(int i = 0; i < 8 || (best > fast && i < 16); i++) {
        int beside = 0;
        const uint32_t ms = alert_wait(0, 381012500U, -72, TETRA_FULL, &beside);
        NOTE("press %d: lights after %u ms", i + 1, ms);
        CHECK(beside == 0, "the owner first, then the search for the channel (%d tunes beside it before the lights)", beside);
        if(ms > worst) worst = ms;
        if(ms < best) best = ms;
        // The key is released with the lights, so the channel is looked for in the end of the last burst: only the side that listens first may hear it.
        CHECK(wait_log_count("ALERT TETRA UL 381012500 Hz", i + 1, 1500), "a press that ends with its alert has the right channel too");
        sleep_ms(3500); // the hang and the guard of the tracker: the next press is a new transmission
    }
    CHECK(worst <= (DETECT_CONFIRM + 1U) * (FRAME_SAMPLES + RSSI_SETTLE_TICKS + 1U) + 60U, "the slowest alert took %u ms", worst);
    CHECK(best <= fast, "the fastest alert took %u ms", best);
    app_quit("alert_latency");
}

// An alert whose line does not fit the buffer of the session log any more writes the card, and the first one makes the report too. The
// mode is changed until the buffer is nearly full (every change is a line that waits for the first alert), the card needs a second for
// every write: the lights and the siren must not wait for any of it.
static void s_alert_before_card(void) {
    set_rtc(2026, 11, 5, 14, 7, 9);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    for(int i = 0; i < 12; i++) { sim_tap((i % 2) ? KModePrev : KModeNext); sleep_ms(200); } // about 90 B a line: 1024 B are full
    CHECK(wait_mode(ModeMonitorUl, 800), "back in TETRA");
    sleep_ms(500);
    sim_report_write_delay_ms = 1000;
    const uint32_t ms = alert_wait(0, 381012500U, -55, SIREN_LIGHTS, NULL);
    NOTE("a card of one second per write: lights after %u ms", ms);
    CHECK(ms < 900U, "the alert waited for the card (%u ms)", ms);
    CHECK(wait_spk(3, 1, 500), "the siren sounds with its lights, before the report is written");
    CHECK(wait_log_file(NAME_2026 ".csv", (int)CSVLOG_FLUSH_MS + 6000), "the report is written after it");
    sim_report_write_delay_ms = 0;
    sleep_ms(3500);
    app_quit_ms("alert_before_card", 4000U);
    if(!log_load("alert_before_card", NAME_2026 ".csv", "2026-11-05")) return;
    CHECK(log_count(VpLogAlert, "381.012500") == 1 && log_count(VpLogEnd, "381.012500") == 1, "its Alert and its Activity ended");
}

// A walkie-talkie next to the Flipper, then the police next to it: the two bands have their own pauses, so the siren sounds although a
// roger beep has just been played, the lights of the second alert included. And the other way round.
static void s_bands_apart(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "the start is in HYBRID");
    sim_set_carrier(3, PMR_CH5_HZ, -55, false, true);
    CHECK(wait_notifs("green_255", 1, 4000) && wait_spk(3, 1, 1000), "the PMR alert with its roger beep");
    sim_set_carrier(0, 381012500, -55, false, true); // well inside ALERT_COOLDOWN_MS of the alert before
    CHECK(wait_notifs(SIREN_LIGHTS, 1, 1400), "the TETRA alert is swallowed by the pause of a PMR one");
    CHECK(wait_spk(3, 2, 1000) && wait_spk(4, 2, 3000), "no siren: a roger beep must not cost the police its siren");
    check_siren_sound(1, (int)SIREN_YELPS, SIREN_VOLUME_MID_PERMILLE);
    sim_set_carrier(0, 381012500, -55, false, false); sim_set_carrier(3, PMR_CH5_HZ, -55, false, false);
    sleep_ms(4000);
    // inside its own pause each band stays quiet: lights and vibration only
    sim_set_carrier(3, PMR_CH5_HZ, -55, false, true); CHECK(wait_notifs("green_255", 2, 4000), "a second PMR press");
    sim_set_carrier(0, 381012500, -55, false, true); CHECK(wait_notifs(TETRA_FULL_EXACT, 1, 4000), "a second TETRA press: the normal alert");
    sleep_ms(400);
    CHECK(spk_count(3) == 2 && sim_count_notifications(SIREN_LIGHTS) == 1, "within %u s of the first ones neither sounds again (%d sounds)", (unsigned)(SIREN_COOLDOWN_MS / 1000U), spk_count(3));
    sim_set_carrier(0, 381012500, -55, false, false); sim_set_carrier(3, PMR_CH5_HZ, -55, false, false);
    sleep_ms(4000);
    // the pauses are over: the siren first this time, the roger beep right behind it
    sim_tick_jump(SIREN_COOLDOWN_MS);
    sim_set_carrier(0, 381012500, -55, false, true); CHECK(wait_notifs(SIREN_LIGHTS, 2, 4000), "the siren again");
    sim_set_carrier(3, PMR_CH5_HZ, -55, false, true); CHECK(wait_notifs("green_255", 3, 1400), "a PMR alert right behind a siren");
    CHECK(wait_spk(4, 4, 4000), "the siren, then the roger beep (%d sounds)", spk_count(4));
    check_siren_sound(2, (int)SIREN_YELPS, SIREN_VOLUME_MID_PERMILLE);
    check_roger_sound(3, SIREN_VOLUME_MID_PERMILLE);
    sim_set_carrier(0, 381012500, -55, false, false); sim_set_carrier(3, PMR_CH5_HZ, -55, false, false);
    app_quit("bands_apart");
}

// A radio that locks nowhere below 387 MHz, in the TETRA mode: every tune is given up. The thread must still sleep between two tunes:
// it runs above the timer service, which makes the long presses, so without it OK long and Back long would never come.
static void s_no_lock_leaves_time(void) {
    sim_ext_configure(true, 0);
    sim_ext.pll_lock_min_hz = 387000000U;
    write_cfg("VPL3\n381012500\n381512500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000) && wait_log("Radio: external CC1101", 3000), "start on the module");
    sim_tap(KModeNext); CHECK(wait_mode(ModeMonitorUl, 800), "TETRA");
    sleep_ms(300);
    const int cals = sim_ext_stats.unlocked_cals; const uint32_t t0 = sim_now_ms();
    sleep_ms(1500);
    const uint32_t ms = sim_now_ms() - t0;
    const int tunes = (sim_ext_stats.unlocked_cals - cals) / (2 * (int)EXT_PLL_CAL_TRIES);
    NOTE("%d tunes given up in %u ms", tunes, ms);
    CHECK(tunes > 5, "it goes on trying (%d tunes in %u ms)", tunes, ms);
    CHECK(sim_ext_stats.breathless == 0, "%d tunes followed one that was given up without a tick of sleep between them", sim_ext_stats.breathless);
    CHECK(frame_mode(ModeMonitorUl) && sim_current_view() == VIEW_RADAR, "the radar stays alive");
    open_settings(); close_settings();
    app_quit("no_lock_leaves_time");
    radio_pins_released("no_lock_leaves_time");
}

// Clear Reports in the middle of a transmission: its "Alert" line is gone with the old report, so the new one must not begin with the
// end of something it never announced.
static void s_clear_reports_live(void) {
    set_rtc(2026, 11, 5, 14, 7, 9);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(9000), "start");
    sleep_ms(500); // the radio worker takes the new mode at its next pass, which ends what it was following
    sim_set_carrier(0, 381012500, -72, false, true);
    CHECK(wait_notifs(TETRA_FULL, 1, 4000) && wait_log_file(NAME_2026 ".csv", (int)CSVLOG_FLUSH_MS + 3000), "an alert and its report");
    open_settings();
    sim_list_select(row_of_item(SettingsItemClearReports)); sim_tap(KOk);
    CHECK(wait_item_text(SettingsItemClearReports, "1", 3000), "the report is deleted while the handset is still on the air");
    close_settings();
    sim_set_carrier(0, 381012500, -72, false, false);
    sleep_ms(4000); // the transmission has ended
    sim_set_carrier(0, 381012500, -72, false, true);
    CHECK(wait_notifs(TETRA_FULL, 2, 4000), "the next press");
    sleep_ms(500);
    sim_set_carrier(0, 381012500, -72, false, false);
    sleep_ms(4000);
    app_quit_ms("clear_reports_live", 3000U);
    if(!log_load("clear_reports_live", NAME_2026 ".csv", "2026-11-05")) return;
    CHECK(log_count(VpLogAlert, NULL) == 1 && log_count(VpLogEnd, NULL) == 1 && log_find(0, VpLogAlert, NULL) < log_find(0, VpLogEnd, NULL),
          "the new report: one Alert, then its Activity ended (%d / %d)", log_count(VpLogAlert, NULL), log_count(VpLogEnd, NULL));
    unsigned activities = 0, ended = 0, lost = 9;
    CHECK(log_totals(g_log[g_log_rows - 1].f[COL_DETAIL], &activities, &ended, &lost) && activities == 1U && ended == 1U && lost == 0U, "its totals ('%s')", g_log[g_log_rows - 1].f[COL_DETAIL]);
}

// Another mode in the middle of a transmission. A band that both modes scan goes on as if nothing had happened: one alert, one end, and
// a duration that covers the whole transmission. A band the new mode leaves is closed: its transmission ends there, and one that is on
// the air when the owner comes back is news. A channel that still thought itself active would pass it over in silence.
static void s_mode_change_keeps_activity(void) {
    set_rtc(2026, 12, 24, 10, 0, 0);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "the start is in HYBRID");
    sim_set_carrier(0, 381012500, -75, false, true);
    CHECK(wait_notifs(TETRA_FULL_EXACT, 1, 4000), "the alert, in HYBRID");
    sim_tap(KModeNext); // TETRA, the handset still on the air (the banner covers the line of the mode: the report counts the changes)
    sleep_ms(3000);
    sim_set_carrier(0, 381012500, -75, false, false);
    sleep_ms((int)(TX_HANG_MS + TX_POST_GUARD_MS) + 800);
    CHECK(sim_count_notifications(TETRA_FULL_EXACT) == 1, "one transmission, one alert (%d)", sim_count_notifications(TETRA_FULL_EXACT));

    sim_set_carrier(0, 381012500, -75, false, true);
    CHECK(wait_notifs(TETRA_FULL_EXACT, 2, 4000), "a second transmission");
    sim_tap(KModeNext); // PMR: the TETRA uplinks are not scanned here
    sleep_ms((int)ALERT_COOLDOWN_MS + 1500);
    sim_tap(KModePrev); // back in TETRA, a handset on the air
    CHECK(wait_notifs(TETRA_FULL_EXACT, 3, 3000), "what is on the air when the owner comes back is announced");
    sleep_ms(400); // the radio looks for the channel after the alert
    sim_set_carrier(0, 381012500, -75, false, false);
    sleep_ms((int)(TX_HANG_MS + TX_POST_GUARD_MS) + 600);
    app_quit("mode_change_keeps_activity");
    if(!log_load("mode_change_keeps_activity", "2026-12-24_10-00-00.csv", "2026-12-24")) return;
    CHECK(log_count(VpLogAlert, "381.012500") == 3 && log_count(VpLogEnd, "381.012500") == 3, "three alerts and three ends (%d and %d)",
          log_count(VpLogAlert, "381.012500"), log_count(VpLogEnd, "381.012500"));
    CHECK(log_count(VpLogModeChange, NULL) == 3, "HYBRID, TETRA, PMR, TETRA: three changes (%d)", log_count(VpLogModeChange, NULL));
    const int end = log_find(0, VpLogEnd, "381.012500");
    CHECK(end >= 0 && atof(g_log[end].f[COL_DURATION]) >= 2.5, "the first one lasted over 3 s, whatever the mode did meanwhile (%s s in the report)", (end >= 0) ? g_log[end].f[COL_DURATION] : "no line");
}

// Clear Uplink List on a card that refuses the deletion: the list stays, so what is being followed stays too. The transmission on the air
// keeps its one alert and gets its end when it ends, not when the key was pressed.
static void s_clear_uplinks_refused(void) {
    set_rtc(2026, 12, 24, 10, 0, 0);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    sim_set_carrier(0, 381012500, -75, false, true);
    CHECK(wait_notifs(TETRA_FULL_EXACT, 1, 4000), "the alert");
    sim_fail_remove = 1;
    open_settings();
    item_enter(SettingsItemClearList);
    CHECK(wait_log("Could not delete uplink.cfg, the list is kept", 3000), "the refusal is in the log");
    sim_fail_remove = 0;
    sim_log_errors = 0; // the refusal is the expected error line
    sleep_ms(2000);
    sim_set_carrier(0, 381012500, -75, false, false);
    sleep_ms((int)(TX_HANG_MS + TX_POST_GUARD_MS) + 600);
    CHECK(file_exists("/apps_data/law_enforcement_sniffer/uplink.cfg"), "the list is still on the card");
    app_quit("clear_uplinks_refused");
    if(!log_load("clear_uplinks_refused", "2026-12-24_10-00-00.csv", "2026-12-24")) return;
    const int end = log_find(0, VpLogEnd, "381.012500");
    CHECK(log_count(VpLogAlert, "381.012500") == 1 && log_count(VpLogEnd, "381.012500") == 1, "one alert, one end (%d and %d)", log_count(VpLogAlert, "381.012500"), log_count(VpLogEnd, "381.012500"));
    CHECK(end >= 0 && atof(g_log[end].f[COL_DURATION]) >= 2.0, "the end is the end of the transmission (%s s in the report)", (end >= 0) ? g_log[end].f[COL_DURATION] : "no line");
}
