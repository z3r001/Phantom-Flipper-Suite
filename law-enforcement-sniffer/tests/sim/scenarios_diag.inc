// Crash diagnostics and safe mode (version 0.9.1): the breadcrumb /ext/apps_data/law_enforcement_sniffer/lastrun.txt (platform/vp_diag.c) and the
// features it switches off (core/vp_safemode.h). A crash cannot be provoked on the host, so every scenario starts from the file a
// crashed run would have left (an operation still "in flight") and checks what the next run does with it. Included by scenarios.c
// after scenarios_radio.inc (it uses the radio helpers and the session log's).
#define DIAG_REL "/apps_data/law_enforcement_sniffer/lastrun.txt"

// The breadcrumb without its newline; false when the file does not exist.
static bool diag_line(char* out, size_t cap) {
    if(!read_named(DIAG_REL, out, cap)) return false;
    size_t n = strlen(out);
    while(n > 0 && (out[n - 1U] == '\n' || out[n - 1U] == '\r')) out[--n] = 0;
    return true;
}
static bool wait_diag(const char* want, int ms) {
    char line[160];
    const uint32_t t = sim_now_ms();
    while(sim_now_ms() - t < (uint32_t)ms) {
        if(diag_line(line, sizeof line) && !strcmp(line, want)) return true;
        usleep(4000);
    }
    return false;
}
static void diag_expect(const char* what, const char* want) {
    char line[160] = "(no file)";
    (void)diag_line(line, sizeof line);
    CHECK(!strcmp(line, want), "%s: the breadcrumb is '%s', expected '%s'", what, line, want);
}
static void diag_remove(void) { char p[400]; sdpath(p, sizeof p, DIAG_REL); remove(p); }

// ---- a clean run leaves a clean breadcrumb; nothing is switched off ----
static void s_diag_clean_run(void) {
    sim_ext_configure(true, 0);
    radio_start();
    CHECK(wait_diag("VP1 a=00 q=00 l=00 c=0", 3000), "a clean start must leave no operation in flight");
    CHECK(!sim_log_contains("Safe mode") && !sim_log_contains("did not finish"), "a clean start must not talk about a crash");
    CHECK(sim_ext_accesses() > 0, "the probe runs in a clean start (module accesses %d)", sim_ext_accesses());
    CHECK(sim_log_has_line("BA") && sim_log_has_line("BS") && sim_log_has_line("R01"), "the staged log lines must appear (2.0: short codes)");
    CHECK(sim_log_contains("\nS10 ") && sim_log_contains("\nS01 "), "the stack watermarks must be logged");
    app_quit("diag_clean_run");
    diag_expect("diag_clean_run (after exit)", "VP1 a=00 q=00 l=00 c=0");
    CHECK(sim_log_has_line("B101"), "the last stage of the exit must be logged");
}

// ---- the previous run died in the probe of the external CC1101: the probe stays off, the internal chip is used ----
static void s_diag_crash_radio_probe(void) {
    sim_ext_configure(true, 0);
    set_rtc(2026, 11, 5, 14, 7, 9);
    write_named(DIAG_REL, "VP1 a=02 q=00 l=00 c=0\n");
    radio_start();
    CHECK(sim_log_contains("The previous run did not finish (in flight: radio probe); crash #1"), "the crash must be logged");
    CHECK(sim_log_contains("Safe mode, switched off: radio probe"), "the switched-off feature must be logged");
    CHECK(sim_log_contains("RADIO: ext probe skipped (safe mode after a crash)") && sim_log_contains("Radio: internal CC1101"), "the probe must be skipped, the internal chip used");
    CHECK(sim_ext_accesses() == 0, "the module on the header must not be touched in safe mode (%d accesses)", sim_ext_accesses());
    CHECK(wait_diag("VP1 a=00 q=02 l=02 c=1", 3000), "the crash must be recorded");
    CHECK(internal_rssi_reads() > 50 && sim_ext_stats.rssi_reads == 0, "the internal chip measures (%d reads, module %d)", internal_rssi_reads(), sim_ext_stats.rssi_reads);
    radio_check_antenna_row(VpRadioInternal);
    app_quit("diag_crash_radio_probe (first run)");
    radio_pins_released("diag_crash_radio_probe (first run)");
    diag_expect("diag_crash_radio_probe (after the first run)", "VP1 a=00 q=02 l=02 c=1");

    // The next run is clean, yet the probe stays off: the quarantine lasts until the file is deleted.
    sim_log_clear();
    radio_start();
    CHECK(!sim_log_contains("did not finish") && sim_log_contains("Safe mode from an earlier crash, switched off: radio probe"), "a quarantine from an earlier crash must be logged");
    CHECK(sim_ext_accesses() == 0 && sim_log_contains("Radio: internal CC1101"), "the probe stays off in the next run (%d accesses)", sim_ext_accesses());
    CHECK(wait_diag("VP1 a=00 q=02 l=02 c=1", 3000), "the counters must not change in a clean run");
    app_quit("diag_crash_radio_probe (second run)");
    diag_expect("diag_crash_radio_probe (after the second run)", "VP1 a=00 q=02 l=02 c=1");

    // Deleting the file re-enables it.
    diag_remove();
    sim_log_clear();
    radio_start();
    CHECK(sim_log_contains("Radio: external CC1101") && sim_ext_accesses() > 0, "after deleting lastrun.txt the module is probed again");
    CHECK(wait_diag("VP1 a=00 q=00 l=00 c=0", 3000), "a fresh breadcrumb after the deletion");
    app_quit("diag_crash_radio_probe (third run)");
    radio_pins_released("diag_crash_radio_probe (third run)");
}

