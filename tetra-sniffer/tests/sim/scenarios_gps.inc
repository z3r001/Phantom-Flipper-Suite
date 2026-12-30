// Scenarios: the GPS module on the USART of the GPIO header (workers/vp_gps.c, core/vp_nmea.c). Included by scenarios.c after
// the scenarios of the settings (it uses their helpers). The simulated module is the scenario: every byte it "sends" is one
// receive interrupt of the simulated USART (sim_serial_feed).

// One sentence with its checksum and CR LF, sent on the wire.
static void gps_send(const char* body) {
    uint8_t sum = 0;
    for(const char* p = body; *p; p++) sum ^= (uint8_t)*p;
    char line[160];
    snprintf(line, sizeof line, "$%s*%02X\r\n", body, sum);
    int sent = 0;
    for(int tries = 0; tries < 400 && sent == 0; tries++) { // the receive interrupt is bound a moment after the USART is acquired
        sent = sim_serial_feed(line, strlen(line));
        if(sent == 0) usleep(5000);
    }
    CHECK(sent == (int)strlen(line), "the module's bytes must reach a receiving USART");
}
static bool gps_status_is(const SimSettingsModel* m, int status, int unused) { (void)unused; return (int)m->values.gps_status == status; }
static bool wait_gps_status(VpGpsStatus status, int ms) { return settings_wait(gps_status_is, (int)status, 0, ms); }
static bool wait_serial_acquired(int count, int ms) {
    const uint32_t t = sim_now_ms();
    do { if(sim_serial_acquires >= count && sim_serial_baud == GPS_BAUD) return true; usleep(5000); } while(sim_now_ms() - t < (uint32_t)ms);
    return false;
}
static bool frame_has_exact(const SimFrame* f, const char* text) {
    for(int i = 0; i < f->nstr; i++) if(!strcmp(f->text[i], text)) return true;
    return false;
}
// The note under the GPS row as drawn: the strings at x SIM_NOTE_X that are no row label, joined by spaces.
static int gps_note_drawn(const SimFrame* f, char* joined, size_t cap) {
    joined[0] = 0;
    int lines = 0;
    for(int i = 0; i < f->nstr; i++) {
        if(f->x[i] != SIM_NOTE_X) continue;
        bool label = false;
        for(int item = 0; item < (int)SettingsItemCount && !label; item++) label = !strcmp(f->text[i], vp_settings_label((SettingsItem)item, g_lang));
        if(label) continue;
        if(joined[0]) strncat(joined, " ", cap - strlen(joined) - 1U);
        strncat(joined, f->text[i], cap - strlen(joined) - 1U);
        lines++;
    }
    return lines;
}
static void gps_wait_released(int ms) {
    const uint32_t t = sim_now_ms();
    while(!sim_serial_is_free() && sim_now_ms() - t < (uint32_t)ms) usleep(10000);
}

