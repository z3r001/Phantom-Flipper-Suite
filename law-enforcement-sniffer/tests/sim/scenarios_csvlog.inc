// Scenarios: the session log on the SD card (core/vp_csvlog.c, platform/vp_csvlog_file.c, workers/vp_radio_log.c). Included by
// scenarios.c (it uses its helpers and CHECK). Every scenario drives the REAL app (radio worker, settings, the card) against the
// simulated firmware; the files are read back by log_load() below, a strict RFC 4180 reader of the scenarios that shares no code
// with the writer, and every word they must hold is written out here in both languages (never taken from the app's tables).
#include "core/vp_csvlog.h"

#define LOG_REL   "/apps_data/law_enforcement_sniffer/reports"
#define NAME_2026 "2026-11-05_14-07-09" // the session started by set_rtc(2026, 11, 5, 14, 7, 9)
#define LOG_FIELD_MAX 192
#define LOG_ROWS_MAX  1536
enum { COL_DATE, COL_TIME, COL_UPTIME, COL_EVENT, COL_BAND, COL_CHANNEL, COL_FREQ, COL_RSSI, COL_THR, COL_MARGIN, COL_DURATION, COL_RADIO, COL_MODE,
       COL_LAT, COL_LON, COL_SATS, COL_DETAIL };

static void set_rtc(int year, int month, int day, int hour, int minute, int second) {
    sim_rtc_valid = true; sim_rtc_year = year; sim_rtc_month = month; sim_rtc_day = day;
    sim_rtc_hour = hour; sim_rtc_minute = minute; sim_rtc_second = second;
}

// ---- the words of the log, [event][language] in the order of VpLanguage (Romanian, English) ----
static const char* const LOG_EVENTS[VpLogEventCount][2] = {
    [VpLogSessionStart] = {"\xC3\x8Enceput de sesiune", "Session start"},
    [VpLogCalibration] = {"Calibrare", "Calibration"},
    [VpLogBaseStation] = {"Sta\xC8\x9Bie de baz\xC4\x83", "Base station"},
    [VpLogDiscovery] = {"Descoperire", "Discovery"},
    [VpLogAlert] = {"Alert\xC4\x83", "Alert"},
    [VpLogStillActive] = {"\xC3\x8Enc\xC4\x83 activ", "Still active"},
    [VpLogEnd] = {"Activitate \xC3\xAEncheiat\xC4\x83", "Activity ended"},
    [VpLogCarrierMuted] = {"Purt\xC4\x83toare ignorat\xC4\x83", "Carrier muted"},
    [VpLogCarrierReleased] = {"Purt\xC4\x83toare eliberat\xC4\x83", "Carrier released"},
    [VpLogModeChange] = {"Schimbare de mod", "Mode change"},
    [VpLogFailover] = {"Comutare pe radioul intern", "Failover to the internal radio"},
    [VpLogSessionEnd] = {"Sf\xC3\xA2r\xC8\x99it de sesiune", "Session end"},
};
static const char* const LOG_HEADER[2] = {
    "Data,Ora,Timp_s,Eveniment,Band\xC4\x83,Canal,Frecven\xC8\x9B\xC4\x83_MHz,RSSI_dBm,Prag_dBm,Marj\xC4\x83_dB,Durat\xC4\x83_s,Radio,Mod,Latitudine,Longitudine,Sateli\xC8\x9Bi,Detalii\r\n",
    "Date,Time,Uptime_s,Event,Band,Channel,Frequency_MHz,RSSI_dBm,Threshold_dBm,Margin_dB,Duration_s,Radio,Mode,Latitude,Longitude,Satellites,Detail\r\n",
};
static const char* const LOG_MODES[ModeCount][2] = {{"Hibrid", "Hybrid"}, {"TETRA", "TETRA"}, {"PMR", "PMR"}};
static const char* ev(VpLogEvent e) { return LOG_EVENTS[e][g_lang == VpLanguageEn ? 1 : 0]; }
static const char* log_mode(AppMode m) { return LOG_MODES[m][g_lang == VpLanguageEn ? 1 : 0]; }
static const char* log_radio(VpRadioSource r) {
    static const char* const words[2][2] = {{"Intern", "Internal"}, {"Extern", "External"}};
    return words[r == VpRadioExternal ? 1 : 0][g_lang == VpLanguageEn ? 1 : 0];
}
// ---- the folder ----
static int cmp_names(const void* a, const void* b) { return strcmp((const char*)a, (const char*)b); }
// The session logs (*.csv) in the reports folder, sorted by name.
static int log_names(char names[][128], int cap) {
    char d[400]; sdpath(d, sizeof d, LOG_REL);
    DIR* dir = opendir(d); if(!dir) return 0;
    int n = 0; struct dirent* e;
    while((e = readdir(dir)) != NULL) {
        const size_t l = strlen(e->d_name);
        if(l > 4 && !strcmp(e->d_name + l - 4, ".csv") && n < cap) snprintf(names[n++], 128, "%s", e->d_name);
    }
    closedir(dir);
    qsort(names, (size_t)n, 128, cmp_names);
    return n;
}
// Every entry of the reports folder (the logs, anything else); -1 when the folder does not exist.
static int log_entries(void) {
    char d[400]; sdpath(d, sizeof d, LOG_REL);
    DIR* dir = opendir(d); if(!dir) return -1;
    int n = 0; struct dirent* e;
    while((e = readdir(dir)) != NULL) if(strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) n++;
    closedir(dir);
    return n;
}
static char* slurp_rel(const char* rel, size_t* len) {
    char p[400]; sdpath(p, sizeof p, rel);
    FILE* f = fopen(p, "rb"); if(!f) return NULL;
    fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET);
    char* b = malloc((size_t)n + 1U); const size_t r = fread(b, 1, (size_t)n, f); b[r] = 0; fclose(f);
    if(len) *len = r;
    return b;
}
static char* slurp_log(const char* name, size_t* len) { char rel[256]; snprintf(rel, sizeof rel, LOG_REL "/%s", name); return slurp_rel(rel, len); }
static long log_size(const char* name) { char rel[256], p[400]; snprintf(rel, sizeof rel, LOG_REL "/%s", name); sdpath(p, sizeof p, rel); struct stat st; return stat(p, &st) == 0 ? (long)st.st_size : -1L; }
static void mkdir_rel(const char* rel) { char d[400]; sdpath(d, sizeof d, rel); mkdir(d, 0755); }
static void write_log_dir_file(const char* name, const char* text) {
    mkdir_rel("/apps_data"); mkdir_rel("/apps_data/law_enforcement_sniffer"); mkdir_rel(LOG_REL);
    char rel[256]; snprintf(rel, sizeof rel, LOG_REL "/%s", name);
    char p[400]; sdpath(p, sizeof p, rel);
    FILE* f = fopen(p, "wb"); if(f) { fwrite(text, 1, strlen(text), f); fclose(f); }
}
static bool wait_log_file(const char* name, int ms) {
    char rel[256]; snprintf(rel, sizeof rel, LOG_REL "/%s", name);
    const uint32_t t = sim_now_ms();
    while(sim_now_ms() - t < (uint32_t)ms) { if(file_exists(rel)) return true; usleep(20000); }
    return file_exists(rel);
}