// ---- 2.0: a lastrun.txt of an earlier version names the accelerometer probe (bit 2, removed): the bit is dropped, nothing else ----
static void s_diag_retired_motion_bit(void) {
    write_named(DIAG_REL, "VP1 a=04 q=0C l=04 c=1\n"); // in flight: the motion probe; switched off: the motion probe and the siren
    radio_start();
    CHECK(!sim_log_contains("did not finish"), "a run that died in the removed probe is no crash of this version");
    CHECK(sim_log_contains("Safe mode from an earlier crash, switched off: siren"), "the siren stays switched off, as the file says");
    CHECK(wait_diag("VP1 a=00 q=08 l=00 c=1", 3000), "the retired bit is gone from the breadcrumb, the rest is kept");
    CHECK(wait_any_mode(45000), "the radar works");
    app_quit("diag_retired_motion_bit");
    diag_expect("diag_retired_motion_bit (after exit)", "VP1 a=00 q=08 l=00 c=1");
}

// ---- the previous run died while the speaker was driven: the sound stays off, the lights and the vibration do not ----
static void s_diag_crash_siren(void) {
    write_named(DIAG_REL, "VP1 a=08 q=00 l=00 c=0\n");
    radio_start();
    CHECK(sim_log_contains("The previous run did not finish (in flight: siren); crash #1"), "the crash must be logged");
    sim_set_carrier(0, 381012500, -60, true, true);
    CHECK(sim_wait_frame_text("TETRA 381.01250", 3000), "the alert must still be raised and shown");
    sleep_ms(1200);
    CHECK(sim_log_contains("SOUND: the siren sound is off (safe mode after a crash)"), "the sound must say why it is silent");
    open_settings(); sleep_ms(200); close_settings(); sleep_ms(200);
    CHECK(sim_log_count("SOUND: the siren sound is off (safe mode after a crash)") == 1, "one line per silent alert, none for the beeps of the settings");
    CHECK(spk_raw_events() == 0 && !sim_speaker_held && !sim_speaker_running, "the speaker must never be taken in safe mode, not even for a beep (%d events)", spk_raw_events());
    CHECK(sim_count_notifications(TETRA_FULL) + sim_count_notifications(SIREN_LIGHTS) >= 1, "the lights / vibration of the alert must still run");
    CHECK(wait_diag("VP1 a=00 q=08 l=08 c=1", 3000), "the crash must be recorded, nothing in flight");
    sim_set_carrier(0, 381012500, -60, true, false);
    app_quit("diag_crash_siren");
}

