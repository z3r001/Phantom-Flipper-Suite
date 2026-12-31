// Scenario driver: runs the REAL modules of tetra_sniffer/ (unmodified) against the simulated firmware.
#define _GNU_SOURCE
#define SIM_NO_API
#include "sim.h"
#include "core/vp_about.h"
#include "core/vp_telemetry.h" // the radar's counters
#include "core/vp_lang.h" // the texts of the screens in both languages
#include "core/vp_settings_nav.h" // the list in pixels and the blocks of text (the About accordion)
#include "core/vp_settings_rows.h" // the rows of the settings list and their labels
#include "core/vp_text.h"
#include "core/vp_lang_pack.h" // the language packs
#include "core/vp_siren.h" // the glide itself: the sound recorded by the speaker is compared with it
#include "core/vp_config.h" // APP_VERSION, the timing constants: the scenarios check against the shipped constants
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/stat.h>
#include <dirent.h>

// key / type codes (same numeric values as the stub enums)
enum { KUp, KDown, KRight, KLeft, KOk, KBack };
// The direction keys of the radar by what they do there (core/vp_keys.c). The scenarios press these; which key it is on the pad is
// checked in one place, radar_keys.
enum { KModePrev = KUp, KModeNext = KDown, KOlder = KLeft, KNewer = KRight, KHoldMore = KRight, KHoldLess = KLeft, KHoldStealth = KDown, KHoldKeys = KUp };
static void hold_level(int key, int steps) { sim_hold(key, steps - 1); } // the detection level: one step when the key counts as held, one more at every repeat
// view ids (ViewId in platform/vp_state.h)
enum { VIEW_RADAR = 0, VIEW_SETTINGS = 1, VIEW_FREQ_EDIT = 2 }; // the About screen and the splash are gone

extern int32_t tetra_sniffer_app(void* p);

static int g_fail = 0, g_checks = 0;
#define CHECK(cond, ...) do { g_checks++; if(!(cond)) { g_fail++; printf("  FAIL line %d: %s -- ", __LINE__, #cond); printf(__VA_ARGS__); printf("\n"); fflush(stdout); } } while(0)
#define NOTE(...) do { printf("  . "); printf(__VA_ARGS__); printf("\n"); fflush(stdout); } while(0)

static const char* CFG_DIR = "/apps_data/tetra_sniffer";
static const char* HDR = "# TETRA Sniffer uplink list: one frequency in Hz per line\nVPL3\n";

static void sdpath(char* out, size_t cap, const char* rel) { snprintf(out, cap, "%s%s", sim_sd_root, rel); }
static bool read_cfg(char* buf, size_t cap) {
    char p[400]; sdpath(p, sizeof p, "/apps_data/tetra_sniffer/uplink.cfg");
    FILE* f = fopen(p, "rb"); if(!f) return false;
    size_t n = fread(buf, 1, cap - 1, f); buf[n] = 0; fclose(f); return true;
}
static bool file_exists(const char* rel) { char p[400]; sdpath(p, sizeof p, rel); return access(p, F_OK) == 0; }
static void write_named(const char* rel, const char* text) {
    char d[400]; sdpath(d, sizeof d, "/apps_data"); mkdir(d, 0755);
    sdpath(d, sizeof d, CFG_DIR); mkdir(d, 0755);
    char p[400]; sdpath(p, sizeof p, rel);
    FILE* f = fopen(p, "wb"); fwrite(text, 1, strlen(text), f); fclose(f);
}
static void write_cfg(const char* text) { write_named("/apps_data/tetra_sniffer/uplink.cfg", text); }
#define PREFS_REL     "/apps_data/tetra_sniffer/settings.cfg"
#define PREFS_TMP_REL "/apps_data/tetra_sniffer/settings.cfg.tmp"
static void remove_rel(const char* rel) { char p[400]; sdpath(p, sizeof p, rel); unlink(p); }

// ---- the language of the simulated world ----
// Every scenario starts in an English world: reset_world() writes settings.cfg with language=en, because the scenarios check
// the English texts of the screens. A scenario about the languages chooses another world with world_language(), or the very
// first start of the app (no settings.cfg: English, the shipped default) with world_first_start(). The scenarios that check
// texts in both languages take them from the tables below (T, RT), so the same body runs in either world.
static VpLanguage g_lang = VpLanguageEn;
static char g_scenario[64] = "";
static const char* T(VpStr id) { return vp_str(g_lang, id); }
static void world_language(VpLanguage language) {
    g_lang = language;
    char text[64]; snprintf(text, sizeof text, "VPS1\nlanguage=%s\nkeys_page=off\n", vp_language_token(language));
    write_named(PREFS_REL, text);
}
static void world_first_start(void) { g_lang = VP_LANGUAGE_DEFAULT; remove_rel(PREFS_REL); remove_rel(PREFS_TMP_REL); }
// Settings.cfg of the world with more lines: the switches that are off by default (gps=on: the GPS runs with a dev board;
// debug_trace=on: the run trace is written) or on by default (csv_log=off).
static void world_prefs(const char* extra) {
    char text[256]; snprintf(text, sizeof text, "VPS1\nlanguage=%s\nkeys_page=off\n%s", vp_language_token(g_lang), extra);
    write_named(PREFS_REL, text);
}
static bool wait_log(const char* needle, int ms) {
    const uint32_t t = sim_now_ms();
    while(sim_now_ms() - t < (uint32_t)ms) { if(sim_log_contains(needle)) return true; usleep(4000); }
    return false;
}
static bool wait_log_count(const char* needle, int count, int ms) { // exactly `count` lines, once there are that many
    const uint32_t t = sim_now_ms();
    while(sim_log_count(needle) < count && sim_now_ms() - t < (uint32_t)ms) usleep(4000);
    return sim_log_count(needle) == count;
}
// The mode on the radar: its name alone ("Hybrid", "Hibrid", "TETRA", "PMR") in FontPrimary at the left of the
// status row (baseline 9). An alert's banner replaces that row, and "TETRA" or "PMR" also start a banner, so the mode is told by
// its place and its font, never by its text alone.
#define SIM_FONT_PRIMARY   0
#define SIM_FONT_SECONDARY 1
#define SIM_FONT_BIG       3
static const char* mode_line(AppMode mode) { return vp_lang_mode(g_lang, mode); }
static bool frame_shows_mode(const SimFrame* f, AppMode mode) {
    for(int i = 0; i < f->nstr; i++)
        if(f->font[i] == SIM_FONT_PRIMARY && f->y[i] == 9 && f->x[i] == 2 && !strcmp(f->text[i], mode_line(mode))) return true;
    return false;
}
static bool frame_shows_any_mode(const SimFrame* f) {
    for(int m = 0; m < (int)ModeCount; m++) if(frame_shows_mode(f, (AppMode)m)) return true;
    return false;
}
static bool frame_mode(AppMode mode) { SimFrame f; return sim_get_frame(&f) && frame_shows_mode(&f, mode); }
static bool wait_mode(AppMode mode, int ms) {
    const uint32_t t = sim_now_ms();
    do { if(frame_mode(mode)) return true; usleep(5000); } while(sim_now_ms() - t < (uint32_t)ms);
    return frame_mode(mode);
}
// DOWN (or UP) until the radar shows `mode`: the modes are a list (Hybrid, Tetra, PMR) and the key stops at its ends.
static void sleep_ms(int ms);
static bool go_mode(AppMode mode, int ms) {
    const uint32_t t0 = sim_now_ms();
    while(sim_now_ms() - t0 < (uint32_t)ms + 4000U) {
        SimFrame f; int now = -1;
        if(sim_get_frame(&f)) for(int m = 0; m < (int)ModeCount; m++) if(frame_shows_mode(&f, (AppMode)m)) now = m; // -1: a banner or a calibration hides it
        if(now == (int)mode) return true;
        if(now >= 0) { sim_tap(now < (int)mode ? KModeNext : KModePrev); sleep_ms(160); }
        else usleep(30000);
    }
    return wait_mode(mode, 100);
}
static bool wait_any_mode(int ms) {
    const uint32_t t = sim_now_ms();
    do { SimFrame f; if(sim_get_frame(&f) && frame_shows_any_mode(&f)) return true; usleep(5000); } while(sim_now_ms() - t < (uint32_t)ms);
    return false;
}
// The radar's channel row (baseline 19) while uplinks are listened to: "UL 2/5", or "UL 2-3/5" when one tuning covers two of them: a
// list of 5 uplinks. -1 when the frame shows no uplink.
static int frame_uplink_total(const SimFrame* f) {
    for(int i = 0; i < f->nstr; i++) {
        unsigned at = 0, to = 0, total = 0;
        if(f->y[i] != 19) continue;
        if(sscanf(f->text[i], "UL %u-%u/%u", &at, &to, &total) != 3) { if(sscanf(f->text[i], "UL %u/%u", &at, &total) != 2) continue; to = at; }
        if(at >= 1U && at <= to && to <= total) return (int)total;
    }
    return -1;
}
static int frame_uplinks(void) { SimFrame f; return sim_get_frame(&f) ? frame_uplink_total(&f) : -1; }
// Waits until the radar shows an uplink of a list of `n` (n > 0). n == 0: the radar says there is no uplink (MONITOR_UL), or no
// uplink is shown for a whole second (HYBRID measures PMR alone then).
// In HYBRID the channel row names the uplinks only while PMR446 is listened to (about 9 ms of every 66 ms), and the radar is copied every
// 100 ms: one frame in seven shows them, so a second can pass without one. An uplink count is therefore waited for at least 6 s (a miss
// then has a probability under 0.1 %); the count itself is still checked exactly.
static bool wait_uplinks(int n, int ms) {
    const uint32_t t = sim_now_ms();
    if(n > 0) {
        const uint32_t limit = ((uint32_t)ms < 6000U) ? 6000U : (uint32_t)ms;
        do { if(frame_uplinks() == n) return true; usleep(5000); } while(sim_now_ms() - t < limit);
        return false;
    }
    char none[64]; snprintf(none, sizeof none, "--- (%s)", T(VpStrRadarNoUplinks));
    uint32_t quiet_from = sim_now_ms();
    while(sim_now_ms() - t < (uint32_t)ms + 1200U) {
        SimFrame f;
        if(sim_get_frame(&f)) {
            if(sim_frame_has(&f, none)) return true;
            if(frame_uplink_total(&f) > 0) quiet_from = sim_now_ms();
            else if(sim_now_ms() - quiet_from >= 1000U) return true;
        }
        usleep(5000);
    }
    return false;
}
static void write_tmp(const char* text) { write_named("/apps_data/tetra_sniffer/uplink.cfg.tmp", text); }
static bool read_named(const char* rel, char* buf, size_t cap) {
    char p[400]; sdpath(p, sizeof p, rel);
    FILE* f = fopen(p, "rb"); if(!f) return false;
    size_t n = fread(buf, 1, cap - 1, f); buf[n] = 0; fclose(f); return true;
}

// Where the simulated SD card lives: in RAM (/dev/shm) when the host has it. The app syncs after every trace line and every save,
// and an fsync on a busy host disk can stall for seconds: a delay that is the host's, not the app's, and that can fail a timed
// check (the likely cause of one failure of siren_threshold right after the build machine had restarted). /tmp is
// the fallback; SIM_SD_BASE (a directory without quotes) chooses another place.
static const char* sd_base(void) {
    const char* chosen = getenv("SIM_SD_BASE");
    if(chosen && chosen[0] && !strchr(chosen, '\'')) return chosen;
    return (access("/dev/shm", W_OK) == 0) ? "/dev/shm" : "/tmp";
}

// The firmware unpacks the assets of the .fap (the language packs) before the app runs; a scenario that wants another card
// sets g_assets_keep and prepares the folder itself.
static bool g_assets_keep = false;
static void reset_world(const char* name) {
    snprintf(g_scenario, sizeof g_scenario, "%s", name);
    char cmd[700]; snprintf(cmd, sizeof cmd, "rm -rf '%s/vp_sim_sd_%s' && mkdir -p '%s/vp_sim_sd_%s'", sd_base(), name, sd_base(), name);
    if(system(cmd) != 0) { printf("cannot prepare sd\n"); exit(2); }
    snprintf(sim_sd_root, sizeof sim_sd_root, "%s/vp_sim_sd_%s", sd_base(), name);
    sim_radio_reset(); sim_clear_notifications(); sim_speaker_reset();
    sim_noise_dbm = -104.0; sim_fail_rename = sim_fail_write = sim_fail_mkdir = 0; sim_fail_remove = 0; sim_cut_in_rename = 0;
    sim_rtc_valid = false; sim_rtc_stealth = false; sim_sd_missing = 0; sim_sd_free = 4ULL << 30; sim_report_write_budget = -1; sim_report_write_delay_ms = 0; sim_fail_report_sync = 0; sim_fail_truncate = 0;
    sim_fail_trace_write = sim_fail_trace_sync = 0; sim_trace_writes = sim_trace_syncs = sim_trace_unsynced = sim_trace_max_unsynced = 0;
    sim_rssi_reads = 0; sim_rssi_reads_outside_rx = 0; sim_log_text[0] = 0; sim_log_errors = 0; // per-scenario RSSI counters
    extern size_t sim_log_len; sim_log_len = 0;
    sim_log_stall_needle = NULL; sim_log_stall_ms = 0U;
    sim_otg_set(false, false); sim_otg_switch_ons = 0; sim_otg_switch_offs = 0;
    sim_serial_held_by_other = false; sim_serial_baud = 0U; sim_serial_acquires = sim_serial_releases = 0;
    sim_heap_reset(); sim_heap_max_block = 80000U; g_assets_keep = false;
    sim_tick_wrap_in(2000); // every scenario sees the 32-bit tick counter wrap 2 s after its start (during the quick calibration)
    world_language(VpLanguageEn); // the scenarios read the English texts (see world_language)
}

// ---- background frame monitor: every frame must fit the 128x64 screen ----
static pthread_t mon_th; static volatile bool mon_run; static int mon_violations; static char mon_text[256];
static void* monitor(void* p) {
    (void)p; int last = 0;
    while(mon_run) {
        SimFrame f; int n = sim_frames_drawn();
        if(n != last && sim_get_frame(&f)) { last = n; if(f.violations) { mon_violations++; if(!mon_text[0]) snprintf(mon_text, sizeof mon_text, "%s", f.violation_text); } }
        usleep(10000);
    }
    return NULL;
}

