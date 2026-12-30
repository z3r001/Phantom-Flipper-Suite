// The direction keys of the radar, the beeps of the settings opening and closing, and who gives way to whom at the speaker.
//
// The other scenarios press the keys of the radar by what they mean (KModeNext, KHoldMore ..); which key of the pad that is, is said here
// and in tests/test_pure.c (test_keys) only. LEFT / RIGHT short are in scenarios_detect.inc.

// ---- UP / DOWN walk the modes; held, LEFT / RIGHT set the detection level, DOWN is Stealth, UP the list of the keys ----
static void s_radar_keys(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "the start is in HYBRID");
    CHECK(sim_wait_frame_text("Sens 14", 600), "the start is at Sens 14");
    sim_tap(KDown); CHECK(wait_mode(ModeMonitorUl, 800), "DOWN: the next mode (Tetra)");
    sim_tap(KDown); CHECK(wait_mode(ModePmr, 800), "DOWN: PMR");
    sim_tap(KUp); CHECK(wait_mode(ModeMonitorUl, 800), "UP: the previous mode (Tetra)");
    sim_tap(KUp); CHECK(wait_mode(ModeHybrid, 800), "UP: Hybrid");
    CHECK(frame_has("Sens 14"), "UP and DOWN leave the detection level alone");
    // held: one step when the key counts as held, one more at every repeat, and it stops at the end of the range
    sim_hold(KRight, 0); CHECK(sim_wait_frame_text("Sens 15", 600), "RIGHT held: more sensitive");
    sim_hold(KLeft, 0); CHECK(sim_wait_frame_text("Sens 14", 600), "LEFT held: less sensitive");
    sim_hold(KLeft, 4); CHECK(sim_wait_frame_text("Sens 9", 600), "LEFT held for longer: five steps");
    sim_hold(KRight, 3); CHECK(sim_wait_frame_text("Sens 13", 600), "RIGHT held for longer: four steps");
    CHECK(frame_mode(ModeHybrid) && !frame_has("CALIBRATING"), "LEFT and RIGHT leave the mode alone and calibrate nothing");
    sim_hold(KDown, 3); CHECK(sim_wait_frame_text("STEALTH", 800) && frame_mode(ModeHybrid), "DOWN held: Stealth, the mode stays");
    sim_hold(KDown, 0); CHECK(wait_gone("STEALTH", 800) && frame_mode(ModeHybrid), "DOWN held again: Stealth off");
    sim_hold(KUp, 3); CHECK(sim_wait_frame_text("Short press", 800), "UP held: the list of the keys");
    sim_hold(KUp, 0); CHECK(wait_mode(ModeHybrid, 800) && frame_has("Sens 13"), "UP held again: the radar as it was");
    // while a calibration runs only Stealth, the mute and the list of the keys answer; its screen names neither of the first two, the
    // backlight tells
    sim_tap(KBack); CHECK(sim_wait_frame_text("CALIBRATING", 800) && sim_wait_frame_text("noise floor", 500), "BACK: the full recalibration");
    const int dark = sim_count_notifications_exact("display_backlight_off");
    sim_tap(KDown); sim_tap(KRight); sim_hold(KRight, 2); sim_hold(KDown, 0); sleep_ms(200);
    CHECK(sim_count_notifications_exact("display_backlight_off") == dark + 1, "DOWN held: Stealth, also while a calibration runs");
    sim_hold(KDown, 0);
    CHECK(wait_gone("CALIBRATING", 60000), "the recalibration ends");
    CHECK(wait_mode(ModeHybrid, 1500) && frame_has("Sens 13"), "the keys pressed during it changed nothing");
    app_quit("radar_keys");
}