// ---- a crash in the start or in the exit is recorded but there is nothing to switch off ----
static void s_diag_crash_boot_exit(void) {
    sim_ext_configure(true, 0);
    write_named(DIAG_REL, "VP1 a=01 q=00 l=00 c=0\n");
    radio_start();
    CHECK(sim_log_contains("The previous run did not finish (in flight: start); crash #1"), "the crash in the start must be logged");
    CHECK(!sim_log_contains("Safe mode") && sim_log_contains("Radio: external CC1101"), "no feature is switched off after a crash in the start");
    CHECK(wait_diag("VP1 a=00 q=00 l=01 c=1", 3000), "recorded, not quarantined");
    app_quit("diag_crash_boot_exit (start)");
    sim_log_clear();
    write_named(DIAG_REL, "VP1 a=20 q=00 l=01 c=1\n");
    radio_start();
    CHECK(sim_log_contains("The previous run did not finish (in flight: exit); crash #2") && !sim_log_contains("Safe mode"), "the crash in the exit must be logged");
    CHECK(wait_diag("VP1 a=00 q=00 l=20 c=2", 3000), "the second crash is counted");
    app_quit("diag_crash_boot_exit (exit)");
    // Two operations were in flight at once (a write of the session log and the siren): both are recorded, both are switched off.
    sim_log_clear();
    write_named(DIAG_REL, "VP1 a=18 q=02 l=20 c=2\n");
    radio_start();
    CHECK(sim_log_contains("in flight: siren, session log") && sim_log_contains("Safe mode, switched off: radio probe, siren, session log"), "all quarantinable operations join the quarantine");
    CHECK(wait_diag("VP1 a=00 q=1A l=18 c=3", 3000), "the quarantine is the union of the old and the new set");
    CHECK(sim_log_contains("RADIO: ext probe skipped (safe mode after a crash)"), "the probe is off");
    app_quit("diag_crash_boot_exit (two operations)");
}

// ---- a file that is not a breadcrumb of this version is ignored (never guessed): no quarantine, a fresh file ----
static void s_diag_garbage(void) {
    sim_ext_configure(true, 0);
    const char* const bad[] = {
        "garbage\n",
        "VP2 a=02 q=02 l=02 c=5\n",    // another version
        "VP1 a=02 q=00 l=00 c=0",      // no newline (a cut write)
        "VP1 a=82 q=00 l=00 c=0\n",    // an operation bit that does not exist
        "VP1 a=02 q=00 l=00 c=100\n",  // a counter above the maximum
        "VP1 a=02 q=00 l=00 c=0\nVP1 a=02 q=00 l=00 c=0\n", // two lines
        "",                            // empty
    };
    for(size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        sim_log_clear();
        write_named(DIAG_REL, bad[i]);
        radio_start();
        CHECK(sim_log_contains("Radio: external CC1101") && !sim_log_contains("did not finish") && !sim_log_contains("Safe mode"), "case %zu: an invalid breadcrumb must be ignored", i);
        CHECK(wait_diag("VP1 a=00 q=00 l=00 c=0", 3000), "case %zu: a valid breadcrumb replaces it", i);
        app_quit("diag_garbage");
    }
    // A file much longer than a breadcrumb (it starts like a valid one) is ignored too: the reader takes one byte more than a valid file.
    char big[4096]; memset(big, 'x', sizeof big - 1U); big[sizeof big - 1U] = 0;
    memcpy(big, "VP1 a=02 q=00 l=00 c=0\n", 23);
    sim_log_clear();
    write_named(DIAG_REL, big);
    radio_start();
    CHECK(!sim_log_contains("did not finish") && sim_log_contains("Radio: external CC1101"), "an oversized file must be ignored");
    app_quit("diag_garbage (oversized)");
}

// ---- the crash counter stops at 99 ----
static void s_diag_saturation(void) {
    write_named(DIAG_REL, "VP1 a=02 q=02 l=02 c=99\n");
    radio_start();
    CHECK(wait_diag("VP1 a=00 q=02 l=02 c=99", 3000), "the counter must saturate at 99");
    app_quit("diag_saturation");
}

// ---- the breadcrumb is live: the siren is in flight while the speaker sounds, and over afterwards ----
static void s_diag_live_siren(void) {
    radio_start();
    CHECK(wait_diag("VP1 a=00 q=00 l=00 c=0", 2000), "nothing in flight at rest");
    sim_set_carrier(0, 381012500, -60, true, true);
    CHECK(wait_spk(3, 1, 3000), "the siren must take the speaker");
    CHECK(wait_diag("VP1 a=08 q=00 l=00 c=0", 500), "the siren must be recorded while the speaker sounds");
    CHECK(wait_spk(4, 1, 4000), "the siren sound must end");
    CHECK(wait_diag("VP1 a=00 q=00 l=00 c=0", 1500), "the siren must be left when the sound is over");
    sim_set_carrier(0, 381012500, -60, true, false);
    app_quit("diag_live_siren");
}