static pthread_t app_th; static uint32_t app_started_ms;
static void* app_entry(void* p) { (void)p; tetra_sniffer_app(NULL); return NULL; }
static void install_assets(void) {
    if(g_assets_keep) return;
    char cmd[1200];
    snprintf(cmd, sizeof cmd, "rm -rf '%s/apps_assets' && mkdir -p '%s/apps_assets/tetra_sniffer' && cp -r '%s/.' '%s/apps_assets/tetra_sniffer/'",
             sim_sd_root, sim_sd_root, SIM_ASSETS_DIR, sim_sd_root);
    if(system(cmd) != 0) { printf("cannot install the assets\n"); exit(2); }
}
static void app_start_raw(void) {
    install_assets();
    mon_violations = 0; mon_text[0] = 0; mon_run = true;
    app_started_ms = sim_now_ms();
    pthread_create(&app_th, NULL, app_entry, NULL);
    pthread_create(&mon_th, NULL, monitor, NULL);
    uint32_t t = sim_now_ms();
    while((sim_current_view() != VIEW_RADAR || sim_frames_drawn() == 0) && sim_now_ms() - t < 3000) usleep(2000); // 3 s: TSan is slow
}
// Starts the app: the radar is the first view, drawn at once, and the app holds its two views only.
static void app_start(void) {
    app_start_raw();
    CHECK(sim_current_view() == VIEW_RADAR && sim_frames_drawn() > 0, "the radar must be the first view of the app, drawn at once");
    CHECK(sim_views_live() == 2, "2.1: two views (radar, settings), no splash (%d)", sim_views_live());
}
// Everything that must hold once the app thread has returned (the exit itself has been requested by a Back key at t0).
static void app_finish(const char* what, uint32_t t0, uint32_t limit_ms) {
    struct timespec deadline; clock_gettime(CLOCK_REALTIME, &deadline); deadline.tv_sec += (time_t)(limit_ms / 1000U) + 4;
    if(pthread_timedjoin_np(app_th, NULL, &deadline) != 0) {
        printf("  FAIL %s: the app did not exit within %u ms after Back\n", what, limit_ms + 4000U); fflush(stdout);
        _exit(3);
    }
    uint32_t dt = sim_now_ms() - t0;
    CHECK(dt < limit_ms, "%s: exit took %u ms (limit %u)", what, dt, limit_ms);
    CHECK(sim_records_open() == 0, "%s: %d records left open", what, sim_records_open());
    CHECK(sim_radio_is_sleeping(), "%s: radio not put to sleep", what);
    CHECK(!sim_speaker_held && !sim_speaker_running, "%s: the speaker is still owned or sounding after the exit", what);
    CHECK(sim_rssi_reads_outside_rx == 0, "%s: %d RSSI reads outside RX", what, sim_rssi_reads_outside_rx);
    CHECK(mon_violations == 0, "%s: %d frames violated the screen (%s)", what, mon_violations, mon_text);
    CHECK(sim_log_errors == 0, "%s: %d error log lines, the last one: %s", what, sim_log_errors, sim_log_last_error);
    CHECK(sim_serial_is_free() && sim_serial_acquires == sim_serial_releases && sim_expansion_disabled == 0,
          "%s: the USART (%d / %d) or the expansion service (%d) not given back", what, sim_serial_acquires, sim_serial_releases, sim_expansion_disabled);
    CHECK(sim_otg_switch_ons == sim_otg_switch_offs, "%s: the 5 V switched on %d times by this app, off %d times", what, (int)sim_otg_switch_ons, (int)sim_otg_switch_offs);
    CHECK(sim_heap_live() == 0 && sim_heap_blocks() == 0 && sim_views_live() == 0, "%s: the heap of the app is not empty after the exit (%ld bytes, %ld blocks, %d views)",
          what, sim_heap_live(), sim_heap_blocks(), sim_views_live());
}
static void app_quit_ms(const char* what, uint32_t limit_ms) {
    mon_run = false; pthread_join(mon_th, NULL); // the dispatcher (and its frames) disappear during the exit
    // Back in the settings list only returns to the radar; a second Back exits the app.
    if(sim_current_view() == 1) {
        sim_tap(KBack);
        uint32_t tv = sim_now_ms();
        while(sim_current_view() != 0 && sim_now_ms() - tv < 800) usleep(5000);
        CHECK(sim_current_view() == 0, "%s: Back in the settings list did not return to the radar", what);
    }
    uint32_t t = sim_now_ms();
    sim_hold(KBack, 2); // Back long leaves the app
    app_finish(what, t, limit_ms);
}
static void app_quit(const char* what) { app_quit_ms(what, 1500U); }
static void dump_frame(const char* name) {
    SimFrame f; if(!sim_get_frame(&f)) return;
    char p[300]; snprintf(p, sizeof p, "frames/%s.pbm", name); mkdir("frames", 0755);
    FILE* o = fopen(p, "w"); if(!o) return;
    fprintf(o, "P1\n128 64\n"); for(int y = 0; y < 64; y++) { for(int x = 0; x < 128; x++) fputc(f.px[y][x] ? '1' : '0', o); fputc('\n', o); } fclose(o);
}
static bool wait_cfg_contains(const char* needle, int ms) {
    uint32_t t = sim_now_ms(); char b[8192];
    while(sim_now_ms() - t < (uint32_t)ms) { if(read_cfg(b, sizeof b) && strstr(b, needle)) return true; usleep(30000); }
    return false;
}
static bool wait_notifs(const char* needle, int count, int ms) {
    uint32_t t = sim_now_ms();
    while(sim_now_ms() - t < (uint32_t)ms) { if(sim_count_notifications(needle) >= count) return true; usleep(10000); }
    return false;
}
static bool frame_has(const char* s) { SimFrame f; return sim_get_frame(&f) && sim_frame_has(&f, s); }
static void sleep_ms(int ms);
static bool wait_gone(const char* s, int ms) { uint32_t t = sim_now_ms(); while(sim_now_ms() - t < (uint32_t)ms) { SimFrame f; if(sim_get_frame(&f) && !sim_frame_has(&f, s)) return true; usleep(10000); } return false; }
static void sleep_ms(int ms) { usleep((useconds_t)ms * 1000U); }

// ---- the settings screen, a view of the app's own: driven by its keys, read through its model ----
// SimSettingsModel mirrors SettingsModel (ui/vp_settings_draw.h: the selection, the copy of the values, the lines of the
// blocks of text and the open About accordion, a pointer the scenarios only compare with NULL); settings_model() refuses a model
// of another size, so the mirror cannot drift unnoticed. Every change goes through the real input path (UP / DOWN to the row,
// LEFT / RIGHT / OK on it), as the owner's fingers would.
// SimSettingsNote mirrors SettingsNote (the laid-out note of the GPS row); SIM_NOTE_X is SETTINGS_NOTE_X, where its lines start.
typedef struct { bool laid_out; VpLanguage language; uint8_t count; VpWrapLine lines[SETTINGS_SHORT_BLOCK_LINES]; } SimSettingsNote;
// The lines of a note reach the end of its text (the spaces between two lines are dropped).
static bool note_whole(const SimSettingsNote* note, const char* text) {
    size_t end = (note->count > 0U) ? (size_t)note->lines[note->count - 1U].start + note->lines[note->count - 1U].len : 0U;
    while(text[end] == ' ') end++;
    return text[end] == '\0';
}
#define SIM_NOTE_X 18
#define SIM_HEAD_X 3 // SETTINGS_HEAD_X: the disclaimer at the head of the list
typedef enum { SimNfcOff } SettingsNfc; // its size is what counts
typedef struct { SettingsNav nav; SettingsValues values; SettingsBlocks blocks; SimSettingsNote head; SimSettingsNote gps_note; SimSettingsNote custom_note; char custom_text[72]; void* accordion; SettingsNfc nfc; bool nfc_text; } SimSettingsModel;
static bool settings_model(SimSettingsModel* m) {
    memset(m, 0, sizeof *m);
    const size_t size = sim_view_model_copy(VIEW_SETTINGS, m, sizeof *m);
    CHECK(size == sizeof *m, "the settings model is %zu bytes, the scenarios read %zu: SimSettingsModel no longer mirrors SettingsModel", size, sizeof *m);
    return size == sizeof *m;
}
static SettingsItem settings_row(const SimSettingsModel* m, int i) {
    SettingsItem rows[SettingsItemCount];
    const uint32_t n = vp_settings_visible_rows(&m->values, rows);
    return (i >= 0 && (uint32_t)i < n) ? rows[i] : SettingsItemCount;
}
static char* settings_ring(void) { static __thread char ring[8][48]; static __thread unsigned next; return ring[next++ % 8U]; }
static int sim_list_count(void) { SimSettingsModel m; if(!settings_model(&m)) return 0; SettingsItem rows[SettingsItemCount]; return (int)vp_settings_visible_rows(&m.values, rows); }
static const char* sim_list_label(int i) { SimSettingsModel m; if(!settings_model(&m)) return ""; return vp_settings_label(settings_row(&m, i), m.values.language); }
// The value of a row in words, as the scenarios compare it: the words the row shows; a switch, which shows no words (its knob is
// its value), reads "On" / "Off" (the words of the language for its two values).
static const char* sim_list_text(int i) {
    SimSettingsModel m; if(!settings_model(&m)) return "";
    const SettingsItem item = settings_row(&m, i);
    if(item == SettingsItemCount) return "";
    if(vp_settings_kind(item) == SettingsKindSwitch) return vp_str(m.values.language, (vp_settings_value_index(&m.values, item) == 1U) ? VpStrOn : VpStrOff);
    char* out = settings_ring();
    const char* text = vp_settings_value_text(&m.values, item, out, 48);
    if(text != out) snprintf(out, 48, "%s", text);
    return out;
}
static int sim_list_value(int i) { SimSettingsModel m; if(!settings_model(&m)) return -1; return vp_settings_value_index(&m.values, settings_row(&m, i)); }
static int sim_list_values(int i) { SimSettingsModel m; if(!settings_model(&m)) return -1; return vp_settings_value_count(&m.values, settings_row(&m, i)); }
static int settings_position(void) { SimSettingsModel m; if(!settings_model(&m)) return -1; uint32_t visible = 0; return (int)vp_settings_nav_position(&m.nav, &m.values, &visible); }
static bool settings_wait(bool (*done)(const SimSettingsModel*, int, int), int a, int b, int ms) {
    const uint32_t t = sim_now_ms();
    do { SimSettingsModel m; if(settings_model(&m) && done(&m, a, b)) return true; usleep(3000); } while(sim_now_ms() - t < (uint32_t)ms);
    return false;
}
static bool at_position(const SimSettingsModel* m, int pos, int unused) { (void)unused; uint32_t v = 0; return (int)vp_settings_nav_position(&m->nav, &m->values, &v) == pos; }
static bool has_value(const SimSettingsModel* m, int row, int idx) { return (int)vp_settings_value_index(&m->values, settings_row(m, row)) == idx; }
// UP / DOWN (short presses: they wrap) until row `pos` is selected, the shorter way round.
static void sim_list_select(int pos) {
    for(int guard = 0; guard < 2 * (int)SettingsItemCount; guard++) {
        const int at = settings_position(), n = sim_list_count();
        if(at == pos || at < 0 || pos < 0 || pos >= n) break;
        const int down = (pos - at + n) % n, up = (at - pos + n) % n;
        sim_tap(down <= up ? KDown : KUp);
        const int expect = (down <= up) ? (at + 1) % n : (at - 1 + n) % n;
        if(!settings_wait(at_position, expect, 0, 800)) { CHECK(false, "the selection did not move to row %d", expect); return; }
    }
    CHECK(settings_position() == pos, "row %d could not be selected (at %d)", pos, settings_position());
}
// The row `i` takes its value `idx`: LEFT / RIGHT one value at a time (OK toggles a two-value row; LEFT clears safe mode).
static void sim_list_set(int i, int idx) {
    sim_list_select(i);
    for(int guard = 0; guard < 64; guard++) {
        const int now = sim_list_value(i);
        if(now == idx || now < 0) break;
        sim_tap(idx > now ? KRight : KLeft);
        const int expect = now + (idx > now ? 1 : -1);
        if(!settings_wait(has_value, i, expect, 1500)) { CHECK(false, "row %d did not take the value %d (it shows %d)", i, expect, sim_list_value(i)); return; }
    }
    CHECK(sim_list_value(i) == idx, "row %d must have the value %d (it has %d)", i, idx, sim_list_value(i));
}
// OK on row `i` (an action runs, the editor opens, a two-value row toggles; on the About row it is one tap of three).
static void sim_list_enter(int i) {
    sim_list_select(i);
    sim_tap(KOk);
    sleep_ms(60);
}
static int row_of(const char* label) {
    for(int i = 0; i < sim_list_count(); i++) if(!strcmp(sim_list_label(i), label)) return i;
    return -1;
}
// The row of `which`, found by the label the app gives it in the language of the world (a wrong label is a missing row).
static int row_of_item(SettingsItem which) { return row_of(vp_settings_label(which, g_lang)); }
static bool wait_view(int id, int ms) {
    uint32_t t = sim_now_ms();
    while(sim_now_ms() - t < (uint32_t)ms) { if(sim_current_view() == id) return true; usleep(5000); }
    return sim_current_view() == id;
}
static void open_settings(void) {
    sim_hold(KOk, 0);
    CHECK(wait_view(VIEW_SETTINGS, 800), "OK long did not open the settings");
}
// A start without keys_page in settings.cfg shows what the keys do, a page for the short presses and one for the long ones: any key
// goes on.
static void close_first_page(void) {
    CHECK(sim_wait_frame_text(T(VpStrKeysShort), 3000), "the first start must show what the keys do");
    sim_tap(KBack);
    CHECK(sim_wait_frame_text(T(VpStrKeysLong), 800), "a key: the long presses");
    sim_tap(KBack);
    CHECK(wait_gone(T(VpStrKeysLong), 800), "a key: the radar");
}
static void close_settings(void) {
    sim_tap(KBack);
    CHECK(wait_view(VIEW_RADAR, 800), "Back in the settings did not return to the radar");
}

// ---- calibration observer: samples the "NN%" of the calibration screen until the screen is gone ----
static int frame_percent(void) {
    SimFrame f;
    if(!sim_get_frame(&f)) return -1;
    for(int i = 0; i < f.nstr; i++) { unsigned p; if(strstr(f.text[i], "noise floor") && sscanf(f.text[i], "%u%%", &p) == 1) return (int)p; }
    return -1;
}
typedef struct { int samples, first, last; bool monotone; int max_jump; uint32_t max_still_ms, t_start, t_end; } CalWatch;
static void watch_calibration(CalWatch* w, uint32_t start_timeout_ms, uint32_t run_timeout_ms) {
    memset(w, 0, sizeof *w); w->monotone = true;
    const uint32_t t0 = sim_now_ms();
    int p, prev = -1;
    while((p = frame_percent()) < 0 && sim_now_ms() - t0 < start_timeout_ms) usleep(5000);
    if(p < 0) return;
    w->t_start = sim_now_ms();
    uint32_t last_change = w->t_start;
    while(p >= 0 && sim_now_ms() - w->t_start < run_timeout_ms) {
        w->samples++;
        if(prev < 0) w->first = p;
        else {
            if(p < prev) w->monotone = false;
            if(p - prev > w->max_jump) w->max_jump = p - prev;
        }
        if(p != prev) {
            const uint32_t still = sim_now_ms() - last_change;
            if(prev >= 0 && still > w->max_still_ms) w->max_still_ms = still;
            last_change = sim_now_ms();
        }
        prev = p; w->last = p;
        usleep(10000);
        p = frame_percent();
    }
    w->t_end = sim_now_ms();
}

// ---- sonar: the recorded pulses ----
#define SONAR_FULL_EXACT "vibro_on,note_a6,delay_50,sound_off,vibro_off"
#define SONAR_HAPTIC_EXACT "vibro_on,delay_50,vibro_off"
#define SINGLE_VIBRO "vibro_on,delay_100,vibro_off" // one short vibration: a report on the screen, the About accordion
static int sonar_times(uint32_t* out, int cap, bool haptic) {
    int n = 0;
    for(int i = 0; i < sim_notification_count && n < cap; i++)
        if(!strcmp(sim_notifications[i].names, haptic ? SONAR_HAPTIC_EXACT : SONAR_FULL_EXACT)) out[n++] = sim_notifications[i].t_ms;
    return n;
}
// The rhythm of a run: the first pulse right at the start, the gaps shrinking from about SONAR_START_INTERVAL_MS
// toward SONAR_END_INTERVAL_MS, nothing after the end.
static void check_sonar_rhythm(const uint32_t* t, int n, uint32_t t_req, uint32_t t_end, int min_pulses, uint32_t first_gap_lo) {
    CHECK(n >= min_pulses, "only %d sonar pulses (>= %d expected)", n, min_pulses);
    if(n < 3) return;
    CHECK(t[0] >= t_req && t[0] - t_req <= 700U, "the first sonar pulse came %d ms after the request", (int)(t[0] - t_req));
    uint32_t g[512]; int gn = n - 1 < 512 ? n - 1 : 512;
    for(int i = 0; i < gn; i++) g[i] = t[i + 1] - t[i];
    CHECK(g[0] >= first_gap_lo && g[0] <= SONAR_START_INTERVAL_MS + 250U, "the first gap is %u ms (%u..%u expected)", g[0], first_gap_lo, (unsigned)SONAR_START_INTERVAL_MS + 250U);
    uint32_t head = 0, tail = 0; int third = gn / 3 > 0 ? gn / 3 : 1;
    for(int i = 0; i < third; i++) { head += g[i]; tail += g[gn - 1 - i]; }
    NOTE("sonar: %d pulses, first gap %u ms, last gap %u ms, mean of the first third %u ms, of the last third %u ms", n, g[0], g[gn - 1], head / (unsigned)third, tail / (unsigned)third);
    CHECK(head / (unsigned)third > tail / (unsigned)third + 100U || gn < 4, "the sonar does not speed up (first third %u ms, last third %u ms)", head / (unsigned)third, tail / (unsigned)third);
    CHECK(g[gn - 1] <= g[0] - 100U, "the last gap (%u ms) is not shorter than the first (%u ms)", g[gn - 1], g[0]);
    int late = 0; for(int i = 0; i < n; i++) if(t[i] > t_end + 150U) late++;
    CHECK(late == 0, "%d sonar pulse(s) after the calibration ended", late);
}