// BACK while settings.cfg still has to be written, on a slow card: the run begins only after the write. From the key to the end of the run
// the screen says CALIBRATING, and a key pressed before the run has begun does not mean the radar.
static void s_calibration_no_gap(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(9000), "start");
    sleep_ms(300);
    sim_write_delay_ms = 600;
    sim_hold(KHoldMore, 0); sim_tap(KBack); // the level is a line of settings.cfg: both wait for the next pass of the radio thread
    CHECK(sim_wait_frame_text("CALIBRATING", 500), "the calibration screen at once");
    sleep_ms(150);
    sim_tap(KModeNext); sim_hold(KHoldMore, 1);
    int radar = 0;
    for(const uint32_t t = sim_now_ms(); sim_now_ms() - t < 1500U; usleep(5000)) { SimFrame f; if(sim_get_frame(&f) && !sim_frame_has(&f, "CALIBRATING")) radar++; }
    CHECK(radar == 0, "the radar came back between the key and the run (%d frames)", radar);
    sim_write_delay_ms = 0;
    CHECK(wait_gone("CALIBRATING", 20000) && wait_mode(ModeMonitorUl, 1500) && frame_has("Sens 15"), "neither the mode nor the level has moved");
    app_quit("calibration_no_gap");
}

// ---- the beeps of the settings ----
// The last beep of the settings in the log of the speaker: one tone, its frequency, the volume of the row, its length.
static void check_last_settings_beep(uint32_t hz, uint32_t volume_permille, const char* what) {
    const int n = spk_raw_events(), nth = settings_beeps(SETTINGS_BEEP_OPEN_HZ) + settings_beeps(SETTINGS_BEEP_CLOSE_HZ) - 1; int seen = -1;
    for(int i = 0; i < n; i = spk_session_end(i, n)) {
        const int end = spk_session_end(i, n); uint32_t f = 0;
        if(!settings_beep_session(i, end, &f) || ++seen != nth) continue;
        int start = -1, stop = -1, release = -1; float peak = 0.0f;
        for(int k = i; k < end; k++) {
            const SimSpeakerEvent* e = &sim_speaker_log[k];
            if(e->op == 0) start = k;
            if((e->op == 0 || e->op == 1) && e->vol > peak) peak = e->vol;
            if(e->op == 2 && stop < 0) stop = k;
            if(e->op == 4) release = k;
        }
        CHECK(f == hz, "%s: %u Hz expected, got %u", what, hz, f);
        CHECK(start > i && stop > start && release > stop, "%s: acquire, one tone, stop, release", what);
        if(start < 0 || stop < 0) return;
        const uint32_t ms = sim_speaker_log[stop].t_ms - sim_speaker_log[start].t_ms;
        CHECK(ms >= SETTINGS_BEEP_MS - 5U && ms <= SETTINGS_BEEP_MS + SIREN_RELEASE_MS + 60U, "%s: a beep of about %u ms and its fade-out (%u)", what, SETTINGS_BEEP_MS, ms);
        const float want = (float)volume_permille / 1000.0f;
        CHECK(peak > want - 0.011f && peak < want + 0.011f, "%s: the volume of the beep (%.3f, want %.3f)", what, (double)peak, (double)want);
        return;
    }
    CHECK(false, "%s: the settings made no beep at all", what);
}
static bool wait_settings_beeps(uint32_t hz, int count, int ms) {
    const uint32_t t = sim_now_ms();
    while(sim_now_ms() - t < (uint32_t)ms) { if(settings_beeps(hz) >= count && !sim_speaker_held) return true; usleep(3000); }
    return settings_beeps(hz) >= count;
}