// ---- reading a log back ----
typedef struct { char f[CSVLOG_COLUMNS][LOG_FIELD_MAX]; } LogRow;
static LogRow g_log[LOG_ROWS_MAX];
static bool g_log_gps = false; // the scenarios of the GPS: the Latitude / Longitude / Satellites columns may be filled
static int g_log_rows;

// One record ending in CRLF into `row`: the bytes it took; 0 when it is not a record of exactly CSVLOG_COLUMNS fields (a quote
// inside a plain field, an open quote, anything but a comma or CRLF after a field, a bare CR or LF outside quotes).
static size_t log_record(const char* s, size_t len, LogRow* row, int* fields) {
    memset(row, 0, sizeof *row);
    *fields = 0;
    size_t i = 0;
    for(;;) {
        if(*fields >= (int)CSVLOG_COLUMNS) return 0;
        char* out = row->f[(*fields)++];
        size_t o = 0;
        if(i < len && s[i] == '"') {
            i++;
            for(;;) {
                if(i >= len) return 0;
                if(s[i] == '"') {
                    if(i + 1U < len && s[i + 1U] == '"') { if(o + 1U >= LOG_FIELD_MAX) return 0; out[o++] = '"'; i += 2U; continue; }
                    i++;
                    break;
                }
                if(o + 1U >= LOG_FIELD_MAX) return 0;
                out[o++] = s[i++];
            }
        } else {
            while(i < len && s[i] != ',' && s[i] != '\r' && s[i] != '\n') {
                if(s[i] == '"' || o + 1U >= LOG_FIELD_MAX) return 0;
                out[o++] = s[i++];
            }
        }
        out[o] = 0;
        if(i < len && s[i] == ',') { i++; continue; }
        if(i + 1U < len && s[i] == '\r' && s[i + 1U] == '\n') return (*fields == (int)CSVLOG_COLUMNS) ? i + 2U : 0U;
        return 0;
    }
}

static bool log_is_number(const char* s, bool negative_ok, int decimals) {
    if(negative_ok && *s == '-') s++;
    if(!(*s >= '0' && *s <= '9')) return false;
    while(*s >= '0' && *s <= '9') s++;
    if(decimals == 0) return *s == 0;
    if(*s++ != '.') return false;
    for(int i = 0; i < decimals; i++) if(!(*s >= '0' && *s++ <= '9')) return false;
    return *s == 0;
}