static void s_gps(void) {
    sim_ext_configure(true, 0); // the dev board answers at the start: the GPS row is usable
    set_rtc(2026, 11, 24, 20, 15, 0);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000) && wait_log("Radio: external CC1101", 3000), "start on the dev board (the GPS off)");
    CHECK(sim_serial_acquires == 0 && sim_expansion_disabled == 0, "off by default: no USART, the expansion service untouched");
    open_settings();
    const int row = item_row(SettingsItemGps);
    CHECK(row >= 0 && row == item_row(SettingsItemCsvLog) + 1 && !strcmp(sim_list_label(row), "GPS") && !strcmp(item_text(SettingsItemGps), "Off"),
          "the GPS row follows CSV Log, Off (row %d)", row);
    sim_list_select(row + 1); sim_tap(KUp); // arriving from below shows the row with the room for its note
    sleep_ms(150);
    {   SimFrame f; char note[256] = "";
        CHECK(sim_get_frame(&f) && f.violations == 0, "the GPS row on the screen: %s", f.violation_text);
        CHECK(gps_note_drawn(&f, note, sizeof note) == 0, "with the dev board the row has no note: '%s'", note);
        dump_frame("gps_off"); }
    // on: the USART at 9600 bps, the expansion service disabled; nothing heard yet: "--"
    item_set(SettingsItemGps, 1);
    CHECK(wait_file_contains(PREFS_REL, "\ngps=on\n", 3000), "the switch is kept in settings.cfg");
    CHECK(wait_serial_acquired(1, 2000) && sim_expansion_disabled == 1, "on: the USART at %u bps, the expansion service disabled (%d)", sim_serial_baud, sim_expansion_disabled);
    CHECK(wait_gps_status(VpGpsSilent, 1000) && !strcmp(item_text(SettingsItemGps), "On"), "nothing heard on the wire yet");
    {   SimFrame f; sleep_ms(150); CHECK(sim_get_frame(&f) && frame_has_exact(&f, "--") && f.violations == 0, "the readout '--' by the switch: %s", f.violation_text); }
    // Within GPS_NMEA_WAIT_MS the module must say something: a $GP sentence keeps it on from here
    // sentences without a fix: "..."; a sentence with a wrong checksum changes nothing
    gps_send("GPGSV,1,1,03,05,40,083,30,12,20,250,25,25,61,300,33");
    gps_send("GPGGA,201500.00,,,,,0,00,99.99,,,,,,");
    CHECK(wait_gps_status(VpGpsSearching, 1500), "sentences without a fix: searching");
    {   SimFrame f; sleep_ms(150); CHECK(sim_get_frame(&f) && frame_has_exact(&f, "..."), "the readout '...'"); }
    {   const char* bad = "$GPGGA,201501.00,4426.123,N,02606.543,E,1,07,1.0,80.0,M,35.0,M,,*00\r\n";
        sim_serial_feed(bad, strlen(bad)); }
    sleep_ms(250);
    {   SimSettingsModel m; CHECK(settings_model(&m) && m.values.gps_status == VpGpsSearching, "a wrong checksum is no fix"); }
    // a fix: the satellites by the switch
    gps_send("GPRMC,201502.00,A,4426.12345,N,02606.54321,E,0.10,,241126,,,A");
    gps_send("GPGGA,201502.00,4426.12345,N,02606.54321,E,1,07,1.0,80.0,M,35.0,M,,");
    CHECK(wait_gps_status(VpGpsFixed, 1500), "a fix");
    {   SimSettingsModel m; const uint32_t t = sim_now_ms(); // RMC gives the fix, the GGA behind it the satellites: the reader takes the bytes in portions
        do { CHECK(settings_model(&m), "the settings model"); if(m.values.gps_satellites == 7U) break; sleep_ms(20); } while(sim_now_ms() - t < 600U);
        CHECK(m.values.gps_satellites == 7U, "7 satellites (%u)", (unsigned)m.values.gps_satellites); }
    {   SimFrame f; sleep_ms(150); CHECK(sim_get_frame(&f) && frame_has_exact(&f, "7") && f.violations == 0, "the readout '7' by the switch"); dump_frame("gps_fix"); }
    // at 9600 bps a byte comes every millisecond: the thread wakes for portions of them, not for each one
    {   char slow[160]; int sent = 0;
        const char* body = "GPGSV,3,1,11,03,03,111,00,04,15,270,00,06,01,010,00,13,06,292,00";
        uint8_t sum = 0; for(const char* c = body; *c; c++) sum ^= (uint8_t)*c;
        const int length = snprintf(slow, sizeof slow, "$%s*%02X\r\n", body, sum);
        const int before = __atomic_load_n(&sim_stream_reads, __ATOMIC_RELAXED);
        const uint32_t t = sim_now_ms();
        for(int line = 0; line < 6; line++) for(int i = 0; i < length; i++) { sim_serial_feed(&slow[i], 1U); sent++; usleep(1000); }
        const int woken = __atomic_load_n(&sim_stream_reads, __ATOMIC_RELAXED) - before;
        const uint32_t took = sim_now_ms() - t;
        NOTE("%d bytes in %u ms, the GPS thread woke %d times", sent, took, woken);
        CHECK(woken <= (sent / 32) + (int)(took / 100U) + 4, "the GPS thread woke %d times for %d bytes in %u ms", woken, sent, took); }
    close_settings();
    // a sentence a second, as a module sends them, while a handset raises an alert: its lines carry the position
    sim_tap(KModeNext);
    CHECK(wait_mode(ModeMonitorUl, 1500), "DOWN -> TETRA");
    char body[128];
    gps_send("GNGGA,201503.00,4426.12345,N,02606.54321,E,1,08,0.9,80.0,M,35.0,M,,"); // 8 satellites now, before the handset speaks
    sleep_ms(400);
    sim_set_carrier(0, 381012500, -70, true, true);
    for(int s = 4; s < 12; s++) {
        if(s == 9) sim_set_carrier(0, 381012500, -70, true, false);
        snprintf(body, sizeof body, "GNGGA,2015%02d.00,4426.12345,N,02606.54321,E,1,08,0.9,80.0,M,35.0,M,,", s);
        gps_send(body);
        sleep_ms(1000);
    }
    // the module goes silent: the fix ages out (GPS_FIX_MAX_AGE_MS), the row says "--" (GPS_DATA_MAX_AGE_MS)
    sleep_ms((int)GPS_FIX_MAX_AGE_MS + 600);
    open_settings();
    CHECK(wait_gps_status(VpGpsSilent, 1500), "silent: '--' again");
    // off: the USART and the expansion service given back at once
    item_set(SettingsItemGps, 0);
    gps_wait_released(2000);
    CHECK(sim_serial_is_free() && sim_serial_releases == 1 && sim_expansion_disabled == 0, "off: the USART released, the expansion service enabled");
    CHECK(wait_gps_status(VpGpsOff, 800) && wait_file_contains(PREFS_REL, "\ngps=off\n", 3000), "off, and kept");
    close_settings();
    app_quit_ms("gps", 3000U);
    char names[8][128];
    CHECK(log_names(names, 8) == 1, "one log");
    g_log_gps = true;
    const bool loaded = log_load("gps", names[0], "2026-11-24");
    g_log_gps = false;
    CHECK(loaded, "the log reads back");
    if(!loaded) return;
    const int alert = log_find(0, VpLogAlert, "381.012500");
    CHECK(alert >= 0, "the alert of the handset is in the log");
    if(alert >= 0) {
        CHECK(!strcmp(g_log[alert].f[COL_LAT], "44.4353908") && !strcmp(g_log[alert].f[COL_LON], "26.1090535") && !strcmp(g_log[alert].f[COL_SATS], "8"),
              "the alert carries the position of the fix ('%s' '%s' '%s')", g_log[alert].f[COL_LAT], g_log[alert].f[COL_LON], g_log[alert].f[COL_SATS]);
    }
    CHECK(!g_log[0].f[COL_LAT][0] && !g_log[0].f[COL_LON][0] && !g_log[0].f[COL_SATS][0], "the first line came before the GPS: no position");
    const LogRow* last = &g_log[g_log_rows - 1];
    CHECK(!strcmp(last->f[COL_EVENT], ev(VpLogSessionEnd)) && !last->f[COL_LAT][0] && !last->f[COL_SATS][0], "the last line came after the fix aged out: no position");
}

