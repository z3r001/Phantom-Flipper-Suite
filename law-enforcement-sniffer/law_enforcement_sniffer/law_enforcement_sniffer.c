/**
 * LAW ENFORCEMENT SNIFFER (2.0; "Vine Politia PRO" on the Romanian screens, the name of 1.x) - TETRA / PMR446
 * RF presence monitor for the Flipper Zero, Momentum firmware (external app / FAP, API 87.1), modular C source tree.
 *
 * What it does (RSSI only: the CC1101 cannot demodulate TETRA pi/4-DQPSK, so the app measures RF energy per channel and never
 * knows who transmits or what is said)
 *   Three modes, in this order on the screen (LEFT / RIGHT, no wrap; the screens call them Hybrid, TETRA, PMR):
 *   HYBRID     alternates one saved uplink with one PMR446 channel (strictly TETRA + PMR446). The mode of a start, unless
 *              (2.1) the mode is kept at every change: the radar starts in the last mode chosen (the Remember Mode row is gone).
 *   MONITOR_UL ("Tetra") cycles through the saved uplinks (60 ms window = more than one TETRA frame) and alerts on activity.
 *   PMR        watches the 16 PMR446 channels (446.00625 + n * 12.5 kHz).
 *   Discovery: the full calibration (BACK short, or "Full Calibration") sweeps the TETRA downlink grid 390.0125 .. 394.9875 MHz
 *   (ETSI variant A, 25 kHz, 200 channels); a carrier it confirms gets its uplink (downlink - 10 MHz) added to the saved list.
 *   Start-up: the saved list (/ext/apps_data/law_enforcement_sniffer/uplink.cfg; 2.0: the data of 1.x in
 *   /ext/apps_data/vine_politia/ is moved there once, at the first start) is loaded. With a list, a quick calibration measures
 *   the noise floor of each band first (AUTO threshold = noise floor + margin); without a usable list the start runs the full
 *   calibration instead, so the stations are discovered and saved without a key.
 *
 * Alerts: TETRA = red LED + vibration, PMR = green LED + vibration, muted = LED only, stealth = nothing (backlight
 *   off, no LED, no vibration). Hysteresis (3 dB) and a 3-window confirmation keep one noise spike from raising an alert; a
 *   carrier that stays on is re-announced every 5 s, and one that never goes away is muted by the watchdog (1.2).
 *   Siren: a TETRA uplink whose confirming window peaks at -65 dBm or more (the transmitter is
 *   practically next to you) also plays a siren on the buzzer, rendered by a timer (platform/vp_sound.c) from core/vp_siren.c, with red /
 *   blue LEDs and vibration: the classic police siren (three rising-and-falling whoops, 1.2 s). Then the buzzer stays silent for
 *   30 s counted from the end of the sound. Never for PMR, never when muted or in stealth; weaker signals keep the silent LED + vibration alert.
 *   One transmission = one alert (2.1, core/vp_txtrack.c): the channels it lights and its TDMA / DTX gaps are no new alert.
 *   Telemetry (1.2): the radar counts the confirmed events of the session per band (TDL, TUL and PMR) and keeps the
 *   last hit (band, frequency, RSSI) in its LAST bar until the next one; they start at zero with the session, and only then.
 *
 * Languages: the screens, the About accordion and the session log are in English at the first start or in Romanian, switched
 *   by the settings row "Language" and kept, with the other choices, in /ext/apps_data/law_enforcement_sniffer/settings.cfg
 *   (2.0: written at the first start with the defaults). The screens are ASCII (the Flipper's fonts hold no other letters);
 *   every text of the screens is in core/vp_lang.c, every text of the session log (UTF-8) in core/vp_csvlog.c. The logs of the
 *   firmware stay in English.
 * Session log (2.0, it replaces the Markdown report of 1.x and its 30 KB of RAM): one CSV file per session in
 *   /ext/apps_data/law_enforcement_sniffer/reports/, written as the events happen (core/vp_csvlog.h, platform/vp_csvlog_file.h,
 *   workers/vp_radio_log.h); the settings row "CSV Log" switches it off.
 * About (2.0): the last row of the settings (2.2; the first one in 2.0), "By Ciocanul lui Calin", is an accordion: OK long, or OK three times within 0.7 s,
 *   opens it under the row (Back or the same keys close it): the disclaimer "Works best with an external dev board and external
 *   antenna", the version and the build in words, the size of the .fap, the heap (free, total, lowest), the firmware and its
 *   API, the radio that measures, then the author (core/vp_about.c). Its text takes heap only while it is open.
 * Version: APP_VERSION_FULL = "2.3.0.YYYYMMDDHHMM", the release and the minute of the build (application.fam stamps it;
 *   VP_BUILD_STAMP in the environment fixes it), shown in the About accordion (there also in words) and
 *   written in the logs, the trace and the session log.
 * RAM (2.0): the image of the FAP (code and constants) lives in RAM next to the heap of the app, so everything optional takes its
 *   heap only while it is on: the session log's buffer, the GPS (Off by default), the run trace (Debug
 *   Trace, Off by default), the About accordion. An external CC1101 takes nothing when none answers the probe
 *   (its 5 V and its pins are released at once).
 *
 * Start-up (2.0): the radar at once (no splash screen) while the quick calibration runs; Back exits.
 * Calibration sonar: during the start-up and the full calibration a short beep + vibration pulse repeats, faster as the
 *   calibration progresses (900 ms -> 160 ms between pulses, 50 ms each): MUTE = vibration only, STEALTH = nothing.
 *
 * Keys (radar screen)
 *   UP / DOWN   short: sensitivity +/- (manual threshold in MANUAL mode), instant; UP long: full calibration
 *   LEFT / RIGHT short: previous / next mode (HYBRID > MONITOR_UL > PMR; LEFT on the
 *               first mode and RIGHT on the last one do nothing); RIGHT long: stealth on/off
 *   OK          short: mute on/off   long: settings
 *   BACK        short: exits   long: full recalibration (200 downlink + 200 uplink + 16 PMR channels, discovery, the saved
 *               uplink list is kept and only extended)
 *   While a calibration runs only OK short, RIGHT long and Back long (leaves the app) are accepted.
 * Keys (settings screen: the app's own view, three rows at a time under a header with "n/N")
 *   UP / DOWN   the previous / next row (a held key keeps moving and stops at the ends; a short press wraps around); through
 *               the open About accordion they scroll its text line by line
 *   LEFT / RIGHT the previous / next value of the row (no wrap)
 *   OK          toggles a switch or a two-value row, runs an action; on the
 *               About row OK long (or three OK) opens / closes the accordion
 *   BACK        closes the open accordion, otherwise returns to the radar.
 *
 * GPS (2.0, dev board only): a module on the USART of the header (pin 13 TX, pin 14 RX, 9600 bps) adds the position to the
 *   session log; the row is locked without the dev board and switches itself off when no $GP / $GN sentence comes within 3 s.
 *
 * Architecture / threading
 *   main thread    ViewDispatcher event loop: input, 10 Hz repaint tick, the settings (and the About accordion's facts)
 *   sound timer    (2.0, the firmware's timer service, no thread of the app) renders the siren, its preview and the beep
 *   radio worker   (4096 B stack) owns the CC1101, the scan scheduler, the detector states, calibration, discovery, and
 *                  the file work (uplink.cfg, settings.cfg, the session log)
 *   GPS worker     (2.0, only while the GPS is On) reads the NMEA sentences of the USART
 *   state_lock     UI/shared state          freq_list_lock   the saved uplink list
 *   The two locks are never held at the same time. The draw callbacks take no lock: each draws a copy of the state that the
 *   main thread put into its model (the settings' model also holds the open accordion, laid out by the GUI thread). Back sets
 *   app_running = false and joins the workers before anything they use is freed; the radio is put in idle/sleep on exit.
 *
 * Source tree (layer rule: a file may include only its own layer and the layers BELOW it; core/ includes nothing but the C
 * library). The prefix vp_ ("Vine Politia") is kept: it is the internal name space of the code, not the name of the app.
 *   core/       L0  pure C, host unit-tested: vp_config.h vp_util vp_present vp_channels vp_detect vp_cfgtext
 *                   vp_profile vp_siren vp_keys vp_feedback vp_text vp_about vp_cc1101 vp_datetime vp_csvlog vp_safemode
 *                   vp_trace vp_lang vp_settings_rows vp_settings_nav (2.0) vp_prefs vp_telemetry vp_txtrack vp_watchdog
 *   platform/   L1  shared state and services: vp_state vp_alert vp_storage vp_radio vp_input vp_radio_hal (+ vp_cc1101_spi)
 *                   vp_csvlog_file vp_diag vp_sysinfo vp_sound vp_power vp_lang_store (2.0)
 *   workers/    L2  the threads: vp_radio_worker (+ vp_calibration, vp_radio_files, vp_radio_log, vp_radio_tx) vp_gps
 *   ui/         L3  views: vp_view_radar (+ vp_radar_draw) vp_view_settings (+ vp_settings_draw)
 *                   and the 1-bit controls of vp_widgets
 *   app/        L4  lifecycle: vp_app          law_enforcement_sniffer.c = entry point only
 *
 * Honest limits (details in KNOWN_ISSUES.md): the uplink band 380-385 MHz is below the CC1101's specified 387 MHz (the HAL
 *   accepts it; the author received 381 MHz on his Flipper, other units are not guaranteed); the +12.5 kHz ETSI variant-A
 *   offset is not confirmed for Romania; the 58 kHz filter also sees the neighboring 25 kHz channels of a strong carrier.
 *
 * Build:  copy the whole law_enforcement_sniffer/ folder (it holds application.fam, icon.png, images/ and every source file)
 *         into applications_user/ of the Momentum tree, then ./fbt fap_law_enforcement_sniffer
 *         (result: build/f7-firmware-<variant>/.extapps/law_enforcement_sniffer.fap), or run ufbt in the folder.
 */