// Reads the log `name` whole into g_log: the byte order mark, the header of the world's language, then records of 17 fields to the
// last byte (no half line). Checks every row: a known event, the date and time of the clock or nothing, the uptime that never goes
// back, the numbers in their formats, a margin that is the level minus the threshold, the radio and the mode in the world's words,
// no GPS columns without a fix. `date`: the date every row must carry, NULL = none may carry one. False when anything is wrong.
static bool log_load(const char* what, const char* name, const char* date) {
    g_log_rows = 0;
    size_t len = 0;
    char* text = slurp_log(name, &len);
    CHECK(text != NULL, "%s: %s cannot be read", what, name);
    if(!text) return false;
    bool ok = true;
    const int lang = (g_lang == VpLanguageEn) ? 1 : 0;
    // The byte order mark, line 1 the note for an AI, line 2 the header in English (every language)
    static const char note[] = CSVLOG_AI_NOTE;
    const size_t note_len = sizeof(note) - 1U;
    const size_t head = strlen(LOG_HEADER[1]);
    if(len < 3U + note_len + head || memcmp(text, "\xEF\xBB\xBF", 3) != 0 || memcmp(text + 3, note, note_len) != 0 ||
       memcmp(text + 3 + note_len, LOG_HEADER[1], head) != 0 || strstr(text, "Law Enforcement Sniffer") != NULL || strstr(text, "Momentum API") != NULL) {
        CHECK(false, "%s: %s must start with the byte order mark, the note for an AI and the English header, and name neither the app nor the API", what, name);
        free(text);
        return false;
    }
    size_t at = 3U + note_len + head;
    double last_uptime = -1.0;
    while(at < len && ok) {
        if(g_log_rows >= LOG_ROWS_MAX) { CHECK(false, "%s: more than %d rows", what, LOG_ROWS_MAX); ok = false; break; }
        LogRow* row = &g_log[g_log_rows];
        int fields = 0;
        const size_t used = log_record(text + at, len - at, row, &fields);
        if(used == 0U) {
            char cut[48]; snprintf(cut, sizeof cut, "%.40s", text + at);
            CHECK(false, "%s: row %d is not a record of 17 fields (%d fields; it starts '%s')", what, g_log_rows + 1, fields, cut);
            ok = false;
            break;
        }
        at += used;
        g_log_rows++;
        int known = -1;
        for(int e = 0; e < (int)VpLogEventCount; e++) if(!strcmp(row->f[COL_EVENT], LOG_EVENTS[e][lang])) known = e;
        if(known < 0) { CHECK(false, "%s: row %d has an unknown event '%s'", what, g_log_rows, row->f[COL_EVENT]); ok = false; }
        if(date) {
            unsigned h = 0, mi = 0, se = 0; char tail = 0;
            if(strcmp(row->f[COL_DATE], date) != 0 || sscanf(row->f[COL_TIME], "%2u:%2u:%2u%c", &h, &mi, &se, &tail) != 3 || strlen(row->f[COL_TIME]) != 8U) {
                CHECK(false, "%s: row %d must carry the date %s and a time (has '%s' '%s')", what, g_log_rows, date, row->f[COL_DATE], row->f[COL_TIME]); ok = false; }
        } else if(row->f[COL_DATE][0] || row->f[COL_TIME][0]) {
            CHECK(false, "%s: row %d carries a date without a clock ('%s' '%s')", what, g_log_rows, row->f[COL_DATE], row->f[COL_TIME]); ok = false;
        }
        if(!log_is_number(row->f[COL_UPTIME], false, 1) || atof(row->f[COL_UPTIME]) < last_uptime) {
            CHECK(false, "%s: row %d: uptime '%s' (the one before: %.1f)", what, g_log_rows, row->f[COL_UPTIME], last_uptime); ok = false; }
        last_uptime = atof(row->f[COL_UPTIME]);
        if(row->f[COL_FREQ][0] && !log_is_number(row->f[COL_FREQ], false, 6)) { CHECK(false, "%s: row %d: frequency '%s'", what, g_log_rows, row->f[COL_FREQ]); ok = false; }
        if(row->f[COL_CHANNEL][0] && !log_is_number(row->f[COL_CHANNEL], false, 0)) { CHECK(false, "%s: row %d: channel '%s'", what, g_log_rows, row->f[COL_CHANNEL]); ok = false; }
        if(row->f[COL_RSSI][0] && !log_is_number(row->f[COL_RSSI], true, 0)) { CHECK(false, "%s: row %d: RSSI '%s'", what, g_log_rows, row->f[COL_RSSI]); ok = false; }
        if(row->f[COL_THR][0] && !log_is_number(row->f[COL_THR], true, 0)) { CHECK(false, "%s: row %d: threshold '%s'", what, g_log_rows, row->f[COL_THR]); ok = false; }
        if(row->f[COL_DURATION][0] && !log_is_number(row->f[COL_DURATION], false, 1)) { CHECK(false, "%s: row %d: duration '%s'", what, g_log_rows, row->f[COL_DURATION]); ok = false; }
        if(row->f[COL_RSSI][0] && row->f[COL_THR][0]) {
            if(!row->f[COL_MARGIN][0] || atoi(row->f[COL_MARGIN]) != atoi(row->f[COL_RSSI]) - atoi(row->f[COL_THR])) {
                CHECK(false, "%s: row %d: margin '%s' for %s - %s", what, g_log_rows, row->f[COL_MARGIN], row->f[COL_RSSI], row->f[COL_THR]); ok = false; }
        } else if(row->f[COL_MARGIN][0]) { CHECK(false, "%s: row %d: a margin without a level and a threshold", what, g_log_rows); ok = false; }
        if(strcmp(row->f[COL_RADIO], log_radio(VpRadioInternal)) && strcmp(row->f[COL_RADIO], log_radio(VpRadioExternal))) {
            CHECK(false, "%s: row %d: radio '%s'", what, g_log_rows, row->f[COL_RADIO]); ok = false; }
        bool mode_ok = false;
        for(int m = 0; m < (int)ModeCount; m++) mode_ok = mode_ok || !strcmp(row->f[COL_MODE], log_mode((AppMode)m));
        if(!mode_ok) { CHECK(false, "%s: row %d: mode '%s'", what, g_log_rows, row->f[COL_MODE]); ok = false; }
        if(!g_log_gps && (row->f[COL_LAT][0] || row->f[COL_LON][0] || row->f[COL_SATS][0])) { CHECK(false, "%s: row %d: GPS columns without a fix", what, g_log_rows); ok = false; }
        if(g_log_gps && (row->f[COL_LAT][0] || row->f[COL_LON][0] || row->f[COL_SATS][0])) {   // a fix fills the three columns
            if(!log_is_number(row->f[COL_LAT], true, 7) || !log_is_number(row->f[COL_LON], true, 7) || !log_is_number(row->f[COL_SATS], false, 0)) {
                CHECK(false, "%s: row %d: GPS columns '%s' '%s' '%s'", what, g_log_rows, row->f[COL_LAT], row->f[COL_LON], row->f[COL_SATS]); ok = false; }
        }
    }
    free(text);
    return ok;
}