// ---- grid coverage of a calibration, from the tunes the CC1101 model recorded ----
static void check_grid_coverage(int from, int to, int skip_ul_index, const char* what) {
    bool dl[200] = {false}, ul[200] = {false}, pmr[16] = {false};
    int first_dl = -1, first_ul = -1, first_pmr = -1, stray = 0;
    for(int i = from; i < to; i++) {
        const uint32_t f = sim_tunes[i].freq;
        if(f >= 390012500U && f <= 394987500U && (f - 390012500U) % 25000U == 0U) { dl[(f - 390012500U) / 25000U] = true; if(first_dl < 0) first_dl = i; }
        else if(f >= 380012500U && f <= 384987500U && (f - 380012500U) % 25000U == 0U) { ul[(f - 380012500U) / 25000U] = true; if(first_ul < 0) first_ul = i; }
        else if(f >= 446006250U && f <= 446193750U && (f - 446006250U) % 12500U == 0U) { pmr[(f - 446006250U) / 12500U] = true; if(first_pmr < 0) first_pmr = i; }
        else stray++;
    }
    int nd = 0, nu = 0, np = 0;
    for(int i = 0; i < 200; i++) { nd += dl[i]; nu += (ul[i] || i == skip_ul_index); }
    for(int i = 0; i < 16; i++) np += pmr[i];
    CHECK(nd == 200 && nu == 200 && np == 16, "%s: channels measured: downlink %d/200, uplink %d/200, PMR %d/16", what, nd, nu, np);
    CHECK(stray == 0, "%s: %d tunes outside the three grids", what, stray);
    CHECK(first_dl >= 0 && first_ul > first_dl && first_pmr > first_ul, "%s: the phases must run downlink, uplink, PMR (first tunes %d / %d / %d)", what, first_dl, first_ul, first_pmr);
}

static bool on_dl_grid(uint32_t f) { return f >= 390012500U && f <= 394987500U && ((f - 390012500U) % 25000U) == 0; }
static bool on_ul_grid(uint32_t f) { return f >= 380012500U && f <= 384987500U && ((f - 380012500U) % 25000U) == 0; }
static bool on_pmr_grid(uint32_t f) { return f >= 446006250U && f <= 446193750U && ((f - 446006250U) % 12500U) == 0; }
// The scan listens between the channels: midway between two uplinks (or on one), and in the middle of four PMR channels (0 .. 3; -1: not there).
static bool on_ul_look(uint32_t f) { return on_ul_grid(f) || on_ul_grid(f + 12500U); }
static int pmr_look_at(uint32_t f) { return (f >= 446025000U && f <= 446175000U && ((f - 446025000U) % 50000U) == 0) ? (int)((f - 446025000U) / 50000U) : -1; }

#define TETRA_FULL "vibro_on,red_255"
#define TETRA_SILENT "display_backlight_on,red_255"
// The start-up calibration plays the sonar through the notification service (vibro_on + note_a6 + ...): a check that
// the ALERTS used no vibration / note has to leave those pulses out.
#define SONAR_FULL_PREFIX "vibro_on,note_a6"
static int alert_vibrations(void) { return sim_count_notifications("vibro_on") - sim_count_notifications(SONAR_FULL_PREFIX); }
static int alert_notes(void) { return sim_count_notifications("note_") - sim_count_notifications(SONAR_FULL_PREFIX); }
static int alert_sound_offs(void) { return sim_count_notifications("sound_off") - sim_count_notifications(SONAR_FULL_PREFIX); }

// Every start is in HYBRID (the first of the three modes). The scenarios that watch the saved uplinks go one mode to the
// right, to MONITOR_UL ("Tetra"), after the start-up calibration; a RIGHT that is not accepted fails here.
static bool start_in_tetra(int timeout_ms) {
    // The mode is kept in settings.cfg: a restart inside a scenario comes up in the mode it was left in (TETRA), not in Hybrid
    const uint32_t t = sim_now_ms();
    while(!frame_mode(ModeHybrid) && !frame_mode(ModeMonitorUl) && (sim_now_ms() - t < (uint32_t)timeout_ms)) usleep(5000);
    if(frame_mode(ModeMonitorUl)) return true;
    if(!frame_mode(ModeHybrid)) return false;
    sim_tap(KModeNext);
    return wait_mode(ModeMonitorUl, 800);
}
// The stations are discovered by the full calibration only (BACK short on the radar). Starts it and waits for its end.
// (the helpers read the texts of the world's language, so the scenarios built on them run in either world.)
static bool discover_now(int timeout_ms) {
    sim_tap(KBack);
    if(!sim_wait_frame_text(T(VpStrCalibrating), 800)) return false;
    const uint32_t t = sim_now_ms();
    while(frame_has(T(VpStrCalibrating)) && sim_now_ms() - t < (uint32_t)timeout_ms) usleep(50000);
    return !frame_has(T(VpStrCalibrating)) && wait_any_mode(1000);
}
// A start without a usable uplink list runs that full calibration by itself, with no key. Waits for its end; true when the
// start-up run was the full one (never the quick one) and the radar is back in HYBRID.
static bool wait_startup_discovery(int timeout_ms) {
    if(!sim_wait_frame_text(T(VpStrCalibrating), 1500)) return false;
    const uint32_t t = sim_now_ms();
    while(frame_has(T(VpStrCalibrating)) && sim_now_ms() - t < (uint32_t)timeout_ms) usleep(50000);
    return !frame_has(T(VpStrCalibrating)) && wait_any_mode(1000) && // Hybrid, or the mode the last run was left in
           sim_log_contains("Calibration (full) started") && !sim_log_contains("Calibration (quick) started");
}

// ============================================================================
static void s_fresh_start(void) {
    sim_set_carrier(0, 391012500, -70, false, true);
    sim_set_carrier(1, 392512500, -75, false, true);
    app_start();
    CHECK(sim_wait_frame_text("CALIBRATING", 1500), "no calibration screen at start");
    CHECK(!sim_log_contains("uplinks from .tmp"), "nothing to recover on a fresh card");
    // No uplink list on the card: the start-up calibration is the full one, the one BACK short starts. It sweeps the 200
    // downlinks and saves the uplinks of the two carriers without a key press.
    CHECK(sim_log_contains("no usable uplink list: full calibration (discovery)"), "the start without a list must announce the discovery");
    int last_pct = -1; bool grew = false; uint32_t t = sim_now_ms(); SimFrame f;
    while(sim_now_ms() - t < 40000 && frame_has("CALIBRATING")) {
        if(sim_get_frame(&f)) for(int i = 0; i < f.nstr; i++) { int pct; if(strchr(f.text[i], '%') && sscanf(f.text[i], "%d%%", &pct) == 1) { if(pct > last_pct && last_pct >= 0) grew = true; if(pct < last_pct) CHECK(0, "progress went backwards %d -> %d", last_pct, pct); last_pct = pct; } }
        if(frame_has("CALIBRATING") && last_pct == 50) dump_frame("calibrating");
        usleep(30000);
    }
    CHECK(grew && last_pct > 90, "progress did not advance (last %d)", last_pct);
    uint32_t cal_ms = sim_now_ms() - app_started_ms; NOTE("start-up calibration with discovery took ~%u ms", cal_ms);
    CHECK(cal_ms > 4000 && cal_ms < 9500, "unexpected calibration time %u (the full run takes about 7 s)", cal_ms);
    CHECK(sim_log_contains("Calibration (full) started") && !sim_log_contains("Calibration (quick) started"), "the start without a list must run the full calibration, never the quick one");
    CHECK(wait_mode(ModeHybrid, 1500), "every start must be in HYBRID (1.0)");

    char b[8192];
    const char* expect = "381012500\n382512500\n";
    CHECK(wait_cfg_contains("382512500", 2000), "both carriers not discovered by the start-up calibration");
    CHECK(read_cfg(b, sizeof b), "no cfg file");
    char full[512]; snprintf(full, sizeof full, "%s%s", HDR, expect);
    CHECK(strcmp(b, full) == 0, "cfg content mismatch:\n%s", b);
    CHECK(!file_exists("/apps_data/tetra_sniffer/uplink.cfg.tmp"), "tmp file left behind");
    CHECK(wait_uplinks(2, 1000), "UL:2 not shown");
    CHECK(sim_count_notifications("red_255") == 0 && sim_count_notifications("green_255") == 0, "alert during the start or the discovery");
    for(int i = 0; i < sim_tune_count; i++) { uint32_t fr = sim_tunes[i].freq; if(!(on_dl_grid(fr) || on_ul_look(fr) || on_pmr_grid(fr) || pmr_look_at(fr) >= 0)) { CHECK(0, "a tune between the grids: %u", fr); break; } }
    dump_frame("after_discovery");
    CHECK(frame_mode(ModeHybrid), "the start-up discovery must leave the radar in HYBRID");
    CHECK(sim_log_contains("Discovery added 2 uplinks, config saved"), "the start-up discovery must save the list");

    // ---- DOWN: HYBRID -> MONITOR_UL ----
    sim_tap(KModeNext);
    CHECK(wait_mode(ModeMonitorUl, 800), "DOWN did not switch to MONITOR_UL");
    sleep_ms(300); int mark = sim_tune_count; sleep_ms(1200);
    int ul_tunes = 0; bool only = true;
    for(int i = mark; i < sim_tune_count; i++) { uint32_t fr = sim_tunes[i].freq; if(fr != 381012500U && fr != 382512500U) only = false; ul_tunes++; }
    CHECK(only && ul_tunes > 8, "MONITOR_UL tuned something else (%d tunes, only=%d)", ul_tunes, only);
    dump_frame("monitor_ul");

    // ---- first alert ----
    sim_set_carrier(2, 381012500, -72, true, true);
    CHECK(wait_notifs(TETRA_FULL, 1, 3000), "no alert for the uplink burst");
    CHECK(sim_wait_frame_text("TETRA 381.01250", 600), "banner missing");
    dump_frame("alert_tetra");
    CHECK(sim_count_notifications("green_255") == 0, "green LED for a TETRA alert");
    NOTE("alert latency ok; holding the carrier 7.3 s: one transmission is one alert (2.1), no re-alert");
    sleep_ms(7300);
    int n = sim_count_notifications(TETRA_FULL);
    CHECK(n == 1, "2.1: a carrier held 7.3 s is ONE alert, got %d alerts", n);
    CHECK(!frame_has("TETRA 381"), "banner did not expire");

    // ---- release + new alert ----
    // Every pause below lasts 3.5 s: longer than TX_HANG_MS + TX_POST_GUARD_MS (the transmission has ended) and than
    // WATCHDOG_CONTINUITY_MS plus a rotation of the list, so each burst is a NEW transmission and a new run of the watchdog.
    sim_set_carrier(2, 381012500, -72, true, false); sleep_ms(3500);
    sim_set_carrier(2, 381012500, -72, true, true);
    CHECK(wait_notifs(TETRA_FULL, 2, 3000), "no alert after release + new burst (count %d)", sim_count_notifications(TETRA_FULL));

    // ---- mute (OK short): LED + screen, no vibration ----
    sim_set_carrier(2, 381012500, -72, true, false); sleep_ms(3500);
    sim_tap(KOk); CHECK(sim_wait_frame_text("MUTE", 600), "MUTE not shown");
    int full_before = sim_count_notifications(TETRA_FULL);
    sim_set_carrier(2, 381012500, -72, true, true);
    CHECK(wait_notifs(TETRA_SILENT, 1, 3000), "no silent alert while muted");
    CHECK(sim_count_notifications(TETRA_FULL) == full_before, "vibration while muted");
    CHECK(alert_vibrations() == full_before, "vibro_on in a muted alert");
    sim_tap(KOk); CHECK(wait_gone("MUTE", 800), "MUTE not cleared");

    // ---- stealth (DOWN long) ----
    sim_set_carrier(2, 381012500, -72, true, false); sleep_ms(1800);
    sim_hold(KHoldStealth, 3);
    CHECK(sim_wait_frame_text("STEALTH", 600), "STEALTH not shown");
    CHECK(sim_count_notifications_exact("display_backlight_off") == 1, "backlight not switched off");
    CHECK(wait_mode(ModeMonitorUl, 300), "DOWN long must not change the mode");
    int before = sim_notification_count;
    sim_set_carrier(2, 381012500, -72, true, true); sleep_ms(2500);
    CHECK(sim_notification_count == before, "notification during stealth (%d new)", sim_notification_count - before);
    CHECK(sim_wait_frame_text("TETRA 381", 100) || true, "(banner may be visible, harmless)");
    sim_set_carrier(2, 381012500, -72, true, false); sleep_ms(1000);
    sim_hold(KHoldStealth, 0);
    CHECK(wait_gone("STEALTH", 800), "STEALTH not cleared");
    CHECK(sim_count_notifications_exact("display_backlight_on") == 1, "backlight not restored");

    CHECK(alert_notes() == 0 && alert_sound_offs() == 0 && sim_speaker_events == 0, "the buzzer was used by a signal below the siren threshold");
    app_quit("fresh_start");
}

static void s_existing_list(void) {
    write_cfg("# my own comment\nVPL3\n380012500\n381012500\n  382512500  \nnot-a-number\n380012501\n381012500\n");
    sim_set_carrier(0, 391012500, -70, false, true); // downlink present, but the app must not scan it
    app_start();
    CHECK(sim_wait_frame_text("CALIBRATING", 1500), "no calibration at start");
    CHECK(start_in_tetra(6000), "must start in HYBRID (1.0), then RIGHT reaches MONITOR_UL");
    CHECK(wait_uplinks(3, 500), "3 valid uplinks expected (2 bad lines skipped, 1 duplicate)");
    // A saved list: the start-up calibration is the quick one; the discovery is not repeated at every start.
    CHECK(sim_log_contains("Calibration (quick) started") && !sim_log_contains("Calibration (full) started"), "a start with a saved list must run the quick calibration only, no discovery");
    sleep_ms(600);
    bool dl_scan = false;
    for(int i = 0; i < sim_tune_count; i++) if(sim_tunes[i].t_ms > app_started_ms + 3500 && on_dl_grid(sim_tunes[i].freq)) dl_scan = true;
    CHECK(!dl_scan, "downlink scanned in MONITOR_UL");
    char b[1024]; CHECK(read_cfg(b, sizeof b) && strstr(b, "not-a-number"), "a user-edited cfg must not be rewritten without a change");
    hold_level(KHoldLess, 2); sim_tap(KOlder); sim_tap(KNewer); // the level is a line of settings.cfg: the list must stay as the user wrote it
    sleep_ms(300);
    CHECK(read_cfg(b, sizeof b) && strstr(b, "not-a-number"), "the keys of the radar rewrote the cfg");
    app_quit("existing_list");
}

// A garbage file (no magic) is no list: the start runs the discovery, and the station it finds replaces the garbage.
static void s_corrupt_cfg(void) {
    write_cfg("this is garbage\n380012500\n");
    sim_set_carrier(0, 391012500, -70, false, true);
    app_start();
    CHECK(wait_startup_discovery(40000), "a garbage file is no list: the start must run the full calibration and end in HYBRID");
    CHECK(wait_uplinks(1, 8000), "the station on the air must be discovered (the garbage line 380012500 is not a list)"); // the radar shows "UL n/N" only while an uplink is measured: one HYBRID round is up to about 4 s
    char b[512], want[256]; snprintf(want, sizeof want, "%s381012500\n", HDR);
    CHECK(wait_cfg_contains("381012500", 2000) && read_cfg(b, sizeof b) && strcmp(b, want) == 0, "the discovered list must replace the garbage file:\n%s", b);
    app_quit("corrupt_cfg");
}

