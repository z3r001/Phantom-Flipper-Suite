/**
 * TETRA Sniffer ("Vine Politia PRO" on the Romanian screens): TETRA / PMR446 RF presence monitor for the Flipper Zero,
 * Momentum firmware (external app / FAP, API 87.1).
 *
 * Author: Călin Cătălin Alexandru (z3r001), c4talin+flipper@googlemail.com, https://tulceni.ro
 *
 * What it does (RSSI only: the CC1101 cannot demodulate TETRA pi/4-DQPSK, so the app measures RF energy per channel and never
 * knows who transmits or what is said)
 *   Three modes, in this order on the screen (UP / DOWN, no wrap; the screens call them Hybrid, TETRA, PMR):
 *   HYBRID     the saved uplinks and PMR446 in turns. The mode of the first start; later the radar starts in the mode it was left in.
 *   MONITOR_UL ("TETRA") listens to the saved uplinks and alerts on activity.
 *   PMR        listens to the 16 PMR446 channels (446.00625 + n * 12.5 kHz).
 *   How it listens (core/vp_look.h, core/vp_burst.h): one tuning covers two neighbouring uplinks, or four PMR channels, and two tunings
 *   share one frame of TETRA in turns, so 34 uplinks take 0.6 s. A handset sends 12.8 ms of every 56.7: ten levels in a row that stand
 *   out from the silence around them, three times, in the same slot, are a handset even when it is far under the threshold. Which of
 *   the channels it was is asked after the alert (workers/vp_radio_tx.c).
 *   Discovery: the full calibration (BACK short, or "Full Calibration") sweeps the TETRA downlink grid 390.0125 ..
 *   394.9875 MHz (ETSI variant A, 25 kHz, 200 channels); a carrier it confirms gets its uplink (downlink - 10 MHz) added to the
 *   saved list.
 *   Start-up: the saved list (/ext/apps_data/tetra_sniffer/uplink.cfg) is loaded. With a list, a quick calibration measures
 *   the noise floor of each band first (AUTO threshold = noise floor + margin); without a usable list the start runs the full calibration instead,
 *   so the stations are discovered and saved without a key.
 *
 * Alerts: TETRA = red / blue LED + vibration, PMR = green LED + vibration, muted = LED only, stealth = nothing (backlight
 *   off, no LED, no vibration). Hysteresis (3 dB) and three verdicts in a row keep one noise spike from raising an alert.
 *   One transmission = one alert (core/vp_txtrack.c): the looks it lights and its TDMA / DTX gaps are no new alert. A
 *   carrier that never goes away is muted by the watchdog (core/vp_watchdog.c).
 *   Sound: a transmission that peaks at -65 dBm or more (the transmitter is practically next to you) is also heard: TETRA with
 *   the siren (three rising whoops, 1.2 s, or the melody of Settings -> Custom), PMR with the roger beep, also when it began weaker
 *   and came close. Each band then stays silent for 30 s, on its own: a walkie-talkie never costs the police siren its turn. Everything the speaker plays comes from
 *   platform/vp_sound.c; mute, stealth, the Siren Volume and the Flipper's own Stealth Mode are obeyed there.
 *   Telemetry: the radar counts the transmissions of the session per band (TDL, TUL and PMR) and keeps the last hit (band,
 *   frequency, RSSI) in its LAST bar until the next one; they start at zero with the session, and only then. LEFT / RIGHT walk the
 *   last 16 (core/vp_history.h): channel, peak, time of day, duration.
 *
 * Languages: fourteen, chosen on the settings row "Language" and kept in /ext/apps_data/tetra_sniffer/settings.cfg
 *   with every other choice (written at the first start with the defaults). English and Romanian are built in, the others are
 *   packs of assets/lang/. The screens are ASCII (the Flipper's fonts hold no other letters); their texts are in
 *   core/vp_lang.c, those of the session log (UTF-8) in core/vp_csvlog.c. The serial log is always in English.
 * Session log: one CSV file per session in /ext/apps_data/tetra_sniffer/reports/, from its first alert on, written as
 *   the events happen (core/vp_csvlog.h, platform/vp_csvlog_file.h, workers/vp_radio_log.h); the settings row "CSV Log"
 *   switches it off.
 * Reports: "Read Reports" shows them on the screen (core/vp_reader.h). The open one is an NFC tag too (platform/vp_nfc.h): a phone held to the
 *   Flipper gets the file in a link, or its plain text; the settings row "NFC Report" switches the tag off.
 * About: the last row of the settings, "By Ciocanul lui Calin", is an accordion: OK long, or OK three times within 0.7 s, opens
 *   it under the row (Back or the same keys close it): the version and the build in words, the size of the .fap, the heap, the
 *   firmware and its API, the radio that measures, then the author (core/vp_about.c).
 * Version: APP_VERSION_FULL, the release and the minute of the build, YYYYMMDDHHMM (application.fam stamps it; VP_BUILD_STAMP
 *   in the environment fixes it), shown in the About accordion and written in the logs.
 * RAM: the image of the FAP (code and constants) lives in RAM next to the heap of the app, so everything optional takes its
 *   heap only while it is on: the session log's buffer, the GPS, the run trace, a custom melody, a language pack, the About
 *   accordion. An external CC1101 takes nothing when none answers the probe (its 5 V and its pins are released at once).
 *
 * Start-up: the radar at once, while the quick calibration runs. The first start of all, and the first one after an update, begin with
 *   the list of the keys: a page for the short presses, one for the long ones, any key goes on.
 * Calibration sonar: during a calibration a short beep + vibration pulse repeats, faster as it progresses (900 ms -> 160 ms
 *   between pulses, 50 ms each): MUTE = vibration only, STEALTH = nothing.
 *
 * Keys (radar screen; core/vp_keys.c is the table)
 *   UP / DOWN    short: previous / next mode (HYBRID, MONITOR_UL, PMR; UP on the first and DOWN on the last do nothing);
 *                UP long: the list of the keys   DOWN long: stealth on/off
 *   LEFT / RIGHT short: older / newer detection; the page closes by itself, with BACK, and at an alert
 *                long and held: less / more sensitive (the manual threshold in MANUAL mode), step by step
 *   OK           short: mute on/off   three short: stealth on/off   long: settings
 *   BACK         short: full calibration (200 downlink + 200 uplink + 16 PMR channels, discovery; the saved uplink list is only
 *                extended); on a page it only closes the page   long: leaves the app
 *   While a calibration runs only OK short, UP long, DOWN long and BACK long are accepted.
 * Keys (settings screen: the app's own view, under a header with "n/N"; it opens and closes with a short beep)
 *   UP / DOWN    the previous / next row (a held key keeps moving and stops at the ends; a short press wraps around); through
 *                the open About accordion they scroll its text line by line
 *   LEFT / RIGHT the previous / next value of the row (no wrap)
 *   OK           toggles a switch or a two-value row, runs an action; on the About row OK long (or three OK) opens / closes the
 *                accordion
 *   BACK         closes the open accordion, goes up a folder on the Custom File row, otherwise returns to the radar.
 *
 * GPS (dev board only): a module on the USART of the header (pin 13 TX, pin 14 RX, 9600 bps) adds the position to the
 *   session log; the row is locked without the dev board and switches itself off when no $GP / $GN sentence comes within 3 s.
 *
 * Architecture / threading
 *   main thread    ViewDispatcher event loop: input, a 10 Hz tick that keeps the screen that is shown up to date, the settings,
 *                  the melodies
 *   sound timer    (the firmware's timer service, no thread of the app) renders every sound but the beep of leaving the app
 *   radio worker   (4096 B stack) owns the CC1101, the scan scheduler, the detector states, calibration, discovery, and
 *                  the file work (uplink.cfg, settings.cfg, the session log)
 *   GPS worker     (only while the GPS is On) reads the NMEA sentences of the USART
 *   state_lock     UI/shared state          freq_list_lock   the saved uplink list
 *   The two locks are never held at the same time. The draw callbacks take no lock: each draws a copy of the state that the
 *   main thread put into its model (the settings' model also holds the open accordion, laid out by the GUI thread). Leaving sets
 *   app_running = false and joins the workers before anything they use is freed; the radio is put in idle/sleep on exit.
 *
 * Source tree (layer rule: a file may include only its own layer and the layers BELOW it; core/ includes nothing but the C
 * library). The prefix vp_ ("Vine Politia") is the internal name space of the code, not the name of the app.
 *   core/       L0  pure C, host unit-tested: vp_config.h vp_util vp_present vp_channels vp_look vp_burst vp_detect
 *                   vp_cfgtext vp_siren vp_melody vp_melody_fmf vp_keys vp_feedback vp_text vp_about vp_cc1101 vp_datetime
 *                   vp_csvlog vp_reader vp_sheet vp_pack vp_tag vp_nmea vp_safemode vp_trace vp_lang vp_lang_pack vp_settings_rows vp_settings_nav
 *                   vp_settings_text vp_prefs vp_telemetry vp_txtrack vp_watchdog
 *   platform/   L1  shared state and services: vp_state vp_alert vp_storage vp_datadir vp_radio vp_input vp_radio_hal
 *                   (+ vp_cc1101_spi) vp_csvlog_file vp_reports vp_nfc vp_diag vp_sysinfo vp_sound vp_melody_store vp_power vp_lang_store
 *   workers/    L2  the threads: vp_radio_worker (+ vp_calibration, vp_radio_files, vp_radio_log, vp_radio_tx) vp_gps
 *   ui/         L3  views: vp_view_radar (+ vp_radar_draw) vp_view_settings (+ vp_settings_draw, vp_settings_page)
 *                   and the 1-bit controls of vp_widgets
 *   app/        L4  lifecycle: vp_app          tetra_sniffer.c = entry point only
 *
 * Honest limits (details in KNOWN_ISSUES.md): the uplink band 380-385 MHz is below the CC1101's specified 387 MHz (the HAL
 *   accepts it; the author received 381 MHz on his Flipper, other units are not guaranteed); the +12.5 kHz ETSI variant-A
 *   offset is not confirmed for Romania; the 58 kHz filter also sees the neighboring 25 kHz channels of a strong carrier.
 *
 * Build:  copy the whole tetra_sniffer/ folder (it holds application.fam, icon.png, images/ and every source file)
 *         into applications_user/ of the Momentum tree, then ./fbt fap_tetra_sniffer
 *         (result: build/f7-firmware-<variant>/.extapps/tetra_sniffer.fap), or run ufbt in the folder.
 */

