// 2.3: three short OK = Stealth; the roger beep of a strong PMR446 transmission.
//
// The triple OK (core/vp_keys.c vp_ok_taps_step, ui/vp_view_radar.c): the first two short OK are the mute toggle they always were, the
// third gives the mute back as it was before the first and switches Stealth. The roger beep (core/vp_siren.c vp_roger_beep_frame,
// platform/vp_sound.c VpSoundRoger): 1000 Hz 55 ms, 25 ms of silence, 1500 Hz 85 ms on the sound timer, in the Siren Volume, for a PMR
// peak at or above RSSI_EXTREME_THRESHOLD_DBM; never with mute, stealth or the volume Off, and not replaced by the custom melody.

#define PMR_CH5_HZ 446056250 // PMR channel 5 (the carrier of s_pmr_hybrid)

static void ok_taps(int count, int gap_ms) {
    for(int i = 0; i < count; i++) {
        sim_tap(KOk);
        if(i + 1 < count) sleep_ms(gap_ms);
    }
}

static void s_ok_triple_stealth(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    // three quick presses: Stealth on, the mute as it was (off), nothing else
    ok_taps(3, 120);
    CHECK(sim_wait_frame_text("STEALTH", 800), "three short OK must switch Stealth on");
    sleep_ms(300);
    CHECK(!frame_has("MUTE"), "the mute must stay as it was before the three presses (off)");
    CHECK(wait_prefs_has("stealth=on", 3000), "Stealth must be written to settings.cfg");
    CHECK(wait_prefs_has("mute=off", 3000), "the mute stays off in settings.cfg");
    // three more: Stealth off
    ok_taps(3, 120);
    CHECK(wait_gone("STEALTH", 800), "three more short OK must switch Stealth off");
    CHECK(wait_prefs_has("stealth=off", 3000), "Stealth off must be written to settings.cfg");
    // muted first: the three presses leave the mute on and switch Stealth
    sim_tap(KOk);
    CHECK(sim_wait_frame_text("MUTE", 800), "one short OK is still the mute toggle");
    sleep_ms(600); // a new row
    ok_taps(3, 120);
    CHECK(sim_wait_frame_text("STEALTH", 800), "Stealth on again, from a muted start");
    sleep_ms(300);
    CHECK(wait_prefs_has("mute=on", 3000), "the mute that was on before the three presses stays on (the radar shows STEALTH instead of MUTE)");
    ok_taps(3, 120);
    CHECK(wait_gone("STEALTH", 800), "Stealth off again");
    CHECK(frame_has("MUTE"), "and the mute is still on");
    sim_tap(KOk);
    CHECK(wait_gone("MUTE", 800), "one short OK still toggles the mute");
    // slow presses (a gap longer than OK_TRIPLE_WINDOW_MS) are three mute toggles, never Stealth
    sleep_ms(600);
    ok_taps(3, (int)OK_TRIPLE_WINDOW_MS + 250);
    CHECK(sim_wait_frame_text("MUTE", 800) && !frame_has("STEALTH"), "slow presses are mute toggles (3 toggles: on), never Stealth");
    sim_tap(KOk);
    CHECK(wait_gone("MUTE", 800), "mute off again");
    // another key in the middle ends the row: OK, OK, LEFT (a mode change), OK is not a triple
    sleep_ms(600);
    sim_tap(KOk); sleep_ms(100); sim_tap(KOk); sleep_ms(100); sim_tap(KLeft); sleep_ms(100); sim_tap(KOk);
    sleep_ms(400);
    CHECK(!frame_has("STEALTH"), "a key in between ends the sequence");
    app_quit("ok_triple_stealth");
}

// OK long in the middle of a row ends it and opens the Settings as before; the row does not count across it.
static void s_ok_triple_long(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    sim_tap(KOk); sleep_ms(100); sim_tap(KOk); sleep_ms(100);
    open_settings(); // OK long: the Settings, as before
    close_settings();
    sleep_ms(300);
    CHECK(!frame_has("STEALTH"), "no Stealth from a row cut by a long OK");
    app_quit("ok_triple_long");
}

