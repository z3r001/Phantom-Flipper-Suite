// What the scan hears and what the radar shows of it: a handset under the threshold, clicks that are none, the channel between two
// neighbours, a transmission that comes closer, the list of detections (LEFT / RIGHT) and the list of the keys.
// Included by scenarios.c after scenarios_latency.inc (it uses the speaker, the log and the pill helpers of the files before it).

// The four uplinks 381.0125 .. 381.0875 MHz: neighbours, so two tunings cover them.
#define FOUR_UPLINKS "VPL3\n381012500\n381037500\n381062500\n381087500\n"

static void wait_past_transmission(void) { sleep_ms((int)(TX_HANG_MS + TX_POST_GUARD_MS) + 800); } // the next one is a new one

// The noise of the simulator has a mean of -104 dBm, its peaks a floor of about -101, so the AUTO threshold lies at about -95. A handset at
// -97 stays under it: it is known by its slot, 12.8 ms that stand out from the silence of the same frame. In MANUAL the owner's threshold is
// absolute, so the same handset is none.
static void s_faint_handset(void) {
    set_rtc(2026, 12, 25, 10, 0, 0);
    write_cfg(FOUR_UPLINKS);
    app_start();
    CHECK(start_in_tetra(7000), "start");
    sleep_ms(3000);
    CHECK(sim_count_notifications(TETRA_FULL) == 0, "an alert without a handset");
    sim_transmit(0, 381037500U, -97, true, 4000.0);
    const uint32_t t0 = sim_now_ms();
    CHECK(wait_notifs(TETRA_FULL, 1, 4000), "a handset under the threshold is not heard");
    NOTE("a handset 7 dB over the noise: lights after %u ms", sim_now_ms() - t0);
    CHECK(sim_wait_frame_text("TETRA 381.0", 600), "its banner");
    sleep_ms(4000); wait_past_transmission();
    CHECK(sim_count_notifications(TETRA_FULL) == 1 && wait_pill(43, 42, "1", 500), "one transmission, one alert (%d)", sim_count_notifications(TETRA_FULL));
    open_settings(); item_set(SettingsItemThreshold, 1); item_set(SettingsItemManual, 0); close_settings(); // -90 dBm, the finest of MANUAL
    sleep_ms(500);
    sim_transmit(0, 381037500U, -97, true, 3000.0);
    sleep_ms(3500);
    CHECK(sim_count_notifications(TETRA_FULL) == 1, "MANUAL -90 dBm: what is under it is no detection");
    app_quit("faint_handset");
    if(!log_load("faint_handset", "2026-12-25_10-00-00.csv", "2026-12-25")) return;
    const int alert = log_find(0, VpLogAlert, NULL);
    CHECK(alert >= 0 && atoi(g_log[alert].f[COL_RSSI]) <= -93 && atoi(g_log[alert].f[COL_RSSI]) >= -98, "the report has its real level (%s dBm)", alert >= 0 ? g_log[alert].f[COL_RSSI] : "-");
}

// A motor or a switch near the Flipper: clicks of 4 ms on every channel, 25 a second, 24 dB over the noise. Until 2.4 two loud samples of a
// window were a detection. They alert nobody, and a handset among them is still found.
static void s_clicks_are_no_handset(void) {
    write_cfg(FOUR_UPLINKS);
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "start");
    sim_set_clicks(1, -80, 4.0, 40.0, true);
    sleep_ms(12000);
    CHECK(sim_count_notifications("red_255") == 0 && sim_count_notifications("green_255") == 0, "clicks raised %d TETRA and %d PMR alerts",
          sim_count_notifications("red_255"), sim_count_notifications("green_255"));
    sim_set_carrier(0, 381012500U, -72, true, true);
    CHECK(wait_notifs(TETRA_FULL, 1, 4000), "a handset among the clicks is not heard");
    // it falls silent, the clicks go on: they must not keep its transmission alive until the watchdog takes them for a carrier that never goes away
    sim_set_carrier(0, 381012500U, -72, true, false); sleep_ms(14000);
    CHECK(!sim_log_contains("WATCHDOG muted"), "the clicks were muted as a carrier");
    CHECK(sim_count_notifications(TETRA_FULL) == 1, "the clicks raised an alert (%d)", sim_count_notifications(TETRA_FULL));
    // Faster ones, so that there is one in everything the radio hears: they must not hold the look either, or the next press passes for the last.
    sim_set_clicks(1, -80, 4.0, 20.0, true);
    for(int i = 2; i <= 4; i++) {
        sim_set_carrier(0, 381012500U, -72, true, true);
        CHECK(wait_notifs(TETRA_FULL, i, 7000), "press %d among the clicks is not heard", i);
        sim_set_carrier(0, 381012500U, -72, true, false); sleep_ms(4000);
    }
    sim_set_clicks(1, -80, 4.0, 20.0, false);
    app_quit("clicks_are_no_handset");
}

