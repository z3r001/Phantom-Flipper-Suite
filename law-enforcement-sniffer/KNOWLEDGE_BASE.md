# Law Enforcement Sniffer — Knowledge Base (v2.3.0)

Technical Q&A for the Flipper app (`law_enforcement_sniffer/`: 55 `.c` files with their headers in five layers, `application.fam`, `icon.png`,
`images/*.png`, `assets/lang/*.lng`) and the repository tools around it. Every entry follows one loop: **Problem -> Symptoms & Logs ->
Root Cause -> Code Solution -> Verification & Debugging Loop**. The verification blocks are shell commands meant to be
run from the **repository root** (the folder that holds `law_enforcement_sniffer/` and `tests/`); each prints `PASS` or `FAIL`.
Blocks that need a Momentum checkout use `MOM=/root/Momentum-Firmware` (or any other path) and print `SKIP` without
one. Blocks marked `# [manual]` need the device, the full toolchain or a long run and are not executed by
`tests/run_kb_checks.py`.

Sources used for claims about the SDK: Momentum commit `d3f89df` (2026-08-18), API 87.1:
`applications/services/gui/view.c`, `view_dispatcher.c`, `applications/services/input/input.c`,
`applications/services/notification/notification_app.c`, `notification_app_api.c`, `notification_messages.h`,
`targets/f7/furi_hal/furi_hal_subghz.c`, `targets/f7/api_symbols.csv`, `scripts/fbt/appmanifest.py`,
`scripts/fbt_tools/fbt_apps.py`, `fbt_extapps.py`, `sconsrecursiveglob.py`, `scripts/flipper/assets/icon.py`,
`documentation/AppManifests.md`, `furi/core/thread.c`, `furi/core/memmgr_heap.c`,
`targets/f7/inc/FreeRTOSConfig.h`, `applications/services/storage/storage_external_api.c`.

Note on "memory management / garbage collection": C has no garbage collector. Ownership is explicit: six `malloc` call sites
(Q31) and a strict teardown order (Q14). `VineApp` and the report records (`VpReport`, about 20 KB) are allocated when the app
starts and freed in `vp_app_free()`; the model of each `View` (1.x: radar, splash, About; 2.0: radar, settings, frequency editor) is allocated with its view, and the
About layout (about 4 KB, Q45) lives for the whole run; the fixed arrays (`uplink[200]`, `uplink_detect[200]`,
`pmr_detect[16]`) sit inside `VineApp`. Two buffers live only for one call: the 4 KB config buffer of
`vp_storage_save_config()` / `vp_storage_load_config()` and the 1.5 KB block of one report export.

Entries are filed under the agent that owns the topic. Question numbers follow the order of writing, not the order on
the page, so every cross-reference (`Q9`, `Q13`, ...) stays valid: Q29-Q31 were added in 0.6.1 and sit at the end of
[Agent-Runtime]; Q32-Q39 were added in 0.7.0 / 0.8.0 (the modular layout, the splash screen, the siren), Q40 in 0.8.2 (the PMR window) and
Q41-Q50 in 0.9.0 (the scan report, the data band, the key map, the sonar, the About screen, the siren redo, the dual-radio HAL) and Q51-Q58 in 0.9.1 (the Markdown tables and their three checks,
the crash breadcrumb and safe mode, the staged start-up log, the probe switches, the motion cleanup, the start-up stack chain, the crash dump, the documents against the snapshot) Q59 - Q60 in 0.9.2 (the run trace on the card; the cause of the start-up BusFault: the row pointers of the settings list) Q61 in 0.9.3 (a source that is always there on a group of channels) and Q62 - Q64 in 1.0 (three modes, HYBRID first, no wrap; the discovery at a start without a list; the order of the two start-up probes), Q65 - Q69 in 1.1 for the audit of 2026-11-13 (the 5 V and GDO2 of the external module, the failover, safe mode from the settings, the splash and the motion wait, the audit itself) and Q70 - Q75 in 1.1 for the owner's requests of 2026-11-17 (the two languages, the RO/EN switch and settings.cfg, the report in two languages, the organ tone, the build stamp, a guard of the CHANGELOG); they sit at the
end of the section of their agent. Entries that an earlier version wrote and a later one superseded keep their text and carry a
"0.9.0 update", "0.9.1 update" or "1.1 update" paragraph that says what changed; Q43 was rewritten in 0.9.1 (the CSV report of 0.9.0 became a Markdown report).

**2.0.0.** The project folder is `law_enforcement_sniffer/` (the app `law_enforcement_sniffer`, "Law Enforcement Sniffer"; the Romanian screens
keep the name Vine Poliția PRO). Q76–Q83 are the 2.0 entries and sit at the top of the section of their agent: the VCO core per
band (Q76), the texts as one block (Q77), the disclaimer at the head of the settings (Q78), the PLL lock and the fallback core
(Q79), the GPS that gives everything back (Q80), the streamed session log (Q81), the image budget (Q82) and the simulator's model
of the internal chip (Q83). Q84–Q87 belong to request B of the same day (before the freeze, part of 2.0.0): the sound without a
thread (Q84), what was removed and how old files are still read (Q85), the stage codes (Q86), the narrow-band register set and
the three rules the documents contradict (Q87). The entries of 1.x keep their text as a record: where they describe the
accelerometer (Q19, Q20, Q42, Q55, Q64), the splash (Q33, Q68), the buzzer thread (Q46) or the long stage texts (Q53, Q59), a
"2.0 update" says what replaced it and their verification block is marked `# [manual]`.

**2.1.** Q88 (one transmission = one alert: the tracker, the centring, no data band) and Q89 (the Custom band and the Custom siren sound
removed, old `settings.cfg` files still load) sit at the top of [Agent-Core]. Entries of 1.x and 2.0 that describe the Custom band, the
WAV sound, the data band or the frequency editor keep their text as a record of their version; their verification blocks are marked
`# [manual]` or describe code that no longer exists, and the current behaviour is in Q88 and Q89. Q90 is Auto Scan and the persistent
settings; Q91 is the custom melody (a .csv of tones played instead of the built-in siren).

Honest scope: nothing in this file was run on a real Flipper. Entries say which part is a measured fact on the host,
which part is read from the SDK source and which part is a design decision.

---

## [Agent-Core] — Semantics, Syntax, Typing

### Q88. 2.1: one press of the PTT is one alert, centred on the real channel (the transmission tracker)

**Problem**
Pressing the PTT of a handset next to the Flipper produced a burst of alerts (about 20 in 3 seconds, on neighbouring channels) and the
banner sometimes named a neighbour of the channel the handset was on. The owner asked for exactly one alert per transmission,
named on the real channel, in the order TDL, TUL, PMR on the radar, and no separate data band.

**Symptoms & Logs**
```text
ALERT TETRA UL 381387500 Hz, peak -60 dBm      <- CH 56, the real channel
ALERT TETRA UL 381362500 Hz, peak -63 dBm      <- CH 55, the skirt of the 58 kHz filter
ALERT TETRA UL 381412500 Hz, peak -63 dBm      <- CH 57
... (a TDMA burst is one slot in four: every channel drops below its threshold between bursts and confirms again)
```

**Root Cause**
The detector (`core/vp_detect.c`) confirms CHANNELS. A strong handset is seen on the channels next to it (the skirt of the receive
filter, the overload of the front end), and a TETRA carrier is a TDMA burst, so each channel falls under its threshold between
two bursts and confirms again. Nothing above the detector knew that several confirmations were one transmission.

**Code Solution**
```c
// core/vp_txtrack.c (pure): one transmission per band (TETRA uplinks, PMR). A window says "above", "confirmed", "repeat" and its peak.
// New: first confirmation of an idle band; Repeat: the detector re-announced the anchor (a "Still active" line only);
// Moved: a window TX_RECENTER_DB above the centre; the end: the anchor measured quiet AND TX_HANG_MS without a window above a threshold.
// A confirmation within TX_POST_GUARD_MS of an end and TX_GUARD_HZ of its centre is the tail of the same transmission.
if(!window->confirmed || window->repeat) return VpTxNone;
// workers/vp_radio_tx.c: on VpTxNew the confirmed channel and its neighbours (+-1 TETRA channel, +-2 PMR channels) are measured
// again (a whole TDMA frame for TETRA); a neighbour becomes the centre only TX_CENTER_DB above it, past its threshold, never a muted carrier.
// Then ONE radar event, ONE "Alert" line, ONE banner / LED / vibration / siren (tx_alert).
```
The data band (384.000-385.000 MHz, its profile, lane and banner) is gone: its channels are ordinary TETRA uplinks. A held carrier is
one alert (the re-announcements only log "Still active"); a muted carrier ends its transmission (the "Carrier muted" line carries its
duration); when the mode changes, on a reset and when the worker ends, `vp_radio_tx_finish()` closes every live transmission with its
"Activity ended" line, so the totals of the session log add up.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/probe_pure.py 'VpTxTrack t; vp_tx_reset(&t); const ChannelPick p = {.freq = 381387500UL, .kind = KindUplink, .index = 0U}; const VpTxWindow w = {.above = true, .confirmed = true, .repeat = false, .peak_dbm = -60}; const VpTxSpans sp = {.hang_ticks = TX_HANG_MS, .guard_ticks = TX_POST_GUARD_MS}; CHECK(vp_tx_window(&t, &p, &w, 100U, &sp) == VpTxNew); const VpTxWindow again = {.above = true, .confirmed = true, .repeat = true, .peak_dbm = -60}; CHECK(vp_tx_window(&t, &p, &again, 5100U, &sp) == VpTxRepeat); VpTxSession e; CHECK(vp_tx_finish(&t, VpTxLaneTetra, 6000U, &e) && !vp_tx_finish(&t, VpTxLaneTetra, 6001U, &e));' && echo "PASS: one press, one New; a re-announcement is Repeat; the end is reported once"
python3 -I tests/probe_pure.py 'CHECK(vp_tx_lane(KindUplink, 384012500UL) == VpTxLaneTetra && vp_tx_lane(KindPmr, 446093750UL) == VpTxLanePmr && vp_tx_lane(KindDownlink, 391012500UL) == VpTxLaneCount);' && echo "PASS: 384 MHz is an ordinary TETRA uplink (no data band)"
[ -z "$(grep -rIl 'DATA_BAND\|SignalData\|VpHitData' law_enforcement_sniffer)" ] && echo "PASS: no data band left in the sources"
# [manual] the whole-app proof is the simulator: SIM_SCENARIO="ptt_one_alert pmr_splatter_centre" python3 tests/run_simulation.py asan (a model of the splash of a handset, not a Flipper)
```

**Honest scope**: the de-duplication and the centring are verified against the simulator's model of a handset (`sim_rf_skirt_db_per_khz`,
a TDMA burst of one slot in four); nothing was measured on a Flipper (HARDWARE REQUIRED).

---

### Q89. 2.1: the Custom band and the Custom (WAV) siren sound were removed, and old files still load

**Problem**
At the owner's request (2026-12-02) the Custom band (range or list, CSV import, the frequency editor, the CU pill) and the Custom
siren sound (WAV file, duration row, tone row) were taken out of the program completely, with all the code only they used.

**Symptoms & Logs**
A `settings.cfg` written by the previous version still holds the retired keys, and may hold `saved_mode=custom`:
```text
VPS1
language=ro
siren_tone=custom
wav_path=/ext/media/siren.wav
custom=on
saved_mode=custom
```

**Root Cause**
Removing a feature leaves its data on the card: a file that the new parser refused would reset the owner's other choices.

**Code Solution**
```c
// core/vp_prefs.c: the retired keys (siren_tone, sound_mode, wav_duration, wav_path, custom, custom_source, custom_start, custom_end)
// are read and dropped as accepted; saved_mode=custom reads as hybrid. custom.cfg on the card is never read and never deleted.
```
The settings list has 22 rows (Mode, Auto Scan, Threshold, Sensitivity, Mute, Stealth, Siren, Calibrate quick, Calibrate full,
CSV Log, GPS, Manual Level, Clear List, Language, Debug Trace, Safe Mode, Noise DL, Noise UL, Noise PMR, Antenna, Reset Settings, About);
the modes are Hybrid, Tetra, PMR; the radar has three pills (TDL, TUL, PMR); the siren is the classic one, with a volume.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/probe_pure.py 'VpPrefs p; const char* f = "VPS1\nlanguage=ro\nsiren_tone=custom\nwav_path=/ext/media/siren.wav\ncustom=on\nsaved_mode=custom\ngps=on\n"; const VpPrefsParse r = vp_prefs_parse(f, strlen(f), &p); CHECK(r.header_ok && r.accepted == 6U && p.gps && p.mode == ModeHybrid);' && echo "PASS: a 2.0 settings.cfg with the retired keys loads, saved_mode=custom is hybrid"
[ -z "$(ls law_enforcement_sniffer/core/vp_custom.c law_enforcement_sniffer/core/vp_wav.c law_enforcement_sniffer/workers/vp_radio_custom.c law_enforcement_sniffer/ui/vp_view_freq_edit.c 2>/dev/null)" ] && echo "PASS: the modules of the Custom band and the WAV sound are gone"
python3 -I tests/check_architecture.py | tail -n 1
```

---

### Q90. 2.1: every setting is kept, and Auto Scan repeats the full calibration by itself

**Problem**
The owner asked for two things: the full calibration of BACK short, repeated by itself every 30, 60 or 90 mutes (row "Auto Scan",
Off by default), and every setting of the list kept at every change (before, only the language, the session log, the debug trace,
the GPS and the Remember Mode were).

**Symptoms & Logs**
After a restart the radar was back in Hybrid with the Auto threshold, the default sensitivity, the alerts on and the siren at Mid,
whatever had been chosen. A long walk with the radar left the noise floors of the first minutes in use for hours.

**Root Cause**
Mode, threshold, sensitivity, manual level, mute, stealth and siren volume lived only in the shared state (`VineApp`), changed from
three places (the settings rows, the radar's keys, the alert module). A setter in each place would have missed one sooner or later.

**Code Solution**
```c
// platform/vp_state.c: one place mirrors the live fields into prefs (state_lock held); the radio worker calls it once per pass,
// right before it takes the save request, so whoever changed a field needs no setter of its own.
void vp_state_sync_prefs_locked(VineApp* app);
// workers/vp_radio_worker.c: Auto Scan asks for exactly what BACK short asks for, only when the radio is quiet.
static bool worker_auto_scan_due(VineApp* app, AutoScanClock* clock, VpAutoScan period, uint32_t now);
//   due = the period passed (unsigned difference: safe across the 49.7 day tick wrap) && no transmission followed (both tracker lanes)
//         && no alert && no calibration running or asked for; a scan held back runs in the first quiet pass.
//   every calibration (BACK short, the start-up one, an automatic one) restarts the clock; another period restarts it too.
// core/vp_prefs.c: twelve keys; remember_mode is retired (read and dropped), saved_mode is read as mode, a number out of its range
// (sensitivity 0..17, manual_dbm -90..-60) or an unknown word is skipped and counted.
```
Reset Settings takes the mirrors to the defaults before it queues the deletion, so no write follows it. Stealth is applied again at
the start (the backlight goes dark with the notification service). The row is the second of the 22 (the old Remember Mode slot).

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/probe_pure.py 'VpPrefs p; const char* f = "VPS1\nmode=pmr\nthreshold=manual\nsensitivity=3\nmanual_dbm=-85\nmute=on\nstealth=on\nsiren=low\nauto_scan=60\nremember_mode=off\nsensitivity=99\n"; const VpPrefsParse r = vp_prefs_parse(f, strlen(f), &p); CHECK(r.header_ok && r.accepted == 9U && r.skipped == 1U && p.mode == ModePmr && p.threshold_mode == ThresholdManual && p.sensitivity == 3U && p.manual_dbm == -85 && p.muted && p.stealth && p.siren_level == SirenLow && p.auto_scan == AutoScan60 && vp_auto_scan_period_ms(p.auto_scan) == 3600000U);' && echo "PASS: every key is read, remember_mode is dropped, a value out of its range is skipped"
python3 -I tests/check_source_contracts.py | grep -c "Auto Scan waits for a quiet radio"
```
**Honest scope**: the clock is tested in the simulator by moving the tick forward (`auto_scan`), the persistence by restarting the
app in it (`settings_persist`); the deferral while a transmission or an alert is on is covered by a source contract, not by a run
(a tick jump also ends the transmission it should wait for). HARDWARE REQUIRED for the real 30 / 60 / 90 mutes.

---

### Q91. The custom melody: a .csv of tones on the card plays instead of the built-in siren

**Problem**
The owner wanted his own siren sound without bringing back the removed WAV player: a melody written as a table (frequency, end
frequency, duration, volume) in a .csv on the card, chosen in Settings next to Siren Volume (rows "Custom" On / Off and "Custom
File"), kept in settings.cfg, and obeying every rule the built-in siren obeys (mute, stealth, the volume, a busy speaker, safe mode).

**Symptoms & Logs**
Before: the speaker could only play the whoops of `core/vp_siren.c`; `sound_mode`, `wav_path` and the `custom*` keys of older files
were dropped on purpose (Q89). A file the owner writes by hand is untrusted input: a BOM, a CRLF, a stray blank, a decimal point,
a 50 kHz tone, an hour-long step or a missing header must never reach the timer service, which has a 1 KB stack and may not wait,
log or touch the card.

**Root Cause**
There was no data path from the card to the speaker: the frame of a moment was a pure function of time with no table behind it, and
the sound session had no object it could own while the main thread replaces it.

**Code Solution**
```c
// core/vp_melody.c (pure, host tested): a strict grammar, a fixed table, the frame of a moment by halves (no walk through history).
VpMelodyParse vp_melody_parse(const char* text, size_t len, VpMelody* out); // MelodyOk or the error and its line; on an error steps = 0
bool vp_melody_frame(const VpMelody* m, uint32_t t_ms, SirenLevel level, bool preview, SirenFrame* out);
//   limits: 2048 B file, 96 steps, 100..5000 Hz (the speaker HAL: 128 kHz / f into a 16-bit autoreload), 10..5000 ms in whole
//   10 ms frames, volume 0..100 % of Siren Volume, repeat_count 1..10, pause_between_cycles_ms 0..5000, the whole sound <= 10 s.
// platform/vp_melody_store.c (main thread only): sounds/ made at the start, the example written only into a folder without any .csv
// (FSOM_CREATE_NEW: never over a file), one pass over the folder per key (no list in RAM), the file read into a heap buffer after
// vp_heap_allows(), parsed into a new block, published with vp_sound_set_melody() or dropped (one log line says why).
// platform/vp_sound.c: a session takes `session_melody` at its start (Custom On and a valid melody) and never changes it; a new melody
// waits in melody_next until the tick has reaped the session (furi_timer_stop + furi_timer_flush), then the old block is freed.
```
settings.cfg gains `sound_type=builtin|custom` and `custom_file=<base name>`; a path, `..` or another extension is a skipped line, a
file without the keys loads as builtin. Reset Settings goes back to builtin and leaves every .csv on the card.
The Custom File row is a browser: LEFT / RIGHT SHOW a file (`VpMelodyChoice.name`) and play it at once from a second slot of the
sound (`VpMelodySlotAudition`, one cycle, Custom On or Off) or, for an invalid file, `VpSoundError` (400 Hz, 90 - 70 - 90 ms); OK makes
the shown file the one in USE (`active`, custom_file, Custom On) or gives the error beep. A browsing key sets the session's `cut` flag
(the sound of the key before fades out) and replaces whatever of the settings waited; a siren is never cut and never dropped.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/probe_pure.py 'VpMelody m; const char* f = "# repeat_count=2\r\n" MELODY_HEADER "\r\n1500,1900,180,85\r\n0,0,100,0\r\n"; const VpMelodyParse r = vp_melody_parse(f, strlen(f), &m); SirenFrame fr; CHECK(r.error == MelodyOk && m.steps == 2U && m.total_ms == 560U && vp_melody_frame(&m, 0U, SirenHigh, false, &fr) && fr.freq_hz == 1500U && fr.volume_permille == 850U); const char* g = MELODY_HEADER "\n1500,1900,5005,85\n"; CHECK(vp_melody_parse(g, strlen(g), &m).error == MelodyErrDuration && m.steps == 0U);' && echo "PASS: CRLF and a directive read, a single step longer than 5 s refused, nothing kept"
python3 -I tests/check_source_contracts.py | grep -c "the custom melody: heap asked before both blocks"
```
**Honest scope**: the grammar, the limits and the frames are host tests (`tests/test_melody.inc`, ASan + UBSan); the folder, the
example, LEFT / RIGHT, settings.cfg, the preview, the alert, mute, Custom Off, a broken file, a removed file and Reset Settings run in
the simulator (`melody_example_fallback`, `melody_custom`, `melody_missing`, also the release step `custom_sound`): the audition, the
error beep on a bad file, OK on a bad file, leaving the row, OK and the confirmation, browsing with Custom Off. The owner's file
`docs_2_1/melodii_politie/sound_of_da_police.csv` is a host test (29 steps, 2 x 2580 ms + 260 ms). HARDWARE
REQUIRED: the sound itself on the piezo (above about 2.5 kHz the HAL clips loud levels, as it does for the built-in siren).

---

### Q92. 2.2: a settings.cfg edited by hand was ignored at the start

**Problem**
The owner edited settings.cfg on his phone (a few notes, `mode=TETRA`, `mute=ON`) and the app started with every default, as if the
file were not there; when it saved, it wrote the file back without his lines.

**Symptoms & Logs**
`settings.cfg: 0 accepted, 0 skipped (no VPS1 line: ignored)` or `settings.cfg has an unusable size` in the log of the firmware; the
Settings rows show the defaults; the file on the card is overwritten by the next change with fourteen bare keys.

**Root Cause**
Three causes, each enough alone. (1) `PREFS_FILE_MAX` was 640 B and `storage_read_whole()` refused a larger file WHOLE: a few comment
lines pushed an edited file over it. (2) Editors on Android and Windows write a UTF-8 byte order mark: the first line read `\xEF\xBB\xBFVPS1`,
the magic line was not recognised, and a file without it gave the defaults. (3) The parser compared words byte for byte: `ON`, `Auto`,
`TETRA` and a value followed by `# note` were skipped lines.

**Code Solution**
```c
// platform/vp_storage.c: up to PREFS_FILE_MAX (4096 B) is read; a larger file up to its last whole line, never refused whole
static size_t storage_read_head(Storage* storage, const char* path, char* buffer, size_t cap);
// core/vp_prefs.c vp_prefs_parse(): a BOM skipped; "#" ends the value (no valid value holds one); keys and words in any case (equals()
// lowers the text); the language and the mode matched on a lower-case copy; VPS1 anywhere, in any case; the file is a settings file
// when VPS1 is in it OR one line was understood (header_ok), so a file whose magic line was deleted by hand is still read.
// core/vp_prefs.c vp_prefs_format(): every key, each under a comment with its valid values (PrefsWriter refuses an image that does not
// fit, never cuts it); written as before through settings.cfg.tmp + sync + rename.
```

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'VpPrefs p; const char* f = "\xEF\xBB\xBFLanguage = RO # ro\r\nMODE=TETRA\r\nmute=ON\r\n"; const VpPrefsParse r = vp_prefs_parse(f, strlen(f), &p); CHECK(r.header_ok && r.accepted == 3U && p.language == VpLanguageRo && p.mode == ModeMonitorUl && p.muted);' && echo "PASS: a BOM, CRLF, capitals, a comment after a value, no magic line"
MOMENTUM_DIR=$MOM SIM_SCENARIO=prefs_hand_edit python3 tests/run_simulation.py asan   # a 1.6 KB file from a phone, read at the start
```
**Honest scope**: host tests and the simulator; the FAT driver of the Flipper and the editors of the owner's phone are not modelled
beyond their bytes (HARDWARE REQUIRED: one edit on the real card).

---

### Q93. 2.2: hundreds of melodies in folders, Clear Reports, the report for an AI, the restart of Reset Settings

**Problem**
Four requests of the owner (2026-12-08): browse sounds/ by folders (13+ folders, 250-500 files) without a flat list; delete the
reports from the settings; a report that an AI can read in the user's language, without the name of the app and of the API, and no
report for a quiet session; Reset Settings that really starts the app again.

**Symptoms & Logs**
Before: the Custom File row walked every file of one flat folder; a report was created at the start of every session (an empty one for
a session without any alert); its first row named "Law Enforcement Sniffer 2.0.0..., Momentum API 87.1"; Reset Settings put the values
back in place and left the app running.

**Root Cause**
The browser knew one folder and base names only (`custom_file` could not name a melody in a folder); the log opened its file with its
first line; Reset had no way to free the heap and run the start-up again from inside the app.

**Code Solution**
```c
// platform/vp_melody_store.c: one folder at a time, ".." < folders < files, by the bytes of the names; one pass per key into a heap
// block of that key (Work), nothing kept: the RAM does not grow with the files. custom_file = a path relative to sounds/
// (vp_melody_path_ok: <= 3 folders, no "..", no leading "/"); VineApp.melody_dir / melody_active outside the copy of the rows.
// platform/vp_csvlog_file.c: armed by the first alert (vp_csvlog_file_arm), before it the lines wait; line 1 CSVLOG_AI_NOTE, line 2
// the English header; vp_csvlog_reports_clear(): one report per pass with the folder closed, stops on a file the card keeps.
// law_enforcement_sniffer.c: restart = vp_state_restart_requested(app) before vp_app_free(); then vp_app_relaunch():
//   vp_storage_remove_prefs(); loader_get_application_launch_path(loader, path); loader_enqueue_launch(loader, path, NULL, ...);
```

**Verification & Debugging Loop**
```bash
MOMENTUM_DIR=$MOM SIM_SCENARIO=melody_folders,clear_reports,reset_settings,auto_calibration,csvlog_session python3 tests/run_simulation.py asan
python3 -I tests/check_source_contracts.py | grep -E "2.2: (Reset Settings ends|Clear Reports deletes|the report is created)"
python3 tests/check_stack_frames.py   # the paths of 96 B live on the heap block of a key, not on the stacks of the settings view
```
**Honest scope**: the loader's queue is modelled in the simulator (the request and its path are checked; the real relaunch is
HARDWARE REQUIRED); a folder pass on a card with 500 files is real-time in the simulator but its duration on the Flipper's SD bus is
not measured (HARDWARE REQUIRED).

---

### Q94. 2.2: the Police Sound Pack (422 melodies) was refused by the parser

**Problem**
The owner's pack of 422 .csv melodies had to work with the whole project. The first run of the app's own parser and path rules over
the pack accepted 295 files and refused 127.

**Symptoms & Logs**
`check` program over every file (`vp_melody_path_ok` + `vp_melody_parse`): `MelodyErrDirective` for `# category=siren`-style lines,
`MelodyErrDuration` for times such as 55 and 225 ms, `MelodyErrSteps` for Morse phrases of up to 89 steps (the table held 64),
`MelodyErrTooLong` for a repeat_count whose cycles pass 10 s; 8 file names and 1 folder name longer than 31 characters.

**Root Cause**
The 2.1 grammar was written for the files the app itself wrote: every unknown directive was an error, a time had to be a multiple of
the 10 ms frame, the step table was sized for sirens, and the repeat count was all-or-nothing. A real pack, written by hand, breaks
each rule in a way that does not change the sound the author meant.

**Code Solution**
```c
// core/vp_melody.c
static uint32_t frames_rounded(uint32_t ms) { return ((ms + (SIREN_FRAME_MS / 2U)) / SIREN_FRAME_MS) * SIREN_FRAME_MS; }
// parse_directive: only repeat_count and pause_between_cycles_ms are directives, any other "# word=value" is a comment
// parse_row: duration = frames_rounded(field[2]) (55 -> 60), still refused when < 10 ms or > 5000 ms after rounding
// vp_melody_parse: while(total > MELODY_TOTAL_MAX_MS && repeat > 1) repeat--;   one cycle > 10 s: MelodyErrTooLong
// core/vp_melody.h: MELODY_STEPS_MAX 96 (2048 B file limit unchanged)
```

**Verification & Debugging Loop**
```bash
python3 tests/check_melody_files.py     # PASS: all 441 melody files are accepted by the app's parser (422 of the pack)
MOMENTUM_DIR=$MOM SIM_PACK_DIR=$PWD/docs_2_1/Police_Sound_Pack_Complet SIM_SCENARIO=melody_pack,melody_custom python3 tests/run_simulation.py asan
python3 tests/run_logic_tests.py         # the new parser cases of tests/test_melody.inc
```
**Honest scope**: the sound of the pack on the Flipper's piezo was not heard (HARDWARE REQUIRED); 15 files get fewer repeats than
written, because the whole sound is limited to 10 s. A directive spelled wrongly in a file (`# repeat_cout=3`) is now only a comment:
the file is accepted and the repeat is not applied (the log does not say so).

---

### Q95. 2.2: .fmf (Flipper Music Format) melodies next to the .csv

**Problem**
The owner asked for the Flipper Music Format, the file of the firmware's Music Player, as a second kind of melody. The siren's sound is
a pure function of a table of steps (frequency, duration, volume); a note list had to become that table without a second player.

**Symptoms & Logs**
`Melody song.fmf: bad or missing header (line 0)`, `... frequency out of range (line N)`, `... duration out of range (line N)` (one note
or pause over 5 s) in the firmware log (one line per refused file; the two low beeps in the app). A song longer than the limits is not
refused: `Melody song.fmf: 20 steps, 10000 ms` and `Melody song.fmf: the song is cut after 20 notes`.

**Root Cause**
Nothing to repair: a new input format. The decisions that follow from the speaker and the alert: one note = one step (the same table and
frame function as a .csv, so the preview, the audition and the alert needed no change); the firmware's float maths (powf, ticks)
replaced by 32-bit integers (a table of the 12 notes of octave 4 in 1/100 Hz, shifted by the octave; a length in 1/100 ms, +50 % per
dot as the firmware does; no 64-bit division, so libgcc's __aeabi_uldivmod is not linked); the piezo and the HAL's clip decide the
100..5000 Hz window; the firmware restarts its speaker between notes, so two equal notes get one 10 ms frame of silence taken from the
first. A song is a different thing from a siren table: the Momentum songs run to 18 s and more, so the limits (10 s, 96 steps, 2048 B)
cut it where it stops fitting instead of refusing it (the first version refused it: audit finding A1).

**Code Solution**
```c
// core/vp_melody_fmf.c
VpMelodyParse vp_melody_parse_fmf(const char* text, size_t len, bool truncated, VpMelody* out); // the same VpMelody as vp_melody_parse
// note_hz(): c4_centi[12] = {26163, 27718, ... 49388}; octave >= 4: << (octave - 4), below: rounded >> (4 - octave)
// add_note(): centi = 24000000UL / (bpm * length); per dot centi += centi / 2; rounded to SIREN_FRAME_MS, at least one frame
//   room check BEFORE writing: cycle + duration > MELODY_TOTAL_MAX_MS or steps + (gap ? 2 : 1) > MELODY_STEPS_MAX -> build->full = true
// vp_melody_parse_fmf(): cut = full || part; when cut: repeat = 1 and parse.cut_at = notes kept (the notes after it are not read)
// core/vp_melody.c: vp_melody_name_ok() accepts ".csv" and ".fmf"; vp_melody_name_is_fmf()
// platform/vp_melody_store.c melody_read(): a .fmf over 2048 B is read in part (in_part), a .csv over 2048 B is refused
```

**Verification & Debugging Loop**
```bash
# [manual]
python3 tests/run_logic_tests.py        # tests/test_fmf.inc: A4 = 440 Hz, C6 = 1047 Hz, 4A.. = 1130 ms, cut cases, partial reads, refusals
python3 tests/check_melody_files.py     # the .fmf of docs_2_1/fmf_exemple/ with the parser the app uses
MOMENTUM_DIR=$MOM SIM_SCENARIO=melody_fmf python3 tests/run_simulation.py asan
python3 tests/verify_fap.py <fap>       # image size against the 74,000 B limit (a WARN under 2,000 B of headroom)
MUT_ONLY=fmf- python3 tests/run_mutation_controls.py fast   # 4 rows: dot x2, no silence between equal notes, name not valid, long song refused
```
**Honest scope**: the notes were not heard on a real Flipper (HARDWARE REQUIRED); a single note over 5 s is refused (a step lasts at most
5000 ms); with 96 steps the melody block is about 970 B of heap, not measured on a Flipper.

---

### Q96. 2.2: the complete audit (FMF + the rest of the code) and what it changed

**Problem**
After the .fmf support the owner asked for a complete audit of the project, not only of the new part (written on Opus, repaired on
Sonnet). The audit found one serious defect (A1: a long song refused whole), medium ones (A2 64-bit division in the image, A3 texts
that still said CSV, A4 a .fmf over 2048 B refused although its beginning is usable, B1 a settings.cfg overwritten blind, B7 only 1,141 B
of image headroom) and several minor ones; nothing critical (no memory corruption, no data race, no security finding). The 32-bit
arithmetic removed libgcc's 64-bit division from the image, but the new cut and partial-read code took the space back: the headroom is
only a few dozen bytes more than before (the exact figure is in the table of the README), so the next feature must make room first;
tests/verify_fap.py now warns under 2,000 B.

**Symptoms & Logs**
`rick.fmf` refused (`Melody rick.fmf: sound too long`); `__aeabi_uldivmod` in the map of the .fap; the row "Fisier CSV" with a `.fmf`
chosen; a settings.cfg of 5000 bytes without a line end replaced by the defaults, its text lost; Clear Reports reading the folder once per
file; `worker_auto_due` comparing ticks with milliseconds.

**Root Cause**
A1: a song was treated as a siren table (all or nothing). A2: a 64-bit division in the note length. A3: the first texts were written for
.csv only. A4: a .csv is a table that must be whole, a .fmf is a song whose beginning is already a song. B1: "ignore an unusable file" meant "overwrite it". B2: an unsigned subtraction that wrapped for a 95-character folder
path. B3: one pass over the folder per deleted file. B4: ms against ticks. B5: a 500 ms wait for a sound whose speaker only the timer
service's thread can release. Each is a cause in the data or the unit, not a symptom.

**Code Solution**
```c
// R1/R2 core/vp_melody_fmf.c: cut instead of refuse; 32-bit only          // R3 core/vp_lang.c: "Fisier sunet", "Nicio melodie valida in sounds/"
// R6 platform/vp_storage.c: rename(settings.cfg, settings.cfg.bad) before the defaults are written (PREFS_BAD_PATH)
// R7 platform/vp_melody_store.c: used = strlen(dir) + (dir[0] ? 1 : 0); room = used < 95 ? 95 - used : 0; folders need len + 6 <= room
// R8 platform/vp_csvlog_file.c: names[CLEAR_BATCH = 8] on the heap, the folder closed, then deleted        // R9 furi_ms_to_ticks(period_ms)
// R10 platform/vp_sound.c: SOUND_EXIT_WAIT_MS = SIREN_RELEASE_MS + 1000U
```

**Verification & Debugging Loop**
```bash
# [manual]
python3 tests/run_logic_tests.py && python3 tests/check_source_contracts.py && python3 tests/check_architecture.py
MOMENTUM_DIR=... python3 tests/run_simulation.py asan   # melody_fmf, melody_long_paths, prefs_unusable_kept, clear_reports_many, melody_pack
python3 tests/run_mutation_controls.py fast             # the four new .fmf rows
python3 tests/verify_fap.py <fap>                       # image 71,143 B: no 64-bit division symbol in the ELF
```
**Honest scope**: everything above is host and simulator evidence. The sound, the heap with a 96-step melody, the time of Clear Reports
with hundreds of files and the real relaunch of Reset Settings are HARDWARE REQUIRED (KNOWN_ISSUES KI-14, KI-15, KI-16).

---

### Q97. 2.3: three short OK switch Stealth, and a strong PMR446 transmission ends with a roger beep

**Problem**
Two requests of the owner: (1) three quick OK presses on the radar must switch Stealth without disturbing the mute (OK short) or the
Settings (OK long); (2) a strong PMR446 transmission must be announced by the walkie-talkie "roger beep" (1000 Hz 55 ms, 25 ms silence,
1500 Hz 85 ms), built in, played also with a custom melody, and silent with mute, stealth and the siren volume Off.

**Symptoms & Logs**
Before: OK short only toggled the mute; the siren was TETRA only (`ALERT PMR ...` had LED + vibration and no sound). After, in the serial
log: `Stealth ON` after three presses; `ALERT PMR 446.056250 Hz, peak -65 dBm, ROGER` for a strong PMR peak.

**Root Cause**
Nothing was missing in the structure: the radar key table already separated press types, and the alert decision (`tx_alert`) already
had the full-style / volume-Off / extreme-peak rule for the siren, which was fenced off for PMR by `(pick->kind != KindPmr)`.

**Code Solution**
- `core/vp_keys.c`: `vp_ok_taps_step()` counts short OK in a row (state `VpOkTaps` in the app, under `state_lock`), window
  `OK_TRIPLE_WINDOW_MS` (400 ms) between presses, tick arithmetic wrap-safe; a long OK or another key ends the row. On the third press it
  returns the mute as it was before the first; `ui/vp_view_radar.c` sets it and runs the Stealth action instead of the mute toggle.
- Stealth is saved by the radio worker (`vp_state_sync_prefs_locked` -> `vp_storage_save_prefs`), as every other choice: the key handler
  never writes the card.
- `core/vp_siren.c`: `vp_roger_beep_frame()`; `platform/vp_sound.c`: `VpSoundRoger`, an alert-class sound (mute and volume Off silence it, stealth
  always), 5 ms frame, never replaced by the custom melody; `workers/vp_radio_tx.c`: the fence for PMR is gone, `platform/vp_alert.c`
  requests the sound for a PMR alert with the full style.

**Verification & Debugging Loop**
```bash
# [manual] about 10 minutes: the logic tests, nine simulator scenarios and the mutation rows
python3 tests/run_logic_tests.py        # vp_ok_taps_step (gaps, long OK, other keys, tick wrap), vp_roger_beep_frame (edges 55 / 80 / 165 ms)
MOMENTUM_DIR=$MOM SIM_SCENARIO=ok_triple_stealth,ok_triple_long,roger_pmr,roger_hybrid,roger_custom,roger_below,roger_muted,roger_stealth,roger_off python3 tests/run_simulation.py asan
MUT_ONLY=roger python3 tests/run_mutation_controls.py fast   # and MUT_ONLY=ok-triple
```
A first mutation of the restore of the mute ("the third press leaves the mute toggled once more") turned out to be an equivalent mutant: the
first two presses already toggled it twice, so the stored value equals the live one; the restore only matters if something else changes the
mute inside the 400 ms. The row that matters removes the Stealth action of the third press (caught by `ok_triple_stealth`).

Runnable check of the wiring (a few seconds, no build): the three-tap function and the Roger Beep frame exist and the radar view feeds the taps.
```bash
set -o pipefail
python3 -I - <<'PYEND'
from pathlib import Path
app = Path('law_enforcement_sniffer')
def has(rel, text): return text in (app / rel).read_text(encoding='utf-8')
for rel, text, what in (('core/vp_keys.c', 'vp_ok_taps_step', 'the triple-OK step is in core/vp_keys.c'),
                        ('core/vp_siren.c', 'vp_roger_beep_frame', 'the Roger Beep frame is in core/vp_siren.c'),
                        ('platform/vp_sound.c', 'vp_roger_beep_frame', 'the sound timer renders the Roger Beep')):
    print('PASS' if has(rel, text) else 'FAIL', what)
PYEND
```

### Q98. 2.3: Back swapped (short = recalibration, long = leave) and the double beep of leaving the app

**Problem**
Two requests of the owner: (1) swap the Back key of the radar: short = the full recalibration, long = leave the app (until 2.2 it was the
other way round); (2) leaving with Back long must end with a short double beep.

**Symptoms & Logs**
Before: Back short left the app at once; Back long started the calibration (`Calibration (full) started`). After: Back short logs
`Calibration (full) started`, a second short press while it runs does nothing, Back long leaves also in the middle of a run. A silent exit
before the change; after it the speaker log of the simulator shows acquire, 1800 Hz start, stop, 1800 Hz start, stop, release.

**Root Cause**
No structural problem: the rule "which press is navigation" lives in one pure table (`vp_radar_key`, Q45); the dispatcher navigates on every
unconsumed Back (short or long), so the swap is: Short consumed (action unless busy), Long not consumed. The exit had no sound because
`sound_read_live` silences every sound once `app_running` is false and the sound timer is gone after `vp_sound_deinit`.

**Code Solution**
- `core/vp_keys.c`: Back short -> `RadarActionCalibrateFull` when not busy, consumed; Back long / Press / Release not consumed.
- `core/vp_siren.c`: `vp_exit_beep_frame()` (1800 Hz, 40 ms on, 40 ms off, 40 ms on, volume of the siren level, false from 120 ms);
  `platform/vp_sound.c`: `vp_sound_exit_beep(quiet, level)` plays it blocking on the main thread, after the sound timer is freed, and
  `app/vp_app.c vp_app_free` calls it with `quiet = stealth || muted` read before the workers stop. Not played at volume Off, in the safe
  mode of the siren, or when the speaker is held by another app.

**Verification & Debugging Loop**
```bash
# [manual] about 10 minutes: the logic tests, the simulator scenarios of the keys and of the exit, the mutation rows
python3 tests/run_logic_tests.py        # test_keys (the new table), test_exit_beep (edges 40 / 80 / 120 ms)
MOMENTUM_DIR=$MOM SIM_SCENARIO=back_keys,full_calibration,quit_in_calibration,exit_beep,exit_beep_muted,exit_beep_stealth,exit_beep_off python3 tests/run_simulation.py asan
MUT_ONLY=back- python3 tests/run_mutation_controls.py logic   # and MUT_ONLY=exit-beep
```
If Back short leaves the app, the table returned `consumed = false` for it; if the exit is silent with sound on, `quiet` was read after the
state was cleared, or the speaker was held (`sim_speaker_unavailable` models it).

Runnable check of the contract (a few seconds, no build): the Back table and the exit beep call.
```bash
set -o pipefail
python3 -I - <<'PYEND'
import re
from pathlib import Path
app = Path('law_enforcement_sniffer')
keys = (app / 'core/vp_keys.c').read_text(encoding='utf-8')
branch = keys[keys.index('if(key == VpKeyBack)'):]
branch = branch[:branch.index('return result;')]
print('PASS' if 'RadarActionCalibrateFull' in branch and 'VpPressLong' in branch and 'consumed = false' in branch else 'FAIL', 'Back short recalibrates, Back long is left unconsumed')
appc = (app / 'app/vp_app.c').read_text(encoding='utf-8')
print('PASS' if re.search(r'vp_sound_deinit\(app\);.*?vp_sound_exit_beep\(', appc, flags=re.S) else 'FAIL', 'vp_app_free plays the exit beep after the sound timer is freed')
PYEND
```

### Q99. 2.3: RAM audit: 1,464 B of heap back without touching the radio

**Problem**
The owner asked for more free RAM. The image (.text + .rodata, copied into RAM by the loader) had 1,045 B left under its 74,000 B limit;
the heap the app holds for the whole run is its block `VineApp`, allocated once in `vp_app_alloc`.

**Symptoms & Logs**
`arm-none-eabi-gdb -batch -ex "p sizeof(VineApp)" law_enforcement_sniffer_d.elf` gave 5612; `ptype /o VineApp` showed the big members:
`DetectState uplink_detect[200]` 3,200 B, `FrequencyList freq_list` 804 B, `FreqWatchdog watchdog` 516 B, `DetectState pmr_detect[16]` 256 B.

**Root Cause**
Two representations were wider than their content. An uplink is always a channel of the 200-channel grid (vp_frequency_list_add
admits nothing else), so its frequency carries 8 bits of information in 32. `DetectState` had 3 bytes of padding after `active` and
one after `steady_dbm`. And the uplink save borrowed the 4 KB read buffer although what it writes is at most 2,073 B.

**Code Solution**
- `FrequencyList.uplink` is `uint8_t[MAX_FREQUENCIES]` (grid indices); `vp_frequency_list_at(list, i)` = `vp_channel_frequency(KindUplink,
  index)`; `_Static_assert(CHANNEL_COUNT <= 256)`. The scheduler and the file formatter read through it; `uplink.cfg` keeps Hz.
- `DetectState`: `last_alert_tick`, `steady_since`, then `confirm`, `active : 1`, `baseline_set : 1`, `baseline_dbm`, `steady_dbm`;
  `_Static_assert(sizeof(DetectState) == 12U)`. Only the radio worker writes it, so the shared byte of the two flags has one writer.
- `CONFIG_TEXT_MAX` = 80 + 200 x 10 for the save; `CONFIG_BUFFER_SIZE` (4 KB) stays for reading.
Result: `sizeof(VineApp)` 4148, image 72,787 B (it fell by 168 B: byte loads and fewer padding stores).
- Research (Flipper developer docs, "FAP" and "Apps Assets folder"; firmware `scripts/fbt_tools/fbt_extapps.py`): the `.fapassets`
  section is added with the flags `contents,noload,readonly,data`, so the loader never copies it into RAM; the firmware unpacks it to
  `/ext/apps_assets/<appid>` when the app starts and its signature changed. The two long texts the app only WRITES to the card went
  there: `assets/report/note.txt` (line 1 of a report, `CSVLOG_AI_NOTE` byte for byte, checked by the logic tests) and
  `assets/sounds/custom_melody.csv` (the example melody). `vp_asset_copy()` (platform/vp_datadir.c) copies an asset into an open file in
  128-byte steps; a missing asset gives a report without its note and no example, logged once. `application.fam` gets
  `sources=["*.c", "!assets"]`: the default mask `*.c*` matched `custom_melody.csv` and the linker read it as a script.
  Image 71,143 B (-1,644 B).

Not changed, and why: the radio worker's stack (4,096 B; the static chain measures 1,728 B but the firmware's log and storage calls are
outside the measurement, so 3 KB needs the stack marks S00 .. S12 of a real run first: **HARDWARE REQUIRED**); `FreqWatchdogEntry`
(16 B x 32: packing the mute flag into the frequency would save 128 B for a less readable table).

**Verification & Debugging Loop**
```bash
# [manual] about 5 minutes: the logic tests and the mutation rows of the three changes
python3 tests/run_logic_tests.py
MUT_ONLY=uplink-index-shifted python3 tests/run_mutation_controls.py logic   # and MUT_ONLY=config-text-max-short
```
If a TETRA alert names the wrong uplink, read `vp_frequency_list_at`; if a full list is no longer saved, `CONFIG_TEXT_MAX` became smaller
than the comment line + `VPL3` + 200 lines of 10 bytes.

Runnable check of the assets and of the packed state (a few seconds, no build).
```bash
set -o pipefail
python3 -I - <<'PYEND'
from pathlib import Path
app = Path('law_enforcement_sniffer')
fam = (app / 'application.fam').read_text(encoding='utf-8')
print('PASS' if 'sources=["*.c", "!assets"]' in fam and 'fap_file_assets="assets"' in fam else 'FAIL', 'application.fam: assets are packed, and kept out of the sources')
for rel in ('assets/report/note.txt', 'assets/sounds/custom_melody.csv'):
    print('PASS' if (app / rel).is_file() and (app / rel).stat().st_size > 0 else 'FAIL', rel + ' is shipped')
detect = (app / 'core/vp_detect.h').read_text(encoding='utf-8')
print('PASS' if 'sizeof(DetectState) == 12U' in detect.replace(' ', ' ') or 'sizeof(DetectState)==12U' in detect.replace(' ', '') else 'FAIL', 'DetectState is held at 12 bytes by a static assert')
PYEND
```

### Q85. 2.0 (request B): what was removed (the accelerometer, the splash, the buzzer thread) and why old files still work

**Problem**
Request B of 2026-11-25 asked for 10–13 KB of RAM and image back without touching the radio: Shake to Mute with its I2C
accelerometer, the splash screen, the thread `LesBuzzer` and the long texts of the start-up stages had to go, and the code that
nothing uses any more after that.

**Symptoms & Logs**
Before: an image of 73,907 B (74 B under the limit), a 2 KB stack for a thread that slept between two sirens, 2.4 KB of heap for
the motion thread while Shake to Mute was on, a splash View with its model for 2.9 s, about 2 KB of stage sentences in `.rodata`.
After the removal a `settings.cfg` of a 2.0 beta still carries `shake=on` and a `lastrun.txt` of 1.x may carry the bit of the
accelerometer probe (`q=04`).

**Root Cause**
Removing a feature leaves three kinds of rest: the code that called it (rows, texts, icons, tests), the code that only it used
(the integer square root of the shake detector, the alert state the splash read, the vibration pulses of the gesture) and the
data it wrote on the card. The first two are found by the architecture check (dead exports), `-Werror` (unused statics) and a
search for macros, texts, fields and includes that nothing reads; the third must be read on purpose.

**Code Solution**
```c
// core/vp_prefs.c: the key shake= is no longer known: vp_prefs_parse() skips it like any unknown key (skipped++), the file stays usable
// core/vp_safemode.h / .c: the bit of the removed probe is dropped when lastrun.txt is read, nothing else is refused
#define VP_OP_RETIRED ((uint8_t)(1U << 2))
parsed.active &= (uint8_t)~VP_OP_RETIRED;
parsed.quarantine &= (uint8_t)~VP_OP_RETIRED;
parsed.last_crash &= (uint8_t)~VP_OP_RETIRED;
// app/vp_app.c: no splash: the radar is the first view
view_dispatcher_switch_to_view(app->view_dispatcher, ViewIdRadar);
```
The sound moved to a timer of the firmware (Q84); the stage texts became codes (Q86). Functions that only the host tests need
are compiled only with `VP_HOST_TESTS` (`vp_csvlog_event_name`, `vp_orga_duration_ms`, `vp_lang_pack_key_hash`). The image went
from 73,907 B to the value in README section 7 (about 6 KB less); the 62–64 KB the request hoped for were not reachable without
removing parts the request keeps (KNOWN_ISSUES KI-07).

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/probe_pure.py 'VpBreadcrumb b = {0}; CHECK(vp_breadcrumb_parse("VP1 a=04 q=0C l=04 c=1\n", 24U, &b) && b.active == 0U && b.quarantine == VpOpSiren && b.last_crash == 0U && b.crashes == 1U);' && echo "PASS an old lastrun.txt keeps its other quarantines" || echo "FAIL the retired bit"
python3 -I tests/probe_pure.py 'VpPrefs p; const char* f = "VPS1\nshake=on\ngps=on\n"; const VpPrefsParse r = vp_prefs_parse(f, strlen(f), &p); CHECK(r.header_ok && r.accepted == 1U && r.skipped == 1U && p.gps);' && echo "PASS a settings.cfg with shake= is still read" || echo "FAIL shake= in settings.cfg"
[ -z "$(ls law_enforcement_sniffer/workers/vp_motion.c law_enforcement_sniffer/workers/vp_buzzer.c law_enforcement_sniffer/ui/vp_view_splash.c law_enforcement_sniffer/core/vp_shake.c law_enforcement_sniffer/images/splash.png law_enforcement_sniffer/images/s_shake.png 2>/dev/null)" ] && echo "PASS the removed modules are gone" || echo "FAIL a removed module is still there"
python3 -I tests/check_architecture.py | tail -n 1
```

---

### Q87. 2.0 (request B): the narrow-band register set, and the three points of the request that the documents contradict

**Problem**
Request B gave exact register values for 380–385 MHz and three timing rules. Each value had to be checked against the documents
the request names (SWRS061, DN022, DN505) before it went into the preset of both chips.

**Symptoms & Logs**
The request: MDMCFG4 0xF5, MDMCFG3 0x83, FSCTRL1 0x06, FSCTRL0 0x00, FREND1 0x56, FIFOTHR 0x47, TEST2 0x81, TEST1 0x35,
AGCCTRL2 / 1 / 0 0x03 / 0x40 / 0x91, MDMCFG2 0x00, PKTCTRL0 0x32, FSCAL3 0xE9, MCSM0 0x08, TEST0 / FSCAL2 per band; a
450 µs settle after SRX, a 16–18 ms dwell with samples every 200 µs, an FSCAL1 cache with a recalibration every 15 s.

**Root Cause**
The registers are consistent with the documents: 0xF5 and 0xF7 give the same 58 kHz filter (CHANBW_E = 3, CHANBW_M = 3; only
DRATE_E differs, which an RSSI-only receiver never uses), the AGC values are SmartRF's narrow-band set, FSCAL3 0xE9 enables the
charge-pump calibration. The three rules are not: DN505 puts a valid RSSI at about 1.3–2.1 ms after RX starts with a 58 kHz
filter, not 450 µs; a TETRA mobile sends one slot of four in a 56.67 ms frame, so a 16–18 ms dwell sees its burst on about one
visit in three (the 60 ms window sees every one); the firmware calibrates the internal chip in every
`furi_hal_subghz_set_frequency()` (a cache cannot skip it), and TI's fast hopping caches FSCAL3, FSCAL2 and FSCAL1 together.
The owner decided (10:13): the registers as asked, the 60 ms window, the 1 ms settle with `MIN_HITS = 2`, no cache.

**Code Solution**
```c
static const uint8_t rssi_preset[VP_CC1101_PRESET_BYTES] = {    // core/vp_cc1101.c, 23 pairs, both chips
    0x02, 0x0D, 0x0B, 0x06, 0x08, 0x32, 0x07, 0x04, 0x14, 0x00, 0x13, 0x02, 0x12, 0x00, 0x11, 0x83, 0x10, 0xF5,
    0x15, 0x47, 0x18, 0x08, 0x19, 0x16, 0x1D, 0x91, 0x1C, 0x40, 0x1B, 0x03, 0x20, 0xFB, 0x22, 0x10, 0x21, 0x56,
    0x03, 0x47, 0x2C, 0x81, 0x2D, 0x35, 0x0C, 0x00, 0x23, 0xE9, 0x00, 0x00, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
```
TEST0 / FSCAL2 stay out of the preset: they follow the frequency (Q76), FSCAL1 is read after every calibration (Q79).

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I - <<'EOF'
bw = lambda reg: 26e6 / (8 * (4 + ((reg >> 4) & 3)) * 2 ** (reg >> 6))
rate = lambda m4, m3: (256 + m3) * 2 ** (m4 & 15) * 26e6 / 2 ** 28
print('PASS' if abs(bw(0xF5) - bw(0xF7)) < 1 and abs(bw(0xF5) - 58035.7) < 1 else 'FAIL', 'MDMCFG4 0xF5 and 0xF7: the same %.1f kHz filter' % (bw(0xF5) / 1e3))
print('PASS' if abs(rate(0xF5, 0x83) - 1199.7) < 1 else 'FAIL', 'DRATE_E 5 with MDMCFG3 0x83: %.1f Baud (unused: RSSI only)' % rate(0xF5, 0x83))
print('PASS' if 4 * 14.167 > 56 and 18 < 56.67 / 3 + 1 else 'FAIL', 'a mobile sends one slot of four: an 18 ms dwell is shorter than the 56.67 ms frame, the 60 ms window is not')
EOF
python3 -I tests/probe_pure.py 'const uint8_t* p = vp_cc1101_rssi_preset(); int agc = 0; for(unsigned i = 0; i < VP_CC1101_PRESET_PAIRS; i++) { if(p[2U * i] == 0x1BU && p[2U * i + 1U] == 0x03U) agc++; if(p[2U * i] == 0x1CU && p[2U * i + 1U] == 0x40U) agc++; if(p[2U * i] == 0x23U && p[2U * i + 1U] == 0xE9U) agc++; } CHECK(VP_CC1101_PRESET_PAIRS == 23U && agc == 3);' && echo "PASS the narrow-band AGC and FSCAL3 are in the preset" || echo "FAIL the preset"
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_cc1101_constants.py | tail -n 1
```

---

### Q76. 2.0: which VCO core the CC1101 must use at 380–385, 390–395 and 446 MHz, and how the app sets it

**Problem**
The synthesizer of the CC1101 has two VCO cores. The firmware never chooses one: after a reset the calibration picks a core by
itself (TEST0.VCO_SEL_CAL_EN = 1) at every frequency. TI's SmartRF exports force the high core near the top of each band. Which
setting is right for the uplinks (380–385 MHz, under TI's 387 MHz edge), the downlinks (390–395 MHz) and PMR446?

**Symptoms & Logs**
None on the screen: a wrong core shows up as a calibration that does not lock (FSCAL1 = 0x3F, KI-01) or as a level a few dB off.
2.0 logs `CC1101: no PLL lock at <Hz> Hz with either VCO core (<n> so far)` when neither core locks.

**Root Cause**
TI's rule (SmartRF Studio, TI E2E "CC1101 VCO selection"): in 387–464 MHz the high core is forced from 430.5 MHz on (TEST0 = 0x09,
FSCAL2 = 0x2A); below, TEST0 = 0x0B (selection stage on) and FSCAL2 = 0x0A, the reset values. The other bands switch at 322.88 MHz
(300–348) and 861 MHz (779–928). The firmware's extended bands (281–361, 378–481, 749–962 MHz) extend TI's bands, so they take
their rule.

**Code Solution**
```c
// core/vp_cc1101.c
bool vp_cc1101_vco_high(uint32_t hz) {
    if(hz <= 361000000UL) return hz >= 322880000UL;
    if(hz <= 481000000UL) return hz >= 430500000UL;
    return hz >= 861000000UL;
}
// platform/vp_radio_hal.c: written only when the choice changes (hal.vco caches it; every bring-up resets it to VCO_LOW)
static bool vco_select(const FuriHalSpiBusHandle* spi, bool high) {
    const uint8_t want = high ? VCO_HIGH : VCO_LOW;
    if(hal.vco == want) return true;
    hal.vco = VCO_UNKNOWN;
    if(!vp_cc1101_spi_vco(spi, high)) return false; // FSCAL2, then TEST0 (IDLE only)
    hal.vco = want;
    return true;
}
```

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
import re, pathlib
c = pathlib.Path("law_enforcement_sniffer/core/vp_cc1101.c").read_text()
ok = all(s in c for s in ("return hz >= 322880000UL;", "return hz >= 430500000UL;", "return hz >= 861000000UL;"))
h = pathlib.Path("law_enforcement_sniffer/core/vp_cc1101.h").read_text()
ok = ok and all(s in h for s in ("VP_CC1101_TEST0_VCO_HIGH  0x09U", "VP_CC1101_FSCAL2_VCO_HIGH 0x2AU", "VP_CC1101_TEST0_VCO_LOW   0x0BU", "VP_CC1101_FSCAL2_VCO_LOW  0x0AU"))
print("PASS" if ok else "FAIL", "TI's VCO rule and the two register pairs")
EOF
```
In the simulator `vco_bands_internal` and `vco_bands_external` count the writes: exactly two per band change, TI's pair at every
calibration (`tunes_off_rule == 0`).

---

### Q77. 2.0: the built-in texts as one block with 16-bit offsets (the image limit)

**Problem**
The image the loader copies into RAM must stay under 74,000 B. 2.0 added the VCO choice, the lock fallback, the GPS lock and the
disclaimer head; the image reached 74,355 B.

**Symptoms & Logs**
`tests/verify_fap.py`: `FAIL: the image the loader copies into RAM is 74355 B, at most 74000 B`.

**Root Cause**
The table of the built-in texts was `const char* strings[VpStrCount][2]`: 92 rows × 2 pointers × 4 B = 736 B of pointers on top of
the texts.

**Code Solution**
```c
// core/vp_lang.c: one list, expanded three times
#define VP_STRINGS(X) X(VpStrRowMode, "Mod", "Mode") /* ... 92 rows ... */
typedef struct {
#define VP_STR_FIELDS(id, ro, en) char id##_ro[sizeof(ro)]; char id##_en[sizeof(en)];
    VP_STRINGS(VP_STR_FIELDS)
} LangBlob;                                       // every text with its NUL, one after the other
static const LangBlob blob = { VP_STRINGS(VP_STR_VALUES) };
static const uint16_t offsets[VpStrCount][VP_LANGUAGE_BUILTIN] = { VP_STRINGS(VP_STR_OFFSETS) }; // 2 B per text
_Static_assert(LANG_ROWS == (int)VpStrCount, "one row of texts per VpStr");  // an id written twice is a duplicate member: an error
```
`vp_str()` returns `(const char*)&blob + offsets[id][lang]`. Together with shorter log lines and the removed English About page the
image went back under the limit.

**Verification & Debugging Loop**
```bash
grep -q "static const uint16_t offsets\[VpStrCount\]\[VP_LANGUAGE_BUILTIN\]" law_enforcement_sniffer/core/vp_lang.c && \
grep -q "_Static_assert(LANG_ROWS == (int)VpStrCount" law_enforcement_sniffer/core/vp_lang.c && echo "PASS offsets, counted rows" || echo "FAIL"
python3 -I tests/run_logic_tests.py | tail -1   # every text of both languages is read back by tests/test_lang.inc
```

---

### Q78. 2.0: the disclaimer is the head of the settings list (navigation in pixels)

**Problem**
The owner wants the disclaimer right under the title, above the first row, in every language, and no longer in the accordion.

**Symptoms & Logs**
In 1.2 / early 2.0 the disclaimer was the first block of the About accordion: invisible until the accordion was opened.

**Root Cause**
The settings list is measured in pixels (`core/vp_settings_nav.c`): rows of 17 px, blocks of 9 px lines, a 51 px window. A text
above the first row needs its own place in that geometry, or the first row and the disclaimer fight for the top of the window.

**Code Solution**
```c
// core/vp_settings_nav.c
uint32_t y = (blocks != NULL) ? ((uint32_t)blocks->head * SETTINGS_LINE_H) : 0U; // the rows start under the head
// the "head stop": the highest whole-line position that still holds the first row whole (0 for a head of <= 3 lines)
g->head_top = ((need + SETTINGS_LINE_H - 1U) / SETTINGS_LINE_H) * SETTINGS_LINE_H; // need = y0 + 17 - 51, at least 0
static uint32_t nav_row_stop(const NavGeometry* g, uint32_t pos) { return (pos == 0U) ? g->head_top : g->y[pos]; }
```
The GUI thread lays the disclaimer out (`note_layout(..., VpStrDisclaimer, SETTINGS_HEAD_W)`, 118 px, at most three lines,
`cut` set when the text needs more) and publishes the count in `blocks.head`. The accordion's first stop scrolls the head away.

**Verification & Debugging Loop**
```bash
python3 -I tests/run_logic_tests.py | tail -1          # test_custom_settings_head: 3 and 4 lines, open accordion, wraps
# simulator: settings_head (14 languages: whole, <= 3 lines, first row whole under it, UP / DOWN / wrap), about_accordion
```

---

### Q1. `fbt` prints "Invalid appid" warnings, then "Missing application manifest for 'law_enforcement_sniffer'"

**Problem**
`./fbt fap_law_enforcement_sniffer` does not build the app: fbt cannot find the application manifest and the Flipper app is never compiled.

**Symptoms & Logs**
```
fbt: warning: Failed parsing manifest '<some path>/application.fam' : Invalid appid '.cli_gui'.
Must match regex 're.compile(\'^[a-z0-9_]+$\')'
...
Missing application manifest for 'law_enforcement_sniffer'
```

**Root Cause**
Confirmed cause: the manifest was saved as `application.fam.txt` (an SFTP listing showed a 384-byte file
displayed as `applica…am.txt`). fbt only reads files named exactly `application.fam`, so it never found a
manifest for the appid. The earlier theory about a trailing comma was wrong (a trailing comma is legal
Python); do not go looking for commas.

The "Invalid appid" warnings are a separate thing: they name the manifest that failed to parse, and it
belongs to another application in a scanned folder, not to this one. They are noise for this project.

Constraints enforced by `scripts/fbt/appmanifest.py`: `appid` must match `^[a-z0-9_]+$`;
`fap_version` as a string needs at least two numeric components (`"0.9.0"` is accepted); every id in
`requires` must be a known app (`gui`, `notification`, `storage` are); `targets` limits the build to
the listed hardware targets.

**Code Solution**
```python
App(
    appid="law_enforcement_sniffer",
    name="Vine Politia PRO",
    apptype=FlipperAppType.EXTERNAL,
    entry_point="vine_app_main",
    stack_size=4096,
    requires=["gui", "notification", "storage"],
    targets=["f7"],
    fap_category="Sub-GHz",
    fap_description="TETRA 380-400 MHz and PMR446 RF presence monitor (RSSI only, no decoding).",
    fap_author="Călin Cătălin Alexandru",
    fap_version="0.9.0",
    fap_icon="icon.png",
    fap_icon_assets="images",     # images/splash.png -> I_splash (Q33)
)
```
`targets=["f7"]` is deliberate: the F18 API table has no `furi_hal_subghz*` exports (0 against 32 for
F7), so the app cannot link there. `requires` lists only what the source includes (`gui`,
`notification`, `storage`); the radio is reached through the HAL, not through the Sub-GHz app.
`fap_icon_assets="images"` makes fbt convert every PNG of `law_enforcement_sniffer/images/` into an `I_<name>` icon (the splash picture, Q33). Rename on the Pi if needed: `mv application.fam.txt application.fam`.

**Verification & Debugging Loop**
```bash
python3 -I - <<'PYEND'
import ast, os, re
src = open('law_enforcement_sniffer/application.fam').read(); ast.parse(src)
print('PASS' if re.search(r'appid="[a-z0-9_]+"', src) else 'FAIL', 'appid format')
print('PASS' if re.search(r'fap_version="\d+\.\d+(\.\d+)?"', src) else 'FAIL', 'fap_version format')
print('PASS' if 'targets=["f7"]' in src else 'FAIL', 'target f7')
print('PASS' if 'fap_icon_assets="images"' in src and os.path.isfile('law_enforcement_sniffer/images/s_gps.png') else 'FAIL', 'icon asset folder declared and present')
print('PASS' if os.path.isfile('law_enforcement_sniffer/application.fam') and not os.path.exists('law_enforcement_sniffer/application.fam.txt') else 'FAIL', 'manifest file name')
PYEND
MOM="${MOM:-/root/Momentum-Firmware}"
[ -f "$MOM/scripts/fbt/appmanifest.py" ] || { echo "SKIP (no Momentum checkout at $MOM)"; exit 0; }
MOM="$MOM" python3 -I - <<'PYEND'
# the real manifest class of the checkout accepts the file
import os, re, sys
sys.path.insert(0, os.environ['MOM'] + '/scripts')
from fbt.appmanifest import FlipperApplication, FlipperAppType
made = []
exec(compile(open('law_enforcement_sniffer/application.fam').read(), 'application.fam', 'exec'),
     {'App': lambda **kw: made.append(FlipperApplication(**kw)), 'FlipperAppType': FlipperAppType})
a = made[0]
ver = re.search(r'APP_VERSION "([\d.]+)"', open('law_enforcement_sniffer/core/vp_config.h').read()).group(1)
ok = (a.appid == 'law_enforcement_sniffer' and a.entry_point == 'law_enforcement_sniffer_app' and list(a.targets) == ['f7']
      and tuple(a.fap_version[:2]) == tuple(int(x) for x in ver.split('.')[:2]))
print('PASS' if ok else 'FAIL', 'FlipperApplication accepts application.fam')
PYEND
```
Then `./fbt fap_law_enforcement_sniffer` from the Momentum root; ignore warnings that name other manifests.

---

### Q2. The icon: why `icon.png` and not `icon.xbm`

**Problem**
The app icon has to show up in the Apps menu exactly as drawn; which source format guarantees that with Momentum's converter?

**Symptoms & Logs**
No build error. The icon in the Apps menu would show inverted (white figure on a black tile, or the
other way round) when the `.xbm` bytes are used as the source.

**Root Cause**
`documentation/AppManifests.md`: `fap_icon` is "a `.png` file, 1-bit color depth, 10x10px". Momentum's
`scripts/flipper/assets/icon.py` converts every input through `png2xbm` (ImageMagick/PIL), and the
XBM it produces uses 1 = black = drawn pixel. A hand-written `.xbm` fed to that path is interpreted as
an image with the opposite polarity, so it comes out inverted. In a 1-bit grayscale PNG `0` is black,
so the drawn pixels must be `0`.

**Code Solution**
`icon.png`: 10 x 10, bit depth 1, color type 0 (grayscale), with the drawn pixels black. Since 0.8.1 the glyph is the antenna tower
of the supplied visual asset pack (`01_DEVICE/icon.png`, SHA-256 `4826f42c7e177f2a28cbe189d75557d98aaa0bd9ff7a7ff10235d328f2d79c47`),
as XBM rows `0x10,0x00,0x38,0x00,0x54,0x00,0x92,0x00,0x10,0x00,0x18,0x00,0x14,0x00,0x3e,0x00,0x22,0x00,0xc3,0x00` (the figure of 0.8.0
and earlier is retired, and so is the old `icon.xbm`). The icon is `law_enforcement_sniffer/icon.png`; the start-up picture is a different file,
`law_enforcement_sniffer/images/splash.png` (128 x 64, Q33).

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
import struct, zlib
d = open('law_enforcement_sniffer/icon.png', 'rb').read()
assert d[:8] == b'\x89PNG\r\n\x1a\n', 'not a PNG'
w, h, depth, ctype = struct.unpack('>IIBB', d[16:26])
print('PASS' if (w, h, depth, ctype) == (10, 10, 1, 0) else 'FAIL', 'IHDR 10x10, 1-bit grayscale:', (w, h, depth, ctype))
i, idat = 8, b''
while i < len(d):
    n, = struct.unpack('>I', d[i:i+4])
    if d[i+4:i+8] == b'IDAT': idat += d[i+8:i+8+n]
    i += 12 + n
raw, stride, rows, prev = zlib.decompress(idat), 2, [], bytearray(2)
for r in range(10):                                  # undo the PNG row filters
    f, cur = raw[r*3], bytearray(raw[r*3+1:r*3+3])
    for x in range(2):
        a = cur[x-1] if x else 0; b = prev[x]; c = prev[x-1] if x else 0
        if f == 1: cur[x] = (cur[x] + a) & 255
        elif f == 2: cur[x] = (cur[x] + b) & 255
        elif f == 3: cur[x] = (cur[x] + ((a + b) >> 1)) & 255
        elif f == 4:
            p = a + b - c; pa, pb, pc = abs(p-a), abs(p-b), abs(p-c)
            cur[x] = (cur[x] + (a if pa <= pb and pa <= pc else (b if pb <= pc else c))) & 255
    rows.append(cur); prev = cur
xbm = [0x10,0x00,0x38,0x00,0x54,0x00,0x92,0x00,0x10,0x00,0x18,0x00,0x14,0x00,0x3e,0x00,0x22,0x00,0xc3,0x00]
ok = all(((xbm[y*2 + x//8] >> (x % 8)) & 1) != ((rows[y][x//8] >> (7 - x % 8)) & 1) for y in range(10) for x in range(10))
print('PASS' if ok else 'FAIL', 'drawn pixels of the glyph are black in the PNG')
EOF
```
On the device the icon must look like the glyph (a dark antenna tower with signal marks on a light tile) in Apps -> Sub-GHz.

---

### Q3. The app starts but the screen stays empty

**Problem**
The app launches and keeps running, but the display stays blank.

**Symptoms & Logs**
No crash, no log line, a blank screen while the app is "running" (versions 0.1.0 - 0.3.2).

**Root Cause**
`View` callbacks do not receive the same pointer. From `applications/services/gui/view.c`:
```c
void* data = view_get_model(view);        // the MODEL, not view->context
view->draw_callback(canvas, data);
```
`ViewDrawCallback` is `void (*)(Canvas*, void* model)`, while `ViewInputCallback` is
`bool (*)(InputEvent*, void* context)`. The old code set the app only through `view_set_context()` and
never allocated a model, so the draw callback received `NULL` and drew nothing.

**Code Solution**
```c
typedef struct { VineApp* app; } VineViewModel;

// ui/vp_view_radar.c (the splash view in ui/vp_view_splash.c is built the same way)
View* vp_radar_alloc(VineApp* app) {
    View* view = view_alloc();
    view_allocate_model(view, ViewModelTypeLockFree, sizeof(VineViewModel));
    VineViewModel* view_model = view_get_model(view);
    view_model->app = app;                         // written once, read-only afterwards
    view_commit_model(view, false);                // LockFree: nothing to unlock
    view_set_context(view, app);                   // used by the INPUT callback
    view_set_draw_callback(view, radar_draw_callback);
    view_set_input_callback(view, radar_input_callback);
    return view;
}

void radar_draw_callback(Canvas* canvas, void* model) {
    const VineViewModel* view_model = model;
    UiSnapshot snap;
    vp_state_take_snapshot(view_model->app, &snap);  // copies the shared state under state_lock
    ...
```
The draw callback runs in the GUI thread, so it works on a copy (`UiSnapshot`) and never holds
`state_lock` while drawing.

**Verification & Debugging Loop**
```bash
# 2.1: two views (radar, settings; the frequency editor went with the Custom band), each with a locking model; no splash
[ "$(grep -l 'view_allocate_model(view, ViewModelTypeLocking, sizeof(' law_enforcement_sniffer/ui/*.c | wc -l)" = 2 ] && echo "PASS the two views allocate a locking model" || echo "FAIL model allocated"
grep -q 'static void radar_draw_callback(Canvas\* canvas, void\* model)' law_enforcement_sniffer/ui/vp_view_radar.c && echo "PASS the radar draws its model" || echo "FAIL the radar draws its model"
grep -q 'view_dispatcher_switch_to_view(app->view_dispatcher, ViewIdRadar)' law_enforcement_sniffer/app/vp_app.c && echo "PASS the radar is the first view" || echo "FAIL the first view"
```
Host simulation: every scenario renders frames with the real u8g2 library and the real Flipper fonts and
checks that no text leaves the 128 x 64 screen (`python3 tests/run_simulation.py asan`, Q27). On the device the title must be visible within a second of the start.

---

### Q4. Keys do nothing and Back cannot leave the app

**Problem**
The app ignores key presses and Back does not leave it; the whole Flipper UI can freeze.

**Symptoms & Logs**
No reaction to any key. After about 16 key presses the whole Flipper UI could freeze because the GUI
thread blocked.

**Root Cause**
`ViewDispatcher` does not call the view's input callback from the GUI thread. Its viewport callback only
queues the event (`VIEW_DISPATCHER_QUEUE_LEN` is 16, `furi_message_queue_put(..., FuriWaitForever)`).
The queue is drained by the event loop inside `view_dispatcher_run()`. The old `vine_app_main` polled
`app_running` with `furi_delay_ms()` and never called it, so nothing consumed the queue, the callback
never ran and a full queue blocked the producer. Back is handled in the same loop: if the view does not
consume it and no `previous` view exists, the dispatcher calls the navigation callback and stops only
when that callback returns `false` (`view_dispatcher.c`).

**Code Solution**
```c
bool app_navigation_callback(void* context) { UNUSED(context); return false; }  // false = stop

view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
view_dispatcher_set_navigation_event_callback(app->view_dispatcher, app_navigation_callback);
view_dispatcher_set_tick_event_callback(app->view_dispatcher, app_tick_callback, furi_ms_to_ticks(UI_TICK_MS));

int32_t vine_app_main(void* p) {
    VineApp* app = vp_app_alloc();
    furi_thread_start(app->radio_thread);
    furi_thread_start(app->motion_thread);       // 0.9.0: and the buzzer thread
    view_dispatcher_run(app->view_dispatcher);   // blocks until Back on the radar
    vp_app_free(app);
    return 0;
}
```
`radar_input_callback` returns `false` for a short Back (the key is not consumed), so the dispatcher's
navigation path runs. In the settings list the *previous* callback returns `ViewIdRadar`, so Back goes
back to the radar instead of leaving the app.

**0.9.0 update.** The sketch above shows two worker threads; the app starts three (`VineRadio`, `VineMotion` and the siren thread `VineBuzzer`). The Back rule moved into the key table (`vp_radar_key()` in `core/vp_keys.c`, Q5 and Q45): a short Back is not consumed and ends the app (also during a calibration, scenario `quit_in_calibration`), a long Back is consumed and starts the full recalibration, and the About screen leaves Back to the dispatcher, whose previous-view callback returns to the settings list.

**Verification & Debugging Loop**
```bash
grep -q 'view_dispatcher_run(app->view_dispatcher);' law_enforcement_sniffer/app/vp_app.c && echo "PASS dispatcher runs" || echo "FAIL dispatcher runs"
grep -q 'view_dispatcher_set_navigation_event_callback' law_enforcement_sniffer/app/vp_app.c && echo "PASS navigation callback" || echo "FAIL navigation callback"
grep -q 'view_dispatcher_set_tick_event_callback' law_enforcement_sniffer/app/vp_app.c && echo "PASS tick callback" || echo "FAIL tick callback"
grep -q 'result.consumed = false;' law_enforcement_sniffer/core/vp_keys.c && grep -q 'return (VpKey)\|VpKeyBack' law_enforcement_sniffer/platform/vp_input.c && echo "PASS a short Back is left to the dispatcher (key table)" || echo "FAIL Back handled in the input callback"
grep -q 'view_set_previous_callback' law_enforcement_sniffer/ui/vp_view_settings.c && echo "PASS settings Back returns to the radar" || echo "FAIL settings previous callback"
```
Host simulation: every scenario ends with Back on the radar and checks that the dispatcher stops within
1.5 s with no record left open; `settings` presses Back inside the list (the radar must come back, the app
must not quit) and `quit_in_calibration` presses Back in the middle of a calibration. On the device: Back
returns to the Apps menu within about 200 ms.

---

### Q5. Short and long presses, and why UP/DOWN do not auto-repeat

**Problem**
A long press also triggers the short-press action, and a held key keeps firing: the key map is unreliable.

**Symptoms & Logs**
A long press on OK showed the message **and** flipped mute (0.2.0); holding UP unexpectedly started a
calibration.

**Root Cause**
`applications/services/input/input.c` emits `InputTypeShort` for a press released before
`INPUT_LONG_PRESS_COUNTS` and `InputTypeLong` for a longer one, never both for one press; after a long
press `InputTypeRepeat` events follow while the key stays down. `InputTypePress` and `InputTypeRelease` come with every press.
Reacting to `InputTypeRelease` (which always follows) is what caused the double action. A held key is therefore a *long press*, so
sensitivity cannot auto-repeat: every step is one short press.
**0.9.0 update:** the map is data. `platform/vp_input.c` translates the five input types into `VpPress` values and
`vp_radar_key()` in `core/vp_keys.c` is the only table: Press, Release and Repeat never carry an action; the long presses are UP =
full calibration, RIGHT = stealth, OK = settings, Back = full calibration (Q45); DOWN long and LEFT long do nothing (the old "delete the list" is the settings row
"Clear uplink list", Q16, the old "settings" on DOWN long moved to OK long). The table is exercised for every key, press and busy flag in Q45.

**Code Solution**
```c
// core/vp_keys.c: only Short and Long can carry an action
if(press == VpPressShort) { switch(key) { case VpKeyUp: if(!busy) result.action = RadarActionLevelUp; break; ... } }
else if(press == VpPressLong) { switch(key) { case VpKeyUp: if(!busy) result.action = RadarActionCalibrateFull; break; case VpKeyRight: result.action = RadarActionStealthToggle; break; ... } }
// Press, Release and Repeat: consumed, no action (a held key never repeats an action).
```
While a calibration runs (`busy`), only OK short (mute), RIGHT long (stealth) and Back long (leave, since 2.3) act; the radar cannot change the
mode or the level in the middle of a measurement run, and a short Back is swallowed (2.3: it was a long Back until 2.2).

**Verification & Debugging Loop**
The program compiles the shipped `core/vp_keys.c` and checks the whole table: no action on Press / Release / Repeat, no key whose short and long press do the same thing, and that the busy flag removes every action that would start or change a measurement.
```bash
set -o pipefail
d=$(mktemp -d /tmp/vp-q5-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include "core/vp_keys.h"
int main(void) {
    int bad = 0, n = 0;
    for(int k = 0; k < VpKeyCount; k++) {
        for(int busy = 0; busy < 2; busy++) {
            const RadarKeyResult press = vp_radar_key((VpKey)k, VpPressPress, busy), release = vp_radar_key((VpKey)k, VpPressRelease, busy), repeat = vp_radar_key((VpKey)k, VpPressRepeat, busy);
            const RadarKeyResult s = vp_radar_key((VpKey)k, VpPressShort, busy), l = vp_radar_key((VpKey)k, VpPressLong, busy);
            n += 4;
            if(press.action != RadarActionNone || release.action != RadarActionNone || repeat.action != RadarActionNone) { bad++; printf("FAIL: key %d acts on Press / Release / Repeat\n", k); }
            if(s.action != RadarActionNone && s.action == l.action) { bad++; printf("FAIL: key %d does the same on a short and on a long press\n", k); }
            if(busy && (s.action == RadarActionLevelUp || s.action == RadarActionLevelDown || s.action == RadarActionModePrev || s.action == RadarActionModeNext || l.action == RadarActionCalibrateFull || l.action == RadarActionOpenSettings)) { bad++; printf("FAIL: key %d changes something while busy\n", k); }
        }
    }
    if(bad) return 1;
    printf("PASS %d combinations: only Short and Long act, never both the same, and busy keeps measurement runs undisturbed\n", n);
    return 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/vp_keys.c -o "$d/p" && "$d/p"
grep -q 'case InputTypeRepeat:' law_enforcement_sniffer/platform/vp_input.c && grep -q 'case InputTypeRelease:' law_enforcement_sniffer/platform/vp_input.c && echo "PASS the translation layer names all five input types" || echo "FAIL input types"
```
Host simulation: `fresh_start` (RIGHT, OK short / long), `settings` (UP / DOWN in AUTO and MANUAL, LEFT / RIGHT
mode steps), `full_calibration` and `back_keys` (the keys that must be ignored while the calibration runs).

---

### Q6. `-Werror=sign-compare` on `storage_file_read` / `storage_file_write`

**Problem**
A signed / unsigned comparison breaks the build under fbt's `-Werror`.

**Symptoms & Logs**
```
law_enforcement_sniffer.c:239:66: error: comparison of integer expressions of different signedness:
'size_t' {aka 'unsigned int'} and 'int' [-Werror=sign-compare]
```
(0.3.2 had it twice.)

**Root Cause**
`api_symbols.csv`: `storage_file_read` / `storage_file_write` return `size_t`. The old code compared them
with `(int)(count * sizeof(...))`. A cast of a *constant* is accepted, a cast of a *variable* expression
is not.

**Code Solution**
```c
const size_t length = (size_t)size;                       // size_t on both sides
if(storage_file_read(file, buffer, length) == length) { ... }
written = (storage_file_write(file, data, length) == length) && storage_file_sync(file);   // storage_replace_file(), 1.1
```
**1.1 update.** `uplink.cfg` and `settings.cfg` are written by one function, `storage_replace_file()` in `platform/vp_storage.c` (Q29, Q71); the comparison is the same.

**Verification & Debugging Loop**
```bash
[ "$(cat law_enforcement_sniffer/*.c law_enforcement_sniffer/*/*.[ch] | grep -v '_Static_assert' | grep -c '== (int)')" = 0 ] && echo "PASS no int casts on size_t results" || echo "FAIL int cast on a size_t result"
grep -q 'storage_file_write(file, data, length) == length' law_enforcement_sniffer/platform/vp_storage.c && echo "PASS size_t compared with size_t" || echo "FAIL write result compare"
```
The real proof is a compile with fbt's flags (Q23, Q25).

---

### Q7. Frequencies shown as 390.012 instead of 390.0125, and the PMR grid

**Problem**
Channel frequencies are shown with a lost digit, so neighboring channels look identical.

**Symptoms & Logs**
`F: 390.012 MHz` for a channel at 390 012 500 Hz; neighboring channels looked like duplicates.

**Root Cause**
Three decimals can only print kHz. The ETSI TS 100 392-15 variant-A grid in the 380-400 MHz band is
`390 MHz + 12.5 kHz + n x 25 kHz`; the range 390 012 500 .. 394 987 500 Hz is 199 whole 25 kHz steps, i.e.
200 channels. PMR446 has 16 channels at `446.00625 MHz + n x 12.5 kHz` (n = 0..15, last = 446.19375).
Five decimals show both grids exactly (`390.01250`, `446.00625`). The +12.5 kHz offset of the TETRA
grid is the best-supported value, **not confirmed for the Romanian network** (TECHNICAL_GAPS section 2).

**Code Solution**
```c
uint32_t vp_freq_whole_mhz(uint32_t hz) { return hz / 1000000UL; }
uint32_t vp_freq_frac_5(uint32_t hz)    { return (hz % 1000000UL) / 10UL; }   // 12500 Hz -> 01250
snprintf(line, sizeof(line), "F: %lu.%05lu MHz", vp_freq_whole_mhz(f), vp_freq_frac_5(f));

_Static_assert(((DOWNLINK_END - DOWNLINK_START) % DOWNLINK_STEP) == 0UL, "...");
_Static_assert(CHANNEL_COUNT <= MAX_FREQUENCIES, "...");
```
Uplink range derived from the downlink grid: 380 012 500 .. 384 987 500 Hz.

**Verification & Debugging Loop**
```bash
grep -q '"%lu.%05lu MHz"' law_enforcement_sniffer/ui/vp_radar_draw.c && echo "PASS 5 decimals" || echo "FAIL 5 decimals"
python3 -I tests/probe_pure.py '
CHECK(CHANNEL_COUNT == 200UL);
CHECK(vp_scan_channel_downlink(0) == 390012500UL && vp_scan_channel_downlink(199) == 394987500UL);
CHECK(vp_channel_frequency(KindUplink, 0) == 380012500UL && vp_channel_frequency(KindUplink, 199) == 384987500UL);
CHECK(vp_freq_whole_mhz(390012500UL) == 390UL && vp_freq_frac_5(390012500UL) == 1250UL);   /* 390.01250 */
CHECK(vp_freq_whole_mhz(446006250UL) == 446UL && vp_freq_frac_5(446006250UL) == 625UL);    /* 446.00625 */
CHECK(vp_pmr_channel(0) == 446006250UL && vp_pmr_channel(15) == 446193750UL);
'
```

---

### Q8. Why timed overlays are armed with a start tick and expired in the tick callback

**Problem**
A banner or text overlay that is timed with a deadline tick misbehaves when the 32-bit tick counter wraps.

**Symptoms & Logs**
Latent bug, not seen on a bench: after about 24.8 days of uptime the banner or the special text stays on
screen or never shows.

**Root Cause**
`furi_get_tick()` is a 32-bit counter. A signed comparison `(int32_t)(now - deadline) >= 0` with a
deadline stored as 0 turns false once `now >= 2^31` (24.8 days at 1 kHz).

**Code Solution**
```c
bool vp_ticks_elapsed(uint32_t now, uint32_t start, uint32_t duration) {
    return (uint32_t)(now - start) >= duration;        // modulo arithmetic: correct across the wrap
}
// armed when the event happens (flag + start tick) ...
app->alert_active = true;  app->alert_start_tick = now;
// ... and disarmed by the 10 Hz tick callback, so a stale start tick is never compared later
if(app->alert_active && vp_ticks_elapsed(now, app->alert_start_tick, furi_ms_to_ticks(ALERT_BANNER_MS)))
    app->alert_active = false;
```
The radio windows, the re-alert interval, the notification cooldown and the shake detector all use the
same helper.

**Verification & Debugging Loop**
```bash
grep -q 'return (uint32_t)(now - start) >= duration;' law_enforcement_sniffer/core/vp_util.c && echo "PASS wrap-safe elapsed" || echo "FAIL wrap-safe elapsed"
[ "$(cat law_enforcement_sniffer/*.c law_enforcement_sniffer/*/*.[ch] | grep -c '(int32_t)(now')" = 0 ] && echo "PASS no signed tick compare" || echo "FAIL signed tick compare"
python3 -I tests/probe_pure.py '
CHECK(vp_ticks_elapsed(0x100u, 0xFFFFFF00u, 0x200u) && !vp_ticks_elapsed(0x100u, 0xFFFFFF00u, 0x201u));
CHECK(vp_ticks_elapsed(1000u, 0u, 1000u) && !vp_ticks_elapsed(999u, 0u, 1000u));
'
```
Host simulation: scenario `tick_wrap_alert` sets the fake tick counter 512 ms before the 32-bit wrap (the wrap
happens inside the start-up calibration) and checks that the alert and the 5 s re-alert after it still fire.

---

### Q9. What `uplink.cfg` contains, why it is plain text, and when it is written

**Problem**
What does the saved uplink list contain, in which format, and when is it written?

**Symptoms & Logs**
0.3.x stored `last_rssi`, `peak_rssi`, `detected` per entry although the requirement is "no detection
history"; a layout change of the struct made an old file read as garbage; 0.4.x - 0.5.x used a binary
header + `uint32` array that could not be edited or inspected without a hex dump.

**Root Cause**
The file was a raw dump of an in-memory struct: persistence format and runtime layout were coupled, and
every re-detection of a known carrier looked like a "change".

**Code Solution**
Plain text, one value per line, ASCII only:
```
# Vine Politia PRO uplink list: one frequency in Hz per line
VPL3
380012500
381012500
```
```c
// parse: blank lines and '#' lines ignored; the first other line must be the magic "VPL3", else the
// whole file is rejected; afterwards each line is one uplink in Hz: not a number, off the 25 kHz grid,
// outside 380.0125-384.9875 MHz, duplicate, or list full -> skipped and counted, never fatal.
ConfigParseResult vp_config_parse(const char* buf, size_t len, FrequencyList* list);
// save: format in RAM (4 KB heap buffer), write uplink.cfg.tmp, sync, close, then storage_common_rename() onto
// uplink.cfg. That rename is NOT atomic (the firmware deletes the old file first); the loader falls back to
// uplink.cfg.tmp when uplink.cfg is missing or unusable (Q29).
bool vp_storage_save_config(VineApp* app);
```
A file bigger than 4 KB is rejected (200 lines of at most 10 digits fit in about 2.2 KB). The app writes
only when the list changed (a new carrier in SCAN_DL up to 0.9.3, the end of a calibration that discovered carriers; since 1.0 only the latter, Q62),
so a hand-edited file is not rewritten. A binary file from 0.4.x / 0.5.x has no `VPL3` line and is
rejected; the list is rediscovered in one sweep. What a power cut during a save leaves behind, and how the
next start recovers it, is Q29.

**Verification & Debugging Loop** (runs the shipped parser and formatter)
```bash
python3 -I tests/probe_pure.py '
FrequencyList l; char buf[512];
const char* t = "# c\nVPL3\n380012500\n380012500\n380025000\nabc\n384987500\n";
ConfigParseResult r = vp_config_parse(t, strlen(t), &l);
CHECK(r.header_ok && l.count == 2 && r.accepted == 2 && r.skipped == 3);   /* duplicate, off-grid, text */
const char* nohdr = "380012500\n";
r = vp_config_parse(nohdr, strlen(nohdr), &l);
CHECK(!r.header_ok && l.count == 0);                                         /* no magic: rejected whole */
const char* crlf = "VPL3\r\n380012500\r\n";
r = vp_config_parse(crlf, strlen(crlf), &l);
CHECK(r.header_ok && l.count == 1 && vp_frequency_list_at(&l, 0) == 380012500UL);          /* Windows line ends */
size_t n = vp_config_format(&l, buf, sizeof buf);
FrequencyList m; r = vp_config_parse(buf, n, &m);
CHECK(n > 0 && r.header_ok && m.count == 1 && vp_frequency_list_at(&m, 0) == 380012500UL); /* round trip */
CHECK(vp_config_format(&l, buf, 10) == 0);                                      /* too small: refuses, never overruns */
'
grep -q 'storage_common_rename(storage, CONFIG_TEMP_PATH, CONFIG_FULL_PATH)' law_enforcement_sniffer/platform/vp_storage.c && echo "PASS save = tmp + sync + rename (not atomic, see Q29)" || echo "FAIL save sequence"
```
Host simulation: `existing_list` (hand-edited file with two bad lines and a duplicate -> 3 uplinks),
`corrupt_cfg` (no magic line -> an empty list; the start mode is HYBRID since 1.0), `storage_failures` (rename / write failing: discovery still
works in RAM, the complete tmp file is kept only when uplink.cfg is absent and removed otherwise, a failed write
leaves uplink.cfg untouched, the next save contains the whole list) and the four power-cut scenarios of Q29.

---

### Q10. Settings list: callbacks, read-only rows and Back

**Problem**
The settings list shows stale values, Back closes the whole app and changes seem not to reach the radio.

**Symptoms & Logs**
Rows showed stale values after a key press on the radar; Back inside the list closed the whole app; a
change made with LEFT/RIGHT in the list appeared to be ignored by the radio.

**Root Cause**
`VariableItemList` calls a row's change callback only when the *user* changes the value;
`variable_item_set_current_value_index()` (used to refresh a row from the live state) does **not** call
it. A row created with one value (`values = 1`) behaves as a label. The list is a separate `View`: Back
inside it reaches the dispatcher's navigation callback unless the view has a `previous` callback.

**Code Solution**
```c
// 23 rows (19 in 0.9.0 - 0.9.2, Debug trace since 0.9.3; Siren tone, Safe mode and RO/EN since 1.1), in the order of the enum
//          SettingsItem (core/vp_settings_rows.h), labels and values in the language of the screens (Q70): Mode, Threshold,
//          Sensitivity, Manual level, Mute alerts, Stealth mode, Shake to mute, Siren volume, Siren tone (Q73), Quick calibration,
//          Calibrate + discover, Clear uplink list, Report on exit, Export report, Noise DL, Noise UL, Noise PMR, Antenna
//          (read-only), Debug trace (On / Off), Safe mode (On / Off, OK clears it: Q67), RO/EN (Q71), a separator, the About row
for(size_t i = 0; i < SettingsItemCount; i++) {        // one loop over one table {values, change callback} indexed by the enum
    const SettingsItem which = (SettingsItem)i;
    settings_add_item(app, vp_settings_label(which, language, scratch, sizeof(scratch)), rows[which].values, rows[which].changed);
}
settings_sync(app);                                    // copy the live state into the rows (no callbacks)
variable_item_list_set_enter_callback(list, settings_enter_callback, app);   // OK on an action row
view_set_previous_callback(variable_item_list_get_view(list), settings_previous_callback);  // -> radar

static void settings_mute_changed(VariableItem* item) {          // user changed the row
    VineApp* app = variable_item_get_context(item);
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->muted = (variable_item_get_current_value_index(item) == 1U);
    furi_mutex_release(app->state_lock);
    ...                                                           // then refresh the value text
}
```
The action rows (quick calibration, calibration + discovery, clear list) only queue a request
(`calibrate_request`, `reset_requested`) for the radio worker and switch to the radar, where the progress
is visible; while a calibration is queued or runs they do nothing. "Export Report Now" queues an export request under the lock
and shows its result in the row (Q43), the About row opens the About screen (Q44), the separator does nothing. The three noise rows and the
antenna row are read-only labels (the floors from the last calibration, the radio in use: Q48).
`settings_sync()` runs every time the list is opened.

**1.1 update.** The list has 23 rows: "Ton sirena" / "Siren Tone" follows the siren volume (Q73), "Mod sigur" / "Safe Mode" (Q67) and "RO/EN" (Q71) follow "Debug trace". The rows are added in one loop over a table indexed by `SettingsItem`, so the position of a row is its enum value by construction (the rule of Q60: a row is looked up by its position, never kept as a pointer). Every label and value is a text of the language of the screens (Q70); "Export Report Now" is "Exporta raport" / "Export Report", "Antena" is "Antena" / "Antenna", and the About row carries the credit of the About page of that language. The RO/EN switch relabels the whole list inside its own change callback (`settings_sync()`, under the recursive lock of the list).

**Verification & Debugging Loop**
```bash
# [manual] record of the version it was written for: the table of the rows is no longer in ui/vp_view_settings.c (2.0: core/vp_settings_rows.c, 30 rows); held by the logic tests and the scenario settings_view
python3 -I - <<'EOF'
import re
h = open('law_enforcement_sniffer/core/vp_settings_rows.h', encoding='utf-8').read()
c = open('law_enforcement_sniffer/ui/vp_view_settings.c', encoding='utf-8').read()
enum = re.findall(r'^\s+(SettingsItem\w+)', h[h.index('typedef enum {'):h.index('} SettingsItem;')], flags=re.M)
rows = re.findall(r'^\s+\[(SettingsItem\w+)\] = \{([^,]+), (\w+)\},', c, flags=re.M)
print('PASS' if len(enum) - 1 == 23 and [r[0] for r in rows] == enum[:-1] else 'FAIL', len(enum) - 1, 'rows, one entry each in the table of the list, in the order of the enum')
t = {name: (values, cb) for name, values, cb in rows}
print('PASS' if t['SettingsItemDebug'] == ('2', 'settings_debug_changed') and t['SettingsItemSafeMode'] == ('1', 'NULL') and t['SettingsItemLanguage'] == ('VpLanguageCount', 'settings_language_changed') and t['SettingsItemSirenTone'] == ('VpSirenToneCount', 'settings_siren_tone_changed') else 'FAIL', 'Debug trace On / Off, Safe mode read-only (OK clears it), RO/EN a switch of two, Siren tone two tones')
print('PASS' if 'for(size_t i = 0; i < SettingsItemCount; i++) {' in c and c.count('variable_item_list_add(app->settings_list') == 1 else 'FAIL', 'the rows are added in one loop over the table, by one call')
EOF
grep -q 'variable_item_list_set_enter_callback(app->settings_list, settings_enter_callback, app);' law_enforcement_sniffer/ui/vp_view_settings.c && echo "PASS enter callback" || echo "FAIL enter callback"
grep -q 'view_set_previous_callback(' law_enforcement_sniffer/ui/vp_view_settings.c && echo "PASS Back returns to the radar" || echo "FAIL previous callback"
python3 -I - <<'EOF'
c = ''.join(open(p).read() for p in sorted(__import__('glob').glob('law_enforcement_sniffer/**/*.[ch]', recursive=True)))
f = c[c.index('static void settings_enter_callback'):]; f = f[:f.index('\n}\n')]
ok = 'calibrate_request = CalibrateQuick' in f and 'calibrate_request = CalibrateFull' in f and 'reset_requested = true' in f and 'storage_' not in f
print('PASS' if ok else 'FAIL', 'action rows only queue requests (no storage I/O in the UI thread)')
EOF
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
out=$(SIM_SCENARIO=settings_view MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL the settings list: every row, its label and its value (scenario settings_view)"; exit 1; }
printf '%s\n' "$out" | grep -E "scenarios, " && echo "PASS the settings list: every row, its label and its value (scenario settings_view)"
```
Host simulation: `settings` and `about_screen` check the 23 rows, their synchronization with the live state, every change
callback, the action rows and Back.

---

### Q32. Why the 2,305-line `law_enforcement_sniffer.c` became a layered set of modules, and the rule that keeps them apart

**Problem**
Version 0.6.1 was one file of 2,305 lines that mixed grids and list arithmetic, the detector, the CC1101 calls, the SD card, two threads, two screens and the shutdown order. The request was to split it completely, with a full justification, without changing the behavior and without making the build harder than `cp -r` + `./fbt fap_law_enforcement_sniffer`.

**Symptoms & Logs**
Nothing fails at build time; the cost is in review and in verification:
* the unit tests of 0.6.1 had to cut the decision logic out of the shipped file between two text markers (`BEGIN/END PURE LOGIC`), so the tests compiled a copy of the code, not the code;
* every `static` helper in one translation unit is invisible to the linker, so an unused one is a `-Werror` failure and a dead one can only be found by reading;
* one change to the alert rules meant re-reading screens, storage and threads;
* nothing stopped UI code from calling the HAL or the pure logic from including a Furi header, so the "pure" claim was a convention, not a fact.

**Root Cause**
One file has no enforceable boundary. Three alternatives were weighed:

| Option | Verdict |
|---|---|
| keep one file and rely on comments | the status quo; boundaries stay a convention |
| a split by `#include "x.c"` (a "unity" build) | looks modular, but there is still one translation unit and no interface; rejected |
| separate `.c` / `.h` pairs, one directory per layer, one-way includes, exported names `vp_*`, rules checked by a script | chosen: the compiler enforces the interfaces, `tests/check_architecture.py` enforces the layers |

fbt compiles every `*.c` below the app folder (`GatherSources([app.sources, "!lib"])`, default glob `*.c*`, recursive), so subfolders need no entry in `application.fam`; the include root is the app folder (`CPPPATH` contains `app._appdir`), so `#include "core/vp_util.h"` works from any file.

The layers (a file may include its own layer and the layers below, never above):

| Layer | Files | Single responsibility | Lines | Project includes |
|---|---|---|---|---|
| L0 | `core/vp_config.h` | every tunable constant, the version and its build stamp (APP_VERSION_FULL), compile-time assertions (grid, timing, transmission tracking, siren, diagnostics switch, settings geometry) | 353 | C library only |
| L0 | `core/vp_util.h` `core/vp_util.c` | clamp, wrap-safe tick comparison, integer to decimal text | 49 | C library only |
| L0 | `core/vp_text.h` `core/vp_text.c` | UTF-8 stepping, folding of Romanian letters to ASCII for the fonts, word wrap on a pixel width | 218 | C library only |
| L0 | `core/vp_about.h` `core/vp_about.c` | author, brand, biography, status and quotation blocks, the Romanian page (2.0: the English page is deleted): the single source of the author data (the About accordion) | 271 | `core/vp_cc1101.h`, `core/vp_lang.h`, `core/vp_text.h` |
| L0 | `core/vp_lang.h` `core/vp_lang.c` | the two languages of the screens (Romanian, the default, and English): one table with every on-screen text in both columns, the names of the values of the settings list | 450 | `core/vp_cc1101.h`, `core/vp_channels.h`, `core/vp_datetime.h`, `core/vp_lang_pack.h`, `core/vp_siren.h` |
| L0 | `core/vp_settings_rows.h` `core/vp_settings_rows.c` | the 24 rows of the settings list in their order, and the label of each row in the language of the screens | 531 | `core/vp_cc1101.h`, `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_keys.h`, `core/vp_lang.h`, `core/vp_melody.h`, `core/vp_nmea.h`, `core/vp_prefs.h`, `core/vp_settings_text.h`, `core/vp_util.h` |
| L0 | `core/vp_prefs.h` `core/vp_prefs.c` | settings.cfg text format and tolerant parser: the language and the switches that survive a restart; keys of older versions are read and dropped (no file I/O) | 454 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_lang.h`, `core/vp_melody.h`, `core/vp_siren.h` |
| L0 | `core/vp_present.h` `core/vp_present.c` | frequency and meter arithmetic for the screens | 40 | `core/vp_util.h` |
| L0 | `core/vp_channels.h` `core/vp_channels.c` | downlink and PMR grids, uplink list, signal class (VOICE / PMR), mode cycle (Hybrid, Tetra, PMR), scan scheduler | 264 | `core/vp_config.h` |
| L0 | `core/vp_profile.h` `core/vp_profile.c` | the detection profile of a signal class (window, hits, confirmation) | 43 | `core/vp_channels.h`, `core/vp_config.h` |
| L0 | `core/vp_detect.h` `core/vp_detect.c` | RSSI to dBm, thresholds, hysteresis detector, calibration math, alert style, the siren rule (extreme peak, pause) | 288 | `core/vp_config.h`, `core/vp_util.h` |
| L0 | `core/vp_feedback.h` `core/vp_feedback.c` | calibration progress plan and percent, sonar interval | 80 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h` |
| L0 | `core/vp_keys.h` `core/vp_keys.c` | the key tables of the radar and About screens (action and "consumed" flag) | 180 | C library only |
| L0 | `core/vp_cfgtext.h` `core/vp_cfgtext.c` | uplink.cfg text format and parser (no file I/O) | 118 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_util.h` |
| L0 | `core/vp_siren.h` `core/vp_siren.c` | the siren as a pure function of time: the glide, fades and volume of the classic tone, the length and the pause | 136 | `core/vp_config.h` |
| L0 | `core/vp_cc1101.h` `core/vp_cc1101.c` | CC1101 SPI header bytes, status decoding, frequency registers, RSSI decoding, the 56-byte RSSI preset (23 register pairs), the rule that declares a module lost, the rule that says whose 5 V of the header it is | 255 | C library only |
| L0 | `core/vp_datetime.h` `core/vp_datetime.c` | a calendar date and time and the rule that decides whether the device clock may be printed | 109 | `core/vp_config.h` |
| L0 | `core/vp_safemode.h` `core/vp_safemode.c` | the crash breadcrumb: format, strict parser (2.0: the retired bit of the accelerometer probe is dropped), recovery after a crash, which feature is switched off | 250 | `core/vp_util.h` |
| L0 | `core/vp_trace.h` `core/vp_trace.c` | one line of the run trace kept on the card (tick, free heap, sanitised text, cut marker) and the limit of the file | 73 | C library only |
| L0 | `core/vp_csvlog.h` `core/vp_csvlog.c` | the session log line by line (2.0): one CSV line per event, the header, the BOM, the file names, escaping of data text | 442 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_datetime.h`, `core/vp_lang.h` |
| L0 | `core/vp_lang_pack.h` `core/vp_lang_pack.c` | the twelve language packs (2.0): the .lng format, the strict parser, one pack on the heap | 327 | `core/vp_lang.h` |
| L0 | `core/vp_nmea.h` `core/vp_nmea.c` | NMEA 0183 sentences of a GPS: checksum, talker rule ($GP / $GN only), latitude / longitude / satellites | 293 | C library only |
| L0 | `core/vp_settings_nav.h` `core/vp_settings_nav.c` | the selection and the window of the settings list in pixels (2.0): rows, text blocks, the disclaimer head and its stop | 241 | `core/vp_settings_rows.h` |
| L0 | `core/vp_telemetry.h` `core/vp_telemetry.c` | the live telemetry of the radar (1.2): confirmed events per band (TDL, TUL, PMR) and the last hit | 174 | `core/vp_channels.h`, `core/vp_util.h` |
| L0 | `core/vp_watchdog.h` `core/vp_watchdog.c` | the carrier watchdog: a carrier that never goes away is muted | 171 | `core/vp_config.h` |
| L1 | `platform/vp_state.h` `platform/vp_state.c` | `VineApp` (the shared state), view model, UI snapshot, run flag, the transmission tracker | 456 | `core/vp_cc1101.h`, `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_lang.h`, `core/vp_nmea.h`, `core/vp_prefs.h`, `core/vp_settings_rows.h`, `core/vp_siren.h`, `core/vp_telemetry.h`, `core/vp_txtrack.h`, `core/vp_watchdog.h`, `platform/vp_csvlog_file.h`, `platform/vp_power.h`, `platform/vp_sound.h` |
| L1 | `platform/vp_input.h` `platform/vp_input.c` | Furi `InputEvent` to the pure key / press enums | 60 | `core/vp_keys.h` |
| L1 | `platform/vp_alert.h` `platform/vp_alert.c` | LED / vibration alerts, siren and sonar requests, stealth | 208 | `core/vp_detect.h`, `platform/vp_state.h` |
| L1 | `platform/vp_storage.h` `platform/vp_storage.c` | uplink.cfg and settings.cfg: save (tmp + sync + rename) and load with recovery | 280 | `core/vp_cfgtext.h`, `core/vp_channels.h`, `core/vp_config.h`, `core/vp_prefs.h`, `platform/vp_state.h` |
| L1 | `platform/vp_datadir.h` `platform/vp_datadir.c` | 2.3: the app data folder made once for every writer (diagnostics, session log, melody store) | 21 | `core/vp_config.h` |
| L1 | `platform/vp_diag.h` `platform/vp_diag.c` | the breadcrumb file `lastrun.txt` and the run trace (`trace.txt` while a run is in progress, `last_trace.txt` after a clean end, `crash_trace.txt` after a crash), the stage codes (B.., R.., RP.., G.., S.., 2.0) | 371 | `core/vp_config.h`, `core/vp_safemode.h`, `core/vp_trace.h` |
| L1 | `platform/vp_radio.h` `platform/vp_radio.c` | one RSSI measurement window, the band guard | 71 | `core/vp_config.h`, `core/vp_detect.h`, `core/vp_util.h`, `platform/vp_radio_hal.h`, `platform/vp_state.h` |
| L1 | `platform/vp_cc1101_spi.h` `platform/vp_cc1101_spi.c` | the SPI link to an external CC1101: one call is one complete chip access (ready wait, strobe, register, burst, state change) | 181 | `core/vp_cc1101.h` |
| L1 | `platform/vp_radio_hal.h` `platform/vp_radio_hal.c` | dual radio: the Flipper's own CC1101 or an external CC1101 module (5 V of the header, detection, reset proof, preset, GDO2, EXTI self-test, tune, RSSI, failover to the internal chip) | 462 | `core/vp_cc1101.h`, `core/vp_config.h`, `platform/vp_cc1101_spi.h`, `platform/vp_diag.h`, `platform/vp_power.h`, `platform/vp_state.h` |
| L1 | `platform/vp_csvlog_file.h` `platform/vp_csvlog_file.c` | the session log on the card (2.0): its file, its 1 KB buffer, its writes (open, append, close) | 339 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_csvlog.h`, `core/vp_datetime.h`, `core/vp_lang.h`, `core/vp_util.h`, `platform/vp_diag.h`, `platform/vp_sysinfo.h` |
| L1 | `platform/vp_lang_store.h` `platform/vp_lang_store.c` | a language pack read from the card into the heap while it is in use (2.0) | 83 | `core/vp_config.h`, `core/vp_lang_pack.h`, `platform/vp_sysinfo.h` |
| L1 | `platform/vp_power.h` `platform/vp_power.c` | the 5 V of the GPIO header shared by the external CC1101 and the GPS (2.0) | 78 | `core/vp_cc1101.h` |
| L1 | `platform/vp_sound.h` `platform/vp_sound.c` | the speaker without a thread of the app (2.0): the siren, its preview and the beep rendered by a timer of the firmware's timer service, reaped by the main tick | 423 | `core/vp_config.h`, `core/vp_melody.h`, `core/vp_siren.h`, `platform/vp_diag.h`, `platform/vp_state.h` |
| L1 | `platform/vp_sysinfo.h` `platform/vp_sysinfo.c` | the facts of this Flipper that the About accordion shows (heap, firmware, size of the app) | 75 | `core/vp_about.h`, `core/vp_config.h` |
| L2 | `workers/vp_radio_worker.h` `workers/vp_radio_worker.c` | the radio thread: scan, detect, discovery, uplink.cfg and settings.cfg writes; every window goes to the transmission tracker | 355 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_profile.h`, `core/vp_telemetry.h`, `core/vp_util.h`, `core/vp_watchdog.h`, `platform/vp_diag.h`, `platform/vp_radio.h`, `platform/vp_radio_hal.h`, `platform/vp_state.h`, `platform/vp_storage.h`, `workers/vp_calibration.h`, `workers/vp_radio_files.h`, `workers/vp_radio_log.h`, `workers/vp_radio_tx.h` |
| L2 | `workers/vp_calibration.h` `workers/vp_calibration.c` | noise-floor calibration (quick and full, three bands) and carrier discovery, progress and sonar | 249 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_feedback.h`, `core/vp_util.h`, `platform/vp_alert.h`, `platform/vp_radio.h`, `platform/vp_radio_hal.h`, `platform/vp_state.h`, `platform/vp_storage.h`, `workers/vp_radio_log.h` |
| L2 | `workers/vp_gps.h` `workers/vp_gps.c` | the GPS thread on the USART 13 / 14 at 9600 bps (2.0): on only while the switch is On, gives everything back when it stops | 188 | `core/vp_config.h`, `core/vp_nmea.h`, `platform/vp_diag.h`, `platform/vp_power.h`, `platform/vp_state.h`, `platform/vp_sysinfo.h` |
| L2 | `workers/vp_radio_files.h` `workers/vp_radio_files.c` | the file work of the radio worker: the uplink list | 52 | `core/vp_config.h`, `platform/vp_state.h` |
| L2 | `workers/vp_radio_log.h` `workers/vp_radio_log.c` | what the radio worker writes in the session log: the events of the scan (2.0), one Alert line per transmission (2.1) | 266 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_csvlog.h`, `core/vp_lang.h`, `core/vp_nmea.h`, `core/vp_txtrack.h`, `core/vp_watchdog.h`, `platform/vp_csvlog_file.h`, `platform/vp_diag.h` |
| L3 | `ui/vp_view_radar.h` `ui/vp_view_radar.c` | the radar and calibration screens in the language of the screens: drawing, key handling, repaint tick | 159 | `core/vp_config.h`, `core/vp_detect.h`, `core/vp_keys.h`, `core/vp_telemetry.h`, `core/vp_util.h`, `platform/vp_alert.h`, `platform/vp_input.h`, `platform/vp_state.h`, `ui/vp_radar_draw.h`, `ui/vp_view_settings.h` |
| L3 | `ui/vp_view_settings.h` `ui/vp_view_settings.c` | the settings list (22 rows, looked up by position, never kept as pointers; labels and values in the language of the screens, the RO/EN switch) | 422 | `core/vp_config.h`, `core/vp_keys.h`, `core/vp_lang.h`, `core/vp_settings_nav.h`, `core/vp_settings_rows.h`, `core/vp_util.h`, `platform/vp_alert.h`, `platform/vp_diag.h`, `platform/vp_input.h`, `platform/vp_lang_store.h`, `platform/vp_melody_store.h`, `platform/vp_state.h`, `platform/vp_sysinfo.h`, `ui/vp_settings_draw.h` |
| L3 | `ui/vp_radar_draw.h` `ui/vp_radar_draw.c` | the picture of the radar, the calibration and the telemetry (1.2) | 250 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_lang.h`, `core/vp_present.h`, `core/vp_telemetry.h`, `core/vp_text.h`, `law_enforcement_sniffer_icons.h`, `platform/vp_state.h`, `ui/vp_widgets.h` |
| L3 | `ui/vp_settings_draw.h` `ui/vp_settings_draw.c` | the picture of the settings screen (1.2; 2.0: the disclaimer head, the notes, the About accordion) | 416 | `core/vp_about.h`, `core/vp_lang.h`, `core/vp_settings_nav.h`, `core/vp_settings_rows.h`, `core/vp_text.h`, `core/vp_util.h`, `law_enforcement_sniffer_icons.h`, `ui/vp_widgets.h` |
| L3 | `ui/vp_widgets.h` `ui/vp_widgets.c` | the 1-bit controls the screens are drawn with: switch, pill, button, badges (1.2) | 288 | `law_enforcement_sniffer_icons.h` |
| L4 | `app/vp_app.h` `app/vp_app.c` | allocation, view dispatcher, tick (radar, settings, GPS, the end of a sound), run loop, shutdown order | 287 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_util.h`, `platform/vp_csvlog_file.h`, `platform/vp_diag.h`, `platform/vp_lang_store.h`, `platform/vp_melody_store.h`, `platform/vp_power.h`, `platform/vp_sound.h`, `platform/vp_state.h`, `platform/vp_storage.h`, `ui/vp_view_radar.h`, `ui/vp_view_settings.h`, `workers/vp_gps.h`, `workers/vp_radio_log.h`, `workers/vp_radio_worker.h` |
| L0 | `core/vp_txtrack.h` `core/vp_txtrack.c` | one transmission = one alert (2.1): the transmissions the scan follows, one per band (TETRA uplinks, PMR), and what a window says about them (new, repeat, moved, end) | 210 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_util.h` |
| L0 | `core/vp_settings_text.h` `core/vp_settings_text.c` | the numbers of the settings screen as text (2.1) | 42 | `core/vp_util.h` |
| L2 | `workers/vp_radio_tx.h` `workers/vp_radio_tx.c` | one transmission = one alert (2.1): centring on the strongest neighbour, the alert (banner, LED, vibration, siren), the end of a transmission | 199 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_telemetry.h`, `core/vp_txtrack.h`, `core/vp_util.h`, `core/vp_watchdog.h`, `platform/vp_alert.h`, `platform/vp_radio.h`, `platform/vp_radio_hal.h`, `platform/vp_state.h`, `workers/vp_radio_log.h` |
| L0 | `core/vp_melody_fmf.h` `core/vp_melody_fmf.c` | the Flipper Music Format (.fmf) of the firmware Music Player read into the same melody table (pure, host tested) | 336 | `core/vp_melody.h` |
| L0 | `core/vp_melody.h` `core/vp_melody.c` | the custom melody: the strict .csv grammar and its limits, the fixed table of steps, the frame of a moment (pure, host tested) | 501 | `core/vp_config.h`, `core/vp_siren.h` |
| L1 | `platform/vp_melody_store.h` `platform/vp_melody_store.c` | the melodies on the card (main thread): the sounds/ folder, the example, the choice of a file in name order, its check and its hand-over to the sound | 446 | `core/vp_config.h`, `core/vp_melody.h`, `core/vp_melody_fmf.h`, `platform/vp_sound.h`, `platform/vp_state.h`, `platform/vp_sysinfo.h` |
| entry | `law_enforcement_sniffer.c` | `law_enforcement_sniffer_app()` only: allocate, run, free | 142 | `app/vp_app.h`, `core/vp_prefs.h`, `platform/vp_diag.h`, `platform/vp_state.h`, `platform/vp_storage.h` |

Measured effect: no source file exceeds 400 lines (the largest is `ui/vp_view_settings.c` since 1.1; the SPI primitives of the radio HAL moved into `platform/vp_cc1101_spi.c` in 1.1 to keep `platform/vp_radio_hal.c` under the limit); the whole `core/` layer compiles and is tested on the host without a single Furi header; `law_enforcement_sniffer.c` is the entry point only. The cost is file size, measured with `readelf -S` on the two release `.fap` files (23,796 B for 0.6.1, 32,244 B for 0.8.2, +8,445 B in section sizes): `.text` +1,488 B and `.rodata` +774 B (the splash picture is 348 B of it) are code and data that are new in 0.7.0 - 0.8.2 (splash, siren, module glue); the symbol and string tables grow by 3,796 B and the relocation tables by 2,387 B, which is metadata: every function keeps a name, every cross-module call is a relocation (the build uses `-mlong-calls -mword-relocations`). About 73 % of the growth is therefore metadata that does not occupy RAM as code does; only the allocated sections are loaded, but the loaded size was not measured on a device (TECHNICAL_GAPS 8.3). **0.9.0 update.** The layout grew from 34 (0.8.2) to 86 source files (the report, the dual-radio HAL, the buzzer thread, the key tables, the About screen); the release `.fap` of 0.9.0 is 113,984 B (TECHNICAL_GAPS 8.3), and the layer rule did not change: `tests/check_architecture.py` still passes with the same five layers.

**Code Solution**
```c
// law_enforcement_sniffer.c: the whole entry point
#include "app/vp_app.h"

int32_t vine_app_main(void* p) {
    UNUSED(p);
    VineApp* app = vp_app_alloc();
    vp_app_run(app);
    vp_app_free(app);
    return 0;
}
```
`platform/vp_state.h` owns `struct VineApp` (the shared state and its two locks); workers, views and the app layer receive the pointer, never a global. Every non-static function is named `vp_*`, is declared in the header of its module and is used by someone else; the one exception is `vine_app_main`, which fbt calls by the manifest's `entry_point`.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/check_architecture.py | tail -n 1
python3 -I - <<'PYEND'
import re
from pathlib import Path
app = Path('law_enforcement_sniffer')
entry = (app / 'law_enforcement_sniffer.c').read_text()
defs = re.findall(r'^[A-Za-z_][\w\s\*]*\([^;]*\)\s*\{', entry, flags=re.M)
print('PASS' if len(defs) == 1 and 'law_enforcement_sniffer_app' in defs[0] else 'FAIL', 'the entry file defines one function:', defs)
sizes = {str(p.relative_to(app)): len(p.read_text().splitlines()) for p in app.rglob('*') if p.suffix in ('.c', '.h')}
print('PASS' if max(sizes.values()) <= 400 else 'FAIL', '%d files, largest %s' % (len(sizes), max(sizes, key=sizes.get)))
core = ''.join(p.read_text() for p in (app / 'core').glob('*'))
print('PASS' if not re.search(r'#include\s*<(furi|gui|storage|notification)', core) and '#include "platform/' not in core else 'FAIL', 'core/ has no Furi, GUI or upward include')
PYEND
```
`tests/run_mutation_controls.py` proves that the checker can fail: it adds `#include <furi.h>` to a `core/` file, an upward include from `core/` and from `platform/`, and requires a non-zero exit each time (Q38). If a later edit fails the check, the message names the file and the include that crosses the line; move the code to the right layer instead of loosening the rule.

---

### Q33. The splash screen: a picture for at most 3 seconds that never delays the radio and never traps the user

**Problem**
Show a picture when the app starts, for at most 3 seconds, while the calibration runs in parallel, without a new build step and without the possibility of getting stuck on it.

**Symptoms & Logs**
Failure modes that this design has to exclude, each one a real way to get this wrong:
* a splash drawn from `app_main` with `furi_delay_ms(3000)` blocks the dispatcher, so keys and Back are dead for 3 s;
* a timer that is checked only in the input callback never ends the splash when nobody presses a key;
* the key that launched the app can still be held down and is delivered as the first key press, so the splash is skipped before it was seen;
* an unconsumed Back event on a view with no previous view ends the dispatcher loop (the app exits), which is the wanted behavior on the splash, and a view that consumes Back makes the app impossible to leave;
* an overlay in the wrong color: the supplied artwork has a dark background (its black pixels are the LCD's drawn pixels), so a version text and a progress bar drawn in black on it are there in the frame buffer and invisible on the screen; the overlay of 0.8.0 was written for the light placeholder picture and is the reason `SPLASH_ART_DARK` exists.

**Root Cause**
Facts read from the SDK (`view_dispatcher.c`, `scripts/flipper/assets/icon.py`):
* `fap_icon_assets="images"` makes fbt convert every PNG in `images/` into a header `law_enforcement_sniffer_icons.h` with `I_<name>` and a `.c` with the compressed bytes. The converter turns the PNG into 1-bit with Pillow (`convert("1")`, so a gray pixel would be dithered) and then inverts it: a black PNG pixel is a drawn pixel. The file must be 128 x 64. So a picture with a black background is a screen in which almost every pixel is drawn: the lettering is the *undrawn* (white) pixels, and anything the app adds on top must be drawn white (`ColorWhite`) to be seen.
* The view dispatcher delivers input to the view that owns the ongoing key, drops non-complementary events, and sends an unconsumed Back to the navigation callback; `app_tick_callback` (period `UI_TICK_MS = 100`) runs on the same thread as the input callbacks, so splash state needs no lock.
* A tick can be late by up to one period, hence the budget rule `SPLASH_MAX_MS + UI_TICK_MS <= 3000`.

**Code Solution**
```c
#define SPLASH_MAX_MS        2900U
#define SPLASH_SKIP_GUARD_MS 300U
_Static_assert((SPLASH_MAX_MS + UI_TICK_MS) <= 3000U, "The splash screen must be gone within 3 seconds");

bool vp_splash_done(uint32_t now, uint32_t start, uint32_t max_ticks, uint32_t guard_ticks, bool key_pressed, bool alert_active) {
    if(alert_active || vp_ticks_elapsed(now, start, max_ticks)) return true; // an alert (1.1, Q68) or the timer ends it
    return key_pressed && vp_ticks_elapsed(now, start, guard_ticks);       // a key ends it, after the guard
}

static bool splash_input_callback(InputEvent* event, void* context) {
    VineApp* app = context;
    if(event->key == InputKeyBack) return false;                           // never consumed: Back leaves the app
    if((event->type == InputTypeShort) || (event->type == InputTypeLong)) splash_leave_if_due(app, true);
    return true;
}
```
The splash start tick is taken in `vp_app_alloc()` before the first frame, the radio and sensor threads start in `vp_app_run()` before the dispatcher loop, so the 2.5 s calibration runs behind the picture; if it is not finished when the splash ends, the radar screen shows its CALIBRATING state for the rest. The version text and the progress bar are drawn into the empty strip at the bottom of the picture (rows y 54..63) only when `SPLASH_OVERLAY` is 1 (the default in `core/vp_config.h`): the bar (frame 84 x 4 px at x 4, y 58) on the left, the version right-aligned at x 124, y 62. Their color follows `SPLASH_ART_DARK` (1 = dark artwork, drawn white, the default and the case of the shipped picture; 0 = light artwork, drawn black); the geometry lives in `core/vp_config.h` and is used by the splash view without a coordinate of its own. Set `SPLASH_OVERLAY` to 0 if your own artwork already contains a bar and a version.

Build requirement: `scripts/flipper/assets/icon.py` compresses the bitmap with the Python module `heatshrink2` and falls back to a `heatshrink` command-line tool. If neither exists the build stops after `APPMETA` with `heatshrink: No such file or directory` (seen in the sandbox until a host-built `heatshrink` was put on `PATH`). The firmware's own icons go through the same script, so a Pi that builds Momentum normally should have one of the two (not verified on your Pi); if it does not, `pip install heatshrink2` into the Python that runs fbt fixes it.

The shipped picture is `01_DEVICE/splash_screen_128x64.png` of the supplied visual asset pack (SHA-256 `be1dc3799a2378d3c56c6e4a71a72bd11f919ec4cda77e68737838dbbdcd7d16`, 128 x 64, pure black and white; the placeholder of 0.7.0 / 0.8.0 and its generator script are gone). To replace it, use a 128 x 64 pure black-and-white PNG, keep the strip y 54..63 entirely in the background color while the overlay is on, and set `SPLASH_ART_DARK` to match: `tests/check_splash.py` fails on a stray pixel in the strip or on a picture that is blank or solid. One line of the shipped picture is not legible: the 4 px tall text under the rule (rows y 50..53) lost its shape in the 1-bit export of the pack; the 8-bit gray version of the same file (`splash_screen_128x64_aa.png`) shows it reads "RF / RSSI MONITOR".

**2.0 update.** the splash is gone (request B, Q85): the app starts on the radar; ui/vp_view_splash.c, `images/splash.png`, `tests/check_splash.py`, the overlay switches and the scenarios `splash_*` were removed. This entry is the record of 0.7.0 – 2.0 beta.

**Verification & Debugging Loop**
```bash
# [manual] the splash and the files this block runs were removed in 2.0 (Q85); the block ran up to the 2.0 beta
set -o pipefail
python3 -I tests/check_splash.py | tail -n 1
python3 -I tests/probe_pure.py 'const uint32_t s = 1000U; CHECK(!vp_splash_done(s + 29U, s, 290U, 30U, true, false)); CHECK(vp_splash_done(s + 30U, s, 290U, 30U, true, false)); CHECK(!vp_splash_done(s + 289U, s, 290U, 30U, false, false)); CHECK(vp_splash_done(s + 290U, s, 290U, 30U, false, false)); CHECK(vp_splash_done(s + 1U, s, 290U, 30U, false, true)); CHECK(vp_splash_bar_px(s + 145U, s, 290U, 118U) == 59U); CHECK(vp_splash_done(5U, 0xFFFFFFF0U, 290U, 30U, true, false) == false);' && echo "PASS the splash rule (timer, key after the guard, an alert at once, tick wrap)" || echo "FAIL the splash rule"
SIM_SCENARIO=splash_timeout MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan | tail -n 3
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
grep -q "view_dispatcher_switch_to_view(app->view_dispatcher, ViewIdRadar);" law_enforcement_sniffer/app/vp_app.c && echo "PASS the app starts on the radar" || echo "FAIL the start view"
[ -z "$(ls law_enforcement_sniffer/ui/vp_view_splash.c law_enforcement_sniffer/images/splash.png 2>/dev/null)" ] && echo "PASS the splash is gone" || echo "FAIL a splash file is still there"
```
**1.1 update.** `vp_splash_done()` takes the alert state: an alert ends the splash at once (Q68). The version text is `"v" APP_VERSION_FULL`, the release and its build stamp (Q74), up to 94 px in FontSecondary, so the progress bar is 22 px wide (84 px up to 1.0); a `_Static_assert` keeps the two apart, and `splash_overlay` measures both on the frame.

The simulation scenarios `splash_timeout`, `splash_skip`, `splash_back` and `splash_tick_wrap` run the real splash code against the real dispatcher rules: the timer ends it without a key, a key before the guard does not, Back ends the app from the splash, and the tick counter wrap in the middle of the splash does not end it early. `check_splash.py` additionally decodes the heatshrink data that fbt generated (when a built tree is available) and requires that it equals the PNG. What no host check can tell is how the picture looks on the real LCD.

---

### Q35. When may the siren sound? One signal threshold, one value to compare, three exclusions

**Problem**
The buzzer must sound only when a TETRA transmitter is extremely close, and never for a normal detection; normal detections keep the LED and vibration alert without the buzzer.

**Symptoms & Logs**
Before 0.8.0 the app had no buzzer path. The first draft of the rule invites three mistakes, visible only in use:
```
ALERT TETRA UL 381012500 Hz, peak -91 dBm          # normal detection: no sound (correct)
ALERT TETRA UL 381012500 Hz, peak -64 dBm, SIREN   # extremely close: siren
```
* comparing the live `rssi_dbm` of the screen instead of the confirming window makes the decision flicker with every sample;
* a siren on PMR446 (walkie-talkies, no police) or while the user has muted the app or switched on stealth would break the existing promises of OK-short (mute) and shake / RIGHT-long (stealth = no sound, no light).

**Root Cause**
The detector already hands the worker `window.peak_dbm`: the strongest RSSI sample of the measurement window that confirmed the alert, converted to an integer dBm by `vp_rssi_to_dbm()` (NaN and out-of-range are clamped before the cast, Q23). That is the single value to compare. The automatic detection threshold is the calibrated noise floor of the band plus `MARGIN_MAX_DB - sensitivity` dB (`MARGIN_MAX_DB` is 20, the default floor -100 dBm), so a normal detection sits in the region of -100 .. -80 dBm and `RSSI_EXTREME_THRESHOLD_DBM = -65` is the "practically next to me" level well above it. The value is a design default, not a measured distance: how many meters -65 dBm is depends on the antenna, the terminal's power and the surroundings (TECHNICAL_GAPS 3.11).

**Code Solution**
```c
#define RSSI_EXTREME_THRESHOLD_DBM (-65)
_Static_assert(RSSI_EXTREME_THRESHOLD_DBM > RSSI_MIN_DBM && RSSI_EXTREME_THRESHOLD_DBM <= RSSI_MAX_DBM, "...");

bool vp_signal_is_extreme(int32_t peak_dbm) { return peak_dbm >= RSSI_EXTREME_THRESHOLD_DBM; }   // -65 qualifies, -66 does not

// workers/vp_radio_worker.c, inside the notification cooldown:
siren = (pick->kind != KindPmr) && (style == AlertStyleFull) &&
        vp_siren_due(vp_signal_is_extreme(peak_dbm), app->siren_played, now, app->last_siren_tick,
                     furi_ms_to_ticks(SIREN_COOLDOWN_MS));
```
`AlertStyleFull` is the style produced by `vp_alert_style(muted, stealth)` only when the app is neither muted nor in stealth. The log line carries the peak and the word SIREN, so a field test can be read from the CLI `log`.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/probe_pure.py 'CHECK(!vp_signal_is_extreme(-66)); CHECK(vp_signal_is_extreme(-65)); CHECK(vp_signal_is_extreme(-64)); CHECK(vp_signal_is_extreme(RSSI_MAX_DBM)); CHECK(!vp_signal_is_extreme(RSSI_MIN_DBM)); CHECK(vp_siren_due(true, false, 0U, 0U, 1000U)); CHECK(!vp_siren_due(false, false, 0U, 0U, 1000U));'
python3 -I tests/check_source_contracts.py | tail -n 1
for scenario in siren_threshold siren_mute_stealth pmr_hybrid; do
  SIM_SCENARIO=$scenario MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan | grep -E "^== |checks|exit code" | tail -n 3 || exit 1
done
```
`siren_threshold` drives carriers at -66, -65 and -64 dBm and requires the siren only from -65 up; `siren_mute_stealth` requires no buzzer note while muted or in stealth and a siren at once after both are left; `pmr_hybrid` requires no buzzer note for a PMR alert at -65 dBm. The mutation controls change `>=` to `>`, remove the PMR exclusion and remove the style condition; each one must make a check fail (Q38).


**0.9.0 update.** The decision rule is unchanged (TETRA only, full style, extreme confirming peak). Two things were added around it: the "Siren volume" row (Off / Low / Mid / High) - with Off the alert keeps its LED and vibration and does not start the pause - and the sound itself, which is no longer a chirp inside the notification sequence but three whoops (a 1,600 -> 3,200 Hz glide) played by the buzzer thread (Q46). Where this entry says "yelp" or "buzzer note", read "whoop".

---

### Q37. The siren's lights and vibration: why the delays add up to 1200 ms and why only exported delays are used

**Problem**
The siren alert (an extremely strong TETRA uplink, volume other than Off) shows a red / blue / red LED sequence and vibrates for `ALERT_SEQUENCE_MS` = 1200 ms; the sound has to last as long as the lights. Up to 0.8.x one `NotificationSequence` (`sequence_police_yelp`) carried the lights, the vibration and the three chirps E6 -> A6 -> C7. In 0.9.0 the sound moved to the buzzer thread (Q46) and the sequence was renamed `sequence_police_lights`; the 1200 ms rule stayed, because the sound (3 whoops of 400 ms) and the lights must end together, and the 30 s pause is counted from that end (Q36).

**Symptoms & Logs**
Two defects of the first draft of the chirp sequence, both found by adding the numbers up and by checking the SDK, not by listening:
```
chirp:  e6 +60, a6 +60, c7 +100, off, +100   ->  320 ms        (x2)
chirp:  e6 +60, a6 +60, c7 +120, off         ->  240 ms
total:  320 + 320 + 240 = 880 ms, not 1200 ms
error:  'message_delay_60' undeclared (first use in this function)     [-Werror]
```
Both defects belong to the old chirp draft; the current sequence has the same arithmetic rule (delays = 1200 ms) and the same exported-delays rule, and a source contract and the scenario `siren_extreme` guard them.

**Root Cause**
`notification_messages.h` exports exactly `message_delay_1 / 10 / 25 / 50 / 100 / 250 / 500 / 1000`; there is no 60 or 120 ms delay, so a sequence with such a delay does not compile. A whoop period of 400 ms is therefore built as 250 + 100 + 50. `notification_message()` queues the sequence and returns at once; the notification thread then plays it. Vibration and LED states set by a sequence stay set until the same sequence clears them, so the last color ends with `message_vibro_off` and `message_red_0`; a sequence that ends with an output on would leave it on until the next alert.

**Code Solution**
```c
// platform/vp_alert.c: 3 whoops x (250 + 100 + 50) ms = 1200 ms = ALERT_SEQUENCE_MS
static const NotificationSequence sequence_police_lights = {
    &message_display_backlight_on,
    &message_vibro_on,
    &message_red_255,  &message_delay_250, &message_delay_100, &message_delay_50, &message_red_0,
    &message_blue_255, &message_delay_250, &message_delay_100, &message_delay_50, &message_blue_0,
    &message_red_255,  &message_delay_250, &message_delay_100, &message_delay_50, &message_vibro_off, &message_red_0,
    NULL,
};

// vp_alert_play(): the lights are queued, the sound is started by a thread flag in the same call
notification_message(app->notifier, &sequence_police_lights);
furi_thread_flags_set(furi_thread_get_id(app->buzzer_thread), BuzzerFlagSiren);
```
`notification_message_block()` exists but is deliberately not used: it would hold the radio worker for 1.2 s and the app would miss the next channels. The sound is not part of the sequence any more, so the Flipper's own speaker-volume setting no longer scales it: the app has its own volume (Off / Low / Mid / High, Q46); the vibration setting of the Flipper still applies to the lights sequence.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I - <<'KBPY'
import re
src = open('law_enforcement_sniffer/platform/vp_alert.c', encoding='utf-8').read()
body = src[src.index('sequence_police_lights = {'):]; body = body[:body.index('NULL,')]
delays = [int(n) for n in re.findall(r'message_delay_(\d+)', body)]
cfg = open('law_enforcement_sniffer/core/vp_config.h', encoding='utf-8').read()
total = int(re.search(r'ALERT_SEQUENCE_MS\s+(\d+)U', cfg).group(1))
colors = re.findall(r'message_(red|blue)_255', body)
print('PASS' if sum(delays) == total == 1200 else 'FAIL', 'delays add up to', sum(delays), 'ms, ALERT_SEQUENCE_MS =', total)
print('PASS' if colors == ['red', 'blue', 'red'] else 'FAIL', 'LED order red / blue / red:', colors)
print('PASS' if 'message_note_' not in body and 'message_sound_off' not in body else 'FAIL', 'no sound in the lights sequence (the buzzer thread plays it)')
print('PASS' if body.rstrip().endswith('&message_red_0,') and 'message_vibro_off' in body else 'FAIL', 'the sequence ends with the vibration and the LED off')
print('PASS' if 'message_delay_60' not in src and 'message_delay_120' not in src else 'FAIL', 'only delays that the firmware exports')
KBPY
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_api_symbols.py | tail -n 1
SIM_SCENARIO=siren_extreme MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan | grep -E ' 0 failures$|exit code 0'
```
The simulator records every `notification_message()` call with its messages; `siren_extreme` rebuilds the lights sequence from the recorded messages (red / blue / red, the 1200 ms sum, vibration off at the end) and checks the sound that the fake speaker recorded (three whoops, Q46). The sound quality itself (the loudness of the piezo, how sharp the sweep is) cannot be judged by any host check: listen on the device, and if the lights and the sound drift apart change only the delays and the `SIREN_*` constants together, then re-run this block.

---

### Q41. Short packet-data bursts in the 384.000-385.000 MHz uplinks: why the voice logic never sees them, and the DATA profile that does

**Problem**
The uplinks in 384.000-385.000 MHz carry short packet-data bursts: a transmission is one TDMA slot of 14.167 ms (`TETRA_SLOT_MS` = 14), sometimes a few slots, not a call of many seconds (this is the premise stated in the comment of `core/vp_config.h`; it was not measured on a device). Up to 0.8.x every uplink was judged by the voice logic: a 60 ms window, `DETECT_CONFIRM` = 3 consecutive windows with at least `MIN_HITS` = 2 samples over the threshold, and one visit per round of the whole saved list. A data burst passes between those visits or ends before the chain is complete. Two obvious fixes were rejected: lowering `DETECT_CONFIRM` for all uplinks, and a list of "data frequencies".

**Symptoms & Logs**
* No `ALERT` line and no banner although a data terminal transmits on a saved uplink. With the voice profile, one burst of about 12 samples gives `DetectNone` and `vp_detect_wants_dwell()` asks for a second window straight away; that window is empty, `below_low` clears `confirm`, and the chain never reaches 3.
* An uplink list of the owner's shape (31 voice uplinks + 3 data uplinks, as in `tests/test_pure.c`) is walked round-robin: 34 visits per round, each about 63 ms (60 ms window + about 3 ms hop overhead, an estimate as in Q12, not measured), so a data uplink was looked at about once per 2.1 s.
* With 0.9.0 the same burst is reported as, for example, `ALERT TETRA DATA UL 384012500 Hz, peak -72 dBm` (the scenario `data_band` requires the text `ALERT TETRA DATA UL`), the radar banner reads `DATA 384.01250`, and the frequency row shows `DT n` instead of `UL n`.

**Root Cause**
1. *The confirmation chain is longer than the signal.* A burst of 14 ms fits into one 60 ms window; the second and third window of the chain see nothing, so `vp_detect_update()` resets `confirm` before `need` is reached. Making the window longer does not help: it is already at least one TDMA frame (`DATA_WINDOW_MS` 60 >= `TETRA_FRAME_MS` 57).
2. *The visit interval is the list length.* The data uplinks sat inside the same round-robin as the voice uplinks. `vp_scheduler_next()` now gives the data uplinks every second uplink visit; in the 31 + 3 list a data uplink is revisited every 6th visit instead of every 34th (about 0.4 s instead of about 2.1 s, estimates from the constants). The price is paid by the voice uplinks: each is revisited every 62nd visit instead of every 34th (`tests/test_pure.c` counts 54..56 visits per voice uplink in 3400 visits). A burst that ends while the radio is on another channel is still missed; nothing here guarantees detection, and no hit rate was measured on a device.
3. *The class comes from the band, never from a list.* `vp_signal_class(kind, freq)` is `SignalData` only for `KindUplink` with `DATA_BAND_MIN_HZ <= freq <= DATA_BAND_MAX_HZ` (both ends inclusive); `KindDownlink` at 384.5 MHz is `SignalVoice`, `KindPmr` is `SignalPmr`. The saved list is produced by the downlink scan, so a hand-kept list of "data channels" would be stale for every other site; the band is a constant, checked by `_Static_assert` to lie on the uplink grid. The edges 384.000 and 385.000 MHz are not grid frequencies (the grid is x.0125 + n x 25 kHz): the 40 data channels are 384.0125 ... 384.9875 MHz, grid indices 160..199.
4. *Why not the obvious alternative.* `DETECT_CONFIRM` = 1 for every uplink would accept two samples over the threshold in a single 60 ms window on all 200 uplink channels, which is the noise case that the 3-window chain exists to reject. The DATA profile keeps the single decision but asks for more evidence inside the window: `DATA_MIN_HITS` = 4 (a 14 ms burst gives about 12 samples at 1 ms; a 3 ms spike gives at most 3, a count that the host test rejects).
5. *The siren is not excluded for DATA.* In `worker_raise_alert()` (`workers/vp_radio_worker.c`) the siren condition is `pick->kind != KindPmr` and full style and a volume other than Off and `vp_siren_due(vp_signal_is_extreme(peak_dbm), ...)`. It never asks for the signal class, and a data uplink is a `KindUplink` pick. So a DATA alert whose confirming window peaks at `RSSI_EXTREME_THRESHOLD_DBM` (-65 dBm) or higher plays the siren, and it shares `last_siren_tick` and the `SIREN_COOLDOWN_MS` pause with voice alerts (Q36). No test drives a DATA alert at -65 dBm or more (`data_band` transmits at -72 dBm); this is read from the code.
6. The 384-385 MHz range lies below the 387 MHz edge of the CC1101 data-sheet range like the whole uplink band; whether it is received reliably is open (Q30).

**Code Solution**
```c
// core/vp_config.h
#define DATA_BAND_MIN_HZ 384000000UL
#define DATA_BAND_MAX_HZ 385000000UL
#define TETRA_FRAME_MS   57U // 4 slots x 14.167 ms = 56.67 ms, rounded up
#define TETRA_SLOT_MS    14U // one slot = the shortest burst a data transmission can have
#define DATA_WINDOW_MS   60U
#define DATA_MIN_HITS    4U
#define DATA_CONFIRM     1U
_Static_assert(DATA_WINDOW_MS >= TETRA_FRAME_MS, "The data window must cover one whole TDMA frame");
_Static_assert(DATA_MIN_HITS >= MIN_HITS, "The data profile must not accept less than the voice profile");
_Static_assert((DATA_MIN_HITS * SAMPLE_DELAY_MS) < TETRA_SLOT_MS, "The needed hits must fit into one 14 ms burst");

// core/vp_channels.c
SignalClass vp_signal_class(ChannelKind kind, uint32_t freq) {
    if(kind == KindPmr) return SignalPmr;
    if((kind == KindUplink) && vp_freq_in_data_band(freq)) return SignalData;
    return SignalVoice;
}

// core/vp_profile.c: the profile follows from the class
if(vp_signal_class(kind, freq) == SignalData) {
    profile.window_ms = DATA_WINDOW_MS;  profile.need = DATA_CONFIRM;  profile.min_hits = DATA_MIN_HITS;
}
```
`scheduler_pick_uplink()` (`core/vp_channels.c`) flips `s->data_turn` after every visit while the list holds both classes (voice lane first after a reset, because `data_turn` starts false); a list with only one class stays plain round-robin. In HYBRID the uplink turns alternate with PMR turns, so data uplinks get every second uplink visit, i.e. every fourth visit overall (`test_data_band`: 100 data visits in 200 uplink visits of 400). `ui_alert_label()` in `ui/vp_view_radar.c` maps `SignalData` to `"DATA"`.

**Verification & Debugging Loop**
The probe compiles the shipped `core/vp_profile.c`, `core/vp_channels.c`, `core/vp_detect.c` and `core/vp_util.c` with a small `main()` (`tests/probe_pure.py` does not include `core/vp_profile.h`), so the `_Static_assert` lines above are evaluated by the compiler as well. The four frequencies are the neighbors of the band edges as the code classifies them; 385.0125 MHz is not even on the uplink grid, `vp_signal_class()` answers by band only.
```bash
# [manual] record of the version it was written for: the Custom band (1.2) added core/vp_custom.c to the link of vp_channels.c; the DATA profile is held by the logic tests (test_pure.c)
set -o pipefail
grep -q '_Static_assert(DATA_WINDOW_MS >= TETRA_FRAME_MS' law_enforcement_sniffer/core/vp_config.h && echo "PASS data window covers one TDMA frame" || echo "FAIL data window assert"
grep -q '_Static_assert((DATA_MIN_HITS \* SAMPLE_DELAY_MS) < TETRA_SLOT_MS' law_enforcement_sniffer/core/vp_config.h && echo "PASS data hits fit into one slot" || echo "FAIL data hits assert"
python3 -I - <<'EOF'
import re
from pathlib import Path
text = Path('law_enforcement_sniffer/workers/vp_radio_worker.c').read_text()
cond = text[text.index('siren = (pick->kind != KindPmr)'):]
cond = cond[:cond.index(');\n        if(siren)')]
ok = 'SignalData' not in cond and 'vp_signal_class' not in cond and 'KindPmr' in cond
print('PASS' if ok else 'FAIL', 'the siren condition looks at the channel kind (not PMR), never at the signal class: DATA may sound the siren')
EOF
d=$(mktemp -d /tmp/vp-q41-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include "core/vp_detect.h"
#include "core/vp_profile.h"
static int bad = 0, n = 0;
#define CHECK(c) do { n++; if(!(c)) { bad++; printf("FAIL: %s\n", #c); } } while(0)
int main(void) {
    const uint32_t f[4] = {383987500UL, 384012500UL, 384987500UL, 385012500UL};
    const SignalClass want[4] = {SignalVoice, SignalData, SignalData, SignalVoice};
    for(int i = 0; i < 4; i++) {
        const SignalClass got = vp_signal_class(KindUplink, f[i]);
        printf("%lu Hz uplink -> %s (on the uplink grid: %s)\n", (unsigned long)f[i], got == SignalData ? "DATA" : "VOICE", vp_uplink_is_valid(f[i]) ? "yes" : "no");
        CHECK(got == want[i]);
    }
    CHECK(vp_signal_class(KindDownlink, 384500000UL) == SignalVoice && vp_signal_class(KindPmr, 384500000UL) == SignalPmr);
    const DetectProfile d = vp_detect_profile(KindUplink, 384012500UL), v = vp_detect_profile(KindUplink, 383987500UL);
    printf("DATA  profile: window %u ms, need %u, min_hits %u\n", (unsigned)d.window_ms, (unsigned)d.need, (unsigned)d.min_hits);
    printf("VOICE profile: window %u ms, need %u, min_hits %u\n", (unsigned)v.window_ms, (unsigned)v.need, (unsigned)v.min_hits);
    CHECK(d.window_ms == DATA_WINDOW_MS && d.window_ms == 60U && d.need == DATA_CONFIRM && d.need == 1U && d.min_hits == DATA_MIN_HITS && d.min_hits == 4U);
    CHECK(v.window_ms == MONITOR_WINDOW_MS && v.need == DETECT_CONFIRM && v.min_hits == MIN_HITS);
    uint32_t first = 999, count = 0;
    for(uint32_t i = 0; i < CHANNEL_COUNT; i++)
        if(vp_signal_class(KindUplink, vp_channel_frequency(KindUplink, i)) == SignalData) { if(first == 999) first = i; count++; }
    printf("data channels on the grid: %lu, first index %lu\n", (unsigned long)count, (unsigned long)first);
    CHECK(count == 40U && first == 160U);
    DetectState sd = {0}, sv = {0};   /* one 14 ms burst = about 12 samples in ONE window */
    CHECK(vp_detect_update(&sd, vp_profile_window_above(&d, -72, 12, -80), false, d.need, 1000, 5000) == DetectAlert);
    CHECK(vp_detect_update(&sv, vp_profile_window_above(&v, -72, 12, -80), false, v.need, 1000, 5000) == DetectNone);
    CHECK(!vp_profile_window_above(&d, -60, 3, -80) && vp_profile_window_above(&d, -60, 4, -80));
    if(bad) { printf("FAIL %d of %d checks\n", bad, n); return 1; }
    printf("PASS %d checks: band classification, DATA and VOICE profile, one-window confirmation\n", n);
    return 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/vp_profile.c law_enforcement_sniffer/core/vp_channels.c law_enforcement_sniffer/core/vp_detect.c law_enforcement_sniffer/core/vp_util.c -o "$d/p" && "$d/p"
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
# 2.1: the DATA profile and its band were removed; the voice logic is the only one (nothing of the profile is left in the sources)
! grep -rq 'DATA_WINDOW_MS\|DATA_MIN_HITS\|SignalData' law_enforcement_sniffer && echo "PASS the DATA profile is gone from the sources" || echo "FAIL data window assert"
python3 -I tests/run_logic_tests.py | tail -n 1 | grep -q " 0 failures$" && echo "PASS the logic tests (core/, host build with the sanitizers)" || echo "FAIL the logic tests"
```
The host tests that cover the feature are `test_data_band` in `tests/test_pure.c` (band edges, class, profiles, the 31 + 3 scheduler lane, random lists) and the simulation scenario `data_band` in `tests/sim/scenarios.c` (the `DT` label, 46-54 % of the uplink visits on the data lane, a 450 ms burst series detected on both band edges and the middle, a voice uplink at 383.9875 MHz still alerting with the banner `TETRA`, twelve 2 ms spikes giving no alert). The simulation runs in real time (Q27); it is not part of this block.

---

### Q42. Shake to mute, rebuilt in 0.9.0: four strokes, any orientation, one report per gesture

**Problem**
The 0.8.2 detector counted "spikes" of the jerk between two samples (`SHAKE_JERK_MG` 1800 mg, 3 spikes in 800 ms, 1.5 s refractory). Three weaknesses: one
fast jolt (a dropped device, a bump of the table) produces several samples above the jerk threshold and counts as a gesture; the jerk between two samples depends on
the polling period (a 40 ms difference at 25 Hz is another quantity than one at 50 Hz), so the number could not be reasoned about; and the gesture toggled stealth, which
is not what the owner wants from a quick shake (mute: LED and screen stay).

**Symptoms & Logs**
* Design analysis, not a field report (nothing was run with a real sensor): with the old rule one jolt can exceed the jerk threshold on more than one sample, and any three jolts inside 800 ms (a table being knocked) counted as a gesture whatever their direction.
* The log line of the new detector: `Shake: 4 strokes, strongest 1568 mg (stroke threshold 700 mg)` (with `, gesture disabled in the settings` appended when the row "Shake = mute" is off); the strongest value is the peak dynamic acceleration of the gesture, so the owner can compare his own
  shakes with `SHAKE_PEAK_MG` (`vp_shake_last_peak_mg()`). The 1568 mg in this entry comes from the synthetic test below, not from a real shake.
* A shake toggles **mute** like OK short (the LED and the screen still alert, the vibration and the buzzer stop). One vibration pulse confirms ON, two confirm OFF. The settings row
  "Shake = mute" switches the gesture off.

**Root Cause**
1. *Absolute acceleration depends on the orientation* (1 g moves between the axes), the jerk does not, but it is a derivative of noisy samples. The detector therefore uses the
   **dynamic acceleration**: the sample minus a slowly following gravity estimate (`g += (sample - g) / SHAKE_GRAVITY_DIV`, 16, a time constant of about 0.3 s at the 50 Hz polling of `MOTION_POLL_MS` = 20 ms).
   Holding the device at any angle gives the same result, and a slow turn is absorbed by the estimate.
2. *A shake is a sequence of reversals, not of big samples.* A **stroke** is a strong sample (dynamic magnitude >= `SHAKE_PEAK_MG`, 700 mg) whose direction is opposite to the previous strong sample (negative
   dot product) or that comes after a rest (magnitude below `SHAKE_REARM_MG`, 350 mg, the hysteresis band between the two). `SHAKE_STROKES` (4) strokes inside `SHAKE_WINDOW_MS` (1200 ms), each
   `SHAKE_STROKE_GAP_MIN_MS` (60 ms) to `SHAKE_STROKE_GAP_MAX_MS` (450 ms) after the previous one, are a shake: two back-and-forth movements. A bounce (a reversal closer than 60 ms) is not counted; a pause longer than 450 ms forgets the strokes so far.
3. *One report per gesture.* After a trigger the detector needs `SHAKE_QUIET_MS` (500 ms) of rest before it counts again, so shaking on does not toggle mute five times.
4. *Integer only and wrap safe.* The arithmetic is 32-bit (no 64-bit division, no float); the elapsed times use `vp_ticks_elapsed()` (unsigned difference), so the 32-bit tick wraparound is harmless; the per-axis dynamic value is clamped to
   `SHAKE_CLAMP_MG` before it is squared, so int16 extremes cannot overflow.
5. *Not tuned on hardware.* 700 mg, 350 mg, the gaps and the window are reasoned numbers: a vigorous shake reaches 1-3 g in dynamic acceleration, walking about 0.2-0.5 g (an estimate, not a measurement with this sensor). The Flipper has **no accelerometer of its own**; the sensor is an
   external MPU-6050 family or LIS3DH on the I2C header (Q19).

**Code Solution**
```c
// core/vp_config.h
#define SHAKE_GRAVITY_DIV       16
#define SHAKE_PEAK_MG           700
#define SHAKE_REARM_MG          350
#define SHAKE_STROKES           4
#define SHAKE_WINDOW_MS         1200U
#define SHAKE_STROKE_GAP_MIN_MS 60U
#define SHAKE_STROKE_GAP_MAX_MS 450U
#define SHAKE_QUIET_MS          500U

// core/vp_shake.c (the heart of vp_shake_update)
const bool strong = (m2 >= SHAKE_PEAK_M2);
const bool calm = (m2 < SHAKE_REARM_M2);
...
bool new_stroke = !d->have_dir;                       /* after a rest, or the first strong sample */
if(d->have_dir) {
    int32_t along = 0;
    for(size_t i = 0; i < 3; i++) along += dyn[i] * d->stroke_dir[i];
    new_stroke = (along < 0);                         /* the direction reversed */
}
```
The worker (workers/vp_motion.c (removed in 2.0)) converts the `SHAKE_*_MS` constants once with `furi_ms_to_ticks()` into a `ShakeTiming`, feeds one sample per poll (a 20 ms delay plus the I2C transfer) and, on `true`, calls `vp_alert_toggle_mute()` when the gesture is enabled; the detector keeps running while the gesture is disabled, so enabling it later starts from a fresh estimate. It stops polling after
`MOTION_MAX_FAILURES` (50) consecutive failed reads (about 1 s) and ends by itself when no sensor answers at the start.

**2.0 update.** Shake to Mute and core/vp_shake.c are gone (request B, Q85). This entry is the record of 0.9.0 – 2.0 beta.

**Verification & Debugging Loop**
The program compiled the shipped core/vp_shake.c and `core/vp_util.c` with the sanitizers (a host tick is 1 ms; the real worker converts with `furi_ms_to_ticks`). It feeds synthetic motion sampled like the worker does and checks the cases above.
The broader test is the shake block of `tests/test_pure.c` (every orientation x axis x frequency x amplitude: exactly one trigger) and the simulation scenarios `sensor_lis`, `sensor_mpu`, `sensor_unknown`, `sensor_flaky`.
```bash
# [manual] Shake to Mute was removed in 2.0 (Q85); the block ran up to the 2.0 beta
set -o pipefail
d=$(mktemp -d /tmp/vp-q42-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include <string.h>
#include "core/vp_shake.h"
static int bad = 0, n = 0;
#define CHECK(c) do { n++; if(!(c)) { bad++; printf("FAIL: %s\n", #c); } } while(0)
static const ShakeTiming T = {SHAKE_WINDOW_MS, SHAKE_STROKE_GAP_MIN_MS, SHAKE_STROKE_GAP_MAX_MS, SHAKE_QUIET_MS}; /* host: 1 tick = 1 ms */
static uint32_t tt;
static int feed(ShakeDetector* s, AccelMg a) { const int r = vp_shake_update(s, &a, tt, &T) ? 1 : 0; tt += MOTION_POLL_MS; return r; }
static void rest(ShakeDetector* s, AccelMg g, int samples, int* trig) { for(int i = 0; i < samples; i++) *trig += feed(s, g); }
/* `strokes` hits of +-amp on axis `axis` (0 x, 1 y, 2 z), `pause_ms` of rest between them, gravity vector `g` */
static int gesture(ShakeDetector* s, AccelMg g, int axis, int amp, int strokes, int pause_ms) {
    int trig = 0;
    for(int k = 0; k < strokes; k++) {
        AccelMg a = g; const int16_t d = (k & 1) ? -amp : amp;
        if(axis == 0) a.x += d; else if(axis == 1) a.y += d; else a.z += d;
        trig += feed(s, a);
        rest(s, g, pause_ms / (int)MOTION_POLL_MS, &trig);
    }
    return trig;
}
int main(void) {
    const AccelMg flat = {0, 0, 1000}, on_edge = {1000, 0, 0};
    int t0 = 0;
    ShakeDetector s = {0};
    /* 1. four alternating strokes 120 ms apart: exactly one trigger, on the fourth stroke */
    tt = 0; rest(&s, flat, 50, &t0);
    CHECK(gesture(&s, flat, 0, 1500, 3, 100) == 0);              /* three strokes: not yet */
    memset(&s, 0, sizeof s); tt = 0; t0 = 0; rest(&s, flat, 50, &t0);
    const int fired = gesture(&s, flat, 0, 1500, 4, 100);
    printf("4 strokes of 1.5 g, 120 ms apart: %d trigger(s), peak %lu mg (threshold %d)\n", fired, (unsigned long)vp_shake_last_peak_mg(&s), SHAKE_PEAK_MG);
    CHECK(fired == 1);
    CHECK(vp_shake_last_peak_mg(&s) >= (uint32_t)SHAKE_PEAK_MG);
    /* 2. the same motion with the device on its edge, along another axis: the orientation does not matter */
    memset(&s, 0, sizeof s); tt = 0; t0 = 0; rest(&s, on_edge, 50, &t0);
    CHECK(gesture(&s, on_edge, 2, 1500, 4, 100) == 1);
    /* 3. one hit and return (2 strokes), a slow wave (strokes 600 ms apart: longer than the gap maximum), a hit below the peak */
    memset(&s, 0, sizeof s); tt = 0; t0 = 0; rest(&s, flat, 50, &t0);
    CHECK(gesture(&s, flat, 0, 1500, 2, 100) == 0);
    memset(&s, 0, sizeof s); tt = 0; t0 = 0; rest(&s, flat, 50, &t0);
    CHECK(gesture(&s, flat, 0, 1500, 6, 600) == 0);
    memset(&s, 0, sizeof s); tt = 0; t0 = 0; rest(&s, flat, 50, &t0);
    CHECK(gesture(&s, flat, 0, SHAKE_PEAK_MG - 100, 8, 100) == 0);
    /* 4. a gesture that goes on is reported once; after 0.5 s of rest the next one counts */
    memset(&s, 0, sizeof s); tt = 0; t0 = 0; rest(&s, flat, 50, &t0);
    int total = gesture(&s, flat, 0, 1500, 12, 100);
    printf("12 strokes in a row: %d trigger(s)\n", total);
    CHECK(total == 1);
    rest(&s, flat, 40, &total);                                   /* 800 ms of rest */
    CHECK(gesture(&s, flat, 0, 1500, 4, 100) == 1);
    /* 5. sensor decoding: 1 g reads as 1000 mg on both sensors */
    const uint8_t mpu[6] = {0x40, 0x00, 0xC0, 0x00, 0x00, 0x00}, lis[6] = {0x80, 0x3E, 0x80, 0xC1, 0x00, 0x00};
    const AccelMg m = vp_accel_from_mpu(mpu), l = vp_accel_from_lis3dh(lis);
    printf("MPU raw 0x4000 / 0xC000 -> %d / %d mg, LIS3DH raw 0x3E80 / 0xC180 -> %d / %d mg\n", m.x, m.y, l.x, l.y);
    CHECK(m.x == 1000 && m.y == -1000 && l.x == 1000 && l.y == -1000);
    CHECK(vp_mpu_who_am_i_valid(0x68) && vp_mpu_who_am_i_valid(0x73) && !vp_mpu_who_am_i_valid(0x33) && !vp_mpu_who_am_i_valid(0x00));
    if(bad) { printf("FAIL %d of %d checks\n", bad, n); return 1; }
    printf("PASS %d checks: stroke counting, orientation, rejects, one report per gesture, sensor decoding\n", n);
    return 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/vp_shake.c law_enforcement_sniffer/core/vp_util.c -o "$d/p" && "$d/p"
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
[ -z "$(ls law_enforcement_sniffer/workers/vp_motion.c law_enforcement_sniffer/core/vp_shake.c law_enforcement_sniffer/images/s_shake.png 2>/dev/null)" ] && echo "PASS the motion worker and the shake detector are gone" || echo "FAIL a motion file is still there"
! grep -rq "furi_hal_i2c_" law_enforcement_sniffer && echo "PASS no I2C call in the app" || echo "FAIL an I2C call is left"
```
If a real shake does not register, the log line shows its peak: compare it with `SHAKE_PEAK_MG`, lower the constant, rebuild, and test walking and a car for false triggers before trusting the new value.

---

### Q43. The scan report: a Markdown file, one row per channel, never a half-written file, never an invented fact

> **Status in 2.0.0.** The Markdown report was replaced by the streamed CSV session log (Q81). The modules this entry names (`vp_report*`, `vp_md*`) and the checkers `tests/check_report_md.py` / `tests/md_validate.inc` are not in the 2.0 tree; the entry stays as the record of 1.x.

**Problem**
The owner wants every scan written to the SD card as a report that people can read: the observed band and frequency, the RSSI statistics, how often the channel was seen, whether it
was above the threshold, and the author data. Since 0.9.1 the format is **Markdown** (`.md`); the CSV of 0.9.0 is gone from the app. A naive writer has five ways to produce a wrong or a dangerous file: one row per RSSI window (the radio worker measures about 15 windows per second in MONITOR_UL and more than 100 in PMR, so a long session gives
tens of thousands of rows); a table cut in the middle by a full card or by a power cut that still carries a report name; a "-127 dBm" (the value for "not measured") averaged into the statistics;
a date "2000-01-01" from a clock that was never set; and a classification the receiver cannot make (voice / data / encrypted) written as if it were measured.

**Symptoms & Logs**
* Success: `Report (at exit) saved: VinePolitia_2026-11-06_225107.md, 5000 bytes` (or `(manual)` for the settings row "Export Report Now", which shows `...` and then `Saved`). The name and the byte count in this line are an example; the 1.5 s result screen follows an export at exit.
* Failure: `Report (manual) NOT saved: Not enough space`; the exit screen shows the same short text. The texts are `No data yet`, `SD card missing`, `Not enough space`, `Cannot create folder`, `Cannot create file`, `Write error`, `Flush error`, `File size mismatch`, `Rename error`, `No free file name`, `Disabled after a crash` (safe mode, Q52) and `Report too large`
  (since 1.1 `vp_lang_export_result()` of `core/vp_lang.c`, in the language of the screens: `Spatiu insuficient`, `Lipseste cardul SD`, ... in Romanian, Q70; the log keeps English). After any of them `reports/` holds no `report.tmp` and no new `*.md` (the simulation scenario `export_failures` fails every card call in turn and checks exactly that).
* Calibration windows are observations too: they enter the report as scan windows without a threshold, so a channel that was only calibrated reads `neevaluată` in the `Activitate` column.
* Without a valid clock the file is `VinePolitia_R0000ABCD.md` (`R` + 8 hexadecimal digits of a random value), the line `Data raportului` says `indisponibilă (ceasul dispozitivului nu este setat)` and no date is printed anywhere.

**Root Cause**
1. *Aggregate, do not log.* vp_report.c (1.x, removed in 2.0) folds every observation of the same (band, frequency) into one `VpReportRecord`: the counters are separate and never merged (`scan_count`, `monitor_count`, `evaluated_count`, `detection_count`, `confirmed_count`), plus
   minimum, maximum and sum of the window peaks, the first and the last time (session-relative, milliseconds) and `active_ms`, the summed length of the windows above the threshold, which is a lower bound and not the duration of a transmission. The records are kept
   sorted by (band, frequency), so a lookup is a binary search and the export needs no sorting. Capacity: `REPORT_MAX_RECORDS` = 200 downlink + 200 uplink + 16 PMR = 416 records, about 20 KB (48 bytes each), part of the app state; a new frequency that no longer fits is counted in `dropped` and section 5 of the report says so.
2. *A value that is not a measurement never enters a statistic.* `RSSI_MIN_DBM` (-127) is what the radio layer returns for a refused frequency or for an external module that did not answer (Q48); a valid RSSI is `RSSI_MIN_DBM + 1 .. 0`. Everything else is counted in `rejected` and section 5 prints the number.
3. *No wall-clock lie.* `vp_datetime_valid()` needs a real calendar date and a year of at least `REPORT_MIN_VALID_YEAR` (2024); a clock that reads 2000-01-01 is "no clock". The session id is `S` + date and time, or `R` + 8 hexadecimal digits: never a made-up date.
4. *Only the evidence is classified.* The CC1101 measures RSSI. Every row is `UNKNOWN`; section 4 lists `VOICE` and `DATA` with a count of 0 and the reason (decoding is needed and does not exist); `Protocol` is the protocol of the band
   (`TETRA`, `PMR446`) taken from the frequency plan, not from decoding; encryption is stated to be unobservable. `Putere` is a class of the maximum RSSI (`REPORT_STRENGTH_*_DBM`: -65 / -75 / -85 / -95), not a field strength.
5. *A document made of chunks, with a builder that cannot truncate.* vp_report_md.c (1.x, removed in 2.0) formats ONE chunk per call (a heading with its table header, one table row, a paragraph; the rows of sections 2 and 3 come from vp_report_md_table.c (1.x, removed in 2.0)) with vp_md.c (1.x, removed in 2.0); text from data goes through the escaper (Q51). When something does not fit, `overflow` is set and the call fails: a chunk that did not fit is an error, never a shorter chunk, and the report is never held in memory as a whole.
6. *The write is a transaction.* vp_report_storage.c (1.x, removed in 2.0): (a) a dry pass over all chunks computes the exact size (the same `VpReportMeta` is used by both passes, so both produce the same bytes) and checks every chunk with the streaming checker; (b) the card must be mounted and have that size plus `REPORT_MIN_FREE_MARGIN` (16 KB) free; (c) `reports/` is created; (d) a name that does not exist yet is chosen (`_2` ... `_99`: the real `storage_common_rename()` deletes an existing destination, so the existence check is what protects an earlier report);
   (e) everything is written to `reports/report.tmp` through a 512-byte buffer, synced, and its size on the card compared with the dry pass; (f) only then is it renamed. A failure at any step removes `report.tmp`; a power cut can leave `report.tmp` (never a `*.md` that looks complete) and the next export overwrites it. The 0.9.0 name `export.tmp` is removed at the start of an export.
7. *Where it runs.* The report is written by the radio worker, never from a GUI callback and never under `state_lock` / `freq_list_lock` (Q34). **Report at exit** (default On, `EXPORT_AT_EXIT_DEFAULT`, not persisted) makes Back show the progress, then the result for `EXPORT_RESULT_SHOW_MS` (1.5 s); if the worker is still busy after
   `EXPORT_EXIT_TIMEOUT_MS` (20 s) the screen stops waiting, and the teardown still joins the worker (Q14). The export is a recorded operation: a crash inside it switches the export off at the next start (Q52).

**Code Solution**
```c
// platform/vp_report_storage.c: every chunk is checked before it is handed to the sink, in both passes
for(uint32_t count = 0; count < CHUNKS_LIMIT; count++) {
    const VpMdStep step = vp_report_md_next(report, meta, author, &cursor, chunk, REPORT_ROW_MAX, &length);
    if(step == VpMdDone) return ExportOk;
    if(step != VpMdChunk || length == 0U || length >= REPORT_ROW_MAX) return ExportErrFormat;
    if(!vp_md_check_chunk(&checker, chunk, length)) return ExportErrFormat;
    if(!sink(context, chunk, length)) return ExportErrWrite;
}

// the transaction (abridged)
if(storage_sd_status(storage) != FSE_OK) return ExportErrNoSd;
if(space_free < total + REPORT_MIN_FREE_MARGIN) return ExportErrNoSpace;
if(!free_name(storage, meta, report->session_id, outcome->name, path)) return ExportErrName;
result = write_temp_file(storage, report, meta, chunk, total);      // report.tmp, sync, size compared with the dry pass
if(result == ExportOk && storage_common_rename(storage, REPORT_TEMP_PATH, path) != FSE_OK) result = ExportErrRename;
if(result != ExportOk) storage_simply_remove(storage, REPORT_TEMP_PATH);   /* a failed export leaves no file behind */
```

**Verification & Debugging Loop**
The first block compiles every shipped `core/*.c` with the sanitizers and exercises the pure part: one thousand windows of one channel give one record with 500 + 500 samples, the unmeasured value is rejected, the document is walked chunk by chunk through the streaming checker (no BOM, no CR, no TAB, one table row with 1000 samples, `UNKNOWN` everywhere, no `csv` anywhere), a chunk that does not fit is an error, and the file names. The storage transaction is covered by the simulation scenarios
`export_exit_on`, `export_manual`, `export_failures`, `export_exit_failure`, `export_names`, `export_invalid_rtc` and `export_storage_boundary` (a fake card that models the firmware's delete-then-rename and fails every call in turn); the files that the app really wrote to the fake card are validated by an independent validator
(`tests/md_validate.inc`) and re-read by `tests/check_report_md.py` (Q51).
```bash
# [manual] 1.x only: the Markdown report and the files this block compiles were removed in 2.0 (the session log is CSV, Q81); the block ran at 1.1.0
set -o pipefail
d=$(mktemp -d /tmp/vp-q43-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core/vp_md.h"
#include "core/vp_report_md.h"
static int bad = 0, n = 0;
#define CHECK(c) do { n++; if(!(c)) { bad++; printf("FAIL: %s\n", #c); } } while(0)
static VpObservation obs(ChannelKind kind, uint32_t hz, int32_t dbm, VpObsKind how) {
    VpObservation o = {kind, hz, how, dbm, REPORT_NO_THRESHOLD, false, false, 60U, 0U};
    return o;
}
int main(void) {
    VpReport* rep = calloc(1, sizeof *rep);
    const VpDateTime start = {2026, 11, 6, 22, 51, 7};
    vp_report_init(rep, &start, 1U);
    /* one thousand windows of one channel = ONE record; the unmeasured value never enters a statistic */
    for(int i = 0; i < 1000; i++) {
        VpObservation o = obs(KindUplink, 381012500UL, -100 + (i % 31), (i & 1) ? VpObsMonitor : VpObsScan);
        o.elapsed_ms = (uint32_t)i * 63U;
        CHECK(vp_report_observe(rep, &o) == (i == 0 ? VpObserveCreated : VpObserveStored));
    }
    VpObservation missing = obs(KindUplink, 381012500UL, RSSI_MIN_DBM, VpObsScan);
    CHECK(vp_report_observe(rep, &missing) == VpObserveRejected);
    VpObservation pmr = obs(KindPmr, 446006250UL, -50, VpObsMonitor);
    CHECK(vp_report_observe(rep, &pmr) == VpObserveCreated);
    CHECK(rep->count == 2 && rep->observations == 1001 && rep->rejected == 1 && rep->dropped == 0);
    CHECK(rep->rec[0].scan_count == 500 && rep->rec[0].monitor_count == 500 && vp_report_samples(&rep->rec[0]) == 1000);

    /* the document, chunk by chunk, exactly as platform/vp_report_storage.c walks it: every chunk goes through the checker */
    VpReportMeta meta;
    memset(&meta, 0, sizeof meta);
    meta.generated = start; meta.generated_valid = true; meta.session_elapsed_ms = 63000U; meta.antenna = VpRadioExternal;
    meta.diag.heap_free = 91000U; meta.diag.radio_version = 0x14;
    char* doc = calloc(1, 1U << 16); size_t total = 0;
    char chunk[REPORT_ROW_MAX]; size_t len = 0;
    VpMdCursor cur = VP_MD_CURSOR_START; VpMdChecker chk; vp_md_checker_init(&chk);
    VpMdStep step;
    int chunks = 0;
    while((step = vp_report_md_next(rep, &meta, vp_author_info(meta.language), &cur, chunk, sizeof chunk, &len)) == VpMdChunk) {
        CHECK(vp_md_check_chunk(&chk, chunk, len));
        CHECK(total + len < (1U << 16));
        memcpy(doc + total, chunk, len); total += len; chunks++;
    }
    CHECK(step == VpMdDone && chunks > 10);
    printf("document: %zu bytes in %d chunks\n", total, chunks);
    CHECK(strncmp(doc, "# VINE POLI\xC8\x9AIA\n\n## Raport de scanare radio\n", 40) == 0);          /* no BOM: the first byte is '#' */
    CHECK(memchr(doc, '\r', total) == NULL && memchr(doc, '\t', total) == NULL && doc[total - 1] == '\n');
    CHECK(strstr(doc, "- **Antenă:** Externă\n") != NULL && strstr(doc, "`S20261106-225107`") != NULL);
    CHECK(strstr(doc, "| TETRA uplink | 381.012500 | 391.012500 | -100 | -85 | -70 | puternic | 1000 |") != NULL);   /* one row, 1000 samples */
    CHECK(strstr(doc, "| PMR446 | 446.006250 |") != NULL && strstr(doc, "| UNKNOWN |") != NULL);
    CHECK(strstr(doc, "VOICE | 0 |") != NULL && strstr(doc, "DATA | 0 |") != NULL);                /* the classes that would need decoding stay at 0 */
    CHECK(strstr(doc, "csv") == NULL && strstr(doc, "CSV") == NULL);
    CHECK(strstr(doc, "Heap liber la export | 91000 B") != NULL);
    /* the cursor is never allowed to run past the end, and a chunk that does not fit is an error, not a shorter chunk */
    VpMdCursor again = cur;
    CHECK(vp_report_md_next(rep, &meta, vp_author_info(meta.language), &again, chunk, sizeof chunk, &len) == VpMdDone);
    VpMdCursor small = VP_MD_CURSOR_START;
    CHECK(vp_report_md_next(rep, &meta, vp_author_info(meta.language), &small, chunk, 8U, &len) == VpMdError);
    /* 1.1: the same session in English (the language of the screens when the export was asked for, Q72) */
    meta.language = VpLanguageEn;
    VpMdCursor en = VP_MD_CURSOR_START; VpMdChecker chk_en; vp_md_checker_init(&chk_en);
    total = 0;
    while((step = vp_report_md_next(rep, &meta, vp_author_info(meta.language), &en, chunk, sizeof chunk, &len)) == VpMdChunk) {
        CHECK(vp_md_check_chunk(&chk_en, chunk, len));
        CHECK(total + len < (1U << 16));
        memcpy(doc + total, chunk, len); total += len;
    }
    doc[total] = 0;
    CHECK(step == VpMdDone && strncmp(doc, "# VINE POLI\xC8\x9AIA\n\n## Radio Scan Report\n", 38) == 0);
    CHECK(strstr(doc, "- **Antenna:** External\n") != NULL && strstr(doc, "| TETRA uplink | 381.012500 | 391.012500 | -100 | -85 | -70 | strong | 1000 |") != NULL);
    CHECK(strstr(doc, "Free heap at export | 91000 B") != NULL && strstr(doc, "puternic") == NULL);
    /* the file name: a valid clock gives the date, otherwise the session id (never a made-up date); a collision gets a new name */
    char name[REPORT_MAX_NAME];
    CHECK(vp_report_filename(name, sizeof name, &start, rep->session_id, 0) > 0 && !strcmp(name, "VinePolitia_2026-11-06_225107.md"));
    CHECK(vp_report_filename(name, sizeof name, &start, rep->session_id, 1) > 0 && !strcmp(name, "VinePolitia_2026-11-06_225107_2.md"));
    CHECK(vp_report_filename(name, sizeof name, NULL, "R0000ABCD", 0) > 0 && !strcmp(name, "VinePolitia_R0000ABCD.md"));
    const VpDateTime unset = {2000, 1, 1, 0, 0, 0};
    CHECK(!vp_datetime_valid(&unset) && vp_datetime_valid(&start));
    free(doc); free(rep);
    if(bad) { printf("FAIL %d of %d checks\n", bad, n); return 1; }
    printf("PASS %d checks: one record per channel, checked chunks, no BOM / CR / TAB, no 'csv', names, both languages\n", n);
    return 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/*.c -o "$d/p" && "$d/p"
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
[ -z "$(grep -rlE 'VinePolitia_|vp_report' law_enforcement_sniffer)" ] && echo "PASS no trace of the Markdown report in the sources" || echo "FAIL the Markdown report is still referenced"
grep -q "CSVLOG" law_enforcement_sniffer/core/vp_config.h && echo "PASS the session log (CSV) replaces it" || echo "FAIL no session log"
```
If a report is wrong in the field, read the log line of the export first (`Report (...) saved` or `NOT saved: <text>`), then section 5 (rejected measurements, dropped frequencies, the 387 MHz note) and section 7 (heap and stack headroom, crashes) of the file itself.

---

### Q44. Romanian text on a font that has no Romanian letters: real spelling in the data, folded copy on the screen, wrap by pixels

**Problem**
The owner's name ("Călin Cătălin Alexandru"), the brand ("Ciocanul lui Călin"), the biography ("DESPRE MINE"), the status line and the Sun Tzu quotation must appear in the app, spelled correctly, and in the Markdown report. The Flipper's fonts hold ASCII only: a character such as `ă`, `ș` or `ț`
is not drawn at all, so a name drawn as it is loses letters ("Clin Ctlin"). A second problem is the width: the screen is 128 pixels wide and the texts are long, so a paragraph has to be broken into lines, and a break in the middle of a two-byte letter produces an invalid string.

**Symptoms & Logs**
* The About screen with the unfolded text would show gaps where the letters are. The host simulation draws with the real Flipper fonts and checks the premise instead of assuming it: `sim_text_width(FontSecondary, "\xC4\x83") == 0` while `"a"` has a width (scenario `about_screen`, the message says "the font is expected to have no ă").
* Seen on the screen after the fix: `Calin Catalin Alexandru`, `By Ciocanul lui Calin`, `"Toate razboaiele se bazeaza pe inselaciune."` (up to 1.0 the list row of the settings was the hand-folded `ABOUT_ROW_LABEL_ASCII`; since 1.1 the row is folded from the credit of the About page of the language of the screens, `Creat de Ciocanul lui Calin` or `By Ciocanul lui Calin`). The report and the README keep `Călin Cătălin Alexandru`, `Ciocanul lui Călin` and `Internă` / `Externă`.
* A damaged text (an overlong sequence `C0 80`, a truncated lead byte, a lone continuation byte) folds to `?` characters, never to a crash or a half character: `a\xC0\x80b` becomes `a??b`.

**Root Cause**
1. *The data and the display have different needs, so they are two representations of one source.* `core/vp_about.h` holds every string as UTF-8 with the real spelling (the compiler reads the sources as UTF-8: `strlen("ă") == 2`). The screen draws `vp_ascii_fold()` of it; the report writes the original (the file is UTF-8 without a BOM, which every Markdown viewer reads as UTF-8).
   The single source of the author data is `vp_author_info(language)`: the About screen and every report read the same values, so the app cannot show one name and write another (1.1: one page per language, Q70; name, e-mail, website and brand are the same on both).
2. *The fold is a table, not a guess.* `ă â -> a`, `î -> i`, `ș ş -> s`, `ț ţ -> t` (and the capitals), typographic quotes `„ “ ” « »` -> `"`, `‘ ’` -> `'`, dashes -> `-`, the no-break space -> a space, everything else -> `?`. Both the comma-below letters (U+0219, U+021B) and the old cedilla code points (U+015F, U+0163) are folded, because Romanian text in the wild uses both.
   `vp_utf8_step()` validates every sequence (continuation bytes, overlong forms, the range up to U+10FFFF, surrogates); an invalid or truncated sequence is one unit of one byte, so the caller always makes progress.
3. *Wrapping is done on the folded text, by pixel width, with a measure that the caller supplies.* `vp_wrap_text()` is greedy: it breaks at spaces, drops the spaces between lines, honors `\n`, splits a word that is wider than a line between two characters, and gives a single over-wide character a line of its own; it never breaks inside a multibyte character (the wrap test runs on the UTF-8 original as well).
   The UI passes the canvas width function, so the pure core needs no Furi and the host test uses a fixed-pitch stand-in.
4. *Scope of the personal data.* The biography and the status line are defined in `vp_about.h`, are drawn on the About screen and appear in the README; they are **not** part of `VpAuthorInfo` and therefore never reach the report or the manifest. The quotation is an adaptation of the opening sentence of chapter I of Sun Tzu's *The Art of War*
   ("All warfare is based on deception"), labeled "adaptare" on the screen, not a quotation from a published Romanian edition.
5. *No invented contact data.* `ABOUT_EMAIL`, `ABOUT_SITE` and `ABOUT_AUTHOR_NAME` may be redefined on the compiler command line; an empty value hides its line on the screen and stays empty in the report.

**Code Solution**
```c
// core/vp_about.h (the data: real spelling)
#define ABOUT_AUTHOR_NAME     "Călin Cătălin Alexandru"
#define ABOUT_CREDIT          "Creat de " ABOUT_BRAND_NAME   // the title of the Romanian page and the last row of the list (1.1)
#define ABOUT_CREDIT_EN       "By " ABOUT_BRAND_NAME         // the English page (1.1)

// core/vp_settings_rows.c (the list row, 1.1): folded from the credit of the page, no hand-made twin to keep in step
vp_ascii_fold(vp_author_info(language)->credit, scratch, cap);

// ui/vp_view_about.c (the screen): fold once, wrap by pixels, keep the layout on the heap (Q47)
vp_ascii_fold(blocks[b].text, layout->folded, sizeof(layout->folded));
const size_t lines = vp_wrap_text(layout->folded, about_measure, &measure, ABOUT_TEXT_W, layout->wrapped, room);

// core/vp_text.c
static char fold_codepoint(uint32_t cp) {
    switch(cp) {
    case 0x0103: /* ă */ case 0x00E2: /* â */ return 'a';
    case 0x0219: /* ș */ case 0x015F: /* ş */ return 's';
    ...
    default: return '?';
    }
}
```

**Verification & Debugging Loop**
The program compiles every shipped `core/*.c` with the sanitizers and checks the cases above: the name, the brand, the quotation and every About text fold to pure ASCII without a single `?`, bad UTF-8 is safe, a full output buffer is never overrun, and the biography wraps into lines no wider than the screen, with both ends of every line on a character boundary.
The screen itself is checked by the simulation scenario `about_screen` (real fonts: the frames are compared line by line, the bottom of the scroll is found by pixel comparison, no frame violates the screen), and `test_about` in `tests/test_pure.c` pins every block and its order.
```bash
# [manual] record of the version it was written for: the English About page and its ABOUT_*_EN constants were removed in 2.0 (VP-222); the folding and the wrap are held by the logic tests
set -o pipefail
d=$(mktemp -d /tmp/vp-q44-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include <string.h>
#include "core/vp_about.h"
#include "core/vp_settings_rows.h"
#include "core/vp_text.h"
static int bad = 0, n = 0;
#define CHECK(c) do { n++; if(!(c)) { bad++; printf("FAIL: %s\n", #c); } } while(0)
/* a stand-in for the canvas: 6 px per CHARACTER (a multibyte sequence is one character), like a fixed-pitch font */
static uint32_t measure(const char* text, size_t len, void* context) {
    (void)context;
    uint32_t chars = 0;
    for(size_t i = 0; i < len;) { uint32_t cp; i += vp_utf8_step(&text[i], len - i, &cp); chars++; }
    return chars * 6U;
}
static int is_continuation(const char* p) { return (((unsigned char)*p) & 0xC0U) == 0x80U; }
int main(void) {
    char folded[400];
    /* 1. the owner's name, the brand and the biography keep the real spelling in the data and fold to pure ASCII for the screen */
    CHECK(strlen("ă") == 2 && strlen("Călin") == 6);                       /* the compiler reads the sources as UTF-8 */
    vp_ascii_fold(ABOUT_AUTHOR_NAME, folded, sizeof folded);
    printf("%s -> %s\n", ABOUT_AUTHOR_NAME, folded);
    CHECK(!strcmp(folded, "Calin Catalin Alexandru"));
    vp_ascii_fold(ABOUT_CREDIT, folded, sizeof folded);
    CHECK(!strcmp(folded, "Creat de Ciocanul lui Calin"));                   /* the Romanian page and its list row (1.1) */
    vp_ascii_fold(ABOUT_CREDIT_EN, folded, sizeof folded);
    CHECK(!strcmp(folded, "By Ciocanul lui Calin"));                         /* the English page and its list row */
    char scratch[SETTINGS_LABEL_CHARS];
    CHECK(!strcmp(vp_settings_label(SettingsItemAbout, VpLanguageRo, scratch, sizeof scratch), "Creat de Ciocanul lui Calin"));
    CHECK(!strcmp(vp_settings_label(SettingsItemAbout, VpLanguageEn, scratch, sizeof scratch), "By Ciocanul lui Calin"));
    const char* const texts[] = {ABOUT_BIO, ABOUT_STATUS, ABOUT_QUOTE, ABOUT_QUOTE_SOURCE, ABOUT_BIO_HEADING, ABOUT_STATUS_HEADING,
                                 ABOUT_BIO_EN, ABOUT_STATUS_EN, ABOUT_QUOTE_EN, ABOUT_QUOTE_SOURCE_EN, ABOUT_BIO_HEADING_EN, ABOUT_STATUS_HEADING_EN};
    for(size_t i = 0; i < sizeof texts / sizeof texts[0]; i++) {
        const size_t len = vp_ascii_fold(texts[i], folded, sizeof folded);
        CHECK(len == strlen(folded) && len < 320U);
        for(size_t k = 0; k < len; k++) CHECK((unsigned char)folded[k] < 0x80U && folded[k] != '?');
    }
    vp_ascii_fold(ABOUT_QUOTE, folded, sizeof folded);
    printf("%s\n", folded);
    CHECK(!strcmp(folded, "\"Toate razboaiele se bazeaza pe inselaciune.\""));
    vp_ascii_fold(ABOUT_QUOTE_EN, folded, sizeof folded);
    CHECK(!strcmp(folded, "\"All warfare is based on deception.\""));        /* the English page: Giles's translation (1.1) */
    /* 2. bad input never breaks it: an overlong sequence, a truncated one, a stray continuation byte, a full buffer */
    CHECK(vp_ascii_fold("a\xC0\x80" "b", folded, sizeof folded) == 4 && !strcmp(folded, "a??b"));
    CHECK(vp_ascii_fold("x\xC4", folded, sizeof folded) == 2 && !strcmp(folded, "x?"));
    CHECK(vp_ascii_fold("x\x83y", folded, sizeof folded) == 3 && !strcmp(folded, "x?y"));
    char tiny[6];
    CHECK(vp_ascii_fold("Călin Cătălin", tiny, sizeof tiny) == 5 && !strcmp(tiny, "Calin") && vp_ascii_fold("x", tiny, 0) == 0);
    /* 3. word wrap: no line wider than the screen, nothing lost, never inside a multibyte character */
    VpWrapLine lines[40];
    const uint32_t max_px = 124U;
    const size_t count = vp_wrap_text(ABOUT_BIO, measure, NULL, max_px, lines, 40U);
    printf("the biography wraps into %u lines of at most %u px\n", (unsigned)count, (unsigned)max_px);
    CHECK(count >= 5U && count < 40U);
    size_t covered = 0;
    for(size_t i = 0; i < count; i++) {
        const char* text = ABOUT_BIO + lines[i].start;
        CHECK(lines[i].len > 0 && measure(text, lines[i].len, NULL) <= max_px);
        CHECK(!is_continuation(text) && !is_continuation(text + lines[i].len));       /* both ends sit on a character boundary */
        covered += lines[i].len;
    }
    CHECK(covered + count - 1U >= strlen(ABOUT_BIO) - 8U);                            /* only the spaces between lines are dropped */
    /* a word wider than a line is split between two characters, a single over-wide character still gets a line */
    const char* const longword = "Supercalifragilisticexpialidocious";
    const size_t split = vp_wrap_text(longword, measure, NULL, 60U, lines, 40U);
    CHECK(split >= 4U);
    for(size_t i = 0; i < split; i++) CHECK(measure(longword + lines[i].start, lines[i].len, NULL) <= 60U);
    CHECK(vp_wrap_text("ă", measure, NULL, 2U, lines, 40U) == 1U && lines[0].len == 2U);
    CHECK(vp_wrap_text("", measure, NULL, 124U, lines, 40U) == 0U && vp_wrap_text("abc", measure, NULL, 124U, lines, 0U) == 0U);
    if(bad) { printf("FAIL %d of %d checks\n", bad, n); return 1; }
    printf("PASS %d checks: real spelling in the data, ASCII on the screen, safe on bad UTF-8, wrap on character boundaries\n", n);
    return 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/*.c -o "$d/p" && "$d/p"
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
grep -q "vp_ascii_fold" law_enforcement_sniffer/core/vp_text.h && echo "PASS the folding of the Romanian letters is in core/vp_text.h" || echo "FAIL vp_ascii_fold"
python3 -I tests/run_logic_tests.py | tail -n 1 | grep -q " 0 failures$" && echo "PASS the logic tests (core/, host build with the sanitizers)" || echo "FAIL the logic tests"
```
When a text shows `?` on the screen the fold table lacks that letter: add it to `fold_codepoint()` and to the probe; when a line is cut, compare `ABOUT_TEXT_W` (vp_view_about.c (1.x, removed in 2.0)) with the pixel width the canvas reports.

---

### Q49. CC1101 over SPI: the six places where a plausible register access is wrong

**Problem**
Writing a second CC1101 driver (for the external module, Q48) is mostly a matter of not repeating the classic mistakes, each of which compiles, runs and returns a plausible number. The app needs only: version check, reset, preset, frequency, RX, RSSI, idle, power-down. No transmit strobe exists in the source.

**Symptoms & Logs**
* A VERSION that reads `00` or `FF`: an empty bus (SO low or stuck high), not a "new revision".
* An RSSI that is always `-74.0 dBm`: raw 0, which a dead bus produces; or the strobe of the SRX command instead of a read.
* A tune that lands about 4 % off the channel (a 27 MHz crystal in the frequency word, where the board has 26 MHz: control `cc1101-crystal-27`): the chip listens beside the channel and the level never follows the signal.
* `External CC1101: the reset did not take effect (IOCFG0 reads 12, expected 3F)`: SRES was not executed (a line held, a module that ignores the strobe).
* The probe output below: `RSSI status register 0x34: read header F4; the same address without the burst bit (B4) is the SRX strobe, not a read`.

**Root Cause**
1. *The burst bit selects a status register.* Registers 0x30-0x3D are strobes when written and status registers when read **with** bit 6 (burst) set; without it the same header is a command. `vp_cc1101_header_read_status()` is the only function that builds that header (0xF1 for VERSION, 0xF4 for RSSI); `vp_cc1101_header_read(0x34)` would be 0xB4 = SRX | read. Control `cc1101-burst-bit-lost`.
2. *RSSI is two's complement in half decibels with an offset of 74 dB*: `(int8_t raw) / 2 - 74` (datasheet 17.3). Raw 0x00 is -74.0 dBm, 0x64 is -24.0, 0xA0 is -122.0, 0x80 is -138.0. The most believable wrong level, -74 dBm, is exactly what a dead bus reads; the HAL therefore never trusts the value without the RX state in the status byte (Q48). Control `cc1101-rssi-offset`.
3. *The status byte comes first in every access* (bit 7 = chip not ready, bits 6..4 = state). Checking it costs nothing and turns a silent failure into a `false`.
4. *Reset and power-down have rules.* SRES is followed by a wait for SO to fall (the HAL's `ext_open()` does it at the next access), and the reset is proven by IOCFG0 = 0x3F; SPWD is accepted in IDLE only and takes effect when CS goes high; SFRX in IDLE only; the synthesizer is calibrated with SCAL after every new frequency word, and the state polled until IDLE.
5. *The frequency word.* `FREQ = hz * 2^16 / 26 MHz`, truncated (the firmware truncates as well), a resolution of 396.7 Hz; the real frequency is computed back from the word and returned. 390.0125 MHz gives `0F 00 1F` and 390 012 298 Hz. The bands the firmware accepts are 281-361, 378-481 and 749-962 MHz (both ends included); an invalid frequency writes no register at all (control `cc1101-invalid-frequency-tuned`).
   The chip's **specified** bands are 300-348, 387-464 and 779-928 MHz: the TETRA uplink at 380-385 MHz is inside what the firmware accepts but below the specification, so reception there is best effort and untested.
6. *One preset, two chips, one changed byte.* The 46 bytes (18 register pairs, the terminator, 8 bytes of PATABLE) are the firmware's 2-FSK async preset with MDMCFG4 changed from 0x67 to 0xF7 (the receive filter bandwidth from 270.8 kHz to 58 kHz: a narrower filter, chosen for the 25 kHz channel grid; its effect on a real signal was not measured); the internal chip takes the array as it is, the external chip is written pair by pair and read back. No register above 0x2E is ever a preset pair.
   `tests/check_cc1101_constants.py` compares every address, the strobes, the bands, the preset (all bytes except MDMCFG4) and the pins with `lib/drivers/cc1101_regs.h`, `furi_hal_subghz.c` and the SPI configuration of the reviewed Momentum.

**Code Solution**
```c
// core/vp_cc1101.c
uint8_t vp_cc1101_header_read_status(uint8_t reg) { return (uint8_t)(VP_CC1101_READ | VP_CC1101_BURST | reg); }   // 0x31 -> 0xF1, 0x34 -> 0xF4
float vp_cc1101_rssi_dbm(uint8_t raw) { const int8_t steps = (int8_t)raw; return (steps / 2.0f) - 74.0f; }
bool vp_cc1101_version_valid(uint8_t version) { return (version == 0x14U) || (version == 0x04U); }
```

**Verification & Debugging Loop**
The program compiles the shipped `core/*.c` with the sanitizers: the header bytes, the clash between the status read and the SRX strobe, the RSSI values at the ends and in the middle, the status byte, the version, the frequency word against the integer formula, the bands (including that an invalid frequency leaves the registers untouched), the preset layout and the labels of the antenna.
The second command compares the same numbers with the firmware sources (needs the Momentum checkout).
```bash
set -o pipefail
d=$(mktemp -d /tmp/vp-q49-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include "core/vp_cc1101.h"
#include "core/vp_lang.h"
static int bad = 0, n = 0;
#define CHECK(c) do { n++; if(!(c)) { bad++; printf("FAIL: %s\n", #c); } } while(0)
int main(void) {
    /* 1. the header byte: bit 7 = read, bit 6 = burst. A status register (0x30..0x3D) shares its address with the strobes. */
    CHECK(vp_cc1101_header_write(VP_CC1101_REG_IOCFG0) == 0x02U && vp_cc1101_header_read(VP_CC1101_REG_IOCFG0) == 0x82U);
    CHECK(vp_cc1101_header_write_burst(VP_CC1101_REG_PATABLE) == 0x7EU);
    CHECK(vp_cc1101_header_read_status(VP_CC1101_STATUS_VERSION) == 0xF1U && vp_cc1101_header_read_status(VP_CC1101_STATUS_RSSI) == 0xF4U);
    printf("RSSI status register 0x34: read header %02X; the same address without the burst bit (%02X) is the SRX strobe, not a read\n", vp_cc1101_header_read_status(VP_CC1101_STATUS_RSSI), vp_cc1101_header_read(VP_CC1101_STATUS_RSSI));
    CHECK(vp_cc1101_header_read(VP_CC1101_STATUS_RSSI) == (VP_CC1101_STROBE_SRX | VP_CC1101_READ));
    /* 2. RSSI: two's complement, half a dB per step, offset -74 dB. A dead bus reads raw 0 = a believable -74 dBm. */
    CHECK(vp_cc1101_rssi_dbm(0x00U) == -74.0f && vp_cc1101_rssi_dbm(0x64U) == -24.0f && vp_cc1101_rssi_dbm(0xA0U) == -122.0f && vp_cc1101_rssi_dbm(0x80U) == -138.0f && vp_cc1101_rssi_dbm(0xFFU) == -74.5f);
    printf("raw 00 -> %.1f dBm, raw 64 -> %.1f, raw A0 -> %.1f, raw 80 -> %.1f, raw FF -> %.1f\n", vp_cc1101_rssi_dbm(0x00U), vp_cc1101_rssi_dbm(0x64U), vp_cc1101_rssi_dbm(0xA0U), vp_cc1101_rssi_dbm(0x80U), vp_cc1101_rssi_dbm(0xFFU));
    /* 3. the status byte: bit 7 = chip NOT ready, bits 6..4 = the state; an empty bus (0x00) says "ready, IDLE", never RX */
    CHECK(vp_cc1101_status_ready(0x1FU) && vp_cc1101_status_state(0x1FU) == VpCc1101StateRx && !vp_cc1101_status_ready(0x8FU) && vp_cc1101_status_state(0x00U) == VpCc1101StateIdle);
    CHECK(vp_cc1101_status_state(0x6FU) == VpCc1101StateRxOverflow && vp_cc1101_status_state(0x2FU) == VpCc1101StateTx);
    /* 4. the version: 0x14 and 0x04 only; 0x00 and 0xFF are what an empty or a stuck bus reads */
    CHECK(vp_cc1101_version_valid(0x14U) && vp_cc1101_version_valid(0x04U) && !vp_cc1101_version_valid(0x00U) && !vp_cc1101_version_valid(0xFFU) && !vp_cc1101_version_valid(0x33U));
    /* 5. the frequency word: hz * 2^16 / 26 MHz, truncated, 396.7 Hz per step; the same bands as the firmware accepts */
    uint8_t r[3] = {0, 0, 0};
    uint32_t real = vp_cc1101_frequency_regs(390012500UL, r);
    const uint32_t word = ((uint32_t)r[0] << 16) | ((uint32_t)r[1] << 8) | r[2];
    printf("390.0125 MHz -> FREQ2/1/0 = %02X %02X %02X (word %lu), the synthesizer gets %lu Hz\n", r[0], r[1], r[2], (unsigned long)word, (unsigned long)real);
    CHECK(real != 0U && real <= 390012500UL && 390012500UL - real < 397U && word == (uint32_t)(((uint64_t)390012500ULL << 16) / 26000000ULL));
    CHECK(vp_cc1101_frequency_valid(381012500UL) && vp_cc1101_frequency_valid(446006250UL) && vp_cc1101_frequency_valid(394987500UL));   /* 380-385 MHz is below the specified 387 MHz but inside what the firmware accepts */
    CHECK(!vp_cc1101_frequency_valid(0U) && !vp_cc1101_frequency_valid(200000000UL) && !vp_cc1101_frequency_valid(362000000UL) && !vp_cc1101_frequency_valid(1000000000UL));
    uint8_t untouched[3] = {0xAA, 0xBB, 0xCC};
    CHECK(vp_cc1101_frequency_regs(362000000UL, untouched) == 0U && untouched[0] == 0xAA && untouched[1] == 0xBB && untouched[2] == 0xCC);   /* an invalid frequency writes nothing */
    /* 6. the preset (2.0: 23 register pairs, Q87): the terminator, 8 bytes of PATABLE = 56 bytes, no register above 0x2E, MDMCFG4 = 0xF5 */
    const uint8_t* p = vp_cc1101_rssi_preset();
    int seen_mdmcfg4 = 0; uint8_t mdmcfg4 = 0;
    for(unsigned i = 0; i < VP_CC1101_PRESET_PAIRS; i++) {
        CHECK(p[2U * i] <= 0x2EU);
        if(p[2U * i] == 0x10U) { seen_mdmcfg4++; mdmcfg4 = p[2U * i + 1U]; }
    }
    CHECK(VP_CC1101_PRESET_BYTES == 56U && p[46] == 0x00U && p[47] == 0x00U && seen_mdmcfg4 == 1 && mdmcfg4 == 0xF5U);
    printf("preset: %u bytes, MDMCFG4 = %02X (the firmware's 2-FSK async preset has 67: 270.8 kHz RX filter -> 58 kHz)\n", (unsigned)VP_CC1101_PRESET_BYTES, mdmcfg4);
    /* 7. labels (the language table, ASCII on the screen; 2.0: no report); a value outside the enum is the internal radio */
    CHECK(!__builtin_strcmp(vp_lang_antenna(VpLanguageRo, VpRadioExternal), "Externa") && !__builtin_strcmp(vp_lang_antenna(VpLanguageEn, VpRadioExternal), "External") && !__builtin_strcmp(vp_lang_antenna(VpLanguageRo, (VpRadioSource)7), "Interna"));
    if(bad) { printf("FAIL %d of %d checks\n", bad, n); return 1; }
    printf("PASS %d checks: headers, RSSI, status, version, frequency word, preset, labels\n", n);
    return 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/*.c -lm -o "$d/p" && "$d/p"
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_cc1101_constants.py | tail -n 1
```

---

### Q51. A Markdown table breaks silently: the escaper, and three checks that do not trust each other

> **Status in 2.0.0.** The Markdown report was replaced by the streamed CSV session log (Q81). The modules this entry names (`vp_report*`, `vp_md*`) and the checkers `tests/check_report_md.py` / `tests/md_validate.inc` are not in the 2.0 tree; the entry stays as the record of 1.x.

**Problem**
A Markdown report is read in a viewer, in a repository or in a pull request, and nothing warns when its tables are wrong. A `|` inside a cell moves the following cells one column to the right, a line placed right after a table becomes one more row of it, a missing delimiter row turns the whole table into plain text, and an invalid byte can make a viewer refuse the file. The data of the report comes from places the code does not control (a file name, a quotation, a value read from a register), so "the text looks fine today" is not a property that can be left to chance.

**Symptoms & Logs**
* In a viewer: columns shifted, an extra empty column, a table printed as text with visible pipes, a heading glued to the paragraph above it.
* In the app: `Report (at exit) NOT saved: Report too large` is what a chunk that does not fit, or one that breaks a table rule, produces (`ExportErrFormat`); nothing is written to a report name.
* In the simulator and in the host tests the independent validator names the line: `line 57: 14 cells in a table of 15`, `line 80: text right after a table (a reader takes it for a row)`, `a BOM at the start`, `a table without a delimiter row`.

**Root Cause**
1. *GitHub-style tables are line based and forgiving in the wrong direction.* A row is split on every `|` that is not preceded by an odd number of backslashes (a pipe inside a code span still splits the cell); the second line must be a delimiter row; the table ends at a blank line, and a non-blank line that follows is read as one more row. A reader never reports a mistake: it shows a different table.
2. *Data must not be able to produce structure.* vp_md.c (1.x, removed in 2.0) has three entry points with three rules: `vp_md_raw()` is for the fixed structure the code itself writes (`| `, `##`), `vp_md_text()` escapes data (valid UTF-8 passes byte for byte, an invalid byte becomes `?`, a control character becomes a space, the characters Markdown reads as formatting or as a cell border get a backslash) and `vp_md_code()` writes a code span whose fence is one backtick longer than the longest run in the text, with a pipe replaced by `?` because a code span cannot carry one inside a table cell.
3. *A builder that cannot truncate.* A chunk that does not fit sets `overflow`; `vp_md_end()` returns false and the export fails with `ExportErrFormat`. A shorter table row would be a valid row with a wrong content.
4. *Three checks, no shared code.* (a) The streaming checker `vp_md_check_chunk()` runs on every chunk of both passes of the export (valid UTF-8, no NUL, no CR, a table starts after a blank line, its second line is a delimiter row with as many cells as the header, every row has the same number of cells, the first line after the table is blank). It lives in the same file as the builder, so it could share a mistake with it.
   (b) `tests/md_validate.inc` is a second implementation, written independently, with stricter rules (no TAB, no BOM, the first line is `# VINE POLIȚIA`, a blank line before and after every heading, never two blank lines in a row); the pure tests and the simulator run it over the files that the app really wrote to the fake card. (c) `tests/check_report_md.py` re-reads such a file in Python, checks the facts of the document (version, platform, session id, the 7 sections, the arithmetic of the summary against the rows, the honesty rules) and, when `markdown-it-py` is installed, parses it with a real CommonMark + tables parser and compares the number of tables and rows.
5. *What none of the three proves.* They prove the structure, not how a particular viewer draws it: no report was opened in a viewer on a phone or a PC by this project.

**Code Solution**
```c
// core/vp_md.c: the rule that turns "a table that continues a paragraph" and "text right after a table" into errors
static bool check_line(VpMdChecker* checker, const char* line, size_t length) {
    if(length > 0U && line[0] == '|') {
        const size_t cells = vp_md_table_cells(line, length);
        if(cells == 0U) return false;
        if(!checker->in_table) {
            if(!checker->previous_blank) return false;           // a table that would continue a paragraph
            checker->in_table = true; checker->cells = cells; checker->table_line = 1U;
        } else {
            if(cells != checker->cells) return false;
            if(checker->table_line == 1U && !is_delimiter_row(line, length)) return false;
            if(checker->table_line < UINT32_MAX) checker->table_line++;
        }
        checker->previous_blank = false;
        return true;
    }
    if(checker->in_table) {
        if(length != 0U || checker->table_line < 2U) return false;   // only a blank line may end a table, and not before its delimiter row
        checker->in_table = false;
    }
    checker->previous_blank = (length == 0U);
    return true;
}
```

**Verification & Debugging Loop**
The block feeds one cell with a pipe, a backslash, an LF, a TAB and emphasis, and one with Romanian letters and an invalid byte, through the escaper; the independent validator and the streaming checker must both accept the document and find the text still inside its cell. Then it gives both checkers nine documents that a reader would misread (a row with a missing cell, text after a table, no delimiter row, a delimiter cell of two dashes, a table that continues a paragraph, text after a heading, a BOM, CRLF, an overlong UTF-8 sequence) and requires the refusals. The negative controls `md-*` of `tests/run_mutation_controls.py` break the builder and the checker in the source and require the tests to fail.
If a real report looks wrong in a viewer although all of this passes, copy the file, run `python3 tests/check_report_md.py --file REPORT.md` and look at the viewer's rule for the construct that is shown wrongly: the checks encode CommonMark and the GitHub table rules, not the quirks of one program.
```bash
# [manual] 1.x only: the Markdown report and the files this block compiles were removed in 2.0 (the session log is CSV, Q81); the block ran at 1.1.0
set -o pipefail
d=$(mktemp -d /tmp/vp-q51-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include <string.h>
#include "core/vp_md.h"
#include "md_validate.inc" /* the independent validator of tests/: it shares no code with core/vp_md.c */
static int bad = 0, n = 0;
#define CHECK(c) do { n++; if(!(c)) { bad++; printf("FAIL: %s\n", #c); } } while(0)
#define HEAD "# VINE POLI\xC8\x9AIA\n\n"
/* Feeds a whole document to the builder's own streaming checker, chunk by chunk (one chunk per line here). */
static bool chunks_ok(const char* doc) {
    VpMdChecker chk; vp_md_checker_init(&chk);
    for(const char* p = doc; *p != '\0';) {
        const char* nl = strchr(p, '\n');
        const size_t len = (nl != NULL) ? (size_t)(nl - p) + 1U : strlen(p);
        if(!vp_md_check_chunk(&chk, p, len)) return false;
        p += len;
    }
    return true;
}
int main(void) {
    char buf[512]; VpMdOut o; vp_md_init(&o, buf, sizeof buf);
    vp_md_raw(&o, HEAD "| a | b |\n|---|---|\n| ");
    vp_md_text(&o, "x|y\\z\nw\t*v*");   /* a pipe, a backslash, an LF, a TAB and emphasis in ONE cell */
    vp_md_raw(&o, " | ");
    vp_md_text(&o, "Călin \xFF end");    /* the Romanian letters pass byte for byte; an invalid byte becomes '?' */
    vp_md_raw(&o, " |\n\nend\n");
    CHECK(vp_md_end(&o));
    MdFacts f;
    CHECK(md_validate(buf, o.len, &f) && f.tables == 1 && f.table_rows == 1 && f.headings == 1);
    CHECK(strstr(buf, "x\\|y\\\\z w") != NULL && strstr(buf, "Călin ? end") != NULL);
    CHECK(chunks_ok(buf));
    /* a table whose cell would carry a pipe in a code span cannot be written: the pipe becomes '?' */
    vp_md_init(&o, buf, sizeof buf); vp_md_code(&o, "a|b"); CHECK(vp_md_end(&o) && strstr(buf, "`a?b`") != NULL);
    /* the builder never truncates: a chunk that does not fit sets `overflow` and vp_md_end() says so */
    char tiny[8]; vp_md_init(&o, tiny, sizeof tiny); vp_md_raw(&o, "0123456789"); CHECK(!vp_md_end(&o) && o.overflow);
    /* documents that a reader would misread: the independent validator must refuse every one of them */
    static const char* const broken[] = {
        HEAD "| a | b |\n|---|---|\n| 1 |\n\nend\n",             /* a row with one cell too few */
        HEAD "| a | b |\n|---|---|\n| 1 | 2 |\ntext\n",         /* text right after a table: a reader takes it for one more row */
        HEAD "| a | b |\n| 1 | 2 |\n\nend\n",                  /* no delimiter row */
        HEAD "| a | b |\n|--|---|\n| 1 | 2 |\n\nend\n",         /* a delimiter cell with two dashes */
        HEAD "intro\n| a | b |\n|---|---|\n| 1 | 2 |\n\nend\n", /* a table that continues a paragraph */
        HEAD "## H\ntext right after a heading\n",
        "\xEF\xBB\xBF# VINE POLI\xC8\x9AIA\n",                    /* a BOM */
        HEAD "line\r\nnext\r\n",                                 /* CRLF */
        HEAD "bad \xC0\xAF byte\n",                              /* an overlong UTF-8 sequence */
    };
    for(size_t i = 0; i < sizeof broken / sizeof broken[0]; i++) {
        CHECK(!md_validate(broken[i], strlen(broken[i]), &f));
        if(f.why[0] == '\0') printf("document %zu was accepted\n", i);
    }
    /* the builder's own streaming checker refuses the table mistakes and the CR / overlong bytes (it does not look at BOMs or headings) */
    CHECK(!chunks_ok(broken[0]) && !chunks_ok(broken[1]) && !chunks_ok(broken[2]) && !chunks_ok(broken[3]) && !chunks_ok(broken[4]));
    CHECK(!chunks_ok(broken[7]) && !chunks_ok(broken[8]));
    if(bad) { printf("FAIL %d of %d checks\n", bad, n); return 1; }
    printf("PASS %d checks: hostile text stays in its cell, the validator refuses %zu broken documents\n", n, sizeof broken / sizeof broken[0]);
    return 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -Wno-unused-function -fsanitize=address,undefined -I law_enforcement_sniffer -I tests "$d/p.c" law_enforcement_sniffer/core/vp_md.c law_enforcement_sniffer/core/vp_datetime.c law_enforcement_sniffer/core/vp_text.c -o "$d/p" && "$d/p"
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
[ -z "$(grep -rlE 'VinePolitia_|vp_report' law_enforcement_sniffer)" ] && echo "PASS no trace of the Markdown report in the sources" || echo "FAIL the Markdown report is still referenced"
grep -q "CSVLOG" law_enforcement_sniffer/core/vp_config.h && echo "PASS the session log (CSV) replaces it" || echo "FAIL no session log"
```

---

### Q62. 1.0: three modes in the order HYBRID, MONITOR_UL ("Tetra"), PMR, no wrap, HYBRID at every start

**Problem**
Up to 0.9.3 the radar had four modes, SCAN_DL > MONITOR_UL > HYBRID > PMR, and LEFT / RIGHT went round in a circle: RIGHT on PMR came back to SCAN_DL, LEFT on SCAN_DL jumped to PMR. A start with a saved list began in MONITOR_UL, a start without one in SCAN_DL. The owner asked (2026-11-12) for three modes in the order Hibrid, Tetra, PMR, Hibrid at the start, and no wrap: LEFT on Hibrid and RIGHT on PMR must do nothing. He called the fourth mode redundant: the discovery of the stations is what BACK long already does (the full calibration).

**Symptoms & Logs**
0.9.3, from MONITOR_UL: RIGHT, RIGHT, RIGHT shows HYBRID, PMR, SCAN_DL; one more RIGHT shows MONITOR_UL again. The start log reads `v0.9.3 start: 34 uplinks loaded, mode MONITOR_UL`. 1.0: `v1.0.0 start: 34 uplinks loaded, mode HYBRID, quick calibration`; from HYBRID, RIGHT, RIGHT, RIGHT shows MONITOR_UL, PMR, PMR.

**Root Cause**
1. *A circle in the arithmetic.* `vp_mode_next()` was `(mode + 1) % ModeCount` and `vp_mode_prev()` `(mode + ModeCount - 1) % ModeCount`: the modulo is the wrap.
2. *A fourth mode that duplicated a feature.* SCAN_DL swept the 200 downlink channels and saved the uplink of every carrier it confirmed. The full calibration (BACK short, settings row "Calibrate + discover") does the same sweep, with the same confirmation, and saves the list too (`workers/vp_calibration.c`).
3. *The start mode followed the list.* `app->mode = have_list ? ModeMonitorUl : ModeScanDl;`.

**Code Solution**
```c
// core/vp_channels.h: the order of the enum IS the order of the screen (and the value index of the settings row "Mode")
typedef enum {
    ModeHybrid = 0, // alternate: one saved uplink, one PMR channel. The mode of every start.
    ModeMonitorUl, // "Tetra": watch the saved uplinks, alert on activity
    ModePmr, // watch the 16 PMR446 channels
    ModeCount,
} AppMode;
#define MODE_AT_START ModeHybrid

// core/vp_channels.c: no modulo, the ends stop
AppMode vp_mode_next(AppMode mode) {
    const uint32_t m = (uint32_t)mode;
    if(m >= (uint32_t)ModeCount) return MODE_AT_START;
    return (m + 1U < (uint32_t)ModeCount) ? (AppMode)(m + 1U) : mode; // RIGHT on the last mode does nothing
}
AppMode vp_mode_prev(AppMode mode) {
    const uint32_t m = (uint32_t)mode;
    if(m >= (uint32_t)ModeCount) return MODE_AT_START;
    return (m > 0U) ? (AppMode)(m - 1U) : mode; // LEFT on the first mode does nothing
}

// app/vp_app.c: every start
app->mode = MODE_AT_START;
```
The scheduler has no downlink case any more and the radio worker no discovery branch; "Clear uplink list" keeps the mode (MONITOR_UL then has nothing to measure until BACK short, or until the next start, which has no list and discovers by itself: Q63). The settings row "Mode" has the three values in the same order; the firmware's list never wraps, so it stops at both ends as well.

**Verification & Debugging Loop**
The program walks the modes in both directions from both ends and checks that the ends stop; the `MUT_ONLY` line puts the old wrap back in a copy and checks that the logic tests catch it. The simulation scenario `pmr_hybrid` does the same with the keys on the radar (start in HYBRID, RIGHT twice to PMR, RIGHT on PMR does nothing, LEFT twice to HYBRID, LEFT on HYBRID does nothing, six presses each way). On the device: start the app, the radar must read `Mode: HYBRID`; LEFT must not change it; RIGHT, RIGHT gives `Mode: MONITOR_UL`, `Mode: PMR`; RIGHT again must not change it.
```bash
# [manual] record of the version it was written for: vp_mode_next() / vp_mode_prev() take the Custom band switch since 1.2 (a fourth mode); the order is held by the logic tests and the mutation row mode-right-wraps
set -o pipefail
d=$(mktemp -d /tmp/vp-q62-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include <string.h>
#include "core/vp_channels.h"
int main(void) {
    int bad = 0;
    AppMode m = MODE_AT_START;
    printf("start: %s\n", vp_mode_name(m));
    if(m != ModeHybrid) { printf("FAIL: the start mode is not HYBRID\n"); bad = 1; }
    if(vp_mode_prev(m) != ModeHybrid) { printf("FAIL: LEFT on HYBRID changed the mode\n"); bad = 1; }
    printf("RIGHT:");
    for(int i = 0; i < 4; i++) { m = vp_mode_next(m); printf(" %s", vp_mode_name(m)); }
    printf("\n");
    if(m != ModePmr || vp_mode_next(ModePmr) != ModePmr) { printf("FAIL: RIGHT does not stop on PMR\n"); bad = 1; }
    if(vp_mode_next(ModeHybrid) != ModeMonitorUl || vp_mode_next(ModeMonitorUl) != ModePmr) { printf("FAIL: the order is not HYBRID, MONITOR_UL, PMR\n"); bad = 1; }
    printf("LEFT: ");
    for(int i = 0; i < 4; i++) { m = vp_mode_prev(m); printf(" %s", vp_mode_name(m)); }
    printf("\n");
    if(m != ModeHybrid) { printf("FAIL: LEFT does not stop on HYBRID\n"); bad = 1; }
    if(ModeCount != 3) { printf("FAIL: %d modes, 3 expected\n", (int)ModeCount); bad = 1; }
    if(!bad) printf("PASS: HYBRID > MONITOR_UL > PMR, no wrap, HYBRID at the start\n");
    return bad;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/vp_channels.c -o "$d/p" && "$d/p"
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" MUT_ONLY=mode-right-wraps python3 -I tests/run_mutation_controls.py fast | tail -n 2
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
grep -q "AppMode vp_mode_next(AppMode mode);" law_enforcement_sniffer/core/vp_channels.h && echo "PASS the mode order is a function of the mode alone (2.1: no Custom band)" || echo "FAIL vp_mode_next"
python3 -I tests/run_logic_tests.py | tail -n 1 | grep -q " 0 failures$" && echo "PASS the logic tests (core/, host build with the sanitizers)" || echo "FAIL the logic tests"
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" MUT_ONLY=mode-right-wraps python3 -I tests/run_mutation_controls.py fast | tail -n 1
```

---

### Q70. 1.1: two languages on a font without Romanian letters: one table, two columns, every text measured where it is drawn

**Problem**
The owner's request of 2026-11-17: the whole interface in Romanian and in English, Romanian at the first start, the English written the way an English reader expects it (Title Case, not a word-for-word copy), every text fitting the 128 x 64 screen, one central language layer, the choice kept across starts, the About page in two versions. Up to 1.0 the views drew English literals of their own (the labels and values of the settings list, the radar lines, the calibration and export screens), the one Romanian label was "Antena", and the names of the enum values came from helpers spread over three modules (`vp_siren_level_name()`, `vp_radio_source_label()` / `_ascii()`, `vp_export_result_text()`).

**Symptoms & Logs**
What a second language breaks when the texts are not in one place and are not measured:
* a literal in a view does not follow the switch, so one English word stays on a Romanian screen;
* a translation is longer than its place: the firmware's settings list draws the label in a column that ends where the value begins (66 px next to a value of 4 characters or more, 71 px next to a shorter one, 109 px on a row without a value; the value gets 37 px), so a long label runs under its value; the radar lines have 124 px;
* a Romanian letter is not drawn at all by the Flipper's fonts (Q44): "Șterge lista" would show as "terge lista".

**Root Cause**
The texts that belong to a language were owned by the code that drew them, so there was no place where a second column could be added and checked, and their widths had never been measured against the place where they are drawn.

**Code Solution**
```c
// core/vp_lang.c: one row per text, {Romanian, English}, indexed by VpStr (designated initializers: no row can slip)
static const char* const strings[VpStrCount][VpLanguageCount] = {
    [VpStrRowMode] = {"Mod", "Mode"},
    [VpStrRowClearList] = {"Sterge lista uplink", "Clear Uplink List"},
    [VpStrRowExportAtExit] = {"Raport la iesire", "Report on Exit"},
    [VpStrRowLanguage] = {"RO/EN", "RO/EN"}, // the same in both languages: whoever cannot read the screen still finds the switch
    [VpStrOn] = {"Da", "On"},
    [VpStrRadarLive] = {"ACTIV", "LIVE"},
    [VpStrCalibrating] = {"CALIBRARE", "CALIBRATING"},
    // ...
};
const char* vp_str(VpLanguage language, VpStr id); // never NULL, ASCII; a language out of range gives Romanian, an id "?"

// ui/vp_view_radar.c: the snapshot carries the language, the view has no word of its own
snprintf(line, sizeof(line), "%s: %s", vp_str(language, VpStrRadarMode), vp_lang_mode(language, snap->mode));

// core/vp_settings_rows.c: the label of a row; the About row is the credit of the About page of that language, folded
if(which == SettingsItemAbout) {
    vp_ascii_fold(vp_author_info(language)->credit, scratch, cap);
    return scratch;
}
```
The Romanian column is ASCII, written the way the screen can show it ("Sterge", "iesire"); the Markdown report is a file, not drawn by these fonts, and keeps the real spelling in its own table (Q72). What is not a word stays literal in the views and is the same in both languages: TETRA, PMR, DL / UL / DT / CH, RSSI, MHz, dBm, the sensor names. The logs stay in English (they are read with the firmware's CLI, next to the firmware's own English lines). Every text was measured with the real fonts against its column: "Mut la scuturare" (68 px in FontSecondary) is wider than 66 px, but its values are "Da" / "Nu", shorter than 4 characters, so its column is 71 px; "Calibrare + descoperire" (96 px) sits on an action row, which has no value and 109 px; the About row, "Creat de Ciocanul lui Calin" (105 px), too. The About page has two versions (`core/vp_about.c`): the Romanian one keeps the texts of 1.0.0 under the title "Creat de Ciocanul lui Călin", the English one says the same for English readers, with Sun Tzu in Lionel Giles's translation.

**Verification & Debugging Loop**
`test_lang.inc` checks every cell of the table (filled, printable ASCII, the columns different where the languages are, Title Case of the English labels and values) and the labels of the 23 rows. The simulator draws with the real fonts and measures every frame against the screen; `lang_settings_fit` sets every value of every row in both languages and measures each label against its column, `lang_first_start_ro` starts without settings.cfg and reads Romanian everywhere, `lang_radar_ro` checks the radar, the calibration screens and the alert banners in Romanian, `about_screen` reads both About pages to the end. The mutation rows `lang-default-en`, `lang-en-not-title-case`, `lang-column-copied`, `lang-label-too-wide` and `lang-ui-literal` must be caught. On the device: TECHNICAL_GAPS checklist item 43.
```bash
# [manual] record of the version it was written for: the texts are one X-macro table since 2.0 (VP-221) and ten languages come from packs (VP-219); held by the logic tests and the scenarios lang_packs, lang_radar_packs
set -o pipefail
python3 -I - <<'EOF'
import re
h = open('law_enforcement_sniffer/core/vp_lang.h', encoding='utf-8').read()
c = open('law_enforcement_sniffer/core/vp_lang.c', encoding='utf-8').read()
body = h[h.index('typedef enum {\n    // ---- the labels'):h.index('} VpStr;')]
ids = [i for i in re.findall(r'^\s+(VpStr\w+)', body, flags=re.M) if i != 'VpStrCount']
rows = {k: (ro, en) for k, ro, en in re.findall(r'\[(VpStr\w+)\] = \{"([^"]*)", "([^"]*)"\}', c)}
print('PASS' if sorted(rows) == sorted(ids) else 'FAIL', '%d texts, each with a Romanian and an English column, for %d ids' % (len(rows), len(ids)))
print('PASS' if all(t and all(31 < ord(ch) < 127 for ch in t) for pair in rows.values() for t in pair) else 'FAIL', 'every text is printable ASCII: the fonts have no Romanian letters (Q44)')
same = sorted(k for k, (ro, en) in rows.items() if ro == en)
print('PASS' if set(same) <= {'VpStrRowLanguage', 'VpStrAuto', 'VpStrManual', 'VpStrModeTetra', 'VpStrModePmr', 'VpStrExportBusy', 'VpStrExportFolder', 'VpStrRadarMan'} else 'FAIL', 'the columns differ wherever the languages do; the same in both:', ', '.join(same))
small = {'to', 'on', 'of', 'and', 'a', 'the', 'in'}
labels = [en for k, (ro, en) in rows.items() if k.startswith('VpStrRow') and k != 'VpStrRowLanguage']
print('PASS' if all(all(w[0].isupper() or w in small or not w[0].isalpha() for w in en.split()) for en in labels) else 'FAIL', 'the %d English labels of the list are in Title Case' % len(labels))
views = ''.join(open(p, encoding='utf-8').read() for p in ('law_enforcement_sniffer/ui/vp_view_radar.c', 'law_enforcement_sniffer/ui/vp_view_settings.c', 'law_enforcement_sniffer/ui/vp_view_about.c'))
print('PASS' if 'vp_str(' in views and '"Mute alerts"' not in views and '"CALIBRATING"' not in views and '"Antena"' not in views else 'FAIL', 'the views draw the texts of the table, not literals of their own')
EOF
M="${MOM:-/root/Momentum-Firmware}"
[ -d "$M/lib/u8g2" ] || { echo "SKIP (no Momentum checkout at $M)"; exit 0; }
out=$(SIM_SCENARIO=lang_first_start_ro,lang_settings_fit,lang_radar_ro,about_screen MOMENTUM_DIR="$M" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL the screens in both languages"; exit 1; }
printf '%s\n' "$out" | grep -E "^== (lang_first_start_ro|lang_settings_fit|lang_radar_ro|about_screen)|   -> |scenarios, "
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
out=$(SIM_SCENARIO=lang_packs,lang_radar_packs MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL the language packs on the list and on the radar"; exit 1; }
printf '%s\n' "$out" | grep -E "scenarios, " && echo "PASS the language packs on the list and on the radar"
```

---

### Q72. 1.1: the report in the language of the screens: real spelling in the file, one layout for both, four reports read back by a checker that shares nothing with it

> **Status in 2.0.0.** The Markdown report was replaced by the streamed CSV session log (Q81). The modules this entry names (`vp_report*`, `vp_md*`) and the checkers `tests/check_report_md.py` / `tests/md_validate.inc` are not in the 2.0 tree; the entry stays as the record of 1.x.

**Problem**
The owner's request of 2026-11-17: the exported Markdown report in the active language. Up to 1.0 the report was Romanian only, its words were literals inside vp_report_md.c (1.x, removed in 2.0) and vp_report_md_table.c (1.x, removed in 2.0), and the independent checker (`tests/check_report_md.py`, Q51) knew the Romanian vocabulary only.

**Symptoms & Logs**
The risks of a second language in a file that a program also reads: a heading that differs between the languages breaks a reader that looks for it; a table whose header and rows are written by different code loses a column in one language only; a number formatted differently in one language (a decimal comma) makes the two reports disagree; a report of an exit written in a language other than the one the owner saw on the screen.

**Root Cause**
The words of the report were mixed into the layout code, so a second language would have meant a second copy of the layout, and nothing tied the language of a report to the moment it was asked for.

**Code Solution**
```c
// core/vp_report_text.c: every text of the report, {Romanian (real spelling), English}
[VpRtTitle] = {"# VINE POLIȚIA\n\n## Raport de scanare radio\n\n", "# VINE POLIȚIA\n\n## Radio Scan Report\n\n"},
[VpRtFactAntenna] = {"\n- **Antenă:** ", "\n- **Antenna:** "},
[VpRtStrengthStrong] = {"puternic", "strong"},
[VpRtActivityConfirmed] = {"eveniment confirmat", "confirmed event"},
// core/vp_report_md.c: one layout, the words looked up in the language of the report
put(out, meta, VpRtFactVersion);
// platform/vp_report_storage.c: the language travels with the request; the radio worker took it under state_lock
meta.language = request->language;
// workers/vp_radio_worker.c
worker_export(app, snap.export_trigger, snap.prefs.language); // the report is written in the language of the screens
```
The numbers, the units, the frequencies, the Markdown syntax, `VINE POLIȚIA`, TETRA, PMR446 and the classification values `UNKNOWN` / `VOICE` / `DATA` are written by the same code in both languages, so the tables of the two reports differ in their words only. The author block comes from the About page of the same language (Q70). A text cut in pieces around a value (the line of a lost module: head, session time, tail) keeps the value in the same place in both languages.

**Verification & Debugging Loop**
The probe below compiles every shipped `core/*.c` and writes the same session twice, in Romanian and in English; Python then compares the two files table row by table row (the same number of rows and cells, the same numbers in the same cells) and checks the outline of each. `tests/check_report_md.py` runs the app in the simulator and validates four reports it wrote (an ordinary session and a session that lost its external module, each in both languages) with its own vocabulary of each language and with `markdown-it-py`. `test_lang.inc` checks every text of the report in both columns (valid UTF-8, no Romanian letter in the English one outside the names). The mutation row `report-language-ignored` must be caught.
```bash
# [manual] 1.x only: the Markdown report and the files this block compiles were removed in 2.0 (the session log is CSV, Q81); the block ran at 1.1.0
set -o pipefail
d=$(mktemp -d /tmp/vp-q72-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core/vp_about.h"
#include "core/vp_md.h"
#include "core/vp_report_md.h"
static int write_doc(const VpReport* rep, VpLanguage language, const char* path) {
    VpReportMeta meta;
    memset(&meta, 0, sizeof meta);
    const VpDateTime start = {2026, 11, 17, 21, 30, 5};
    meta.generated = start; meta.generated_valid = true; meta.session_elapsed_ms = 63000U; meta.antenna = VpRadioExternal;
    meta.diag.heap_free = 91000U; meta.diag.radio_version = 0x14; meta.language = language;
    FILE* f = fopen(path, "wb");
    if(!f) return 1;
    char chunk[REPORT_ROW_MAX]; size_t len = 0;
    VpMdCursor cur = VP_MD_CURSOR_START; VpMdChecker chk; vp_md_checker_init(&chk);
    VpMdStep step;
    while((step = vp_report_md_next(rep, &meta, vp_author_info(language), &cur, chunk, sizeof chunk, &len)) == VpMdChunk) {
        if(!vp_md_check_chunk(&chk, chunk, len)) { fclose(f); return 2; }
        fwrite(chunk, 1, len, f);
    }
    fclose(f);
    return step == VpMdDone ? 0 : 3;
}
int main(int argc, char** argv) {
    (void)argc;
    VpReport* rep = calloc(1, sizeof *rep);
    const VpDateTime start = {2026, 11, 17, 21, 30, 5};
    vp_report_init(rep, &start, 1U);
    for(int i = 0; i < 300; i++) {
        VpObservation o = {KindUplink, 381012500UL + (uint32_t)(i % 3) * 25000UL, VpObsMonitor, -100 + (i % 37), -96, (i % 50) == 0, false, 60U, (uint32_t)i * 63U};
        vp_report_observe(rep, &o);
    }
    VpObservation pmr = {KindPmr, 446006250UL, VpObsMonitor, -50, -90, true, false, 6U, 900U};
    vp_report_observe(rep, &pmr);
    const int ro = write_doc(rep, VpLanguageRo, argv[1]), en = write_doc(rep, VpLanguageEn, argv[2]);
    free(rep);
    printf("%s two documents of the same session (ro %d, en %d), every chunk through the checker\n", (ro || en) ? "FAIL" : "PASS", ro, en);
    return (ro || en) ? 1 : 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/*.c -o "$d/p" && "$d/p" "$d/ro.md" "$d/en.md"
python3 -I - "$d/ro.md" "$d/en.md" <<'EOF'
import re, sys
ro, en = (open(p, encoding='utf-8').read() for p in sys.argv[1:3])
def rows(t): return [[c.strip() for c in l.strip('|').split('|')] for l in t.splitlines() if l.startswith('|') and not l.startswith('|---')]
def number(c): return re.fullmatch(r'[-+]?\d+(\.\d+)?( B| ms| dBm)?', c) is not None
r, e = rows(ro), rows(en)
same_shape = len(r) == len(e) and all(len(a) == len(b) for a, b in zip(r, e))
print('PASS' if same_shape else 'FAIL', 'the same %d table rows with the same number of cells in both languages' % len(r))
print('PASS' if same_shape and all(x == y for a, b in zip(r, e) for x, y in zip(a, b) if number(x) or number(y)) else 'FAIL', 'every number sits in the same cell of both reports')
print('PASS' if ro.startswith('# VINE POLIȚIA\n\n## Raport de scanare radio\n') and en.startswith('# VINE POLIȚIA\n\n## Radio Scan Report\n') else 'FAIL', 'the title of each language')
print('PASS' if '- **Antenă:** Externă' in ro and '- **Antenna:** External' in en and 'ș' not in en.replace('POLIȚIA', '') .replace('Călin', '') else 'FAIL', 'the facts in each language; no Romanian word in the English report')
print('PASS' if [l for l in ro.splitlines() if l.startswith('## ')][1:] and len([l for l in ro.splitlines() if l.startswith('#')]) == len([l for l in en.splitlines() if l.startswith('#')]) else 'FAIL', 'the same outline (%d headings)' % len([l for l in en.splitlines() if l.startswith('#')]))
EOF
grep -q "meta.language = request->language;" law_enforcement_sniffer/platform/vp_report_storage.c && echo "PASS the report is written in the language of its request" || echo "FAIL the language of the request"
M="${MOM:-/root/Momentum-Firmware}"
[ -d "$M/lib/u8g2" ] || { echo "SKIP (no Momentum checkout at $M)"; exit 0; }
out=$(MOMENTUM_DIR="$M" python3 -I tests/check_report_md.py 2>&1) || { printf '%s\n' "$out" | tail -n 15; echo "FAIL the four reports of the simulator"; exit 1; }
printf '%s\n' "$out" | grep -E "^(markdown-it-py|export_exit_on|ext_lost_fails_over|[0-9]+ checks)"
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
[ -z "$(grep -rlE 'VinePolitia_|vp_report' law_enforcement_sniffer)" ] && echo "PASS no trace of the Markdown report in the sources" || echo "FAIL the Markdown report is still referenced"
grep -q "CSVLOG" law_enforcement_sniffer/core/vp_config.h && echo "PASS the session log (CSV) replaces it" || echo "FAIL no session log"
```

---

## [Agent-Runtime] — Memory, Lifecycle, Performance

### Q84. 2.0 (request B): the siren without a thread: a timer of the firmware's timer service, reaped by the main tick

**Problem**
The thread `LesBuzzer` held 2 KB of stack for the whole run to play a sound a few times an hour. Request B asked for the sound in
`app_tick_callback` with `furi_get_tick()`, keeping the classic tone and the organ tone exactly as they are.

**Symptoms & Logs**
The main tick runs every `UI_TICK_MS` (100 ms); the classic whoops need a frame every 10 ms, the organ theme every 5 ms (its
22 ms grace notes and 8 ms gates). Rendering in the tick would play one frame in ten: the tones would not be the same.

**Root Cause**
Firmware facts (read in `furi/core/timer.c`, `targets/f7/furi_hal/furi_hal_speaker.c`, `targets/f7/inc/FreeRTOSConfig.h`, and
checked by `tests/check_firmware_facts.py`): a FuriTimer callback runs in the Timer Service task (1 KB stack, priority 2);
`furi_timer_stop()` only queues a command, `furi_timer_flush()` waits until the service has run a function queued behind it;
every speaker call `furi_check`s that the caller is the thread that acquired the speaker. So the whole sound — acquire, frames,
release — must happen in the timer service, without waiting (every timer of the system shares it) and without logging (1 KB).

**Code Solution**
```c
// platform/vp_sound.c
static void sound_timer_callback(void* context) {              // every frame of the session, in the timer service
    VineApp* app = context; VpSound* sound = &app->sound;
    if(sound_flag(&sound->done)) return;                         // the tick stops the timer
    if(!sound->held) {
        if(!furi_hal_speaker_acquire(0U)) { sound->busy = true; sound_set_flag(&sound->done); return; } // never waits
        sound->held = true; sound->started = furi_get_tick();
    }
    if(sound->fading) sound_fade_frame(sound);                   // SIREN_RELEASE_MS in SIREN_FRAME_MS steps, then release
    else if(sound->kind == VpSoundConfirm) sound_confirm_frame(app, sound);
    else sound_tone_frame(app, sound);                           // the whoops, a melody or the error beep (2.0: vp_siren_tone_frame)
}
static void sound_reap(VpSound* sound) {                         // the main tick, once `done` is set
    furi_timer_stop(sound->timer);
    furi_timer_flush();                                          // no callback of this session runs any more
    if(sound->kind != VpSoundConfirm) vp_diag_leave(VpOpSiren);
    sound->active = false;
}
```
`vp_sound_request()` starts a sound at once from the thread that asks (the siren from the radio worker, at the moment of its
lights) and records the operation; a request while a sound plays waits (one per kind, the siren before the preview). The
callback reads mute / stealth / the volume with `furi_mutex_acquire(state_lock, 0)` and keeps the values of the frame before
when the lock is busy. The exit sets `quit`: a playing sound fades out, `vp_sound_deinit()` waits for it (at most 500 ms).

**Verification & Debugging Loop**
```bash
set -o pipefail
grep -c "LesBuzzer\|furi_thread_alloc_ex(\"LesBuzzer" law_enforcement_sniffer/app/vp_app.c | grep -qx 0 && echo "PASS no buzzer thread" || echo "FAIL a buzzer thread"
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_firmware_facts.py | tail -n 1
python3 -I tests/check_source_contracts.py | tail -n 1
# [manual] the simulation of the sounds (several minutes): siren_extreme siren_organ siren_mute_mid siren_quit_mid siren_busy siren_volume
# SIM_SCENARIO=siren_extreme,siren_organ,siren_mute_mid MOMENTUM_DIR=$MOM python3 -I tests/run_simulation.py asan | tail -n 3
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
python3 -I tests/check_source_contracts.py | tail -n 1 | grep -q "^PASS: all source-contract checks" && echo "PASS the source contracts" || echo "FAIL the source contracts"
out=$(SIM_SCENARIO=siren_volume,siren_mute_mid MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL the siren timer: volume and mute in the middle of a sound"; exit 1; }
printf '%s\n' "$out" | grep -E "scenarios, " && echo "PASS the siren timer: volume and mute in the middle of a sound"
```

---

### Q79. 2.0: a channel the PLL did not lock on is never measured (both chips, the fallback core)

**Problem**
Below 387 MHz the CC1101's PLL may not lock. A free-running VCO receives whatever frequency it lands on: an RSSI read there is a
level of another frequency, often a strong one, i.e. a false alert.

**Symptoms & Logs**
`CC1101: no PLL lock at 381012500 Hz with either VCO core (1 so far)` (1st, 2nd, 4th, 8th … time), at the exit
`Radio released, N tunes without a PLL lock`. With the internal chip's registers out of reach:
`Internal CC1101: no register access, no lock check` (once).

**Root Cause**
The firmware calibrates in `furi_hal_subghz_set_frequency()` and never reads the result. With MCSM0.FS_AUTOCAL = 01 (the
firmware's presets) the chip even calibrated a second time on SRX, so the calibration that a check would read was not the one
it received with. FSCAL1 = 0x3F after a calibration means no lock (SWRS061 "VCO", errata SWRZ020).

**Code Solution**
```c
// core/vp_cc1101.c: MCSM0 0x18 -> 0x08 (no calibration on IDLE -> RX)
// platform/vp_radio_hal.c, vp_radio_hal_set_frequency(): TI's core first, the other one when it did not lock
bool high = vp_cc1101_vco_high(frequency);
for(uint32_t core = 0U; core < 2U; core++, high = !high) {
    const bool selected = !hal.int_blind && vco_select(spi, high);
    VpCc1101Lock lock = VpCc1101LockFailed;
    if(!external) {
        real = furi_hal_subghz_set_frequency_and_path(frequency);           // FREQ, SCAL, RF path (the firmware)
        if(selected) lock = vp_cc1101_spi_calibrate(spi, 0U);              // FSCAL1 of that calibration
        if(lock == VpCc1101LockFailed) { /* log once */ hal.int_blind = true; return real; }
    } else {
        if(selected && vp_cc1101_spi_write_burst(spi, VP_CC1101_REG_FREQ2, regs, sizeof(regs)))
            lock = vp_cc1101_spi_calibrate(spi, EXT_PLL_CAL_TRIES);       // up to 3 SCAL + FSCAL1
        if(lock == VpCc1101LockFailed) { ext_failed("tune"); return 0U; }
    }
    if(lock == VpCc1101LockOk) return real;
}
hal.unlocked++; /* logged at powers of two */ return 0U;                    // the window is not measured
```
The internal chip is reached over `furi_hal_spi_bus_handle_subghz` (exported, the firmware's own handle) between two
`furi_hal_subghz_*` calls on the radio worker thread, the only thread that uses the radio: the bus mutex of
`furi_hal_spi_acquire` is never held twice.

**Verification & Debugging Loop**
```bash
python3 -I tests/check_source_contracts.py | grep -c "every tune (2.0)"   # 1: the order VCO -> tune -> FSCAL1 -> fallback
MOMENTUM_DIR=$MOM python3 -I tests/check_firmware_facts.py | tail -1      # set_frequency calibrates and waits for IDLE in one acquire
# simulator: vco_bands_internal, vco_fallback_internal (high core never locks: PMR falls back and alerts),
# vco_internal_blind (one SPI attempt, logged once), vco_bands_external, ext_pll_retry, ext_pll_no_lock, ext_pll_lost_mid_activity
```

---

### Q80. 2.0: the GPS gives everything back when it cannot work (locked row, busy USART, a silent module)

**Problem**
A GPS that runs without a module costs a 1 KB thread stack, a 512 B stream buffer, the USART (which another program or the
expansion service may need) and part of the 5 V of the header, for nothing.

**Symptoms & Logs**
`GPS: it could not start: switched off` (busy USART, or the heap guard said no),
`GPS: no $GP / $GN sentence within 3 s: switched off`, then
`GPS: stopped, the USART and the expansion service given back`; settings.cfg gets `gps=off`.

**Root Cause**
Up to the first 2.0 builds a start was kept until the owner switched it off: a busy USART showed "Busy", a missing module "--".

**Code Solution**
```c
// app/vp_app.c, main thread
const bool safe_mode = vp_diag_safe_mode();                 // its own lock: never under state_lock
const bool wanted = app->prefs.gps && app->dev_board && app->app_running && !safe_mode;
const bool mute = app->gps_started && !heard &&
                  ((app->gps == NULL) || vp_ticks_elapsed(furi_get_tick(), app->gps_start_tick, furi_ms_to_ticks(GPS_NMEA_WAIT_MS)));
if(app->gps_started && (!wanted || (moves != app->gps_moves_seen) || mute)) {
    vp_gps_stop(app, app->gps);                             // IRQ, thread join + free, USART, expansion, buffer, 5 V
    app->gps = NULL; app->gps_started = false;
    if(mute) vp_state_set_gps(app, false);                  // saved: no new attempt by itself
}
// workers/vp_gps.c: only "$GP" / "$GN" sentences with a right checksum count as heard (vp_nmea_gnss_talker)
```
The row is locked (`gps_locked = !dev_board || safe mode`): Off, no keys, the note under it.

**Verification & Debugging Loop**
```bash
python3 -I tests/run_logic_tests.py | tail -1   # the locked row, the talker rule (GP, GN yes; GL, GA, BD, P no)
# simulator: gps_locked (no board, 14 languages), gps_silent_off (no sentence / $GL only: off after ~3 s, heap back to its value),
# gps_busy, gps_safe_mode, gps, gps_shares_5v
```

---

### Q81. 2.0: the session log streams to the card without holding a file open

**Problem**
A log that keeps its file open loses the file system when the card is pulled; a log that writes every line wears the card and
blocks the radio worker.

**Symptoms & Logs**
`CSV log: N lines written, M lost` at the end of a session; the Settings row shows "SD!" by the CSV Log switch after a failed write.

**Root Cause**
Lines wait in RAM (`CSVLOG_BUFFER`, 1,024 B, on the heap only while the log is On) and go to the card when the buffer is nearly full,
after `CSVLOG_FLUSH_MS` (5 s) or at the end. One write = open, append, close. The first write creates the file (UTF-8 BOM, header in
the language of that moment) under a name no other file has; a write cut short is cut back to the last whole line.

**Code Solution**
`platform/vp_csvlog_file.c` (`vp_csvlog_file_flush`, `csvlog_open`), `core/vp_csvlog.c` (`vp_csvlog_line`), `workers/vp_radio_log.c`.

**Verification & Debugging Loop**
```bash
python3 -I tests/run_logic_tests.py | tail -1   # test_csvlog.inc: the lines, the BOM, the header, the names
# simulator: the csvlog_* scenarios (pulled card, full card, a cut write cut back, names that exist)
```

---

### Q11. Nothing was ever detected (one shared filter for every channel)

**Problem**
The scan never finds a carrier and monitor mode never alerts, although a strong site is nearby.

**Symptoms & Logs**
No crash, no log line: the list stayed empty while a strong TETRA site was next to the device and monitor
mode never alerted.

**Root Cause**
0.1.0 - 0.3.2 fed the window maximum of **every** channel into one exponential filter
(`ema = 0.85*ema + 0.15*max_rssi`) and compared that single value with the threshold. Each channel is visited
once per sweep (200 hops), so a carrier on one channel moves the filter by 15% of the excess for one window
and it has decayed again before the next visit. Simulation (noise -105 dBm, threshold -80 dBm, 8-sample
window maximum, one carrier):

| Mode | Carrier | Detections | Highest filter value |
|---|---|---|---|
| SCAN, 200 channels | -60 / -50 / -40 / -30 dBm | 0 / 0 / 0 / 0 | -96.7 / -95.2 / -93.7 / -92.2 dBm |
| MONITOR, 3 uplinks | -60 / -50 dBm | 0 / 0 | -86.3 / -82.4 dBm |
| MONITOR, 3 uplinks | -40 / -30 dBm | 43 / 88 | -78.6 / -74.6 dBm |

**Code Solution**
The decision is made per channel inside one time window. `vp_radio_measure()` returns the peak and the number of
samples above the threshold; a window counts as "above" only with `hits >= MIN_HITS` (2, which rejects one noise
spike) and a peak over the threshold. Every channel then has its own small state machine (`DetectState`):
```c
bool vp_window_above(int32_t peak_dbm, uint32_t hits, int32_t high_dbm) {
    return (hits >= MIN_HITS) && (peak_dbm > high_dbm);
}
// per channel: hysteresis 3 dB + DETECT_CONFIRM (3) consecutive windows for an uplink / PMR alert,
// DISCOVER_CONFIRM (2) for a downlink; a latched channel is released below threshold - 3 dB.
DetectEvent vp_detect_update(DetectState* state, bool above, bool below_low, uint8_t need,
                                 uint32_t now, uint32_t realert_ticks);
```
Simulation of the per-window rule, 2000 windows per level: carriers at -78 / -70 / -60 dBm detected 100%; -85 /
-95 dBm (below the threshold) 0%; noise only: 0 false detections in 20 000 windows.

**Verification & Debugging Loop**
```bash
[ "$(cat law_enforcement_sniffer/*.c law_enforcement_sniffer/*/*.[ch] | grep -c 'smoothed_rssi\|0\.85f')" = 0 ] && echo "PASS no shared filter" || echo "FAIL shared filter present"
python3 -I tests/probe_pure.py '
CHECK(vp_window_above(-79, 2, -80) && !vp_window_above(-79, 1, -80) && !vp_window_above(-80, 5, -80));
DetectState s; memset(&s, 0, sizeof s);
CHECK(vp_detect_update(&s, true, false, 3, 100, 5000) == DetectNone);     /* 1st window above */
CHECK(vp_detect_update(&s, true, false, 3, 160, 5000) == DetectNone);     /* 2nd */
CHECK(vp_detect_update(&s, true, false, 3, 220, 5000) == DetectAlert);    /* 3rd: alert, latched */
CHECK(vp_detect_update(&s, true, false, 3, 280, 5000) == DetectNone);     /* still on: no repeat inside 5 s */
CHECK(vp_detect_update(&s, false, false, 3, 340, 5000) == DetectNone && s.active);   /* hysteresis band keeps the latch */
CHECK(vp_detect_update(&s, false, true, 3, 400, 5000) == DetectRelease && !s.active);
CHECK(vp_detect_update(&s, true, false, 3, 460, 5000) == DetectNone);     /* confirmation starts again */
'
python3 -I - <<'EOF'
import random; random.seed(7)
N = -105.0
def noise(): return N + random.uniform(-2, 2)
def ema(nch, dbm, cycles=50, thr=-80.0):            # the old shared filter
    s = -120.0; fired = 0
    for _ in range(cycles):
        for ch in range(nch):
            x = max(noise() for _ in range(8))
            if ch == 0: x = max(x, dbm + random.uniform(-1, 1))
            s = 0.85 * s + 0.15 * x; fired += s > thr
    return fired
def hits(dbm, thr=-80.0, n=16): return sum(max(noise(), dbm + random.uniform(-1, 1)) > thr for _ in range(n))
old = ema(200, -30)
new = sum(hits(-70) >= 2 for _ in range(2000)) / 2000
print('PASS' if old == 0 and new == 1.0 else 'FAIL', 'old filter detections @-30 dBm:', old, '| per-window detection rate @-70 dBm:', new)
EOF
```

---

### Q12. Uplink bursts were missed about half of the time

**Problem**
Short uplink bursts are missed or reported late.

**Symptoms & Logs**
Alerts appeared late or only on long transmissions although the uplink was clearly active.

**Root Cause**
TETRA is TDMA: a frame is 4 slots x 14.167 ms = 56.67 ms and a single-slot user transmits one burst (about
13.6 ms) per frame. A 16 ms window sees the burst only when it happens to overlap. Simulation with random
phase (fraction of windows that overlap the burst by less than 2 ms, i.e. fewer than 2 samples):

| Window | Windows that miss the burst |
|---|---|
| 16 ms | 54.6% |
| 30 ms | 29.6% |
| 45 ms | 3.6% |
| 60 ms | 0% (worst-case overlap 13.6 ms = a whole burst) |

A sample-count loop is not reliable either: `furi_delay_ms(n)` lasts between n-1 and n kernel ticks, so "30
samples x 2 ms" can be anywhere from 30 to 60 ms. The window is therefore measured in ticks. A downlink main
carrier is continuous, so scan keeps 16 ms; the PMR window is 6 ms since 0.8.2 (Q40).

**Code Solution**
```c
#define SCAN_WINDOW_MS    16U
#define PMR_WINDOW_MS     6U      // 16U until 0.8.1 (Q40)
#define MONITOR_WINDOW_MS 60U     // > one TETRA frame (56.67 ms)
const uint32_t window_ticks = furi_ms_to_ticks(window_ms);
const uint32_t started = furi_get_tick();
do { /* sample RSSI, delay 1 ms */ } while(!vp_ticks_elapsed(furi_get_tick(), started, window_ticks));
```
Cost: one revisit of the saved uplinks takes `count x (60 ms + about 3 ms of retune)`: 3 uplinks = 0.19 s, 200
uplinks = about 12.6 s (TECHNICAL_GAPS 3.6). A short transmission between two visits is missed by design.
The 60 ms is a design value from the frame arithmetic, not a measurement on a real network.

**Verification & Debugging Loop**
```bash
grep -q '#define MONITOR_WINDOW_MS 60U' law_enforcement_sniffer/core/vp_config.h && echo "PASS 60 ms uplink window" || echo "FAIL uplink window"
python3 -I tests/probe_pure.py 'CHECK(vp_window_ms_for_kind(KindUplink) == 60U && vp_window_ms_for_kind(KindDownlink) == 16U && vp_window_ms_for_kind(KindPmr) == 6U);'
python3 -I - <<'EOF'
import random; random.seed(1)
P, B = 56.667, 13.6
def overlap(w, phase):
    end = phase + w; tot = 0.0; k = int(phase // P) - 1
    while k * P < end:
        a, b = max(k * P, phase), min(k * P + B, end); tot += max(0, b - a); k += 1
    return tot
res = {}
for w in (16, 60):
    ov = [overlap(w, random.uniform(0, P)) for _ in range(20000)]
    res[w] = (sum(o < 2 for o in ov) / 200, min(ov))
    print('window', w, 'ms: windows with <2 ms of burst = %.1f%%, worst overlap %.1f ms' % res[w])
print('PASS' if 50 < res[16][0] < 60 and res[60][0] == 0.0 and res[60][1] > 13.0 else 'FAIL', '16 ms misses about half, 60 ms none')
EOF
```

---

### Q13. Which threads exist, who owns what, and why there is no storage thread

**Problem**
Which thread owns which resource, and can one thread touch an object that another thread has already freed?

**Symptoms & Logs**
Not an observed crash: found by reading the 0.5.x source against the SDK. A reset (or save) requested near
the moment of exit could end with a thread-flag write into a freed thread object, which shows up as a random
crash, or heap corruption that only a later allocation reveals.

**Root Cause**
0.5.0 / 0.5.1 added a third thread (`VineStorage`) that received save / delete requests from the radio thread
through `furi_thread_flags_set()` and acknowledged them the same way. In `furi/core/thread.c`:
`furi_thread_get_id(thread)` returns the thread object pointer itself (so it is never `NULL` for a stopped
thread, although the header comment says so), and `furi_thread_flags_set()` ends in `xTaskNotifyIndexed` on that
pointer, whose TCB is the first member of the object. On exit the main thread joins and **frees** the radio
thread first, then stops the storage thread. A delete that was still running in the storage thread then
acknowledges to a radio thread that is already gone: a write into freed memory. The window is narrow, the
consequence is undefined behavior.

**Code Solution**
Three worker threads. The radio and the motion worker signal nobody; the only thread-to-thread signaling is **one-way, toward the
buzzer thread** (0.9.0, Q46), and the buzzer thread is the *last* one to be joined, so nothing can signal a thread object that is already freed:
```c
app->radio_thread  = furi_thread_alloc_ex("VineRadio",  4096, vp_radio_worker,  app);  // CC1101 + scheduler + detector + config + report writes
app->motion_thread = furi_thread_alloc_ex("VineMotion", 2048, vp_motion_worker, app);  // I2C sensor only
app->buzzer_thread = furi_thread_alloc_ex("VineBuzzer", 2048, vp_buzzer_worker, app);  // the siren sound only
// teardown (app/vp_app.c): join + free radio, join + free motion, THEN furi_thread_flags_set(buzzer, BuzzerFlagQuit), join + free buzzer
```
* (Up to 0.9.3; since 1.0 the discovery is part of the full calibration only, Q62.) The radio worker writes the config itself, but **only** where an SD stall cannot hurt: in SCAN_DL when a new
  carrier is discovered and at the end of a calibration. Monitoring (the mode that alerts) never touches the
  card.
* Requests from the UI are plain fields under `state_lock` (`calibrate_request`, `reset_requested`) that the
  radio worker consumes in `worker_snapshot()`, so a request cannot be lost or run twice.
* The workers share two locks that are never held together (`state_lock`, `freq_list_lock`). The radio worker raises the siren with
  `furi_thread_flags_set()` on the buzzer thread (`platform/vp_alert.c`), the settings row "Siren volume" does the same for its preview; both
  happen before the buzzer thread is told to quit, and the quit flag is the last thing the main thread does to a worker.

The price: a slow SD write delays the next scan hop by the write time, in a mode that raises no alerts.

**1.1 update.** Two more requests reach the radio worker the same way: `prefs_save_request` (the owner changed the language or the siren tone in the settings: the worker writes `settings.cfg`, Q71) and the siren tone it arms for the buzzer with every siren (`siren_tone_armed`, Q73). The `settings.cfg` write happens in any mode, also while the app monitors: one file of about 40 bytes when the owner changes one of the two rows, which delays the next measurement by the time of the write (not measured on a card); the owner is in the settings list at that moment. The report export of "Export Report Now" (0.9.1) has always been such a write as well.

**Verification & Debugging Loop**
```bash
# 2.0: two threads of the app (the radio worker, the GPS while it runs); the sound is a timer of the firmware (Q84)
grep -q 'furi_thread_alloc_ex("LesRadio", 4096, vp_radio_worker, app)' law_enforcement_sniffer/app/vp_app.c && echo "PASS radio thread" || echo "FAIL radio thread"
grep -q 'furi_thread_alloc_ex("LesGps", GPS_THREAD_STACK, gps_worker, gps)' law_enforcement_sniffer/workers/vp_gps.c && echo "PASS GPS thread" || echo "FAIL GPS thread"
[ "$(cat law_enforcement_sniffer/*.c law_enforcement_sniffer/*/*.[ch] | grep -c 'furi_thread_alloc_ex(')" = 2 ] && echo "PASS no other thread (no buzzer, no motion)" || echo "FAIL another thread"
[ "$(cat law_enforcement_sniffer/*.c law_enforcement_sniffer/*/*.[ch] | grep -c 'VineStorage')" = 0 ] && echo "PASS no storage thread" || echo "FAIL storage thread present"
python3 -I - <<'EOF'
import re
from pathlib import Path
files = sorted(Path('law_enforcement_sniffer').rglob('*.[ch]'))
signaling = []
for path in files:
    for number, line in enumerate(path.read_text().splitlines(), 1):
        code = line.strip()
        if 'furi_thread_flags_set' in code and not code.startswith(('*', '//', '/*')):
            signaling.append((str(path), number, code))
print('PASS' if not signaling else 'FAIL', f'2.0: no thread flags at all (the sound is requested through platform/vp_sound.c): {signaling}')
app = Path('law_enforcement_sniffer/app/vp_app.c').read_text()
j = app.index('furi_thread_join(app->radio_thread)')  # the teardown (app_gps_tick stops the GPS too, earlier in the file)
order = [j, app.index('vp_gps_stop(app, app->gps);', j), app.index('vp_sound_deinit(app);', j)]
print('PASS' if order == sorted(order) else 'FAIL', 'the radio worker is joined, then the GPS stops, then the sound: every requester of a sound is gone before it')
EOF
python3 -I tests/check_source_contracts.py | tail -n 1
```
The simulation (Q27) runs every scenario under ThreadSanitizer; `quit_in_calibration` and `storage_failures` are
the ones that stress the exit and the card.

---

### Q14. Start-up and shutdown order (no leaks, no crash on exit)

**Problem**
Start-up and exit have to release GUI, locks, records and threads in an order that neither crashes nor leaks.

**Symptoms & Logs**
A wrong order crashes with `furi_check` (for example "views not removed" in `view_dispatcher_free`) or leaves a
thread running on freed memory.

**Root Cause**
From `view_dispatcher.c`: `view_dispatcher_free()` first removes its viewport from the GUI
(`gui_remove_view_port`), then `furi_check`s that no view is registered any more, then frees the event loop.
So: remove the views, free the dispatcher, **then** close `RECORD_GUI`. Both workers use the locks, the notifier
and the storage, so both have to be gone before any of them is released. The motion worker also turns the
display backlight / the vibration motor through the notifier, so it must end before the notification record
is closed.

**Code Solution**
```c
// app/vp_app.c
void vp_app_free(VineApp* app) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->app_running = false;                                   // both workers watch this flag
    const bool was_stealth = app->stealth;
    furi_mutex_release(app->state_lock);
    furi_thread_join(app->radio_thread);  furi_thread_free(app->radio_thread);    // radio first ...
    furi_thread_join(app->motion_thread); furi_thread_free(app->motion_thread);   // ... then the sensor thread
    if(was_stealth) notification_message(app->notifier, &sequence_display_backlight_on);  // restore the display
    view_dispatcher_remove_view(app->view_dispatcher, ViewIdRadar);      // every registered view, or furi_check
    view_dispatcher_remove_view(app->view_dispatcher, ViewIdSettings);
    view_dispatcher_remove_view(app->view_dispatcher, ViewIdSplash);
    view_dispatcher_free(app->view_dispatcher);                 // detaches from the GUI
    furi_record_close(RECORD_GUI);
    vp_radar_free(app->radar_view);                             // also frees the model
    vp_settings_free(app);
    vp_splash_free(app->splash_view);
    furi_record_close(RECORD_NOTIFICATION);
    furi_mutex_free(app->state_lock);  furi_mutex_free(app->freq_list_lock);
    free(app);
}
```
**1.1 update.** `settings.cfg` is read in `vp_app_alloc()` before the first view is built (Q71), so the settings list is created and the radar draws its first frame in the chosen language; a change of the language or the tone made right before Back is written by the radio worker before it ends, and the join waits for it.

The splash view (0.7.0) is a third registered view: leaving it out of the removal list is exactly the `furi_check` crash described above, and it is one of the negative controls (`splash-view-leak`, Q38). `malloc` and the `furi_*_alloc` functions of this firmware do not return `NULL` (they crash on out-of-memory), so allocation is not wrapped in per-call `NULL` branches (the evidence is in Q31). The radio is left in idle / sleep by the radio worker itself (`vp_radio_stop()`), the sensor in power-down by the motion worker.

**Verification & Debugging Loop**
```bash
python3 -I - <<'PYEND'
c = open('law_enforcement_sniffer/app/vp_app.c').read()
f = c[c.index('void vp_app_free'):]; f = f[:f.index('\n}\n')]
order = ['app->app_running = false', 'furi_thread_join(app->radio_thread)', 'furi_thread_free(app->radio_thread)',
         'vp_gps_stop(app, app->gps);', 'vp_sound_deinit(app);', 'sequence_display_backlight_on',
         'view_dispatcher_remove_view(app->view_dispatcher, ViewIdRadar)', 'view_dispatcher_remove_view(app->view_dispatcher, ViewIdSettings)',
         'view_dispatcher_free', 'furi_record_close(RECORD_GUI)',
         'vp_radar_free(app->radar_view)', 'vp_settings_free(app)', 'furi_record_close(RECORD_NOTIFICATION)',
         'furi_mutex_free(app->state_lock)', 'furi_mutex_free(app->freq_list_lock)', '\n    free(app);']
pos = [f.index(x) for x in order]
print('PASS' if pos == sorted(pos) else 'FAIL', 'teardown order')
PYEND
```
Host simulation: every scenario ends with Back and checks `sim_records_open() == 0` (GUI, notification and
storage records all closed) and an exit under 1.5 s; `quit_in_calibration` does it in the middle of a
measurement run; the sensor scenarios check the sleep command and the restored backlight. On the device the CLI
`free` command should show the same heap before and after a start / exit cycle.

---

### Q15. UI stutter on every alert, and alert spam

**Problem**
Every alert freezes the UI for a moment and a continuous carrier produces a notification on every measurement window.

**Symptoms & Logs**
Visible freeze in step with the vibration (0.1.0) and, once detection worked, a notification on every 60 ms
window for as long as an uplink stayed active.

**Root Cause**
`notification_message()` was called while `state_lock` was held, and the draw callback needs the same mutex; the
notification service also runs the whole sequence (vibration, LEDs, delays). Nothing limited how often a
sequence was queued.

**Code Solution**
```c
// workers/vp_radio_worker.c (the siren decision is shortened here, see Q35)
static void
    worker_raise_alert(VineApp* app, const ChannelPick* pick, int32_t peak_dbm, uint32_t now) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->alert_active = true;  app->alert_start_tick = now;
    app->alert_frequency = pick->freq;  app->alert_kind = pick->kind;
    const AlertStyle style = vp_alert_style(app->muted, app->stealth);
    const SirenLevel siren_level = app->siren_level;
    furi_mutex_release(app->state_lock);

    bool siren = false;
    if(vp_ticks_elapsed(now, app->last_notify_tick, furi_ms_to_ticks(ALERT_COOLDOWN_MS))) {   // 1.5 s
        app->last_notify_tick = now;
        siren = /* TETRA, full style, volume not Off, extreme peak, 31.3 s pause over */;
        vp_alert_play(app, pick->kind, style, siren);              // outside every lock
    }
}
```
Four ways to avoid spam, in layers: the 3-window confirmation, the latch (one alert per carrier until it drops
below threshold - 3 dB), the 5 s re-announce of a carrier that stays on, and the 1.5 s global notification
cooldown. Styles: TETRA = vibration + red then blue LED, PMR = vibration + green LED, muted = LED only, stealth
= nothing. Each of the four sequences is a separate array of a different length, so they are chosen with `if`
branches (they cannot share one `?:` expression).

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
c = ''.join(open(p).read() for p in sorted(__import__('glob').glob('law_enforcement_sniffer/**/*.[ch]', recursive=True)))
f = c[c.index('tx_alert(VineApp* app'):]; f = f[:f.index('\n}\n')]
ok = f.index('furi_mutex_release(app->state_lock)') < f.index('vp_alert_play(')
print('PASS' if ok else 'FAIL', 'notification sent after the lock is released')
print('PASS' if c.count('vp_alert_play(app') == 1 else 'FAIL', 'single alert call site')
EOF
grep -q '#define ALERT_COOLDOWN_MS 1500U' law_enforcement_sniffer/core/vp_config.h && echo "PASS cooldown 1.5 s" || echo "FAIL cooldown"
python3 -I tests/probe_pure.py '
CHECK(vp_alert_style(false, false) == AlertStyleFull && vp_alert_style(true, false) == AlertStyleSilent);
CHECK(vp_alert_style(false, true) == AlertStyleNone && vp_alert_style(true, true) == AlertStyleNone);
'
```
**0.9.0 update.** `worker_raise_alert()` now also takes the peak level (`peak_dbm`) and `vp_alert_play()` a fourth argument (`siren`); the lock rule and the cooldown are unchanged. The sound of the siren is played by its own thread (Q46), so the notification sequence only carries the LED and the vibration.

Host simulation: `fresh_start` (first alert with the exact LED / vibration sequence, then exactly one re-alert after about
5 s of continuous carrier), `pmr_hybrid` (green LED sequence, no red LED for PMR), `tick_wrap_alert`.

---

### Q16. LEFT-long (delete) must never touch the SD card from the input handler

**Problem**
Deleting the saved list from the input handler can block the UI or leave RAM and file out of sync.

**Symptoms & Logs**
In 0.2.0 a short UI freeze when delete was pressed while the worker was saving. Design risk (not an observed
bug): clearing the RAM list before the file is really gone would show an empty list while the card still holds the
old one, which comes back at the next start.

**Root Cause**
`radar_input_callback` runs in the main (event-loop) thread; deleting a file there blocks it behind the storage
service. A RAM list that is cleared before the file is really gone diverges from the card.

**Code Solution**
```c
case InputKeyLeft:                              // radar_input_callback, long press: a flag only
    if(!busy) app->reset_requested = true;
    break;

// radio worker, once per loop pass (flag consumed in worker_snapshot):
static void worker_reset_list(VineApp* app) {
    const bool removed = storage_simply_remove(storage, CONFIG_FULL_PATH);   // true for FSE_OK and FSE_NOT_EXIST
    storage_simply_remove(storage, CONFIG_TEMP_PATH);
    if(!removed) { FURI_LOG_E(TAG, "Could not delete %s", CONFIG_FULL_PATH); return; }   // RAM untouched
    /* clear the list under freq_list_lock, reset detector states and scheduler, mode = SCAN_DL */
}
```
Delete is a long press because LEFT / RIGHT short step through the four modes (a deliberate deviation from
the original "LEFT = delete", see the README, section 1).

**Verification & Debugging Loop**
```bash
# [manual] record of the version it was written for: worker_reset_list no longer exists (the reset of the list moved in 1.2); the input handler without card I/O is held by tests/check_source_contracts.py
python3 -I - <<'EOF'
c = ''.join(open(p).read() for p in sorted(__import__('glob').glob('law_enforcement_sniffer/**/*.[ch]', recursive=True)))
i = c[c.index('static bool radar_input_callback'):]; i = i[:i.index('\n}\n')]
print('PASS' if 'storage_' not in i else 'FAIL', 'radar_input_callback does no storage I/O')
f = c[c.index('static void worker_reset_list'):]; f = f[:f.index('\n}\n')]
ok = f.index('if(!removed)') < f.index('vp_frequency_list_clear(&app->freq_list)')
print('PASS' if ok else 'FAIL', 'RAM list cleared only after the file is really gone')
EOF
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
python3 -I - <<'EOF'
c = ''.join(open(p).read() for p in sorted(__import__('glob').glob('law_enforcement_sniffer/**/*.[ch]', recursive=True)))
i = c[c.index('static bool radar_input_callback'):]; i = i[:i.index('\n}\n')]
print('PASS' if 'storage_' not in i else 'FAIL', 'radar_input_callback does no storage I/O')
EOF
python3 -I tests/check_source_contracts.py | tail -n 1 | grep -q "^PASS: all source-contract checks" && echo "PASS the source contracts" || echo "FAIL the source contracts"
```
Host simulation: `reset` (LEFT long: file deleted, list empty, back to SCAN_DL, file not re-created without a discovery). Since 1.0 the list is cleared by the settings row "Clear uplink list", the mode stays, and only the full calibration discovers again (Q62): BACK long, or the next start, which has no list and runs it by itself (Q63).

---

### Q17. A fixed threshold was wrong everywhere: noise-floor calibration

**Problem**
A fixed alert threshold is wrong in most places and in most bands.

**Symptoms & Logs**
Expected behavior of a fixed -80 dBm threshold (reasoned from how RSSI works, not measured on a device): constant
alerts in a noisy place or band, no alerts in a quiet one, a different result per band for the same device.

**Root Cause**
The CC1101 RSSI in dBm is only a relative figure: it depends on antenna, gain setting and band, and the noise
floor differs at 380 MHz (TETRA uplink), 390 MHz (downlink) and 446 MHz (PMR). A threshold has to follow the
local floor. A second, UI-level bug was found by the host simulation: the radar frame appeared for a moment
before the calibration screen and keys were silently ignored, because the screen followed `calibrating`, which
the worker sets a moment *after* the request is queued.

**Code Solution**
```c
// floor per band = median of the window peaks of many channels (carriers occupy few channels)
quick (start-up): DL every 4th (50 ch), UL every 10th (20 ch), PMR all (16 ch)   -> 86 windows, about 2.4 s
full  (UP long, Back short, settings): DL all 200 (+ discovery), UL all 200 (CAL_FULL_UL_STRIDE 1), PMR all
// AUTO threshold = floor + (20 - sensitivity) dB, sensitivity 0..17, default 14 (= +6 dB)
int32_t vp_threshold_high_dbm(ThresholdMode mode, int32_t noise_floor_dbm, uint8_t sensitivity, int32_t manual_dbm);
// MANUAL: -90 ... -60 dBm, default -80 (UP = more sensitive = lower dBm)

snap->calibrating = app->calibrating || (app->calibrate_request != CalibrateNone);   // vp_state_take_snapshot
```
A calibration that is interrupted (Back, or a request replaced) keeps the previous floors: they are copied into the
shared state only when `completed`. Limits: in a place where more than half of the sampled channels carry a
signal, the median rises and the AUTO threshold with it; use MANUAL there. The calibration cannot tell a
permanent carrier from noise.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py '
CHECK(vp_threshold_high_dbm(ThresholdAuto, -100, 14, 0) == -94);       /* floor + 6 dB */
CHECK(vp_threshold_high_dbm(ThresholdAuto, -100, 17, 0) == -97);       /* most sensitive: +3 dB */
CHECK(vp_threshold_high_dbm(ThresholdAuto, -100, 0, 0) == -80);        /* least sensitive: +20 dB */
CHECK(vp_threshold_high_dbm(ThresholdManual, -100, 14, -75) == -75);
CHECK(vp_threshold_high_dbm(ThresholdManual, -100, 14, -10) == -60);   /* clamped to the manual range */
CHECK(vp_threshold_low_dbm(-94) == -97);                               /* hysteresis 3 dB */
CHECK(vp_calibration_samples(200, 4) == 50 && vp_calibration_samples(200, 10) == 20 && vp_calibration_samples(16, 1) == 16);
int8_t p[5] = {-100, -99, -101, -60, -100};
CHECK(vp_median_dbm(p, 5) == -100);                                    /* one strong carrier does not move the floor */
CHECK(vp_median_dbm(p, 0) == NOISE_FLOOR_DEFAULT);
CHECK(vp_sensitivity_step(17, 1) == 17 && vp_sensitivity_step(0, -1) == 0 && vp_sensitivity_step(14, 1) == 15);
CHECK(vp_manual_threshold_step(-80, 1) == -81 && vp_manual_threshold_step(-60, -1) == -60 && vp_manual_threshold_step(-90, 1) == -90);
'
grep -q 'snap->calibrating = app->calibrating || (app->calibrate_request != CalibrateNone);' law_enforcement_sniffer/platform/vp_state.c && echo "PASS queued request counts as calibrating" || echo "FAIL queued request"
```
**0.9.0 update.** The full run now samples every uplink grid channel (it was every 5th) and the key that starts it is UP long, Back (short since 2.3) or the settings row; the progress bar and the sonar pulses follow the planned number of windows (`core/vp_feedback.c`, Q44), and the calibration thread's frame is the largest on the app's stacks (336 B, TECHNICAL_GAPS 3.9). The AUTO threshold arithmetic and the median are unchanged.

Host simulation: `fresh_start` (CALIBRATING screen first, progress grows, the quick run takes about 2.4 s, then the radar),
`full_calibration` (4 carriers discovered, floors visible in the list, keys ignored meanwhile).

---

### Q18. Radio timing: which waits are needed after a hop

**Problem**
Fixed sleeps in the hop sequence cost time on every channel; which waits does the CC1101 really need?

**Symptoms & Logs**
No error. Earlier versions slept 2 ms after `idle()` and 1 ms after `rx()` "to be safe".

**Root Cause**
`targets/f7/furi_hal/furi_hal_subghz.c`: `furi_hal_subghz_idle()` and `furi_hal_subghz_rx()` poll the CC1101 status
until it reports IDLE / RX; `furi_hal_subghz_set_frequency_and_path()` writes the frequency, runs
`cc1101_calibrate()` and waits for IDLE; the preset enables auto-calibration on idle-to-rx. So the PLL is settled
when `rx()` returns. What remains is the RSSI / AGC settling of the receive path (a few hundred microseconds with
a 58 kHz filter), covered by `RX_SETTLE_MS = 1`. `furi_hal_subghz_load_custom_preset()` calls
`furi_hal_subghz_reset()` itself.

**Code Solution**
```c
// platform/vp_radio.c (0.9.0: every call goes through the radio HAL, which is furi_hal_subghz_* for the internal chip, Q48)
if(!vp_radio_hal_is_frequency_valid(app, freq)) return result;   // Q26
vp_radio_hal_idle(app);
vp_radio_hal_set_frequency(app, freq);          // internal: set_frequency_and_path(); external: FREQ2..0 burst write + SCAL, polled to IDLE
vp_radio_hal_flush_rx(app);
vp_radio_hal_rx(app);                           // internal: rx(); external: SRX, polled until the status byte says RX
furi_delay_ms(RX_SETTLE_MS);
/* then sample vp_radio_hal_get_rssi() every SAMPLE_DELAY_MS (1 ms) until the window is over */
```
One hop costs about 3 ms of overhead plus the window (16 ms scan, so about 4 s per 200-channel sweep). The 1 ms
settle time is a design value, not measured on a device (TECHNICAL_GAPS 3.4).

**Verification & Debugging Loop**
```bash
python3 -I - <<'PYEND'
c = open('law_enforcement_sniffer/platform/vp_radio.c').read()
f = c[c.index('WindowResult vp_radio_measure('):]; f = f[:f.index('\n}\n')]
seq = ['vp_radio_hal_is_frequency_valid(app, freq)', 'vp_radio_hal_idle(app)', 'vp_radio_hal_set_frequency(app, freq)',
       'vp_radio_hal_flush_rx(app)', 'vp_radio_hal_rx(app)', 'furi_delay_ms(RX_SETTLE_MS)', 'vp_radio_hal_get_rssi(app)']
pos = [f.index(x) for x in seq]
print('PASS' if pos == sorted(pos) else 'FAIL', 'guard -> idle -> tune -> flush -> rx -> settle -> sample')
h = open('law_enforcement_sniffer/platform/vp_radio_hal.c').read() + open('law_enforcement_sniffer/platform/vp_cc1101_spi.c').read()
internal = ['furi_hal_subghz_idle();', 'furi_hal_subghz_set_frequency_and_path(frequency)', 'furi_hal_subghz_flush_rx();', 'furi_hal_subghz_rx();', 'furi_hal_subghz_get_rssi()']
print('PASS' if all(x in h for x in internal) else 'FAIL', 'the internal chip is driven by the same firmware calls as before')
print('PASS' if 'VP_CC1101_STROBE_SCAL, VpCc1101StateIdle' in h and 'VP_CC1101_STROBE_SRX, VpCc1101StateRx' in h else 'FAIL', 'the external chip: SCAL polled to IDLE, SRX polled to RX (the same waits)')
PYEND
```
Host simulation: the fake CC1101 aborts the run when `set_frequency` / `flush_rx` / `rx` are called in the wrong chip
state, when a frequency outside the CC1101 bands is tuned (the real HAL would `furi_crash()`), when the preset layout or
MDMCFG4 is wrong, and the scenario fails when RSSI is read while the radio is not in RX.

---

### Q19. An optional I2C sensor must never freeze or damage anything

**Problem**
A missing, wrong or hung I2C sensor can block the app, keep the bus acquired or receive writes meant for another chip.

**Symptoms & Logs**
Design risks (not observed bugs): without protection a missing, wrong or hung sensor can block the thread forever,
keep the bus acquired and block other apps, or receive configuration writes meant for another chip.

**Root Cause**
The external I2C bus is shared with every GPIO accessory. The Furi HAL I2C calls take a timeout in ms, and a
transaction needs the bus handle acquired. Addresses are 8-bit (7-bit address shifted left). Pins: 15 = SCL (C0),
16 = SDA (C1), 9 = 3V3, 8 = GND.

**Code Solution**
```c
#define I2C_TIMEOUT_MS 50U                                  // every call, never 0
furi_hal_i2c_acquire(bus);                                  // per transaction, released right after
const bool ok = furi_hal_i2c_read_mem(bus, address, reg, raw, 6, I2C_TIMEOUT_MS);
furi_hal_i2c_release(bus);

// probe: MPU 0x68 / 0x69 with WHO_AM_I in {0x68, 0x70, 0x71, 0x73}; LIS3DH 0x18 / 0x19 with WHO_AM_I 0x33.
// A device with another id is NEVER written to. 25 consecutive failed reads (MOTION_MAX_FAILURES) -> one error
// log line, status ACC:ERR, the thread ends. No device at all -> the thread ends at once ("ACC:-").
```
The thread polls every 40 ms and keeps feeding the detector even when the gesture is switched off, so enabling it
later does not start from a stale sample. On exit the chip is put to sleep (MPU `PWR_MGMT_1 = 0x40`, LIS3DH
`CTRL1 = 0`).

**2.0 update.** the accelerometer and every I2C call are gone (request B, Q85). This entry is the record of 0.6 – 2.0 beta.

**Verification & Debugging Loop**
```bash
# [manual] the I2C sensor was removed in 2.0 (Q85); the block ran up to the 2.0 beta
grep -Eq '#define I2C_TIMEOUT_MS +50U' law_enforcement_sniffer/core/vp_config.h && echo "PASS 50 ms timeout" || echo "FAIL timeout"
python3 -I - <<'EOF'
import re
c = ''.join(open(p).read() for p in sorted(__import__('glob').glob('law_enforcement_sniffer/**/*.[ch]', recursive=True)))
calls = re.findall(r'furi_hal_i2c_(?:is_device_ready|read_reg_8|write_reg_8|read_mem)\([^;]*;', c)
bad = [x for x in calls if 'I2C_TIMEOUT_MS' not in x]
print('PASS' if calls and not bad else 'FAIL', '%d I2C calls, all with a timeout' % len(calls))
print('PASS' if c.count('furi_hal_i2c_acquire(bus)') == c.count('furi_hal_i2c_release(bus)') else 'FAIL', 'acquire / release are paired')
EOF
python3 -I tests/probe_pure.py '
CHECK(vp_mpu_who_am_i_valid(0x68) && vp_mpu_who_am_i_valid(0x70) && vp_mpu_who_am_i_valid(0x71) && vp_mpu_who_am_i_valid(0x73));
CHECK(!vp_mpu_who_am_i_valid(0x00) && !vp_mpu_who_am_i_valid(0x33) && !vp_mpu_who_am_i_valid(0xFF));
uint8_t m[6] = {0x40, 0x00, 0, 0, 0, 0};  CHECK(vp_accel_from_mpu(m).x == 1000);      /* 16384 LSB = 1 g */
uint8_t l[6] = {0x80, 0x3E, 0, 0, 0, 0};  CHECK(vp_accel_from_lis3dh(l).x == 1000);   /* 16000 / 16 = 1000 mg */
'
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
[ -z "$(ls law_enforcement_sniffer/workers/vp_motion.c law_enforcement_sniffer/core/vp_shake.c law_enforcement_sniffer/images/s_shake.png 2>/dev/null)" ] && echo "PASS the motion worker and the shake detector are gone" || echo "FAIL a motion file is still there"
! grep -rq "furi_hal_i2c_" law_enforcement_sniffer && echo "PASS no I2C call in the app" || echo "FAIL an I2C call is left"
```
Host simulation: `sensor_lis`, `sensor_mpu` (detected, configured, put to sleep on exit), `sensor_unknown` (unknown
WHO_AM_I: zero writes), `sensor_flaky` (a silent sensor ends in `ACC:ERR` with exactly one error line).

---

### Q20. Shake to mute: what counts as a shake, and what is not tuned

**Problem**
The motion gesture can fire when the device is merely turned over or carried, and its thresholds are not measured.

**Symptoms & Logs**
Design risk (not an observed bug): a gesture that fires when the device is only turned over, or in a pocket, would
switch an alert state on unexpectedly.

**Root Cause**
A threshold on the absolute acceleration reacts to orientation (1 g of gravity moves between axes). **0.9.0 update:** the jerk rule of 0.8.2 (three spikes of the jerk between two samples) was replaced by a detector of
*strokes of the dynamic acceleration* (the sample minus a slowly following gravity estimate), four direction reversals in 1.2 s, one report per gesture; the gesture now toggles **mute** and not stealth. The full account, the constants and a
test of the real source are in Q42; the thresholds are still **not tuned on hardware**.

**Code Solution**
```c
// core/vp_shake.h
bool vp_shake_update(ShakeDetector* d, const AccelMg* sample, uint32_t now, const ShakeTiming* timing);
// SHAKE_STROKES (4) strokes of at least SHAKE_PEAK_MG (700 mg) with reversed direction, each 60..450 ms after the previous one,
// inside SHAKE_WINDOW_MS (1200 ms); then SHAKE_QUIET_MS (500 ms) of rest before the next gesture counts.
```
A shake toggles mute (the "Shake = mute" row can switch the gesture off); one vibration pulse confirms mute ON, two confirm OFF. If a normal shake does not register, the log line shows the strongest value of the gesture:
lower `SHAKE_PEAK_MG` in the constants block, rebuild, and test walking and car vibration for false triggers.

**2.0 update.** Shake to Mute is gone (request B, Q85). This entry is the record of 0.6 – 2.0 beta.

**Verification & Debugging Loop**
```bash
# [manual] Shake to Mute was removed in 2.0 (Q85); the block ran up to the 2.0 beta
python3 -I tests/probe_pure.py '
const ShakeTiming timing = {SHAKE_WINDOW_MS, SHAKE_STROKE_GAP_MIN_MS, SHAKE_STROKE_GAP_MAX_MS, SHAKE_QUIET_MS};
const AccelMg rest = {0, 0, 1000};
ShakeDetector d; memset(&d, 0, sizeof d);
uint32_t now = 0; int fired = 0;
for(int i = 0; i < 50; i++) { fired += vp_shake_update(&d, &rest, now, &timing) ? 1 : 0; now += 20; }
CHECK(fired == 0);                                                      /* a device that lies still never triggers */
for(int stroke = 0; stroke < 4; stroke++) {
    const AccelMg hit = {(stroke & 1) ? -1500 : 1500, 0, 1000};
    fired += vp_shake_update(&d, &hit, now, &timing) ? 1 : 0; now += 20;
    for(int i = 0; i < 5; i++) { fired += vp_shake_update(&d, &rest, now, &timing) ? 1 : 0; now += 20; }
}
CHECK(fired == 1);                                                      /* four reversals: exactly one trigger */
'
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
[ -z "$(ls law_enforcement_sniffer/workers/vp_motion.c law_enforcement_sniffer/core/vp_shake.c law_enforcement_sniffer/images/s_shake.png 2>/dev/null)" ] && echo "PASS the motion worker and the shake detector are gone" || echo "FAIL a motion file is still there"
! grep -rq "furi_hal_i2c_" law_enforcement_sniffer && echo "PASS no I2C call in the app" || echo "FAIL an I2C call is left"
```
The complete set of cases (orientation, slow waves, one report per gesture, sensor decoding) is the program of Q42.

---

### Q21. Why the receive filter is 58 kHz, and what "adjacent-channel skirts" means

**Problem**
With the official 270 kHz receive filter one strong carrier appears on many neighboring grid channels and scan mode would add them all.

**Symptoms & Logs**
Not an error. With the official preset (270.8 kHz filter, about 11 TETRA channels wide) one strong carrier is
visible on many neighboring grid channels, and scan mode would add all of them.

**Root Cause**
Channel spacing is 25 kHz; the RX filter bandwidth is `BW = 26 MHz / (8 x (4 + CHANBW_M) x 2^CHANBW_E)` with
`MDMCFG4 = CHANBW_E[7:6] CHANBW_M[5:4] DRATE_E[3:0]` (CC1101 datasheet, SWRS061). `0x67` -> E=1, M=2 ->
270.8 kHz. `0xF7` -> E=3, M=3 -> 58.0 kHz, the narrowest setting, which still passes a 24.3 kHz TETRA channel plus
the crystal error (about +-4 kHz at 390 MHz) and a 12.5 kHz PMR channel. Deviation and data rate matter only for
demodulation, which is never used here. A narrower filter also lowers the noise floor (about 6.7 dB).

**Code Solution**
`rssi_preset` (since 0.9.0 in `core/vp_cc1101.c`, loaded into the internal chip as an array and written pair by pair, then read back, into an external module: Q48) is the official `subghz_device_cc1101_preset_2fsk_dev47_6khz_async_regs` array
(`lib/subghz/devices/cc1101_configs.c`) with exactly one byte changed (`0x67 -> 0xF7`), in the layout
`{reg, value, ..., 0, 0, PATABLE[8]}` that `furi_hal_subghz_load_custom_preset()` expects (18 register pairs,
terminator, 8 PA bytes = 46 bytes).

Remaining limitation: with a 58 kHz filter the channels at +-25 kHz still see a strong carrier a few dB lower, and
+-50 kHz sometimes above the threshold, so scan mode can add a few extra uplinks around a strong site (the
`neighbour_smear` scenario shows the effect on a model). A "local maximum only" rule was rejected because it would
also discard genuine adjacent carriers of the same site (a missed carrier is worse than an extra list entry).
Lower the sensitivity (DOWN) or clear the list and use a higher threshold to thin it out.

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
import re
s = open('law_enforcement_sniffer/core/vp_cc1101.c').read()
arr = s.split('rssi_preset[VP_CC1101_PRESET_BYTES] = {')[1].split('};')[0]
b = [int(x, 16) for x in re.findall(r'0x[0-9A-Fa-f]{2}', arr)]
i = 0
while b[i]: i += 2
reg = dict(zip(b[0:i:2], b[1:i:2]))
m = reg[0x10]; bw = 26e6 / (8 * (4 + ((m >> 4) & 3)) * 2 ** ((m >> 6) & 3)) / 1e3
print('PASS' if len(b) == 56 and len(b) - (i + 2) == 8 and i // 2 == 23 else 'FAIL', 'preset layout (%d bytes, %d register pairs)' % (len(b), i // 2))
print('PASS' if abs(bw - 58.04) < 0.1 else 'FAIL', 'RX filter %.1f kHz' % bw)
EOF
```

---

### Q29. Power loss or card loss while the uplink list is saved (`storage_common_rename()` is not atomic)

**Problem**
The saved uplink list is one file, replaced on every save. If the battery or the SD card goes away during a save, the
list can disappear and the next start has to rediscover every carrier in a SCAN_DL sweep. Versions up to 0.6.0
claimed that the save "leaves either the old or the new complete file"; that promise was not true for this firmware.

**Symptoms & Logs**
After the cut the folder holds a complete `uplink.cfg.tmp` and no `uplink.cfg`:
```
/ext/apps_data/law_enforcement_sniffer/uplink.cfg.tmp        <- VPL3 header + every uplink, complete
```
0.6.0 ignored that file: `v0.6.0 start: 0 uplinks loaded, mode SCAN_DL`, and the first discovery wrote a new
`uplink.cfg` over the old tmp file, so the list was gone for good. 0.6.1 and later log instead (CLI `log`, shown with the current version):
```
Config: 3 accepted, 0 skipped
uplink.cfg unusable: recovered 3 uplinks from uplink.cfg.tmp (moved back to uplink.cfg)
v0.9.0 start: 3 uplinks loaded, mode MONITOR_UL
```
A failed save logs `Discovery added N uplinks, config NOT saved` and, when it is the only copy,
`Rename failed: uplink.cfg.tmp is kept as the only copy`.

**Root Cause**
`storage_common_rename()` in `applications/services/storage/storage_external_api.c` (Momentum `d3f89df`) does:
```c
if(storage_file_exists(storage, new_path)) {
    storage_common_remove(storage, new_path);     // <- the old uplink.cfg is deleted here ...
}
... S_API_MESSAGE(StorageCommandCommonRename) ... // <- ... and only now is the new name given
```
`storage_common_rename_safe()` refuses to replace (`FSE_EXIST`), so it cannot be used for an overwrite either. The
save is therefore four steps, and only one of them is dangerous:

| Power is cut during | `uplink.cfg` | `uplink.cfg.tmp` | 0.6.0 starts with | 0.6.1 starts with |
|---|---|---|---|---|
| 1. write of the tmp file | old, complete | partial | old list | old list (tmp ignored, removed by the next save) |
| 2. `sync` / close | old, complete | complete | old list | old list |
| 3. between "delete old" and "rename" | **absent** | complete | **empty list** | the tmp list, moved back (`recovered N uplinks`) |
| 4. after the rename | new, complete | absent | new list | new list |

A `.bak` copy (as one audit suggested) was not added: it needs `uplink.cfg -> uplink.cfg.bak` and then
`uplink.cfg.tmp -> uplink.cfg`, two renames with a window each, and a rule for "which of three files is newest". With
the tmp file alone there is one window and one rule: *uplink.cfg missing or unusable and uplink.cfg.tmp complete means
that the tmp file is the newest complete list*. Not covered (stated in `TECHNICAL_GAPS.md` 3.7): a damaged FAT file
system; and a second cut while the recovery rename itself failed and a later save truncates the kept tmp file.

**Code Solution**
The code lives in `platform/vp_storage.c` (0.9.0 layout; earlier versions had it in one file). Since 1.1 the transaction is one
function for both files of the app, `uplink.cfg` and `settings.cfg` (Q71); the log names the full path of the temporary file.
```c
// storage_replace_file(): tmp is written, synced and closed completely before any rename.
const bool ok = written && (storage_common_rename(storage, temp_path, full_path) == FSE_OK);
if(!ok) {
    if(written && !storage_common_exists(storage, full_path)) {
        FURI_LOG_W(TAG, "Rename failed: %s is kept as the only copy", temp_path);   // the only complete copy stays
    } else {
        storage_simply_remove(storage, temp_path);   // incomplete, or redundant next to a good file
    }
}
// vp_storage_save_config(): ok = storage_replace_file(storage, CONFIG_TEMP_PATH, CONFIG_FULL_PATH, buffer, length);
// vp_storage_load_config(): uplink.cfg wins; tmp is a fallback, moved back by a plain rename (no rewrite)
bool ok = storage_load_file(storage, CONFIG_FULL_PATH, buffer, list);
if(!ok && storage_common_exists(storage, CONFIG_TEMP_PATH)) {
    ok = storage_load_file(storage, CONFIG_TEMP_PATH, buffer, list);
    if(ok) { /* rename tmp -> cfg, log "recovered N uplinks" */ } else { /* log "not usable either" */ }
}
// worker_reset_list() (the "Clear uplink list" row of the settings; LEFT long does nothing since 0.9.0) removes BOTH files,
// so a deleted list cannot come back.
```

**Verification & Debugging Loop**
```bash
# [manual] record of the version it was written for: it reads worker_reset_list, which no longer exists (1.2); blocks 2-4 of this entry still run the recovery scenarios and the mutation
python3 -I - <<'EOF'
c = ''.join(open(p).read() for p in sorted(__import__('glob').glob('law_enforcement_sniffer/**/*.[ch]', recursive=True)))
def body(sig):
    i = c.index(sig); return c[i:c.index('\n}\n', i)]
load, save, replace = body('bool vp_storage_load_config('), body('bool vp_storage_save_config('), body('static bool storage_replace_file(')
reset = body('static void worker_reset_list(')
for label, good in [
    ('uplink.cfg is read before uplink.cfg.tmp', load.index('CONFIG_FULL_PATH') < load.index('CONFIG_TEMP_PATH')),
    ('tmp is tried only when uplink.cfg is unusable', 'if(!ok && storage_common_exists(storage, CONFIG_TEMP_PATH))' in load),
    ('recovery is a rename, not a rewrite', 'storage_common_rename(storage, CONFIG_TEMP_PATH, CONFIG_FULL_PATH)' in load and 'vp_storage_save_config' not in load),
    ('tmp is kept only as the only copy', 'written && !storage_common_exists(storage, full_path)' in replace and 'storage_replace_file(storage, CONFIG_TEMP_PATH, CONFIG_FULL_PATH, buffer, length)' in save),
    ('the save comment does not promise atomicity', 'NOT atomic' in c and 'leaves either the old or the new complete file' not in c),
    ('reset removes both files', 'CONFIG_FULL_PATH' in reset and 'CONFIG_TEMP_PATH' in reset)]:
    print('PASS' if good else 'FAIL', label)
EOF
```
```bash
# the firmware really deletes the destination first (needs a Momentum checkout)
M="${MOM:-/root/Momentum-Firmware}"; F="$M/applications/services/storage/storage_external_api.c"
[ -f "$F" ] || { echo "SKIP (no Momentum checkout at $M)"; exit 0; }
python3 -I - "$F" <<'EOF'
import re, sys
t = open(sys.argv[1]).read()
def fn(name):
    i = t.index('FS_Error ' + name + '('); return t[i:t.index('\n}\n', i)]
rename, safe = fn('storage_common_rename'), fn('storage_common_rename_safe')
print('PASS' if re.search(r'storage_file_exists\(storage, new_path\)\)\s*\{\s*storage_common_remove\(storage, new_path\)', rename) else 'FAIL',
      'storage_common_rename deletes an existing destination first (not atomic)')
print('PASS' if 'FSE_EXIST' in safe else 'FAIL', 'storage_common_rename_safe refuses to replace an existing file')
EOF
```
```bash
# the whole app against a fake card that models the delete-then-rename window (about 10 s per scenario)
M="${MOM:-/root/Momentum-Firmware}"
[ -d "$M/lib/u8g2" ] || { echo "SKIP (no Momentum checkout at $M)"; exit 0; }
for s in power_cut_recovery stale_tmp_ignored both_unusable rename_cut_restart storage_failures; do
  out=$(SIM_SCENARIO=$s MOMENTUM_DIR="$M" python3 -I tests/run_simulation.py asan 2>&1 | tail -n 2 | head -n 1)
  case "$out" in *" 0 failures") echo "PASS $s: $out";; *) echo "FAIL $s: $out";; esac
done
```
```bash
# mutation control: with the fallback switched off the recovery scenario MUST fail
M="${MOM:-/root/Momentum-Firmware}"
[ -d "$M/lib/u8g2" ] || { echo "SKIP (no Momentum checkout at $M)"; exit 0; }
W="$(mktemp -d)"; cp -r law_enforcement_sniffer tests "$W"/
python3 -I - "$W/law_enforcement_sniffer/platform/vp_storage.c" <<'EOF'
import sys
p = sys.argv[1]; c = open(p).read()
old = 'if(!ok && storage_common_exists(storage, CONFIG_TEMP_PATH)) {'
assert c.count(old) == 1
open(p, 'w').write(c.replace(old, 'if(false && storage_common_exists(storage, CONFIG_TEMP_PATH)) {'))
EOF
if SIM_SCENARIO=power_cut_recovery MOMENTUM_DIR="$M" python3 -I "$W/tests/run_simulation.py" asan >"$W/out.txt" 2>&1
then echo "FAIL the mutant (recovery disabled) was not caught"; else echo "PASS the mutant (recovery disabled) is caught"; fi
rm -rf "$W"
```
```bash
# [manual] on the device, after copying uplink.cfg to uplink.cfg.tmp and deleting uplink.cfg (qFlipper / SD reader)
# start the app, open the CLI `log`: expected "recovered N uplinks from uplink.cfg.tmp (moved back to uplink.cfg)"
# and the folder holds uplink.cfg again, no uplink.cfg.tmp.
```
Debugging loop: if "recovered" never appears, check in this order: (1) `ls /ext/apps_data/law_enforcement_sniffer/` (a tmp file
without the `VPL3` line or larger than 4 KB is "not usable either"); (2) the first line of the CLI log after start
(`Config: N accepted, M skipped` shows how the tmp file was parsed); (3) `SIM_SCENARIO=both_unusable` reproduces
the unusable case on the host.

---

### Q30. Does the CC1101 really receive the 380-385 MHz uplink band? (specified range versus HAL range)

**Problem**
The requirement fixes the uplink at downlink minus 10 MHz, i.e. 380.0125-384.9875 MHz. The CC1101 data sheet specifies
the chip for 300-348 / 387-464 / 779-928 MHz, so the whole uplink band sits **below the specified 387 MHz edge**, while
the firmware's frequency check lets it through without a word.

**Symptoms & Logs**
Nothing fails. `furi_hal_subghz_is_frequency_valid()` returns `true`, the tune succeeds, RSSI is read. What a user
could see on a unit where the band does not work well (hypothetical, not observed, no device test exists): MONITOR_UL
never alerts although a terminal transmits nearby; the RSSI of every uplink stays flat at the noise floor. The app
now says so at every start (CLI `log`; the text of 1.1, with the owner's result):
```
Uplink band 380-385 MHz is below the CC1101's specified range (387-464 MHz): the HAL accepts it; reception at 381 MHz is confirmed on the author's Flipper (Momentum, internal CC1101), not guaranteed on another unit or module
```

**Root Cause**
Three different statements in three places, easily mixed up:

| Source | Range | Meaning |
|---|---|---|
| CC1101 data sheet (Texas Instruments) | 300-348 / 387-464 / 779-928 MHz | where the synthesizer and the chip are specified |
| `furi_hal_subghz_is_frequency_valid()` (Momentum `furi_hal_subghz.c`) | 281-361 / 378-481 / 749-962 MHz | "YARD Stick One extended range ... at your own risk, the PLL may not lock" |
| `furi_hal_subghz_check_tx()` default range | 299.999-350.000 / 386.999-467.750 / 778.999-928.000 MHz | even Momentum's own transmit rules call anything below 386.999 MHz "outside default range" |

On top of that `furi_hal_subghz_set_frequency_and_path()` selects `FuriHalSubGhzPath433` for 377.999-481 MHz: the
board's 433 MHz RF path is used for 380 MHz. How much loss that path adds at 380 MHz is not documented in the sources
available here. The downlink grid (390.0125-394.9875 MHz) and PMR446 (446.00625-446.19375 MHz) are inside the
specified range. This cannot be fixed in software: either the chip locks and receives with lower sensitivity, or it
does not.

**Code Solution**
No code can widen the range, so the app does three honest things: it logs the warning above at every start; it states
the limit in the header ("Honest limits") and next to the constants; and `README.md` / `TECHNICAL_GAPS.md` 2.2 / the
device checklist ask for a field test. The downlink sweep (SCAN_DL up to 0.9.3, the full calibration since 1.0) and PMR do not depend on the uplink band, so they stay useful
even if the test fails.
```c
// RF caveat: the CC1101 is specified for 300-348 / 387-464 / 779-928 MHz. The downlink ... uplink 380-385 MHz is below
// 387 MHz. Momentum's HAL accepts it (extended range 378-481 MHz, "the PLL may not lock"),
// so MONITOR_UL / HYBRID reception there is not guaranteed by the data sheet. The author confirmed
// reception at 381 MHz on his Flipper (Momentum, internal CC1101); other units and modules are not measured.
FURI_LOG_W(
    TAG,
    "Uplink band 380-385 MHz is below the CC1101's specified range (387-464 MHz): the HAL accepts it; reception at "
    "381 MHz is confirmed on the author's Flipper (Momentum, internal CC1101), not guaranteed on another unit or module");
```
**1.1 update (the audit of 2026-11-13).** The owner states that his Flipper (Momentum, internal CC1101) receives at 381 MHz, and his
reports of 2026-11-12 show real levels in the band (the hump of Q61). The start log, the log of the uplink pass of the calibration and
section 5 of the report say so now; they still say that another unit or module is not guaranteed, because that is what the data sheet
and the HAL say. The audit also proposed +5 dB on every RSSI of 380-385 MHz, for the loss of the 433 MHz matching network: it was not
adopted. No measurement gives the number, and an offset moves every AUTO threshold, the resting levels and the siren level of the band
by the same amount; the comparison of item 16 of the checklist is the measurement that could justify one (AUDIT_REPORT.md).
Field test (only with equipment you are licensed to operate, receive only on the Flipper): put a known source
inside 380-385 MHz (your own terminal, a signal generator) and a comparable one near 391-394 MHz, and compare the
RSSI shown by the app at the same distance. A big drop or no response at 380-385 MHz means that unit cannot be used
for MONITOR_UL.

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
c = ''.join(open(p).read() for p in sorted(__import__('glob').glob('law_enforcement_sniffer/**/*.[ch]', recursive=True)))
dl = [390012500 + i * 25000 for i in range(200)]
ul = [f - 10000000 for f in dl]
print('PASS' if all(f < 387000000 for f in ul) else 'FAIL', 'every one of the 200 uplink channels is below the specified 387 MHz edge')
print('PASS' if all(387000000 <= f <= 464000000 for f in dl) else 'FAIL', 'every downlink channel is inside the specified range')
print('PASS' if all(378000000 <= f <= 481000000 for f in ul) else 'FAIL', 'every uplink channel is inside the HAL range (no furi_crash)')
entry = open('law_enforcement_sniffer/law_enforcement_sniffer.c').read()
print('PASS' if "the uplink band 380-385 MHz is below the CC1101's specified 387 MHz" in entry else 'FAIL', 'the limit of the uplink band is written in the header of the entry point (2.1: no start-up log line any more)')
print('PASS' if 'the author received 381 MHz on his Flipper' in entry and 'other units are not guaranteed' in entry else 'FAIL', "the owner's 381 MHz result is in the note (1.1)")
EOF
```
```bash
# what the firmware itself says (needs a Momentum checkout)
M="${MOM:-/root/Momentum-Firmware}"; F="$M/targets/f7/furi_hal/furi_hal_subghz.c"
[ -f "$F" ] || { echo "SKIP (no Momentum checkout at $M)"; exit 0; }
grep -q 'value >= 378000000 && value <= 481000000' "$F" && echo "PASS HAL accepts 378-481 MHz" || echo "FAIL HAL range changed"
grep -q 'PLL may not lock' "$F" && echo "PASS HAL says the PLL may not lock" || echo "FAIL HAL comment changed"
grep -q 'value >= 386999938 && value <= 467750000' "$F" && echo "PASS default (specified) range starts at 387 MHz" || echo "FAIL default range changed"
grep -q 'FuriHalSubGhzPath433' "$F" && echo "PASS 433 MHz RF path serves 378-481 MHz" || echo "FAIL path selection changed"
```
```bash
# [manual] device test of the uplink band, see TECHNICAL_GAPS.md section 7, item "uplink band"
# expected: RSSI at 380-385 MHz reacts to a known source at a level comparable to 391-394 MHz; otherwise record the unit as "UL not usable"
```
Debugging loop: no alert in MONITOR_UL but alerts in PMR or a discovery by the full calibration means the band, not the code (the
logic is covered by 126 simulation scenarios); lower the AUTO margin only after the noise floors in the settings list
(Noise UL) look plausible, because a flat UL floor of about -110 dBm with no reaction to a nearby transmitter is the
signature of a chip that is not receiving there.

---

### Q31. Why `malloc()` results are not checked for NULL

**Problem**
An audit asked for a NULL check after every `malloc()` ("production-ready code never trusts the allocator"). The app
has six `malloc()` calls: the `VineApp` block, the `VpReport` (the scan-report records), the 4 KB config buffer in
`vp_storage_save_config()` and the same buffer in `vp_storage_load_config()`, the one block that holds the row buffer
and the write buffer of the report export (`vp_report_storage.c`) and the `AboutLayout` of the About screen. Is a check
missing?

**Symptoms & Logs**
Nothing to observe in normal use. On an exhausted heap the Flipper does not continue with a NULL pointer: it stops
with a Furi crash whose message is `out of memory` (a request of size 0 stops with `malloc(0)`).

**Root Cause**
In this firmware `malloc()` is a one-line wrapper around FreeRTOS' `pvPortMalloc()`, and that function ends with
(Momentum `d3f89df`, `furi/core/memmgr_heap.c`):
```c
furi_check(pvReturn, xWantedSize ? "out of memory" : "malloc(0)");
pvReturn = memset(pvReturn, 0, xToWipe);
return pvReturn;
```
`configUSE_MALLOC_FAILED_HOOK` is 0 (`targets/f7/inc/FreeRTOSConfig.h`). A NULL branch after `malloc()` is thus
unreachable code: it cannot be tested, it suggests a recovery that does not exist and it hides where the real failure
mode is handled (the crash message). All six sizes are non-zero (`sizeof` of a type or a non-zero constant).

**Code Solution**
No NULL branches; instead the premise is written down where the allocations are (`platform/vp_storage.c`, with a
one-line pointer at the other call sites), and a contract fails when a seventh `malloc()` appears without a decision:
```c
// Memory: Furi's malloc() never returns NULL. pvPortMalloc() ends in furi_check(ptr, "out of memory")
// (furi/core/memmgr_heap.c) and the block comes back zeroed, so an exhausted heap is a controlled crash with
// that message, not a NULL dereference. The malloc() calls below (and the one for VineApp) therefore carry no
// NULL check on purpose.
```
If a future change needs graceful degradation (for example a large optional buffer), the right tool is a check of the
free heap before the allocation (`memmgr_get_free_heap()`), not a NULL test. The two larger blocks, the report
(about 20 KB) and the About layout (about 4 KB), are allocated once, so the free heap would be read at that moment only.

**Verification & Debugging Loop**
```bash
python3 -I - <<'KBPY'
import glob, re
c = ''.join(open(p, encoding='utf-8').read() for p in sorted(glob.glob('law_enforcement_sniffer/**/*.[ch]', recursive=True)))
calls = re.findall(r'=\s*malloc\(', c)
print('PASS' if len(calls) == 13 else 'FAIL', 'exactly thirteen malloc() calls (found %d; 2.2 added the Clear Reports batch and the in-part .fmf read): a new one needs a decision' % len(calls))
print('PASS' if "never returns NULL" in c and 'out of memory' in c else 'FAIL', 'the allocation note is in the source')
KBPY
python3 -I tests/check_source_contracts.py | tail -n 1
```
```bash
# the firmware's own allocator (needs a Momentum checkout)
M="${MOM:-/root/Momentum-Firmware}"; F="$M/furi/core/memmgr_heap.c"
[ -f "$F" ] || { echo "SKIP (no Momentum checkout at $M)"; exit 0; }
grep -q 'furi_check(pvReturn, xWantedSize ? "out of memory" : "malloc(0)")' "$F" && echo "PASS pvPortMalloc crashes instead of returning NULL" || echo "FAIL allocator changed: re-check Q31"
grep -q 'define configUSE_MALLOC_FAILED_HOOK *0' "$M/targets/f7/inc/FreeRTOSConfig.h" && echo "PASS no malloc-failed hook" || echo "FAIL hook configuration changed"
```
Debugging loop: if a future firmware makes `malloc()` return NULL, the second block prints FAIL and the NULL
question has to be reopened for the six calls; the first block keeps the number of call sites from growing silently.

---

### Q34. Who may touch which field of `VineApp` after the split (the thread-safety map)

**Problem**
Four threads (the dispatcher thread that runs the GUI callbacks, `VineRadio`, `VineMotion` and, since 0.8.x, the siren thread `VineBuzzer`) share one `VineApp`; the GUI service thread also runs the draw callbacks. After the split the code that touches a field is in different files, so the rule "who may read and write what" has to be written down and checkable, or a later edit introduces a data race that no compiler reports.

**Symptoms & Logs**
A race shows up only under ThreadSanitizer or as a rare torn read on the device:
```
WARNING: ThreadSanitizer: data race (pid=...)
  Write of size 4 at 0x... by thread T2:
    #0 vp_... workers/vp_radio_worker.c:...
  Previous read of size 4 at 0x... by main thread:
    #0 ... ui/vp_view_radar.c:...
```
The simulation of this project runs every scenario under TSan for exactly this reason (Q27).

**Root Cause**
Each field has one of four access classes; the class is written next to the field in `platform/vp_state.h`:

| Class | Fields | Rule |
|---|---|---|
| shared, `state_lock` | `app_running`, `muted`, `stealth`, `shake_enabled`, `siren_level`, `mode`, thresholds, noise floors, `calibrate_*`, `current_*`, `alert_*`, the report flags and export state (`export_*`, `report_has_data`), `about_scroll` / `about_max_scroll`, sensor state, `active_radio`, `ext_chip_version` | every read and write between `furi_mutex_acquire(app->state_lock, ...)` and `release`; screens read a copy (`UiSnapshot`) |
| uplink list, `freq_list_lock` | `freq_list` | written by the radio worker (and by main before the worker starts); every access under `freq_list_lock`; the two locks are never held at the same time |
| radio-worker private | `scheduler`, `uplink_detect[]`, `pmr_detect[]`, `last_notify_tick`, `last_siren_tick`, `siren_played`, `report` (the observation records), `session_start_tick`, `report_published` | touched by `VineRadio` only: no lock, no sharing (the other threads see the report only through the flags above) |
| dispatcher-thread only | `splash_active`, `export_row_shown`, `antenna_row_shown`; `splash_start_tick` is written once before the GUI is attached and is read-only afterwards | input callback and tick callback run on the same thread |

The siren fields belong to the third class on purpose: the decision is taken in the radio worker, in the same function that records the start tick, so there is no second writer and nothing to lock. `notification_message()` is always called outside `state_lock` (the notification service can take a while and the draw callback needs the same mutex, Q15).

**Code Solution**
```c
// vp_state_take_snapshot(): one lock at a time, copied, released, then drawn from the copy
furi_mutex_acquire(app->state_lock, FuriWaitForever);
snap->mode = app->mode;  snap->muted = app->muted;  /* ... */
furi_mutex_release(app->state_lock);
furi_mutex_acquire(app->freq_list_lock, FuriWaitForever);
snap->uplink_count = app->freq_list.count;
furi_mutex_release(app->freq_list_lock);
```
New shared fields are added to the `state_lock` block and to `UiSnapshot`, never as a bare global in a module.

**0.9.0 update.** The two radio fields `active_radio` and `ext_chip_version` are written once by the radio worker when it starts (`platform/vp_radio_hal.c`, under `state_lock`; since 1.1 a second time at a failover, by the same thread under the same lock, Q66) and read through `UiSnapshot.antenna`; `ext_lost_ms` (1.1) is written and read by the radio worker only (the export runs there); the "Antena" row is read-only, so no key handler writes them. The one data race ThreadSanitizer reported during the 0.9.0 work was in the test model, not in the app: the fault controls of the simulated external module (`so_stuck_high`, `dead_after`, `die_after_rssi`, and the access counter) were plain integers written by the scenario thread while the radio worker read them. They are `_Atomic` now (`tests/sim/sim.h`, `tests/sim/sim_ext_radio.inc`) and the three scenarios that change them while the worker runs (`ext_dies_mid_window`, `ext_dies_mid_run`, `ext_bus_stuck_mid_run`) finish with `0 failures` under TSan.

**1.1 update.** New fields and their class: `prefs` (the language and the siren tone) and `prefs_save_request` are shared under `state_lock` (written by the dispatcher thread from the settings list, the request consumed by the radio worker, which writes `settings.cfg`, Q71); `siren_tone_armed` is shared under `state_lock` (written by the radio worker with every siren, read by the buzzer thread, Q73); `last_siren_cooldown_ms` is radio-worker private (the pause of the siren that played); `calibrating_full` is shared (the calibration screen says which calibration runs). Every screen reads the language from `UiSnapshot.language`, taken with the rest of the snapshot.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I - <<'PYEND'
import re
from pathlib import Path
state = Path('law_enforcement_sniffer/platform/vp_state.h').read_text()
worker = Path('law_enforcement_sniffer/workers/vp_radio_worker.c').read_text()
private = state[state.index('radio worker private state'):state.index('shared state, protected by state_lock')]
for name in ('last_notify_tick', 'last_siren_tick', 'siren_played'):
    others = [str(p) for p in Path('law_enforcement_sniffer').rglob('*.c') if p.name not in ('vp_radio_worker.c', 'vp_radio_tx.c') and re.search(r'app->%s\b' % name, p.read_text())]
    print('PASS' if name in private and not others else 'FAIL', name, 'is worker-private; used elsewhere:', others)
txsrc = Path('law_enforcement_sniffer/workers/vp_radio_tx.c').read_text()
start = txsrc.index('tx_alert(VineApp* app')
body = txsrc[start:txsrc.index('\n}\n', start)]
print('PASS' if body.index('furi_mutex_release(app->state_lock)') < body.index('vp_alert_play(') else 'FAIL', 'the notification is queued after state_lock is released')
print('PASS' if not re.search(r'^(static\s+)?(bool|int|uint\w+|float)\s+\w+\s*(=|;)', ''.join(p.read_text() for p in Path('law_enforcement_sniffer').rglob('*.c')), flags=re.M) else 'FAIL', 'no mutable file-level variable in any module')
PYEND
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py tsan | tail -n 2
```
The TSan run takes a few minutes (it runs in real time, Q27) and must end with `0 failures` and `exit code 0`. A TSan report names both accesses; the fix is to move the field into the right class above, not to add a lock around the single access.

---

### Q36. The 30 seconds of silence after the siren: counted from the sound, not from the call, and not through `ALERT_COOLDOWN_MS`

**Problem**
After a siren there must be 30 s without the buzzer, counted strictly from the moment the sound has stopped, while `notification_message()` returns immediately.

**Symptoms & Logs**
The literal specification (`ALERT_COOLDOWN_MS = 1200U + 30000U = 31200U`, used by the existing notification gate) produces two wrong behaviors that are visible in the log:
```
12:00:00 ALERT TETRA UL 381012500 Hz, peak -88 dBm              <- normal detection, LED + vibration
12:00:04 (an extremely close terminal, peak -60 dBm, is NOT announced: the gate is closed until 12:00:31)
```
* one gate of 31.2 s for everything silences the LED and the vibration for 31 s as well, so an ordinary detection hides the extreme one that follows it;
* the 31.2 s start when the call is made, not when the sound stops: if the notification thread starts the sequence late, the silence is shorter than 30 s.

**Root Cause**
SDK facts (`applications/services/notification/notification_app_api.c`): `notification_message()` puts the sequence into a queue of 8 messages and returns at once (it waits only when the queue is full); the notification thread plays the sequence afterwards. So "the time of the call" is the earliest possible start of the sound, and `start + 1200 ms` is the earliest possible end. The app cannot observe the end of the sound (`notification_message_block()` would wait for it, but it blocks the radio worker for 1.2 s, Q37), so the pause is computed: `SIREN_COOLDOWN_MS = ALERT_SEQUENCE_MS (1200) + SIREN_END_SLACK_MS (100) + ALERT_PAUSE_MS (30000) = 31300 ms`. The 100 ms slack is a margin for the wake-up latency of the notification thread, not a measurement; the app queues at most one sequence per 1.5 s and the siren lasts 1.2 s, so the queue is normally empty when the siren is queued and the latency is a scheduling delay of the order of milliseconds.

Two independent clocks result: the LED / vibration alert keeps its own 1500 ms gate (`ALERT_COOLDOWN_MS`), the siren has `SIREN_COOLDOWN_MS` and is only ever played inside the first gate, so it is never queued behind another sequence.

**Code Solution**
```c
#define ALERT_COOLDOWN_MS  1500U                                   // LED / vibration: one per 1.5 s
#define ALERT_SEQUENCE_MS  1200U
#define ALERT_PAUSE_MS     30000U
#define SIREN_END_SLACK_MS 100U
#define SIREN_COOLDOWN_MS  (ALERT_SEQUENCE_MS + SIREN_END_SLACK_MS + ALERT_PAUSE_MS)
_Static_assert(SIREN_COOLDOWN_MS >= (ALERT_SEQUENCE_MS + ALERT_PAUSE_MS), "The pause must start after the sound has ended");

bool vp_siren_due(bool extreme, bool played_before, uint32_t now, uint32_t last_start, uint32_t cooldown_ticks) {
    if(!extreme) return false;
    if(!played_before) return true;                       // the first siren is never held back (tick 0 is not "recent")
    return vp_ticks_elapsed(now, last_start, cooldown_ticks);   // wrap-safe: (uint32_t)(now - last_start) >= cooldown
}
```
While the siren pause runs, an extreme signal still gets the normal LED + vibration alert every 1.5 s; only the buzzer is held back. The tick counter is 32 bit; `vp_ticks_elapsed()` subtracts before it compares, so the 49.7-day wrap is harmless (scenario `tick_wrap_alert`).

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/probe_pure.py 'const uint32_t c = 31300U; CHECK(vp_siren_due(true, false, 0U, 0U, c)); CHECK(!vp_siren_due(true, true, c - 1U, 0U, c)); CHECK(vp_siren_due(true, true, c, 0U, c)); CHECK(!vp_siren_due(false, true, c * 2U, 0U, c)); CHECK(vp_siren_due(true, true, 10U, 0xFFFFFFFFU - (c - 11U), c)); CHECK(!vp_siren_due(true, true, 9U, 0xFFFFFFFFU - (c - 11U), c)); CHECK(SIREN_COOLDOWN_MS == 31300U); CHECK(ALERT_COOLDOWN_MS == 1500U);'
python3 -I tests/check_source_contracts.py | tail -n 1
SIM_SCENARIO=siren_extreme MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan | grep -E "^== |checks|exit code" | tail -n 3
```
`siren_extreme` keeps a -60 dBm carrier on the air and moves the simulated tick counter: it wraps between the first siren and the first re-alert, and later the clock jumps 22 s forward. It requires the first siren, then LED + vibration only (no second buzzer) at the 5 s re-alert and 22 s later, still inside the pause, and a second siren only afterwards, with at least `ALERT_PAUSE_MS` of silence after the end of the sound; the recorded gap is in TECHNICAL_GAPS 3.11. The mutation control that shortens the cooldown must make the static assertion or a logic check fail (Q38).


**1.1 update.** The pause follows the tone that played (Q73): `vp_siren_tone_cooldown_ms()` is the length of that sound + `SIREN_END_SLACK_MS` + `ALERT_PAUSE_MS`, 31,300 ms for the classic siren (unchanged) and 10,112 + 100 + 30,000 = 40,212 ms for the organ theme; the radio worker keeps the value of the siren it started (`last_siren_cooldown_ms`) and compares the next one against it, so 30 s of silence follow the end of either sound.

**0.9.0 update.** The pause is still counted from the end of the sound (`SIREN_COOLDOWN_MS` = 1,200 + 100 + 30,000 ms = 31,300 ms), but the sound now ends on its own thread: the radio worker computes the end from the start tick and never waits for the buzzer (Q46); the notification sequence only carries the lights and the vibration (Q37).

---

### Q40. Faster PMR446 detection: why the window shrinks to 6 ms and the tour stays per channel (no wideband measurement)

**Problem**
Finding out whether there is activity on the 16 PMR446 channels takes one tour: 16 x (window + settle + hop overhead), about
304 ms with the 16 ms window of 0.8.1. A transmission shorter than the time between two visits of its channel is reported late
or missed, and a carrier that is on only part of the time (DMR Tier I, TDMA) is hard to confirm. Two ways to be faster were
weighed: (a) one wideband measurement on 446.100 MHz with a 203 kHz (`MDMCFG4 = 0x87`) or 271 kHz (`0x67`) filter, so that no
hop is needed; (b) the same per-channel tour with a shorter window.

**Symptoms & Logs**
* The tour, from the constants: `RX_SETTLE_MS` 1 ms + window 16 ms + about 2 ms (idle, PLL calibration, flush, SPI) = about 19 ms
  per channel, x 16 = 304 ms (Q12 puts the hop overhead at about 3 ms; it is an estimate, not measured on a device).
* In the model below, a DMR-like carrier (60 ms frame, one burst of 27.5 ms) is confirmed only after 1.44 s on average with
  16 ms windows, and in 90 % of the 3 s transmissions; an FM carrier after 191 ms.
* Simulation, PMR mode: `PMR mode: 166 channel visits in 1200 ms (138 per second)`. With 16 ms windows the same scenario gives
  `69 channel visits in 1200 ms (57 per second)` and the check `>= 100` fails (mutation control `pmr-window-visits`).

**Root Cause**
1. *Wideband costs sensitivity by physics.* The CC1101 reports the power in its whole channel filter (DN505 / datasheet
   SWRS061: `BW = 26 MHz / (8 x (4 + CHANBW_M) x 2^CHANBW_E)`): `0xF7` = 58.0 kHz, `0x87` = 203.1 kHz, `0x67` = 270.8 kHz. A 12.5 kHz
   carrier inside the filter gives the same power, the noise grows by 10 log10(BW / 58.0) = **+5.4 dB** (0x87) or **+6.7 dB**
   (0x67): free-space range x 0.53 / x 0.46, with a path-loss exponent of 3.5 about x 0.70 / x 0.65. In addition: the information
   "one or two channels, not all of them" is lost (a broadband interferer looks like a PMR user); the edge channels (Ch 1 and 16,
   +-93.75 kHz from 446.100) sit near the -3 dB point of a 203 kHz filter and the datasheet gives no filter shape, so how much they
   lose is unknown; the per-channel median that makes the noise floor robust against one talking user (`worker_calibrate`) no
   longer exists (the single floor would be contaminated); and HYBRID mode would have to switch the filter between 58 kHz (TETRA)
   and wide (PMR): both exported ways to write registers (`furi_hal_subghz_load_custom_preset`, `furi_hal_subghz_load_registers`)
   start with `furi_hal_subghz_reset()`, the cost of that was not measured.
2. *The 4-group variant* (4 channels per 58 kHz filter, centers 446.025 / .075 / .125 / .175 MHz, so the outer channels sit
   +-18.75 kHz from the center) was dropped for the same reason: the filter shape is not in the datasheet, the attenuation figures
   quoted for it (-1.25 dB, -1.9 dB with +-10 ppm of the crystal, which is +-4.46 kHz at 446 MHz) could not be verified, a strong
   channel hides a weak one in its group, and the screen would show the group center instead of the channel.
3. *The tour is dominated by the window* (16 of 19 ms per channel), and PMR analog FM is a continuous carrier, so a window of
   6 samples is enough for `MIN_HITS = 2`. `RX_SETTLE_MS` stays 1 ms: DN505's response times (RX entry to the first valid
   RSSI) are quoted in the request as 0.6 - 0.76 ms at 2.4 kBaud (CC2500 examples) and are recalled the same way here; the document was not
   re-read in this work. They depend on the filter bandwidth and data rate; this preset runs at
   about 4.8 kBaud (`MDMCFG3 = 0x83`, `DRATE_E = 7`).
4. *The confirmation chain decides the TDMA case.* `DETECT_CONFIRM` = 3 consecutive windows, each at least 2 hits; any window with
   fewer hits breaks the chain. With 16 ms windows three windows take about 57 ms, longer than a 27.5 ms burst, so the chain only
   completes when a window happens to be cut short; with 6 ms windows three windows take about 27 ms and fit into a burst. The
   model (random start of the transmission, random TDMA phase, 4000 trials per row, 3 s transmissions, hop overhead 3 ms):

| Window | Signal | Alert latency, mean | median | 95 % | Alert within 3 s |
|---|---|---|---|---|---|
| 16 ms | FM, continuous | 191 ms | 192 ms | 329 ms | 100 % |
| 6 ms | FM, continuous | 91 ms | 92 ms | 157 ms | 100 % |
| 16 ms | DMR-like TDMA | 1440 ms | 1345 ms | 2807 ms | 90 % |
| 6 ms | DMR-like TDMA | 409 ms | 296 ms | 904 ms | 100 % |

   A tour of 16 x (6 + 3) ms = 144 ms (instead of 304 ms) is a 2.1 x gain for FM, about 3.5 x for TDMA. The first window of a
   transmission is evaluated after 9 ms, but the alert needs the confirmation: about 90 ms on average for FM, not 16 ms.
5. *Sensitivity is not free either.* Six samples instead of 16 make "at least 2 hits" harder for a signal near the threshold.
   Gaussian model (independent samples, 1 false alarm per hour as the design point; sigma = per-sample noise of the RSSI):

| sigma | same threshold: 50 % point | equal false-alarm rate: 50 % point | false alarms per hour at the old threshold |
|---|---|---|---|
| 1.0 dB | 0.73 dB worse | 0.36 dB worse | 0.005 (was 1) |
| 1.5 dB | 1.10 dB worse | 0.54 dB worse | 0.005 (was 1) |
| 2.0 dB | 1.47 dB worse | 0.72 dB worse | 0.005 (was 1) |

   So the change is not "0 dB": with unchanged thresholds a marginal signal needs about 1 dB more, and false alarms from noise fall
   by a factor of about 200, which can be spent by raising the sensitivity again (UP / DOWN);
   at equal false-alarm rate the loss is 0.4 - 0.7 dB. The calibration of the PMR floor uses the same window, so floor and
   detection use the same statistic (the peak of 6 samples). Real RSSI noise is not Gaussian; check on the device.
   Not verified: the hop overhead (3 ms), the real number of samples per window (`furi_delay_ms(1)` can return early, so at
   least 6), the real behavior of DMR radios (burst length, slot use), the filter edge, false alarms in a real environment.

**Code Solution**
```c
// core/vp_config.h
#define SCAN_WINDOW_MS    16U
#define PMR_WINDOW_MS     6U      // was 16U (0.8.1)
#define MONITOR_WINDOW_MS 60U
#define SAMPLE_DELAY_MS   1U
#define RX_SETTLE_MS      1U      // unchanged: DN505 0.6 - 0.76 ms (as quoted, not re-read)
_Static_assert(PMR_WINDOW_MS >= (2U * MIN_HITS * SAMPLE_DELAY_MS), "PMR window must hold at least 2 x MIN_HITS samples");
_Static_assert(PMR_WINDOW_MS <= SCAN_WINDOW_MS, "PMR carriers are continuous: the PMR window must not be longer than the scan window");
```
The bounds are written with the constants they depend on, not with 4 and 16, so that changing `MIN_HITS` or `SAMPLE_DELAY_MS`
moves the lower bound with it. The upper bound keeps the PMR window from drifting above the generic scan window; a deliberate
longer window (for slower TDMA) needs the assert and this entry changed together.

**Verification & Debugging Loop**
```bash
grep -q '#define PMR_WINDOW_MS     6U' law_enforcement_sniffer/core/vp_config.h && echo "PASS PMR window 6 ms" || echo "FAIL PMR window"
grep -q 'PMR_WINDOW_MS >= (2U \* MIN_HITS \* SAMPLE_DELAY_MS)' law_enforcement_sniffer/core/vp_config.h && echo "PASS lower bound tied to MIN_HITS" || echo "FAIL lower bound"
grep -q '#define RX_SETTLE_MS      1U' law_enforcement_sniffer/core/vp_config.h && echo "PASS settle 1 ms" || echo "FAIL settle"
python3 -I tests/probe_pure.py 'CHECK(vp_window_ms_for_kind(KindPmr) == 6U && vp_window_ms_for_kind(KindDownlink) == 16U && vp_window_ms_for_kind(KindUplink) == 60U);'
python3 -I - <<'EOF'
import math
bw = lambda e, m: 26e6 / (8 * (4 + m) * 2 ** e)
f7, h87, h67 = bw(3, 3), bw(2, 0), bw(1, 2)          # MDMCFG4 high nibble: E = bits 7:6, M = bits 5:4 (0xF7 = 0xF5 since 2.0, Q87)
d87, d67 = 10 * math.log10(h87 / f7), 10 * math.log10(h67 / f7)
print('BW 0xF7 %.1f kHz, 0x87 %.1f kHz, 0x67 %.1f kHz; noise +%.1f dB / +%.1f dB' % (f7 / 1e3, h87 / 1e3, h67 / 1e3, d87, d67))
ok = abs(f7 - 58036) < 5 and abs(h87 - 203125) < 5 and abs(h67 - 270833) < 5 and abs(d87 - 5.44) < 0.02 and abs(d67 - 6.69) < 0.02
print('PASS' if ok else 'FAIL', 'filter bandwidths and the noise penalty of a wideband measurement')
EOF
python3 -I - <<'EOF'
import random, statistics
def trial(w, o, kind, rng, need=3, dur=3000.0):
    sig = rng.randrange(16); start = rng.uniform(0, 16 * (w + o)); phase = rng.uniform(0, 60.0)
    on = lambda t: t >= start and t < start + dur and (kind == 'fm' or ((t - phase) % 60.0) < 27.5)
    t = 0.0; ch = 0; confirm = 0
    while t < start + dur + 5000:
        while True:
            hits = sum(on(t + o + k) for k in range(w)) if ch == sig else 0
            t += o + w
            above = hits >= 2
            confirm = confirm + 1 if above else 0
            if above and confirm >= need: return t - start
            if not (above and confirm < need): break
        ch = (ch + 1) % 16
    return None
def run(w, kind, n=4000):
    rng = random.Random(1); r = [trial(w, 3, kind, rng) for _ in range(n)]
    ok = [x for x in r if x is not None and x <= 3000]
    return len(ok) / n, statistics.mean(ok)
fm16, fm6, td16, td6 = run(16, 'fm'), run(6, 'fm'), run(16, 'tdma'), run(6, 'tdma')
for name, v in (('FM 16 ms', fm16), ('FM 6 ms', fm6), ('TDMA 16 ms', td16), ('TDMA 6 ms', td6)):
    print('%-10s alert within 3 s: %5.1f %%, mean latency %5.0f ms' % (name, v[0] * 100, v[1]))
print('PASS' if fm6[1] < 0.6 * fm16[1] and td6[0] > 0.99 and td6[1] < 0.5 * td16[1] and td16[0] < 0.97 else 'FAIL', 'the 6 ms window is faster for FM and confirms TDMA far better')
EOF
python3 -I - <<'EOF'
from statistics import NormalDist
N = NormalDist()
ge2 = lambda n, p: 1 - (1 - p) ** n - n * p * (1 - p) ** (n - 1)
def bis(f, lo, hi):
    for _ in range(80):
        mid = (lo + hi) / 2
        lo, hi = (lo, mid) if f(mid) > 0 else (mid, hi)
    return (lo + hi) / 2
def thr(n, w):                                   # threshold (in sigma) for 1 false alarm per hour, 3-window chain
    visits = 3.6e6 / (w + 3); pw = (1.0 / visits) ** (1 / 3)
    return N.inv_cdf(1 - bis(lambda q: ge2(n, q) - pw, 1e-9, 0.5))
def p50(n, t): return bis(lambda L: ge2(n, N.cdf(L - t)) ** 3 - 0.5, -5, 15)
t16, t6 = thr(16, 16), thr(6, 6)
same = (p50(6, t16) - p50(16, t16)); equal = (p50(6, t6) - p50(16, t16))
fa = (3.6e6 / 9) * ge2(6, N.cdf(-t16)) ** 3
print('sigma-normalized loss: same threshold %.2f sigma, equal false alarms %.2f sigma, false alarms/h at the old threshold %.3f' % (same, equal, fa))
print('PASS' if 0.4 < same < 0.9 and 0.15 < equal < 0.6 and fa < 0.02 else 'FAIL', 'about 1 dB (sigma 1.5 dB) worse at the same threshold, about 0.5 dB at equal false alarms')
EOF
```

---

### Q45. Back = full recalibration (2.3: SHORT; it was long until 2.2), three-band calibration and the sonar: a progress you can follow without looking

**Problem**
Three requests of the 0.9.0 audit meet in one place. (1) A long press of Back must start a full recalibration, and a short press must still leave the app; on the Flipper an unconsumed Back (short or long) is read by the ViewDispatcher as navigation and ends the app, so the table of keys has to
say exactly which presses are consumed. (2) The calibration must cover all three bands (TETRA downlink, TETRA uplink, PMR446), not only the downlink and a sample of the others, and the noise floors must change together or not at all. (3) While it runs, the owner (the device is often in a pocket) wants a rhythm he can hear and feel that tells him how
far the run is: a sonar whose pulses come faster as the run advances.

**Symptoms & Logs**
* 2.3 swap: Back SHORT during a calibration must not start a second one: it is swallowed (`consumed` true, no action). Back LONG during a calibration still leaves (the worker finishes cleanly, Q14). Until 2.2 the two were the other way round.
* The log of a full run: `Noise floor DL -105 / UL -103 / PMR -101 dBm` (example values) once, after the last measurement; a run cut short by Back leaves the three floors as they were, so a half-measured band can never be mixed with an old one.
* The screen shows `CALIBRATING`, the progress bar and the frequency under measurement; the bar never moves backwards and reads 100 only after the last measurement. The pulse interval falls from 900 ms at 0 % to 160 ms at 100 %: 900, 715, 530, 345, 160 ms at 0, 25, 50, 75, 100 %.
* With MUTE the pulses keep only the vibration, with STEALTH nothing (the simulation scenarios `sonar_startup`, `sonar_policy`).

**Root Cause**
1. *The key table is data.* `vp_radar_key(key, press, busy)` in `core/vp_keys.c` returns an action and a `consumed` flag; `ui/vp_view_radar.c` applies it. Back short is `RadarActionCalibrateFull`, consumed; Back long is `RadarActionNone`, **not** consumed, which is how the dispatcher leaves (2.3: swapped). While `busy` (a calibration queued or running)
   only mute (OK short) and stealth (RIGHT long) keep their meaning; Back short is swallowed and Back long still leaves. The loop at the end of the probe asserts that no key / press / busy combination ever returns a calibration while busy. The old LEFT long "delete the list" is now the settings row "Clear uplink list" (Q16): a destructive action does not belong on a gesture that can be made by accident.
2. *One plan, one percent.* `vp_calibration_plan()` gives each phase a weight in units (one unit = one channel measurement): quick = 50 downlink (every 4th) + 20 uplink (every 10th) + 16 PMR = 86; full = 200 downlink + 20 discovery (`CAL_DISCOVERY_UNITS`) + 200 uplink + 16 PMR = 436.
   `vp_calibration_progress(plan, phase, done, of)` is the percent inside the plan: `done` is clamped to `of`, an empty phase counts as complete, the result is capped so that 100 is reached only when the last measurement of the last phase is done. The worker keeps the maximum of what it has published, so the bar is monotonic by construction.
3. *The three floors change together.* `vp_calibration_run()` measures the bands into a local `floors` array and copies it to `noise_floor_dbm` only when the run completed (`vp_state_keep_measuring()` stayed true throughout); a discovery that already added uplinks still saves the list. The uplink and PMR passes only estimate a floor: a peak in them is never counted as traffic. The discovery pass of a full run measures again every downlink channel above the threshold of the fresh floor and adds the confirmed ones to the saved list (never clears it).
   Every calibration window is also an observation of the report, as a scan window without a threshold (Q43).
4. *The sonar must not slow the sampling.* `calibration_sonar_poll()` runs between two measurements: the first pulse at the start, then one whenever `vp_sonar_interval_ms(percent)` has elapsed (wrap-safe `vp_ticks_elapsed()`). The pulse is a notification message queued with `notification_message()` (`SONAR_PULSE_MS` = 50 ms: vibration plus the note A6, or the vibration alone when muted), never a sleep inside the worker and never `notification_message_block()` (a source contract forbids the blocking variant, Q15).
   The interval is linear in integer arithmetic (no float), never increases, is never zero, and is longer than the pulse (`SONAR_PULSE_MS` < `SONAR_END_INTERVAL_MS`).
5. *Time.* A full run is about 17-20 s by estimate: 200 downlink windows of 16 ms plus the hop overhead, 200 uplink windows of 60 ms (the part that dominates), the discovery re-measurements and 16 PMR windows. It was not measured on a device.

**Code Solution**
```c
// core/vp_keys.c: the Back key (the whole point of "consumed")
if(key == VpKeyBack) {
    if(press == VpPressShort) {
        if(!busy) result.action = RadarActionCalibrateFull;   /* 2.3: consumed: an unconsumed Back would end the app too */
    } else if(press == VpPressLong || press == VpPressPress || press == VpPressRelease) {
        result.consumed = false;                          /* the dispatcher navigates back: the app ends (Long), or sees the raw event */
    }
    return result;
}

// core/vp_feedback.c
uint32_t vp_sonar_interval_ms(uint8_t progress) {
    if(progress > 100U) progress = 100U;
    const uint32_t range = SONAR_START_INTERVAL_MS - SONAR_END_INTERVAL_MS;
    return SONAR_START_INTERVAL_MS - ((range * progress) / 100U);
}

// workers/vp_calibration.c: the floors are replaced together, only when the whole run was completed
if(completed) memcpy(app->noise_floor_dbm, floors, sizeof(floors));
```

**Verification & Debugging Loop**
The program compiles every shipped `core/*.c` with the sanitizers: the weights of the quick and the full plan, a walk through all 440 steps of a full run (monotonic, 100 only at the very end), the clamping rules, the sonar interval at the ends and in between, and the key table for every combination of key, press and busy flag.
The whole behavior (keys through the real view, the calibration thread, the sonar pulses against the progress) is in the simulation scenarios `back_keys`, `full_calibration`, `quit_in_calibration`, `sonar_startup`, `sonar_policy`.
```bash
# [manual] record of the version it was written for: vp_calibration_plan() takes the Custom band's samples since 1.2; the plan and the progress are held by the logic tests
set -o pipefail
d=$(mktemp -d /tmp/vp-q45-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include <string.h>
#include "core/vp_feedback.h"
#include "core/vp_keys.h"
static int bad = 0, n = 0;
#define CHECK(c) do { n++; if(!(c)) { bad++; printf("FAIL: %s\n", #c); } } while(0)
int main(void) {
    /* 1. the plan: how much each phase weighs in the progress bar */
    CalibrationPlan quick, full;
    vp_calibration_plan(&quick, false); vp_calibration_plan(&full, true);
    printf("quick: DL %u + discovery %u + UL %u + PMR %u = %u units\n", (unsigned)quick.units[CalPhaseDownlink], (unsigned)quick.units[CalPhaseDiscovery], (unsigned)quick.units[CalPhaseUplink], (unsigned)quick.units[CalPhasePmr], (unsigned)quick.total);
    printf("full : DL %u + discovery %u + UL %u + PMR %u = %u units\n", (unsigned)full.units[CalPhaseDownlink], (unsigned)full.units[CalPhaseDiscovery], (unsigned)full.units[CalPhaseUplink], (unsigned)full.units[CalPhasePmr], (unsigned)full.total);
    CHECK(quick.units[CalPhaseDownlink] == 50U && quick.units[CalPhaseDiscovery] == 0U && quick.units[CalPhaseUplink] == 20U && quick.units[CalPhasePmr] == 16U && quick.total == 86U);
    CHECK(full.units[CalPhaseDownlink] == 200U && full.units[CalPhaseDiscovery] == CAL_DISCOVERY_UNITS && full.units[CalPhaseUplink] == 200U && full.units[CalPhasePmr] == 16U && full.total == 436U);
    /* 2. the percent: walk a whole full run measurement by measurement; it never moves backwards and reads 100 only after the last one */
    const CalPhase order[] = {CalPhaseDownlink, CalPhaseDiscovery, CalPhaseUplink, CalPhasePmr};
    uint8_t previous = 0; int reached_100_early = 0; unsigned steps = 0;
    for(size_t p = 0; p < 4; p++) {
        const uint32_t of = full.units[order[p]];
        for(uint32_t done = 0; done <= of; done++) {
            const uint8_t pct = vp_calibration_progress(&full, order[p], done, of);
            CHECK(pct >= previous && pct <= 100U);
            if(pct == 100U && !(p == 3 && done == of)) reached_100_early++;
            previous = pct; steps++;
        }
    }
    printf("%u steps, last percent %u, 100 reached early: %d times\n", steps, previous, reached_100_early);
    CHECK(previous == 100U && reached_100_early == 0);
    CHECK(vp_calibration_progress(&full, CalPhaseUplink, 9999U, 200U) == vp_calibration_progress(&full, CalPhaseUplink, 200U, 200U));   /* done is clamped */
    CHECK(vp_calibration_progress(&full, CalPhaseDiscovery, 0U, 0U) == vp_calibration_progress(&full, CalPhaseUplink, 0U, 200U));     /* an empty phase counts as complete */
    /* 3. the sonar: 900 ms at 0 %, 160 ms at 100 %, linear, never increasing, never zero, no float */
    printf("sonar interval: 0%% %u ms, 25%% %u ms, 50%% %u ms, 75%% %u ms, 100%% %u ms\n", (unsigned)vp_sonar_interval_ms(0), (unsigned)vp_sonar_interval_ms(25), (unsigned)vp_sonar_interval_ms(50), (unsigned)vp_sonar_interval_ms(75), (unsigned)vp_sonar_interval_ms(100));
    CHECK(vp_sonar_interval_ms(0) == SONAR_START_INTERVAL_MS && vp_sonar_interval_ms(100) == SONAR_END_INTERVAL_MS && vp_sonar_interval_ms(200) == SONAR_END_INTERVAL_MS);
    for(unsigned pct = 1; pct <= 100; pct++) CHECK(vp_sonar_interval_ms((uint8_t)pct) <= vp_sonar_interval_ms((uint8_t)(pct - 1U)) && vp_sonar_interval_ms((uint8_t)pct) > 0U);
    CHECK(SONAR_PULSE_MS < SONAR_END_INTERVAL_MS);                                         /* the pulse is shorter than the shortest gap */
    /* 4. the keys (2.3): Back short = full recalibration, consumed; Back long = leave, NOT consumed (the dispatcher ends the app) */
    RadarKeyResult r = vp_radar_key(VpKeyBack, VpPressShort, false);
    CHECK(r.action == RadarActionCalibrateFull && r.consumed);
    r = vp_radar_key(VpKeyBack, VpPressLong, false);  CHECK(r.action == RadarActionNone && !r.consumed);
    r = vp_radar_key(VpKeyBack, VpPressShort, true);  CHECK(r.action == RadarActionNone && r.consumed);      /* busy: swallowed, no second request, no exit */
    r = vp_radar_key(VpKeyBack, VpPressLong, true);   CHECK(r.action == RadarActionNone && !r.consumed);     /* busy: Back long still leaves */
    r = vp_radar_key(VpKeyUp, VpPressLong, false);    CHECK(r.action == RadarActionCalibrateFull && r.consumed);
    r = vp_radar_key(VpKeyOk, VpPressShort, false);   CHECK(r.action == RadarActionMuteToggle && r.consumed);
    r = vp_radar_key(VpKeyOk, VpPressLong, false);    CHECK(r.action == RadarActionOpenSettings && r.consumed);
    r = vp_radar_key(VpKeyRight, VpPressLong, false); CHECK(r.action == RadarActionStealthToggle && r.consumed);
    r = vp_radar_key(VpKeyOk, VpPressShort, true);    CHECK(r.action == RadarActionMuteToggle);               /* busy: mute and stealth keep their meaning */
    r = vp_radar_key(VpKeyRight, VpPressLong, true);  CHECK(r.action == RadarActionStealthToggle);
    r = vp_radar_key(VpKeyOk, VpPressLong, true);     CHECK(r.action == RadarActionNone);
    r = vp_radar_key(VpKeyUp, VpPressShort, true);    CHECK(r.action == RadarActionNone);
    r = vp_radar_key(VpKeyDown, VpPressLong, false);  CHECK(r.action == RadarActionNone);
    r = vp_radar_key(VpKeyLeft, VpPressLong, false);  CHECK(r.action == RadarActionNone);
    /* no combination of key, press and busy flag ever returns a calibration while busy */
    for(int k = 0; k < VpKeyCount; k++) for(int p = 0; p < VpPressCount; p++) CHECK(vp_radar_key((VpKey)k, (VpPress)p, true).action != RadarActionCalibrateFull);
    if(bad) { printf("FAIL %d of %d checks\n", bad, n); return 1; }
    printf("PASS %d checks: plan, monotonic progress, sonar rhythm, key table (busy and idle)\n", n);
    return 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/*.c -o "$d/p" && "$d/p"
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
grep -q "void vp_calibration_plan(CalibrationPlan\* plan, bool full);" law_enforcement_sniffer/core/vp_feedback.h && echo "PASS the plan is quick or full (2.1: no Custom band samples)" || echo "FAIL the plan signature"
python3 -I tests/run_logic_tests.py | tail -n 1 | grep -q " 0 failures$" && echo "PASS the logic tests (core/, host build with the sanitizers)" || echo "FAIL the logic tests"
```
If Back short exits the app (2.3), the table returned `consumed = false` for it (read the first lines of `vp_radar_key()`); if the bar jumps back, a phase was published with a `done` that is smaller than the previous one (`calibration_progress()` keeps the maximum, so look at the plan weights); if the pulses delay the sampling, a sleep or a blocking notification crept into `workers/vp_calibration.c`.

---

### Q46. The siren rebuilt: a sound that is a pure function of time, owned by one thread

**Problem**
The 0.8.x siren was a `NotificationSequence` of three fixed chirps (E6 -> A6 -> C7, Q37). The notification service plays notes of fixed pitch, scales them by the Flipper's own speaker setting (`notification_app.c`: `volume * speaker_volume_setting`), cannot glide and cannot be faded. The 0.9.0 request is a real siren
(a rising whoop), with a volume that belongs to the app (Off / Low / Mid / High), a preview of it in the settings, and unchanged rules: only an extremely strong TETRA uplink triggers it, never PMR, never when muted or in stealth, and 30 s of silence **after the sound has ended**.

**Symptoms & Logs**
* The alert still starts the LED and the vibration with a `NotificationSequence` (red / blue / red, one color per whoop, 400 ms each); only the sound comes from the buzzer thread. If another app owns the speaker the log shows
  `Speaker is busy: the siren stays silent (LED and vibration alert as usual)` after the `SPEAKER_ACQUIRE_TIMEOUT_MS` (100 ms) wait.
* The numbers of the probe below: the glide reads 1600 Hz at 0 ms, 2263 Hz at 150 ms, 3200 Hz at 300 ms; in 1200 ms at 10 ms steps there are 87 frames with sound and 33 silent ones (the pause of every whoop and the first frame of each fade-in); the peak volume per level is 0 / 450 / 700 / 1000 permille.
* The settings row "Siren volume" plays **one** whoop (300 ms, `SIREN_PREVIEW_MS`) when the value changes, and nothing when the level is Off.

**Root Cause**
1. *The sound is data, not a script.* `vp_siren_frame(t_ms, level, &frame)` in `core/vp_siren.c` is a pure function: for any time since the start it gives the pitch, the volume and whether to sound, and returns `false` from `ALERT_SEQUENCE_MS` (1200 ms) on. A whoop is `SIREN_SWEEP_MS` (300 ms) of exponential glide
   inside a `SIREN_YELP_MS` (400 ms) period; `SIREN_YELPS` (3) of them fill the 1200 ms exactly (a `_Static_assert`). The remaining 100 ms of each period is the pause that separates the whoops. Because it has no state, the whole sound is tested on the host without a speaker, and the buzzer thread only samples it.
2. *An octave without floating point.* `glide_table[33]` holds `round(65536 * 2^(i/32))`; the position inside the sweep is interpolated linearly between two entries in Q16 and multiplied by `SIREN_FREQ_LOW_HZ` (1600). The result stays within 1 Hz of the real `1600 * 2^(t/300)` (the probe compares all 301 positions with `pow()`) and never decreases. The pitch is held for `SIREN_STEP_MS` (20 ms) because every change of the pitch restarts the PWM timer (a step of 10 ms would restart it twice as often for no audible gain).
3. *Fades remove the clicks.* The volume ramps over `SIREN_ATTACK_MS` (30 ms) at the start of a whoop and over `SIREN_RELEASE_MS` (50 ms) at its end, in `SIREN_FRAME_MS` (10 ms) frames; `furi_hal_speaker_set_volume()` only moves the pulse width, so it is the call used for the fades, while `furi_hal_speaker_start()` is used only when the pitch changes.
   The first frame of a whoop is silent (volume 0), so no step in the signal.
4. *The app owns its volume.* `SirenLevel` (Off / Low 450 / Mid 700 / High 1000 permille) is applied by the buzzer thread through the speaker HAL, which the Flipper's sound setting does not touch (that setting only scales notes that go through the notification service). In the Momentum revision reviewed `furi_hal_speaker_calculate_compare()` cubes the volume, so the pulse width follows 0.45 cubed / 0.7 cubed / 1 (about 9 % / 34 % / 100 % before the HAL's clipping):
   Low is a lot quieter than the number looks. The three values were reasoned, not listened to, and are the first thing to tune on a device.
5. *One owner of the speaker.* `vp_buzzer_worker()` waits on thread flags (`BuzzerFlagSiren`, `BuzzerFlagPreview`, `BuzzerFlagQuit`), acquires the speaker with a timeout (it never waits for another app), plays the frames and releases it; only exported HAL calls are used (`acquire / start / set_volume / stop / release`, all `+` in `api_symbols.csv`).
   Muting, stealth or quitting the app (`app_running` false) during the sound makes the thread fade out and stop within one release time; `BuzzerFlagQuit` ends the thread, and the app joins it before the state is freed (Q14).
6. *The pause is counted from the sound, not from the decision.* `vp_siren_due(extreme, played_before, now, last_start, cooldown_ticks)` is wrap-safe, and the cooldown is `SIREN_COOLDOWN_MS` = `ALERT_SEQUENCE_MS` + `SIREN_END_SLACK_MS` (100 ms: thread start and fade-out latency) + `ALERT_PAUSE_MS` (30 s) = 31 300 ms from the call, so the siren stays silent for 30 s strictly after its last sound (Q36).

**Code Solution**
```c
// core/vp_siren.c: a whoop at `within` ms after its start (the envelope is the minimum of the two fades)
uint32_t envelope = 1000U;
if(within < SIREN_ATTACK_MS) envelope = (within * 1000U) / SIREN_ATTACK_MS;
const uint32_t remaining = SIREN_SWEEP_MS - within;
if(remaining < SIREN_RELEASE_MS) {
    const uint32_t release = (remaining * 1000U) / SIREN_RELEASE_MS;
    if(release < envelope) envelope = release;
}
out->volume_permille = (envelope * level_permille) / 1000U;
out->freq_hz = vp_siren_glide_hz(within - (within % SIREN_STEP_MS));

// workers/vp_buzzer.c: the loop that samples it
if(!furi_hal_speaker_acquire(SPEAKER_ACQUIRE_TIMEOUT_MS)) { FURI_LOG_W(TAG, "Speaker is busy: ..."); return; }
...
if(!playing || (frame.freq_hz != playing_hz)) furi_hal_speaker_start((float)frame.freq_hz, volume);
else furi_hal_speaker_set_volume(volume);
```

**2.0 update.** the buzzer thread is gone (request B): the same pure function of time (`vp_siren_tone_frame`) is rendered by a timer of the firmware's timer service, see Q84. This entry is the record of 0.9.0 – 2.0 beta.

**Verification & Debugging Loop**
The program compiles the shipped `core/*.c` (three `_Static_assert`s of its own repeat the timing relations): the glide against `pow()` for every millisecond of the sweep, monotonic; 120 frames of the alert (87 with sound), the first frame of a whoop silent, the pause between two whoops silent, the end of the sequence, three identical whoops,
the peak volume of every level, the level names and the clamp of a bad index, and the one-whoop preview. The thread, the speaker ownership, the mute / stealth / quit cases and the 31 300 ms cooldown are in the simulation scenarios `siren_extreme`, `siren_threshold`, `siren_mute_stealth`, `siren_mute_mid`, `siren_quit_mid`, `siren_busy`, `siren_volume`
(a fake speaker records every `start / set_volume / stop` with its time).
```bash
# [manual] the buzzer thread was replaced by the sound timer in 2.0 (Q84); the block ran up to the 2.0 beta
set -o pipefail
d=$(mktemp -d /tmp/vp-q46-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core/vp_lang.h"
#include "core/vp_siren.h"
static int bad = 0, n = 0;
#define CHECK(c) do { n++; if(!(c)) { bad++; printf("FAIL: %s\n", #c); } } while(0)
_Static_assert(SIREN_YELPS * SIREN_YELP_MS == ALERT_SEQUENCE_MS, "three whoops of 400 ms are the 1200 ms of the sequence");
_Static_assert(SIREN_SWEEP_MS < SIREN_YELP_MS, "every whoop ends before the next one starts");
_Static_assert(SIREN_ATTACK_MS + SIREN_RELEASE_MS <= SIREN_SWEEP_MS, "the fades fit into the sweep");
int main(void) {
    /* 1. the glide: an exponential sweep 1600 -> 3200 Hz from an integer table, within 1 Hz of the real 2^x */
    int worst = 0;
    for(uint32_t pos = 0; pos <= SIREN_SWEEP_MS; pos++) {
        const double ideal = SIREN_FREQ_LOW_HZ * pow(2.0, (double)pos / SIREN_SWEEP_MS);
        const int diff = abs((int)vp_siren_glide_hz(pos) - (int)lround(ideal));
        if(diff > worst) worst = diff;
        if(pos > 0) CHECK(vp_siren_glide_hz(pos) >= vp_siren_glide_hz(pos - 1U));
    }
    printf("glide: %u Hz at 0 ms, %u Hz at 150 ms, %u Hz at 300 ms; worst error against 2^x: %d Hz\n", (unsigned)vp_siren_glide_hz(0), (unsigned)vp_siren_glide_hz(150), (unsigned)vp_siren_glide_hz(300), worst);
    CHECK(vp_siren_glide_hz(0) == SIREN_FREQ_LOW_HZ && vp_siren_glide_hz(SIREN_SWEEP_MS) == SIREN_FREQ_HIGH_HZ && vp_siren_glide_hz(100000U) == SIREN_FREQ_HIGH_HZ && worst <= 1);
    /* 2. the alert: three whoops of 300 ms in a 400 ms period, fade in 30 ms, fade out 50 ms, silent after 1200 ms */
    SirenFrame f; unsigned sound_frames = 0, silent_frames = 0; uint32_t peak = 0, previous_hz = 0;
    for(uint32_t t = 0; t < ALERT_SEQUENCE_MS; t += SIREN_FRAME_MS) {
        CHECK(vp_siren_frame(t, SirenMid, &f));
        if(f.sound) {
            sound_frames++; if(f.volume_permille > peak) peak = f.volume_permille;
            CHECK(f.freq_hz >= SIREN_FREQ_LOW_HZ && f.freq_hz <= SIREN_FREQ_HIGH_HZ && f.volume_permille >= 1U && f.volume_permille <= 1000U);
            if((t % SIREN_YELP_MS) != 0U && previous_hz != 0U && (t % SIREN_YELP_MS) < SIREN_SWEEP_MS) CHECK(f.freq_hz >= previous_hz);
            previous_hz = f.freq_hz;
        } else { silent_frames++; previous_hz = 0; CHECK(f.freq_hz == 0U && f.volume_permille == 0U); }
    }
    printf("1200 ms at 10 ms: %u sound frames, %u silent frames, peak volume %u permille (Mid = %u)\n", sound_frames, silent_frames, (unsigned)peak, SIREN_VOLUME_MID_PERMILLE);
    CHECK(sound_frames + silent_frames == 120U && peak == SIREN_VOLUME_MID_PERMILLE);
    CHECK(vp_siren_frame(0, SirenMid, &f) && !f.sound);                                  /* the first millisecond is the start of the fade-in: no click */
    CHECK(vp_siren_frame(10, SirenMid, &f) && f.sound && f.freq_hz == SIREN_FREQ_LOW_HZ && f.volume_permille < SIREN_VOLUME_MID_PERMILLE);
    CHECK(vp_siren_frame(350, SirenMid, &f) && !f.sound);                                /* the gap between two whoops */
    CHECK(!vp_siren_frame(ALERT_SEQUENCE_MS, SirenMid, &f) && !f.sound);                 /* past the end: false and silent */
    CHECK(!vp_siren_frame(0xFFFFFFFFU, SirenHigh, &f) && !f.sound);
    for(uint32_t t = 0; t < SIREN_YELP_MS; t += SIREN_FRAME_MS) {                        /* every whoop is the same */
        SirenFrame a, b, c; vp_siren_frame(t, SirenMid, &a); vp_siren_frame(t + SIREN_YELP_MS, SirenMid, &b); vp_siren_frame(t + 2U * SIREN_YELP_MS, SirenMid, &c);
        CHECK(a.sound == b.sound && b.sound == c.sound && a.freq_hz == b.freq_hz && b.freq_hz == c.freq_hz && a.volume_permille == c.volume_permille);
    }
    /* 3. the volume levels: Off is silence (the LED and the vibration still alert), Low < Mid < High, peaks as configured */
    const SirenLevel levels[] = {SirenOff, SirenLow, SirenMid, SirenHigh};
    uint32_t peaks[4];
    for(int i = 0; i < 4; i++) {
        peaks[i] = 0;
        for(uint32_t t = 0; t < ALERT_SEQUENCE_MS; t += 5U) { vp_siren_frame(t, levels[i], &f); if(f.sound && f.volume_permille > peaks[i]) peaks[i] = f.volume_permille; }
    }
    printf("peak volume per level: Off %u, Low %u, Mid %u, High %u permille\n", (unsigned)peaks[0], (unsigned)peaks[1], (unsigned)peaks[2], (unsigned)peaks[3]);
    CHECK(peaks[0] == 0U && peaks[1] == SIREN_VOLUME_LOW_PERMILLE && peaks[2] == SIREN_VOLUME_MID_PERMILLE && peaks[3] == SIREN_VOLUME_HIGH_PERMILLE);
    /* the names of the levels are texts of the language tables since 1.1 (Q70) */
    CHECK(!strcmp(vp_lang_siren_level(VpLanguageEn, SirenOff), "Off") && !strcmp(vp_lang_siren_level(VpLanguageRo, SirenOff), "Oprit") && !strcmp(vp_lang_siren_level(VpLanguageEn, (SirenLevel)9), "?") && vp_siren_level_from_index(99) == SirenHigh && vp_siren_level_permille((SirenLevel)9) == 0U);
    /* 4. the preview of the settings row is one whoop of 300 ms */
    CHECK(vp_siren_preview_frame(0, SirenMid, &f) && vp_siren_preview_frame(150, SirenMid, &f) && f.sound && !vp_siren_preview_frame(SIREN_PREVIEW_MS, SirenMid, &f) && !f.sound);
    if(bad) { printf("FAIL %d of %d checks\n", bad, n); return 1; }
    printf("PASS %d checks: glide, envelope, three whoops, levels, preview\n", n);
    return 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/*.c -lm -o "$d/p" && "$d/p"
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
python3 -I tests/check_source_contracts.py | tail -n 1 | grep -q "^PASS: all source-contract checks" && echo "PASS the source contracts" || echo "FAIL the source contracts"
# 2.1: the organ siren is retired (Off / Low / Mid / High of the whoop siren only); the sound timer plays the whoops
out=$(SIM_SCENARIO=siren_extreme,siren_volume MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL the siren played by the sound timer (scenarios siren_extreme, siren_volume)"; exit 1; }
printf '%s\n' "$out" | grep -E "scenarios, " && echo "PASS the siren played by the sound timer (scenarios siren_extreme, siren_volume)"
```
**1.1 update.** A second tone, the organ theme, is rendered by the same thread from the same kind of pure function (Q73); `vp_siren_tone_frame()` hands out the frames of the chosen tone and, for the classic one, exactly the frames of `vp_siren_frame()` / `vp_siren_preview_frame()` (a logic test compares every millisecond). The names of the levels ("Oprit" / "Off", "Mic" / "Low", "Mediu" / "Medium", "Mare" / "High") are texts of `core/vp_lang.c`; `vp_siren_level_name()` is gone.

If the siren is too quiet or too sharp on the device, change `SIREN_VOLUME_*_PERMILLE` (remember the cube) or `SIREN_FREQ_LOW_HZ` (keep `SIREN_FREQ_HIGH_HZ` at exactly twice that value, the glide table is for one octave), rebuild, and rerun this block: the `_Static_assert`s name the relations that must still hold.

---

### Q47. The 2 KB stack of the GUI thread: a frame the host simulation cannot see

**Problem**
Every draw callback of every view runs on the GUI service thread of the firmware, and that thread has **2 KB** of stack in total (`applications/services/gui/application.fam`: `stack_size=2 * 1024`), shared with the canvas and u8g2 calls underneath it. The 0.9.0 About screen first wrapped its text into a local layout
(lines, the folded block, the wrap table) inside the draw callback. On the ARM object that frame was 1856 B: almost the whole thread stack, before the first firmware function is called.

**Symptoms & Logs**
* On the host nothing can be seen: the simulation threads have megabytes of stack, so neither ASan, UBSan nor any scenario can show this class of defect. That is the point of this entry: **an overflow of a small thread is invisible to every host test**.
* On a device the expected result is memory corruption or a fault when the About screen opens; the reviewed Momentum build has `configCHECK_FOR_STACK_OVERFLOW 0` (`targets/f7/inc/FreeRTOSConfig.h`), so the kernel would not even name the culprit. This was **not observed** on a device: the defect was found by measurement before the first flash.
* The tool that found it, on the ARM objects: `FAIL: frame of vp_view_about.c:about_draw_callback is 1856 B (limit 400)`. Today the same function reads `ok vp_view_about.c:about_draw_callback chain 252 B (limit 768, GUI thread (2048 B))`.

**Root Cause**
1. *A stack is a fixed budget, per thread.* The app's own threads are `main` (4096 B, the dispatcher callbacks run here), `VineRadio` (4096 B), `VineMotion` (2048 B) and `VineBuzzer` (2048 B); the draw callbacks do not run on any of them but on the GUI thread of the firmware (2048 B), over which the app has no control.
2. *The measurement has to come from the target compiler.* `tests/check_stack_frames.py` compiles every `.c` file with fbt's own flags (taken from `./fbt fap_law_enforcement_sniffer VERBOSE=1`: `-std=gnu2x -mcpu=cortex-m4 -mthumb -Os ...`) plus `-fstack-usage -fcallgraph-info=su`, joins the call graphs and computes, for every thread entry point, the deepest chain of **app** functions (the sum of the frames).
   Calls through function pointers and into the firmware are not in the chain, which is why the limits are far below the thread sizes: the rest is left to the firmware.
3. *The limits.* GUI draw callbacks <= 768 B (of 2048), dispatcher callbacks <= 768 B (of 4096), the radio worker <= 2048 B (of 4096), the motion worker <= 1024 B (of 2048), the buzzer worker <= 768 B (of 2048), and no single frame over 400 B. Measured on the 0.9.0 sources: About draw 252 B, radar draw 348 B, splash 32 B, settings sync 192 B, radio worker 948 B (the deepest chain
   goes through the report export), motion worker 232 B, buzzer worker 120 B; the largest frame is `vp_calibration_run` with 336 B. (The numbers of the final build are in TECHNICAL_GAPS 3.9.)
4. *The fix is where the data lives.* The About view keeps an `AboutLayout` (about 4 KB: 48 lines of 64 characters, the folded block, a slice buffer and the wrap table) on the **heap**, allocated with the view and freed in `vp_about_free()`; the draw callback reads it through the view model and only the GUI thread touches it, so no lock is needed. The text is
   rebuilt at every draw because the canvas is the only thing that knows the width of a string; nothing is cached that could go stale.
5. *A checker is only evidence if it was seen failing.* The negative control `about-layout-on-stack` of `tests/run_mutation_controls.py` puts the layout back on the stack of the draw callback; the checker must fail. Run on the current layout it reports a frame of 4128 B, because the structure has grown since the first draft.

**Code Solution**
```c
// ui/vp_view_about.c
typedef struct { VineApp* app; AboutLayout* layout; } AboutModel;     // the model carries a pointer, not the 4 KB

static void about_draw_callback(Canvas* canvas, void* model) {
    AboutModel* view_model = model;
    AboutLayout* layout = view_model->layout;                          // heap, owned by the view
    about_layout_build(canvas, layout);
    ...
}
void vp_about_free(View* view) { /* free the layout, then the view */ }
```

**Verification & Debugging Loop**
The first block needs the reviewed Momentum checkout (`MOM`) that has been built once with the app (for the generated icon headers) and the ARM compiler on `PATH`; it measures the real objects. The second block copies the sources to a temporary directory, puts the layout back on the stack there and requires the checker to fail with the frame of the About callback.
```bash
set -o pipefail
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_stack_frames.py | tail -n 9
```
```bash
# [manual] record of the version it was written for: the About accordion replaced ui/vp_view_about.c in 1.2; the frames of the GUI thread are held by tests/check_stack_frames.py (block 1 above)
set -o pipefail
d=$(mktemp -d /tmp/vp-q47-XXXXXX); trap 'rm -rf "$d"' EXIT
cp -r law_enforcement_sniffer tests "$d"/
python3 -I - "$d" <<'EOF'
import sys
from pathlib import Path
p = Path(sys.argv[1]) / 'law_enforcement_sniffer/ui/vp_view_about.c'
s = p.read_text()
old = "    AboutLayout* layout = view_model->layout;\n    const VpLanguage language = vp_state_language(app);\n    about_layout_build(canvas, layout, language);"
new = "    AboutLayout local;\n    AboutLayout* layout = &local;\n    const VpLanguage language = vp_state_language(app);\n    about_layout_build(canvas, layout, language);"
assert s.count(old) == 1
p.write_text(s.replace(old, new))
EOF
out=$(cd "$d" && MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_stack_frames.py 2>&1); rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q '^FAIL: frame of vp_view_about.c:about_draw_callback'; then
    echo "PASS negative control: the layout on the stack of the GUI thread is refused ($(printf '%s\n' "$out" | grep -o 'is [0-9]* B' | head -n 1))"
else
    echo "FAIL negative control: the stack checker did not refuse the layout on the stack"
fi
```
When a new view or worker grows a frame, the first block names the function and its chain: move the buffer to the heap (allocated once with the view) or shrink it, and never raise a limit to make the check pass: raise the thread's stack only where the app owns the thread.

---

### Q48. Two radios behind one HAL: detect the AIO / E07 module, prove the reset, never let a lost chip look like a measurement

**Problem**
The Flipper Zero AIO board (V1.4) carries an Ebyte E07 CC1101 module with its own antenna, wired to the GPIO header. The app must use that module when it is present and the Flipper's internal CC1101 otherwise, without a setting, without removing any existing logic, and with the same measurement loop. The firmware's `furi_hal_subghz_*` calls are bound to the internal chip (they use the internal SPI handle),
so the external chip needs its own driver for exactly the calls the measurement loop makes. The hard parts: (1) the chip-select pin of the module is not known for certain (the photos of the board do not show it; the request says PC3 for CS and PB2 for GDO0, which is the "SpiExtra" wiring of Momentum, while the standard external bus uses PA4); (2) a missing module reads zeros or ones, not an error;
(3) a module that another program left configured must be proven reset; (4) a module that disappears mid-run reads raw 0, which decodes as -74 dBm, a believable level that would raise alerts.

**Symptoms & Logs**
```
External CC1101 answered on CS=PA4 (pin 4): VERSION 14            # or CS=PC3 (pin 7)
External CC1101: GDO0 on PB2 seen (EXTI ok)                      # or: NOT seen (RSSI works without it)
Radio: external CC1101                                            # or: Radio: internal CC1101 (no external module answered)
...
External CC1101: SRES not accepted
External CC1101: no valid VERSION after the reset (read 00)
External CC1101: the reset did not take effect (IOCFG0 reads 12, expected 3F)
External CC1101: register 10 reads 67, written F7
External CC1101: RSSI read failed (no further access errors are logged)     # one line, however long the module stays away
External CC1101 released, 4127 failed accesses                              # at the exit
```
The settings list shows the read-only row `Antena: Interna / Externa` (ASCII: the screen font has no "ă"), and the header of every Markdown report carries the antenna (`Internă` or `Externă`). The state structure of this app is `VineApp` (the request called it `VpState`): it carries `VpRadioSource active_radio` and `uint8_t ext_chip_version`, both written once under `state_lock` after the detection.

**Root Cause**
1. *Numbers in core, bytes in platform.* `core/vp_cc1101.c` (pure) knows every address, header, status decoding, the preset and the frequency word (Q49); `platform/vp_radio_hal.c` only moves bytes. The HAL exposes `vp_radio_hal_init / deinit / is_frequency_valid / idle / set_frequency / flush_rx / rx / get_rssi`; each call branches on `active_radio` (one decision at the start; up to 1.0 **no switching while the app ran**, since 1.1 one failover to the internal chip when the module is lost for good, Q66).
   The internal path is exactly what it was: `furi_hal_subghz_*` with the same 46-byte preset. Everything that is not a radio call (scheduler, detector, report) is unchanged.
2. *A probe that cannot hurt.* `wiring_at(0)` = CS on PA4 (`furi_hal_spi_bus_handle_external`); `wiring_at(1)` = CS on PC3 (`..._external_extra`) with PA4 held high so another SPI device on the bus is not selected. The first probe is a **read of the VERSION status register** only (with the burst bit, Q49): `0x14` or `0x04` is a CC1101, `0x00` / `0xFF` (an empty or stuck bus) and everything else is not, and nothing is written to a bus that did not answer.
   PA4 is probed first because on some E07 modules PC3 also switches the amplifier: PC3 is never driven unless it is the chip select of a module that already answered (control `hal-pc3-driven`). Every access waits at most `READY_TIMEOUT_US` (5 ms) for the chip to pull SO low (crystal running); a bus transfer that never completes is bounded by the HAL's own 250 ms timeout. Since 1.1 these SPI primitives live in `platform/vp_cc1101_spi.c`, and the 5 V of pin 1 is switched on before the probe (Q65).
3. *The reset is proven, not assumed.* After SRES the VERSION must still read valid **and** IOCFG0 must read `0x3F` (the reset value; after a program has configured the chip it is almost never that). A module that ignores SRES while it holds a foreign configuration is refused (scenarios `ext_foreign_config`, `ext_sres_ignored`). Then the 18 register pairs of the preset are written and **read back**, PATABLE is written in burst, and IOCFG2 goes high-Z (up to 1.0) or, since 1.1, to a constant 1: GDO2 high, the receive level of the firmware's driver (Q65).
4. *GDO0 is checked, not required.* IOCFG0 is set to "constant 0", PB2 is bound to its EXTI line (rising), IOCFG0 is switched to "constant 1" through the inversion bit, and the edge must arrive within 2 ms; then IOCFG0 returns to high-Z, the callback is removed and PB2 goes back to analog (no callback stays bound; control `hal-exti-left-bound`).
   The result is logged and does not decide anything: RSSI is read over SPI, so a module whose GDO0 is not wired to PB2 still measures (`ext_no_gdo0`). The chip ends in IDLE.
5. *Lost chip = no measurement, not -74 dBm.* `vp_radio_hal_get_rssi()` returns the value only when the last `rx()` succeeded **and** the status byte of the RSSI read itself says RX; a chip that went away answers zeros, whose status says IDLE. Otherwise it returns `RSSI_NONE_DBM` (-127, "not measured"), which the radio layer, the detector, the calibration and the report treat as no data (Q43), and `ext_failed()` logs one line.
   The next successful `rx()` makes the module the radio again: the app resumes by itself when the module comes back within 5 s; since 1.1 a module silent for longer is replaced by the internal chip (Q66). A failure at start (any step above) powers the module down, gives the pins back and uses the internal chip.
6. *Threads and shutdown.* Only the radio worker touches `hal` (the EXTI callback only increments a volatile counter during the self-test). At the exit the external chip goes to IDLE and then SPWD (power-down is accepted in IDLE only), the SPI bus is deinitialized (CS back to analog) and PA4 is released if it was held; the internal chip is idled and put to sleep as before.
7. *Honesty about the hardware.* None of this has run on a real AIO board. The only real data points are the datasheet, the firmware sources and the user's statement of PC3 / PB2; both wirings are probed because the photos cannot settle it. A persistent GDO0 binding (not just a self-test) is a candidate for 0.9.1.

**Code Solution**
```c
// platform/vp_radio_hal.c: the order of the probe, and what a lost chip returns
static Wiring wiring_at(size_t index) {
    if(index == 0U) return (Wiring){&furi_hal_spi_bus_handle_external, NULL, "CS=PA4 (pin 4)"};   // PC3 left alone
    return (Wiring){&furi_hal_spi_bus_handle_external_extra, &gpio_ext_pa4, "CS=PC3 (pin 7)"};     // PA4 held high
}

float vp_radio_hal_get_rssi(VineApp* app) {
    if(!is_external(app)) return furi_hal_subghz_get_rssi();
    if(!hal.rx_ready) return RSSI_NONE_DBM;
    uint8_t raw = 0U, status = 0U;
    // A chip that went away answers with zeros: the status byte then says "IDLE", never "RX".
    if(!vp_cc1101_spi_read(hal.spi, vp_cc1101_header_read_status(VP_CC1101_STATUS_RSSI), &raw, &status) ||
       (vp_cc1101_status_state(status) != VpCc1101StateRx)) {
        ext_failed("RSSI read");
        return RSSI_NONE_DBM;
    }
    ext_alive(); // 1.1: an RX status is a proof of life (Q66)
    return vp_cc1101_rssi_dbm(raw);
}
```

**Verification & Debugging Loop**
The host simulation models the module as a chip with the protocol rules of the CC1101 and of the firmware (Q50): a violation aborts the run, so a scenario that passes also proves that the app speaks the protocol. The block runs the module on each wiring, the empty header and a foreign chip on the bus (about 15 s each), and then compares the numbers of the driver with the firmware's own headers.
```bash
set -o pipefail
for s in ext_pa4 ext_pc3 ext_absent ext_wrong_version; do
  out=$(SIM_SCENARIO=$s MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { echo "FAIL $s"; printf '%s\n' "$out" | tail -n 6; exit 1; }
  printf '%s\n' "$out" | grep -E ' 0 failures$' | sed "s/^/$s: /"
done
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_cc1101_constants.py | tail -n 1
```
When the module is not found on the device, read the log in this order: since 1.1 the line `External module: 5 V on the GPIO header ...` (Q65), then the `answered on CS=...` line (no line = nothing answered on either wiring: check power, the SPI wires and the CS pin of your board), then `no valid VERSION` / `reset did not take effect` (a module that answers but is not a clean CC1101 or whose reset line is held), then `register .. reads ..` (a bus that corrupts data: shorten the wires). The remaining ones are the self-test of GDO0 and the one-line error of a lost module.

---

### Q52. The crash breadcrumb: what "the last run died inside X" can and cannot say

**Problem**
A BusFault restarts the Flipper and leaves nothing behind that the app can read: no register, no log of the dead run, no message. Without a record the same fault repeats at every start, and the owner has only a device that restarts. The app needs a way to learn, at the next start, which risky operation was running when the previous run ended, and to keep that operation switched off until the owner decides otherwise.

**Symptoms & Logs**
* After a crash, in the log (CLI `log`) at the next start:
  `The previous run did not finish (in flight: radio probe); crash #1` and, when a feature is switched off, `Safe mode, switched off: radio probe (delete /ext/apps_data/law_enforcement_sniffer/lastrun.txt to re-enable)`. A later clean run says `Safe mode from an earlier crash, switched off: ...`.
* The probes say what they skipped: `RADIO: the external CC1101 probe is skipped (safe mode after a crash)`, `MOTION: the I2C probe is skipped (safe mode after a crash)`, `BUZZER: the siren sound is off (safe mode after a crash)`; the report row says `Failed` with the text `Off after a crash`.
* Section 7 of every report: `Rulări anterioare întrerupte`, `Operațiile în curs la ultima întrerupere`, `Funcții dezactivate (mod sigur)`.
* The file: `/ext/apps_data/law_enforcement_sniffer/lastrun.txt`, one line, for example `VP1 a=00 q=02 l=03 c=1`.

**Root Cause**
1. *A write-ahead record of risk.* `platform/vp_diag.c` rewrites the one-line file whenever the set of "operations in flight" changes: `vp_diag_enter(op)` before the operation, `vp_diag_leave(op)` after it. The operations are the ones that touch hardware or the card: `01` start, `02` probe of the external CC1101, `04` probe of the accelerometer, `08` siren, `10` report export, `20` exit. A clean exit clears `a`.
2. *The decision is pure code.* `core/vp_safemode.c` parses and formats the line (strictly: another version, a missing newline, a bit outside the six, a count above 99, trailing text: all ignored, never guessed) and decides: a non-empty `a` at the start is a crash; it becomes `l`, the quarantinable operations (`02`, `04`, `08`, `10`) join `q`, the counter grows (saturating at 99) and `a` starts empty. A crash in the start or in the exit is recorded and switches nothing off: there is nothing to switch off.
3. *Switched off means.* The internal CC1101 is used and the GPIO header is not touched (`02`); no motion thread work, hence no shake gesture (`04`); no siren sound, the LEDs and the vibration still alert (`08`); no report is written (`10`).
4. *The file is a leaf.* One private mutex serializes the writes (it is held across the short, best-effort write, nothing else is acquired under it, it is never taken while `state_lock` or `freq_list_lock` is held); every storage error is ignored, because the diagnostics must never be the reason for a failure.
5. *What it cannot do.* It covers six operations; a crash in a draw callback, the GUI thread, an input callback or the notification service is not located by it. A power loss, a pulled battery or a reset by qFlipper during an operation looks like a crash and switches the feature off (a false positive: delete the file). It tells **where** the run ended, never **why**: only the registers of the fault do (Q57).

**Code Solution**
```c
// workers/vp_radio_worker.c: the riskiest step of the start-up is a recorded operation
static void worker_start_radio(VineApp* app) {
    const bool probe = (VP_ENABLE_EXTERNAL_CC1101_PROBE != 0) && !vp_diag_quarantined(VpOpRadioProbe);
    if(probe) vp_diag_enter(VpOpRadioProbe);
    vp_radio_hal_init(app, probe);
    if(probe) vp_diag_leave(VpOpRadioProbe);
}

// core/vp_safemode.c: what the start of a run makes of what the previous run left
VpBreadcrumb vp_breadcrumb_recover(VpBreadcrumb previous);   // active != 0 -> last_crash = active, quarantine |= active & VP_OP_QUARANTINABLE, crashes++
```

**Verification & Debugging Loop**
The block runs the pure logic: a run that dies inside the radio probe writes `VP1 a=03 q=00 l=00 c=0`, the next start records crash #1 in (start, radio probe) and switches off the radio probe, a clean end changes nothing, a crash in the start switches nothing off, the counter saturates, and ten kinds of garbage are ignored. The simulation scenarios `diag_clean_run`, `diag_crash_radio_probe`, `diag_crash_motion_probe`, `diag_crash_siren`, `diag_crash_export`, `diag_crash_boot_exit`, `diag_garbage`, `diag_saturation`, `diag_live_export` and `diag_live_siren` write a breadcrumb as a dead run would have left it, start the whole app and check the log, the screen, the speaker, the SPI / I2C calls and the file after the exit
(`MOMENTUM_DIR=... SIM_SCENARIO=diag_crash_export python3 tests/run_simulation.py asan`).
To switch the features on again after a repair or a false positive, delete the file: `storage remove /ext/apps_data/law_enforcement_sniffer/lastrun.txt` in the CLI, or use the file manager of the Flipper or qFlipper.
```bash
set -o pipefail
d=$(mktemp -d /tmp/vp-q52-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include <string.h>
#include "core/vp_safemode.h"
static int bad = 0, n = 0;
#define CHECK(c) do { n++; if(!(c)) { bad++; printf("FAIL: %s\n", #c); } } while(0)
int main(void) {
    char line[VP_BREADCRUMB_LINE_MAX];
    /* a run that enters the start and the probe of the external CC1101 and dies inside it */
    VpBreadcrumb run = {0};
    run = vp_breadcrumb_enter(run, VpOpBoot);
    run = vp_breadcrumb_enter(run, VpOpRadioProbe);
    CHECK(vp_breadcrumb_format(&run, line, sizeof line) > 0 && !strcmp(line, "VP1 a=03 q=00 l=00 c=0\n"));
    printf("on the card: %s", line);
    /* the next start reads the line, finds a non-empty `a`, records the crash and switches the probe off (the start itself cannot be) */
    VpBreadcrumb read = {0};
    CHECK(vp_breadcrumb_parse(line, strlen(line), &read));
    VpBreadcrumb next = vp_breadcrumb_recover(read);
    CHECK(next.active == 0 && next.last_crash == 0x03 && next.quarantine == VpOpRadioProbe && next.crashes == 1);
    CHECK(vp_quarantined(&next, VpOpRadioProbe) && !vp_quarantined(&next, VpOpSiren) && !vp_quarantined(&next, VpOpBoot));
    char ops[64]; vp_ops_text(next.last_crash, ops, sizeof ops);
    CHECK(!strcmp(ops, "start, radio probe"));
    char off[64]; vp_ops_text(next.quarantine, off, sizeof off);
    printf("recovered: crash #%u in (%s), switched off: %s\n", (unsigned)next.crashes, ops, off);
    /* a clean end leaves nothing in flight, so the next start changes nothing */
    VpBreadcrumb clean = vp_breadcrumb_leave(vp_breadcrumb_leave(run, VpOpRadioProbe), VpOpBoot);
    CHECK(clean.active == 0 && vp_breadcrumb_recover(clean).crashes == 0);
    /* a crash in the start or in the exit is recorded but nothing can be switched off */
    VpBreadcrumb boot = {0}; boot.active = VpOpBoot;
    VpBreadcrumb after_boot = vp_breadcrumb_recover(boot);
    CHECK(after_boot.crashes == 1 && after_boot.quarantine == 0 && after_boot.last_crash == VpOpBoot);
    /* the counter saturates instead of wrapping */
    VpBreadcrumb many = {0, 0, 0, VP_CRASH_COUNT_MAX}; many.active = VpOpSiren;
    CHECK(vp_breadcrumb_recover(many).crashes == VP_CRASH_COUNT_MAX);
    /* the parser is strict: anything that is not exactly this version's line is ignored, never guessed */
    static const char* const garbage[] = {
        "", "VP1", "VP1 a=03 q=00 l=00 c=0", "VP2 a=03 q=00 l=00 c=0\n", "VP1 a=0x q=00 l=00 c=0\n", "VP1 a=03 q=00 l=00 c=100\n",
        "VP1 a=40 q=00 l=00 c=0\n", "VP1 a=03 q=00 l=00 c=0\nextra\n", "VP1 a=03 q=00 l=00 c=\n", "\xFF\xFE\xFD",
    };
    for(size_t i = 0; i < sizeof garbage / sizeof garbage[0]; i++) {
        VpBreadcrumb out = {7, 7, 7, 7};
        CHECK(!vp_breadcrumb_parse(garbage[i], strlen(garbage[i]), &out) && out.active == 7 && out.crashes == 7);
    }
    /* a capacity that is too small writes nothing */
    CHECK(vp_breadcrumb_format(&run, line, 8U) == 0);
    if(bad) { printf("FAIL %d of %d checks\n", bad, n); return 1; }
    printf("PASS %d checks: crash recorded, quarantine decided, clean end changes nothing, garbage ignored\n", n);
    return 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/vp_safemode.c law_enforcement_sniffer/core/vp_util.c -o "$d/p" && "$d/p"
```

---

### Q53. A BusFault at start-up: what the log of the dead run can still say (staged lines and stack watermarks)

**Problem**
The Flipper restarts at a BusFault. Whatever the app held in RAM is lost; the only thing that survives is what already reached the serial / CLI log. An unstructured log ("Radio: internal CC1101") says that something worked, not **how far** the start got, so a crash between two lines cannot be placed. A second question hides behind the first: was the stack of a thread almost used up when it died? A function with a small frame does not prove that a whole call chain is small, and the reviewed Momentum build has `configCHECK_FOR_STACK_OVERFLOW 0`, so the kernel would not name an overflow.

**Symptoms & Logs**
Run `log` in the CLI over USB before starting the app and keep the output until the reboot. A start that reached the dispatcher looks like this (the numbers are a plausible example; only a device can supply real ones):
```
BOOT 00: entry
STACK main entry: free watermark=3920 B
BOOT 01: before the application is allocated
BOOT A: allocating VineApp
...
BOOT W: buzzer thread allocated
RADIO 00: worker entry
STACK radio entry: free watermark=3700 B
RADIO: before the external SPI probe
Radio: internal CC1101 (no external module answered)
RADIO 01: the radio is decided
```
**The last `BOOT` / `RADIO` / `MOTION` line that appears is the last stage that completed: the fault is in the code that follows it.** `STACK <place>: free watermark=N B` is the least free stack the current thread has had so far.

**Root Cause**
1. *Nothing else survives.* A BusFault is not a Furi crash with a message: it is a hardware exception, and the restart is immediate. The log line must be written **before** the risky step, not after it.
2. *Stages are cheap and ordered.* `VP_BOOT(stage, text)` in `platform/vp_diag.h` is one call of `vp_diag_stage()`: a `FURI_LOG_I` and, since 0.9.2, a flushed line of the run trace on the card (Q59: with no cable connected the serial log is lost, the trace is not). `app/vp_app.c` marks the 23 steps of `vp_app_alloc()` and `vp_app_run()` with `A` ... `W` (the uplink list, the report, the notification service, the four views, the dispatcher, the GUI record, the three threads); `law_enforcement_sniffer.c` marks `00`, `01`, `99`, `100`, `101`; the workers mark `RADIO 00 / 01`, `MOTION 00 / 01` and the HAL says `RADIO: before the external SPI probe` before the first SPI access.
3. *A watermark is a measurement, not an estimate.* `vp_diag_log_stack(place)` (a macro in 0.9.1) prints `furi_thread_get_stack_space()` of the current thread: the minimum free stack the thread has had since it started. It is logged at the entry of every thread and around the probes, and section 7 of every report repeats the two numbers that matter (radio worker, main thread). The static check of Q56 predicts a chain; the watermark says what actually happened.
4. *An allocation failure is not a BusFault.* Momentum's allocator ends a failed allocation in `furi_check(pvReturn, "out of memory")` (`furi/core/memmgr_heap.c`, audit VP-AUD-008): a crash **with that text**. The heap numbers of section 7 (`Heap liber la export`, `Heap liber minim de la pornire`, `Cel mai mare bloc liber`) show how much room is left.
5. *What the lines cannot say.* They place the crash between two lines of the start-up; they say nothing about a crash later, in a draw callback or in the GUI thread, and nothing about its cause. The cause is in the registers (Q57).

**Code Solution**
```c
// platform/vp_diag.h
#define VP_BOOT(stage, text) vp_diag_stage("BOOT " stage ": " text) // serial log + the run trace on the card (0.9.2)
void vp_diag_log_stack(const char* place); // "STACK <place>: free watermark=N B", from furi_thread_get_stack_space() of the current thread

// app/vp_app.c: the line is written BEFORE the step it names
VP_BOOT("T", "before radio thread allocation");
app->radio_thread = furi_thread_alloc_ex("VineRadio", 4096, vp_radio_worker, app);
VP_BOOT("U", "radio thread allocated");
```

**Verification & Debugging Loop**
The first part of the block checks the source: the 23 stages are consecutive letters in file order, the entry point has its five stages, every worker logs its watermark at the entry, and the HAL says what it is about to do before the first SPI access. The second part runs the simulation scenario in which the previous run died inside the probe of the external CC1101: the probe is skipped, the internal radio measures and the crash is recorded.
When a crash is reported, send **the last twenty lines of the log, the content of `lastrun.txt` and the file `*.md` of the previous successful run** (section 7 has the numbers). Compare the last stage with the list above, then go to Q57 for the registers.
```bash
set -o pipefail
python3 -I - <<'EOF'
import re
from pathlib import Path
app = Path('law_enforcement_sniffer/app/vp_app.c').read_text()
stages = re.findall(r'VP_BOOT\("([A-Z])", "([^"]+)"\)', app)
letters = [s for s, _ in stages]
ok = letters == list('ABCDEFGHIJKLOPQRSTUV')   # 2.0: N (the splash view) is gone; 2.1: M (the frequency editor) too; the codes are B<letter> (Q86)
print('PASS' if ok else 'FAIL', f'vp_app.c: {len(letters)} BOOT stages {letters[0]}..{letters[-1]}, in file order: {ok}')
entry = Path('law_enforcement_sniffer/law_enforcement_sniffer.c').read_text()
ids = re.findall(r'VP_BOOT\("(\d+)"', entry)
ok = ids == ['00', '01', '99', '100', '101']
print('PASS' if ok else 'FAIL', f'law_enforcement_sniffer.c: stages {ids}')
for path, entry_fn in (('law_enforcement_sniffer/workers/vp_radio_worker.c', 'vp_radio_worker'),):   # 2.0: the only worker of the start
    text = Path(path).read_text()
    body = text[text.index('int32_t ' + entry_fn + '(void*'):]
    ok = 'VP_STACK("S10"' in body[:900]
    print('PASS' if ok else 'FAIL', f'{entry_fn}: logs its stack watermark at the entry (S10)')
hal = Path('law_enforcement_sniffer/platform/vp_radio_hal.c').read_text()
ok = 'VP_STAGE("RPE", "before the external SPI probe")' in hal
print('PASS' if ok else 'FAIL', 'vp_radio_hal.c: a line before the first SPI access of the probe')
EOF
# the simulation: the previous run died inside the probe of the external CC1101 -> the probe is skipped, the internal radio measures, the crash is recorded
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" SIM_SCENARIO=diag_crash_radio_probe python3 -I tests/run_simulation.py asan 2>&1 | tail -n 4
```

---

### Q54. Two build switches for the riskiest probes, and a build in which they are really gone

**Problem**
The two pieces of code that touch hardware the app does not own are the probe of an external CC1101 on the GPIO header (SPI bus handle, GPIO setup of PA4 / PC3 / PB2, an EXTI binding for the GDO0 self-test) and the probe of an accelerometer on the external I2C bus. Both run at every start. For the hardware bisection of a BusFault (Q57, README 9.4) the tester must be able to take **one** of them out of the start-up with **one** change and without touching anything else, and the build in which they are out must be tested like any other.

**Symptoms & Logs**
* With `VP_ENABLE_EXTERNAL_CC1101_PROBE 0`: `RADIO: the external CC1101 probe is skipped (switched off at build time)` and `Radio: internal CC1101 (no external module answered)`; the pins PA4, PB2, PC3 stay analog (as the firmware left them) and no SPI bus handle is initialized.
* With `VP_ENABLE_MOTION_PROBE 0`: `MOTION: the I2C probe is switched off at build time`, `MOTION 01: probe done, sensor not found`; the I2C bus is never acquired by the app and the status row shows `ACC:-`.
* A value other than 0 or 1: the build stops with `The probe switches are 0 or 1`.

**Root Cause**
1. *One switch per risk, a default that keeps the behaviour.* Both are `#ifndef` / `#define ... 1` in `core/vp_config.h`; the shipped build is unchanged.
2. *A constant condition, not `#if`.* The probe code is compiled and type-checked in **every** build: `const bool probe = (VP_ENABLE_EXTERNAL_CC1101_PROBE != 0) && probe_external;`. With `#if` the disabled variant would be code that nobody compiles, and the first build that enables it would fail on an old mistake. The compiler removes the dead branch.
3. *One more reason to skip, the same path.* The switch and the safe mode of Q52 both reach the same `probe` boolean, so the code that runs with the probe off is the code that already ran in the safe-mode tests.
4. *The off build is a test target.* `tests/run_simulation.py noprobe` compiles the whole app with both switches at 0 and runs the scenario `probes_off`, which fails if a single SPI, GPIO or I2C call of the probes happens (the fake HAL aborts on an unexpected access).
5. *A guard against a typo.* `_Static_assert` accepts only 0 and 1, so `=2` or an empty value can never be read as "on" by accident.

**Code Solution**
```c
// core/vp_config.h
#ifndef VP_ENABLE_EXTERNAL_CC1101_PROBE
#define VP_ENABLE_EXTERNAL_CC1101_PROBE 1 // 0 = never probe the external CC1101 on the GPIO header: the internal radio is used
#endif
_Static_assert((VP_ENABLE_EXTERNAL_CC1101_PROBE == 0 || VP_ENABLE_EXTERNAL_CC1101_PROBE == 1) &&
               (VP_ENABLE_MOTION_PROBE == 0 || VP_ENABLE_MOTION_PROBE == 1), "The probe switches are 0 or 1");

// platform/vp_radio_hal.c: a constant condition; the loop runs only when the probe is on
const bool probe = (VP_ENABLE_EXTERNAL_CC1101_PROBE != 0) && probe_external;
for(size_t index = 0; probe && (index < WIRING_COUNT) && !external; index++) { /* ext_try(...) */ }
```
To use a switch on the device: change the `#define` line in `core/vp_config.h`, rebuild with `./fbt fap_law_enforcement_sniffer`, keep the debug ELF of that build, and write the setting down with the result of the round (README 9.4).

**Verification & Debugging Loop**
The block compiles `core/vp_config.h` with each switch at 0 and 1 (it must compile) and at 2 (it must be refused), then runs the whole simulation with both probes compiled out. If `probes_off` fails, the failing line names the HAL call that still happened; the usual cause is a new call that was placed before the `probe` condition.
```bash
set -o pipefail
for flag in VP_ENABLE_EXTERNAL_CC1101_PROBE; do   # 2.0: the motion probe is gone with the accelerometer (Q85)
    for value in 0 1; do
        if echo '#include "core/vp_config.h"' | gcc -std=gnu2x -fsyntax-only -I law_enforcement_sniffer -D$flag=$value -x c - 2>/dev/null; then
            echo "PASS $flag=$value compiles"
        else
            echo "FAIL $flag=$value does not compile"
        fi
    done
    # only 0 and 1 are meaningful: anything else is refused by a _Static_assert, never silently read as "on"
    if echo '#include "core/vp_config.h"' | gcc -std=gnu2x -fsyntax-only -I law_enforcement_sniffer -D$flag=2 -x c - 2>/dev/null; then
        echo "FAIL $flag=2 was accepted"
    else
        echo "PASS $flag=2 is refused at compile time"
    fi
done
# the whole application with the probe compiled out: the scenario proves that no SPI or GPIO access of the probe happens
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py noprobe 2>&1 | tail -n 4
```

---

### Q55. The motion sensor must be put to sleep on the error path too (VP-AUD-004)

**Problem**
The motion worker polls the accelerometer; after `MOTION_MAX_FAILURES` (50) failed reads in a row (1 s) it gives up. In 0.9.0 it gave up with `return 0;` from **inside** the polling loop, so the call that puts the chip into power-down (`motion_power_down()`, after the loop) was skipped exactly when something was wrong with the chip or the bus. A sensor that is left running on a bus that the app stops using keeps drawing current and can keep the lines busy for the next user of the I2C header.

**Symptoms & Logs**
* `Motion sensor stopped answering, polling disabled` (E level) and the status row `ACC:ERR`; in 0.9.0 nothing followed, in 0.9.1 the best-effort power-down write follows (a bus that is dead answers with a timeout of at most 50 ms; the result is ignored).
* In the simulator: the register `CTRL1` of the fake LIS3DH is `0x57` while the sensor answers and must be `0x00` after the failure, and stay `0x00` after the exit (scenario `sensor_flaky`); in 0.9.0 it stayed `0x57`.

**Root Cause**
1. *An early `return` in a loop skips the cleanup that follows it.* The cleanup of a worker belongs on every path out of it. The loop now ends with `break`, and the one `motion_power_down(&sensor);` after it runs after a failure, after the end of the app and after a normal exit.
2. *Why best effort.* The power-down write after a failure may itself fail (the bus is the thing that failed); it uses the same 50 ms timeout as every other I2C call and its result is ignored, because the alternative (leaving the chip as it is) is not better.
3. *What this does not cover.* A sensor that matched its WHO_AM_I and then failed one of the configuration writes of the **probe** is treated as "not found" and is left as it is (an MPU-6050 whose first write woke it stays awake); the bus is the thing that failed there, a second write would meet the same fault, and the case is listed in `TECHNICAL_GAPS.md`. A device with an unknown WHO_AM_I is never written to at all.

**Code Solution**
```c
while(vp_state_is_running(app)) {
    furi_delay_ms(MOTION_POLL_MS);
    uint8_t raw[6];
    if(!motion_read(&sensor, raw)) {
        failures++;
        if(failures >= MOTION_MAX_FAILURES) {
            FURI_LOG_E(TAG, "Motion sensor stopped answering, polling disabled");
            motion_set_state(app, sensor.kind, true);
            break; // not `return`: the chip is put to sleep below on this path too (best effort)
        }
        continue;
    }
    /* ... */
}
motion_power_down(&sensor);
return 0;
```

**2.0 update.** the motion worker is gone (request B, Q85). This entry is the record of 0.9.1 – 2.0 beta.

**Verification & Debugging Loop**
The first part of the block reads the source of the worker with its comments removed and requires that the polling loop contains no `return` and does contain a `break`. The second part runs the simulation scenario `sensor_flaky`, which makes the fake sensor stop answering and then checks the register of the chip after the failure and after the exit. The negative control `motion-sleep-skipped` puts the `return` back and requires that scenario to fail.
When a similar worker is added, write its cleanup once, after the loop, and make every exit of the loop a `break`.
```bash
# [manual] the motion worker was removed in 2.0 (Q85); the block ran up to the 2.0 beta
set -o pipefail
python3 -I - <<'EOF'
import re
from pathlib import Path
text = Path('law_enforcement_sniffer/workers/vp_motion.c').read_text()
body = text[text.index('int32_t vp_motion_worker(void*'):]
loop = body[body.index('while(vp_state_is_running(app))'):body.index('motion_power_down(&sensor);')]
code = re.sub(r'//[^\n]*', '', loop)                      # comments may talk about `return`; only code counts
returns = re.findall(r'\breturn\b', code)
ok = not returns and 'break;' in code
print('PASS' if ok else 'FAIL', f'the polling loop leaves by `break` ({len(returns)} return statement inside it), so motion_power_down() runs on the error path too')
EOF
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" SIM_SCENARIO=sensor_flaky python3 -I tests/run_simulation.py asan 2>&1 | tail -n 4
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
[ -z "$(ls law_enforcement_sniffer/workers/vp_motion.c law_enforcement_sniffer/core/vp_shake.c law_enforcement_sniffer/images/s_shake.png 2>/dev/null)" ] && echo "PASS the motion worker and the shake detector are gone" || echo "FAIL a motion file is still there"
! grep -rq "furi_hal_i2c_" law_enforcement_sniffer && echo "PASS no I2C call in the app" || echo "FAIL an I2C call is left"
```

---

### Q61. "TETRA uplink" alerts that never stop on a group of adjacent channels: a source that is always there

**Problem**
The owner's reports of 2026-11-12 (internal antenna, 98 s of monitoring) show 17 adjacent uplink channels, 381.2375 - 381.6375 MHz, with "eveniment confirmat" and 4 to 10 confirmed events each, while no handset was known to be transmitting. He suspected a false positive. He was right.

**Symptoms & Logs**
Rows of section 2.1 of the report (`VinePolitia_2026-11-12_124410.md`), columns min / mean / max dBm, samples, above the threshold, events:
```
| TETRA uplink | 381.237500 | ... | -98 | -97 | -95 | slab | 23 | 21 |  9 | ... | eveniment confirmat |
| TETRA uplink | 381.437500 | ... | -89 | -88 | -87 | slab | 21 | 20 | 10 | ... | eveniment confirmat |
| TETRA uplink | 381.637500 | ... | -101 | -98 | -94 | slab | 21 |  8 |  4 | ... | eveniment confirmat |
| TETRA uplink | 381.662500 | ... | -103 | -100 | -96 | foarte slab | 19 | 0 | 0 | ... | fără depășire |
```
The band floor was about -105 dBm and the AUTO threshold about -97 dBm. The levels form one hump about 400 kHz wide with its top at 381.4375 MHz, and every channel of it holds its level within 2 - 4 dB from the first window to the last.

**Root Cause**
1. *One threshold for the whole band.* AUTO = median floor of the band + margin. The median is the right estimate for the band (most channels are quiet), but a channel that carries a signal that is always there is above that number for ever.
2. *The confirmation cannot help.* Three consecutive windows over the threshold confirm a handset and a steady source alike; the re-alert every 5 s of a latched channel turned a source that never changes into a stream of events.
3. *What tells them apart is change.* A handset comes up, transmits in bursts and goes; the hump held its level for the whole session on 17 channels. The detector had no notion of what is normal for one channel.
What the hump is (a spur of the Flipper itself, a nearby device, a real wideband source) is not known from the data.

**Code Solution**
```c
// core/vp_detect.c: the threshold of one channel (AUTO only)
int32_t vp_channel_threshold_dbm(const DetectState* state, ThresholdMode mode, int32_t band_high_dbm) {
    if((state == NULL) || (mode == ThresholdManual) || !state->baseline_set) return band_high_dbm;
    const int32_t own = (int32_t)state->baseline_dbm + BASELINE_MARGIN_DB;           // resting level + 6 dB
    return (own > band_high_dbm) ? own : band_high_dbm;
}
// vp_baseline_update(): first window = the level (unless > band threshold + 12 dB); inside the margin: 1 dB per window towards
// the window; a level held within 3 dB for 20 s is adopted; never above BASELINE_MAX_DBM (-75 dBm: under the siren threshold).

// workers/vp_radio_worker.c: every window of a monitored channel is judged against its own threshold, then teaches it
const int32_t high = vp_channel_threshold_dbm(resting, snap->threshold_mode, band_high);
const WindowResult window = vp_radio_measure(app, pick->freq, profile.window_ms, high);
vp_baseline_update(resting, window.peak_dbm, band_high, furi_get_tick(), adopt_ticks);
```
`resting` is NULL for the downlink scan: a base station is a carrier that never changes, and it is exactly what the scan must find.

**Verification & Debugging Loop**
The program below replays, window by window, the levels the owner's Flipper measured at the centre (381.4375 MHz) and at the edge (381.6125 MHz) of the hump, then a handset 15 dB over the centre. With the band threshold alone (the rule of 0.9.2) the hump alerts; with the channel's own level it does not, and the handset does. The `MUT_ONLY` line puts the rule of 0.9.2 back in a copy and checks that the logic tests catch it. On the device: monitor where the reports were made, export the report; the rows of the hump must keep their RSSI values and lose "eveniment confirmat".
```bash
set -o pipefail
d=$(mktemp -d /tmp/vp-q61-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include <string.h>
#include "core/vp_detect.h"
static unsigned run(DetectState* st, const int8_t* peaks, size_t n, int32_t band, int own, uint32_t* now) {
    unsigned alerts = 0U;
    for(size_t i = 0; i < n; i++) {
        const int32_t high = own ? vp_channel_threshold_dbm(st, ThresholdAuto, band) : band;
        if(own) vp_baseline_update(st, peaks[i], band, *now, 20000U);
        if(vp_detect_update(st, vp_window_above(peaks[i], MIN_HITS, high), peaks[i] < vp_threshold_low_dbm(high), DETECT_CONFIRM, *now, 5000U) == DetectAlert) alerts++;
        *now += 4500U;
    }
    return alerts;
}
int main(void) {
    static const int8_t centre[] = {-89, -88, -88, -87, -89, -88, -88, -89, -87, -88, -88, -89, -88, -87, -88, -89, -88, -88, -87, -88, -89};
    static const int8_t edge[] = {-98, -96, -100, -94, -97, -92, -99, -95, -93, -98, -96, -94, -100, -97, -92, -95, -96, -99, -93, -96, -94};
    static const int8_t handset[] = {-73, -72, -73, -74};
    const int32_t band = -97;
    uint32_t now = 1000U;
    DetectState st;
    int bad = 0;
    memset(&st, 0, sizeof st); const unsigned old_centre = run(&st, centre, sizeof centre, band, 0, &now);
    memset(&st, 0, sizeof st); const unsigned old_edge = run(&st, edge, sizeof edge, band, 0, &now);
    memset(&st, 0, sizeof st); const unsigned new_centre = run(&st, centre, sizeof centre, band, 1, &now);
    const unsigned new_handset = run(&st, handset, sizeof handset, band, 1, &now);
    memset(&st, 0, sizeof st); const unsigned new_edge = run(&st, edge, sizeof edge, band, 1, &now);
    printf("band threshold only (0.9.2): centre %u alerts, edge %u alerts\n", old_centre, old_edge);
    printf("own resting level (0.9.3):   centre %u alerts, edge %u alerts, handset over the centre %u alert(s)\n", new_centre, new_edge, new_handset);
    if(old_centre == 0U) { printf("FAIL: the replay does not reproduce the alerts of the device\n"); bad = 1; }
    if(new_centre != 0U || new_edge != 0U) { printf("FAIL: the hump still alerts\n"); bad = 1; }
    if(new_handset != 1U) { printf("FAIL: a handset over the hump must alert once\n"); bad = 1; }
    if(!bad) printf("PASS: the hump of 2026-11-12 is quiet, a handset over it is reported\n");
    return bad;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/vp_detect.c law_enforcement_sniffer/core/vp_util.c -o "$d/p" && "$d/p"
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" MUT_ONLY=baseline-ignored python3 -I tests/run_mutation_controls.py fast | tail -n 2
```

---

### Q60. BusFault at start-up since 0.9.0: the row pointers of the settings list dangle after the 17th row

**Problem**
0.9.0 and 0.9.1 crash when the app starts ("Flipper crashed and was rebooted - BusFault"); 0.8.2 does not. The audit of 0.9.1 went through the app's own allocations, locks, stacks and probes, and five simulator configurations with sanitizers passed, because the defect is not in what the app does with its own memory: it is in what the app **assumed about the firmware's memory**, and the simulator shared the assumption.

**Symptoms & Logs**
On the device: the crash screen after the reboot. The word on it depends on what the heap had put into a freed block at that moment (Root Cause 3): `BusFault`, `NULL pointer dereference` or a `furi_check`. With the run trace of this version (Q59) the last line of `trace.txt` would be `BOOT K: radar view allocated` (stage L, the settings list, is next), or a later line when the damaged heap was only tripped over afterwards.
On the host, with the simulator as it was until 0.9.1: nothing, every scenario passed.
On the host, with the firmware's own array (the measuring program of `tests/check_firmware_facts.py`, and the simulator since 0.9.2):
```
measured with the firmware's lib/mlib: rows=13 first_capacity=16 moved_at=0 moves=0 stale=0 stale_null_text=0
measured with the firmware's lib/mlib: rows=17 first_capacity=16 moved_at=17 moves=1 stale=16 stale_null_text=16
measured with the firmware's lib/mlib: rows=19 first_capacity=16 moved_at=17 moves=1 stale=16 stale_null_text=16
SIM VIOLATION: variable_item_set_current_value_index(): STALE VariableItem* (row 0 of the 16-row block the list left when it grew). The firmware keeps the rows by value in an M*LIB array and realloc() moved it: a pointer returned by variable_item_list_add() before that is dangling, and on the device this call reads or writes freed memory
```
The last line is what the simulator of 0.9.2 prints, at the first scenario, when the settings code of 0.9.1 is compiled against it.

**Root Cause**
1. *The rows are values in an array, not objects.* `applications/services/gui/modules/variable_item_list.c` of the firmware: `ARRAY_DEF(VariableItemArray, VariableItem, M_POD_OPLIST)`, and `variable_item_list_add()` returns `VariableItemArray_push_new(model->items)`: a pointer **into** the array.
2. *The array moves when it grows.* `lib/mlib`: `M_INC_ALLOC_DEFAULT(n) = (M_MAX(8, (n))*2)`: room for 16 rows at first, then 32. `furi/core/memmgr.c`: `realloc()` is `pvPortMalloc()` + `memcpy()` + `vPortFree()`: the block **always** moves, and `configHEAP_CLEAR_MEMORY_ON_FREE 1` wipes the old one. So the 17th `variable_item_list_add()` leaves the 16 pointers returned before it dangling.
3. *The app kept all the pointers and used them at once.* `app->settings_item[]` held the pointer of every row, and when the list was complete `settings_sync()` wrote the state through all 19. The first statement, `variable_item_set_current_value_index(item[SettingsItemMode], ...)`, writes one byte into the freed block. The second, `variable_item_set_current_value_text(item[SettingsItemMode], ...)`, is `furi_string_set(item->current_value_text, ...)`: the `FuriString*` is **read from the freed block**. If nothing has reused the block it reads NULL (the wipe): a NULL dereference. If the heap (first fit, lowest address) has already handed the block to the strings of rows 17 to 19, which are the allocations that follow the move, it reads the bytes of a label or of a heap header as a pointer, for example `0x2D2D2D2D` (four dashes of the separator row): a write to an unmapped address, a BusFault. Which of the two happens depends on the state of the heap when the app is started; both are this defect.
4. *Why 0.8.2 worked.* 13 rows: the array never moved (no move up to 16). 0.9.0 added six rows (siren volume, report at exit, export now, antenna, separator, about): 19. The 17th row, "Antena", arrived with the dual-radio request, the last feature before the first delivery that crashed. The owner's reading, "the fault is in what was added after 0.8.2", was right.
5. *Why nothing found it.* The simulated list kept its rows in a fixed array inside the list object: the pointers never moved, so every sanitizer run was clean. A fake that is more forgiving than the real thing hides exactly the defect it should find. Nobody had opened `variable_item_list.c`.
6. *A second defect in the same place.* The tick replaced the text of a row (`Export Report Now`, `Antena`) while the list was on the screen, without the lock of the list's model. The GUI thread draws the rows under that lock and the firmware's setters take none; `furi_string_set()` can free the text the GUI thread is reading.

**Code Solution**
```c
// ui/vp_view_settings.c: rule 1, the pointer that the firmware returns is never kept
static void settings_add_item(VineApp* app, SettingsItem which, const char* label, uint8_t values, VariableItemChangeCallback callback) {
    if((size_t)which != (size_t)app->settings_row_count) {
        FURI_LOG_E(TAG, "Settings: row %u is added at position %u (the rows must follow the SettingsItem enum)", (unsigned)which, (unsigned)app->settings_row_count);
    }
    (void)variable_item_list_add(app->settings_list, label, values, callback, app);
    app->settings_row_count++;
}

// rule 2: a row is looked up by its position when it is needed, after the list is complete
static bool settings_rows(VineApp* app, VariableItem* rows[SettingsItemCount]) {
    for(size_t i = 0; i < SettingsItemCount; i++) {
        rows[i] = variable_item_list_get(app->settings_list, (uint8_t)i);
        if(rows[i] == NULL) return false;
    }
    return true;
}

// rule 3: outside the list's own callbacks a row is changed with the model of the list locked
static void settings_set_row_text(VineApp* app, SettingsItem which, const char* text) {
    VariableItem* item = variable_item_list_get(app->settings_list, (uint8_t)which);
    if(item == NULL) return;
    settings_lock(app);                                  // view_get_model() of the list's view
    variable_item_set_current_value_text(item, text);
    settings_unlock(app, true);                          // view_commit_model(..., true): unlock, then redraw
}
```
`VineApp` has no `VariableItem*` field any more. `settings_sync()` reads the state, looks the rows up (19 in 0.9.2, 20 since 0.9.3), locks, writes, unlocks. The change callbacks use the pointer the list passes them (the list holds its lock there), and the enter callback sets the export row to `...` through the same lookup (the list's lock is recursive and already held there).
The simulator (`tests/sim/sim_impl.c`) now keeps the rows of its list in the firmware's own `lib/mlib` array, moves the block like Furi's `realloc()`, wipes and keeps the old block, and stops the run when any call receives a pointer into it; its views have locking models, and a row that is changed while the list is on the screen without that lock stops the run too.

**Verification & Debugging Loop**
Three steps. (1) `tests/check_firmware_facts.py` reads the firmware's sources (the array by value, the pointer that `variable_item_list_add()` returns, `realloc()`, the wipe, the locks, the exported `variable_item_list_get`), **runs** the firmware's `m-array.h` with the firmware's `VariableItem` struct to measure where the array moves, and checks the app (more than 16 rows, no stored row pointer, lookup by position, changes under the lock). (2) The regression scenario: 19 rows, exactly one move while the list is built, every row shows the state, rows of the first block follow the tick, a change callback and a second opening of the list. (3) The negative control: the pattern of 0.9.1 is put back in a copy (the pointer of row 0 is kept and used after the 17th row) and the same scenario must fail. On the device the check is the start itself: the app must reach the radar, and `last_trace.txt` (Q59) must end with `END: the run ended cleanly` after Back.
```bash
# [manual] record of the version it was written for: the scenario settings_rows_after_growth is gone in 2.0; the rows of the list (and their labels) are held by the scenario settings_view
set -o pipefail
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_firmware_facts.py | tail -n 8
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" SIM_SCENARIO=settings_rows_after_growth python3 -I tests/run_simulation.py asan 2>&1 | tail -n 4
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" MUT_ONLY=settings-row-pointer-kept python3 -I tests/run_mutation_controls.py sim | tail -n 2
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_firmware_facts.py | tail -n 1
out=$(SIM_SCENARIO=settings_view MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL the rows of the list after its growth to 30 rows (scenario settings_view)"; exit 1; }
printf '%s\n' "$out" | grep -E "scenarios, " && echo "PASS the rows of the list after its growth to 30 rows (scenario settings_view)"
```

---

### Q59. The app crashes at start-up and nothing is on the card: the run trace ("flight recorder")

**Problem**
The owner's 0.9.1 crashed at start-up on the device. The staged `BOOT` lines of 0.9.1 go to the Furi log, which is the USB serial port and nothing else; the firmware's crash screen shows only the name of the fault (`furi_crash` prints the registers to the serial port too, and keeps one pointer in the RTC); the breadcrumb `lastrun.txt` says *which of six operations* was in flight ("01 = the start", as a whole). With no cable and no terminal connected nothing readable was left: the question "where did it die?" had no answer, and the right question for the author was "why did the app not write something to the card?". It should have: a BusFault resets the MCU and the RAM is lost, so the card is the only place that survives. (The cause of that crash was then found by reading the firmware: Q60. The trace stays in the app: it is what makes the next crash readable, and its heap and stack numbers are the first measurements of the app on a device.)

**Symptoms & Logs**
After a crash and a reboot, `/ext/apps_data/law_enforcement_sniffer/` holds a file `trace.txt` (the run that died left it there: it exists only while a run is in progress). **Its last line is the last point the app reached.** An example of what such a file looks like (the numbers are an illustration of the format, not a measurement: no real crash trace exists yet):
```
[11 ms, heap 118344 B] Vine Politia PRO 0.9.2: run trace. The LAST line is the last point this run reached.
[13 ms, heap 118344 B] BOOT 00: entry
[14 ms, heap 118344 B] STACK main entry: free watermark=3920 B
[15 ms, heap 118344 B] BOOT 01: before the application is allocated
...
[402 ms, heap 97616 B] RADIO 00: worker entry
[409 ms, heap 97616 B] RADIO P1: before the SPI bus handle init
[411 ms, heap 97616 B] RADIO P3: before the first SPI read (VERSION)
[413 ms, heap 97616 B] RADIO P4: the first SPI read is over
[415 ms, heap 97616 B] RADIO P5: before the reset strobe
```
Here the fault is in the reset strobe of the external CC1101 or just after it. After the next start of the app that file is `crash_trace.txt`, and the second line of the new `trace.txt` says `The previous run did not end cleanly: its trace is in crash_trace.txt`. A run that ends cleanly leaves `last_trace.txt` and no `trace.txt`; its last line is `END: the run ended cleanly`.
Three cases: (a) the last line is inside a probe (`RADIO P1` ... `P9`, `MOTION P1` / `P2`): build with the matching switch of Q54 at `0`, and if the app starts, the probe is the fault; (b) the last line is a `BOOT` stage: the fault is in the code between that line and the next stage; (c) **no `trace.txt` and no `crash_trace.txt` at all**: the app never reached its first line (the firmware stopped while loading the `.fap`, or the crash is inside the first calls of `vp_diag_open()`): check the firmware against API 87.1.

**Root Cause**
1. *RAM does not survive a BusFault; a flushed file does.* A line that is only written (`storage_file_write`) may sit in a buffer of the file system; the app therefore calls `storage_file_sync` after **every** line, and the line is written **before** the step it names (the probe steps `RADIO P1` ... `P9` and `MOTION P1` / `P2` come before the SPI / GPIO / I2C call they announce: a crash inside the call leaves the line before it as the last one).
2. *The name of the file is the crash detector.* `trace.txt` exists only while a run is in progress. A clean end renames it to `last_trace.txt`; a `trace.txt` found at the next start is therefore the trace of a run that died, and is renamed to `crash_trace.txt` **before** the new trace is opened (otherwise the new run would truncate it). Nothing has to be written at the moment of the crash, which is the one moment the app cannot write anything. `crash_trace.txt` is not deleted by a clean run, so the evidence survives the owner starting the app again before he has read it.
3. *The trace starts as early as the app can.* `vp_diag_open()` is the first call of `vine_app_main` (in 0.9.1 the breadcrumb was opened in stage D of the allocation, after four stages that could not be seen).
4. *The trace is never the reason for a failure.* A write or a sync that fails switches it off for the rest of the run and removes `trace.txt` (a failed trace must not look like a crash at the next start); if the card refuses the rename at the end of a clean run the file is removed for the same reason. The file stops at 400 lines (the last one says `trace full`), so a run that goes on for days cannot fill the card.
5. *One line is one line.* `core/vp_trace.c` formats `[<tick> ms, heap <free> B] <text>\n` into a fixed buffer of 160 bytes: a control character in the text becomes `?`, a text that is too long is cut and ends with `~`. The module is pure (layer 0) and is tested on the host with every byte value.
6. *What it cannot say.* **Where**, not **why**: the registers of Q57 say why. A crash after the last line in the GUI thread or in a firmware service is located only as far as the last line. A power loss or a reset by qFlipper looks like a crash. The time of the sync after each line on a real card is not measured.

**Code Solution**
```c
// platform/vp_diag.c: one line, written and flushed before the caller goes on; a failure ends the trace, never the run
static void trace_line(const char* text) {
    if(diag.trace_file == NULL) return;
    char line[VP_TRACE_LINE_MAX];
    const size_t length =
        vp_trace_next_line(&diag.trace, furi_get_tick(), (uint32_t)memmgr_get_free_heap(), text, line, sizeof(line));
    if(length == 0U) return; // the trace is full
    if(storage_file_write(diag.trace_file, line, length) != length || !storage_file_sync(diag.trace_file)) {
        FURI_LOG_W(TAG, "Trace: a write failed, the trace is off for the rest of this run");
        trace_off(true);
    }
}

// a trace.txt that is still there belongs to a run that never closed it: keep it as crash_trace.txt, then open the new one
if(storage_common_exists(storage, TRACE_PATH)) {
    kept = (storage_common_rename(storage, TRACE_PATH, CRASH_TRACE_PATH) == FSE_OK);
}
// ... storage_file_open(file, TRACE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)

// law_enforcement_sniffer.c: the first call of the entry point
vp_diag_open();
VP_BOOT("00", "entry");
```

**Verification & Debugging Loop**
The first part compiles `core/vp_trace.c` with a small program (the exact line, a control character, a long text, the limit of 400 lines) under ASan + UBSan. The second part checks the order of the calls in the source: the line is written and then synced, the dead run's trace is renamed before the new one is opened, the clean end writes `END` before the rename, and the diagnostics are the first call of the entry point. The third part runs the simulation scenario that puts back the trace of a running app as a crash leaves it (`trace_crash_run`: `crash_trace.txt` is identical, a second crash replaces it, a clean run keeps it); `trace_clean_run`, `trace_unwritable` and `trace_rename_fails` cover the other lives of the files. When a crash is reported: send `crash_trace.txt`, `lastrun.txt` and, if there is one, the serial log (Q53, Q57); compare the last line with the stage list of Q53.
```bash
set -o pipefail
d=$(mktemp -d /tmp/vp-q59-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include <string.h>
#include "core/vp_trace.h"
static int bad = 0, n = 0;
#define CHECK(c) do { n++; if(!(c)) { bad++; printf("FAIL: %s\n", #c); } } while(0)
int main(void) {
    char line[VP_TRACE_LINE_MAX];
    VpTrace trace = {0};
    /* the line the app writes before a stage, as it is on the card */
    size_t length = vp_trace_next_line(&trace, 415U, 97616U, "RADIO P5: before the reset strobe", line, sizeof line);
    CHECK(length > 0U && !strcmp(line, "[415 ms, heap 97616 B] RADIO P5: before the reset strobe\n"));
    printf("on the card: %s", line);
    /* a stage text with a line break is still ONE line */
    length = vp_trace_next_line(&trace, 1U, 2U, "a\nb", line, sizeof line);
    CHECK(length > 0U && !strcmp(line, "[1 ms, heap 2 B] a?b\n"));
    /* a text that does not fit is cut and marked, and the line still fits the buffer */
    char text[400];
    memset(text, 'x', sizeof text - 1U);
    text[sizeof text - 1U] = '\0';
    length = vp_trace_next_line(&trace, 3U, 4U, text, line, sizeof line);
    CHECK(length == strlen(line) && length < VP_TRACE_LINE_MAX && line[length - 2U] == '~' && line[length - 1U] == '\n');
    /* the file stops at VP_TRACE_MAX_LINES: the last line says so, then no more lines */
    VpTrace limited = {0};
    unsigned produced = 0U;
    int notice = 0;
    for(unsigned i = 0; i < VP_TRACE_MAX_LINES + 10U; i++) {
        if(vp_trace_next_line(&limited, i, i, "stage", line, sizeof line) > 0U) {
            produced++;
            if(strstr(line, "trace full: no more lines are written") != NULL) notice++;
        }
    }
    CHECK(produced == VP_TRACE_MAX_LINES && notice == 1);
    if(bad) { printf("FAIL %d of %d checks\n", bad, n); return 1; }
    printf("PASS %d checks: exact line, one line per call, cut marker, limit of %u lines\n", n, VP_TRACE_MAX_LINES);
    return 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/vp_trace.c -o "$d/p" && "$d/p"
python3 -I - <<'EOF'
from pathlib import Path
def body(text, signature):
    start = text.index(signature)
    depth = 0
    for i in range(text.index('{', start), len(text)):
        depth += (text[i] == '{') - (text[i] == '}')
        if depth == 0:
            return text[start:i + 1]
diag = Path('law_enforcement_sniffer/platform/vp_diag.c').read_text()
fn = body(diag, 'static void trace_line(')
ok = fn.index('storage_file_write(') < fn.index('storage_file_sync(') and 'trace_off(true)' in fn
print('PASS' if ok else 'FAIL', 'trace_line: every line is written, then synced; a failure switches the trace off and removes the file')
fn = body(diag, 'static bool trace_begin(')
ok = fn.index('storage_common_rename(storage, TRACE_PATH, CRASH_TRACE_PATH)') < fn.index('TRACE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS')
print('PASS' if ok else 'FAIL', 'trace_begin: the trace of a dead run is renamed to crash_trace.txt before the new trace is opened')
fn = body(diag, 'static void trace_end(')
ok = fn.index('trace_line(last_line)') < fn.index('storage_common_rename(diag.trace_storage, TRACE_PATH, LAST_TRACE_PATH)') < fn.index('storage_simply_remove(diag.trace_storage, TRACE_PATH)') and 'trace_end("END")' in diag
print('PASS' if ok else 'FAIL', 'trace_end: the END line, then the rename to last_trace.txt, and the file is removed when the rename fails')
entry = Path('law_enforcement_sniffer/law_enforcement_sniffer.c').read_text()
fn = body(entry, 'int32_t law_enforcement_sniffer_app(')
ok = fn.index('vp_diag_open();') < fn.index('VP_BOOT("00"') < fn.index('vp_app_alloc(')
print('PASS' if ok else 'FAIL', 'law_enforcement_sniffer_app: the diagnostics are the first call, before the first stage and before anything is allocated')
hal = Path('law_enforcement_sniffer/platform/vp_radio_hal.c').read_text()
fn = body(hal, 'static bool ext_try(')
ok = fn.index('VP_STAGE("RP1"') < fn.index('furi_hal_spi_bus_handle_init(') and fn.index('VP_STAGE("RP3"') < fn.index('vp_cc1101_spi_read(') < fn.index('VP_STAGE("RP4"')
print('PASS' if ok else 'FAIL', 'ext_try: the stage line comes before the hardware access it announces')
EOF
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" SIM_SCENARIO=trace_crash_run python3 -I tests/run_simulation.py asan 2>&1 | tail -n 4
```

---

### Q63. 1.0: a start on a card without a usable uplink list discovers the stations by itself

**Problem**
1.0 as first built started in HYBRID without a saved list and watched the PMR channels only: the TETRA stations were found only when the owner pressed BACK long. The owner (2026-11-12, 22:49): at the first start, when the file with the uplink channels is not there, the calibration and the scan should run by themselves; when the file is there, there is no point.

**Symptoms & Logs**
Before: `v1.0.0 start: 0 uplinks loaded, mode HYBRID`, `Calibration (quick) started: N progress units`, then `UL:0` and only PMR channels on the radar until BACK long. After: `v1.0.0 start: 0 uplinks loaded, mode HYBRID, no usable uplink list: full calibration (discovery)`, `Calibration (full) started: N progress units`, the progress bar to 100 % with the sonar, `Discovery added N uplinks, config saved` near a site, then `Mode: HYBRID` with `UL:N`. With a list: `v1.0.0 start: N uplinks loaded, mode HYBRID, quick calibration` and no discovery.

**Root Cause**
`vp_app_alloc()` queued the same start-up request in every case, `app->calibrate_request = CalibrateQuick;`. The quick calibration measures the noise floors only (every 4th downlink, every 10th uplink, all 16 PMR channels); the discovery belongs to the full calibration (`vp_calibration_run(app, &params, true)` calls `calibration_discover()`). With SCAN_DL removed in the same release (Q62), nothing else could find a station without a key.

**Code Solution**
```c
// app/vp_app.c, vp_app_alloc(): the list is loaded before the radio thread exists, so the choice needs no lock and no new state
const bool loaded = vp_storage_load_config(&app->freq_list);
const bool have_list = loaded && (app->freq_list.count > 0U);
// ...
// The noise floor is measured before alerting; without a list the discovery comes with it (nothing to watch otherwise).
app->calibrate_request = have_list ? CalibrateQuick : CalibrateFull;
```
"Usable" is the test the start already made: a missing file, a file without an uplink, and `uplink.cfg` and `uplink.cfg.tmp` both unreadable all give `have_list == false` (a recovered `uplink.cfg.tmp` is a list). The full calibration is the one of BACK long, unchanged: the 200 downlinks, the re-measurement of every candidate, the uplink of each confirmed carrier added and the list saved once at the end (only when something was added), then the 200 uplinks and the 16 PMR channels for the noise floors. While it runs the keys behave as in every calibration: BACK short leaves the app at once, the others wait for its end. A discovery that finds nothing writes nothing, so the next start looks again.

**Verification & Debugging Loop**
`fresh_start`: no file and two carriers on the downlink grid; the start-up calibration must be the full one (the log), last about 16 s (8 to 40 s accepted), save exactly the two uplinks and leave the radar in HYBRID with `UL:2`, with no key pressed. `existing_list`: a saved list; the start-up run must be the quick one and no discovery may run. The mutation rows `start-no-auto-discovery` and `start-discovery-with-list` put each wrong choice back and must be caught by these two scenarios (they run in `tests/run_mutation_controls.py sim`, one step of `tests/run_release_checks.py`). On the device: TECHNICAL_GAPS checklist item 37.
```bash
set -o pipefail
out=$(SIM_SCENARIO=fresh_start,existing_list MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL: the start-up discovery scenarios"; exit 1; }
printf '%s\n' "$out" | grep -E "^== (fresh_start|existing_list)|start-up calibration with discovery took|   -> |scenarios, "
grep -c "app->calibrate_request = have_list ? CalibrateQuick : CalibrateFull;" law_enforcement_sniffer/app/vp_app.c
```

---

### Q64. 1.0: the motion probe could start before the start-up probe of the radio was over

**Problem**
The start-up runs two risky probes: the external CC1101 on the GPIO header (radio worker) and the accelerometer on the external I2C bus (motion worker). Since 0.9.1 the rule is one at a time, so that a crash inside one of them is blamed on that one and safe mode switches off only that probe. The radio worker released the motion worker too early, inside its own probe.

**Symptoms & Logs**
The PC3 run of the 1.0 verification (`dist/verification/sim_ext_pc3.log` of that run): `FAIL line 345: trace_in_order(trace_a, order, ...) -- the stages must be in the trace in order (missing or out of order: 'MOTION P1: before the external I2C bus is acquired')`, in `trace_clean_run`, once. The same scenario passed in the ASan, TSan and PA4 runs of the same chain and in every earlier release run. In such a trace `MOTION P1` stands before `RADIO 01: the radio is decided`; with the internal chip it could even stand before `RADIO P9` (the preset load).

**Root Cause**
`publish_radio()` in `platform/vp_radio_hal.c` set `app->radio_ready = true` together with `active_radio`, in the middle of `vp_radio_hal_init()`. After it the radio worker still loads the preset of the internal chip, logs its decision, writes a stack watermark, closes its operation (`vp_diag_leave(VpOpRadioProbe)`) and writes `RADIO 01`. The motion worker polls `radio_ready` every `MOTION_START_POLL_MS` (10 ms); a poll inside that window starts the I2C probe (`vp_diag_enter(VpOpMotionProbe)`, `MOTION P1`) while the radio operation is still open. On a device, a crash in that window leaves a breadcrumb with both operations active, and `vp_breadcrumb_recover()` quarantines every operation that was active: a fault of the I2C probe would also switch off the external CC1101 until `lastrun.txt` is deleted.

**Code Solution**
```c
// platform/vp_radio_hal.c: the HAL publishes which radio measures, nothing more
static void publish_radio(VineApp* app, VpRadioSource source, uint8_t version) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->active_radio = source;
    app->ext_chip_version = version;
    furi_mutex_release(app->state_lock);
}

// workers/vp_radio_worker.c, worker_start_radio(): released only when the probe is over and recorded
    vp_radio_hal_init(app, probe);
    vp_diag_log_stack("after the radio HAL init");
    if(probe) vp_diag_leave(VpOpRadioProbe);
    vp_diag_stage("RADIO 01: the radio is decided");
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->radio_ready = true;
    furi_mutex_release(app->state_lock);
```
In 1.0 the motion worker still gave up after `MOTION_START_WAIT_MS` (3 s) and probed anyway; since 1.1 it waits without a time limit (Q68).

**2.0 update.** the motion probe is gone (request B, Q85); `radio_ready` now holds the GPS back (it shares the 5 V the probe decides). This entry is the record of 1.0 – 2.0 beta.

**Verification & Debugging Loop**
A race that shows once in many runs is no test, so the scenario makes the window certain: `sim_log_stall_needle` / `sim_log_stall_ms` (tests/sim/sim.h) hold the thread that logs a given line still for a while. `trace_clean_run` holds the radio worker for 300 ms right after `Radio: external CC1101`, which is logged before the probe operation is closed. With the old code the motion worker, polling every 10 ms, probes inside that pause and `MOTION P1` comes before `RADIO 01` in every run; with the fix it waits. The mutation row `radio-ready-early` puts the early publication back and must be caught.
```bash
# [manual] the motion probe was removed in 2.0 (Q85); the block ran up to the 2.0 beta
set -o pipefail
out=$(SIM_SCENARIO=trace_clean_run MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL: trace_clean_run"; exit 1; }
printf '%s\n' "$out" | grep -E "^== trace_clean_run|   -> |scenarios, "
test "$(grep -c 'app->radio_ready = true;' law_enforcement_sniffer/platform/vp_radio_hal.c)" = "0" || echo "FAIL: radio_ready is published inside the HAL again"
grep -n "app->radio_ready = true;" law_enforcement_sniffer/workers/vp_radio_worker.c
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" MUT_ONLY=radio-ready-early python3 -I tests/run_mutation_controls.py sim | tail -n 2
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
[ -z "$(ls law_enforcement_sniffer/workers/vp_motion.c law_enforcement_sniffer/core/vp_shake.c law_enforcement_sniffer/images/s_shake.png 2>/dev/null)" ] && echo "PASS the motion worker and the shake detector are gone" || echo "FAIL a motion file is still there"
! grep -rq "furi_hal_i2c_" law_enforcement_sniffer && echo "PASS no I2C call in the app" || echo "FAIL an I2C call is left"
```

---

### Q65. 1.1: the external module gets the 5 V of the header, and GDO2 the firmware's receive level

**Problem**
Two things that the firmware's own Sub-GHz app does for an external CC1101 and 1.0 did not: it switches on the 5 V of pin 1 of the GPIO header (OTG) before it looks for the module, and its driver drives the module's GDO2 high while receiving. The owner's rule of 2026-11-17: switch the 5 V on only when neither a request to the power service nor the rail itself has it on, and switch it off only when the app switched it on. The trace of 0.9.2 from the owner's Flipper (2026-11-12) says that neither wiring answered the probe; whether a module was fitted and how it was powered then is not known.

**Symptoms & Logs**
1.0 with a module that is fed from pin 1: `RADIO: before the external SPI probe`, the probe lines `RADIO P1` ... `P4` for PA4 and again for PC3, then `Radio: internal CC1101 (no external module answered)` and `Antena` = `Interna`; nothing says that the header had no power. 1.1: `RADIO P0: before the 5 V of the GPIO header is switched on`, `External module: 5 V on the GPIO header switched on for the probe` (or `was already on`), then the probe; when nothing answers the 5 V is off again before `Radio: internal CC1101 ...`.

**Root Cause**
Pin 1 of the header carries 5 V only while the boost converter runs in OTG mode, which the firmware switches on when an app or the owner asks for it (`power_enable_otg()`, the GPIO app's "5V on GPIO"). Many CC1101 boards take their supply from that pin through their own 3.3 V regulator. The firmware's Sub-GHz app knows it: `subghz_txrx_radio_device_is_external_connected()` switches the 5 V on before `subghz_devices_is_connect()` and off again when it had been off, and keeps it on while it uses the module. 1.0 probed without it, so such a module had no supply and could not answer. GDO2: the firmware's `cc1101_ext` driver writes `IOCFG2 = HW | INV` (a constant 1) before RX and high impedance in IDLE and sleep, and its comment names the line `!TX/RX`; 1.0 left it in high impedance while receiving, an undefined level for a module that switches its RF path or an amplifier with it.

**Code Solution**
```c
// platform/vp_radio_hal.c
static void ext_power_on(void) {
    Power* power = furi_record_open(RECORD_POWER);
    // Foreign: asked of the power service by the owner or another app, or switched on in the charger by a program that called
    // the HAL directly. core/vp_cc1101.c: vp_power_switch_is_ours(requested, rail_on) = !requested && !rail_on
    hal.power_ours = vp_power_switch_is_ours(power_is_otg_enabled(power), furi_hal_power_is_otg_enabled());
    if(hal.power_ours) power_enable_otg(power, true);
    furi_record_close(RECORD_POWER);
    if(hal.power_ours) furi_delay_ms(EXT_POWER_SETTLE_MS); // the boost converter and the regulator of the module ramp up
    FURI_LOG_I(TAG, "External module: 5 V on the GPIO header %s", hal.power_ours ? "switched on for the probe" : "was already on");
}
static void ext_power_off(void) {
    if(!hal.power_ours) return; // a 5 V that the owner or another app switched on stays on
    Power* power = furi_record_open(RECORD_POWER);
    power_enable_otg(power, false);
    furi_record_close(RECORD_POWER);
    hal.power_ours = false;
}
// vp_radio_hal_init(): "RADIO P0", ext_power_on(), the probe; nothing answered: ext_power_off(), then the internal chip.
// vp_radio_hal_deinit() and vp_radio_hal_fail_over() (Q66): ext_power_off() after the pins are given back.
// ext_bring_up(): GDO2 = constant 1, the receive level of the firmware's driver
vp_cc1101_spi_write_reg(spi, VP_CC1101_REG_IOCFG2, VP_CC1101_IOCFG_HW0 | VP_CC1101_IOCFG_INV)
// ext_power_down(): IDLE, then IOCFG2 = high impedance, then SPWD
```
Two questions decide whose 5 V it is: `power_is_otg_enabled()` returns what was asked of the power service (the owner's "5V on GPIO", another app), and `furi_hal_power_is_otg_enabled()` reads the charger's OTG output itself, which a program may have switched on through the HAL without telling the service (the first version of 1.1 asked the service only, so such a rail would have been counted as off, "switched on" again and switched off at the exit under that program). Only when both say no does the app switch it, through the service, and only then does it switch it off. `power_enable_otg()` returns when the power service has done it (an API lock). The 50 ms of `EXT_POWER_SETTLE_MS` are a design value, not a measurement. The SPI primitives moved to `platform/vp_cc1101_spi.c` in the same release, because the HAL would have passed 400 lines; nothing in them changed but a comment about the ready wait (the firmware waits up to 250 ms for a chip to be ready, this app 5 ms).

**Verification & Debugging Loop**
The simulator has a power service (`sim_otg_on` and counters of every switch), and a modelled module with `needs_5v` answers only while the 5 V is on. `ext_needs_5v`: found, the 5 V stays on while it measures, GDO2 high, the 5 V off after Back. `ext_power_already_on` runs twice, with the service's request on and with the rail on without a request: either way the 5 V stays on and is never switched. `ext_absent`: on once, off once. The logic test of `vp_power_switch_is_ours()` covers the four cases. The mutation rows `hal-no-5v`, `hal-5v-left-on-absent`, `hal-5v-left-on-exit`, `hal-5v-foreign-switched-off`, `hal-5v-rail-ignored`, `hal-gdo2-floating` and `hal-gdo2-floating-static` put each mistake back and must be caught. On the device: TECHNICAL_GAPS checklist item 39.
```bash
# [manual] record of the version it was written for: the 5 V of the header is shared with the GPS since 2.0 (platform/vp_power.c); held by the scenarios ext_needs_5v, ext_power_already_on, gps_shares_5v
set -o pipefail
out=$(SIM_SCENARIO=ext_needs_5v,ext_power_already_on,ext_absent MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL: the 5 V scenarios"; exit 1; }
printf '%s\n' "$out" | grep -E "^== (ext_needs_5v|ext_power_already_on|ext_absent)|   -> |scenarios, "
grep -q "hal.power_ours = vp_power_switch_is_ours(power_is_otg_enabled(power), furi_hal_power_is_otg_enabled());" law_enforcement_sniffer/platform/vp_radio_hal.c && grep -q "if(hal.power_ours) power_enable_otg(power, true);" law_enforcement_sniffer/platform/vp_radio_hal.c && echo "PASS the 5 V is switched on only when neither the service nor the rail has it on" || echo "FAIL the 5 V switch-on"
python3 -I tests/probe_pure.py 'CHECK(vp_power_switch_is_ours(false, false)); CHECK(!vp_power_switch_is_ours(true, false)); CHECK(!vp_power_switch_is_ours(false, true)); CHECK(!vp_power_switch_is_ours(true, true));' && echo "PASS the rule of the owner (four cases)" || echo "FAIL the rule of the 5 V"
grep -q "VP_CC1101_REG_IOCFG2, VP_CC1101_IOCFG_HW0 | VP_CC1101_IOCFG_INV" law_enforcement_sniffer/platform/vp_radio_hal.c && echo "PASS GDO2 is driven high in receive" || echo "FAIL GDO2"
M="${MOM:-/root/Momentum-Firmware}"; T="$M/applications/main/subghz/helpers/subghz_txrx.c"; D="$M/applications/drivers/subghz/cc1101_ext/cc1101_ext.c"
[ -f "$T" ] && [ -f "$D" ] || { echo "SKIP (no Momentum checkout at $M)"; exit 0; }
grep -A 8 'subghz_txrx_radio_device_is_external_connected(SubGhzTxRx\* instance' "$T" | grep -q 'subghz_txrx_radio_device_power_on(instance);' && echo "PASS the firmware's Sub-GHz app switches the 5 V on before it looks for the module" || echo "FAIL the firmware no longer powers the module for the check"
grep -q 'Go GDO2 (!TX/RX) to high (RX state)' "$D" && echo "PASS the firmware's driver drives GDO2 high in RX" || echo "FAIL the firmware's GDO2 handling changed"
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
out=$(SIM_SCENARIO=ext_needs_5v,ext_power_already_on,gps_shares_5v MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL the 5 V of the header, shared by the module and the GPS"; exit 1; }
printf '%s\n' "$out" | grep -E "scenarios, " && echo "PASS the 5 V of the header, shared by the module and the GPS"
```

---

### Q66. 1.1: a module lost for good is replaced by the internal chip, and an IDLE answer is no proof of life

**Problem**
Task 3 of the audit of 2026-11-13: when the external module loses its contact on the road, 1.0 logged one error line and then measured nothing ("no measurement", -127 dBm) until the module answered again, for the rest of the run if it never did. The audit asked for a switch to the internal chip after 5 SPI errors in a row.

**Symptoms & Logs**
1.0, module pulled: `External CC1101: RX failed (no further access errors are logged)`, then silence; the radar shows -127 dBm on every channel and no alert ever comes. The first simulation run of the 1.1 failover showed a second problem: in `ext_lost_fails_over` the check "the failover must come after EXT_LOST_MS" failed with no failover at all 9.5 s after the module went silent: a module that answers zeros (as a module without power does) was never declared lost. 1.1, module pulled for good: after about 5 s `External CC1101 lost: N accesses in a row failed, none worked for 5000 ms or more; the internal CC1101 measures from now on` (N is at least 5), the trace line `RADIO 02: the external CC1101 was lost, the internal one measures from now on`, `Calibration (quick) started`, the row "Antena" reads `Interna`, alerts come from the internal chip.

**Root Cause**
Two separate causes. (1) The design of 0.9.0 chose the radio once, at the start, with no switching while the app ran (Q48). (2) The rule "how do I know the module is alive" must use an answer that a dead module cannot give. A CC1101 answers every access with its status byte; a module without power holds SO at 0 V, so every byte reads 0x00, and 0x00 is a valid status: "chip ready, state IDLE". An `idle()` that waits for IDLE therefore succeeds on a dead module, and a rule that counts it as a sign of life resets the failure counter at every channel: the loss is never declared. The audit's rule (5 errors in a row, nothing else) has the opposite problem: a contact that flickers for a moment on the road would drop a module that works.

**Code Solution**
```c
// core/vp_cc1101.c: pure, wrap-safe, tested at both boundaries and across the tick wrap
bool vp_cc1101_link_lost(uint32_t failed_in_row, uint32_t min_failures, uint32_t now_tick, uint32_t last_ok_tick, uint32_t lost_ticks) {
    return (failed_in_row >= min_failures) && ((uint32_t)(now_tick - last_ok_tick) >= lost_ticks);
}
// platform/vp_radio_hal.c: only an answer that a live chip alone can give is a proof of life
//   rx(): the status reached RX -> ext_alive();  get_rssi(): the status says RX -> ext_alive();  idle(): a success proves nothing
bool vp_radio_hal_fail_over(VineApp* app) {
    if((app->active_radio != VpRadioExternal) || (hal.spi == NULL)) return false;
    const uint32_t now = furi_get_tick();
    if(!vp_cc1101_link_lost(hal.failed_in_row, EXT_LOST_MIN_FAILURES, now, hal.last_ok_tick, furi_ms_to_ticks(EXT_LOST_MS))) return false;
    FURI_LOG_E(TAG, "External CC1101 lost: ...");
    const Wiring wiring = {hal.spi, hal.other_cs, ""};
    wiring_release(&wiring); // no power-down strobe: the chip does not answer
    ext_power_off();         // Q65
    memset(&hal, 0, sizeof(hal));
    publish_radio(app, VpRadioInternal, app->ext_chip_version);
    internal_bring_up();
    return true;
}
// workers/vp_radio_worker.c: asked first in every pass; the internal chip gets its own floors before it alerts
static bool worker_fail_over(VineApp* app) {
    if(!vp_radio_hal_fail_over(app)) return false;
    const uint32_t elapsed = furi_get_tick() - app->session_start_tick;
    app->ext_lost_ms = (elapsed != 0U) ? elapsed : 1U; // 0 means "never"
    vp_diag_stage("RADIO 02: the external CC1101 was lost, the internal one measures from now on");
    worker_requeue_calibration(app, CalibrateQuick);
    return true;
}
```
`EXT_LOST_MIN_FAILURES` = 5 and `EXT_LOST_MS` = 5000 are design values (`core/vp_config.h`). The report of a session with a failover carries one more line, right after the antenna line: `- **Modul extern pierdut:** după HH:MM:SS de sesiune nu a mai răspuns; de atunci a măsurat radioul intern, cu alt nivel de zgomot (nivelurile de dinainte și de după nu se compară)`. The antenna line names the internal chip, the one that measured last. The failover happens once per run; the module is probed again at the next start. The HAL logs two error lines at most: the first failed access and the loss.

**Verification & Debugging Loop**
`ext_lost_fails_over`: a module that needs the 5 V is killed (it reads zeros); no failover before `EXT_LOST_MS - 1500` ms, the failover within 3 s after `EXT_LOST_MS`, a quick calibration, the pins and the 5 V given back, the internal chip alerts, the row and the report (checked again by `tests/check_report_md.py`, independently) say so, the trace has `RADIO 02`. `ext_dies_mid_run` (2.8 s of silence) and `ext_bus_flapping` (a loose wire) must keep the module. The mutation rows `failover-*` (never, IDLE as a proof of life, the first failure, the clock only, no wrap safety, no calibration, the 5 V left on, the time not recorded) and `report-lost-line-*` must be caught. On the device: checklist item 40.
```bash
set -o pipefail
out=$(SIM_SCENARIO=ext_lost_fails_over,ext_dies_mid_run,ext_bus_flapping MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL: the failover scenarios"; exit 1; }
printf '%s\n' "$out" | grep -E "^== (ext_lost_fails_over|ext_dies_mid_run|ext_bus_flapping)|   -> |scenarios, "
python3 -I - <<'EOF'
import re
hal = open('law_enforcement_sniffer/platform/vp_radio_hal.c', encoding='utf-8').read()
def body(sig):
    start = hal.index(sig); depth = 0
    for i in range(hal.index('{', start), len(hal)):
        depth += {'{': 1, '}': -1}.get(hal[i], 0)
        if depth == 0:
            return hal[start:i + 1]
idle, rx, rssi = body('void vp_radio_hal_idle('), body('void vp_radio_hal_rx('), body('float vp_radio_hal_get_rssi(')
print('PASS' if 'ext_alive()' not in idle and 'ext_alive()' in rx and 'ext_alive()' in rssi else 'FAIL', 'only an RX status proves the module alive (an IDLE answer can come from a module without power)')
lost = open('law_enforcement_sniffer/core/vp_cc1101.c', encoding='utf-8').read()
print('PASS' if '(failed_in_row >= min_failures) && ((uint32_t)(now_tick - last_ok_tick) >= lost_ticks)' in lost else 'FAIL', 'the loss needs both the failures and the time, wrap-safe')
EOF
```

---

### Q67. 1.1: safe mode is cleared from the settings, and the record of the running operations stays

**Problem**
Task 6 of the audit of 2026-11-13: after a crash the switched-off features stayed off until the owner deleted `lastrun.txt` with the file manager or the CLI; in the field that means leaving the app.

**Symptoms & Logs**
`The previous run did not finish (in flight: radio probe)`, `Safe mode, switched off: radio probe, siren` at start, `RADIO: the external CC1101 probe is skipped (safe mode after a crash)`, a silent siren with `the siren sound is off (safe mode after a crash)`. 1.1: the settings row "Safe mode" reads `On`; OK on it: `Off`, the trace line `SAFE MODE: cleared from the settings (lastrun.txt rewritten)`, and `lastrun.txt` reads `VP1 a=00 q=00 l=00 c=0` while nothing risky runs.

**Root Cause**
There was no way to clear the quarantine from inside the app, by design up to 1.0 (one screen less that could crash, TECHNICAL_GAPS 3.18). The audit's patch deletes `lastrun.txt`; that also drops the bits of the operations that are running now (`a=`), so a crash later in the same run would no longer be recorded.

**Code Solution**
```c
// core/vp_safemode.c: pure; the running operations stay
VpBreadcrumb vp_breadcrumb_cleared(VpBreadcrumb crumb) {
    crumb.quarantine = 0U;
    crumb.last_crash = 0U;
    crumb.crashes = 0U;
    return crumb;
}
// platform/vp_diag.c: under the leaf mutex, one write, one trace line
void vp_diag_clear_safe_mode(void) {
    if(!diag.open) return;
    furi_mutex_acquire(diag.lock, FuriWaitForever);
    diag.crumb = vp_breadcrumb_cleared(diag.crumb);
    diag_write(&diag.crumb);
    trace_line("SAFE MODE: cleared from the settings (lastrun.txt rewritten)");
    furi_mutex_release(diag.lock);
}
// ui/vp_view_settings.c: a row with one value; settings_sync() shows On / Off, OK clears it (after state_lock is released)
if(clear_safe_mode && vp_diag_safe_mode()) {
    vp_diag_clear_safe_mode();
    settings_set_row_text(app, SettingsItemSafeMode, "Off");
}
```
The siren and the export ask `vp_diag_quarantined()` each time they run, so they work again at once; the two probes run once per start, so they come back at the next start. The write happens on the main thread, inside the enter callback of the list (whose model lock the list holds): one line of about 24 bytes, the same kind of write the "Debug trace" row makes; the diagnostics mutex stays a leaf.

**Verification & Debugging Loop**
`safe_mode_reset`: a breadcrumb `VP1 a=00 q=0A l=08 c=2` (the probe and the siren off); the probe is skipped; the row reads `On` (`Da` on the Romanian screens since 1.1); OK makes it `Off` and the file `VP1 a=00 q=00 l=00 c=0` at once, with the trace line; OK on `Off` does nothing; an extreme carrier sounds the siren again in the same run; the next start probes the module. The logic test checks `vp_breadcrumb_cleared()` (`tests/test_safemode.inc`); the mutation rows `safe-mode-row-does-nothing` and `safe-mode-clear-keeps-quarantine` must be caught. On the device: checklist item 41.
```bash
# [manual] record of the version it was written for: the table of the settings rows and the texts moved in 2.0 (core/vp_settings_rows.c, the language packs); held by the scenario safe_mode_reset (it passes in this block)
set -o pipefail
out=$(SIM_SCENARIO=safe_mode_reset MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL: safe_mode_reset"; exit 1; }
printf '%s\n' "$out" | grep -E "^== safe_mode_reset|   -> |scenarios, "
grep -q '\[SettingsItemSafeMode\] = {1, NULL}' law_enforcement_sniffer/ui/vp_view_settings.c && grep -q '\[VpStrRowSafeMode\] = {"Mod sigur", "Safe Mode"}' law_enforcement_sniffer/core/vp_lang.c && echo "PASS the Safe mode row (one value, OK clears it; Mod sigur / Safe Mode since 1.1)" || echo "FAIL the Safe mode row"
grep -A 5 'VpBreadcrumb vp_breadcrumb_cleared(VpBreadcrumb crumb)' law_enforcement_sniffer/core/vp_safemode.c | grep -q 'crumb.active' && echo "FAIL the clear touches the running operations" || echo "PASS the running operations are kept"
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
out=$(SIM_SCENARIO=safe_mode_reset MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL safe mode cleared from the settings (scenario safe_mode_reset)"; exit 1; }
printf '%s\n' "$out" | grep -E "scenarios, " && echo "PASS safe mode cleared from the settings (scenario safe_mode_reset)"
```

---

### Q68. 1.1: an alert ends the splash, and the motion probe waits for the radio probe as long as it takes

**Problem**
Task 4 of the audit of 2026-11-13: (a) the motion worker gave up waiting for the radio probe after 3 s and probed the I2C bus anyway ("probing I2C anyway"); (b) an alert that comes while the splash is on the screen; the audit asked to hold the alerts back until the splash is over.

**Symptoms & Logs**
(a) 1.0 with a radio probe longer than 3 s: `MOTION: the radio worker did not finish within 3000 ms, probing I2C anyway`, and in the trace `MOTION P1` before `RADIO 01`; a crash there leaves both operations in `a=` and safe mode switches both features off. In 1.1 the 5 V settle of Q65 makes the probe 50 ms longer, and a module that answers late makes it longer still. (b) 1.0: an alert during the first 2.9 s vibrates and blinks while the picture stays on the screen; the banner is seen only when the splash ends.

**Root Cause**
(a) `MOTION_START_WAIT_MS` was a time limit on a wait whose only purpose is to keep the two risky probes apart (TECHNICAL_GAPS 3.18): a limit defeats the purpose exactly when the radio probe is slow. (b) `vp_splash_done()` knew the time and the keys only. Holding the alerts back, as the audit proposed, would hide a real detection for up to 2.9 s; the screen should give way instead.

**Code Solution**
```c
// workers/vp_motion.c: no time limit; the wait ends when the radio is ready or the app stops
static bool motion_wait_for_radio(VineApp* app) {
    while(true) {
        furi_mutex_acquire(app->state_lock, FuriWaitForever);
        const bool ready = app->radio_ready;
        const bool running = app->app_running;
        furi_mutex_release(app->state_lock);
        if(ready) return true;
        if(!running) return false;
        furi_delay_ms(MOTION_START_POLL_MS);
    }
}
// core/vp_present.c: an alert ends the splash at once
if(alert_active || vp_ticks_elapsed(now, start, max_ticks)) return true;
return key_pressed && vp_ticks_elapsed(now, start, guard_ticks);
// app/vp_app.c, the 10 Hz tick
vp_splash_tick(app, vp_state_alert_active(app));
```
The audit's event flag (`FuriEventFlag` with RADIO_READY | EXIT) would carry the same two facts that `radio_ready` and `app_running` carry under `state_lock`; the flag is set by the radio worker after `RADIO 01` (Q64), so nothing new was needed but the end of the time limit. At a normal start an alert during the splash is rare: the start-up calibration runs behind the picture and no channel is judged before it ends.

**2.0 update.** the splash and the motion probe are gone (request B, Q85). This entry is the record of 1.1 – 2.0 beta.

**Verification & Debugging Loop**
`motion_waits_for_slow_radio` holds the radio worker for 3.5 s right after it switched the 5 V on (inside its probe operation): the trace must show the radio probe ended and `RADIO 01` before `OPERATION starts: motion probe` and `MOTION P1`, and no line may say `probing I2C anyway`. `splash_alert` raises an alert while the splash is shown and requires the radar at once. Logic tests of `vp_splash_done()` with the alert flag. The mutation rows `motion-wait-bounded`, `splash-alert-ignored` and `splash-alert-not-passed` must be caught. On the device: checklist item 42.
```bash
# [manual] the splash and the motion probe were removed in 2.0 (Q85); the block ran up to the 2.0 beta
set -o pipefail
out=$(SIM_SCENARIO=motion_waits_for_slow_radio,splash_alert MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL: the start-up order and the splash alert"; exit 1; }
printf '%s\n' "$out" | grep -E "^== (motion_waits_for_slow_radio|splash_alert)|   -> |scenarios, "
grep -rq "MOTION_START_WAIT_MS\|probing I2C anyway" law_enforcement_sniffer && echo "FAIL the time limit of the motion wait is back" || echo "PASS no time limit on the motion wait"
grep -q "vp_splash_tick(app, vp_state_alert_active(app));" law_enforcement_sniffer/app/vp_app.c && echo "PASS the tick passes the alert state to the splash" || echo "FAIL the splash does not see the alert"
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
[ -z "$(ls law_enforcement_sniffer/workers/vp_motion.c law_enforcement_sniffer/core/vp_shake.c law_enforcement_sniffer/images/s_shake.png 2>/dev/null)" ] && echo "PASS the motion worker and the shake detector are gone" || echo "FAIL a motion file is still there"
! grep -rq "furi_hal_i2c_" law_enforcement_sniffer && echo "PASS no I2C call in the app" || echo "FAIL an I2C call is left"
! grep -q "ViewIdSplash" law_enforcement_sniffer/app/vp_app.c && echo "PASS no splash view" || echo "FAIL the splash view is still registered"
```

---

### Q71. 1.1: the RO/EN switch and settings.cfg: the list changes at once, the card is written by the radio worker, a damaged file never stops the app

**Problem**
The owner's request of 2026-11-17 (15:09): a settings entry "RO/EN" with a two-position switch, Romanian on the left and English on the right, and the choice must survive a restart. The siren tone (Q73) is a second choice of the same kind. Up to 1.0 no setting survived a restart; the only file the app wrote at the owner's request was the uplink list, from the radio worker.

**Symptoms & Logs**
What the obvious implementation gets wrong: writing the file in the change callback of the row runs on the main thread **inside the lock of the list** (the firmware calls a change callback with the model of the `VariableItemList` locked), so the GUI thread that wants to draw the list waits for an SD card write, and a slow or failing card freezes the screen; a list that relabels only the row that changed shows two languages at once; one damaged byte in a hand-edited file must not cost the start. The log lines of 1.1: `Preferences: language ro, siren tone classic (defaults)` at a start without the file, `settings.cfg saved: language en, siren tone orga` after a change, `settings.cfg: 2 accepted, 1 skipped` for a file with an unknown line, `settings.cfg unusable: recovered from settings.cfg.tmp (moved back to settings.cfg)`, `settings.cfg NOT saved: the choice holds until the app is left`.

**Root Cause**
A setting that survives a restart needs a file, and the file must be written by the thread that already owns the card writes (the radio worker, Q13 and Q29), never by a callback that holds a lock of the firmware.

**Code Solution**
```c
// ui/vp_view_settings.c: the row is a switch with two values, RO (index 0, the left end) and EN (index 1, the right end)
[SettingsItemLanguage] = {VpLanguageCount, settings_language_changed},
static void settings_language_changed(VariableItem* item) {
    VineApp* app = variable_item_get_context(item);
    vp_state_set_language(app, vp_language_from_index(variable_item_get_current_value_index(item)));
    settings_sync(app); // every row in the new language; the lock of the list is recursive and already held here
}
// platform/vp_state.c: the change only asks for a save
if(app->prefs.language != language) {
    app->prefs.language = language;
    app->prefs_save_request = true;
}
// workers/vp_radio_worker.c: the radio worker writes it, also when the change came right before Back
if(snap.save_prefs) (void)vp_storage_save_prefs(&snap.prefs);
if(!snap.running) break;
// platform/vp_storage.c: the same transaction as uplink.cfg (Q29): settings.cfg.tmp, sync, rename
ok = storage_replace_file(storage, PREFS_TEMP_PATH, PREFS_FULL_PATH, buffer, length);
```
The file is `/ext/apps_data/law_enforcement_sniffer/settings.cfg`, three lines (`VPS1`, `language=ro`, `siren_tone=classic`), separate from `uplink.cfg`, so "Clear uplink list" keeps the language. `core/vp_prefs.c` reads it tolerantly: a missing file or one without the `VPS1` line gives the defaults (Romanian, the classic tone); an unknown key, an unknown value or a line that is not `key=value` is skipped and counted; a later line of the same key wins; `#` comments, CR LF and a missing last newline are accepted; a file larger than 256 bytes is ignored. It is loaded before the first view is built, so the settings list is built and the radar draws its first frame in the chosen language. Nothing is written while nothing changes (the first start leaves no file). A save that fails costs only the persistence: the choice holds for the session and the next start finds the old file.

**Verification & Debugging Loop**
`lang_switch_persist` switches RO -> EN on the row, checks that every screen follows, that `settings.cfg` holds the new choice, that a restart brings it back and that "Clear uplink list" keeps the file; `prefs_damaged` starts on a damaged, cut, partly understood file and on a missing file with a usable `settings.cfg.tmp`; `prefs_save_fails` makes the card refuse the write. `test_lang.inc` writes and reads back every combination and feeds the parser garbage. The mutation rows `lang-switch-not-saved`, `lang-relabel-missing`, `prefs-saved-after-exit-test`, `prefs-magic-ignored` and `prefs-tmp-not-recovered` must be caught. On the device: TECHNICAL_GAPS checklist item 44.
```bash
# [manual] record of the version it was written for: the code this block greps changed in 2.0 (settings.cfg and the language packs); held by the scenarios lang_switch_persist, prefs_damaged, prefs_save_fails
set -o pipefail
python3 -I - <<'EOF'
st = open('law_enforcement_sniffer/platform/vp_state.c', encoding='utf-8').read()
w = open('law_enforcement_sniffer/workers/vp_radio_worker.c', encoding='utf-8').read()
s = open('law_enforcement_sniffer/platform/vp_storage.c', encoding='utf-8').read()
v = open('law_enforcement_sniffer/ui/vp_view_settings.c', encoding='utf-8').read()
def ok(cond, what): print('PASS' if cond else 'FAIL', what)
f = st[st.index('void vp_state_set_language('):]; f = f[:f.index('\n}\n')]
ok('app->prefs_save_request = true;' in f and 'storage' not in f, 'a change only asks for a save (under state_lock): no card I/O in the callback of the list')
ok('storage_file' not in v and 'vp_storage_' not in v, 'the settings view never touches the card')
ok(w.index('if(snap.save_prefs) (void)vp_storage_save_prefs(&snap.prefs);') < w.index('if(!snap.running) break;'), 'the radio worker saves before it ends: a change made right before Back is kept')
ok('ok = storage_replace_file(storage, PREFS_TEMP_PATH, PREFS_FULL_PATH, buffer, length);' in s, 'settings.cfg is written like uplink.cfg: temporary file, sync, rename')
load = s[s.index('bool vp_storage_load_prefs('):]; load = load[:load.index('\n}\n')]
ok(load.index('PREFS_FULL_PATH') < load.index('PREFS_TEMP_PATH') and 'if(!ok) vp_prefs_default(prefs);' in load, 'settings.cfg first, the temporary copy only when it is unusable, the defaults when neither is')
EOF
M="${MOM:-/root/Momentum-Firmware}"
[ -d "$M/lib/u8g2" ] || { echo "SKIP (no Momentum checkout at $M)"; exit 0; }
out=$(SIM_SCENARIO=lang_switch_persist,prefs_damaged,prefs_save_fails MOMENTUM_DIR="$M" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL the RO/EN switch and settings.cfg"; exit 1; }
printf '%s\n' "$out" | grep -E "^== (lang_switch_persist|prefs_damaged|prefs_save_fails)|   -> |scenarios, "
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
out=$(SIM_SCENARIO=lang_switch_persist,prefs_damaged,prefs_save_fails MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL the language switch and settings.cfg"; exit 1; }
printf '%s\n' "$out" | grep -E "scenarios, " && echo "PASS the language switch and settings.cfg"
```
If the choice does not survive a restart on the device: read the CLI log of the start (`Preferences: ... (defaults)` means the file was not read; the line before it says why), then `settings.cfg` itself in `apps_data/law_enforcement_sniffer/` (qFlipper or a card reader).

---

### Q73. 1.1: the organ siren: a 10.1 s theme rendered in 5 ms frames, and a pause that follows the tone that played

**Problem**
The specification attached on 2026-11-17: a second siren tone, a short organ theme in D Hijaz (D Eb F# G A Bb C# D) at 95 BPM, with grace notes, glides, vibrato and articulated notes, playable on the Flipper's piezo, chosen in the settings; the owner left the default to the author (it stays the classic tone). The classic siren of 0.9.0 (Q46) lasts 1.2 s and the 30 s pause after it (Q36) was computed for that length.

**Symptoms & Logs**
What goes wrong when a second tone is added to the classic code: the pause of the classic tone (`SIREN_COOLDOWN_MS`, 31.3 s from the call) would let the next siren start 21 s after the end of a 10 s theme instead of 30 s; the buzzer thread renders in 10 ms frames, too coarse for 22 ms grace notes and 8 ms gates; a theme played legato on a piezo is one smeared tone (the articulation of an organ comes from the gaps). The log of 1.1 at start: `plays the orga tone (10112 ms of buzzer)`.

**Root Cause**
The length of the sound, its frame and its pause belonged to the one tone that existed, so they were constants; with two tones they are properties of the tone.

**Code Solution**
```c
// core/vp_siren.c: the score, 42 notes in four bars of 2528 ms (a quarter is 632 ms at 95 BPM), 10112 ms in all
{880.00f, 932.33f, 316, 18}, // A5, grace Bb5
{587.33f, 622.25f, 790, 22}, // D5, grace Eb5: the tonic, with vibrato
{587.33f, 622.25f, 1264, 0}, // D5, grace Eb5: the final cadence, held to the end
// a pure function of time, like the classic siren: the gate, the grace note, the glide, the vibrato
if(local_ms >= active_ms) return 0.0f; // the gate: the speaker is stopped so the next note attacks again
if((note->grace_hz > 0.0f) && (local_ms < VP_ORGA_GRACE_MS)) return note->grace_hz;          // 22 ms of the upper neighbour
if((note->grace_hz <= 0.0f) && (i > 0U) && (local_ms < VP_ORGA_GLIDE_MS)) { /* 18 ms from the note before */ }
if(local_ms > VP_ORGA_VIB_DELAY_MS) { /* +-1.15 % at 6.8 Hz, a 32-step sine table, no libm */ }
// the tone decides its length, its frame and its pause
uint32_t vp_siren_tone_cooldown_ms(VpSirenTone tone); // sequence + SIREN_END_SLACK_MS + ALERT_PAUSE_MS
uint32_t vp_siren_tone_frame_ms(VpSirenTone tone);    // SIREN_FRAME_MS (10 ms) or VP_ORGA_FRAME_MS (5 ms)
// workers/vp_radio_worker.c: the pause and the sound are decided together
app->last_siren_cooldown_ms = vp_siren_tone_cooldown_ms(siren_tone);
app->siren_tone_armed = siren_tone; // the buzzer plays the tone the pause was computed for
```
The siren rule itself is unchanged (an extremely strong TETRA uplink, not muted, not in stealth, Q35). A tone chosen while a siren plays changes the next siren, never the one that sounds (the buzzer plays the armed tone; the volume and MUTE still act at once). The row "Ton sirena" / "Siren Tone" previews the new tone at once: the first bar of the theme (2528 ms) or one whoop, silent when muted, in stealth or at volume Off; the volume row previews the chosen tone. The piezo is not an organ: what the specification calls the timbre (drawbars, a Leslie) cannot be made by one square-wave voice; the theme keeps what a single voice can carry: the notes, the rhythm, the ornaments and the articulation.

**Verification & Debugging Loop**
`test_orga.inc` walks every millisecond of the theme (the range D5..D6 widened by the vibrato, the 41 gates of 8-24 ms, the glides, the grace notes, the vibrato depth and rate, the loop, the preview, the tone frames at every level) and the pause rule. The simulator records every call to the speaker HAL: `siren_organ` plays the whole theme for an extremely strong uplink and checks that the second siren comes no earlier than 30 s after the end of the first one, `siren_organ_mute` stops it with MUTE within 250 ms, `siren_tone_preview` checks both previews, the silence when muted and the file. The mutation rows `organ-gate-ignored`, `organ-preview-whole-theme`, `organ-cooldown-classic` and `organ-tone-not-armed` must be caught. On the device: TECHNICAL_GAPS checklist item 45 (how it sounds on the piezo is not known).
```bash
set -o pipefail
# 2.1: the organ siren (the D Hijaz theme, the siren_tone key, the tone preview) is retired; the siren is the whoop siren at Off / Low / Mid / High
! grep -rq 'vp_siren_tone\|siren_tone_armed\|last_siren_cooldown_ms' law_enforcement_sniffer && echo "PASS no organ siren, tone or tone pause is left in the sources" || echo "FAIL the organ siren is still in the sources"
grep -q 'retired\[\] = {"remember_mode", "siren_tone"' law_enforcement_sniffer/core/vp_prefs.c && echo "PASS a siren_tone key of an older settings.cfg is read and dropped" || echo "FAIL siren_tone is not retired"
python3 -I tests/run_logic_tests.py 2>&1 | tail -n 1 | grep -E "^[0-9]+ checks, 0 failures$" && echo "PASS the logic tests (the whoop siren frames and the pause rule among them)" || echo "FAIL the logic tests"
M="${MOM:-/root/Momentum-Firmware}"
[ -d "$M/lib/u8g2" ] || { echo "SKIP (no Momentum checkout at $M)"; exit 0; }
out=$(SIM_SCENARIO=siren_extreme,siren_mute_mid,siren_volume MOMENTUM_DIR="$M" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL the siren"; exit 1; }
printf '%s\n' "$out" | grep -E "^== siren|   -> |scenarios, "
```

---

## [Agent-Tooling] — Compiler, Linter, CLI

### Q86. 2.0 (request B): the stage codes of trace.txt, and how to read a trace of 2.0

**Problem**
The stage lines ("BOOT A: allocating VineApp", "RADIO P3: before the first SPI read (VERSION)" …) cost about 2 KB of the image,
which lives in RAM. Request B asked for short codes, keeping the diagnostics and safe mode.

**Symptoms & Logs**
A trace of 2.0 (`trace.txt`, `last_trace.txt`, `crash_trace.txt`), one line per stage:
`[412 ms, heap 97616 B] RP3`. The last line of a crashed run names the step that did not finish.

**Root Cause**
The text only has to be readable next to the code that writes it; the card needs a unique tag. A macro that takes both keeps the
sentence in the source and compiles only the code.

**Code Solution**
```c
// platform/vp_diag.h
#define VP_BOOT(stage, text) vp_diag_stage("B" stage)
#define VP_STAGE(code, text) vp_diag_stage(code)
#define VP_STACK(code, text) vp_diag_log_stack(code)
```
| Code | Stage |
|---|---|
| `B00` `B01` `B99` `B100` `B101` | entry; before / after `vp_app_alloc`; the dispatcher returned; the app freed |
| `BA` … `BV` | the steps of `vp_app_alloc` (A allocating, D diagnostics, F / G the lists, I / J notifications, K / L / M the views, O dispatcher, P / Q GUI record, R / S attach and the radar shown, T / U the radio thread, V the sound timer) |
| `R00` `R01` `R02` | radio worker entry; the radio decided; the external CC1101 lost (the internal one measures) |
| `RP0` … `RP9`, `RPE` | the external probe: 5 V, SPI handle, chip select, first read before / after, reset strobe, preset, GDO0 self-test before / after, the internal chip's preset; `RPE` the probe starts |
| `G01` `G02` | the GPS started / stopped |
| `S00` `S01` `S10` `S11` `S12` + bytes | the free stack: main entry / after the allocation, radio entry / before / after the radio HAL init |
| `OP+ <op>` / `OP- <op>` | a recorded operation (start, radio probe, siren, session log, exit) starts / ends |
| `TRACE ON` / `TRACE OFF`, `SAFE 0`, `PREV CRASH`, `END` | the debug row, safe mode cleared, the previous run died, a clean end |

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I - <<'EOF'
import re
from pathlib import Path
src = {p.as_posix(): p.read_text() for p in Path('law_enforcement_sniffer').rglob('*.c')}
codes = [c for t in src.values() for c in re.findall(r'VP_(?:STAGE|STACK)\("(\w+)"', t)] + ['B' + c for t in src.values() for c in re.findall(r'VP_BOOT\("(\w+)"', t)]
table = Path('law_enforcement_sniffer/platform/vp_diag.h').read_text()
print('PASS' if len(codes) == len(set(codes)) else 'FAIL', '%d stage codes, each used once' % len(codes))
print('PASS' if all(c in table or c.startswith('B') or (re.fullmatch(r'RP\d', c) and 'RP0 .. RP9' in table) for c in codes) else 'FAIL', 'every code is in the table of platform/vp_diag.h')
print('PASS' if not re.search(r'vp_diag_stage\("(BOOT|RADIO|MOTION|BUZZER)', ''.join(src.values())) else 'FAIL', 'no long stage text is compiled')
EOF
```

---

### Q82. 2.0: finding the bytes when the image is over 74,000 B

**Problem**
`tests/verify_fap.py` refuses an image (`.text` + `.rodata` + `.data`) of 74,000 B or more: every byte is heap the app does not have.

**Symptoms & Logs**
`sections .text=… .rodata=… .data=0 bytes, image=74355` and `FAIL: the image the loader copies into RAM is 74355 B`.

**Root Cause**
Strings and tables count as much as code. The largest items are found on the ELF of the build, not guessed.

**Code Solution**
```bash
E=$MOM/build/f7-firmware-C/.extapps/law_enforcement_sniffer_d.elf
arm-none-eabi-nm --size-sort -S -t d "$E" | tail -40                     # the largest functions and tables
cd $MOM/build/f7-firmware-C/.extapps/law_enforcement_sniffer
find . -name "*.o" | xargs arm-none-eabi-size -t | sort -n | tail -20     # per object
for o in $(find . -name "*.o"); do arm-none-eabi-objcopy -O binary --only-section='.rodata*str1*' $o /tmp/s.bin; \
  tr '\0' '\n' < /tmp/s.bin | awk -v o=$o '{print length($0)"\t"o"\t"$0}'; done | sort -n | tail -30   # the longest literals
```
2.0 used it to find the 736 B pointer table of the texts (Q77) and the longest log lines.

**Verification & Debugging Loop**
```bash
# [manual] needs the build tree
python3 -I tests/verify_fap.py dist/law_enforcement_sniffer_2.3.0_api87.1.fap --expect-version 2.3.0 | grep -E "image|PASS: all"
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
out=$(MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/verify_fap.py dist/law_enforcement_sniffer_*_api87.1.fap 2>&1) || { printf '%s\n' "$out" | grep FAIL; exit 1; }
printf '%s\n' "$out" | grep -E "^sections|image the loader"
```

---

### Q83. 2.0: how the simulator models the internal chip's registers and the PLL

**Problem**
The VCO choice and the lock check of the internal chip go through SPI, which the 1.x simulator did not model for that chip.

**Symptoms & Logs**
Before 2.0: `furi_hal_spi_bus_handle_subghz` was an undefined symbol of the simulator; a scenario for a band change could only count the firmware's own calls, never a register write.

**Root Cause**
`tests/sim/sim_ext_radio.inc` knows a third bus handle, `furi_hal_spi_bus_handle_subghz`: the firmware initializes it (the app
must not), only single register accesses are allowed (a burst, a strobe or a status read aborts the run: the firmware does those),
writes only in IDLE and only to TEST0 / FSCAL2 (`other_writes` must stay 0). `sim_pll_locks()` is the PLL of both chips: the
calibration's own choice locks everywhere the app tunes, the forced high core never below 387 MHz, a scenario can make one
setting never lock (`pll_bad_core`) or fail the next calibrations (`pll_fail_next`); an RSSI read without a lock returns a strong
false level and is counted (`rssi_reads_unlocked` must stay 0). TI's rule is written out a second time in the model
(`sim_ti_high`), not taken from the app, so `tunes_off_rule` counts exactly the fallbacks.

**Code Solution**
`tests/sim/sim_ext_radio.inc` (the bus handle, the register model, `sim_pll_locks`), `tests/sim/sim_impl.c` (`sim_ti_high`), `tests/sim/scenarios_radio.inc` (the `vco_*` scenarios).

**Verification & Debugging Loop**
```bash
grep -q "furi_hal_spi_bus_handle_subghz" tests/sim/sim_ext_radio.inc && grep -q "static bool sim_ti_high" tests/sim/sim_impl.c && echo PASS || echo FAIL
# MOMENTUM_DIR=$MOM python3 -I tests/run_simulation.py asan   [manual: about 25 minutes]
```

---

### Q22. A function exists in the headers but the app cannot use it ("not exported")

**Problem**
A function that exists in the headers fails at link or load time because the firmware does not export it to apps.

**Symptoms & Logs**
Compiles, then fails to link or load with an unresolved-symbol error. In 0.3.2: `furi_hal_subghz_init()`,
`fminf()`, `fmaxf()`.

**Root Cause**
Apps may only call symbols listed with status `+` in `targets/f7/api_symbols.csv`:
```
Function,-,furi_hal_subghz_init,void,
Function,-,fminf,float,"float, float"
Function,-,fmaxf,float,"float, float"
Function,+,furi_hal_subghz_idle,void,
```
`-` means present in the firmware but not exported to external apps. The HAL is already initialized at boot, so
`furi_hal_subghz_init()` was both unavailable and unnecessary. (An external audit text called the "not exported" claim for
`furi_hal_subghz_init` unverified; in the reviewed commit the table says `-`, so the claim stands, TECHNICAL_GAPS section 6.)

**Code Solution**
```c
return (uint8_t)vp_clamp_i32((int32_t)current + direction, SENSITIVITY_MIN, SENSITIVITY_MAX);   // instead of fminf / fmaxf
```
Every other call is checked by `tests/check_api_symbols.py` (functions called as `name(` and variables referenced as
`&name` for the `message_*`, `sequence_*` and `furi_hal_*` families, minus what the file defines itself; `FURI_LOG_*`
and `UNUSED` are macros).

**Verification & Debugging Loop**
```bash
MOM="${MOM:-/root/Momentum-Firmware}"
MOMENTUM_DIR="$MOM" python3 -I tests/check_api_symbols.py --self-test      # the checker flags furi_hal_subghz_init and fminf
MOMENTUM_DIR="$MOM" python3 -I tests/check_api_symbols.py                  # the app only uses exported (+) symbols
```
If a new call shows up as `NOT EXPORTED`, replace it with a local helper; if it shows `unknown`, the name is not in
the table at all (typo, or a symbol that does not exist in this SDK version).

---

### Q23. `-Werror` flags of fbt: double promotion, unused statics, 32-bit formats

**Problem**
fbt's `-Werror` flags reject float promotion, unused static functions and wrong 32-bit `printf` formats.

**Symptoms & Logs**
```
error: implicit conversion from 'float' to 'double' when passing argument to function [-Werror=double-promotion]
error: 'foo' defined but not used [-Werror=unused-function]
error: format '%u' expects argument of type 'unsigned int', but argument 3 has type 'uint32_t' {aka 'long unsigned int'} [-Werror=format=]
```

**Root Cause**
`site_scons/cc.scons` compiles with `-Wall -Wextra -Werror -Wno-error=deprecated-declarations -Wredundant-decls
-Wdouble-promotion -Wundef` (external apps add `-Wno-strict-prototypes`, `-std=gnu2x`). The Cortex-M4F has a
single-precision FPU only, so passing a `float` to a `printf`-style `%f` promotes it to `double` (software). Every
RSSI value is therefore converted to an integer before it is printed. A `static` function that nothing calls is an
error under `-Wall`, so a helper that only the tests call has to be an exported function of `core/`, declared in its header and
used by the app too (the architecture check demands a user for every export, Q32). On this target `uint32_t` / `int32_t` are `long` types: `%lu` / `%ld`.

**Code Solution**
```c
int32_t vp_rssi_to_dbm(float rssi) {               // NaN and out-of-range handled before the cast
    if(!(rssi > (float)RSSI_MIN_DBM)) return RSSI_MIN_DBM;
    if(rssi >= (float)RSSI_MAX_DBM) return RSSI_MAX_DBM;
    return (int32_t)(rssi - 0.5f);
}
snprintf(line, sizeof(line), "RSSI %ld   THR %ld dBm", snap->rssi_dbm, high);     // int32_t -> %ld
```
Float literals carry the `f` suffix; there is no `%f`, no `double`, no `fminf` / `fmaxf` / `roundf`.

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
import re
c = ''.join(open(p).read() for p in sorted(__import__('glob').glob('law_enforcement_sniffer/**/*.[ch]', recursive=True)))
print('PASS' if not re.search(r'%[-0-9.]*[feEgG]\b', c) and '(double)' not in c else 'FAIL', 'no floating point formatting, no double cast')
s = re.sub(r'/\*.*?\*/', '', c, flags=re.S); s = re.sub(r'//[^\n]*', '', s)
names = set(re.findall(r'^static\s+(?:const\s+)?[\w\s\*]*?\b(\w+)\s*\([^;{]*\)\s*\{', s, flags=re.M))
names |= set(re.findall(r'^static\s+[\w\s\*]+\n\s*(\w+)\s*\(', s, flags=re.M))
names = {n for n in names if not n.startswith('__')}  # 2.0: `static __attribute__((...))` is not a function name
unused = sorted(n for n in names if len(re.findall(r'\b%s\b' % re.escape(n), s)) < 2)
print('PASS' if names and not unused else 'FAIL', '%d static functions, none unused (%s)' % (len(names), ', '.join(unused)))
EOF
```
The compiler is the real judge: `./fbt fap_law_enforcement_sniffer` (Q25). On a failure, the first `error:` line is the one to
fix.

---

### Q24. The whole file fails with unrelated errors after a `*/` inside the header comment

**Problem**
A `*/` inside a block comment ends it early and the rest of the comment is parsed as C.

**Symptoms & Logs**
A flood of syntax errors that starts inside the header comment, although the first code line looks fine; the exact text
depends on the compiler, because the rest of the comment is parsed as C.

**Root Cause**
C block comments do not nest and end at the first `*/`. The build instructions in the header comment contained the
path `build/f7-firmware-*/.extapps/...`; the characters `*/` in `firmware-*/` closed the comment in the middle of the
sentence, and the rest of the text was parsed as code. It was found while the header was being written, by compiling the file on the host, before the file reached a device or a build
server.

**Code Solution**
```c
 * Build:  copy the whole law_enforcement_sniffer/ folder (it holds application.fam, icon.png, images/ and
 *         every source file) into applications_user/ of the Momentum tree, then
 *         ./fbt fap_law_enforcement_sniffer        (result: build/f7-firmware-<variant>/.extapps/law_enforcement_sniffer.fap)
 */
```
The variant is written as `<variant>`, never as a glob. Every one of the source files must keep each block comment closed exactly once, by the `*/` that was meant to close it.

**Verification & Debugging Loop**
```bash
python3 -I - <<'PYEND'
from pathlib import Path

def problems(text):
    """Walks C text with the states code / block comment / line comment / string / char; reports every
    `*/` met outside a comment (a comment that was closed early) and every unterminated comment."""
    i, n, state, found = 0, len(text), 'code', []
    while i < n:
        two = text[i:i + 2]
        if state == 'code':
            if two == '/*': state = 'block'; i += 2; continue
            if two == '//': state = 'line'; i += 2; continue
            if text[i] == '"': state = 'str'
            elif text[i] == "'": state = 'chr'
            elif two == '*/': found.append('stray */ at offset %d' % i)
        elif state == 'block':
            if two == '*/': state = 'code'; i += 2; continue
        elif state == 'line':
            if text[i] == '\n': state = 'code'
        else:
            if text[i] == '\\': i += 2; continue
            if text[i] == ('"' if state == 'str' else "'"): state = 'code'
        i += 1
    if state == 'block': found.append('unterminated block comment')
    return found

early = '/* build/f7-firmware-*/.extapps/x.fap */\nint x;\n'      # the original defect
print('PASS' if problems(early) and not problems('/* build/f7-firmware-<variant>/ */\nint x;\n') else 'FAIL', 'the scanner reports the early close and accepts the fix')
files = sorted(Path('law_enforcement_sniffer').rglob('*.[ch]'))
bad = {str(p): problems(p.read_text()) for p in files if problems(p.read_text())}
print('PASS' if not bad else 'FAIL', '%d source files, no comment closed early or left open %s' % (len(files), bad or ''))
PYEND
```
Same trap for any path or glob (`*/`, `**/`) written inside a block comment: use `//` lines or write `<variant>`.

---

### Q25. How to read a failed build, and how this release was built and checked

**Problem**
scons reports only that a target failed; how to find the cause, and how can anyone check that this release really builds?

**Symptoms & Logs**
```
scons: *** [build/f7-firmware-C/.extapps/law_enforcement_sniffer/....o] Error 1
```
The summary line says that a target failed, not why; the compiler message is printed above it.

**Root Cause**
scons prints one summary line per failed target; the compiler message that explains it was printed
above that line, and a different error can end in the same summary line. Reading only the last line hides the cause.

**Code Solution**
```bash
cd /root/Momentum-Firmware
cp -r /path/to/law_enforcement_sniffer applications_user/        # the whole app folder (Q39)
./fbt fap_law_enforcement_sniffer 2>&1 | tee build.log
grep -n "error" build.log | head -20        # the first error is the real one
```
Fix the first error, rebuild, and confirm that exact line is gone; a different error can produce the same summary
line. Default output: `build/f7-firmware-C/.extapps/law_enforcement_sniffer.fap`.

How this release was checked. First, in a sandbox without the ARM toolchain: the real Momentum headers at the
pinned commit with stub libc headers for newlib-like type sizes, fbt's warning flags, once with clang
(`--target=arm-none-eabi -mcpu=cortex-m4 -mfloat-abi=hard`, syntax-only) and once with the GCC frontend (`-m32`,
`-O0` and a full `-Os` pass with `-Wstack-usage`, `-Wformat-overflow`, `-Wmaybe-uninitialized`): zero diagnostics.
The same kind of setup reproduced the two `-Werror=sign-compare` errors of 0.3.2 (Q6), which is the control that
shows it is not blind. Then, once an ARM compiler could be fetched, the real build: `./fbt fap_law_enforcement_sniffer` against
Momentum `d3f89df` (API 87.1) with arm-none-eabi-gcc 12.3.1 ran to the end, exit 0, no warning from this app: v0.6.1 gave a `.fap` of 23,796 B (release) and 32,700 B
(`DEBUG=1 COMPACT=0`); v0.8.0 (34 modules, placeholder splash, siren) gave 32,324 B (release) and 37,392 B (`DEBUG=1 COMPACT=0`), v0.8.1 (the supplied splash and icon) gave 32,236 B (release) and 37,308 B, v0.8.2 (PMR window 6 ms) gave 32,244 B (release) and 37,316 B, 1.0.0 (76 source files) gave 93,352 B (release) and 109,580 B, and this release, 1.1.0 (86 source files: the two languages, the organ tone, the build stamp), gives 113,984 B (release) and 130,808 B (`DEBUG=1 COMPACT=0`) (up to 1.0 this sentence gave the size of the current build to v0.9.0, a slip of an older template),
`APPCHK` ok (fbt also prints two warnings about the manifests of *other* apps, `Invalid appid '.cli_gui'` and `'.f0_mtp'`,
which are noise, Q1; the growth is analyzed in Q32). The splash conversion needed a `heatshrink` tool on `PATH` (Q33). The printed compile line was `-std=gnu2x -Wall -Wextra -Werror
-Wno-error=deprecated-declarations -Wredundant-decls -Wdouble-promotion -Wundef ... -Os`. fbt rejected GCC 13.3.1
outright ("Toolchain version is not supported", it accepts 12.3.x and 13.2.x), so if you point `FBT_NOENV=1` at a
newer system GCC expect that message, not a source error. The sandbox deviations (hand-fetched submodules, helper
tools, no official toolchain binary) are in `TECHNICAL_GAPS.md` section 8.2. What remains unproven is the run on a
device.

**Verification & Debugging Loop**
```bash
# [manual] on your Pi, after a successful ./fbt fap_law_enforcement_sniffer
ls -l build/f7-firmware-C/.extapps/law_enforcement_sniffer.fap
# copy it to the Flipper (SD card): /ext/apps/Sub-GHz/law_enforcement_sniffer.fap, then start it and check, in this order:
#  1. the splash picture with "v1.1.0." and the build stamp, and a progress bar, for at most 3 s (a key after 0.3 s skips it),
#     then the radar screen with the title "VINE POLITIA PRO", in Romanian at the first start ("Mod: Hibrid")   (Q3, Q17, Q33, Q70, Q74)
#  2. keys react (OK long = settings, Back short = full recalibration since 2.3), Back long returns to the Apps menu with a double beep   (Q4, Q5, Q45)
#  3. CLI `log` shows "v1.1.0.<stamp> start: N uplinks loaded", "Preferences: language ro, siren tone classic (defaults)", the
#     "Siren: ..." line, the "Radio: ..." line (the antenna in use, Q50), the band caveat of 380-385 MHz (Q30) and the noise floors
#  4. BACK short (full calibration, 1.0; 2.3): the frequency changes and a strong site adds "Discovery added N uplinks, config saved"
#  5. restart: the app opens in HYBRID with the same UL count (1.0: every start is HYBRID); settings row RO/EN to the right:
#     every screen is English, and stays English after the next restart                              (Q62, Q71)
#  6. CLI `ps`: VineRadio, VineMotion and VineBuzzer keep at least 512 B of stack free     (TECHNICAL_GAPS 3.9)
#  7. a terminal transmitting right next to the Flipper (peak -65 dBm or more) gives the siren (three whoops) and the log
#     line "ALERT TETRA UL ..., peak -NN dBm, SIREN"; a weaker one gives LED + vibration only   (Q35 - Q37, Q46)
#  8. TECHNICAL_GAPS.md section 7 holds the full device checklist (alerts, PMR, stealth, sensor)
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
( cd dist && sha256sum -c --quiet SHA256SUMS ) && echo "PASS dist/SHA256SUMS matches the release, the debug build, its ELF and its map" || echo "FAIL dist/SHA256SUMS"
grep -q "^build_status=both builds ended with exit code 0" dist/BUILD_INFO.txt && echo "PASS dist/BUILD_INFO.txt records both builds" || echo "FAIL dist/BUILD_INFO.txt"
```

---

### Q26. Why the frequency guard exists, and which bands the HAL accepts

**Problem**
Tuning outside the CC1101 bands makes the firmware crash.

**Symptoms & Logs**
Build succeeds; the device crashes (`SubGhz: Incorrect frequency during set.`) when tuned outside the CC1101 bands.

**Root Cause**
`furi_hal_subghz_set_frequency_and_path()` ends in `furi_crash()` when the frequency is outside 281-361 / 378-481 /
749-962 MHz. `furi_hal_subghz_is_frequency_valid()` accepts exactly those ranges, so the downlink (390-395 MHz), the
uplink (380-385 MHz) and PMR446 (446 MHz) are all *valid*. Valid is not *specified*: the CC1101 data sheet
bands are 300-348 / 387-464 / 779-928 MHz and the uplink lies below 387 MHz (Q30). Transmit rules (`furi_hal_subghz_check_tx`) are irrelevant:
the app never transmits. The frequencies reach the tuner from three places: the fixed grids, the list loaded from the
file (a hand-edited or corrupted file) and the list built at run time.

**Code Solution**
```c
// vp_radio_measure(): the single function that tunes the radio is also the single guard
if(!furi_hal_subghz_is_frequency_valid(freq)) return result;
// the worker loop checks the picked channel as well (a bad entry costs 100 ms of idle, never a crash)
// config entries are additionally limited to the 25 kHz grid 380.0125-384.9875 MHz when they are parsed
```

**Verification & Debugging Loop**
```bash
cat law_enforcement_sniffer/*.c law_enforcement_sniffer/*/*.[ch] | grep -c 'furi_hal_subghz_is_frequency_valid(' | grep -q '^[2-9]' && echo "PASS guard in vp_radio_measure() and in the worker loop" || echo "FAIL guards missing"
python3 -I - <<'EOF'
valid = lambda f: 281e6 <= f <= 361e6 or 378e6 <= f <= 481e6 or 749e6 <= f <= 962e6
dl = [390012500 + i * 25000 for i in range(200)]
ul = [f - 10000000 for f in dl]
pmr = [446006250 + i * 12500 for i in range(16)]
print('PASS' if all(map(valid, dl + ul + pmr)) else 'FAIL', 'all 200 downlinks, 200 uplinks and 16 PMR channels are in a valid band')
EOF
```
Host simulation: the fake HAL aborts the run if a frequency outside the three bands is ever tuned.

---

### Q27. The host tools: what each one proves and what none of them can

**Problem**
"Compiles and passes tests" says nothing about what was proven; what does each host tool prove and what can none of them prove?

**Symptoms & Logs**
"Compiles and passes tests" without saying which tests, on what, and with what blind spots.

**Root Cause**
The application is hardware code, but most of its decisions are not. They are split on purpose (Q32), and every tool has a limit:

| Tool | What it runs | Proves | Does not prove |
|---|---|---|---|
| `python3 tests/run_logic_tests.py` | `core/*.c` compiled exactly as they are, with `tests/test_pure.c`, under ASan + UBSan: 1,873,497 checks (grid, list, config, thresholds, detector, siren rule and pause, siren waveform, scheduler, calibration math and progress, key tables, sensor decoding, shake, splash arithmetic, text folding and wrapping, report records, Markdown chunks and their checks, the crash breadcrumb, CC1101 byte decoding) | the decision logic is correct and free of undefined behavior | anything that needs Furi, a radio or timing |
| `python3 tests/probe_pure.py '<C>'` | the same `core/` code, a few statements of your own | quick experiments, the KB blocks | same as above |
| `python3 tests/check_architecture.py` | the include graph and the exports of all 104 source files: layers, `core/` without Furi, `vp_*` names, every export declared and used, headers that compile alone, no file over 400 lines | the layering is real, not a convention | behavior |
| `python3 tests/check_source_contracts.py` | the source text: 315 contracts (exact key map, ranges, I2C timeout, no transmit call, teardown order, config recovery, malloc notes, RF caveat, splash rules, siren rules, report rules, author data, radio HAL pins and reset, ...) | a refactor did not silently drop a requirement | behavior |
| `python3 tests/check_splash.py` | `images/splash.png`: 128 x 64, strictly black / white, not blank, the strip below `SPLASH_STRIP_Y` free of picture pixels for the overlay, equal to what fbt's converter builds and (with a built tree) to the heatshrink data inside the build | the picture on the device is the PNG | how it looks on the LCD |
| `python3 tests/check_docs.py` | the documents: CHANGELOG fields, SemVer order and unique ids, README sections, the Problem -> ... -> Verification loop of every KB entry, one version everywhere, the SHA-256 of the source tree and of the `.fap`, every source file named, the contract and scenario counts quoted in the text | a document cannot silently lose the required structure or drift from the code | whether the prose is true beyond the numbers and headings it checks |
| `python3 tests/check_api_symbols.py` | the source against `api_symbols.csv` | only exported symbols are used | that they are used correctly |
| `python3 tests/check_cc1101_constants.py` | every number of `core/vp_cc1101.*` and every pin of `platform/vp_radio_hal.c` against Momentum's own driver sources (header bits, register and status addresses, the frequency formula, the three HAL bands, the reference preset register by register, the external SPI handles, GDO0, the E07 amplifier pin) | the chip is addressed the way the firmware's driver addresses it | that a real E07 module answers (Q49) |
| `python3 tests/check_stack_frames.py` | the ARM build of every `.c` with `-fstack-usage` and the call graphs: the deepest chain of the app's own functions per thread entry point against a budget per thread (GUI thread draw callbacks 768 B of 2,048 B, radio worker 2,048 B of 4,096 B, motion 1,024 B, buzzer 768 B, any frame 400 B) | no draw callback or worker can overflow its stack through the app's own code (it caught a 1.8 KB frame of the About screen on the 2 KB GUI thread, Q45) | calls through function pointers and into the firmware |
| `python3 tests/decode_fault.py` | the registers of a Cortex-M4 fault captured with SWD (Q57): the flags, the region of an address, the `addr2line` commands | nothing about the app: it is a decoder, with a self-test | the load address of an external app, the cause of a fault |
| `python3 tests/fill_doc_tokens.py` | the numbers in the documents, from the logs of real runs and the real files (Q58); `--check` ties every quoted number back to a log of this source tree | no number is typed by hand or carried over | a log that was never produced |
| `python3 tests/freeze_sources.py`, `python3 tests/run_release_checks.py` | the source tree digest (`dist/SOURCES.sha256`) and every check of the release, one after the other, with a log per step in `dist/verification/` that starts with that digest (Q58) | the logs belong to the tree they sit next to | the real device |
| `python3 tests/run_static_analysis.py` | GCC `-fanalyzer` and clang `--analyze` over every `.c` file with the firmware's flags and headers; the warnings are printed for a person to judge | the tools ran and what they said | whether a warning is a defect: the verdicts of 1.1 are in `archive/1.1.0/AUDIT_REPORT.md` |
| `python3 tests/gen_changelog_md.py` | `CHANGELOG.md` from `CHANGELOG.yaml`; `--check` fails when they differ | the short changelog is never edited by hand | |
| `python3 tests/run_simulation.py` | **every module**, unmodified, against fake Furi / CC1101 / I2C / SD / GUI (real u8g2 + real Flipper fonts) and the icon header built the way fbt builds it: 126 scenarios, 39,994 checks under ASan + UBSan and 126 scenarios, 39,934 checks under TSan, plus the splash overlay switched off, plus the whole suite once more on the external-module model (`SIM_EXT=pa4` and `SIM_EXT=pc3`, Q50) | start-up, splash, key handling, screens (no text leaves 128 x 64), scheduling, calibration, discovery, config files, alerts, siren, stealth, sensor, exit order, no data race or leak in the model | real RSSI values, real `furi_delay_ms` jitter, Furi scheduler behavior, SD card behavior, the sound of the buzzer, real I2C devices, battery |
| `python3 tests/run_mutation_controls.py` | 242 deliberate defects, one at a time, each given to the tool that must catch it | every checker above can fail on the defect it guards (Q38) | defects nobody thought of |
| `python3 tests/run_kb_checks.py` | every verification block of this file | the claims of the entries stay true | the manual blocks |

The simulation is timing based (it runs in real time, about 14 minutes per sanitizer for the whole suite) and uses the host's scheduler: on a
heavily loaded machine a timing check can fail without the application being wrong, so repeat a failed run once before
suspecting the code. Do not run two simulations at the same time: with several sanitizer runs sharing the two cores of the build sandbox, `tick_wrap_alert` (a re-alert 3.2 s after the first alert in one TSan run) and `siren_extreme` (no second siren within 8 s) failed now and then in 0.8.1 work; they were made less dependent on timing (event-based waits, a continuous carrier in `tick_wrap_alert`, VP-128) and passed in every later run (14 isolated TSan runs of the old form, 3 of them under a 4-busy-loop load, plus the full runs), but the cause of the short gap was not reproduced and is not proven.

**Code Solution**
```bash
python3 tests/run_logic_tests.py
python3 tests/check_architecture.py
python3 tests/check_source_contracts.py
python3 tests/check_docs.py
MOMENTUM_DIR=/root/Momentum-Firmware python3 tests/check_api_symbols.py
MOMENTUM_DIR=/root/Momentum-Firmware python3 tests/check_cc1101_constants.py
MOMENTUM_DIR=/root/Momentum-Firmware python3 tests/check_stack_frames.py   # needs the ARM toolchain and a built tree
MOMENTUM_DIR=/root/Momentum-Firmware python3 tests/run_simulation.py all      # or: asan | tsan | noprobe
```
`run_simulation.py` needs only `lib/u8g2` from a Momentum checkout (the renderer), Pillow (the splash PNG is converted the way fbt does it) and gcc or clang.

**Verification & Debugging Loop**
```bash
python3 -I tests/run_logic_tests.py | tail -n 1
python3 -I tests/check_architecture.py | tail -n 1
python3 -I tests/check_source_contracts.py | tail -n 1
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_api_symbols.py --self-test
```
```bash
# [manual] a few minutes per sanitizer
MOMENTUM_DIR=/root/Momentum-Firmware python3 tests/run_simulation.py asan
# expected last lines: "126 scenarios, 39,994 checks, 0 failures" and "== asan: exit code 0 ==" (TSan: 39,934 checks)
```
A control for the simulation itself: a scenario that is expected to fail (for example a carrier that is never
generated) must fail; the harness aborts with an explicit message when the app calls the fake HAL in an illegal
way (wrong chip state, out-of-band frequency, `furi_check` conditions of the real dispatcher); and `tests/run_mutation_controls.py` (Q38) shows that the simulation scenarios of the splash and of the siren fail when their feature is broken.

---

### Q28. The GitHub Actions route (when the Pi is not at hand)

**Problem**
A local fbt build needs the Pi (or another Linux machine with the Momentum tree); how can the `.fap` be produced without it?

**Symptoms & Logs**
Without a local Momentum tree nothing builds the `.fap`; the authoring sandbox has no access to the official fbt toolchain download (TECHNICAL_GAPS 8.2).

**Root Cause**
`./fbt` downloads its own toolchain on first use, so a stock GitHub runner can produce the `.fap`. The workflow lives
only in the GitHub repository (`.github/workflows/build-fap.yml`), never in the Flipper folder. This environment has
no link to your GitHub account, so the workflow has **never run**; it was validated as YAML and by reading it
against the actions' documented inputs, and its shell steps (build `heatshrink`, copy the folder, `./fbt fap_law_enforcement_sniffer`) were run by hand in the sandbox.

**Code Solution**
Four jobs: `checks` (logic test, architecture, source contracts, splash picture, document structure and consistency), then `build` (Momentum at the reviewed commit
`d3f89dfe2ef6b01839201598e9be1590cba80322`, API symbol check, a `heatshrink` command line tool built from the tag `v0.4.1` for the icon converter, `cp -r app/law_enforcement_sniffer momentum/applications_user/`, `./fbt fap_law_enforcement_sniffer`, artifact
`law_enforcement_sniffer-fap` = `.fap` + `build-info.txt` with the commit, API version, size and SHA-256), `simulate` (ASan +
UBSan, TSan and the splash overlay switched off; it checks out only `lib/u8g2` of Momentum) and `controls` (the negative controls of Q38). Design points:
* `shell: bash` makes GitHub run `bash -eo pipefail`, so a failing `./fbt` is not hidden by `| tee`.
* `permissions: contents: read`, `persist-credentials: false`: the job has no write token to leak.
* A manual run (`workflow_dispatch`) accepts another Momentum branch, tag or SHA to test a newer SDK.
* The actions are referenced by major-version tag (`actions/checkout@v4`, `actions/upload-artifact@v4`). A tag is mutable;
  if you want immutable references, replace each with the commit SHA shown on the action's release page. SHA pins that
  could not be verified were deliberately not copied from earlier files.
* TSan needs `vm.mmap_rnd_bits=28` on current runners; the workflow sets it (a documented workaround, unverified on your
  runner image).
* Which Python module or tool the runner's fbt finds for the icon conversion is not known from here; the workflow therefore provides the command line tool (the converter falls back to it, Q33).

**Verification & Debugging Loop**
```bash
python3 -I - <<'PYEND'
import re
try:
    import yaml
except ImportError:
    raise SystemExit('SKIP (PyYAML not installed): pip install pyyaml')
d = yaml.safe_load(open('.github/workflows/build-fap.yml'))
jobs = d['jobs']
print('PASS' if set(jobs) == {'checks', 'build', 'simulate', 'controls'} else 'FAIL', 'jobs:', sorted(jobs))
txt = open('.github/workflows/build-fap.yml').read()
print('PASS' if './fbt fap_law_enforcement_sniffer' in txt and 'persist-credentials: false' in txt and 'permissions:\n  contents: read' in txt else 'FAIL', 'build command, read-only token')
print('PASS' if 'cp -r ../app/law_enforcement_sniffer applications_user/' in txt and 'heatshrink' in txt else 'FAIL', 'the whole app folder is copied, heatshrink is provided')
print('PASS' if not re.search(r'uses: [^@\n]+@(main|master)\b', txt) else 'FAIL', 'no floating action refs')
PYEND
```
```bash
# [manual] push the repository, open Actions -> Build FAP -> the run; on success download the artifact law_enforcement_sniffer-fap
```
When the run fails, the job summary shows the first error lines of `build.log` and the full log is kept as the artifact
`build-log`.

---

### Q38. What the architecture check and the mutation controls prove, and how a check that cannot fail is found

**Problem**
A green checker proves nothing if it has never been seen failing. The split into layers (Q32) and the new siren rules (Q35 - Q37) are protected by scripts; each script has to be shown able to fail on the exact defect it guards against.

**Symptoms & Logs**
Two silent failure modes of host tooling:
* a regular expression that no longer matches anything (after a rename) turns "every rule holds" into "no rule was checked";
* a refactor that moves the guarded text into another file leaves the check green and the guarantee gone.
```
$ python3 tests/check_architecture.py | tail -n 1
PASS: architecture checks   <- also printed when the include scan found 0 includes
```
**Root Cause**
Checkers are code and have bugs; the only evidence that a check works is a failing run on a known defect. `tests/run_mutation_controls.py` is that evidence: for every row of its `MUTATIONS` table it (1) copies the project to a temporary directory, (2) runs the tool on the untouched copy and requires success (the baseline: a failure caused by the environment must not count as a catch), (3) applies exactly one defect (the text to replace must occur exactly once, otherwise the row is void), (4) runs the tool again and requires a non-zero exit code.

| Group | Rows (defect -> tool that must fail) |
|---|---|
| layers | `core/` includes Furi; `core/` includes `platform/`; `platform/` includes `ui/` -> `check_architecture.py` |
| requirements | OK-long text changed; splash view not removed before `view_dispatcher_free` -> `check_source_contracts.py` |
| SDK | a call to a function the firmware does not export -> `check_api_symbols.py` |
| splash | no skip guard; progress bar reversed; `SPLASH_MAX_MS` over budget -> logic tests / `_Static_assert`; tick no longer drives the splash; Back consumed; skip guard removed (simulation); the overlay drawn in black on the dark artwork -> source contracts and simulation `splash_timeout`; `SPLASH_ART_DARK` declared wrongly for the shipped picture -> `check_splash.py` |
| PMR window | the window back at 16 ms -> logic tests and simulation `pmr_hybrid` (visit rate); a window shorter than `2 x MIN_HITS` -> the `_Static_assert` of `core/vp_config.h` (a build error) |
| siren | `>=` changed to `>`; pause counted from the start of the sound; non-wrap-safe tick comparison -> logic tests; the literal 31.2 s `ALERT_COOLDOWN_MS`; `message_delay_60`; a blocking notification call; the PMR exclusion removed -> source contracts; a muted period that uses up the siren -> simulation `siren_mute_stealth`; an exported function nobody declares or uses -> `check_architecture.py` |

Two rows exist because a first version of the table was wrong: the row "a `view/` file includes a `workers/` header" was *not* caught, because that include is legal (a higher layer may include a lower one); it was replaced by "`platform/` includes `ui/`", which is an upward include. A control whose defect is not a defect is as useless as a blind checker, and the baseline step is what exposes both.

**Code Solution**
```python
# tests/run_mutation_controls.py, one row (id, tool, file, text, replacement, what the defect is)
("siren-threshold-exclusive", "logic", "law_enforcement_sniffer/core/vp_detect.c",
 "return peak_dbm >= RSSI_EXTREME_THRESHOLD_DBM;", "return peak_dbm > RSSI_EXTREME_THRESHOLD_DBM;",
 "exactly -65 dBm no longer counts as extreme"),
```
Run `python3 tests/run_mutation_controls.py fast` for the rows that need only the fast tools, without `fast` for the rows that run the simulation (about a minute each). The exit code is 0 only when every defect was caught and every baseline passed.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I - <<'PYEND'
import runpy
rows = runpy.run_path('tests/run_mutation_controls.py', run_name='not_main')['MUTATIONS']
ids = [r[0] for r in rows]
bad = [r[0] for r in rows if open(r[2], encoding='utf-8').read().count(r[3]) != 1]
print('PASS' if not bad else 'FAIL', '%d mutation rows, each text occurs exactly once in the tree %s' % (len(rows), bad or ''))
print('PASS' if len(ids) == len(set(ids)) else 'FAIL', 'row ids are unique')
tools = {r[1] if isinstance(r[1], str) else 'sim' for r in rows}
print('PASS' if {'arch', 'contracts', 'api', 'logic', 'sim'} <= tools else 'FAIL', 'every tool has at least one control:', sorted(tools))
PYEND
```
```bash
# [manual] about 10 minutes: every defect must be caught
MOMENTUM_DIR=/root/Momentum-Firmware python3 tests/run_mutation_controls.py
# expected last line: "<N> defects caught, 0 escaped, 0 void, 0 skipped"
```
When a row escapes, either the tool is blind (fix the tool and keep the row) or the defect is not a defect (fix the row). Never delete a row to make the run green.

---

### Q39. How fbt builds an app that has sub-folders, and why the folder holds compile inputs only

**Problem**
`./fbt fap_law_enforcement_sniffer` must compile the 43 `.c` files (86 files with their headers) of five sub-folders plus a generated icon header, and the project also carries documents, tests and tools that fbt must never see.

**Symptoms & Logs**
The linker error was reproduced in the sandbox build against the pinned Momentum tree (a file `notes.csv` placed in the app folder); the manifest warning is the message `LoadAppManifest()` prints, read from the source:
```
fbt: warning: App folder '.../applications_user/law_enforcement_sniffer': missing manifest (application.fam)
ld: .../applications_user/law_enforcement_sniffer/notes.csv:0: syntax error
scons: *** [build/f7-firmware-C/.extapps/law_enforcement_sniffer_d.elf] Error 1
```
The first appears when `application.fam` is not directly inside the folder that was copied (for example after copying the whole repository, which puts it one level deeper); the second when a non-source file with a name that matches the source glob sits inside the app folder.

**Root Cause**
Facts read from `scripts/fbt_tools` of the pinned commit:
* `LoadAppManifest()` globs `application.fam` directly inside every folder under `applications_user/`; it does not search deeper. So the folder that is copied is the app folder, and `application.fam` is its direct child.
* `GatherSources([app.sources, "!lib"], work_dir)` with the default `sources=["*.c*"]` collects matching files **recursively**, and excludes folders named `lib`. Sub-folders therefore need no entry in the manifest, and no folder may be called `lib`.
* `CPPPATH` contains the app folder, so `#include "core/vp_util.h"` resolves from any file; the generated `law_enforcement_sniffer_icons.h` is found through the build work directory.
* Everything fbt does not recognize as a source stays unused, but a file whose name matches `*.c*` (for example `notes.csv`, `data.cfg`) is handed to the compiler or linker.

That is why the repository has two levels: the repository root holds `README.md`, `CHANGELOG.yaml`, `KNOWLEDGE_BASE.md`, `TECHNICAL_GAPS.md`, `tests/`, `dist/`; the sub-folder `law_enforcement_sniffer/` holds only compile inputs (`.c`, `.h`, `application.fam`, `icon.png`, `images/splash.png`).

**Code Solution**
```bash
# on the Pi, from the repository root
cp -r law_enforcement_sniffer /root/Momentum-Firmware/applications_user/
cd /root/Momentum-Firmware && ./fbt fap_law_enforcement_sniffer 2>&1 | tee build.log
# result: build/f7-firmware-C/.extapps/law_enforcement_sniffer.fap  -> copy to the SD card as /ext/apps/Sub-GHz/law_enforcement_sniffer.fap
```
Copy the folder, not its contents and not the repository: the destination of `cp -r` is the parent directory `applications_user/`, so the result is `applications_user/law_enforcement_sniffer/application.fam`. An installed single-file version (0.6.1 and older) is overwritten file by file, because the new entry file has the same name `law_enforcement_sniffer.c`, as do `application.fam` and `icon.png`; no stale source remains.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I - <<'PYEND'
import re
from pathlib import Path
app = Path('law_enforcement_sniffer')
files = sorted(str(p.relative_to(app)) for p in app.rglob('*') if p.is_file())
allowed = lambda f: re.fullmatch(r'(app|core|platform|ui|workers)/vp_[a-z0-9_]+\.[ch]|law_enforcement_sniffer\.c|application\.fam|icon\.png|images/[a-z0-9_]+\.png|assets/lang/[a-z]{2}\.lng|assets/report/note\.txt|assets/sounds/custom_melody\.csv', f)
stray = [f for f in files if not allowed(f)]
print('PASS' if not stray else 'FAIL', '%d files in law_enforcement_sniffer/, none outside the compile inputs %s' % (len(files), stray or ''))
print('PASS' if (app / 'application.fam').is_file() else 'FAIL', 'application.fam is a direct child of the app folder')
print('PASS' if not [p for p in app.rglob('*') if p.is_dir() and p.name == 'lib'] else 'FAIL', 'no folder is called lib (excluded by GatherSources)')
print('PASS' if not [f for f in files if re.search(r'\.c', f) and not f.endswith(('.c', '.h')) and not f.startswith('assets/')] else 'FAIL', 'no non-source file outside assets/ matches the *.c* glob')
print('PASS' if 'sources=["*.c", "!assets"]' in (app / 'application.fam').read_text() else 'FAIL', 'application.fam excludes assets/ from the sources (2.3: the .csv example melody would match *.c*)')
PYEND
MOM="${MOM:-/root/Momentum-Firmware}"
[ -f "$MOM/scripts/fbt_tools/sconsrecursiveglob.py" ] || { echo "SKIP (no Momentum checkout at $MOM)"; exit 0; }
grep -q 'sources: List\[str\] = field(default_factory=lambda: \["\*.c\*"\])' "$MOM/scripts/fbt/appmanifest.py" && echo "PASS default source glob is *.c*" || echo "FAIL default source glob"
grep -q 'GatherSources(' "$MOM/scripts/fbt_tools/fbt_extapps.py" && grep -q 'GlobRecursive(' "$MOM/scripts/fbt_tools/sconsrecursiveglob.py" && echo "PASS sources are gathered recursively" || echo "FAIL recursive gathering"
```
```bash
# [manual] on the Pi: the real build; the first lines of the result must contain "CC applications_user/law_enforcement_sniffer/core/..." and end with APPCHK
cd /root/Momentum-Firmware && ./fbt fap_law_enforcement_sniffer 2>&1 | grep -E "CC |LINK|APPCHK|error"
```
A stray file shows up as a `CC` or `LD` line for a name that is not yours; delete it from the app folder (it belongs in the repository root or in `tests/`).

### Q50. Testing a chip that is not there: the module model, SIM_EXT, and negative controls for the radio HAL

**Problem**
Nothing of the external-radio code may be tested on a real AIO board in this project, yet it has to be right the first time on a real one: a wrong byte on a real E07 module cannot be undone by a log. The test environment must therefore (1) behave like the chip and like the firmware's SPI layer, including their rules, (2) let every other scenario of the suite run on the module as well,
and (3) prove that each safety rule of the HAL has a test that fails when the rule is removed.

**Symptoms & Logs**
* The model aborts the run on a violation of the rules that the firmware enforces with `furi_check()` or the chip enforces with its protocol: a bus handle that is acquired before it is initialized or an acquire / release / trx that does not pair up; CS not low from acquire to release; a byte clocked while SO is high; a status register read without the burst bit; any strobe except SRES / SCAL / SRX / SIDLE / SPWD / SFRX / SNOP (the app is receive only);
  a register written outside IDLE, or SCAL / SFRX / SPWD from another state; an EXTI callback on a pin other than PB2, bound twice, or while GDO0 carries a toggling signal. So a passing scenario includes "the app speaks the protocol".
* Escaped defect, found and closed during 0.9.0: the control `hal-rssi-state-unchecked` (remove the status-state check from `get_rssi`) was **not caught** by the first scenario that kills the module, because the next tune fails first and the RSSI read is never reached. A new hook (`sim_ext_kill_after_rssi()`) and the scenario `ext_dies_mid_window` kill the module after the tune and one RSSI read; with the check removed
  a report row appears at -74 dBm and the scenario fails. Moral: a control that has never been seen failing, or a scenario that never reaches the line it claims to test, proves nothing.

**Root Cause**
1. *A model with the rules of the chip.* `tests/sim/sim_ext_radio.inc` implements the CC1101 as the app sees it: the status byte, SO low after the crystal start, the state machine IDLE / RX / calibrate, the register file with the reset values (IOCFG0 = 0x3F), the preset registers, PATABLE, VERSION 0x14 or 0x04, the RSSI of the simulated air (`last_rssi` decoded from the same two's complement), SPWD, SRES, the EXTI line of PB2 driven by the IOCFG0 bits, and the faults the scenarios need:
   no module, a wrong VERSION, a corrupted register, a foreign configuration, an ignored SRES, a stuck SO, no GDO0, death after N accesses, death after an RSSI read, a stuck bus in the middle of a run, a restart.
2. *Two wirings, one switch.* The module sits on CS = PA4 or PC3 (the other wiring's chip select is held high while this one is used: control `hal-other-cs-not-held`). `SIM_EXT=pa4` or `SIM_EXT=pc3` puts **every** scenario of the suite on the module instead of the internal chip (the internal chip is the default), so every scenario becomes an acceptance test of the HAL under ASan and UBSan.
3. *The scenarios are the specification.* `ext_pa4`, `ext_pc3`, `ext_version_04`, `ext_absent` (both wirings probed with reads only, pins given back), `ext_wrong_version` (nothing written to a foreign device), `ext_corrupt_register`, `ext_foreign_config`, `ext_sres_ignored`, `ext_stuck_bus` (the app never clocks bytes into a stuck bus and the start is not blocked), `ext_no_gdo0`, `ext_dies_mid_run`,
   `ext_dies_mid_window`, `ext_bus_stuck_mid_run` (the app stays responsive and exits promptly), `ext_restart` (a second run finds the module asleep and brings it up again), `ext_bus_flapping`, and since 1.1 `ext_needs_5v`, `ext_power_already_on` (the 5 V of the header, Q65) and `ext_lost_fails_over` (the failover, Q66).
4. *Negative controls for every rule.* `tests/run_mutation_controls.py` copies the project, applies one deliberate defect and requires the right tool to fail: in the logic tests (`cc1101-burst-bit-lost`, `cc1101-crystal-27`, `cc1101-rssi-offset`, `cc1101-preset-filter-wide`, `cc1101-version-accepts-any`, `cc1101-labels-swapped`, `cc1101-invalid-frequency-tuned`), against the firmware sources (`cc1101-band-edge`, `cc1101-preset-register`,
   `cc1101-crystal-27-firmware`, `hal-pc3-driven-firmware`), in the static contracts (`hal-pc3-driven`, `hal-exti-left-bound-static`, `hal-second-init`, `antenna-row-says-status`) and in the simulation (`hal-no-reset`, `hal-reset-not-proven`, `hal-version-unchecked`, `hal-other-cs-not-held`, `hal-exti-left-bound`, `hal-no-power-down`, `hal-rssi-state-unchecked`, `hal-error-logged-every-time`; since 1.1 the rows `hal-no-5v`, `hal-5v-*`, `hal-gdo2-*` and `failover-*`).
   The unmodified copy must pass the same tool first, otherwise a failure could come from the environment and not from the defect.

**Code Solution**
```c
// tests/sim/sim_ext_radio.inc: the hook that closed the escaped control
// (after the RSSI byte of the next read has been computed and served, the chip is gone: every later access reads zeros)
if(sim_ext.die_after_rssi) { sim_ext.die_after_rssi = false; sim_ext.dead_after = cc.accesses; sim_ext_stats.deaths_after_rssi++; }
```
```python
# tests/run_mutation_controls.py: the row that was blind before 0.9.0, now aimed at the scenario that reaches the line
("hal-rssi-state-unchecked", ("sim", "ext_dies_mid_window"), "law_enforcement_sniffer/platform/vp_radio_hal.c",
 " ||\n       (vp_cc1101_status_state(status) != VpCc1101StateRx)) {", ") {", "a module that went away reads as -74 dBm (raw 0) and raises alerts"),
```

**Verification & Debugging Loop**
The block imports the real table and the real runner functions of `tests/run_mutation_controls.py`, picks four rows from three different layers (the logic tests, the static contracts, the firmware comparison), checks that the unmodified copy passes each tool, applies the defect and requires the tool to fail. The full table (fast and simulation rows) is run by
`MOMENTUM_DIR=... python3 tests/run_mutation_controls.py`.
```bash
set -o pipefail
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I - <<'EOF'
import os, shutil, sys, tempfile
from pathlib import Path
sys.path.insert(0, 'tests')
import run_mutation_controls as m
wanted = ['cc1101-burst-bit-lost', 'cc1101-rssi-offset', 'hal-pc3-driven', 'cc1101-band-edge']
rows = {row[0]: row for row in m.MUTATIONS}
env = dict(os.environ)
root = m.ROOT
ok = True
with tempfile.TemporaryDirectory(prefix='vp-q50-') as tmp:
    for ident in wanted:
        _, tool, rel, old, new, what = rows[ident]
        work = Path(tmp) / ident
        shutil.copytree(root, work, ignore=shutil.ignore_patterns('.git', 'dist', '__pycache__', 'build'))
        command, run_env = m.command_for(tool, work, env)
        baseline = m.run(command, work, run_env)
        target = work / rel
        text = target.read_text(encoding='utf-8')
        once = text.count(old) == 1
        target.write_text(text.replace(old, new), encoding='utf-8')
        mutated = m.run(command, work, run_env)
        good = baseline == 0 and once and mutated != 0
        ok = ok and good
        print(('PASS' if good else 'FAIL'), ident, f'baseline exit {baseline}, with the defect exit {mutated}: {what}')
        shutil.rmtree(work)
sys.exit(0 if ok else 1)
EOF
```
To add a control for a new rule, append one row to `MUTATIONS` (the text to replace must occur exactly once), run it, and only then trust the rule: a control that passes with the defect in place is blind.

---

### Q56. The stack check must start where the app starts (VP-AUD-002): the main thread's start-up chain, and the margin

**Problem**
`tests/check_stack_frames.py` measured the thread entry points (the radio, motion and buzzer workers, the draw callbacks of the GUI thread, the dispatcher callbacks) but **not** the chain that runs on the main thread of the app at start-up: `vine_app_main()` -> `vp_app_alloc()` -> `vp_app_run()` -> `vp_app_free()`. It is exactly the code that runs first, before any worker exists, and the BusFault is reported at start-up. A frame of every function can be small while the whole chain is not, and a checker that never starts at the real root proves nothing about it. A second gap: the tool printed only the used bytes of a chain, not what is left of the thread's stack for the firmware functions behind it.

**Symptoms & Logs**
* Before: no line for `vine_app_main` / `vp_app_alloc` / `vp_app_run` / `vp_app_free` in the output of the tool.
* Now each root prints its chain, its limit, the thread stack and the margin, for example (the real lines of the current build are in `TECHNICAL_GAPS.md` 3.9):
  ```text
  ok   vine_app_main              chain  556 B  (limit 2048, main thread: the whole app entry; margin 3540 B of 4096)
  ok   vp_app_alloc               chain  540 B  (limit 1024, main thread: allocation; margin 3556 B of 4096)
  ok   vp_app_free                chain  328 B  (limit 1024, main thread: teardown; margin 3768 B of 4096)
  ok   vp_app_run                 chain  320 B  (limit 512, main thread: start of the workers; margin 3776 B of 4096)
  ok   vp_radar_alloc             chain   16 B  (limit 512, main thread: radar view allocation; margin 4080 B of 4096)
  ok   vp_settings_alloc          chain  476 B  (limit 512, main thread: settings list allocation; margin 3620 B of 4096)
  ok   vp_about_alloc             chain   16 B  (limit 512, main thread: About view allocation; margin 4080 B of 4096)
  ok   vp_splash_alloc            chain   16 B  (limit 512, main thread: splash view allocation; margin 4080 B of 4096)
  ```
* A violation prints `FAIL: frame of vp_app.c:vp_app_alloc is N B (limit 400)` for a single frame and `FAIL vp_app.c:vp_app_alloc chain N B  (limit 1024, main thread: allocation; margin ...)` for a chain.

**Root Cause**
1. *A stack check is only as good as its roots.* The deepest chain of the app's own functions is computed from every root that is a thread entry or a callback; a start-up function that is not a root is invisible however large it is. `ROOT_LIMITS` in the tool now holds, besides the existing roots, `vine_app_main` (2048 B of 4096), `vp_app_alloc` (1024 B), `vp_app_free` (1024 B), `vp_app_run` (512 B) and the allocators of the views (512 B each).
2. *The numbers are the app's own frames only.* Calls through function pointers and into the firmware are not in the chain (the compiler cannot see them), so the limits are far below the thread sizes, and **the margin line says how much is left for the firmware** (thread stack minus the chain). It is an upper bound on what the app has used, not a measurement of what happens on the device.
3. *The measurement of the device is the watermark.* `STACK <place>: free watermark=N B` (Q53) and section 7 of the report are the real numbers; the tool predicts, the device decides. Neither has been compared with the other on a real Flipper.
4. *A checker has to be seen failing.* The negative control below puts a 1500-byte buffer on the stack of `vp_app_alloc` and requires the tool to refuse it.

**Code Solution**
```python
# tests/check_stack_frames.py: (name suffix, limit of the chain, stack of the thread, what it is)
ROOT_LIMITS = (
    ("draw_callback", 768, 2048, "GUI thread"),
    ("vp_radio_worker", 2048, 4096, "radio worker"),
    ("vine_app_main", 2048, 4096, "main thread: the whole app entry"),
    ("vp_app_alloc", 1024, 4096, "main thread: allocation"),
    ("vp_app_free", 1024, 4096, "main thread: teardown"),
    ("vp_app_run", 512, 4096, "main thread: start of the workers"),
    # ... the other workers and the allocators of the views
)
```

**Verification & Debugging Loop**
The first block needs the reviewed Momentum checkout built once with the app (`MOM`) and the ARM compiler on `PATH`; it prints the roots of the main thread with their margins. The second block copies the sources to a temporary directory, adds a 1500-byte buffer to `vp_app_alloc` and requires the tool to fail on exactly that function.
```bash
set -o pipefail
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_stack_frames.py | grep -e 'vine_app_main' -e 'vp_app_alloc' -e 'vp_app_free' -e 'vp_app_run' | head -n 8
```
```bash
set -o pipefail
d=$(mktemp -d /tmp/vp-q56-XXXXXX); trap 'rm -rf "$d"' EXIT
cp -r law_enforcement_sniffer tests "$d"/
python3 -I - "$d" <<'EOF'
import sys
from pathlib import Path
p = Path(sys.argv[1]) / 'law_enforcement_sniffer/app/vp_app.c'
s = p.read_text()
old = '    VP_BOOT("A", "allocating VineApp");\n'
new = old + '    volatile char waste[1500];\n    waste[0] = 1;\n    waste[1499] = waste[0];\n'
assert s.count(old) == 1
p.write_text(s.replace(old, new))
EOF
out=$(cd "$d" && MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_stack_frames.py 2>&1); rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q '^FAIL.*vp_app_alloc'; then
    echo "PASS negative control: a 1500-byte buffer in vp_app_alloc is refused ($(printf '%s\n' "$out" | grep '^FAIL.*vp_app_alloc' | head -n 1))"
else
    echo "FAIL negative control: the stack checker did not refuse the buffer in vp_app_alloc"
fi
```
When this fails on a real change, read the chain it prints, move the buffer to the heap or shrink it, and never raise a limit to make the check pass.

---

### Q57. Capturing the crash for real: SWD, the CLI log, the registers, and reading them

**Problem**
Everything that the app records about a BusFault (Q52, Q53) says **where** the run ended. It cannot say **why**: only the registers of the faulting core can. Until someone captures them, the cause of the BusFault (audit VP-AUD-001) is a hypothesis, and any change made for it is a guess. The remediation guide of 2026-11-11 says it plainly: do not guess the source of the crash.

**Symptoms & Logs**
* The device restarts a moment after the app starts (or at a later point); the CLI log ends in the middle of the start-up; `lastrun.txt` shows `a=` with the operation that was running.
* With the debugger attached, at the exception: `PC`, `LR`, `SCB->CFSR`, `SCB->HFSR`, `SCB->BFAR`. A typical bus fault reads `CFSR = 0x00008200` (PRECISERR + BFARVALID) with `HFSR = 0x40000000` (FORCED): a precise data bus error at the address in BFAR.

**Root Cause**
1. *A hardware exception does not go through the app.* The Cortex-M4 of the STM32WB55 raises a HardFault (or a BusFault if it is enabled) and the firmware restarts; the registers are valid only at that moment, in the debugger.
2. *What the registers mean.* `CFSR` = MMFSR (bits 0-7) | BFSR (8-15) | UFSR (16-31). In the BFSR: `IBUSERR`, `PRECISERR` (the address is in `BFAR` **only when `BFARVALID` is set**), `IMPRECISERR` (asynchronous: the PC is only near the cause, `BFAR` is not valid), `UNSTKERR`, `STKERR` (a bus error while stacking: usually a stack overflow). `HFSR.FORCED` says that a configurable fault escalated.
3. *The address tells the region.* A `BFAR` near zero is a null pointer; `0x2000....` is SRAM (heap, a stack, a loaded app); `0x4000....` is a peripheral (a register of a block whose clock is off, or a bus that is held); `0x0800....` is the firmware's flash.
4. *Symbols need the matching ELF.* `PC` and `LR` mean something only against the debug ELF of **the same build** (the same Momentum commit, the same `./fbt fap_law_enforcement_sniffer`). An external app is relocated into RAM when it is loaded, so an address inside the app is the load address plus the offset in the ELF: subtract the address at which the loader mapped the app before resolving it. This step follows from how the loader works and was not tried here, because no device was available.

**Code Solution**
Procedure (the guide's steps, in order):
```
1. SWD:   ST-Link-compatible debugger -> Flipper GPIO header: SWDIO = pin 12, SWCLK = pin 10, GND = pin 8, 11 or 18
2. Flipper: Settings > System > Debug = ON; firmware built in Debug mode from Momentum d3f89dfe2ef6b01839201598e9be1590cba80322;
            the app built in the same tree: ./fbt fap_law_enforcement_sniffer   (keep the debug ELF)
3. Log:   USB cable, CLI console, run `log`, then start the app; keep everything from before the start until the reset
4. Debugger at the exception: PC, LR, SCB->CFSR (0xE000ED28), SCB->HFSR (0xE000ED2C), SCB->BFAR (0xE000ED38)
5. Decode:  python3 tests/decode_fault.py --cfsr <CFSR> --hfsr <HFSR> --bfar <BFAR> --pc <PC> --lr <LR> --elf <debug.elf>
            arm-none-eabi-addr2line -f -C -e <debug.elf> <address>        (see root cause 4 for an address inside the app)
```
`tests/decode_fault.py` turns the numbers into words (which flags are set, what region an address belongs to, what a flag implies) and prints the `addr2line` commands with the Thumb bit cleared. It decodes registers; it does not know the load address of the app and says so.

**Verification & Debugging Loop**
The block runs the self-test of the decoder (eight checks on known register values: a precise bus fault, an imprecise one, a stack error, a division by zero, a null-page address, the Thumb bit) and decodes an example. After a real capture, write the result down with the round of the bisection plan (README 9.4) and the build switches used. Three outcomes are possible: the fault is in the probe of the external CC1101 (round 2 starts), in the I2C probe (round 3), or elsewhere (then the `BOOT` lines of Q53 and the PC decide where to look next). Until the registers exist, nothing in this project should be called a fix of the BusFault.
```bash
set -o pipefail
python3 -I tests/decode_fault.py --self-test | tail -n 1
# a real-looking example: a precise bus fault (CFSR 0x8200) on a peripheral address, forced to a HardFault
python3 -I tests/decode_fault.py --cfsr 0x00008200 --hfsr 0x40000000 --bfar 0x40021000 --pc 0x0800ABCD --lr 0x0800AB01 --elf debug.elf \
    | grep -c -e PRECISERR -e BFARVALID -e FORCED -e addr2line | sed 's/^/lines that name the fault: /'
```

---

### Q58. The documents must describe the snapshot: file inventory, digest, and "no artifact" as a valid state (VP-AUD-005)

**Problem**
The external audit of 0.9.0 found documents that did not agree with the source they shipped with: a scenario count that was a third of the real one, module tables that missed files, a source-tree digest that did not match `dist/SOURCES.sha256`, and a check that failed on a source-only archive only because the compiled `.fap` was missing. A reader cannot trust a document that disagrees with the files next to it, and a test that fails for a legitimate delivery gets ignored.

**Symptoms & Logs**
* `FAIL: README module map names every source file ['core/vp_md.h', ...]`; `FAIL: TECHNICAL_GAPS 8.2 quotes the source tree digest`; `FAIL: README says <n> scenarios (actual <m>)`.
* In the old tool, on an archive that had no `.fap` on purpose: `FAIL: dist/ holds exactly one .fap`.

**Root Cause**
1. *Numbers typed by hand go stale.* The counts, sizes, digests and tables of the documents are tokens written between double braces (the name of the number, for example `SCENARIOS`, `MODULE_ROWS` or `TREE_DIGEST`, inside `{{` and `}}`) that `tests/fill_doc_tokens.py` fills **from the logs of real runs and from the real files**, and refuses to fill from anything else: a token with no log behind it stays open, and `check_docs.py` fails on a token that is left in a delivered document. Nothing is estimated and nothing is carried over from an earlier version.
2. *Two different tests were one.* A **source snapshot** is the tree of `law_enforcement_sniffer/` with its documents: it must agree with `dist/SOURCES.sha256` (every file with its SHA-256; the SHA-256 of that listing is the "source tree digest" quoted by `TECHNICAL_GAPS.md` and the newest `CHANGELOG.yaml` entry), with the README module table and KB Q32 (every `.c` / `.h`, no stale name), and with the real counts. A **release artifact** is a compiled `.fap` with its `SHA256SUMS`: only when `dist/` holds exactly one `.fap` must the documents quote its size and SHA-256 and the checksum file match. A source archive without a `.fap` is a valid state (the documents then say that no artifact was built for this snapshot), never a failure, and a document must not quote a `.fap` that is not there.
3. *The digest is taken after the freeze.* `dist/SOURCES.sha256` is generated when the sources stop changing, and the documents quote it afterwards; a source edit after that invalidates the digest, so the check fails until the freeze is repeated.

**Code Solution**
```python
# tests/check_docs.py (abridged): the two modes
faps = sorted(dist.glob("*.fap")) if dist.is_dir() else []
check(len(faps) <= 1, "dist/ holds at most one .fap")
if not faps:
    check(not re.search(r"Release `\.fap`.*?\| [\d,]+ B, SHA-256 `[0-9a-f]{64}`", gaps_text), "no .fap in dist/: the documents quote none")
else:
    ...  # SHA256SUMS, size and SHA-256 in TECHNICAL_GAPS 8.2 and in the newest CHANGELOG entry
```

**Verification & Debugging Loop**
The block recomputes `dist/SOURCES.sha256` from the files with its own code (not the tool's), compares the file with the listing and the digest with the one in `TECHNICAL_GAPS.md`, and then runs the whole document check. After any source change: `python3 tests/freeze_sources.py`; `python3 tests/run_release_checks.py --skip kb` (one log per check in `dist/verification/`, each starting with the digest of the tree it ran on); the build of the `.fap` (`dist/BUILD_INFO.txt`); `python3 tests/fill_doc_tokens.py` for the documents that still have placeholders; `python3 tests/run_release_checks.py --only kb` (the blocks of this file check the finished documents, so their log comes last); then `python3 tests/check_docs.py` (it runs `fill_doc_tokens.py --check`, which ties every quoted number back to those logs through `dist/doc_values.json`). Never edit a digest or a count by hand.
```bash
# [manual] record of the version it was written for: TECHNICAL_GAPS.md is no longer in the tree (2.0: the open items are in KNOWN_ISSUES.md); the inventory and the digest are held by tests/check_docs.py
set -o pipefail
python3 -I - <<'EOF'
import hashlib, re
from pathlib import Path
files = sorted(p for p in Path('law_enforcement_sniffer').rglob('*') if p.is_file())
expected = ''.join(f'{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.as_posix()}\n' for p in files)
listing = Path('dist/SOURCES.sha256')
ok = listing.is_file() and listing.read_text(encoding='utf-8') == expected
print('PASS' if ok else 'FAIL', f'dist/SOURCES.sha256 lists exactly the {len(files)} files of law_enforcement_sniffer/ with their SHA-256 (recomputed here)')
digest = hashlib.sha256(listing.read_bytes()).hexdigest() if listing.is_file() else ''
quoted = re.search(r'Source tree digest `([0-9a-f]{64})`', Path('TECHNICAL_GAPS.md').read_text(encoding='utf-8'))
ok = quoted is not None and quoted.group(1) == digest
print('PASS' if ok else 'FAIL', 'TECHNICAL_GAPS.md quotes the digest of that listing:', digest[:16] + '...')
sources = [p.relative_to('law_enforcement_sniffer').as_posix() for p in files if p.suffix in ('.c', '.h')]
readme = Path('README.md').read_text(encoding='utf-8')
missing = [s for s in sources if s not in readme]
print('PASS' if not missing else 'FAIL', f'the README module table names all {len(sources)} .c / .h files {missing or ""}')
left = [t for name in ('README.md', 'KNOWLEDGE_BASE.md', 'CHANGELOG.yaml', 'TECHNICAL_GAPS.md') for t in re.findall(r'\{\{[A-Z_0-9]+\}\}', Path(name).read_text(encoding='utf-8'))]
print('PASS' if not left else 'FAIL', f'no open double-brace token in the delivered documents {sorted(set(left)) or ""}')
EOF
python3 -I tests/check_docs.py | tail -n 1
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
python3 -I - <<'EOF'
import hashlib
from pathlib import Path
files = sorted((p for p in Path('law_enforcement_sniffer').rglob('*') if p.is_file()), key=lambda p: p.as_posix())
text = ''.join('%s  %s\n' % (hashlib.sha256(p.read_bytes()).hexdigest(), p.as_posix()) for p in files)
print('PASS' if Path('dist/SOURCES.sha256').read_text() == text else 'FAIL', 'dist/SOURCES.sha256 lists the %d files of the source tree as they are' % len(files))
EOF
```

---


### Q69. 1.1: an audit is checked against the code before it is applied (the audit of 2026-11-13)

**Problem**
The audit of 2026-11-13 ("AUDIT FORENSIC COMPLET & SPECIFICAȚIE DE REFACTORIZARE", seven tasks, written for 0.9.3) asked to apply seven fixes with C patches and to confirm that every test passes. Several patches describe code that is not in this project (`VpRadioState`, `vp_radio_measure_window()`, `e->last_seen_tick`, `vp_safemode_reset_from_ui(Storage*)`, `VpBandKind`), and several fixes describe behaviour the code already had.

**Symptoms & Logs**
Applied as written, the patches would not compile (functions and fields that do not exist), and some would change behaviour the owner relies on: `furi_hal_gpio_write(&gpio_ext_pc3, true)` on the PA4 wiring is the transmit setting of the E07's amplifier in the firmware's own driver; a trace kept in RAM loses its last lines in the crash it must describe; +5 dB moves every threshold and the siren level of the band without a measurement behind the number.

**Root Cause**
An audit of a binary and an archive sees names and strings, not always the current code or the firmware's sources. Each claim is a hypothesis until the code and the firmware say otherwise.

**Code Solution**
Every task was checked against the source of 1.0 and against Momentum `d3f89df`; what the code lacked was implemented (Q65 - Q68 and the texts of Q30), the rest is answered with the evidence in `AUDIT_REPORT.md` (section "Audit of 2026-11-13") and TECHNICAL_GAPS 6e. The facts behind the items that were not adopted are checked by the block below, so the answer cannot go stale silently: the uplink window, the discovery's second measurement, the capacity of the report, the speaker timeout, the random session id, MCSM0 in the preset, the frequency test, the sync after every trace line, the shake rule, the E07 amplifier pin of the firmware, and what is left of the audit's rule about the About section: `core/vp_text.c` is byte-identical to 1.0.0, and the Romanian page of `core/vp_about.c` keeps the texts of 1.0.0 (its name, contacts, biography, status and quotation, compared by value). `core/vp_about.c` and vp_view_about.c (1.x, removed in 2.0) themselves changed in 1.1 because the owner asked for the About page in two languages on 2026-11-17 (Q70); his explicit request comes after the audit's rule.

**2.0 update.** several files this block reads changed or went away in 2.0 (the report, the buzzer thread, Shake to Mute). This entry is the record of the audit of 1.1.

**Verification & Debugging Loop**
```bash
# [manual] 1.1 record: the report, the buzzer thread and Shake to Mute it reads were removed in 2.0; the block ran at 1.1.0
python3 -I - <<'EOF'
import hashlib, re
from pathlib import Path
src = {p.as_posix(): p.read_text(encoding='utf-8') for p in Path('law_enforcement_sniffer').rglob('*.[ch]')}
cfg = src['law_enforcement_sniffer/core/vp_config.h']
def ok(cond, what):
    print('PASS' if cond else 'FAIL', what)
ok(re.search(r'#define MONITOR_WINDOW_MS 60U', cfg) and 'case KindUplink:\n        return MONITOR_WINDOW_MS;' in src['law_enforcement_sniffer/core/vp_channels.c'], 'task 1: the uplink window is 60 ms (one TDMA frame of 56.67 ms and a margin)')
ok(re.search(r'#define DISCOVER_CONFIRM\s+2U', cfg) and 'round < DISCOVER_CONFIRM' in src['law_enforcement_sniffer/workers/vp_calibration.c'], 'task 2: a discovery candidate is measured again before it is saved')
ok('_Static_assert(REPORT_MAX_RECORDS == 416UL' in cfg, 'task 5: the report holds every channel of the three grids (416 records)')
ok('furi_hal_speaker_acquire(SPEAKER_ACQUIRE_TIMEOUT_MS)' in src['law_enforcement_sniffer/workers/vp_buzzer.c'] and re.search(r'#define SPEAKER_ACQUIRE_TIMEOUT_MS 100U', cfg), 'task 7: the speaker is acquired with a 100 ms timeout')
ok('vp_report_init(app->report, clock_valid ? &session_start : NULL, furi_hal_random_get());' in src['law_enforcement_sniffer/app/vp_app.c'], 'task 7: without a clock the session id is random')
ok(re.search(r'#define SHAKE_STROKES\s+4\b', cfg) and re.search(r'#define SHAKE_PEAK_MG\s+700\b', cfg), 'task 7: a shake is four alternating strokes of 0.7 g (dynamic acceleration, any orientation)')
ok('storage_file_sync(diag.trace_file)' in src['law_enforcement_sniffer/platform/vp_diag.c'], 'task 7: every trace line is synced to the card (a RAM buffer would lose the end of a crash)')
preset = src['law_enforcement_sniffer/core/vp_cc1101.c']
ok('0x18, 0x18,' in preset and 'VP_CC1101_STROBE_SCAL' in src['law_enforcement_sniffer/platform/vp_radio_hal.c'], 'task 3: MCSM0 = 0x18 (FS_AUTOCAL) and every tune ends with SCAL')
ok('378000000UL' in preset and '481000000UL' in preset, 'task 3: the external chip accepts the firmware\'s 378-481 MHz band')
ok(hashlib.sha256(Path('law_enforcement_sniffer/core/vp_text.c').read_bytes()).hexdigest() == 'beae4781a94a3d1fd9a5cde11b49b247e1f4e7dac2c4042daf064aa6de00ab3b', 'core/vp_text.c is byte-identical to 1.0.0')
defs = {m.group(1): m.group(2) for m in re.finditer(r'^#define\s+(ABOUT_\w+)\s+(.*)$', Path('law_enforcement_sniffer/core/vp_about.h').read_text(encoding='utf-8').replace('\\\n', ' '), flags=re.M)}
def value(name):
    parts = re.findall(r'"((?:[^"\\]|\\.)*)"|(ABOUT_\w+)', re.sub(r'//.*$', '', defs[name]))
    return ''.join(text if text or not ref else value(ref) for text, ref in parts)
kept = ['ABOUT_AUTHOR_NAME', 'ABOUT_EMAIL', 'ABOUT_SITE', 'ABOUT_BRAND_NAME', 'ABOUT_BIO_HEADING', 'ABOUT_BIO', 'ABOUT_STATUS_HEADING', 'ABOUT_STATUS', 'ABOUT_QUOTE', 'ABOUT_QUOTE_SOURCE']
ok(hashlib.sha256('\n'.join(value(n) for n in kept).encode()).hexdigest() == '4895597dc6e28b6e43156125826a5f1a901ee163eca0fe80aa05e8a65e849e0e', 'the Romanian About page keeps the texts of 1.0.0 (name, contacts, biography, status, quotation)')
ok(value('ABOUT_CREDIT') == 'Creat de Ciocanul lui Călin' and value('ABOUT_CREDIT_EN') == 'By Ciocanul lui Călin', 'the two pages: "Creat de" in Romanian, "By" in English (the owner\'s request of 2026-11-17)')
EOF
M="${MOM:-/root/Momentum-Firmware}"; D="$M/applications/drivers/subghz/cc1101_ext/cc1101_ext.c"
[ -f "$D" ] || { echo "SKIP (no Momentum checkout at $M)"; exit 0; }
grep -q 'define SUBGHZ_DEVICE_CC1101_EXT_E07_AMP_GPIO &gpio_ext_pc3' "$D" && grep -q 'furi_hal_gpio_write(SUBGHZ_DEVICE_CC1101_EXT_E07_AMP_GPIO, 1);' "$D" && echo "PASS task 3: in the firmware PC3 is the E07 amplifier, written 1 only to transmit" || echo "FAIL the firmware's E07 pin changed"
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
python3 -I tests/check_source_contracts.py | tail -n 1 | grep -q "^PASS: all source-contract checks" && echo "PASS the source contracts" || echo "FAIL the source contracts"
```

---

### Q74. 1.1: the build stamp: computed by the manifest, passed as one define, the same for every build of one release

**Problem**
The owner's request of 2026-11-17 (15:09): after the version number a dot and the date of the build, year, month, day, hour and minute ("1.1.0.YYYYMMDDHHMM"). The version must stay one source of truth: `APP_VERSION` is the release that `CHANGELOG.yaml`, `fap_version` and the documents carry (Q58), and the Flipper's manifest holds a major and a minor number only.

**Symptoms & Logs**
The ways a stamp goes wrong: a stamp typed into a header goes stale at the next build; `__DATE__` / `__TIME__` give another format ("Nov 17 2026", "21:30:05"), change in every object file that uses them and make two builds of the same source differ, so the byte-identical rebuild of the release controls (Q25) could never pass; a stamp longer than the room on the splash overlaps the progress bar (the version text is drawn right-aligned in the strip y 54..63, Q33). In 1.1 a build started on 2026-11-17 at 21:30 shows `v1.1.0.202611172130` on the splash, and writes `v1.1.0.202611172130 start: ...` in the start log, `Vine Politia PRO 1.1.0.202611172130: run trace. ...` at the top of the run trace and `- **Versiunea aplicației:** 1.1.0.202611172130` in the report.

**Root Cause**
The moment of the build is known to the build, not to the source; it has to enter the compilation from outside, once per build, in a form that a release can fix.

**Code Solution**
```python
# law_enforcement_sniffer/application.fam (fbt executes the manifest as Python when it reads it)
_vp_stamp = _vp_os.environ.get("VP_BUILD_STAMP") or _vp_time.strftime("%Y%m%d%H%M")
if not _vp_re.fullmatch(r"20[0-9]{10}", _vp_stamp):
    raise ValueError("VP_BUILD_STAMP must be YYYYMMDDHHMM (12 digits), not '%s'" % _vp_stamp)
App(..., cdefines=[("VP_BUILD_STAMP", _vp_stamp)], fap_version="1.1.0", ...)
```
```c
// core/vp_config.h
#define APP_VERSION "1.1.0"
#ifndef VP_BUILD_STAMP
#define VP_BUILD_STAMP 000000000000 // a host build (tests, simulator) gets no stamp
#endif
#define APP_BUILD_STAMP   VP_STRINGIFY(VP_BUILD_STAMP)
#define APP_VERSION_FULL  APP_VERSION "." APP_BUILD_STAMP
_Static_assert(sizeof(APP_BUILD_STAMP) == 13U, "the build stamp is YYYYMMDDHHMM: twelve digits");
```
The stamp is the local time of the machine that builds; `VP_BUILD_STAMP` in the environment wins, so the release script exports one stamp (the time of Romania when the release build starts) and the release, the debug and the control builds all carry it: the fresh rebuild of the controls stays byte-identical. A malformed stamp stops the build in the manifest. The splash, the start log, the first line of the run trace and the version line of the report use `APP_VERSION_FULL` (a source contract forbids `APP_VERSION` alone in the code); the splash text is at most 94 px in FontSecondary ("v" + 18 characters), so the progress bar beside it is 22 px wide (84 px up to 1.0, a `_Static_assert` keeps them apart). The release files carry it too: `dist/law_enforcement_sniffer_1.1.0.YYYYMMDDHHMM_api87.1.fap` and `VinePolitiaPRO_1.1.0.YYYYMMDDHHMM_proiect_complet.zip`; `dist/BUILD_INFO.txt` has `build_stamp=`, and `tests/verify_fap.py --expect-version 1.1.0.YYYYMMDDHHMM` finds it in the binary.

**Verification & Debugging Loop**
The block executes the manifest the way fbt does (with a stand-in `App`), with and without `VP_BUILD_STAMP` and with a malformed one, compiles `APP_VERSION_FULL` with and without the define, and, when `dist/` holds a release, checks that its name and its bytes carry the stamp of `dist/BUILD_INFO.txt`. The splash scenarios find `"v" APP_VERSION_FULL` on the screen and measure it; the mutation row `version-without-stamp` must be caught. On the device: TECHNICAL_GAPS checklist item 46.
```bash
set -o pipefail
python3 -I - <<'EOF'
import os
class App:
    kw = {}
    def __init__(self, **kw): App.kw = kw
class FlipperAppType: EXTERNAL = 'EXTERNAL'
src = open('law_enforcement_sniffer/application.fam', encoding='utf-8').read()
def run(env):
    saved = dict(os.environ)
    os.environ.pop('VP_BUILD_STAMP', None); os.environ.update(env)
    try:
        exec(compile(src, 'application.fam', 'exec'), {'App': App, 'FlipperAppType': FlipperAppType})
        return dict(App.kw['cdefines'])['VP_BUILD_STAMP'], None
    except ValueError as error:
        return None, str(error)
    finally:
        os.environ.clear(); os.environ.update(saved)
stamp = run({})[0]
print('PASS' if stamp and len(stamp) == 12 and stamp.isdigit() and stamp.startswith('20') else 'FAIL', 'without VP_BUILD_STAMP the manifest stamps the minute of the build:', stamp)
print('PASS' if run({'VP_BUILD_STAMP': '202611171930'})[0] == '202611171930' else 'FAIL', 'VP_BUILD_STAMP fixes the stamp (one stamp for every build of a release)')
print('PASS' if run({'VP_BUILD_STAMP': '2026-11-17'})[1] else 'FAIL', 'a malformed stamp stops the build')
version = open('law_enforcement_sniffer/core/vp_config.h', encoding='utf-8').read().split('#define APP_VERSION "', 1)[1].split('"', 1)[0]
print('PASS' if App.kw.get('fap_version') == version else 'FAIL', 'fap_version is the release', version, '(the manifest keeps major.minor; the stamp is in the code)')
EOF
d=$(mktemp -d /tmp/vp-q74-XXXXXX); trap 'rm -rf "$d"' EXIT
V=$(sed -n 's/^#define APP_VERSION "\([^"]*\)".*/\1/p' law_enforcement_sniffer/core/vp_config.h)
printf '#include <stdio.h>\n#include "core/vp_config.h"\nint main(void) { puts(APP_VERSION_FULL); return 0; }\n' > "$d/v.c"
gcc -std=gnu2x -Wall -Werror -I law_enforcement_sniffer -DVP_BUILD_STAMP=202611171930 "$d/v.c" -o "$d/v" && [ "$("$d/v")" = "$V.202611171930" ] && echo "PASS the define becomes APP_VERSION_FULL: $("$d/v")" || echo "FAIL APP_VERSION_FULL with the define"
gcc -std=gnu2x -Wall -Werror -I law_enforcement_sniffer "$d/v.c" -o "$d/v0" && [ "$("$d/v0")" = "$V.000000000000" ] && echo "PASS a host build without the define gets twelve zeros" || echo "FAIL the host default"
python3 -I - "$V" <<'EOF'
import sys
from pathlib import Path
version = sys.argv[1]
info, faps = Path('dist/BUILD_INFO.txt'), sorted(Path('dist').glob('law_enforcement_sniffer_*.fap'))
if not info.is_file() or not faps:
    print('PASS no release in dist/ (a source snapshot): nothing to compare')
    raise SystemExit(0)
stamp = dict(l.split('=', 1) for l in info.read_text(encoding='utf-8').splitlines() if '=' in l).get('build_stamp', '')
full = version + '.' + stamp
data = faps[0].read_bytes()
print('PASS' if faps[0].name == 'law_enforcement_sniffer_%s_api87.1.fap' % full and (b'v' + full.encode()) in data else 'FAIL', '%s carries the stamp of dist/BUILD_INFO.txt and shows "v%s"' % (faps[0].name, full))
EOF
```

---

### Q75. 1.1: a placeholder in an older CHANGELOG record would be filled with the numbers of a newer tree

**Problem**
Every number, digest and checksum that the documents quote comes from a run log of the tree it describes (Q58): the documents are written with placeholders and `tests/fill_doc_tokens.py` fills them. `CHANGELOG.yaml` is different from the other documents: it keeps one record per release, and the records of older releases are history, delivered with their own numbers.

**Symptoms & Logs**
While the documents of 1.1.0 were compared with the delivered 1.0.0, the working copy of `CHANGELOG.yaml` turned out to carry placeholders in the record of 1.0.0 (VP-194, the verification record, and VP-195, the build record), where the delivered file has `140 mutation-control rows; 2,131,259 logic checks`, the digest `a7ca1363...` and the `.fap` of 93,352 B. The filler fills every placeholder of a document, so the release run of 1.1.0 would have written the numbers, the digest and the checksums of 1.1.0 into the record of 1.0.0, and `tests/fill_doc_tokens.py --check` would have accepted it, because the values matched the logs of the tree in front of it.

**Root Cause**
The working copies of the documents are made from the previous release's templates; a template of a record that has since become history still had its placeholders. Nothing said which part of a document may be filled.

**Code Solution**
```python
# tests/fill_doc_tokens.py
def changelog_history_has_tokens(text: str) -> list[str]:
    starts = [m.start() for m in re.finditer(r'^  - version: "', text, flags=re.M)]
    return sorted(set(TOKEN.findall(text[starts[1]:]))) if len(starts) > 1 else []
...
history = changelog_history_has_tokens(texts["CHANGELOG.yaml"])
if history:
    raise Problem(f"CHANGELOG.yaml: placeholders below the newest version would overwrite the record of an older release: {history}")
```
The record of 1.0.0 is back as it was delivered (the history part of the 1.1.0 CHANGELOG is the delivered file from the record of 1.0.0 down, byte for byte). No delivered document was affected: the defect was in the working copy and was found before the release run. The same filler caught this entry once: the block below first wrote its test placeholder whole, the filler of the release filled it like any other, and the block failed in the release run; a document that must show a placeholder to a program builds it at run time.

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
import importlib.util, re
spec = importlib.util.spec_from_file_location('fdt', 'tests/fill_doc_tokens.py')
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
tok = '{' * 2 + 'LOGIC_CHECKS' + '}' * 2  # built here: written whole, the filler of the documents would fill it in this block too
newest = '  - version: "1.1.0"\n    added:\n      - id: VP-204\n        description: ' + tok + ' checks\n'
older = '  - version: "1.0.0"\n    added:\n      - id: VP-194\n        description: ' + tok + ' checks\n'
print('PASS' if m.changelog_history_has_tokens('versions:\n' + newest + older.replace(tok, '2,131,259')) == [] else 'FAIL', 'a placeholder in the newest record is filled')
print('PASS' if m.changelog_history_has_tokens('versions:\n' + newest + older) == ['LOGIC_CHECKS'] else 'FAIL', 'a placeholder in an older record is refused')
text = open('CHANGELOG.yaml', encoding='utf-8').read()
starts = [x.start() for x in re.finditer(r'^  - version: "', text, flags=re.M)]
history = text[starts[1]:]
print('PASS' if 'a7ca13636ef8f6d04a812d99f014caadf261891328bfacb55ad4f353110c29ff' in history and '93,352 B' in history and '2,131,259 logic checks' in history else 'FAIL', 'the record of 1.0.0 is the delivered one (its digest, its .fap, its numbers)')
print('PASS' if not re.search(r'\{\{[A-Z0-9_]+\}\}', history) else 'FAIL', 'no placeholder below the newest record')
EOF
```