// ---- the roger beep ----
// The nth speaker session must be the roger beep: two starts, 1000 Hz then 1500 Hz, the volume of the level, nothing else.
static void check_roger_sound(int nth, uint32_t volume_permille) {
    int a = 0, r = 0;
    CHECK(spk_session(nth, &a, &r), "speaker session %d is not complete (acquire .. release)", nth);
    int starts = 0, stop_after_first = -1;
    uint32_t t_start[4] = {0}; float freq[4] = {0}, vol[4] = {0};
    for(int i = a; i <= r; i++) {
        const SimSpeakerEvent* e = &sim_speaker_log[i];
        if(e->op == 0 && starts < 4) { t_start[starts] = e->t_ms; freq[starts] = e->freq; vol[starts] = e->vol; starts++; }
        if(e->op == 2 && starts == 1 && stop_after_first < 0) stop_after_first = (int)(e->t_ms - t_start[0]);
    }
    CHECK(starts == 2 && (uint32_t)freq[0] == ROGER_LOW_HZ && (uint32_t)freq[1] == ROGER_HIGH_HZ, "two starts, %u Hz then %u Hz (%d starts: %.0f, %.0f)",
          ROGER_LOW_HZ, ROGER_HIGH_HZ, starts, freq[0], freq[1]);
    if(starts != 2) return;
    const float want = (float)volume_permille / 1000.0f;
    CHECK(vol[0] > want - 0.011f && vol[0] < want + 0.011f && vol[1] > want - 0.011f && vol[1] < want + 0.011f, "the volume of the level (%.3f, %.3f, want %.3f)", vol[0], vol[1], want);
    CHECK(stop_after_first >= (int)ROGER_LOW_MS - 5 && stop_after_first <= (int)ROGER_LOW_MS + 15, "the first tone lasts about %u ms (%d)", ROGER_LOW_MS, stop_after_first);
    const int gap_end = (int)(t_start[1] - t_start[0]);
    CHECK(gap_end >= (int)(ROGER_LOW_MS + ROGER_GAP_MS) - 5 && gap_end <= (int)(ROGER_LOW_MS + ROGER_GAP_MS) + 15, "the second tone starts about %u ms after the first (%d)",
          ROGER_LOW_MS + ROGER_GAP_MS, gap_end);
    CHECK(sim_speaker_log[r].t_ms - t_start[1] <= ROGER_HIGH_MS + 120U, "the speaker is given back within the tone and its fade-out (%u ms)", sim_speaker_log[r].t_ms - t_start[1]);
}

static void roger_to_pmr_mode(void) {
    CHECK(wait_mode(ModeHybrid, 9000), "the start is in HYBRID");
    sim_tap(KRight); CHECK(wait_mode(ModeMonitorUl, 800), "RIGHT: MONITOR_UL");
    sim_tap(KRight); CHECK(wait_mode(ModePmr, 800), "RIGHT: PMR");
}

static void roger_alert_checks(const char* what) {
    sim_set_carrier(3, PMR_CH5_HZ, -65, false, true); // exactly RSSI_EXTREME_THRESHOLD_DBM: inclusive
    CHECK(wait_notifs("green_255", 1, 4000), "%s: no PMR alert", what);
    CHECK(wait_spk(3, 1, 3000), "%s: no roger beep for a PMR peak at the siren threshold", what);
    CHECK(wait_spk(4, 1, 3000), "%s: the roger beep never ended", what);
    check_roger_sound(0, SIREN_VOLUME_MID_PERMILLE);
    CHECK(spk_count(3) == 1, "%s: one roger beep expected, got %d", what, spk_count(3));
    CHECK(sim_count_notifications(SIREN_LIGHTS) == 0 && alert_notes() == 0, "%s: the siren lights or notes for a PMR alert", what);
    CHECK(sim_count_notifications("vibro_on,green_255") == 1, "%s: the PMR LED + vibration stay", what);
}

static void s_roger_pmr(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    roger_to_pmr_mode();
    roger_alert_checks("PMR mode");
    app_quit("roger_pmr");
}

static void s_roger_hybrid(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "the start is in HYBRID");
    roger_alert_checks("HYBRID mode");
    app_quit("roger_hybrid");
}