static void s_settings_beep(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    sleep_ms(300);
    CHECK(spk_raw_events() == 0, "nothing sounds before the settings open");
    const uint32_t mid = SIREN_VOLUME_MID_PERMILLE * SETTINGS_BEEP_VOLUME_PCT / 100U;
    const int crumbs = sim_crumb_writes;
    // OK long: one higher beep as the screen opens; Back short: one lower beep as it closes
    const uint32_t t_open = sim_now_ms();
    open_settings();
    CHECK(wait_settings_beeps(SETTINGS_BEEP_OPEN_HZ, 1, 600), "the settings open with a beep");
    check_last_settings_beep(SETTINGS_BEEP_OPEN_HZ, mid, "open");
    NOTE("the opening beep starts %u ms after the key went down", sim_speaker_log[1].t_ms - t_open);
    sleep_ms(400);
    CHECK(settings_beeps(SETTINGS_BEEP_OPEN_HZ) == 1 && settings_beeps(SETTINGS_BEEP_CLOSE_HZ) == 0, "one beep, once");
    close_settings();
    CHECK(wait_settings_beeps(SETTINGS_BEEP_CLOSE_HZ, 1, 600), "the settings close with a beep");
    check_last_settings_beep(SETTINGS_BEEP_CLOSE_HZ, mid, "close (Back short)");
    CHECK(sim_crumb_writes == crumbs, "a visit of the settings writes nothing to lastrun.txt (%d writes)", sim_crumb_writes - crumbs);
    // Back long closes them too
    open_settings(); CHECK(wait_settings_beeps(SETTINGS_BEEP_OPEN_HZ, 2, 600), "open again");
    sim_hold(KBack, 2); CHECK(wait_view(VIEW_RADAR, 800), "Back long: the radar");
    CHECK(wait_settings_beeps(SETTINGS_BEEP_CLOSE_HZ, 2, 600), "Back long: the closing beep");
    // Back on an open accordion closes the accordion, not the settings: no beep yet
    open_settings(); CHECK(wait_settings_beeps(SETTINGS_BEEP_OPEN_HZ, 3, 600), "open, third time");
    sim_list_select(row_of_item(SettingsItemAbout)); sim_hold(KOk, 0); CHECK(wait_accordion(true, 1500), "the accordion is open");
    sim_tap(KBack); CHECK(wait_accordion(false, 1000), "Back closes it"); sleep_ms(300);
    CHECK(settings_beeps(SETTINGS_BEEP_CLOSE_HZ) == 2 && sim_current_view() == VIEW_SETTINGS, "still in the settings: no closing beep");
    // an action that leads back to the radar closes the settings as well
    sim_list_enter(row_of_item(SettingsItemCalibrateQuick));
    CHECK(wait_view(VIEW_RADAR, 800) && wait_settings_beeps(SETTINGS_BEEP_CLOSE_HZ, 3, 600), "Quick calibration: back on the radar, the closing beep");
    CHECK(wait_gone("CALIBRATING", 9000), "the calibration ends");
    // in and out faster than a beep lasts: the closing beep cuts the opening one, neither waits for the other
    sleep_ms(300);
    open_settings(); close_settings();
    CHECK(wait_settings_beeps(SETTINGS_BEEP_CLOSE_HZ, 4, 600), "a quick visit still ends with the closing beep");
    // a preview that still plays when the settings are left goes quiet with them
    open_settings(); sleep_ms(300);
    const int row = row_of_item(SettingsItemSiren);
    sim_list_select(row); sim_tap(KRight);
    CHECK(wait_spk(3, 1, 800), "the preview of High");
    close_settings();
    CHECK(wait_settings_beeps(SETTINGS_BEEP_CLOSE_HZ, 5, 600), "the closing beep");
    check_last_settings_beep(SETTINGS_BEEP_CLOSE_HZ, SIREN_VOLUME_HIGH_PERMILLE * SETTINGS_BEEP_VOLUME_PCT / 100U, "close at High");
    CHECK(!sim_speaker_held && !sim_speaker_running, "the speaker is free afterwards");
    CHECK(!sim_log_contains("Speaker busy"), "the beeps never fight over the speaker");
    app_quit("settings_beep");
    CHECK(settings_beeps(SETTINGS_BEEP_CLOSE_HZ) == 5, "leaving the app is not leaving the settings");
}