// The index of the first row at or after `from` whose event is `e` (and whose frequency is `freq`, when not NULL); -1 = none.
static int log_find(int from, VpLogEvent e, const char* freq) {
    for(int i = (from < 0 ? 0 : from); i < g_log_rows; i++)
        if(!strcmp(g_log[i].f[COL_EVENT], ev(e)) && (freq == NULL || !strcmp(g_log[i].f[COL_FREQ], freq))) return i;
    return -1;
}
static int log_count(VpLogEvent e, const char* freq) {
    int n = 0;
    for(int i = 0; i < g_log_rows; i++) if(!strcmp(g_log[i].f[COL_EVENT], ev(e)) && (freq == NULL || !strcmp(g_log[i].f[COL_FREQ], freq))) n++;
    return n;
}

// The detail of the last row, "Session end": "alerts: A, ended: E, lines lost: L" in the world's language (the Alert lines and the
// Activity ended lines of the file, the lines the card refused).
static bool log_totals(const char* detail, unsigned* activities, unsigned* ended, unsigned* lost) {
    if(g_lang == VpLanguageEn) return sscanf(detail, "alerts: %u, ended: %u, lines lost: %u", activities, ended, lost) == 3;
    return sscanf(detail, "alerte: %u, \xC3\xAEncheiate: %u, linii pierdute: %u", activities, ended, lost) == 3;
}

// The selected row of the settings model, and its flag of a failed log write (the "SD!" by the switch).
static bool settings_log_failed(void) { SimSettingsModel m; return settings_model(&m) && m.values.csvlog_failed; }
static bool wait_settings_log_failed(bool want, int ms) {
    const uint32_t t = sim_now_ms();
    do { if(settings_log_failed() == want) return true; usleep(10000); } while(sim_now_ms() - t < (uint32_t)ms);
    return false;
}

// One handset transmission on the saved uplink 381.0125 MHz (an alert, then its end): a report exists only from an alert on.
static void log_one_alert(const char* what) {
    const int before = sim_count_notifications(TETRA_FULL);
    sim_set_carrier(2, 381012500, -70, false, true);
    CHECK(wait_notifs(TETRA_FULL, before + 1, 4000), "%s: the handset on 381.0125 MHz must raise an alert", what);
    sleep_ms(800);
    sim_set_carrier(2, 381012500, -70, false, false);
    sleep_ms(3500); // the hang (TX_HANG_MS) and the guard pass: the activity has ended, its line waits
}