// Custom sound On with a valid melody: the roger beep is still the built-in one (never the .csv), the siren would be the melody.
static void s_roger_custom(void) {
    write_cfg("VPL3\n381012500\n");
    melody_write("a_tone.csv", MELODY_HEADER "\n880,880,150,100\n");
    write_named(PREFS_REL, "VPS1\nlanguage=en\nsiren=mid\nsound_type=custom\ncustom_file=a_tone.csv\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "the start is in HYBRID");
    roger_alert_checks("Custom On");
    bool melody_tone = false;
    for(int i = 0; i < spk_events(); i++) if(sim_speaker_log[i].op == 0 && (uint32_t)sim_speaker_log[i].freq == 880U) melody_tone = true;
    CHECK(!melody_tone, "the custom melody must not replace the roger beep");
    app_quit("roger_custom");
}

// Below the threshold (-66 dBm): LED + vibration, no sound.
static void s_roger_below(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    roger_to_pmr_mode();
    sim_set_carrier(3, PMR_CH5_HZ, -66, false, true);
    CHECK(wait_notifs("green_255", 1, 4000), "no PMR alert");
    sleep_ms(1500);
    CHECK(spk_events() == 0, "a PMR peak under the siren threshold must not play the roger beep (%d speaker events)", spk_events());
    app_quit("roger_below");
}

// Mute, Stealth and the volume Off: a strong PMR transmission makes no sound.
static void roger_quiet_run(const char* what, const char* prefs, int taps_mute, bool stealth_triple, const char* alert_needle) {
    write_cfg("VPL3\n381012500\n");
    if(prefs) write_named(PREFS_REL, prefs);
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "%s: the start is in HYBRID", what);
    if(taps_mute) { sim_tap(KOk); CHECK(sim_wait_frame_text("MUTE", 800), "%s: MUTE not shown", what); }
    if(stealth_triple) { ok_taps(3, 120); CHECK(sim_wait_frame_text("STEALTH", 800), "%s: STEALTH not shown", what); }
    sleep_ms(300);
    sim_set_carrier(3, PMR_CH5_HZ, -55, false, true);
    if(alert_needle) CHECK(wait_notifs(alert_needle, 1, 4000), "%s: the alert of the style is missing", what);
    sleep_ms(2000);
    CHECK(spk_events() == 0, "%s: the speaker was used (%d events)", what, spk_events());
}

static void s_roger_muted(void) { roger_quiet_run("muted", NULL, 1, false, "green_255"); app_quit("roger_muted"); }
static void s_roger_stealth(void) { roger_quiet_run("stealth (triple OK)", NULL, 0, true, NULL); app_quit("roger_stealth"); }
static void s_roger_off(void) { roger_quiet_run("volume Off", "VPS1\nlanguage=en\nsiren=off\n", 0, false, "vibro_on,green_255"); app_quit("roger_off"); }

// ---- the exit beep: Back long leaves the app with a double 1800 Hz beep (platform/vp_sound.c vp_sound_exit_beep) ----
static int exit_beep_starts(float hz) {
    const int n = spk_events(); int c = 0;
    for(int i = 0; i < n; i++) if(sim_speaker_log[i].op == 0 && sim_speaker_log[i].freq == hz) c++;
    return c;
}

static void s_exit_beep(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    sleep_ms(300);
    CHECK(spk_events() == 0, "nothing sounds before the exit");
    app_quit("exit_beep");
    CHECK(exit_beep_starts((float)EXIT_BEEP_HZ) == 2 && spk_count(0) == 2, "two beeps of %u Hz at the exit (%d starts)", (unsigned)EXIT_BEEP_HZ, spk_count(0));
    int a = 0, r = 0;
    CHECK(spk_session(0, &a, &r), "one complete speaker session (acquire .. release)");
    CHECK(sim_speaker_log[r].t_ms - sim_speaker_log[a].t_ms >= EXIT_BEEP_MS - 20U && sim_speaker_log[r].t_ms - sim_speaker_log[a].t_ms <= EXIT_BEEP_MS + 150U,
          "the double beep lasts about %u ms (%u)", (unsigned)EXIT_BEEP_MS, (unsigned)(sim_speaker_log[r].t_ms - sim_speaker_log[a].t_ms));
    CHECK(spk_count(2) == 2, "the speaker is stopped after each beep");
}

static void s_exit_beep_muted(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    sim_tap(KOk);
    CHECK(sim_wait_frame_text("MUTE", 800), "muted");
    app_quit("exit_beep_muted");
    CHECK(spk_count(0) == 0 && spk_count(3) == 0, "a muted app leaves in silence");
}

static void s_exit_beep_stealth(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    ok_taps(3, 120);
    CHECK(sim_wait_frame_text("STEALTH", 800), "stealth");
    app_quit("exit_beep_stealth");
    CHECK(spk_count(0) == 0 && spk_count(3) == 0, "a stealth app leaves in silence");
}

static void s_exit_beep_off(void) {
    write_cfg("VPL3\n381012500\n");
    write_named(PREFS_REL, "VPS1\nlanguage=en\nsiren=off\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    app_quit("exit_beep_off");
    CHECK(spk_count(0) == 0 && spk_count(3) == 0, "siren volume Off: the app leaves in silence");
}