// ---- another program holds the USART: "Busy", one attempt per switch-on, nothing kept ----
static int log_occurrences(const char* needle) { return sim_log_count(needle); }
static void s_gps_busy(void) {
    world_prefs("gps=on\n");
    sim_serial_held_by_other = true;
    sim_ext_configure(true, 0);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "start");
    CHECK(wait_log("GPS: USART busy, not started", 3000), "the USART is busy: the GPS does not start");
    // A busy USART switches the GPS off at once, and settings.cfg keeps it off: no attempt at every start
    CHECK(wait_log("GPS: it could not start: switched off", 2000) && wait_file_contains(PREFS_REL, "\ngps=off\n", 3000), "Busy: switched off, and kept");
    sleep_ms(1500);
    CHECK(log_occurrences("GPS: USART busy, not started") == 1, "one attempt (%d)", log_occurrences("GPS: USART busy, not started"));
    CHECK(sim_serial_acquires == 0 && sim_expansion_disabled == 0, "nothing kept: the expansion service enabled again");
    open_settings();
    CHECK(wait_gps_status(VpGpsOff, 1000) && !strcmp(item_text(SettingsItemGps), "Off"), "the row: Off");
    sim_list_select(item_row(SettingsItemGps));
    // the USART is free now: On is a new start
    sim_serial_held_by_other = false;
    sim_tap(KOk);
    CHECK(wait_serial_acquired(1, 2000) && wait_gps_status(VpGpsSilent, 1000), "On again: a new start, nothing heard yet");
    gps_send("GPGSV,1,1,00");
    CHECK(wait_gps_status(VpGpsSearching, 1500), "the module talks");
    // the switch stays On: the GPS keeps the USART (one start, no stop) however many ticks pass
    sleep_ms(1000);
    CHECK(sim_serial_acquires == 1 && sim_serial_releases == 0 && wait_gps_status(VpGpsSearching, 300), "On: one start, kept while the switch stays on (%d starts, %d stops)", sim_serial_acquires, sim_serial_releases);
    // Off and On again, quicker than one tick of the main thread, is a new start (the moves of the switch are counted, not sampled)
    sim_tap(KOk);
    sim_tap(KOk);
    CHECK(wait_serial_acquired(2, 2000) && wait_gps_status(VpGpsSilent, 1000), "Off and On at once: a new start, nothing heard yet");
    gps_send("GPGSV,1,1,00");
    CHECK(wait_gps_status(VpGpsSearching, 1500), "the module talks again");
    // a slow Off and On: stopped, then started again
    item_set(SettingsItemGps, 0);
    gps_wait_released(2000);
    CHECK(sim_serial_is_free() && sim_serial_releases == 2 && wait_gps_status(VpGpsOff, 800), "off: the USART released");
    item_set(SettingsItemGps, 1);
    CHECK(wait_serial_acquired(3, 2000) && wait_gps_status(VpGpsSilent, 1000), "on again: started again");
    gps_send("GNGSA,A,1,,,,,,,,,,,,,,,");
    close_settings();
    app_quit("gps_busy"); // app_finish: the USART released and the expansion service enabled by the exit
}