// The radio listens between two neighbours, or in the middle of four PMR channels. Which one it was is found out after the alert.
static void s_the_right_channel(void) {
    static const uint32_t uplink[] = {381012500U, 381037500U, 381062500U, 381087500U};
    static const uint32_t pmr[] = {446006250U, 446043750U, 446093750U, 446106250U, 446193750U}; // channels 1, 4, 8, 9, 16: the ends of the looks
    set_rtc(2026, 12, 25, 10, 0, 0);
    write_cfg(FOUR_UPLINKS);
    app_start();
    CHECK(start_in_tetra(7000), "start");
    CHECK(wait_uplinks(4, 1000), "\"UL 1-2/4\": two of the four at a time");
    for(size_t i = 0; i < sizeof uplink / sizeof uplink[0]; i++) {
        char text[24]; snprintf(text, sizeof text, "TETRA %u.%05u", uplink[i] / 1000000U, (uplink[i] % 1000000U) / 10U);
        sim_transmit(0, uplink[i], -75, true, 1500.0);
        CHECK(sim_wait_frame_text(text, 2500), "the banner names %s", text);
        sleep_ms(1500); wait_past_transmission();
    }
    CHECK(go_mode(ModePmr, 800), "PMR");
    for(size_t i = 0; i < sizeof pmr / sizeof pmr[0]; i++) {
        char text[24]; snprintf(text, sizeof text, "PMR %u.%05u", pmr[i] / 1000000U, (pmr[i] % 1000000U) / 10U);
        sim_transmit(0, pmr[i], -75, false, 1500.0);
        CHECK(sim_wait_frame_text(text, 2500), "the banner names %s", text);
        sleep_ms(1500); wait_past_transmission();
    }
    app_quit("the_right_channel");
    if(!log_load("the_right_channel", "2026-12-25_10-00-00.csv", "2026-12-25")) return;
    CHECK(log_count(VpLogAlert, NULL) == 9 && log_count(VpLogEnd, NULL) == 9, "nine transmissions, nine alerts, nine ends (%d, %d)", log_count(VpLogAlert, NULL), log_count(VpLogEnd, NULL));
    for(size_t i = 0; i < 9U; i++) {
        const uint32_t f = (i < 4U) ? uplink[i] : pmr[i - 4U];
        char text[16]; snprintf(text, sizeof text, "%u.%06u", f / 1000000U, f % 1000000U);
        CHECK(log_count(VpLogAlert, text) == 1 && log_count(VpLogEnd, text) == 1, "the report has one Alert and one Activity ended on %s MHz", text);
    }
}