// ============================================================================
// THE SESSION: what a run writes, line by line
// ============================================================================
static void s_csvlog_session(void) {
    sim_ext_configure(false, 0); // the first line names the internal chip, also in the suite run on a module
    set_rtc(2026, 11, 5, 14, 7, 9);
    sim_set_carrier(0, 391012500, -70, false, true); // two base stations: their uplinks are found by the full calibration
    sim_set_carrier(1, 392512500, -75, false, true);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "the quick calibration must end in HYBRID");
    // No alert yet: no report on the card, however long the session runs (its lines wait in RAM for the first alert)
    sleep_ms((int)CSVLOG_FLUSH_MS + 1500);
    CHECK(log_entries() <= 0, "2.2: a session without an alert leaves no report (%d entries)", log_entries());
    CHECK(discover_now(40000), "the full calibration (BACK short) did not end");
    CHECK(wait_cfg_contains("382512500", 2000), "both uplinks must be discovered");
    sim_tap(KModeNext); CHECK(wait_mode(ModeMonitorUl, 800), "DOWN -> MONITOR_UL");
    sleep_ms(500); // the radio worker takes the new mode at its next pass: a handset that starts before that is alerted in Hybrid and ended by the change
    sim_set_carrier(2, 381012500, -70, false, true); // a handset on the saved uplink
    CHECK(wait_notifs(TETRA_FULL, 1, 4000), "the handset on 381.0125 MHz must raise an alert");
    // The first alert creates the report, with every line that waited for it (the start, the calibrations, the discovery)
    CHECK(wait_log_file(NAME_2026 ".csv", (int)CSVLOG_FLUSH_MS + 3000), "the report must be on the card within CSVLOG_FLUSH_MS of the first alert");
    CHECK(log_load("csvlog_session (running)", NAME_2026 ".csv", "2026-11-05") && g_log_rows >= 8 && !strcmp(g_log[0].f[COL_EVENT], ev(VpLogSessionStart)),
          "while the app runs, the report holds the start, the calibrations, the discovery and the alert (%d rows)", g_log_rows);
    const int rows_at_first_alert = g_log_rows;
    sleep_ms(1400); // a transmission of about two seconds (a scan of the neighbours may delay the windows), then the hang (TX_HANG_MS) and the guard pass before the exit
    sim_set_carrier(2, 381012500, -70, false, false);
    sleep_ms(3500 + (int)CSVLOG_FLUSH_MS + 1000); // the end of the activity must reach the card by the timer, before the app leaves
    CHECK(log_load("csvlog_session (flushed by the timer)", NAME_2026 ".csv", "2026-11-05") && g_log_rows > rows_at_first_alert,
          "lines that wait in RAM reach the card within CSVLOG_FLUSH_MS, not only when the app leaves (%d rows, %d at the first alert)", g_log_rows, rows_at_first_alert);
    app_quit_ms("csvlog_session", 3000U);

    char names[8][128];
    const int n = log_names(names, 8);
    CHECK(n == 1 && !strcmp(names[0], NAME_2026 ".csv") && log_entries() == 1, "one log, named by the start of the session (%d: %s)", n, n ? names[0] : "-");
    if(!log_load("csvlog_session", NAME_2026 ".csv", "2026-11-05")) return;
    const LogRow* first = &g_log[0];
    CHECK(!strcmp(first->f[COL_EVENT], ev(VpLogSessionStart)) && first->f[COL_DETAIL][0] == '\0' &&
          !strcmp(first->f[COL_RADIO], log_radio(VpRadioInternal)) && !strcmp(first->f[COL_MODE], log_mode(ModeHybrid)) && !strcmp(first->f[COL_TIME], "14:07:09"),
          "the first line: the session, the radio, the mode, 2.2: no detail ('%s' '%s')", first->f[COL_EVENT], first->f[COL_DETAIL]);
    // the calibrations: the noise floor of each band, a level of the noise (the model's floor is -104 dBm)
    int floors = 0;
    for(int i = 0; i < g_log_rows; i++) if(!strcmp(g_log[i].f[COL_EVENT], ev(VpLogCalibration))) {
        floors++;
        CHECK(g_log[i].f[COL_RSSI][0] && atoi(g_log[i].f[COL_RSSI]) <= -90 && atoi(g_log[i].f[COL_RSSI]) >= -127 && g_log[i].f[COL_DETAIL][0] && !g_log[i].f[COL_FREQ][0],
              "a calibration line holds a floor of the noise and the band in words (row %d: '%s' '%s')", i + 1, g_log[i].f[COL_RSSI], g_log[i].f[COL_DETAIL]);
    }
    CHECK(floors >= 6, "the quick and the full calibration write the floors of their bands (%d lines)", floors);
    // the base stations of the discovery: the downlink, its channel on the grid, its level and the threshold it passed
    const int dl = log_find(0, VpLogBaseStation, "391.012500");
    CHECK(dl >= 0 && !strcmp(g_log[dl].f[COL_BAND], "TETRA DL") && !strcmp(g_log[dl].f[COL_CHANNEL], "41") && atoi(g_log[dl].f[COL_RSSI]) >= -75 &&
          atoi(g_log[dl].f[COL_RSSI]) <= -65 && atoi(g_log[dl].f[COL_MARGIN]) > 0, "the base station of 391.0125 MHz (row %d)", dl + 1);
    CHECK(log_find(0, VpLogBaseStation, "392.512500") >= 0, "the base station of 392.5125 MHz");
    const int disc = log_find(0, VpLogDiscovery, NULL);
    {   unsigned added = 0, total = 0;
        const bool parsed = disc >= 0 && ((g_lang == VpLanguageEn) ? sscanf(g_log[disc].f[COL_DETAIL], "uplinks added: %u, in the list: %u", &added, &total) == 2
                                                                    : sscanf(g_log[disc].f[COL_DETAIL], "uplinkuri ad\xC4\x83ugate: %u, \xC3\xAEn list\xC4\x83: %u", &added, &total) == 2);
        CHECK(parsed && added == 1U && total == 2U, "the discovery adds 382.5125 MHz to the saved 381.0125 MHz ('%s')", disc >= 0 ? g_log[disc].f[COL_DETAIL] : "-"); }
    const int mode = log_find(0, VpLogModeChange, NULL);
    CHECK(mode > disc && !strcmp(g_log[mode].f[COL_MODE], log_mode(ModeMonitorUl)), "RIGHT is a mode change to TETRA (row %d)", mode + 1);
    // the alert: the uplink, its channel, its level, the threshold it passed and the margin; then its end with its duration. The
    // Mode column is the mode of the visit that measured it: the handset can be heard by the last HYBRID visit, finished after
    // RIGHT (the radar shows the new mode at once), so the alert may come before the mode change line.
    const int alert = log_find(disc, VpLogAlert, "381.012500");
    CHECK(alert > disc && !strcmp(g_log[alert].f[COL_BAND], "TETRA UL") && !strcmp(g_log[alert].f[COL_CHANNEL], "41") && atoi(g_log[alert].f[COL_RSSI]) >= -75 &&
          atoi(g_log[alert].f[COL_RSSI]) <= -65 && atoi(g_log[alert].f[COL_MARGIN]) > 0 &&
          (!strcmp(g_log[alert].f[COL_MODE], log_mode(ModeMonitorUl)) || (alert < mode && !strcmp(g_log[alert].f[COL_MODE], log_mode(ModeHybrid)))),
          "the alert of 381.0125 MHz (row %d: %s dBm, threshold %s)", alert + 1, alert >= 0 ? g_log[alert].f[COL_RSSI] : "-", alert >= 0 ? g_log[alert].f[COL_THR] : "-");
    const int end = log_find(alert, VpLogEnd, "381.012500");
    CHECK(end > alert && atof(g_log[end].f[COL_DURATION]) >= 0.3 && atof(g_log[end].f[COL_DURATION]) < 3.0 && atoi(g_log[end].f[COL_RSSI]) >= -75,
          "the end of that activity with its duration and its peak (row %d: %s s, %s dBm)", end + 1, end >= 0 ? g_log[end].f[COL_DURATION] : "-", end >= 0 ? g_log[end].f[COL_RSSI] : "-");
    CHECK(log_count(VpLogAlert, NULL) == 1 && log_count(VpLogStillActive, NULL) == 0, "one activity, alerted once");
    const LogRow* last = &g_log[g_log_rows - 1];
    unsigned activities = 0, ended = 0, lost = 9;
    CHECK(!strcmp(last->f[COL_EVENT], ev(VpLogSessionEnd)) && log_totals(last->f[COL_DETAIL], &activities, &ended, &lost) && activities == 1U && ended == 1U && lost == 0U,
          "the last line: the totals of the session ('%s')", last->f[COL_DETAIL]);
    CHECK(log_count(VpLogSessionStart, NULL) == 1 && log_count(VpLogSessionEnd, NULL) == 1, "one start, one end");
    CHECK(sim_rtc_valid, "the clock stays set");
}
// The same session in a Romanian world: the header, the events, the radio and the modes in Romanian, the numbers with a point.
static void s_csvlog_session_ro(void) {
    world_language(VpLanguageRo);
    s_csvlog_session();
}