#include <furi.h>

#include "app/vp_app.h"
#include "core/vp_prefs.h"
#include "platform/vp_datadir.h"
#include "platform/vp_diag.h"
#include "platform/vp_state.h"
#include "platform/vp_storage.h"

// Entry point named in application.fam (entry_point="tetra_sniffer_app"). Everything else lives in
// the modules above; this function only sequences them.
int32_t tetra_sniffer_app(void* p) {
    UNUSED(p);

    vp_data_dir_adopt(); // the files of the days when the app had another name
    // Then the breadcrumb (platform/vp_diag.h): from here a crash is recorded, the start being an operation in flight. The staged
    // log lines name it: after a reboot the last BOOT line that reached the log is the last stage that was completed.
    vp_diag_open();
    // The owner's switches (settings.cfg, read through a heap buffer), then the run trace when the debug trace is one of them
    // (off by default). Everything after this reaches the trace; vp_app_free() closes it as the last step of a clean end.
    VpPrefs prefs;
    vp_storage_load_prefs(&prefs);
    vp_diag_start_trace(prefs.debug_trace);
    VP_BOOT("00", "entry");
    VP_STACK("S00", "main entry");
    VP_BOOT("01", "before the application is allocated");
    VineApp* app = vp_app_alloc(&prefs);
    VP_BOOT("99", "the application is allocated");
    VP_STACK("S01", "main after alloc");
    vp_app_run(app);
    VP_BOOT("100", "the dispatcher returned");
    const bool restart = vp_state_restart_requested(app); // Reset Settings
    vp_app_free(app);
    VP_BOOT("101", "the application is freed");
    if(restart) vp_app_relaunch(); // settings.cfg deleted, the app starts again with the defaults (the heap of this run is all returned)
    return 0;
}