// A transmission that is weak when it begins and strong a moment later (a car that comes round the corner): the lights at once, the siren
// when it is close, still one alert.
static void s_siren_when_close(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    sim_set_carrier(0, 381012500U, -84, true, true);
    CHECK(wait_notifs(TETRA_FULL_EXACT, 1, 3000), "the alert of a distant handset");
    sleep_ms(400);
    CHECK(spk_events() == 0, "no siren for a distant one");
    sim_set_carrier(0, 381012500U, -55, true, true);
    CHECK(wait_notifs(SIREN_LIGHTS, 1, 1200) && wait_spk(3, 1, 500), "it has come close: the siren");
    sleep_ms(3000);
    CHECK(sim_count_notifications(SIREN_LIGHTS) == 1 && sim_count_notifications_exact(TETRA_FULL_EXACT) == 1, "one siren, one alert (%d, %d)",
          sim_count_notifications(SIREN_LIGHTS), sim_count_notifications_exact(TETRA_FULL_EXACT));
    CHECK(wait_pill(43, 42, "1", 500), "the radar counts one transmission");
    sim_set_carrier(0, 381012500U, -55, true, false);
    wait_past_transmission();
    // a walkie-talkie: the light and the vibration came with its alert, so it gets the beep alone
    CHECK(go_mode(ModePmr, 1500), "PMR");
    const int beeps = spk_count(3);
    sim_set_carrier(1, 446056250U, -84, false, true);
    CHECK(wait_notifs("green_255", 1, 3000), "the alert of a distant walkie-talkie");
    sleep_ms(400); CHECK(spk_count(3) == beeps, "no beep for a distant one");
    sim_set_carrier(1, 446056250U, -55, false, true);
    CHECK(wait_spk(3, beeps + 1, 1200), "it has come close: the roger beep");
    sleep_ms(2000); CHECK(spk_count(3) == beeps + 1 && sim_count_notifications("green_255") == 1, "one beep, one alert (%d, %d)", spk_count(3) - beeps, sim_count_notifications("green_255"));
    sim_set_carrier(1, 446056250U, -55, false, false);
    app_quit("siren_when_close");
}