// ---- the build switch (-DVP_ENABLE_EXTERNAL_CC1101_PROBE=0): the probe is never run, in any state ----
#if VP_ENABLE_EXTERNAL_CC1101_PROBE == 0
static void s_probes_off(void) {
    sim_ext_configure(true, 0); // a module IS on the header; the build must not look for it
    radio_start();
    CHECK(sim_log_contains("RADIO: ext probe skipped (switched off at build time)") && sim_log_contains("Radio: internal CC1101"), "the radio probe must be off in this build");
    CHECK(sim_ext_accesses() == 0, "no pin of the header may be touched (module accesses %d)", sim_ext_accesses());
    CHECK(internal_rssi_reads() > 50 && sim_ext_stats.rssi_reads == 0, "the internal chip measures");
    radio_check_antenna_row(VpRadioInternal);
    CHECK(wait_diag("VP1 a=00 q=00 l=00 c=0", 3000), "no operation is ever entered for a probe that does not run");
    app_quit("probes_off");
    radio_pins_released("probes_off");
    diag_expect("probes_off (after exit)", "VP1 a=00 q=00 l=00 c=0");
}
#endif

// ---- the run trace (version 0.9.2): /ext/apps_data/law_enforcement_sniffer/trace.txt exists only while a run is in progress ----
// A clean end renames it to last_trace.txt. A trace.txt that is still there at the next start belongs to a run that died: it is
// kept as crash_trace.txt. A crash cannot be provoked on the host, so the "crash" scenarios copy the trace of a running app (what a
// crash at that moment would have left on the card) and put it back after the app has ended.
#define TRACE_REL "/apps_data/law_enforcement_sniffer/trace.txt"
#define LAST_TRACE_REL "/apps_data/law_enforcement_sniffer/last_trace.txt"
#define CRASH_TRACE_REL "/apps_data/law_enforcement_sniffer/crash_trace.txt"
static char trace_a[65536], trace_b[65536], trace_snap[65536];

static size_t trace_lines(const char* text) {
    size_t n = 0U;
    for(const char* c = text; *c != '\0'; c++) n += (*c == '\n') ? 1U : 0U;
    return n;
}
// Cuts the text after its last newline: a snapshot taken while the app runs holds whole lines only.
static void trace_whole_lines(char* text) {
    char* last = strrchr(text, '\n');
    if(last != NULL) last[1] = '\0';
}
// The start of line `n` (0 = the first); NULL when the text has fewer lines.
static const char* trace_nth_line(const char* text, size_t n) {
    const char* line = text;
    for(size_t i = 0; i < n; i++) {
        line = strchr(line, '\n');
        if(line == NULL) return NULL;
        line++;
    }
    return (*line != '\0') ? line : NULL;
}
// True when the line that starts at `line` is "[<tick> ms, heap <free> B] " followed by exactly `text` and the newline.
static bool trace_line_is(const char* line, const char* text) {
    if(line == NULL) return false;
    const char* body = strstr(line, "B] ");
    const char* eol = strchr(line, '\n');
    if(body == NULL || eol == NULL || body > eol) return false;
    body += 3;
    return (size_t)(eol - body) == strlen(text) && strncmp(body, text, strlen(text)) == 0;
}
// True when every needle occurs, each after the end of the previous one.
static bool trace_in_order(const char* text, const char* const* needles, size_t count, const char** missing) {
    const char* at = text;
    for(size_t i = 0; i < count; i++) {
        const char* hit = strstr(at, needles[i]);
        if(hit == NULL) { *missing = needles[i]; return false; }
        at = hit + strlen(needles[i]);
    }
    return true;
}
// Every line is "[<tick> ms, heap <free> B] <text>" and ends with a newline.
static bool trace_format_ok(const char* text, const char** bad) {
    const char* line = text;
    while(*line != '\0') {
        const char* end = strchr(line, '\n');
        if(end == NULL) { *bad = line; return false; }
        if(line[0] != '[' || memmem(line, (size_t)(end - line), " ms, heap 100000 B] ", 20U) == NULL) { *bad = line; return false; }
        line = end + 1;
    }
    return true;
}