// ---- one board, an external CC1101 and a GPS on the 5 V of the header: the rail stays on while either needs it ----
static void s_gps_shares_5v(void) {
    sim_ext_configure(true, 0);
    sim_ext.needs_5v = true;
    world_prefs("gps=on\n");
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000) && wait_log("Radio: external CC1101", 3000), "the external module answered on the 5 V");
    CHECK(wait_serial_acquired(1, 2000), "the GPS started after the radio");
    gps_send("GPGSV,1,1,00"); // the module talks within GPS_NMEA_WAIT_MS, so the GPS stays on
    CHECK(sim_otg_on && sim_otg_switch_ons == 1 && sim_otg_switch_offs == 0, "the 5 V switched on once, for both (%d)", (int)sim_otg_switch_ons);
    // the module dies: the radio fails over to the internal chip and gives back its share; the GPS still needs the rail
    sleep_ms(300);
    sim_log_clear(); // the start-up's own quick calibration is in the log: the one after the failover is waited for below
    sim_ext_kill();
    CHECK(wait_log("External CC1101 lost", (int)EXT_LOST_MS + 8000), "failover");
    CHECK(wait_log("Calibration (quick) started", 3000) && sim_wait_frame_text("CALIBRATING", 3000) && wait_gone("CALIBRATING", 12000) && wait_mode(ModeHybrid, 3000),
          "the radar after the quick calibration of the internal chip");
    CHECK(sim_otg_on && sim_otg_switch_offs == 0, "the GPS keeps the 5 V on after the failover");
    open_settings();

    item_set(SettingsItemGps, 0);
    gps_wait_released(2000);
    CHECK(!sim_otg_on && sim_otg_switch_offs == 1, "its last user, the GPS, switches the 5 V off");
    close_settings();
    sim_log_errors = 0; // the loss and the failover are the expected error lines
    app_quit_ms("gps_shares_5v", 3000U);
}