// Two handsets, the second one two seconds after the first: longer than a pause of speech, shorter than the end of the first one takes to be
// told. The second is another handset (625 kHz away), so it is a new alert, and the end of the first one is told before it.
static void s_two_handsets(void) {
    set_rtc(2026, 12, 25, 10, 0, 0);
    write_cfg("VPL3\n381012500\n381637500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    sim_transmit(0, 381012500U, -70, true, 1500.0);
    CHECK(wait_notifs(TETRA_FULL, 1, 3000), "the first handset");
    sleep_ms(1500 + (int)TX_HANG_MS + 400);
    sim_transmit(1, 381637500U, -75, true, 1500.0);
    CHECK(wait_notifs(TETRA_FULL, 2, 900) && sim_wait_frame_text("TETRA 381.63750", 600), "the second one is news although the end of the first is not told yet");
    sleep_ms(1500); wait_past_transmission();
    // the same handset again after a breath of two seconds: the same transmission goes on
    sim_transmit(1, 381637500U, -75, true, 1500.0);
    CHECK(wait_notifs(TETRA_FULL, 3, 3000), "a third transmission");
    sleep_ms(1500 + (int)TX_HANG_MS + 400);
    sim_transmit(1, 381637500U, -75, true, 1500.0);
    sleep_ms(1500); wait_past_transmission();
    CHECK(sim_count_notifications(TETRA_FULL) == 3 && wait_pill(43, 42, "3", 500), "a breath between two presses is no new alert (%d)", sim_count_notifications(TETRA_FULL));
    app_quit("two_handsets");
    if(!log_load("two_handsets", "2026-12-25_10-00-00.csv", "2026-12-25")) return;
    CHECK(log_count(VpLogAlert, "381.012500") == 1 && log_count(VpLogEnd, "381.012500") == 1 && log_count(VpLogAlert, "381.637500") == 2 && log_count(VpLogEnd, "381.637500") == 2,
          "three transmissions, each with one Alert and one Activity ended (%d, %d)", log_count(VpLogAlert, NULL), log_count(VpLogEnd, NULL));
    CHECK(log_find(0, VpLogEnd, "381.012500") < log_find(0, VpLogAlert, "381.637500"), "the end of the first one stands before the alert of the second one");
    const int last = log_find(log_find(0, VpLogEnd, "381.637500") + 1, VpLogEnd, "381.637500");
    CHECK(last >= 0 && atof(g_log[last].f[COL_DURATION]) >= 4.5, "the two presses are one transmission, the breath included (%s s)", last >= 0 ? g_log[last].f[COL_DURATION] : "-");
}

// The list grows while a handset is on the air (a full calibration finds the station next to its own): the looks are other ones from then
// on. The transmission that was being followed gets its end, and nothing hangs in the list or in the report.
static void s_list_grows_live(void) {
    set_rtc(2026, 12, 25, 10, 0, 0);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    sim_set_carrier(0, 381012500U, -75, true, true);
    CHECK(wait_notifs(TETRA_FULL, 1, 3000), "the alert");
    sim_set_carrier(1, 391037500U, -70, false, true);
    CHECK(discover_now(40000) && wait_uplinks(2, 1000), "the full calibration found the station next to it: \"UL 1-2/2\"");
    sim_set_carrier(0, 381012500U, -75, true, false);
    sleep_ms(1500); wait_past_transmission();
    sim_tap(KOlder); CHECK(sim_wait_frame_text(T(VpStrHitLasted), 600), "the newest detection has ended");
    CHECK(!frame_has(T(VpStrHitOnAir)), "a transmission hangs in the list");
    app_quit("list_grows_live");
    if(!log_load("list_grows_live", "2026-12-25_10-00-00.csv", "2026-12-25")) return;
    CHECK(log_count(VpLogAlert, NULL) == log_count(VpLogEnd, NULL) && log_count(VpLogAlert, "381.012500") == log_count(VpLogAlert, NULL), "every alert has its end, all on its channel (%d, %d)",
          log_count(VpLogAlert, NULL), log_count(VpLogEnd, NULL));
}

// ---- the list of detections ----
static bool wait_hit(const char* place, const char* what, int ms) {
    const uint32_t t = sim_now_ms();
    do { SimFrame f; if(sim_get_frame(&f) && sim_frame_has(&f, place) && sim_frame_has(&f, what) && sim_frame_has(&f, T(VpStrHits))) return true; usleep(5000); } while(sim_now_ms() - t < (uint32_t)ms);
    return false;
}
static void s_hits_list(void) {
    set_rtc(2026, 12, 25, 10, 20, 30);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "start");
    // nothing yet: the page says so, and the other way leads back
    sim_tap(KOlder); CHECK(wait_hit("0/0", "---", 600), "LEFT without a detection: an empty list");
    sim_tap(KNewer); CHECK(wait_mode(ModeHybrid, 600), "RIGHT past the newest: the radar");
    // a handset, then a walkie-talkie
    sim_transmit(0, 381012500U, -70, true, 2000.0);
    CHECK(wait_notifs(TETRA_FULL, 1, 4000), "the handset");
    sleep_ms(2000); wait_past_transmission();
    sim_transmit(1, 446056250U, -62, false, 1000.0);
    CHECK(wait_notifs("green_255", 1, 4000), "the walkie-talkie");
    sleep_ms(1000); wait_past_transmission();
    sim_tap(KOlder); CHECK(wait_hit("1/2", "446.05625 MHz", 600), "LEFT: the newest");
    dump_frame("hit_pmr");
    { SimFrame f; CHECK(sim_get_frame(&f) && sim_frame_has(&f, "PMR CH 5") && sim_frame_has(&f, "-62dBm") && sim_frame_has(&f, "10:20:30") && sim_frame_has(&f, " s"), "its channel, its peak, its time and how long it lasted"); }
    sim_tap(KOlder); CHECK(wait_hit("2/2", "381.01250 MHz", 600), "LEFT: the one before");
    { SimFrame f; CHECK(sim_get_frame(&f) && sim_frame_has(&f, "TETRA") && sim_frame_has(&f, "-70dBm"), "the handset"); }
    dump_frame("hit_tetra");
    sim_tap(KOlder); sleep_ms(200); CHECK(frame_has("2/2"), "LEFT stops at the oldest");
    sim_tap(KNewer); CHECK(wait_hit("1/2", "446.05625 MHz", 600), "RIGHT: the newer one");
    sim_tap(KNewer); CHECK(wait_mode(ModeHybrid, 600), "RIGHT past the newest: the radar");
    sim_tap(KNewer); CHECK(wait_hit("1/2", "446.05625 MHz", 600), "RIGHT from the radar opens the newest too");
    // OK and Back close it and do nothing else; the keys that walk the modes do what they always do
    sim_tap(KOk); CHECK(wait_mode(ModeHybrid, 600) && !frame_has("MUTE"), "OK closes the page and leaves the mute alone");
    sim_tap(KOlder); CHECK(wait_hit("1/2", "446", 600), "open again");
    sim_tap(KBack); CHECK(wait_mode(ModeHybrid, 600) && !frame_has("CALIBRATING"), "Back closes the page and starts no calibration");
    sim_tap(KOlder); CHECK(wait_hit("1/2", "446", 600), "open again");
    sim_tap(KModeNext); CHECK(wait_mode(ModeMonitorUl, 800), "DOWN: the next mode, on the radar");
    // it goes back to the radar by itself, later when a key was pressed meanwhile
    sim_tap(KOlder); CHECK(wait_hit("1/2", "446", 600), "open again");
    sleep_ms((int)HIT_SHOWN_MS - 2500);
    sim_tap(KOlder); CHECK(wait_hit("2/2", "381", 600), "still open");
    sleep_ms((int)HIT_SHOWN_MS - 1500); CHECK(frame_has("2/2"), "the time counts from the last key");
    CHECK(wait_mode(ModeMonitorUl, 3000), "the page closes by itself");
    // an alert is never hidden by a page; what is on the air is in the list at once
    sim_tap(KOlder); CHECK(wait_hit("1/2", "446", 600), "open again");
    sim_set_carrier(0, 381012500U, -70, true, true);
    CHECK(wait_notifs(TETRA_FULL, 2, 4000) && sim_wait_frame_text("TETRA 381.01250", 600), "the alert closes the page");
    sleep_ms((int)ALERT_BANNER_MS + 300);
    sim_tap(KOlder); CHECK(wait_hit("1/3", T(VpStrHitOnAir), 600), "the newest is on the air");
    sim_set_carrier(0, 381012500U, -70, true, false);
    CHECK(wait_gone(T(VpStrHitOnAir), 4000) && frame_has("1/3"), "and then it has ended, with its duration, on the same page");
    // the settings: the page is not there when the radar comes back
    open_settings(); close_settings();
    CHECK(wait_mode(ModeMonitorUl, 800), "the radar after the settings");
    app_quit("hits_list");
}