// Mute, Stealth and the volume Off: the settings open and close in silence, as the alerts would be silent.
static void settings_visit_quiet(const char* what) {
    const int before = spk_raw_events();
    open_settings(); sleep_ms(250); close_settings(); sleep_ms(250);
    CHECK(spk_raw_events() == before, "%s: the settings must be silent (%d speaker events)", what, spk_raw_events() - before);
}
static void s_settings_beep_quiet(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    sim_tap(KOk); CHECK(sim_wait_frame_text("MUTE", 600), "MUTE not shown");
    settings_visit_quiet("muted");
    sleep_ms(500);
    sim_tap(KOk); CHECK(wait_gone("MUTE", 800), "MUTE not cleared");
    sim_hold(KHoldStealth, 3); CHECK(sim_wait_frame_text("STEALTH", 800), "STEALTH not shown");
    settings_visit_quiet("stealth");
    sim_hold(KHoldStealth, 0); CHECK(wait_gone("STEALTH", 800), "STEALTH not cleared");
    // the volume goes to Off during the visit: the opening beep sounded, the closing one does not
    open_settings(); CHECK(wait_settings_beeps(SETTINGS_BEEP_OPEN_HZ, 1, 600), "the opening beep is back");
    level_walk(row_of_item(SettingsItemSiren), 0);
    const int before = spk_raw_events();
    close_settings(); sleep_ms(300);
    CHECK(spk_raw_events() == before, "volume Off: no closing beep");
    settings_visit_quiet("volume Off");
    app_quit("settings_beep_quiet");
    CHECK(spk_raw_events() == before, "volume Off: the app leaves in silence too");
}

// An alert is worth more than a beep: the settings opened and closed while the siren sounds neither cut it nor queue behind it.
static void s_settings_beep_alert(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    sim_set_carrier(0, 381012500, -55, true, true);
    CHECK(wait_spk(3, 1, 3000), "no siren");
    open_settings(); sleep_ms(120); close_settings();
    CHECK(spk_count(4) == 0, "the siren still sounds when the settings are closed again (a visit of a quarter of a second)");
    CHECK(wait_spk(4, 1, 3000), "the siren never ended");
    check_siren_sound(0, (int)SIREN_YELPS, SIREN_VOLUME_MID_PERMILLE);
    sleep_ms(400);
    CHECK(settings_beeps(SETTINGS_BEEP_OPEN_HZ) == 0 && settings_beeps(SETTINGS_BEEP_CLOSE_HZ) == 0, "no beep on top of the siren and none after it");
    sim_set_carrier(0, 381012500, -55, true, false);
    // once it is over the beeps are back
    open_settings(); CHECK(wait_settings_beeps(SETTINGS_BEEP_OPEN_HZ, 1, 600), "the opening beep after the siren");
    close_settings(); CHECK(wait_settings_beeps(SETTINGS_BEEP_CLOSE_HZ, 1, 600), "the closing beep after the siren");
    app_quit("settings_beep_alert");
}