static void s_trace_clean_run(void) {
    world_prefs("debug_trace=on\n"); // 2.0: off by default
    sim_ext_configure(true, 0);
    radio_start();
    CHECK(wait_log("Radio: external CC1101", 3000), "the radio worker decides");
    CHECK(file_exists(TRACE_REL), "trace.txt exists while the run is in progress");
    CHECK(!file_exists(CRASH_TRACE_REL) && !file_exists(LAST_TRACE_REL), "a first clean start has no crash trace and no last trace");
    CHECK(!sim_log_contains("left a trace"), "a first start must not talk about an earlier trace");
    CHECK(read_named(TRACE_REL, trace_a, sizeof trace_a), "trace.txt can be read");
    trace_whole_lines(trace_a);
    {
        static const char* const order[] = {
            "] " APP_NAME_ASCII " " APP_VERSION_FULL "\n", "] B00\n", "] BA\n", "] BD\n", "] BG\n", "] BS\n", "] BV\n", "] B99\n", "] R00\n", "] RP1\n", "] RP3\n",
            "] RP4\n", "] RP5\n", "] RP6\n", "] RP7\n", "] RP8\n", "] R01\n"};
        const char* missing = "";
        CHECK(trace_in_order(trace_a, order, sizeof order / sizeof order[0], &missing), "the stages must be in the trace in order (missing or out of order: '%s')", missing);
    }
    {
        const char* bad = "";
        CHECK(trace_format_ok(trace_a, &bad), "every trace line must have the form [<tick> ms, heap <free> B] <text> (first bad line: '%.60s')", bad);
    }
    CHECK(strstr(trace_a, "] OP+ radio probe\n") != NULL && strstr(trace_a, "] OP- radio probe\n") != NULL, "the operations of the breadcrumb are in the trace");
    CHECK(strstr(trace_a, "] S10 ") != NULL && strstr(trace_a, "] S01 ") != NULL, "the stack watermarks are in the trace");
    CHECK(strstr(trace_a, "PREV CRASH") == NULL && strstr(trace_a, "motion") == NULL, "a clean start does not claim that an earlier run died; no motion probe (2.0)");

    app_quit("trace_clean_run");
    CHECK(!file_exists(TRACE_REL), "a clean end removes trace.txt (it must not look like a crash at the next start)");
    CHECK(!file_exists(CRASH_TRACE_REL), "a clean run creates no crash_trace.txt");
    CHECK(read_named(LAST_TRACE_REL, trace_b, sizeof trace_b), "a clean end leaves last_trace.txt");
    const size_t lines = trace_lines(trace_b);
    const char* last = strrchr(trace_b, '\n');
    CHECK(last != NULL && lines > 20U, "last_trace.txt holds the whole run (%zu lines)", lines);
    CHECK(trace_line_is(trace_nth_line(trace_b, lines - 1U), "END") && last[1] == '\0', "the last line says that the run ended cleanly");
    CHECK(strncmp(trace_b, trace_a, strlen(trace_a)) == 0, "the snapshot taken while the run was in progress is the beginning of last_trace.txt");
    CHECK(sim_trace_writes == (int)lines, "every line is written once (%d writes, %zu lines)", sim_trace_writes, lines);
    CHECK(sim_trace_syncs == sim_trace_writes && sim_trace_max_unsynced == 1, "every line is flushed before the next one is written (%d syncs, at most %d lines unflushed)", sim_trace_syncs, sim_trace_max_unsynced);
    diag_expect("trace_clean_run (after exit)", "VP1 a=00 q=00 l=00 c=0");
}

// No module on the header: the probe finds nothing (the stages P1 to P4 run, once for each wiring), the internal chip is loaded (P9).
static void s_trace_internal_chip(void) {
    world_prefs("debug_trace=on\n");
    sim_ext_configure(false, 0);
    radio_start();
    CHECK(read_named(TRACE_REL, trace_a, sizeof trace_a), "trace.txt can be read");
    trace_whole_lines(trace_a);
    static const char* const order[] = {"] B00\n", "] R00\n", "] RP1\n", "] RP3\n", "] RP4\n",
                                        "] RP1\n", "] RP2\n", "] RP3\n", "] RP4\n",
                                        "] RP9\n", "] R01\n"};
    const char* missing = "";
    CHECK(trace_in_order(trace_a, order, sizeof order / sizeof order[0], &missing), "the probe of both wirings and then the internal chip must be in the trace (missing or out of order: '%s')", missing);
    CHECK(strstr(trace_a, "] RP5\n") == NULL && strstr(trace_a, "] RP7\n") == NULL, "without a module the bring-up stages do not run");
    app_quit("trace_internal_chip");
    radio_pins_released("trace_internal_chip");
    CHECK(read_named(LAST_TRACE_REL, trace_b, sizeof trace_b) && trace_line_is(trace_nth_line(trace_b, trace_lines(trace_b) - 1U), "END"), "the run ends cleanly");
}