// ---- the list of the keys: a page for the short presses, one for the long ones ----
static bool keys_open(void) { sim_hold(KHoldKeys, 0); return sim_wait_frame_text(T(VpStrKeysShort), 600); }
static bool keys_closed(int ms) { return wait_mode(ModeHybrid, ms) && !frame_has(T(VpStrKeysShort)) && !frame_has(T(VpStrKeysLong)); }

static void s_keys_page(void) {
    world_first_start();
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(sim_wait_frame_text(T(VpStrKeysShort), 1500) && !frame_has("CALIBRATING"), "the very first start shows what the keys do");
    dump_frame("keys_short");
    // it comes only once, so it stays for as long as the owner reads: over the calibration, and over an alert (which sounds all the same)
    sim_set_carrier(0, 381012500U, -70, true, true);
    CHECK(wait_notifs(TETRA_FULL, 1, 9000), "the alert");
    sleep_ms(1500); CHECK(frame_has(T(VpStrKeysShort)), "it is still there");
    sim_set_carrier(0, 381012500U, -70, true, false);
    sim_tap(KOk); CHECK(sim_wait_frame_text(T(VpStrKeysLong), 600), "OK: the long presses");
    dump_frame("keys_long");
    sim_tap(KOk); CHECK(keys_closed(5000) && !frame_has("MUTE"), "OK: the radar, nothing is muted");
    wait_past_transmission();
    CHECK(keys_open(), "UP held: the list again");
    ok_taps(3, 60); CHECK(sim_wait_frame_text("MUTE", 600) && !frame_has("STEALTH"), "two quick OK go through the list, the third is the first one on the radar: mute, not Stealth");
    sleep_ms((int)OK_TRIPLE_WINDOW_MS + 200); sim_tap(KOk); CHECK(sim_wait_frame_text("LIVE", 600), "the sound is back");
    CHECK(keys_open(), "UP held: the list again");
    sim_hold(KHoldKeys, 3); CHECK(keys_closed(600), "UP held: and gone");
    static const int keys[] = {KUp, KDown, KLeft, KRight, KBack, KOk};
    for(size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        CHECK(keys_open(), "the list again");
        sim_tap(keys[i]); CHECK(sim_wait_frame_text(T(VpStrKeysLong), 600), "key %zu: the long presses", i);
        sim_tap(keys[i]); CHECK(keys_closed(600) && !frame_has("CALIBRATING") && !frame_has(T(VpStrHits)) && !frame_has("MUTE"), "key %zu closes the list and does nothing else", i);
    }
    // held keys act: the list is closed, the change is on the radar
    CHECK(keys_open(), "the list again");
    hold_level(KHoldMore, 1); CHECK(sim_wait_frame_text("Sens 15", 600) && keys_closed(600), "RIGHT held: more sensitive, on the radar");
    // over a calibration, and under an alert
    sim_tap(KBack); CHECK(sim_wait_frame_text("CALIBRATING", 800), "a full calibration");
    CHECK(keys_open(), "the list is there while it runs");
    sim_tap(KBack); sim_tap(KBack); CHECK(sim_wait_frame_text("CALIBRATING", 600), "Back twice closes the list, the calibration goes on");
    CHECK(wait_gone("CALIBRATING", 20000) && keys_closed(1500), "its end");
    CHECK(keys_open(), "the list again");
    sim_set_carrier(0, 381012500U, -72, true, true);
    CHECK(wait_notifs(TETRA_FULL, 2, 4000) && sim_wait_frame_text("TETRA 381.01250", 600), "whoever opened it knows the way: an alert closes it");
    sim_set_carrier(0, 381012500U, -72, true, false);
    app_quit("keys_page");
    // the next start is the radar
    CHECK(wait_file_contains(PREFS_REL, "\nkeys_page=off\n", 500), "settings.cfg knows that it was shown");
    app_start();
    CHECK(keys_closed(9000), "the second start does not show it again");
    app_quit("keys_page (second start)");
    // an update: the settings.cfg of 2.4 has no such line. It is shown once, and every other setting stays
    write_named(PREFS_REL, "VPS1\nlanguage=ro\nmode=pmr\nsensitivity=16\nsiren=high\n");
    g_lang = VpLanguageRo;
    app_start();
    close_first_page();
    CHECK(wait_mode(ModePmr, 9000), "the mode it was left in");
    CHECK(wait_file_keys(PREFS_REL, "language=ro\nmode=pmr\nsensitivity=16\nsiren=high\nkeys_page=off\n", 3000), "the settings of 2.4 are kept");
    app_quit("keys_page (update)");
    app_start();
    CHECK(wait_mode(ModePmr, 9000) && !frame_has(T(VpStrKeysShort)), "once");
    app_quit("keys_page (after the update)");
}