// The siren does not wait for a melody the owner is listening to: a file of four seconds is auditioned, a handset comes on the air next
// to the Flipper, the melody goes quiet and the siren sounds within half a second of its lights.
static void s_siren_cuts_audition(void) {
    write_cfg("VPL3\n381012500\n");
    melody_write("a.csv", MELODY_HEADER "\n880,880,100,100\n");
    melody_write("long.csv", MELODY_HEADER "\n700,700,1000,100\n710,710,1000,100\n720,720,1000,100\n730,730,1000,100\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    open_settings();
    sim_list_select(row_of_item(SettingsItemCustomFile));
    sleep_ms(300);
    const int mark = spk_events();
    sim_tap(KRight); // Custom is Off: the siren stays the built-in one, the file shown is only listened to
    CHECK(wait_starts_at(mark, 700U, 1, 2500) && !strcmp(melody_model().values.custom.name, "long.csv"), "the long melody is heard");
    const uint32_t t0 = sim_now_ms();
    sim_set_carrier(0, 381012500, -55, true, true);
    CHECK(wait_notifs(SIREN_LIGHTS, 1, 3000), "no siren alert");
    uint32_t t_lights = 0; (void)nth_notification(SIREN_LIGHTS, 0, &t_lights);
    CHECK(wait_starts_at(mark, SIREN_FREQ_LOW_HZ, 1, 1500), "the siren must cut the melody, not wait for it");
    uint32_t t_siren = 0;
    for(int i = mark; i < spk_events() && t_siren == 0; i++) if(spk_log[i].op == 0 && (uint32_t)spk_log[i].freq == SIREN_FREQ_LOW_HZ) t_siren = spk_log[i].t_ms;
    NOTE("carrier at %u ms, lights +%u ms, siren sound +%u ms after the lights", t0, t_lights - t0, t_siren - t_lights);
    CHECK(t_siren - t_lights <= 500U, "the siren sounds %u ms after its lights", t_siren - t_lights);
    CHECK(spk_starts_at(mark, 730U) == 0, "the rest of the melody is not played");
    sim_set_carrier(0, 381012500, -55, true, false);
    sleep_ms(1500);
    close_settings();
    app_quit("siren_cuts_audition");
}

// The Flipper's own Stealth Mode (its lock menu): the firmware silences the notifications by itself, the app silences its speaker.
static void s_flipper_stealth(void) {
    write_cfg("VPL3\n381012500\n");
    sim_rtc_stealth = true;
    app_start();
    CHECK(start_in_tetra(7000), "start");
    open_settings(); sleep_ms(200); close_settings(); sleep_ms(200);
    sim_set_carrier(0, 381012500, -55, true, true);
    CHECK(wait_notifs(SIREN_LIGHTS, 1, 3000), "the alert is raised as usual (the lights; the notification service mutes the vibration)");
    sleep_ms(1500);
    CHECK(spk_raw_events() == 0, "the speaker must stay silent in the Flipper's Stealth Mode (%d events)", spk_raw_events());
    sim_set_carrier(0, 381012500, -55, true, false);
    app_quit("flipper_stealth");
    CHECK(spk_raw_events() == 0, "the app leaves in silence too");
}

// The system ends the app while a melody is shown and not applied ("loader close", a phone over RPC): the settings are still the current
// view, so their exit callback runs in the teardown, when the sound and its lock are already gone.
static void s_closed_from_outside(void) {
    write_cfg("VPL3\n381012500\n");
    melody_write("a.csv", MELODY_HEADER "\n880,880,100,100\n");
    melody_write("b.csv", MELODY_HEADER "\n990,990,100,100\n");
    write_named(PREFS_REL, "VPS1\nlanguage=en\nkeys_page=off\nsound_type=custom\ncustom_file=a.csv\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    open_settings();
    sim_list_select(row_of_item(SettingsItemCustomFile));
    sleep_ms(300);
    sim_tap(KRight); sleep_ms(400);
    const SimSettingsModel shown = melody_model();
    CHECK(!strcmp(shown.values.custom.name, "b.csv") && vp_settings_custom_browsing(&shown.values), "b.csv is shown, a.csv stays in use");
    const int beeps = settings_beeps(SETTINGS_BEEP_CLOSE_HZ);
    mon_run = false; pthread_join(mon_th, NULL);
    const uint32_t t0 = sim_now_ms();
    sim_close_from_outside();
    app_finish("closed_from_outside", t0, 1500U);
    CHECK(settings_beeps(SETTINGS_BEEP_CLOSE_HZ) == beeps, "no beep of the settings while the app is taken down");
    char cfg[4096];
    CHECK(rel_read(PREFS_REL, cfg, sizeof cfg) && strstr(cfg, "custom_file=a.csv\n") != NULL, "the file in use is kept: what was only shown is forgotten");
}