static void s_trace_crash_run(void) {
    // A run is cut: its trace stays on the card as trace.txt (what a crash at this moment leaves).
    world_prefs("debug_trace=on\n");
    sim_ext_configure(true, 0);
    radio_start();
    CHECK(read_named(TRACE_REL, trace_snap, sizeof trace_snap), "the trace of the running app can be read");
    trace_whole_lines(trace_snap);
    app_quit("trace_crash_run (the run that is cut)");
    CHECK(!file_exists(TRACE_REL), "the run ended: no trace.txt");
    write_named(TRACE_REL, trace_snap);
    write_named(DIAG_REL, "VP1 a=01 q=00 l=00 c=0\n");
    CHECK(file_exists(TRACE_REL) && !file_exists(CRASH_TRACE_REL), "the card as the crash left it");

    // The next start keeps it as crash_trace.txt and opens a new trace.
    sim_log_clear();
    radio_start();
    CHECK(sim_log_contains("The previous run left a trace: kept as"), "the kept trace must be logged");
    CHECK(read_named(CRASH_TRACE_REL, trace_b, sizeof trace_b) && !strcmp(trace_b, trace_snap), "crash_trace.txt holds exactly the trace of the cut run");
    CHECK(read_named(TRACE_REL, trace_a, sizeof trace_a) && strcmp(trace_a, trace_snap) != 0, "a new trace.txt belongs to this run");
    CHECK(trace_line_is(trace_nth_line(trace_a, 1U), "PREV CRASH"), "the second line of the new trace points at crash_trace.txt");
    CHECK(wait_diag("VP1 a=00 q=00 l=01 c=1", 3000), "the breadcrumb of the crash is recorded as before");
    app_quit("trace_crash_run (the run after the crash)");
    CHECK(!file_exists(TRACE_REL) && file_exists(LAST_TRACE_REL), "the run after the crash ends cleanly: last_trace.txt, no trace.txt");
    CHECK(read_named(CRASH_TRACE_REL, trace_b, sizeof trace_b) && !strcmp(trace_b, trace_snap), "a clean run keeps crash_trace.txt: the evidence stays until a new crash replaces it");

    // A third, clean run: nothing is said about a crash, crash_trace.txt is still there.
    sim_log_clear();
    radio_start();
    CHECK(!sim_log_contains("left a trace") && read_named(TRACE_REL, trace_a, sizeof trace_a) && strstr(trace_a, "PREV CRASH") == NULL, "a clean start after a clean run does not talk about a crash");
    app_quit("trace_crash_run (a third run)");
    CHECK(read_named(CRASH_TRACE_REL, trace_b, sizeof trace_b) && !strcmp(trace_b, trace_snap), "crash_trace.txt is still the first crash");

    // A second crash (no breadcrumb needed: the trace is independent of it) replaces the first one.
    write_named(TRACE_REL, "[1 ms, heap 2 B] second crash\n");
    sim_log_clear();
    radio_start();
    CHECK(read_named(CRASH_TRACE_REL, trace_b, sizeof trace_b) && !strcmp(trace_b, "[1 ms, heap 2 B] second crash\n"), "a newer crash replaces crash_trace.txt");
    app_quit("trace_crash_run (after the second crash)");
}

// ---- the trace must never be the reason for a failure: a refused write or sync only switches it off ----
static void trace_unwritable_case(const char* what, bool fail_write) {
    world_prefs("debug_trace=on\n");
    sim_ext_configure(true, 0);
    sim_fail_trace_write = fail_write ? 1 : 0;
    sim_fail_trace_sync = fail_write ? 0 : 1;
    sim_log_clear();
    radio_start();
    CHECK(sim_log_contains("Trace: a write failed, the trace is off for the rest of this run"), "%s: the failure must be logged", what);
    CHECK(!file_exists(TRACE_REL), "%s: a failed trace must not leave a trace.txt that would look like a crash", what);
    CHECK(sim_ext_accesses() > 0 && sim_log_contains("Radio: external CC1101"), "%s: the app runs normally (module accesses %d)", what, sim_ext_accesses());
    CHECK(wait_diag("VP1 a=00 q=00 l=00 c=0", 3000), "%s: the breadcrumb works without the trace", what);
    app_quit(what);
    CHECK(!file_exists(TRACE_REL) && !file_exists(LAST_TRACE_REL) && !file_exists(CRASH_TRACE_REL), "%s: no trace file of any kind", what);
    radio_pins_released(what);

    // The card is fine again: the next run traces, and does not mistake the failed run for a crash.
    sim_fail_trace_write = sim_fail_trace_sync = 0;
    sim_log_clear();
    radio_start();
    CHECK(!sim_log_contains("left a trace") && !file_exists(CRASH_TRACE_REL) && file_exists(TRACE_REL), "%s: the next run traces again, without a crash", what);
    app_quit(what);
    CHECK(file_exists(LAST_TRACE_REL) && !file_exists(TRACE_REL), "%s: the next run ends with last_trace.txt", what);
}
static void s_trace_unwritable(void) {
    trace_unwritable_case("trace_unwritable (write refused)", true);
    reset_world("trace_unwritable_sync");
    trace_unwritable_case("trace_unwritable (sync refused)", false);
}