// ============================================================================
// THE SWITCH: off = not one byte on the card; on again = the same file goes on; kept in settings.cfg
// ============================================================================
static void s_csvlog_toggle(void) {
    set_rtc(2026, 11, 5, 14, 7, 9);
    write_named(PREFS_REL, "VPS1\nlanguage=en\nkeys_page=off\ncsv_log=off\n");
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(9000), "start in TETRA");
    sleep_ms((int)CSVLOG_FLUSH_MS + 1500);
    CHECK(log_entries() <= 0, "a log switched off writes nothing, not even its folder (%d entries)", log_entries());
    open_settings();
    const int row = row_of_item(SettingsItemCsvLog);
    CHECK(row >= 0 && sim_list_values(row) == 2 && sim_list_value(row) == 0 && !strcmp(sim_list_text(row), "Off"), "the CSV Log row reads Off (row %d)", row);
    sim_list_set(row, 1);
    char prefs[4096];
    {   const uint32_t t = sim_now_ms(); bool saved = false;
        while(!saved && sim_now_ms() - t < 3000U) { saved = read_named(PREFS_REL, prefs, sizeof prefs) && strstr(prefs, "\ncsv_log=on\n"); usleep(20000); }
        CHECK(saved, "switching the log on is kept in settings.cfg"); }
    close_settings();
    sleep_ms(300); // the worker takes the switch in the pass that wrote settings.cfg
    sleep_ms((int)CSVLOG_FLUSH_MS + 1000);
    CHECK(log_entries() <= 0, "2.2: switched on, the log still waits for an alert (%d entries)", log_entries());
    // an activity while the log is on: the report is created
    log_one_alert("csvlog_toggle");
    CHECK(wait_log_file(NAME_2026 ".csv", (int)CSVLOG_FLUSH_MS + 3000), "switched on, the first alert starts the report");
    CHECK(log_load("csvlog_toggle (on)", NAME_2026 ".csv", "2026-11-05") && g_log_rows >= 2 && !strcmp(g_log[0].f[COL_EVENT], ev(VpLogSessionStart)) &&
          !strcmp(g_log[0].f[COL_MODE], log_mode(ModeMonitorUl)), "the first line of a log switched on during the session is its start, in the mode of that moment");
    // off: what waits is written at once, then nothing more
    open_settings();
    sim_list_set(row_of_item(SettingsItemCsvLog), 0);
    close_settings();
    sleep_ms(600);
    const long size_off = log_size(NAME_2026 ".csv");
    CHECK(log_load("csvlog_toggle (off)", NAME_2026 ".csv", "2026-11-05") && log_find(0, VpLogAlert, "381.012500") >= 0 && log_find(0, VpLogEnd, "381.012500") >= 0,
          "switched off, the lines that waited are on the card at once (%d rows)", g_log_rows);
    const int alerts = sim_count_notifications(TETRA_FULL);
    sim_set_carrier(2, 381012500, -70, false, true);
    CHECK(wait_notifs(TETRA_FULL, alerts + 1, 4000), "the radar still alerts with the log off");
    sim_set_carrier(2, 381012500, -70, false, false);
    sleep_ms((int)CSVLOG_FLUSH_MS + 3500);
    CHECK(log_size(NAME_2026 ".csv") == size_off, "nothing is written while the log is off (%ld -> %ld bytes)", size_off, log_size(NAME_2026 ".csv"));
    CHECK(read_named(PREFS_REL, prefs, sizeof prefs) && strstr(prefs, "\ncsv_log=off\n"), "switching it off is kept too");
    // on again: the same file goes on (one file per session), no second start line
    open_settings();
    sim_list_set(row_of_item(SettingsItemCsvLog), 1);
    close_settings();
    // The radio worker takes the switch at the start of its next pass, the pass that also writes settings.cfg: an alert of the
    // pass that was measuring when the row changed belongs to the log that was off.
    {   const uint32_t t = sim_now_ms(); bool saved = false;
        while(!saved && sim_now_ms() - t < 3000U) { saved = read_named(PREFS_REL, prefs, sizeof prefs) && strstr(prefs, "\ncsv_log=on\n"); usleep(10000); }
        CHECK(saved, "switched on again, the worker has taken it"); }
    sleep_ms(300);
    sim_set_carrier(2, 381012500, -70, false, true);
    CHECK(wait_notifs(TETRA_FULL, alerts + 2, 4000), "an alert with the log on again");
    sleep_ms(400); // the radio looks for the channel after the alert
    sim_set_carrier(2, 381012500, -70, false, false);
    sleep_ms(3500); // the hang (TX_HANG_MS) and the guard pass: the activity has ended, its line is written
    app_quit_ms("csvlog_toggle", 3000U);
    char names[4][128];
    CHECK(log_names(names, 4) == 1, "one file for the session");
    if(!log_load("csvlog_toggle", NAME_2026 ".csv", "2026-11-05")) return;
    CHECK(log_count(VpLogSessionStart, NULL) == 1 && log_count(VpLogAlert, "381.012500") == 2 && log_count(VpLogEnd, "381.012500") == 2 &&
          !strcmp(g_log[g_log_rows - 1].f[COL_EVENT], ev(VpLogSessionEnd)),
          "the two activities heard while the log was on (an Alert and its end each), one start, the end last (%d alerts)", log_count(VpLogAlert, "381.012500"));
    unsigned alerts_n = 0, ended_n = 0, lost_n = 9;
    CHECK(log_totals(g_log[g_log_rows - 1].f[COL_DETAIL], &alerts_n, &ended_n, &lost_n) && alerts_n == 2U && ended_n == 2U && lost_n == 0U,
          "the totals count the lines of the file, not the activity heard while the log was off ('%s')", g_log[g_log_rows - 1].f[COL_DETAIL]);
}