static void s_pmr_hybrid(void) {
    write_cfg("VPL3\n380012500\n381012500\n382512500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "every start must be in HYBRID (1.0)");
    sleep_ms(300); int mark = sim_tune_count; sleep_ms(1500);
    int ul = 0, pmr = 0, frames = 0, in_frame = 0, last = -1; bool twice = false; uint32_t pmr_seen = 0;
    for(int i = mark; i < sim_tune_count; i++) {
        const uint32_t fr = sim_tunes[i].freq; const int look = pmr_look_at(fr), kind = (look >= 0) ? 1 : (on_ul_look(fr) ? 0 : 2);
        CHECK(kind != 2, "HYBRID tuned an unexpected frequency %u", fr);
        if(kind == 0) { ul++; in_frame++; }
        else { pmr++; pmr_seen |= 1U << look; if(last == 1) twice = true; if(in_frame >= 2 * (int)TURNS) frames++; in_frame = 0; }
        last = kind;
    }
    NOTE("HYBRID: %d uplink tunes, %d PMR tunes, %d whole frames, the four PMR looks seen: mask %x", ul, pmr, frames, pmr_seen);
    CHECK(ul > 40 && pmr > 5 && !twice && frames >= pmr - 1, "HYBRID: two uplink looks take turns for a frame, then one look at PMR446");
    CHECK(pmr_seen == 0xFU, "every PMR look must be visited (mask %x)", pmr_seen);
    dump_frame("hybrid");

    sim_set_carrier(3, 446056250, -65, false, true); // PMR channel 5
    CHECK(wait_notifs("green_255", 1, 4000), "no PMR alert in HYBRID");
    CHECK(sim_wait_frame_text("PMR 446.05625", 600), "the banner names channel 5, whichever of its four the look was tuned between");
    CHECK(sim_count_notifications("red_255") == 0, "red LED for a PMR alert");
    // The look beside its own hears channel 5 on its edge, 7 dB weaker. When that one is first, the lights come without the roger beep, and
    // once more with it as soon as the scan is at the right look.
    CHECK(sim_count_notifications("vibro_on,green_255") >= 1 && sim_count_notifications("vibro_on,green_255") <= 2, "the PMR alert, and at most its beep after it (%d)", sim_count_notifications("vibro_on,green_255"));
    CHECK(alert_notes() == 0 && sim_count_notifications("delay_250,delay_100,delay_50") == 0, "the siren must never play for PMR, even at the threshold level (-65 dBm): its sound there is the roger beep (scenario roger_pmr)");
    dump_frame("alert_pmr");
    sleep_ms(1500);

    sim_tap(KModeNext); CHECK(wait_mode(ModeMonitorUl, 800), "DOWN on HYBRID -> MONITOR_UL (Tetra)");
    sim_tap(KModeNext); CHECK(wait_mode(ModePmr, 800), "DOWN on MONITOR_UL -> PMR");
    sleep_ms(300); mark = sim_tune_count; const int reads_mark = __atomic_load_n(&sim_rssi_reads, __ATOMIC_SEQ_CST); sleep_ms(1200);
    const int pmr_reads = __atomic_load_n(&sim_rssi_reads, __ATOMIC_SEQ_CST) - reads_mark;
    bool only_pmr = true; for(int i = mark; i < sim_tune_count; i++) if(pmr_look_at(sim_tunes[i].freq) < 0) only_pmr = false;
    CHECK(only_pmr, "PMR mode tuned a non-PMR frequency");
    // The PMR window is 6 ms: a look takes 9 ticks with its tune and the settling, so a regression of the window shows as a visit rate far
    // below this bound.
    const int pmr_visits = sim_tune_count - mark;
    NOTE("PMR mode: %d channel visits in 1200 ms (%d per second)", pmr_visits, pmr_visits * 1000 / 1200);
    CHECK(pmr_visits >= 90, "PMR mode made only %d channel visits in 1.2 s (133 expected with the 6 ms window, 90 on a busy host)", pmr_visits);
    // One RSSI sample per kernel tick (furi_delay_tick): a 6 ms window holds 6 samples. The model's furi_delay_ms() lasts n + 1
    // ticks like the firmware's, so sampling with furi_delay_ms(1) would show here as 3 samples per window.
    NOTE("PMR mode: %d RSSI samples in %d windows (%d.%d per window)", pmr_reads, pmr_visits, pmr_reads / (pmr_visits ? pmr_visits : 1), (pmr_reads * 10 / (pmr_visits ? pmr_visits : 1)) % 10);
    // On a busy host a window loses some of them (the app fills the gap with the next one), but never half.
    CHECK(2 * pmr_reads >= 7 * pmr_visits, "a 6 ms PMR window must hold a sample per millisecond (%d samples in %d windows)", pmr_reads, pmr_visits);
    CHECK(sim_wait_frame_text("CH ", 300), "channel indicator missing");
    dump_frame("pmr");
    // No wrap: DOWN on the last mode stays there, UP walks back, UP on the first mode stays there.
    // The walkie-talkie goes silent first: heard again after a change of the mode it is a new alert, and its banner hides the name of the mode.
    sim_set_carrier(3, 446056250, -65, false, false); sleep_ms(3000);
    sim_tap(KModeNext); sleep_ms(400); CHECK(frame_mode(ModePmr), "DOWN on PMR (the last mode) must do nothing");
    sim_tap(KModePrev); CHECK(wait_mode(ModeMonitorUl, 800), "UP on PMR -> MONITOR_UL");
    sim_tap(KModePrev); CHECK(wait_mode(ModeHybrid, 800), "UP on MONITOR_UL -> HYBRID");
    sim_tap(KModePrev); sleep_ms(400); CHECK(frame_mode(ModeHybrid), "UP on HYBRID (the first mode) must do nothing");
    for(int i = 0; i < 6; i++) sim_tap(KModeNext);
    CHECK(wait_mode(ModePmr, 800), "six DOWN presses must end on PMR");
    sleep_ms(300); CHECK(frame_mode(ModePmr), "six DOWN presses must stay on PMR, never back on HYBRID");
    for(int i = 0; i < 6; i++) sim_tap(KModePrev);
    CHECK(wait_mode(ModeHybrid, 800), "six UP presses must end on HYBRID");
    sleep_ms(300); CHECK(frame_mode(ModeHybrid), "six UP presses must stay on HYBRID, never on PMR");
    app_quit("pmr_hybrid");
}

// BACK short on the radar = a complete recalibration: all 200 downlink, all 200 uplink and all 16 PMR channels, the
// discovery in between, a progress bar that covers every phase, a sonar that speeds up with it, the saved list
// extended (never cleared), the mode of the owner resumed, and one request only however many times the key is pressed while it runs.
static void s_full_calibration(void) {
    write_cfg("VPL3\n383012500\n"); // one saved uplink (grid index 120): it must survive the run
    app_start();
    CHECK(start_in_tetra(7000), "start");
    CHECK(wait_uplinks(1, 500), "the saved uplink must be loaded");
    sim_set_carrier(0, 391012500, -70, false, true);
    sim_set_carrier(1, 392512500, -75, false, true);
    sim_set_carrier(2, 394987500, -72, false, true); // last downlink channel (edge case)
    sim_set_carrier(3, 390012500, -72, false, true); // first downlink channel (edge case)
    sleep_ms(400);
    CHECK(wait_uplinks(1, 300), "monitor must not discover anything");
    const int mark = sim_tune_count;
    sim_clear_notifications(); // forget the start-up sonar
    const uint32_t t_req = sim_now_ms();
    sim_tap(KBack); // BACK short: one request
    CHECK(sim_wait_frame_text("CALIBRATING", 800), "BACK short did not start the calibration");
    CHECK(sim_current_view() == VIEW_RADAR, "BACK short left the radar view");
    dump_frame("calibrating_full");
    // everything below is ignored while the run is busy, a second BACK short included
    sim_tap(KLeft); sim_tap(KRight); sim_hold(KOk, 0); sim_tap(KBack); sim_tap(KBack); sim_hold(KRight, 0); sim_hold(KLeft, 0); sim_tap(KUp); sim_tap(KDown);
    CalWatch w; watch_calibration(&w, 800, 60000);
    const uint32_t took = w.t_end - t_req;
    NOTE("full calibration + discovery took %u ms; %d samples; progress %d -> %d, largest jump %d, longest still %u ms", took, w.samples, w.first, w.last, w.max_jump, w.max_still_ms);
    CHECK(took <= 9500U, "nothing is watched while it runs: %u ms are too long", took);
    CHECK(w.samples > 100, "the progress screen was sampled only %d times", w.samples);
    CHECK(w.monotone, "the progress went backwards");
    CHECK(w.first <= 5 && w.last >= 95, "the progress must start near 0 and end near 100 (%d -> %d)", w.first, w.last);
    CHECK(w.max_jump <= 8, "the progress jumped by %d in one step (a phase is not counted)", w.max_jump);
    CHECK(w.max_still_ms <= 1500U, "the progress stood still for %u ms", w.max_still_ms);
    CHECK(wait_mode(ModeMonitorUl, 1000), "mode changed during calibration, or no radar view after it");
    CHECK(sim_current_view() == VIEW_RADAR, "the app left the radar view");
    CHECK(wait_uplinks(5, 800), "1 saved + 4 discovered uplinks expected");
    const int end_mark = sim_tune_count;
    check_grid_coverage(mark, end_mark, 120, "full calibration");
    CHECK(sim_count_tunes_in(390037500U, 390037500U) == 1, "one run only: the second downlink channel was measured %d times", sim_count_tunes_in(390037500U, 390037500U));
    CHECK(sim_speaker_events == 0, "the sonar must use the notification service, not the speaker");
    uint32_t pulses[512]; const int n = sonar_times(pulses, 512, false);
    check_sonar_rhythm(pulses, n, t_req, w.t_end, 15, 700U);
    sleep_ms(1500);
    CHECK(sonar_times(pulses, 512, false) == n && sim_count_notifications(SONAR_HAPTIC_EXACT) == 0, "sonar pulses went on after the calibration (or in the wrong form)");
    CHECK(!frame_has("CALIBRATING"), "a second calibration started by itself");
    char b[2048];
    CHECK(wait_cfg_contains("384987500", 2000), "edge uplink missing");
    CHECK(read_cfg(b, sizeof b), "no file");
    CHECK(strstr(b, "380012500") && strstr(b, "381012500") && strstr(b, "382512500") && strstr(b, "384987500") && strstr(b, "383012500"), "cfg content wrong (the saved uplink must stay, the new ones are added):\n%s", b);
    CHECK(strncmp(b, HDR, strlen(HDR)) == 0, "the file format must stay VPL3 (header, then one frequency per line):\n%s", b);
    // noise floors visible in the settings list
    open_settings();
    const int nd = row_of_item(SettingsItemNoiseDl), nu = row_of_item(SettingsItemNoiseUl), np = row_of_item(SettingsItemNoisePmr);
    CHECK(nd >= 0 && nu == nd + 1 && np == nd + 2, "noise rows missing");
    int dl = atoi(sim_list_text(nd)), ul = atoi(sim_list_text(nu)), pmr = atoi(sim_list_text(np));
    NOTE("noise rows: DL %s / UL %s / PMR %s", sim_list_text(nd), sim_list_text(nu), sim_list_text(np));
    CHECK(dl >= -106 && dl <= -99 && ul >= -106 && ul <= -99 && pmr >= -106 && pmr <= -99, "noise floors off: %d/%d/%d (true noise peak ~ -101.5)", dl, ul, pmr);
    app_quit("full_calibration");
}

// The key map of the radar around the calibration: BACK short is the request and never navigation, BACK long
// leaves the app (also while a calibration runs), and in the settings BACK only navigates.
static void s_back_keys(void) {
    write_cfg("VPL3\n383012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    // settings: BACK short and BACK long both return to the radar, neither starts a calibration
    open_settings(); close_settings();
    sleep_ms(300); CHECK(!frame_has("CALIBRATING"), "BACK short in the settings started a calibration");
    open_settings(); sim_hold(KBack, 2);
    CHECK(wait_view(VIEW_RADAR, 800), "BACK long in the settings must navigate back to the radar");
    sleep_ms(500); CHECK(!frame_has("CALIBRATING") && sim_current_view() == VIEW_RADAR, "BACK long in the settings started a calibration");
    sim_clear_notifications();
    const int dl0_before = sim_count_tunes_in(390012500U, 390012500U); // the start-up calibration measured it once
    sim_tap(KBack);
    CHECK(sim_wait_frame_text("CALIBRATING", 800), "BACK short did not start the calibration");
    CHECK(sim_wait_frame_text("noise floor", 300), "the calibration screen is missing");
    // BACK short while it runs: swallowed (nothing is queued), the screen stays
    sim_tap(KBack); sim_tap(KBack); sleep_ms(400);
    CHECK(frame_has("CALIBRATING") && sim_current_view() == VIEW_RADAR, "BACK short during the calibration must be ignored");
    // BACK long while it runs still leaves the app, promptly (app_quit measures the exit time and the cleanup)
    app_quit("back_keys");
    CHECK(sim_count_tunes_in(390012500U, 390012500U) == dl0_before + 1, "one full calibration expected, the first downlink channel was measured %d times in it", sim_count_tunes_in(390012500U, 390012500U) - dl0_before);
}

static void s_settings(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    open_settings();
    // Read Reports and its NFC switch, then 26 rows in five groups: the radar, the alerts and the sound, the actions, the log / system / language, the read-only rows
    CHECK(sim_list_count() == 28, "28 rows expected, got %d", sim_list_count());
    {   // every row in the order of the enum, with its English label (Title Case but the brand) and the number of its values
        static const struct { const char* label; int values; } want[] = {
            {"Read Reports", 1}, {"NFC Report", 2}, {"Mode", 3}, {"Threshold", 2}, {"Sensitivity", 18}, {"Manual Level", 31}, {"Antenna", 1}, {"Auto Scan", 4}, {"Auto Calib.", 7},
            {"Mute Alerts", 2}, {"Stealth Mode", 2}, {"Siren Volume", 4}, {"Custom", 2}, {"Custom File", 1},
            {"Quick Calibration", 1}, {"Full Calibration", 1}, {"Clear Uplink List", 1}, {"Clear Reports", 1},
            {"CSV Log", 2}, {"GPS", 2}, {"Debug Trace", 2}, {"Safe Mode", 2}, {"Language", 14}, {"Reset Settings", 1},
            {"Noise DL", 1}, {"Noise UL", 1}, {"Noise PMR", 1}, {"By Ciocanul lui Calin", 1}};
        for(int i = 0; i < 28 && i < sim_list_count(); i++)
            CHECK(!strcmp(sim_list_label(i), want[i].label) && sim_list_values(i) == want[i].values, "row %d must be '%s' with %d values ('%s' / %d)", i, want[i].label, want[i].values, sim_list_label(i), sim_list_values(i));
    }
    {   // the switch of the session log opens group 4, On by default; Shake to Mute is gone
        const int log = row_of_item(SettingsItemCsvLog);
        CHECK(log >= 0 && row_of_item(SettingsItemClearReports) + 1 == log, "2.2: 'CSV Log' follows 'Clear Reports'");
        CHECK(log >= 0 && sim_list_values(log) == 2 && !strcmp(sim_list_text(log), "On"), "'CSV Log' must be a switch, On by default ('%s')", log >= 0 ? sim_list_text(log) : "-");
        bool any_shake = false;
        for(int i = 0; i < sim_list_count(); i++) any_shake = any_shake || strstr(sim_list_label(i), "Shake") != NULL;
        CHECK(!any_shake, "2.0: no 'Shake to Mute' row");
    }
    {   // the read-only rows close the list (the noise floors, then the About accordion, the LAST row); the antenna is in group 1
        const int n = sim_list_count();
        CHECK(!strcmp(sim_list_label(n - 4), "Noise DL") && !strcmp(sim_list_label(n - 2), "Noise PMR"), "the noise rows must come right before the About row");
        const char* expected_antenna = vp_lang_antenna(g_lang, sim_ext.present ? VpRadioExternal : VpRadioInternal);
        const int ant = row_of_item(SettingsItemAntenna);
        CHECK(ant == 6 && !strcmp(sim_list_label(ant), "Antenna") && sim_list_values(ant) == 1 && !strcmp(sim_list_text(ant), expected_antenna), "the antenna row must read '%s' and have a single value (got '%s' / %d)", expected_antenna, ant >= 0 ? sim_list_text(ant) : "-", ant >= 0 ? sim_list_values(ant) : -1);
        CHECK(!strcmp(sim_list_label(n - 5), "Reset Settings") && sim_list_values(n - 5) == 1 && !strcmp(sim_list_text(n - 5), ""), "2.2: Reset Settings closes group 4, a button at rest");
        const int dbg = row_of_item(SettingsItemDebug), safe = row_of_item(SettingsItemSafeMode), lang = row_of_item(SettingsItemLanguage);
        CHECK(dbg >= 0 && !strcmp(sim_list_text(dbg), "Off"), "2.0: the debug trace is off by default");
        CHECK(safe == dbg + 1 && !strcmp(sim_list_text(safe), "Off"), "the Safe Mode row must read 'Off' on a clean card ('%s')", safe >= 0 ? sim_list_text(safe) : "-");
        CHECK(lang == safe + 1 && sim_list_values(lang) == 14 && sim_list_value(lang) == 0 && !strcmp(sim_list_text(lang), "English"), "the Language row must be on EN ('%s' / %d)", lang >= 0 ? sim_list_text(lang) : "-", sim_list_value(lang));
        CHECK(!strcmp(sim_list_label(n - 1), "By Ciocanul lui Calin") && sim_list_values(n - 1) == 1, "2.1: the About accordion must be the LAST row");
        CHECK(!strcmp(sim_list_label(7), "Auto Scan") && !strcmp(sim_list_text(7), "Off"), "Auto Scan in group 1, Off by default");
        CHECK(!strcmp(sim_list_label(8), "Auto Calib.") && !strcmp(sim_list_text(8), "Off"), "2.2: Auto Calibration follows Auto Scan, Off by default");
    }
    for(int i = 0; i < sim_list_count(); i++) NOTE("row %2d  %-22s values=%2d idx=%2d text=\"%s\"", i, sim_list_label(i), sim_list_values(i), sim_list_value(i), sim_list_text(i));
    const int mode_row = row_of_item(SettingsItemMode), thr_row = row_of_item(SettingsItemThreshold), sens_row = row_of_item(SettingsItemSensitivity), man_row = row_of_item(SettingsItemManual);
    CHECK(mode_row == 2 && thr_row == 3 && sens_row == 4 && man_row == 5, "the rows of the radar's settings: %d %d %d %d", mode_row, thr_row, sens_row, man_row);
    CHECK(sim_list_value(mode_row) == 1 && !strcmp(sim_list_text(mode_row), "TETRA"), "mode row not synced");
    CHECK(!strcmp(sim_list_text(thr_row), "Auto") && sim_list_value(sens_row) == 14 && !strcmp(sim_list_text(sens_row), "+6 dB"), "sensitivity rows not synced");
    CHECK(sim_list_value(man_row) == 10 && !strcmp(sim_list_text(man_row), "-80"), "manual row not synced");
    sleep_ms(200);
    SimFrame f; CHECK(sim_get_frame(&f) && f.violations == 0, "settings frame violates the screen: %s", f.violation_text);
    dump_frame("settings");

    // The Mode row: three values in the order of the radar; LEFT / RIGHT stop at both ends (no wrap).
    CHECK(sim_list_values(mode_row) == 3, "the Mode row must have 3 values (got %d)", sim_list_values(mode_row));
    sim_list_set(mode_row, 2); CHECK(!strcmp(sim_list_text(mode_row), "PMR"), "value 2 of the Mode row must be PMR ('%s')", sim_list_text(mode_row));
    sim_tap(KRight); sleep_ms(150); CHECK(sim_list_value(mode_row) == 2, "RIGHT on the last mode must do nothing");
    sim_list_set(mode_row, 1); CHECK(!strcmp(sim_list_text(mode_row), "TETRA"), "value 1 of the Mode row must be TETRA ('%s')", sim_list_text(mode_row));
    sim_list_set(mode_row, 0); // HYBRID
    sim_list_set(thr_row, 1); // manual threshold
    sim_list_set(man_row, 20); // -70 dBm
    const int mute = row_of_item(SettingsItemMute);
    sim_list_set(mute, 1);
    CHECK(!strcmp(sim_list_text(mode_row), "Hybrid") && !strcmp(sim_list_text(thr_row), "Manual") && !strcmp(sim_list_text(man_row), "-70") && !strcmp(sim_list_text(mute), "On"), "texts not updated");
    // OK toggles a switch and a two-value row
    sim_list_enter(mute); CHECK(settings_wait(has_value, mute, 0, 800), "OK on Mute Alerts must switch it off");
    sim_list_enter(mute); CHECK(settings_wait(has_value, mute, 1, 800), "OK on Mute Alerts must switch it on again");
    // Back in the settings returns to the radar, it does not quit
    sim_tap(KBack);
    uint32_t t = sim_now_ms(); while(sim_current_view() != 0 && sim_now_ms() - t < 800) usleep(10000);
    CHECK(sim_current_view() == 0, "Back in the settings must return to the radar");
    CHECK(wait_mode(ModeHybrid, 600), "mode from the settings not applied");
    CHECK(sim_wait_frame_text("Manual -70", 600), "manual threshold not applied");
    CHECK(sim_wait_frame_text("MUTE", 600), "mute from the settings not applied");
    dump_frame("radar_manual");
    // LEFT / RIGHT adjust the MANUAL level while in manual mode: RIGHT = more sensitive = lower dBm
    hold_level(KHoldMore, 2); CHECK(sim_wait_frame_text("Manual -72", 600), "RIGHT held in manual mode must lower the threshold");
    hold_level(KHoldLess, 1); CHECK(sim_wait_frame_text("Manual -71", 600), "LEFT held in manual mode must raise the threshold");
    hold_level(KHoldLess, 40); CHECK(sim_wait_frame_text("Manual -60", 800), "manual threshold must stop at -60");
    hold_level(KHoldMore, 40); CHECK(sim_wait_frame_text("Manual -90", 1000), "manual threshold must stop at -90");
    // back to auto: sensitivity keys
    open_settings();
    CHECK(settings_wait(has_value, thr_row, 1, 800) && settings_wait(has_value, man_row, 0, 800), "the settings must show the radar's changes (idx %d / %d)", sim_list_value(thr_row), sim_list_value(man_row));
    sim_list_set(thr_row, 0);
    close_settings();
    CHECK(sim_wait_frame_text("Sens 14", 600), "auto sensitivity must still be 14");
    hold_level(KHoldMore, 30); CHECK(sim_wait_frame_text("Sens 17", 1000), "sensitivity must stop at 17");
    hold_level(KHoldLess, 30); CHECK(sim_wait_frame_text("Sens 0", 1000), "sensitivity must stop at 0");

    // action rows
    open_settings();
    sim_list_enter(row_of_item(SettingsItemCalibrateQuick));
    t = sim_now_ms(); while(sim_current_view() != 0 && sim_now_ms() - t < 800) usleep(10000);
    CHECK(sim_current_view() == 0, "calibration row must return to the radar");
    CHECK(sim_wait_frame_text("CALIBRATING", 800), "quick calibration not started from the settings");
    uint32_t t3 = sim_now_ms(); while(frame_has("CALIBRATING") && sim_now_ms() - t3 < 9000) usleep(50000);
    CHECK(wait_mode(ModeHybrid, 500), "mode lost");
    open_settings();
    sim_list_enter(row_of_item(SettingsItemClearList));
    t = sim_now_ms(); while(sim_current_view() != 0 && sim_now_ms() - t < 800) usleep(10000);
    sleep_ms(300); CHECK(frame_mode(ModeHybrid), "clearing the list must keep the mode (1.0: there is no discovery mode)");
    CHECK(wait_uplinks(0, 500), "list not cleared");
    CHECK(!file_exists("/apps_data/tetra_sniffer/uplink.cfg"), "cfg not deleted");
    // stealth from the settings
    open_settings();
    const int stealth = row_of_item(SettingsItemStealth);
    sim_list_set(stealth, 1); CHECK(sim_count_notifications_exact("display_backlight_off") == 1, "stealth from the settings: backlight");
    sim_list_set(stealth, 0); CHECK(sim_count_notifications_exact("display_backlight_on") >= 1, "stealth off from the settings: backlight");
    sim_list_set(stealth, 1);
    // Back from the settings, then quit while still in stealth: the backlight must be restored on exit
    close_settings();
    int on_before = sim_count_notifications_exact("display_backlight_on");
    app_quit("settings");
    CHECK(sim_count_notifications_exact("display_backlight_on") == on_before + 1, "backlight not restored when quitting in stealth");
}

// No list: the start-up calibration is the full one (about 7 s). BACK long inside it leaves at once.
static void s_quit_in_calibration(void) {
    app_start();
    CHECK(sim_wait_frame_text("CALIBRATING", 1000), "calibrating");
    sleep_ms(700);
    app_quit("quit_in_calibration"); // must not wait for the end of the calibration
    CHECK(sim_log_contains("Calibration (full) started") && !sim_log_contains("Discovery added"), "the start-up run must be the full one, and nothing is saved when it is cut short");
}

static void s_storage_failures(void) {
    sim_set_carrier(0, 391012500, -70, false, true);
    app_start();
    sim_fail_rename = 1; // set while the start-up discovery (no list: the full calibration) still measures: its save fails
    CHECK(wait_startup_discovery(40000), "the start-up discovery did not end");
    CHECK(wait_uplinks(1, 1000), "discovery must still work in RAM when the save fails");
    sleep_ms(300);
    CHECK(sim_log_contains("NOT saved"), "failed save not logged");
    CHECK(!file_exists("/apps_data/tetra_sniffer/uplink.cfg"), "cfg must not exist after a failed rename");
    // No uplink.cfg and a complete temporary file: that file is the only copy on the card, so it stays.
    char b[1024];
    CHECK(file_exists("/apps_data/tetra_sniffer/uplink.cfg.tmp"), "complete tmp must be kept when uplink.cfg does not exist");
    CHECK(read_named("/apps_data/tetra_sniffer/uplink.cfg.tmp", b, sizeof b) && strstr(b, "381012500"), "kept tmp must hold the list:\n%s", b);
    CHECK(sim_log_contains("Rename failed:") && sim_log_contains("uplink.cfg.tmp kept"), "kept tmp not logged");
    sim_fail_rename = 0; sim_log_errors = 0;
    sim_set_carrier(1, 392512500, -70, false, true);
    CHECK(discover_now(40000), "the second full calibration did not end");
    CHECK(wait_cfg_contains("382512500", 2000), "second discovery must save the whole list");
    read_cfg(b, sizeof b);
    CHECK(strstr(b, "381012500") && strstr(b, "382512500"), "the first (unsaved) entry must be in the next save:\n%s", b);
    CHECK(!file_exists("/apps_data/tetra_sniffer/uplink.cfg.tmp"), "tmp must be gone after a successful save");

    // uplink.cfg exists and the rename fails: the temporary file is redundant and is removed, the old list stays.
    sim_fail_rename = 1; sim_set_carrier(3, 394012500, -70, false, true);
    CHECK(discover_now(40000), "the third full calibration did not end");
    CHECK(wait_uplinks(3, 1000), "fourth discovery (rename failing) in RAM");
    sleep_ms(300); sim_fail_rename = 0;
    CHECK(!file_exists("/apps_data/tetra_sniffer/uplink.cfg.tmp"), "redundant tmp must be removed when uplink.cfg exists");
    read_cfg(b, sizeof b); CHECK(strstr(b, "381012500") && strstr(b, "382512500") && !strstr(b, "384012500"), "failed rename must leave the old cfg untouched:\n%s", b);

    sim_fail_write = 1; sim_set_carrier(2, 393012500, -70, false, true);
    CHECK(discover_now(40000), "the fourth full calibration did not end");
    CHECK(wait_uplinks(4, 1000), "fifth discovery in RAM");
    sleep_ms(200); sim_fail_write = 0;
    CHECK(!file_exists("/apps_data/tetra_sniffer/uplink.cfg.tmp"), "tmp file must be removed after a failed write");
    read_cfg(b, sizeof b); CHECK(!strstr(b, "383012500"), "failed write must not corrupt / change the cfg");
    app_quit("storage_failures");
}

// The state a power loss leaves inside storage_common_rename(), which deletes the old
// destination first: no uplink.cfg, a complete uplink.cfg.tmp. The app must start with that
// list and put it back into uplink.cfg.
static void s_power_cut_recovery(void) {
    char text[256]; snprintf(text, sizeof text, "%s381012500\n382512500\n384987500\n", HDR);
    write_tmp(text);
    CHECK(!file_exists("/apps_data/tetra_sniffer/uplink.cfg"), "precondition: no uplink.cfg");
    app_start();
    CHECK(start_in_tetra(7000), "a recovered list must start MONITOR_UL");
    CHECK(wait_uplinks(3, 500), "3 uplinks expected from the temporary file");
    CHECK(sim_log_contains("3 uplinks from .tmp (moved back to uplink.cfg)"), "recovery not logged");
    CHECK(file_exists("/apps_data/tetra_sniffer/uplink.cfg"), "uplink.cfg must be restored");
    CHECK(!file_exists("/apps_data/tetra_sniffer/uplink.cfg.tmp"), "tmp must be moved, not copied");
    char b[512]; CHECK(read_cfg(b, sizeof b) && strcmp(b, text) == 0, "restored file differs from the temporary file:\n%s", b);
    app_quit("power_cut_recovery");
}

// A temporary file next to a good uplink.cfg is an unfinished write: ignored and left alone
// until the next save; the settings row "Clear uplink list" deletes both files (a stale temporary file must not
// bring a deleted list back).
static void s_stale_tmp_ignored(void) {
    char good[256]; snprintf(good, sizeof good, "%s381012500\n", HDR);
    write_cfg(good);
    char other[256]; snprintf(other, sizeof other, "%s382512500\n383012500\n384987500\n", HDR);
    write_tmp(other);
    app_start();
    CHECK(start_in_tetra(7000), "start");
    CHECK(wait_uplinks(1, 500), "uplink.cfg must win over the temporary file");
    CHECK(!sim_log_contains("uplinks from .tmp"), "no recovery expected next to a good uplink.cfg");
    char b[512]; CHECK(read_cfg(b, sizeof b) && strcmp(b, good) == 0, "uplink.cfg must be untouched:\n%s", b);
    CHECK(file_exists("/apps_data/tetra_sniffer/uplink.cfg.tmp"), "the stale tmp is left alone at start");
    open_settings(); sim_list_enter(row_of_item(SettingsItemClearList));
    CHECK(wait_view(VIEW_RADAR, 800), "the clear row must return to the radar");
    sleep_ms(300); CHECK(frame_mode(ModeMonitorUl) && wait_uplinks(0, 800), "clearing the list must keep the mode and empty the list");
    CHECK(!file_exists("/apps_data/tetra_sniffer/uplink.cfg") && !file_exists("/apps_data/tetra_sniffer/uplink.cfg.tmp"), "clearing the list must delete both files");
    app_quit("stale_tmp_ignored");
    // restart: nothing comes back. No list, so the start runs the discovery; no station is on the air, nothing is found.
    sim_log_clear(); // the log of the first run (its quick calibration) must not answer for the second one
    app_start();
    CHECK(wait_startup_discovery(40000), "after the delete the start must run the discovery and end in the mode it was left in");
    CHECK(frame_mode(ModeMonitorUl), "2.1: ... TETRA, kept in settings.cfg");
    CHECK(wait_uplinks(0, 500), "deleted list must stay deleted");
    CHECK(!file_exists("/apps_data/tetra_sniffer/uplink.cfg") && !file_exists("/apps_data/tetra_sniffer/uplink.cfg.tmp"), "a discovery that found nothing must not write a file");
    app_quit("stale_tmp_ignored (restart)");
}

// Neither file is usable: no list, so the start runs the discovery. No station is on the air: nothing is found and nothing
// is written, no crash, no resurrected data, and HYBRID watches the PMR channels only.
static void s_both_unusable(void) {
    write_cfg("this is garbage\n380012500\n");
    write_tmp("also garbage\n381012500\n");
    app_start();
    CHECK(wait_startup_discovery(40000), "two unusable files are no list: the start must run the full calibration and end in HYBRID");
    CHECK(wait_uplinks(0, 500), "list must be empty");
    CHECK(sim_log_contains("uplink.cfg.tmp bad too"), "unusable tmp not logged");
    sleep_ms(300);
    {
        const int mark0 = sim_tune_count; sleep_ms(800);
        bool only_pmr = true; for(int i = mark0; i < sim_tune_count; i++) if(pmr_look_at(sim_tunes[i].freq) < 0) only_pmr = false;
        CHECK(only_pmr && sim_tune_count > mark0 + 20, "HYBRID with an empty list must visit the PMR channels only (%d tunes)", sim_tune_count - mark0);
    }
    char b[256]; CHECK(read_cfg(b, sizeof b) && strstr(b, "this is garbage"), "a discovery that found nothing must leave the files as they were");
    app_quit("both_unusable");
}

// The audit's window, driven from inside the app: uplink.cfg exists, a discovery triggers a
// save, the rename deletes the old file and then fails (power / card lost in between). The
// temporary file is the only complete copy and must be kept; the next start recovers it.
static void s_rename_cut_restart(void) {
    char old_list[256]; snprintf(old_list, sizeof old_list, "%s381012500\n", HDR);
    write_cfg(old_list);
    app_start();
    CHECK(wait_mode(ModeHybrid, 7000), "start");
    sim_cut_in_rename = 1;
    sim_set_carrier(0, 392512500, -70, false, true);
    sim_tap(KBack); // the full calibration discovers the carrier and saves the list: the cut comes in that save
    CHECK(sim_wait_frame_text("CALIBRATING", 800), "BACK short did not start the full calibration");
    uint32_t t = sim_now_ms();
    while(file_exists("/apps_data/tetra_sniffer/uplink.cfg") && sim_now_ms() - t < 40000) usleep(20000);
    CHECK(!file_exists("/apps_data/tetra_sniffer/uplink.cfg"), "the cut must have removed the old uplink.cfg");
    sleep_ms(200);
    char b[512];
    CHECK(file_exists("/apps_data/tetra_sniffer/uplink.cfg.tmp"), "the complete tmp must survive the cut");
    CHECK(read_named("/apps_data/tetra_sniffer/uplink.cfg.tmp", b, sizeof b) && strstr(b, "381012500") && strstr(b, "382512500"), "tmp must hold the whole new list:\n%s", b);
    sim_set_carrier(0, 392512500, -70, false, false); // the carrier is gone after the restart
    app_quit("rename_cut_restart");
    CHECK(!file_exists("/apps_data/tetra_sniffer/uplink.cfg") && file_exists("/apps_data/tetra_sniffer/uplink.cfg.tmp"), "files changed during the exit");

    sim_cut_in_rename = 0;
    sim_log_clear();
    app_start();
    CHECK(start_in_tetra(7000), "the recovered list must start MONITOR_UL");
    CHECK(wait_uplinks(2, 500), "both uplinks expected after the recovery");
    CHECK(sim_log_contains("2 uplinks from .tmp (moved back to uplink.cfg)"), "recovery not logged");
    CHECK(file_exists("/apps_data/tetra_sniffer/uplink.cfg") && !file_exists("/apps_data/tetra_sniffer/uplink.cfg.tmp"), "uplink.cfg must be back and tmp gone");
    app_quit("rename_cut_restart (restart)");
}

// The 58 kHz filter hears a base station on the channels beside its own too, 2 dB weaker. Only its own becomes an uplink: a handset on
// either neighbour lies inside the same look, so the other two would only make every tour three times as long.
static void s_neighbour_smear(void) {
    sim_set_carrier(0, 391012500, -60, false, true);
    sim_set_carrier(1, 393512500, -80, false, true); // a weaker one, still far enough over the noise that one level tells it from its neighbours
    app_start();
    CHECK(wait_startup_discovery(40000), "the start-up discovery (no list, 1.0) did not end");
    char b[2048], want[256]; snprintf(want, sizeof want, "%s381012500\n383512500\n", HDR);
    CHECK(wait_cfg_contains("383512500", 2000) && read_cfg(b, sizeof b), "no cfg");
    CHECK(!strcmp(b, want), "two base stations are two uplinks, without their neighbours:\n%s", b);
    app_quit("neighbour_smear");
}

static const char* nth_notification(const char* needle, int nth, uint32_t* t_ms);

static void s_tick_wrap_alert(void) {
    // Alerts must keep working right across the 32-bit tick wrap-around. The wrap is placed so that the first alert is raised BEFORE it,
    // the carrier goes on across it (one transmission is one alert: no re-alert), and a new transmission AFTER it is a new alert.
    write_cfg("VPL3\n381012500\n");
    sim_tick_wrap_in(6000);
    const uint32_t wrap_at = sim_now_ms() + 6000U;
    app_start();
    CHECK(start_in_tetra(7000), "start");
    // A continuous carrier (not a burst): a burst lets a window starved by a loaded host miss the on-phase.
    sim_set_carrier(0, 381012500, -72, false, true);
    CHECK(wait_notifs(TETRA_FULL, 1, 3000), "alert before the tick wrap");
    CHECK(sim_now_ms() < wrap_at, "the first alert must come before the wrap (%u < %u)", sim_now_ms(), wrap_at);
    while(sim_now_ms() < wrap_at + 800U) usleep(20000);
    CHECK(sim_count_notifications(TETRA_FULL) == 1, "2.1: the carrier goes on across the wrap: still ONE alert (%d)", sim_count_notifications(TETRA_FULL));
    // the end of the transmission is judged across the wrap too: released, quiet for longer than the hang and the guard, then a new one
    sim_set_carrier(0, 381012500, -72, false, false); sleep_ms(3500);
    sim_set_carrier(0, 381012500, -72, false, true);
    CHECK(wait_notifs(TETRA_FULL, 2, 6000), "a new transmission after the tick wrap is a new alert");
    CHECK(sim_now_ms() > wrap_at, "the second alert lies after the wrap (%u > %u)", sim_now_ms(), wrap_at);
    CHECK(sim_count_notifications(TETRA_FULL) == 2, "two transmissions, two alerts: %d", sim_count_notifications(TETRA_FULL));
    app_quit("tick_wrap_alert");
}

// ============================================================================
// SIREN: three rising whoops on the speaker (platform/vp_sound.c, core/vp_siren.c) with red / blue / red lights
// and vibration from the notification service, only for an extremely strong TETRA uplink (peak >= -65 dBm),
// then 30 s without the siren counted from the end of the sound.
// ============================================================================
#define TETRA_FULL_EXACT "display_backlight_on,vibro_on,red_255,delay_250,vibro_off,red_0,blue_255,delay_250,blue_0"
#define SIREN_LIGHTS "delay_250,delay_100,delay_50" // only the siren sequence has this run of delays

// The nth recorded notification whose name list contains `needle` (and its time), or NULL.
static const char* nth_notification(const char* needle, int nth, uint32_t* t_ms) {
    int seen = 0;
    for(int i = 0; i < sim_notification_count; i++) {
        if(strstr(sim_notifications[i].names, needle) && seen++ == nth) {
            if(t_ms) *t_ms = sim_notifications[i].t_ms;
            return sim_notifications[i].names;
        }
    }
    return NULL;
}

// Replays the lights sequence on a time line (the delays are the only thing that takes time): backlight and
// vibration first, red / blue / red, 1200 ms in total, vibration and LED off at the very end, no sound.
static void check_siren_lights(const char* names) {
    char buf[1024]; snprintf(buf, sizeof buf, "%s", names);
    char* tok[96]; int n = 0; char* save = NULL;
    for(char* p = strtok_r(buf, ",", &save); p && n < 96; p = strtok_r(NULL, ",", &save)) tok[n++] = p;
    CHECK(n >= 6 && !strcmp(tok[0], "display_backlight_on") && !strcmp(tok[1], "vibro_on"), "the siren lights start with the backlight and the vibration");
    CHECK(n >= 6 && !strcmp(tok[n - 2], "vibro_off") && !strcmp(tok[n - 1], "red_0"), "the siren lights end with vibration off, LED off");
    uint32_t t = 0; int red = 0, blue = 0, notes = 0;
    for(int i = 0; i < n; i++) {
        unsigned d;
        if(sscanf(tok[i], "delay_%u", &d) == 1) { t += d; continue; }
        if(!strcmp(tok[i], "red_255")) red++;
        if(!strcmp(tok[i], "blue_255")) blue++;
        if(!strncmp(tok[i], "note_", 5) || !strcmp(tok[i], "sound_off")) notes++;
    }
    CHECK(t == ALERT_SEQUENCE_MS, "the delays add up to %u ms, ALERT_SEQUENCE_MS is %u", t, (unsigned)ALERT_SEQUENCE_MS);
    CHECK(red == 2 && blue == 1, "LED red / blue / red expected (red %d, blue %d)", red, blue);
    CHECK(notes == 0, "the sound must come from the sound timer, not from the notification (%d note messages)", notes);
}

// ---- the speaker log of the simulator (every HAL call of the app, in order) ----
// Every visit of the settings adds two sessions of its own: the beep of their opening and the one of their closing. The checks of the
// siren, the melodies and the other beeps look past them: spk_log is the log of the sessions that made another sound (a session shows
// up at its first tone; a beep cut by the next key before it had one is not in it), the checks of the two beeps read the whole log.
static SimSpeakerEvent spk_log[SIM_SPEAKER_MAX];
static int session_tones(int from, int to, uint32_t* hz) {
    int tones = 0;
    for(int i = from; i < to; i++) if(sim_speaker_log[i].op == 0) { tones++; *hz = (uint32_t)sim_speaker_log[i].freq; }
    return tones;
}
static bool settings_beep_session(int from, int to, uint32_t* hz) {
    return session_tones(from, to, hz) == 1 && (*hz == SETTINGS_BEEP_OPEN_HZ || *hz == SETTINGS_BEEP_CLOSE_HZ);
}
static int spk_session_end(int from, int n) { int to = from + 1; while(to < n && sim_speaker_log[to].op != 3) to++; return to; }
static int spk_raw_events(void) { return __atomic_load_n(&sim_speaker_events, __ATOMIC_SEQ_CST); }
static int spk_events(void) {
    const int n = spk_raw_events(); int kept = 0;
    for(int i = 0; i < n;) {
        const int end = spk_session_end(i, n); uint32_t hz = 0;
        if(session_tones(i, end, &hz) > 0 && !settings_beep_session(i, end, &hz)) for(int k = i; k < end; k++) spk_log[kept++] = sim_speaker_log[k];
        i = end;
    }
    return kept;
}
static int settings_beeps(uint32_t hz) {
    const int n = spk_raw_events(); int count = 0; uint32_t f = 0;
    for(int i = 0; i < n; i = spk_session_end(i, n)) if(settings_beep_session(i, spk_session_end(i, n), &f) && f == hz) count++;
    return count;
}
static int spk_count(int op) { const int n = spk_events(); int c = 0; for(int i = 0; i < n; i++) if(spk_log[i].op == op) c++; return c; }
static bool wait_spk(int op, int count, int ms) {
    uint32_t t = sim_now_ms();
    while(sim_now_ms() - t < (uint32_t)ms) { if(spk_count(op) >= count) return true; usleep(5000); }
    return false;
}
// The nth acquire .. release of the speaker; false when there is no such complete session.
static bool spk_session(int nth, int* first, int* last) {
    const int n = spk_events(); int seen = -1;
    for(int i = 0; i < n; i++) {
        if(spk_log[i].op != 3 || ++seen != nth) continue;
        for(int j = i + 1; j < n; j++) if(spk_log[j].op == 4) { *first = i; *last = j; return true; }
        return false;
    }
    return false;
}

// What one speaker session must look like: `whoops` glides of one octave 1600 -> 3200 Hz, a rising pitch inside
// each whoop, a fade-in and a fade-out (set_volume steps), the speaker stopped between the whoops, the peak volume
// the one of the chosen level, one whoop every SIREN_YELP_MS, and the speaker released at the end.
static void check_siren_sound(int nth, int whoops, uint32_t level_permille) {
    int a = 0, r = 0;
    CHECK(spk_session(nth, &a, &r), "speaker session %d is not complete (acquire .. release)", nth);
    if(r <= a) return;
    const uint32_t dur = spk_log[r].t_ms - spk_log[a].t_ms;
    const uint32_t nominal = (whoops == (int)SIREN_YELPS) ? (uint32_t)ALERT_SEQUENCE_MS : (uint32_t)SIREN_PREVIEW_MS;
    CHECK(dur + 60U >= nominal && dur <= nominal + 700U, "session %d lasted %u ms (nominal %u)", nth, dur, nominal);
    int whoop = -1, stops = 0, steps = 0;
    bool on = false, rising = true, in_range = true, quiet_between = true;
    float peak = 0.0f; uint32_t prev_hz = 0, first_hz[8] = {0}, last_hz[8] = {0}, begin_ms[8] = {0}, last_ms[8] = {0};
    for(int i = a + 1; i < r; i++) {
        const SimSpeakerEvent* e = &spk_log[i];
        if(e->op == 0) {
            if(!on) { on = true; whoop++; if(whoop < 8) { first_hz[whoop] = (uint32_t)e->freq; begin_ms[whoop] = e->t_ms; } prev_hz = 0; }
            if((uint32_t)e->freq < prev_hz) rising = false;
            prev_hz = (uint32_t)e->freq; if(whoop < 8) { last_hz[whoop] = prev_hz; last_ms[whoop] = e->t_ms; }
            if(e->freq < (float)SIREN_FREQ_LOW_HZ - 1.0f || e->freq > (float)SIREN_FREQ_HIGH_HZ + 1.0f) in_range = false;
            if(e->vol > peak) peak = e->vol;
        } else if(e->op == 1) {
            steps++; if(!on) quiet_between = false;
            if(e->vol > peak) peak = e->vol;
        } else if(e->op == 2) {
            if(on) { on = false; stops++; }
        }
    }
    CHECK(whoop + 1 == whoops && stops == whoops, "%d whoops with a stop each expected (whoops %d, stops %d)", whoops, whoop + 1, stops);
    CHECK(rising, "the pitch must only rise inside a whoop");
    CHECK(in_range, "a frequency outside %u..%u Hz", (unsigned)SIREN_FREQ_LOW_HZ, (unsigned)SIREN_FREQ_HIGH_HZ);
    CHECK(quiet_between, "the volume was set while the speaker was off");
    CHECK(steps >= whoops * 10, "the volume must move in steps (fades): only %d set_volume calls", steps);
    for(int k = 0; k < whoops && k < 8; k++) {
        CHECK(first_hz[k] >= SIREN_FREQ_LOW_HZ && first_hz[k] <= SIREN_FREQ_LOW_HZ + 120U, "whoop %d starts at %u Hz (low end %u)", k, first_hz[k], (unsigned)SIREN_FREQ_LOW_HZ);
        // The player is driven by the clock: a frame that comes late on a loaded host is skipped, as it would be on the device.
        // So the last tone of a whoop is checked against the glide AT THE TIME it was set (it must be the glide, not a lower
        // step held over), and the whoop must sound until close to its end (within 100 ms, i.e. about 10 frames of 10 ms).
        const uint32_t at = last_ms[k] - begin_ms[k];
        const uint32_t step = (at < SIREN_SWEEP_MS) ? (at - (at % SIREN_STEP_MS)) : SIREN_SWEEP_MS;
        const uint32_t want_hz = vp_siren_glide_hz(step > SIREN_STEP_MS ? step - SIREN_STEP_MS : 0U);
        CHECK(last_hz[k] >= want_hz, "whoop %d: the last tone %u Hz at %u ms is below the glide at that time (%u Hz)", k, last_hz[k], at, want_hz);
        CHECK(at + 100U >= SIREN_SWEEP_MS && last_hz[k] >= vp_siren_glide_hz(SIREN_SWEEP_MS - 100U), "whoop %d ends at %u Hz after %u ms: it must sound up to the last 100 ms of its %u ms glide", k, last_hz[k], at, (unsigned)SIREN_SWEEP_MS);
        if(k > 0) { const uint32_t gap = begin_ms[k] - begin_ms[k - 1]; CHECK(gap + 90U >= SIREN_YELP_MS && gap <= SIREN_YELP_MS + 90U, "whoop %d begins %u ms after the previous one (%u)", k, gap, (unsigned)SIREN_YELP_MS); }
    }
    const float want = (float)level_permille / 1000.0f;
    CHECK(peak <= want + 0.001f && peak >= want - 0.02f, "peak volume %.3f, the level asks for %.3f", (double)peak, (double)want);
}

static void s_siren_extreme(void) {
    // Siren at -60 dBm; the tick counter wraps between the siren and its re-alert, so the pause is
    // measured across the wrap. Then the clock jumps 22 s: still inside the pause (no siren, the LED /
    // vibration alert goes on), and the next re-alert 5 s later is outside it (siren again).
    write_cfg("VPL3\n381012500\n");
    sim_tick_wrap_in(6000);
    const uint32_t wrap_at = sim_now_ms() + 6000U;
    app_start();
    CHECK(start_in_tetra(7000), "start");
    sim_set_carrier(0, 381012500, -60, true, true);
    CHECK(wait_notifs(SIREN_LIGHTS, 1, 3000), "no siren for an extremely strong uplink (-60 dBm)");
    CHECK(sim_now_ms() < wrap_at, "the first siren must come before the tick wrap (%u < %u)", sim_now_ms(), wrap_at);
    const char* names = nth_notification(SIREN_LIGHTS, 0, NULL);
    if(names) { NOTE("recorded lights: %s", names); check_siren_lights(names); }
    CHECK(wait_spk(3, 1, 500), "the sound timer did not take the speaker with the lights");
    CHECK(sim_wait_frame_text("TETRA 381.01250", 600), "alert banner missing");
    CHECK(wait_spk(4, 1, 3000), "the siren sound never ended");
    check_siren_sound(0, (int)SIREN_YELPS, SIREN_VOLUME_MID_PERMILLE);
    CHECK(!sim_speaker_held, "the speaker is still held after the siren");
    CHECK(sim_log_contains("SIREN"), "the alert log line must say SIREN");
    CHECK(sim_count_notifications_exact(TETRA_FULL_EXACT) == 0, "the red / blue alert must not play on top of the siren");
    dump_frame("alert_siren");

    // ONE transmission = ONE alert, however long the carrier stays: no re-alert. The press ends, a new one 4 s later (the tick
    // counter wraps in between) is a new transmission: LED + vibration only, the siren is inside its pause.
    sleep_ms(2000);
    CHECK(sim_count_notifications(SIREN_LIGHTS) == 1 && sim_count_notifications_exact(TETRA_FULL_EXACT) == 0, "a held carrier is one alert, no re-alert");
    sim_set_carrier(0, 381012500, -60, true, false);
    sleep_ms(3500);
    sim_set_carrier(0, 381012500, -60, true, true);
    CHECK(wait_notifs(TETRA_FULL_EXACT, 1, 4000), "the second press must still give the LED / vibration alert while the siren is paused");
    CHECK(sim_count_notifications(SIREN_LIGHTS) == 1 && spk_count(3) == 1, "a second siren inside the 30 s pause (%d lights, %d sounds)", sim_count_notifications(SIREN_LIGHTS), spk_count(3));
    CHECK(sim_now_ms() > wrap_at, "the tick counter must have wrapped between the siren and its second press (%u > %u)", sim_now_ms(), wrap_at);

    // 12 s later (about 22 s after the siren, still inside the pause): a third press, LED + vibration, no siren
    const uint32_t jump_ms = 12000U;
    sim_set_carrier(0, 381012500, -60, true, false);
    sleep_ms(3500);
    sim_tick_jump(jump_ms);
    sim_set_carrier(0, 381012500, -60, true, true);
    CHECK(wait_notifs(TETRA_FULL_EXACT, 2, 4000), "no alert right after the clock jump");
    CHECK(sim_count_notifications(SIREN_LIGHTS) == 1 && spk_count(3) == 1, "a siren 22 s after the previous one (the pause is 30 s after the end of the sound)");

    // the next press, once the pause is over: the siren again
    sim_set_carrier(0, 381012500, -60, true, false);
    sleep_ms(3500);
    sim_tick_jump(SIREN_COOLDOWN_MS);
    sim_set_carrier(0, 381012500, -60, true, true);
    CHECK(wait_notifs(SIREN_LIGHTS, 2, 4000), "no second siren after the pause");
    uint32_t t1 = 0, t2 = 0;
    nth_notification(SIREN_LIGHTS, 0, &t1); nth_notification(SIREN_LIGHTS, 1, &t2);
    const uint32_t gap = (t2 - t1) + jump_ms + SIREN_COOLDOWN_MS; // app time: the jumps are part of it
    NOTE("second siren %u ms (app time) after the first; the pause rule asks for >= %u", gap, (unsigned)SIREN_COOLDOWN_MS);
    CHECK(gap >= SIREN_COOLDOWN_MS, "second siren after only %u ms (>= %u required)", gap, (unsigned)SIREN_COOLDOWN_MS);
    CHECK(gap - ALERT_SEQUENCE_MS >= ALERT_PAUSE_MS, "less than %u ms of silence after the end of the sound (%u)", (unsigned)ALERT_PAUSE_MS, gap - (unsigned)ALERT_SEQUENCE_MS);
    CHECK(wait_spk(4, 2, 3000), "the second siren sound never ended");
    check_siren_sound(1, (int)SIREN_YELPS, SIREN_VOLUME_MID_PERMILLE);
    CHECK(sim_count_notifications(SIREN_LIGHTS) == 2 && spk_count(3) == 2, "exactly two sirens expected, got %d / %d", sim_count_notifications(SIREN_LIGHTS), spk_count(3));
    sim_set_carrier(0, 381012500, -60, true, false);
    app_quit("siren_extreme");
}

// After a failed sound check: what the speaker and the sound timer did, so that a failure explains itself in the log of the run.
static void dump_siren_state(const char* what) {
    uint32_t lights_ms = 0;
    (void)nth_notification(SIREN_LIGHTS, 0, &lights_ms);
    const int n = spk_events();
    NOTE("%s: siren lights at %u ms, now %u ms; %d speaker events, held %d, running %d; log: speaker busy %d, safe mode %d", what, lights_ms,
         sim_now_ms(), n, (int)sim_speaker_held, (int)sim_speaker_running, (int)sim_log_contains("Speaker busy: no sound"), (int)sim_log_contains("siren sound is off"));
    for(int i = 0; i < n && i < 4; i++) NOTE("%s: speaker op %d at %u ms", what, spk_log[i].op, spk_log[i].t_ms);
    if(n > 4) NOTE("%s: last speaker op %d at %u ms", what, spk_log[n - 1].op, spk_log[n - 1].t_ms);
}

static void s_siren_threshold(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    // -66 dBm: well above the detection threshold, one dB under the siren threshold: LED + vibration, no siren
    sim_set_carrier(0, 381012500, -66, false, true);
    CHECK(wait_notifs(TETRA_FULL_EXACT, 1, 3000), "no alert at -66 dBm");
    CHECK(spk_events() == 0 && sim_count_notifications(SIREN_LIGHTS) == 0, "the siren sounded at -66 dBm");
    CHECK(!sim_log_contains("SIREN"), "SIREN logged at -66 dBm");
    sim_set_carrier(0, 381012500, -66, false, false); sleep_ms(3500); // past the hang and the guard of the transmission
    // exactly -65 dBm: the threshold itself counts
    sim_set_carrier(0, 381012500, -65, false, true);
    CHECK(wait_notifs(SIREN_LIGHTS, 1, 3000), "no siren at exactly -65 dBm (RSSI_EXTREME_THRESHOLD_DBM is inclusive)");
    const bool sound_ended = wait_spk(4, 1, 3000);
    CHECK(sound_ended, "no siren sound at exactly -65 dBm");
    if(!sound_ended) dump_siren_state("siren_threshold");
    CHECK(sim_count_notifications_exact(TETRA_FULL_EXACT) == 1, "the weak alert must not be repeated by the siren");
    CHECK(sim_log_contains("peak -65 dBm, SIREN"), "the log must show the peak level and SIREN");
    app_quit("siren_threshold");
}

static void s_siren_mute_stealth(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    // muted (OK short): LED only, never the speaker
    sim_tap(KOk); CHECK(sim_wait_frame_text("MUTE", 600), "MUTE not shown");
    sim_set_carrier(0, 381012500, -55, true, true);
    CHECK(wait_notifs(TETRA_SILENT, 1, 3000), "no silent alert while muted");
    CHECK(spk_events() == 0 && alert_vibrations() == 0, "speaker or vibration while muted");
    sim_set_carrier(0, 381012500, -55, true, false); sleep_ms(3500); // a new press needs a pause past the hang and the guard (TX_HANG_MS + TX_POST_GUARD_MS)
    sim_tap(KOk); CHECK(wait_gone("MUTE", 800), "MUTE not cleared");
    // stealth (DOWN long): nothing at all
    sim_hold(KHoldStealth, 3);
    CHECK(sim_wait_frame_text("STEALTH", 600), "STEALTH not shown");
    const int before = sim_notification_count;
    sim_set_carrier(0, 381012500, -55, true, true); sleep_ms(2500);
    CHECK(sim_notification_count == before && spk_events() == 0, "notification or speaker use during stealth (%d new, %d speaker events)", sim_notification_count - before, spk_events());
    sim_set_carrier(0, 381012500, -55, true, false); sleep_ms(3500); // a new press needs a pause past the hang and the guard (TX_HANG_MS + TX_POST_GUARD_MS)
    sim_hold(KHoldStealth, 0);
    CHECK(wait_gone("STEALTH", 800), "STEALTH not cleared");
    // a muted / stealth period does not use up the siren: the first audible extreme alert plays it at once
    sim_set_carrier(0, 381012500, -55, true, true);
    CHECK(wait_notifs(SIREN_LIGHTS, 1, 3000), "no siren after leaving mute and stealth");
    CHECK(wait_spk(4, 1, 3000), "no siren sound after leaving mute and stealth");
    check_siren_sound(0, (int)SIREN_YELPS, SIREN_VOLUME_MID_PERMILLE);
    CHECK(sim_count_notifications(SIREN_LIGHTS) == 1 && spk_count(3) == 1, "exactly one siren expected, got %d / %d", sim_count_notifications(SIREN_LIGHTS), spk_count(3));
    app_quit("siren_mute_stealth");
}

// Mute in the middle of the siren (OK short): the sound fades out at once and the speaker
// is released, the rest of the siren stays silent, and the next alert is audible again once the mute is off.
static void s_siren_mute_mid(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    sim_set_carrier(0, 381012500, -55, true, true);
    CHECK(wait_spk(3, 1, 3000), "no siren");
    sleep_ms(450); // inside the second whoop
    const uint32_t muted_at = sim_now_ms();
    sim_tap(KOk);
    CHECK(wait_spk(4, 1, 600), "the speaker was not released after MUTE");
    int a = 0, r = 0;
    CHECK(spk_session(0, &a, &r), "session");
    CHECK(spk_log[r].t_ms - muted_at <= 250U, "the sound took %u ms to stop after MUTE", spk_log[r].t_ms - muted_at);
    CHECK(spk_log[r].t_ms - spk_log[a].t_ms < 1000U, "the siren went on after MUTE (%u ms)", spk_log[r].t_ms - spk_log[a].t_ms);
    CHECK(spk_log[r - 1].op == 2, "the last call before the release must be stop()");
    // the end is a fade: the last set_volume steps go down
    float later = 0.0f; bool fade = true; int steps_down = 0; // walking backwards in time: earlier steps are never quieter
    for(int i = r - 1; i > a && spk_log[i].t_ms + 5U >= muted_at; i--) { // only what happened after the MUTE tap
        if(spk_log[i].op != 1) continue;
        if(spk_log[i].vol + 0.0001f < later) fade = false;
        later = spk_log[i].vol; steps_down++;
    }
    CHECK(fade && steps_down >= 2, "no fade-out before the stop (%d steps)", steps_down);
    for(int i = 0; i < spk_events(); i++) CHECK(!(spk_log[i].op == 0 && spk_log[i].t_ms > muted_at + 15U), "a sound was started %u ms after MUTE", spk_log[i].t_ms - muted_at);
    CHECK(!sim_speaker_held, "the speaker is still held");
    sim_set_carrier(0, 381012500, -55, true, false); sleep_ms(1500);
    sim_tap(KOk); CHECK(wait_gone("MUTE", 800), "MUTE not cleared");
    app_quit("siren_mute_mid");
}

// Leaving the app in the middle of the siren: the sound stops, the speaker is released before the app is gone.
static void s_siren_quit_mid(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    sim_set_carrier(0, 381012500, -55, true, true);
    CHECK(wait_spk(3, 1, 3000), "no siren");
    sleep_ms(250);
    app_quit("siren_quit_mid"); // includes the exit time limit
    CHECK(!sim_speaker_held, "the speaker is still held after the app has quit");
    CHECK(spk_count(3) == spk_count(4), "acquire / release mismatch %d / %d", spk_count(3), spk_count(4));
}

// Somebody else owns the speaker (another app, the notification service in the middle of a note): the siren keeps
// its lights and vibration, stays silent, logs it, and never blocks the radio worker.
static void s_siren_busy(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    sim_speaker_unavailable = true;
    sim_set_carrier(0, 381012500, -55, true, true);
    CHECK(wait_notifs(SIREN_LIGHTS, 1, 3000), "the lights of the siren must play even when the speaker is busy");
    sleep_ms(400);
    CHECK(spk_events() == 0, "speaker calls although acquire() failed (%d)", spk_events());
    CHECK(sim_log_contains("Speaker busy: no sound"), "no log line about the busy speaker");
    CHECK(sim_wait_frame_text("TETRA 381.01250", 600), "the banner must still be shown");
    sim_speaker_unavailable = false;
    sim_set_carrier(0, 381012500, -55, true, false);
    app_quit("siren_busy");
}

// SONAR at start-up: the quick calibration runs from the start; from its first measurement a beep + vibration pulse
// goes out, the gaps shrink as the bar fills, and the pulses stop with the calibration.
static void s_sonar_startup(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    const uint32_t t_req = app_started_ms;
    CHECK(wait_gone("CALIBRATING", 9000), "the start-up calibration did not end");
    const uint32_t t_end = sim_now_ms();
    uint32_t pulses[64]; const int n = sonar_times(pulses, 64, false);
    CHECK(sim_notification_count > 0, "no notification at all");
    check_sonar_rhythm(pulses, n, t_req, t_end, 3, 450U);
    // every pulse is the same sequence: the vibration and the beep start together and end together
    int others = 0; for(int i = 0; i < sim_notification_count; i++) if(strstr(sim_notifications[i].names, "vibro_on") && strcmp(sim_notifications[i].names, SONAR_FULL_EXACT)) others++;
    CHECK(others == 0, "%d vibration sequence(s) other than the sonar pulse during the start-up calibration", others);
    CHECK(sim_speaker_events == 0, "the sonar must use the notification service, not the speaker");
    sleep_ms(1500);
    CHECK(sonar_times(pulses, 64, false) == n, "sonar pulses went on after the calibration");
    app_quit("sonar_startup");
}

static void quick_from_settings(const char* what) {
    open_settings();
    sim_list_enter(row_of_item(SettingsItemCalibrateQuick));
    CHECK(wait_view(VIEW_RADAR, 800), "%s: the calibration row must return to the radar", what);
    CHECK(sim_wait_frame_text("CALIBRATING", 800), "%s: the quick calibration did not start", what);
    CHECK(wait_gone("CALIBRATING", 9000), "%s: the quick calibration did not end", what);
    sleep_ms(200);
}

// The sonar and the two quiet modes: MUTE keeps the vibration and drops the beep, STEALTH drops both, leaving STEALTH brings the
// pulses back.
static void s_sonar_policy(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    sim_clear_notifications(); quick_from_settings("live");
    CHECK(sim_count_notifications(SONAR_FULL_EXACT) >= 3 && sim_count_notifications(SONAR_HAPTIC_EXACT) == 0, "live: beep + vibration pulses expected (%d full, %d haptic)", sim_count_notifications(SONAR_FULL_EXACT), sim_count_notifications(SONAR_HAPTIC_EXACT));

    sim_tap(KOk); CHECK(sim_wait_frame_text("MUTE", 600), "MUTE not shown");
    sim_clear_notifications(); quick_from_settings("mute");
    CHECK(sim_count_notifications(SONAR_HAPTIC_EXACT) >= 3 && sim_count_notifications("note_") == 0 && sim_count_notifications(SONAR_FULL_EXACT) == 0, "mute: vibration only expected (%d haptic, %d notes)", sim_count_notifications(SONAR_HAPTIC_EXACT), sim_count_notifications("note_"));
    sim_tap(KOk); CHECK(wait_gone("MUTE", 800), "MUTE not cleared");

    sim_hold(KHoldStealth, 3); CHECK(sim_wait_frame_text("STEALTH", 600), "STEALTH not shown");
    sim_clear_notifications(); quick_from_settings("stealth");
    CHECK(sim_count_notifications("vibro_on") == 0 && sim_count_notifications("note_") == 0, "stealth: no sonar pulse of any kind expected (%d vibration, %d notes)", sim_count_notifications("vibro_on"), sim_count_notifications("note_"));
    sim_hold(KHoldStealth, 0); CHECK(wait_gone("STEALTH", 800), "STEALTH not cleared");

    sim_clear_notifications(); quick_from_settings("live again");
    CHECK(sim_count_notifications(SONAR_FULL_EXACT) >= 3 && sim_count_notifications(SONAR_HAPTIC_EXACT) == 0, "after STEALTH: beep + vibration pulses expected again");
    CHECK(spk_events() == 0, "the sonar must use the notification service, not the speaker");
    app_quit("sonar_policy");
}

// The siren row one level at a time, waiting for each preview whoop: the sound plays at the level of the moment it starts, so two quick
// presses would merge into one preview. The keys step through the levels, so a walk of two levels is two previews.
static void level_walk(int row, int target) {
    int now = sim_list_value(row);
    while(now != target) { now += (target > now) ? 1 : -1; sim_list_set(row, now); sleep_ms(650); }
}
// The "Siren volume" row: a preview whoop at the chosen volume, silent for Off / mute / stealth, Off also keeps the
// siren out of the alert (the normal red / blue alert plays instead).
static void s_siren_volume(void) {
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
    open_settings();
    const int row = row_of_item(SettingsItemSiren);
    CHECK(row >= 0 && sim_list_values(row) == 4 && sim_list_value(row) == 2 && !strcmp(sim_list_text(row), T(VpStrLevelMid)), "the siren row must offer 4 levels and start at Mid");
    CHECK(spk_events() == 0, "opening the settings plays its own beep and nothing else");
    // The keys move the row one level at a time and each level it passes is previewed (the owner hears the steps), so the
    // sessions of the speaker are counted from the path: Mid -> High (1), High -> Mid -> Low (2 more), Low -> Off (silent)
    level_walk(row, 3); // High
    CHECK(wait_spk(4, 1, 2000), "no preview at High");
    check_siren_sound(0, 1, SIREN_VOLUME_HIGH_PERMILLE);
    CHECK(!strcmp(sim_list_text(row), "High"), "text of the row");
    level_walk(row, 1); // Low, through Mid
    CHECK(wait_spk(4, 3, 3000), "no preview at Low");
    sleep_ms(500);
    check_siren_sound(1, 1, SIREN_VOLUME_MID_PERMILLE);
    check_siren_sound(2, 1, SIREN_VOLUME_LOW_PERMILLE);
    level_walk(row, 0); // Off
    sleep_ms(700);
    CHECK(spk_count(3) == 3 && !strcmp(sim_list_text(row), "Off"), "Off must not make a sound (%d sounds, '%s')", spk_count(3), sim_list_text(row));
    // muted: even a loud level is silent in the preview (Off -> Low -> Mid -> High)
    sim_list_set(row_of_item(SettingsItemMute), 1);
    level_walk(row, 3);
    CHECK(spk_count(3) == 3, "a preview while muted made a sound");
    sim_list_set(row_of_item(SettingsItemMute), 0);
    // Off: a very strong uplink gives the normal alert, no siren lights and no sound (High -> Mid -> Low: two more previews)
    level_walk(row, 0);
    const int after_off = spk_count(3);
    CHECK(after_off == 5, "the way down to Off previews Mid and Low (%d sessions)", after_off);
    close_settings();
    sim_set_carrier(0, 381012500, -55, true, true);
    CHECK(wait_notifs(TETRA_FULL_EXACT, 1, 3000), "no normal alert while the siren is Off");
    sleep_ms(500);
    CHECK(spk_count(3) == after_off && sim_count_notifications(SIREN_LIGHTS) == 0, "the siren played although it is Off");
    sim_set_carrier(0, 381012500, -55, true, false); sleep_ms(1500);
    // back on at Mid (Off -> Low -> Mid: two previews): the next one is the full siren
    open_settings(); level_walk(row, 2); CHECK(wait_spk(4, after_off + 2, 3000), "no preview at Mid"); sleep_ms(500);
    check_siren_sound(after_off + 1, 1, SIREN_VOLUME_MID_PERMILLE); close_settings();
    sim_set_carrier(0, 381012500, -55, true, true);
    CHECK(wait_notifs(SIREN_LIGHTS, 1, 3000), "no siren at Mid");
    CHECK(wait_spk(4, after_off + 3, 3000), "no siren sound at Mid");
    check_siren_sound(after_off + 2, (int)SIREN_YELPS, SIREN_VOLUME_MID_PERMILLE);
    app_quit("siren_volume");
}



#include "scenarios_csvlog.inc" // the session log on the card (it replaces the Markdown report)
#include "scenarios_radio.inc"
#include "scenarios_diag.inc"
static bool wait_prefs_has(const char* needle, int ms); // scenarios_melody.inc
#include "scenarios_lang.inc" // the two languages of the screens and settings.cfg
#include "scenarios_settings.inc" // the settings view, the telemetry of the radar, Settings that are kept, Auto Scan, Reset Settings
#include "scenarios_reports.inc" // a report of the card read on the screen
#include "scenarios_watchdog.inc" // the continuous carrier watchdog
#include "scenarios_txtrack.inc" // one transmission = one alert
#include "scenarios_gps.inc" // the GPS on the USART of the header
#include "scenarios_heap.inc" // the heap of the app with everything on, and back
#include "scenarios_lang_packs.inc" // the twelve language packs, the easter eggs
#include "scenarios_gps_lock.inc" // the GPS row locked, the silent module given up
#include "scenarios_nfc.inc" // the open report as an NFC tag, and a phone
#include "scenarios_melody.inc" // the custom melody (.csv in sounds/)
#include "scenarios_roger.inc" // the triple OK (Stealth) and the roger beep of a strong PMR446 transmission
#include "scenarios_keys_beep.inc" // the direction keys of the radar, the beeps of the settings, who gives way to whom at the speaker
#include "scenarios_latency.inc" // how long an alert takes and what may not stand in its way
#include "scenarios_economy.inc" // folders, passes and locks the app does without
#include "scenarios_detect.inc" // faint handsets, clicks, the channel, the list of detections, the list of the keys

typedef struct { const char* name; void (*fn)(void); } Scenario;
static const Scenario scenarios[] = {
    {"fresh_start", s_fresh_start}, {"existing_list", s_existing_list}, {"corrupt_cfg", s_corrupt_cfg},
    {"pmr_hybrid", s_pmr_hybrid}, {"full_calibration", s_full_calibration}, {"back_keys", s_back_keys},
    {"settings", s_settings}, {"quit_in_calibration", s_quit_in_calibration}, {"storage_failures", s_storage_failures},
    {"neighbour_smear", s_neighbour_smear}, {"tick_wrap_alert", s_tick_wrap_alert},
    {"power_cut_recovery", s_power_cut_recovery}, {"stale_tmp_ignored", s_stale_tmp_ignored},
    {"both_unusable", s_both_unusable}, {"rename_cut_restart", s_rename_cut_restart},
    {"siren_extreme", s_siren_extreme}, {"siren_threshold", s_siren_threshold}, {"siren_mute_stealth", s_siren_mute_stealth},
    {"siren_mute_mid", s_siren_mute_mid}, {"siren_quit_mid", s_siren_quit_mid}, {"siren_busy", s_siren_busy},
    {"siren_volume", s_siren_volume}, {"sonar_startup", s_sonar_startup}, {"sonar_policy", s_sonar_policy},
    {"about_accordion", s_about_accordion},
    {"calibration_no_gap", s_calibration_no_gap}, {"radar_keys", s_radar_keys}, {"settings_beep", s_settings_beep}, {"settings_beep_quiet", s_settings_beep_quiet},
    {"faint_handset", s_faint_handset}, {"clicks_are_no_handset", s_clicks_are_no_handset}, {"the_right_channel", s_the_right_channel}, {"siren_when_close", s_siren_when_close},
    {"two_handsets", s_two_handsets}, {"list_grows_live", s_list_grows_live}, {"hits_list", s_hits_list}, {"keys_page", s_keys_page}, {"pages_every_language", s_pages_every_language},
    {"settings_beep_alert", s_settings_beep_alert}, {"siren_cuts_audition", s_siren_cuts_audition}, {"flipper_stealth", s_flipper_stealth},
    {"closed_from_outside", s_closed_from_outside},
    {"alert_latency", s_alert_latency}, {"alert_before_card", s_alert_before_card}, {"bands_apart", s_bands_apart}, {"mode_change_keeps_activity", s_mode_change_keeps_activity}, {"clear_uplinks_refused", s_clear_uplinks_refused},
    {"no_lock_leaves_time", s_no_lock_leaves_time}, {"clear_reports_live", s_clear_reports_live},
    {"card_lookups", s_card_lookups}, {"melody_one_pass", s_melody_one_pass}, {"only_the_shown_screen", s_only_the_shown_screen},
    {"ok_triple_stealth", s_ok_triple_stealth}, {"ok_triple_long", s_ok_triple_long}, // three short OK = Stealth
    {"roger_pmr", s_roger_pmr}, {"roger_hybrid", s_roger_hybrid}, {"roger_custom", s_roger_custom}, {"roger_below", s_roger_below},
    {"exit_beep", s_exit_beep}, {"exit_beep_muted", s_exit_beep_muted}, {"exit_beep_stealth", s_exit_beep_stealth}, {"exit_beep_off", s_exit_beep_off},
    {"roger_muted", s_roger_muted}, {"roger_stealth", s_roger_stealth}, {"roger_off", s_roger_off}, // the roger beep of a strong PMR446 transmission
    {"melody_example_fallback", s_melody_example_fallback}, {"melody_custom", s_melody_custom}, {"melody_missing", s_melody_missing},
    {"melody_folders", s_melody_folders}, {"melody_pack", s_melody_pack}, {"melody_long_paths", s_melody_long_paths}, {"melody_fmf", s_melody_fmf}, {"clear_reports", s_clear_reports}, {"clear_reports_many", s_clear_reports_many}, {"auto_calibration", s_auto_calibration}, {"prefs_hand_edit", s_prefs_hand_edit},
    // The session log (the file of a session, its switch, its names, no clock, the card failing, in Romanian)
    {"csvlog_session", s_csvlog_session}, {"csvlog_toggle", s_csvlog_toggle}, {"csvlog_names", s_csvlog_names},
    {"csvlog_no_clock", s_csvlog_no_clock}, {"csvlog_card_failures", s_csvlog_card_failures}, {"csvlog_session_ro", s_csvlog_session_ro}, {"reports_read", s_reports_read}, {"reports_languages", s_reports_languages}, {"nfc_report", s_nfc_report}, {"nfc_languages", s_nfc_languages}, {"old_name", s_old_name},
    {"ext_pa4", s_ext_pa4}, {"ext_pc3", s_ext_pc3}, {"ext_version_04", s_ext_version_04}, {"ext_absent", s_ext_absent},
    {"ext_wrong_version", s_ext_wrong_version}, {"ext_corrupt_register", s_ext_corrupt_register}, {"ext_foreign_config", s_ext_foreign_config},
    {"ext_sres_ignored", s_ext_sres_ignored}, {"ext_stuck_bus", s_ext_stuck_bus}, {"ext_no_gdo0", s_ext_no_gdo0},
    {"ext_dies_mid_run", s_ext_dies_mid_run}, {"ext_dies_mid_window", s_ext_dies_mid_window}, {"ext_bus_stuck_mid_run", s_ext_bus_stuck_mid_run}, {"ext_bus_flapping", s_ext_bus_flapping}, {"ext_restart", s_ext_restart}, {"ext_processor_taken", s_ext_processor_taken}, {"late_tunes", s_late_tunes},
    {"diag_clean_run", s_diag_clean_run}, {"diag_crash_radio_probe", s_diag_crash_radio_probe}, {"diag_retired_motion_bit", s_diag_retired_motion_bit},
    {"diag_crash_siren", s_diag_crash_siren}, {"diag_crash_log", s_diag_crash_log}, {"diag_crash_boot_exit", s_diag_crash_boot_exit},
    {"diag_garbage", s_diag_garbage}, {"diag_saturation", s_diag_saturation}, {"diag_live_log", s_diag_live_log}, {"diag_live_siren", s_diag_live_siren},
    {"trace_debug_row", s_trace_debug_row}, {"trace_clean_run", s_trace_clean_run}, {"trace_internal_chip", s_trace_internal_chip}, {"trace_crash_run", s_trace_crash_run}, {"trace_unwritable", s_trace_unwritable}, {"trace_rename_fails", s_trace_rename_fails},
#if VP_ENABLE_EXTERNAL_CC1101_PROBE == 0
    {"probes_off", s_probes_off},
#endif
    // The 5 V of the header, the failover to the internal chip, safe mode from the settings
    {"ext_needs_5v", s_ext_needs_5v}, {"ext_power_already_on", s_ext_power_already_on}, {"ext_lost_fails_over", s_ext_lost_fails_over},
    {"safe_mode_reset", s_safe_mode_reset},
    // Romanian and English (the first start, the switch, the widths, the screens), settings.cfg (damaged, refused by the
    // card)
    {"lang_first_start_en", s_lang_first_start_en}, {"lang_switch_persist", s_lang_switch_persist}, {"lang_settings_fit", s_lang_settings_fit},
    {"lang_radar_ro", s_lang_radar_ro}, {"ext_lost_fails_over_ro", s_ext_lost_fails_over_ro},
    {"ext_pll_retry", s_ext_pll_retry}, {"ext_pll_no_lock", s_ext_pll_no_lock}, {"ext_pll_lost_mid_activity", s_ext_pll_lost_mid_activity},
    {"vco_bands_internal", s_vco_bands_internal}, {"vco_fallback_internal", s_vco_fallback_internal}, {"vco_internal_blind", s_vco_internal_blind},
    {"vco_bands_external", s_vco_bands_external},
    {"prefs_damaged", s_prefs_damaged}, {"prefs_unusable_kept", s_prefs_unusable_kept}, {"prefs_save_fails", s_prefs_save_fails},
    // The settings view and the telemetry of the radar
    {"settings_view", s_settings_view}, {"radar_telemetry", s_radar_telemetry},
    {"carrier_watchdog", s_carrier_watchdog}, {"ptt_one_alert", s_ptt_one_alert}, {"pmr_splatter_centre", s_pmr_splatter_centre}, // a carrier that never goes away is heard for 12 s, then muted; released after 3 s
    // Settings that are kept, Auto Scan, Reset Settings
    {"settings_persist", s_settings_persist}, {"auto_scan", s_auto_scan}, {"reset_settings", s_reset_settings},
    {"gps", s_gps}, {"gps_busy", s_gps_busy}, {"gps_shares_5v", s_gps_shares_5v}, {"gps_locked", s_gps_locked}, {"gps_silent_off", s_gps_silent_off}, {"gps_safe_mode", s_gps_safe_mode}, {"settings_head", s_settings_head}, {"heap_all_on", s_heap_all_on}, {"heap_low", s_heap_low}, {"lang_packs", s_lang_packs}, {"easter_eggs", s_easter_eggs}, {"lang_radar_packs", s_lang_radar_packs},
};

// No argument: every scenario. Otherwise the scenarios named on the command line, in the order of the table (several names
// reproduce a failure that needs the scenario before it).
static bool scenario_wanted(int argc, char** argv, const char* name) {
    if(argc <= 1) return true;
    for(int a = 1; a < argc; a++) if(!strcmp(argv[a], name)) return true;
    return false;
}

int main(int argc, char** argv) {
    if(getenv("SIM_VERBOSE")) sim_verbose = 1;
    for(int a = 1; a < argc; a++) { // a misspelt name would otherwise run nothing and pass
        bool known = false;
        for(size_t i = 0; i < sizeof scenarios / sizeof scenarios[0]; i++) known = known || !strcmp(argv[a], scenarios[i].name);
        if(!known) { printf("FAIL: no scenario is called '%s'\n", argv[a]); return 2; }
    }
    int ran = 0;
    for(size_t i = 0; i < sizeof scenarios / sizeof scenarios[0]; i++) {
        if(!scenario_wanted(argc, argv, scenarios[i].name)) continue;
        printf("== %s\n", scenarios[i].name); fflush(stdout);
        int before = g_fail;
        reset_world(scenarios[i].name);
        scenarios[i].fn();
        printf("   -> %s\n", g_fail == before ? "ok" : "FAILED");
        ran++;
    }
    printf("%d scenarios, %d checks, %d failures\n", ran, g_checks, g_fail);
    return g_fail ? 1 : 0;
}