// ---- the rename fails (a card that refuses it): the run goes on, and nothing claims a crash that did not happen ----
static void s_trace_rename_fails(void) {
    // A clean run whose end cannot rename the trace: the file is removed instead.
    world_prefs("debug_trace=on\nmode=tetra\n"); // 2.1: already in TETRA: a mode change would be a settings.cfg write, and every rename fails here
    sim_ext_configure(true, 0);
    sim_fail_rename = 1;
    radio_start();
    CHECK(file_exists(TRACE_REL), "the trace is written while the run is in progress");
    app_quit("trace_rename_fails (clean run)");
    CHECK(!file_exists(TRACE_REL) && !file_exists(LAST_TRACE_REL), "a clean end whose rename fails removes trace.txt: it must not look like a crash");
    sim_fail_rename = 0;
    sim_log_clear();
    radio_start();
    CHECK(!sim_log_contains("left a trace") && !file_exists(CRASH_TRACE_REL), "the next start does not report a crash that did not happen");
    app_quit("trace_rename_fails (next run)");

    // A start after a crash whose old trace cannot be kept: the app says so and runs.
    write_named(TRACE_REL, "[1 ms, heap 2 B] cut\n");
    sim_fail_rename = 1;
    sim_log_clear();
    radio_start();
    CHECK(sim_log_contains("The previous run left a trace: it could not be kept"), "an old trace that cannot be kept must be logged");
    CHECK(sim_ext_accesses() > 0, "the app runs normally (module accesses %d)", sim_ext_accesses());
    app_quit("trace_rename_fails (after a crash)");
    sim_fail_rename = 0;
    CHECK(!file_exists(TRACE_REL), "the run that follows ends cleanly and leaves no trace.txt");
}

// ---- the "Debug Trace" row of the settings (0.9.3): Off stops the lines, On resumes them, the END line is always written ----
static void s_trace_debug_row(void) {
    // 2.0: the Debug Trace row starts Off (settings.cfg, off by default): no trace file at all. On: a new trace.txt from that
    // moment, kept in settings.cfg; off: closed like a clean end (last_trace.txt, its last line says why), nothing more written.
    sim_ext_configure(true, 0);
    radio_start();
    CHECK(!file_exists(TRACE_REL) && !file_exists(LAST_TRACE_REL), "the trace is off by default: no trace file");
    int row = row_of_item(SettingsItemDebug);
    CHECK(row >= 0 && sim_list_values(row) == 2 && sim_list_value(row) == 0 && !strcmp(sim_list_text(row), "Off"), "the Debug Trace row must exist and start Off (row %d, '%s')", row, sim_list_text(row));
    open_settings();
    sim_list_set(row, 1);
    CHECK(!strcmp(sim_list_text(row), "On"), "the row must show On");
    CHECK(read_named(TRACE_REL, trace_a, sizeof trace_a) && strstr(trace_a, "] " APP_NAME_ASCII " " APP_VERSION_FULL " TRACE ON\n") != NULL, "switched on: a new trace.txt from here");
    char prefs[4096];
    {   const uint32_t t = sim_now_ms(); bool saved = false;
        while(!saved && sim_now_ms() - t < 3000U) { saved = read_named(PREFS_REL, prefs, sizeof prefs) && strstr(prefs, "\ndebug_trace=on\n"); usleep(20000); }
        CHECK(saved, "switching the trace on is kept in settings.cfg"); }
    sim_list_set(row_of_item(SettingsItemSiren), 3); // the next volume, with its preview: an operation that writes two lines while the trace is on
    sleep_ms(1500);
    row = row_of_item(SettingsItemDebug);
    CHECK(read_named(TRACE_REL, trace_a, sizeof trace_a) && strstr(trace_a, "] OP+ siren\n") != NULL, "while on, the operations are traced");
    sim_list_set(row, 0);
    CHECK(!strcmp(sim_list_text(row), "Off"), "the row must show Off");
    CHECK(!file_exists(TRACE_REL) && read_named(LAST_TRACE_REL, trace_b, sizeof trace_b) &&
          trace_line_is(trace_nth_line(trace_b, trace_lines(trace_b) - 1U), "TRACE OFF"), "switched off: closed like a clean end, its last line says why");
    {   const uint32_t t = sim_now_ms(); bool saved = false;
        while(!saved && sim_now_ms() - t < 3000U) { saved = read_named(PREFS_REL, prefs, sizeof prefs) && strstr(prefs, "\ndebug_trace=off\n"); usleep(20000); }
        CHECK(saved, "switching it off is kept too"); }
    const size_t lines_off = trace_lines(trace_b);
    sim_list_set(row_of_item(SettingsItemSiren), 2); // another volume, with its preview: nothing is written while the trace is off
    sleep_ms(1500);
    row = row_of_item(SettingsItemDebug);
    CHECK(!file_exists(TRACE_REL) && read_named(LAST_TRACE_REL, trace_b, sizeof trace_b) && trace_lines(trace_b) == lines_off, "nothing is written while the trace is off");
    sim_list_set(row, 1); // on again, and left on
    close_settings();
    app_quit("trace_debug_row");
    CHECK(!file_exists(TRACE_REL) && read_named(LAST_TRACE_REL, trace_b, sizeof trace_b) && trace_line_is(trace_nth_line(trace_b, trace_lines(trace_b) - 1U), "END"),
          "on at the end: the clean end renames it");
    // the next start traces from its first line (the switch was kept)
    sim_log_clear();
    radio_start();
    CHECK(read_named(TRACE_REL, trace_a, sizeof trace_a) && trace_line_is(trace_nth_line(trace_a, 0U), APP_NAME_ASCII " " APP_VERSION_FULL),
          "kept in settings.cfg: the next start traces from its first line");
    app_quit("trace_debug_row (next start)");
}