// ============================================================================
// THE NAMES: an existing file is never touched; 99 names taken = no log, said on the screen
// ============================================================================
static void s_csvlog_names(void) {
    set_rtc(2026, 11, 5, 14, 7, 9);
    static const char foreign[] = "someone else's file, kept as it is\r\n";
    write_log_dir_file(NAME_2026 ".csv", foreign);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "start");
    log_one_alert("csvlog_names");
    CHECK(wait_log_file(NAME_2026 "_2.csv", (int)CSVLOG_FLUSH_MS + 3000), "the name of the session is taken: the log is the next free name");
    app_quit_ms("csvlog_names (first run)", 3000U);
    {   size_t n = 0; char* text = slurp_log(NAME_2026 ".csv", &n);
        CHECK(text && n == strlen(foreign) && !memcmp(text, foreign, n), "the file that was there is untouched");
        free(text); }
    CHECK(log_load("csvlog_names", NAME_2026 "_2.csv", "2026-11-05") && !strcmp(g_log[g_log_rows - 1].f[COL_EVENT], ev(VpLogSessionEnd)), "the log under the free name is whole");

    // every name of that second taken (the base and _2 exist, _3 .. _99 are made here): nothing is written, the row says so
    for(int k = 3; k <= 99; k++) { char name[64]; snprintf(name, sizeof name, NAME_2026 "_%d.csv", k); write_log_dir_file(name, "x\r\n"); }
    sim_log_clear();
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "start (second run)");
    log_one_alert("csvlog_names (second run)");
    sleep_ms((int)CSVLOG_FLUSH_MS + 1500);
    char names[128][128];
    CHECK(log_names(names, 128) == 99 && log_entries() == 99, "no file is added and none replaced (%d)", log_entries());
    open_settings();
    sim_list_select(row_of_item(SettingsItemCsvLog));
    CHECK(wait_settings_log_failed(true, 2000) && sim_wait_frame_text("SD!", 1500), "the CSV Log row says the card refused the log");
    dump_frame("csvlog_sd_failed");
    close_settings();
    CHECK(sim_log_contains("Session log: a write failed"), "the failure is in the log of the firmware");
    sim_log_errors = 0;
    app_quit_ms("csvlog_names (second run)", 3000U);
    {   size_t n = 0; char* text = slurp_log(NAME_2026 "_2.csv", &n);
        CHECK(text && n > 0U && log_names(names, 128) == 99, "the earlier log is still there, nothing else was added");
        free(text); }
}

// ============================================================================
// NO CLOCK: never a made-up date; the file is named by a random session number
// ============================================================================
static void s_csvlog_no_clock(void) {
    sim_rtc_valid = false;
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "start");
    log_one_alert("csvlog_no_clock");
    app_quit_ms("csvlog_no_clock", 3000U);
    char names[4][128];
    const int n = log_names(names, 4);
    unsigned hex = 0; char tail[8] = "";
    CHECK(n == 1 && strlen(names[0]) == strlen("session_12345678.csv") && sscanf(names[0], "session_%8X%7s", &hex, tail) == 2 && !strcmp(tail, ".csv"),
          "a log without a clock is named session_XXXXXXXX.csv (%s)", n ? names[0] : "-");
    for(const char* c = names[0] + 8; n == 1 && *c != '.'; c++) CHECK((*c >= '0' && *c <= '9') || (*c >= 'A' && *c <= 'F'), "the session number is upper-case hex (%s)", names[0]);
    CHECK(n == 1 && log_load("csvlog_no_clock", names[0], NULL) && g_log_rows >= 2, "every row without a date and a time");
}

// ============================================================================
// THE CARD FAILS: missing at the start, a write cut short (with and without the cut repaired at once)
// ============================================================================
static void s_csvlog_card_failures(void) {
    set_rtc(2026, 11, 5, 14, 7, 9);
    write_cfg("VPL3\n381012500\n");
    app_start();
    sim_sd_missing = 1; // pulled right after the start (the lists are read): the first write of the log finds no card
    CHECK(wait_mode(ModeHybrid, 9000), "the radar works without a card");
    log_one_alert("csvlog_card_failures"); // the first alert is what makes the log write
    sleep_ms((int)CSVLOG_FLUSH_MS + 1500);
    CHECK(log_entries() <= 0, "no card, no file");
    open_settings();
    sim_list_select(row_of_item(SettingsItemCsvLog));
    CHECK(wait_settings_log_failed(true, 2000) && sim_wait_frame_text("SD!", 1500), "no card: the CSV Log row says so");
    // the card is back: the next write creates the file, the row is clean again
    sim_sd_missing = 0;
    sim_set_carrier(2, 381012500, -70, false, true); // a line to write
    sleep_ms(300);
    CHECK(wait_settings_log_failed(false, (int)CSVLOG_FLUSH_MS + 4000) && wait_gone("SD!", 1000), "the card is back: the next write works and the row is clean");
    sim_set_carrier(2, 381012500, -70, false, false);
    close_settings();
    CHECK(wait_log_file(NAME_2026 ".csv", 2000), "the file is created by the first write that works");
    CHECK(log_load("csvlog_card_failures (card back)", NAME_2026 ".csv", "2026-11-05"), "the file is whole");

    // a write cut short by the card (10 bytes taken), and the cut cannot be repaired at once: the half line stays until the next
    // write, which cuts it back first. The file is never left with a half line between two lines.
    long before = log_size(NAME_2026 ".csv");
    sim_fail_truncate = 1;
    sim_report_write_budget = 10;
    sim_set_carrier(2, 381012500, -70, false, true);
    {   const uint32_t t = sim_now_ms();
        while(log_size(NAME_2026 ".csv") == before && sim_now_ms() - t < CSVLOG_FLUSH_MS + 4000U) usleep(20000); }
    sim_set_carrier(2, 381012500, -70, false, false);
    const long cut = log_size(NAME_2026 ".csv");
    CHECK(cut == before + 10, "the cut write left its 10 bytes (%ld -> %ld)", before, cut);
    sim_fail_truncate = 0;
    sim_report_write_budget = -1;
    sleep_ms(400);
    sim_set_carrier(2, 381012500, -70, false, true);
    sleep_ms(400);
    sim_set_carrier(2, 381012500, -70, false, false);
    {   const uint32_t t = sim_now_ms();
        while(log_size(NAME_2026 ".csv") <= cut && sim_now_ms() - t < CSVLOG_FLUSH_MS + 4000U) usleep(20000); }
    CHECK(log_load("csvlog_card_failures (cut, repaired by the next write)", NAME_2026 ".csv", "2026-11-05"), "the next write cut the half line back: the file is whole");

    // a write cut short that can be repaired at once: the file is back to its last whole line right away
    before = log_size(NAME_2026 ".csv");
    sim_report_write_budget = 10;
    sim_set_carrier(2, 381012500, -70, false, true);
    sleep_ms((int)CSVLOG_FLUSH_MS + 1500);
    sim_set_carrier(2, 381012500, -70, false, false);
    CHECK(log_size(NAME_2026 ".csv") == before && log_load("csvlog_card_failures (cut, repaired at once)", NAME_2026 ".csv", "2026-11-05"),
          "a cut write is cut back at once (%ld -> %ld)", before, log_size(NAME_2026 ".csv"));
    sim_report_write_budget = -1;
    sim_log_errors = 0;
    app_quit_ms("csvlog_card_failures", 3000U);
    if(!log_load("csvlog_card_failures", NAME_2026 ".csv", "2026-11-05")) return;
    unsigned activities = 0, ended = 0, lost = 0;
    CHECK(log_totals(g_log[g_log_rows - 1].f[COL_DETAIL], &activities, &ended, &lost) && lost >= 3U,
          "the last line counts the lines the card refused (%s)", g_log[g_log_rows - 1].f[COL_DETAIL]);
    CHECK(strcmp(g_log[0].f[COL_EVENT], ev(VpLogSessionStart)) != 0, "the start line was lost with the card: the file begins with the next line");
}