#include <furi.h>

#include "app/vp_app.h"
#include "core/vp_prefs.h"
#include "platform/vp_diag.h"
#include "platform/vp_state.h"
#include "platform/vp_storage.h"

// Entry point named in application.fam (entry_point="law_enforcement_sniffer_app"). Everything else lives in
// the modules above; this function only sequences them.
int32_t law_enforcement_sniffer_app(void* p) {
    UNUSED(p);

    // Staged log lines (platform/vp_diag.h): after a reboot the last BOOT line that reached the log is the last stage that
    // was completed, so the crash is in the stage after it.
    // 2.0: the data of Vine Poliția PRO 1.x moves to the folder of Law Enforcement Sniffer before anything reads it (once).
    (void)vp_storage_migrate_legacy();
    // Then the breadcrumb (platform/vp_diag.h): from here a crash is recorded, the start being an operation in flight.
    vp_diag_open();
    // The owner's switches (settings.cfg, read through a heap buffer), then the run trace when the debug trace is one of them
    // (2.0, off by default). Everything after this reaches the trace; vp_app_free() closes it as the last step of a clean end.
    VpPrefs prefs;
    const bool prefs_found = vp_storage_load_prefs(&prefs);
    vp_diag_start_trace(prefs.debug_trace);
    VP_BOOT("00", "entry");
    VP_STACK("S00", "main entry");
    VP_BOOT("01", "before the application is allocated");
    VineApp* app = vp_app_alloc(&prefs, prefs_found);
    VP_BOOT("99", "the application is allocated");
    VP_STACK("S01", "main after alloc");
    vp_app_run(app);
    VP_BOOT("100", "the dispatcher returned");
    const bool restart = vp_state_restart_requested(app); // 2.2: Reset Settings
    vp_app_free(app);
    VP_BOOT("101", "the application is freed");
    if(restart) vp_app_relaunch(); // settings.cfg deleted, the app starts again with the defaults (the heap of this run is all returned)
    return 0;
}