// ---- 1.1: the settings row "Safe Mode" clears what earlier crashes left, without leaving the app ----
static void s_safe_mode_reset(void) {
    world_prefs("debug_trace=on\n"); // the trace is read below
    sim_ext_configure(true, 0);
    write_named(DIAG_REL, "VP1 a=00 q=0A l=08 c=2\n"); // the radio probe and the siren were switched off by earlier crashes
    radio_start();
    CHECK(sim_log_contains("RADIO: ext probe skipped (safe mode after a crash)") && sim_log_contains("Radio: internal CC1101"), "the probe must be off in safe mode");
    open_settings();
    const int row = row_of_item(SettingsItemSafeMode);
    CHECK(row >= 0 && sim_list_values(row) == 2 && !strcmp(sim_list_text(row), "On"), "the Safe Mode row must read 'On' ('%s')", row >= 0 ? sim_list_text(row) : "-");
    sim_list_enter(row);
    uint32_t t = sim_now_ms();
    while(strcmp(sim_list_text(row), "Off") != 0 && sim_now_ms() - t < 1500U) usleep(10000);
    CHECK(!strcmp(sim_list_text(row), "Off"), "OK on the row must clear safe mode ('%s')", sim_list_text(row));
    CHECK(wait_diag("VP1 a=00 q=00 l=00 c=0", 2000), "the breadcrumb must be rewritten at once, with nothing switched off");
    static char trace[65536];
    CHECK(read_named(TRACE_REL, trace, sizeof trace) && strstr(trace, "] SAFE 0\n") != NULL, "the trace must say who cleared safe mode");
    sim_list_enter(row); // OK on "Off" does nothing
    sleep_ms(200);
    CHECK(!strcmp(sim_list_text(row), "Off") && sim_current_view() == VIEW_SETTINGS, "OK on 'Off' must do nothing");
    close_settings();
    // the siren is checked when it plays: it works again at once
    sim_set_carrier(0, 381012500, -60, true, true);
    CHECK(wait_notifs(SIREN_LIGHTS, 1, 3000) && wait_spk(4, 1, 3000), "the siren must sound again right after safe mode was cleared");
    CHECK(!sim_log_contains("the siren sound is off (safe mode after a crash)"), "the siren must not be held back any more");
    sim_set_carrier(0, 381012500, -60, true, false);
    app_quit("safe_mode_reset (first run)");
    diag_expect("safe_mode_reset (after the first run)", "VP1 a=00 q=00 l=00 c=0");
    // the probes of the start come back at the next start
    sim_log_clear();
    radio_start();
    CHECK(sim_log_contains("Radio: external CC1101") && !sim_log_contains("safe mode after a crash"), "the next start must probe the module again");
    app_quit("safe_mode_reset (second run)");
    radio_pins_released("safe_mode_reset (second run)");
}