// ============================================================================
// SAFE MODE: a run that died inside a write of the log; the breadcrumb follows the writes
// ============================================================================
static void s_diag_crash_log(void) {
    set_rtc(2026, 11, 5, 14, 7, 9);
    write_named("/apps_data/law_enforcement_sniffer/lastrun.txt", "VP1 a=10 q=00 l=00 c=0\n");
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(sim_log_contains("The previous run did not finish (in flight: session log); crash #1") && sim_log_contains("Safe mode, switched off: session log"),
          "the crash and the switched-off log must be logged");
    CHECK(wait_mode(ModeHybrid, 9000), "the radar works");
    log_one_alert("diag_crash_log (safe mode)"); // an alert in safe mode must still leave no report
    sleep_ms((int)CSVLOG_FLUSH_MS + 1500);
    CHECK(log_entries() <= 0, "in safe mode the log writes nothing, not even for an alert");
    // Safe Mode cleared in the settings: the log starts its file
    open_settings();
    const int safe = row_of_item(SettingsItemSafeMode);
    CHECK(safe >= 0 && sim_list_value(safe) == 1, "the Safe Mode row is on");
    sim_list_set(safe, 0);
    close_settings();
    sleep_ms(600); // the radio worker takes the cleared safe mode at its next pass: an alert before it belongs to the log that was off
    log_one_alert("diag_crash_log"); // the report exists from an alert on
    CHECK(wait_log_file(NAME_2026 ".csv", (int)CSVLOG_FLUSH_MS + 3000), "safe mode cleared: the log writes again");
    app_quit_ms("diag_crash_log", 3000U);
    CHECK(log_load("diag_crash_log", NAME_2026 ".csv", "2026-11-05") && !strcmp(g_log[0].f[COL_EVENT], ev(VpLogSessionStart)), "the log of the rest of the session, from its start line");
    char line[64] = "";
    CHECK(read_named("/apps_data/law_enforcement_sniffer/lastrun.txt", line, sizeof line) && !strcmp(line, "VP1 a=00 q=00 l=00 c=0\n"), "cleared, nothing in flight at the end ('%s')", line);
}

static void s_diag_live_log(void) {
    set_rtc(2026, 11, 5, 14, 7, 9);
    write_cfg("VPL3\n381012500\n");
    sim_report_write_delay_ms = 200; // a slow card: every write of the log takes this long
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "start");
    sim_set_carrier(2, 381012500, -70, false, true); // an alert: from it on the log writes
    char line[64] = "";
    bool seen = false;
    const uint32_t t = sim_now_ms();
    while(!seen && sim_now_ms() - t < CSVLOG_FLUSH_MS + 4000U) {
        seen = read_named("/apps_data/law_enforcement_sniffer/lastrun.txt", line, sizeof line) && !strcmp(line, "VP1 a=10 q=00 l=00 c=0\n");
        usleep(3000);
    }
    CHECK(seen, "a write of the log is in flight on the breadcrumb while the card writes");
    sim_set_carrier(2, 381012500, -70, false, false);
    sim_report_write_delay_ms = 0;
    bool left = false;
    const uint32_t t2 = sim_now_ms();
    while(!left && sim_now_ms() - t2 < 3000U) { left = read_named("/apps_data/law_enforcement_sniffer/lastrun.txt", line, sizeof line) && !strcmp(line, "VP1 a=00 q=00 l=00 c=0\n"); usleep(3000); }
    CHECK(left, "the write is left when it is over ('%s')", line);
    app_quit_ms("diag_live_log", 3000U);
}