// Both pages in every language: no text leaves the screen or lies over another (the monitor of the frames checks every one).
static void s_pages_every_language(void) {
    for(uint32_t p = 0; p < (uint32_t)VpLanguageCount; p++) {
        const VpLanguage language = vp_language_at(p);
        char what[48]; snprintf(what, sizeof what, "pages (%s)", vp_language_token(language));
        reset_world("pages_every_language");
        world_language(language);
        write_cfg("VPL3\n381012500\n");
        app_start();
        CHECK(wait_any_mode(9000), "%s: start", what);
        char name[32];
        sim_hold(KHoldKeys, 0); CHECK(sim_wait_frame_text(T(VpStrKeysShort), 800), "%s: the short presses", what);
        snprintf(name, sizeof name, "keys_short_%s", vp_language_token(language)); dump_frame(name);
        sim_tap(KBack); CHECK(sim_wait_frame_text(T(VpStrKeysLong), 800), "%s: the long presses", what);
        snprintf(name, sizeof name, "keys_long_%s", vp_language_token(language)); dump_frame(name);
        sim_tap(KBack); CHECK(wait_any_mode(800), "%s: closed", what);
        sim_transmit(0, 381012500U, -70, true, 1200.0);
        CHECK(wait_notifs(TETRA_FULL, 1, 4000), "%s: a handset", what);
        sleep_ms((int)ALERT_BANNER_MS + 1200);
        sim_tap(KOlder); CHECK(sim_wait_frame_text(T(VpStrHits), 800), "%s: the detection", what);
        snprintf(name, sizeof name, "hit_%s", vp_language_token(language)); dump_frame(name);
        app_quit(what); // app_finish: no frame violated the screen
    }
}
