# Changelog

Vine Politia PRO. Generated from `CHANGELOG.yaml` by `tests/gen_changelog_md.py`: do not edit it by hand. The YAML file keeps the full technical text of every entry
(the first sentence is shown here) and the unique id of every change.

## 2.0.0 - 2026-11-25

### Added

- **VP-216** - CC1101 at 380-385 MHz (task 1 of the owner, 2026-11-25).
- **VP-217** - PLL lock check after every calibration, on both chips: FSCAL1 = 0x3F means no lock (SWRS061, errata SWRZ020). vp_cc1101_spi_calibrate() returns VpCc1101LockOk / VpCc1101LockFailed / unreadable; on no lock the other VCO core is tried once; a channel locked by neither core is not ...
- **VP-218** - Preset for a narrow receive filter (21 register pairs, 23 since VP-225): TEST2 0x81, TEST1 0x35 and FIFOTHR 0x47 (ADC retention), the values SmartRF gives for a filter below 325 kHz; MCSM0 0x18 -> 0x08 so that the chip no longer calibrates a second time on IDLE -> RX (about 720 ...
- **VP-219** - GPS row locked when no external dev board answered at the start (Off, LEFT / RIGHT / OK ignored, note "Works only with an external dev board." in every language); with a board the row is an On / Off switch, key gps=on|off in settings.cfg, default off; 1-bit GPS icon ...
- **VP-220** - The disclaimer is the head of the Settings list, under the title and before the first row, up to three lines (118 px) in all fourteen languages; navigation in pixels with a head stop (core/vp_settings_nav.c blocks.head, head_top).
- **VP-223** - The sound without a thread of its own (request B of 2026-11-25): platform/vp_sound.c renders the siren, its preview and the confirmation beep from a periodic FuriTimer of the firmware's timer service. vp_sound_request() starts a sound at once from the thread that asks (the radio ...
- **VP-224** - Short stage codes (request B): the start, the radio probe, the radio worker and the GPS write codes instead of sentences to the serial log and trace.txt (B00 .. B101, BA .. BV, R00 .. R02, RP0 .. RP9, RPE, G01, G02, the stack watermarks S00 .. S12 followed by the free bytes, OP+ ...
- **VP-225** - Preset (request B, the owner's choice on TI DN022 / DN505 / SmartRF, 23 register pairs): MDMCFG4 0xF7 -> 0xF5 (the same 58 kHz filter, DRATE_E 5), MDMCFG2 0x04 -> 0x00 (2-FSK, no sync word, no carrier sense), AGCCTRL2 0x07 -> 0x03 and AGCCTRL1 0x00 -> 0x40 (SmartRF's narrow-band ...
- **VP-230** - One transmission = one alert. core/vp_txtrack.c follows one transmission per band (TETRA uplinks, PMR446): a first confirmation is New, the detector's re-announcement of a held carrier is Repeat (a "Still active" line, no alert), a window TX_RECENTER_DB above the centre moves ...
- **VP-231** - Exact centring: a new transmission re-measures the confirmed channel and its grid neighbours (+-1 TETRA channel with a whole TDMA frame per window, +-2 PMR channels with the PMR window); a neighbour becomes the centre only TX_CENTER_DB above it and past its threshold, never a ...
- **VP-232** - Radar: three pills in the order TDL, TUL, PMR (x = 0, 43, 86; icons t_dl, t_ul, t_pmr), one event per transmission.
- **VP-233** - Settings: Reset Settings row (every choice back to its default through its own setter), ui/vp_settings_reset.c; core/vp_settings_text.c holds the numbers of the screen as text. 22 rows.

### Fixed

- **VP-221** - Image size: the table of the built-in texts is one block with 16-bit offsets (X-macro VP_STRINGS in core/vp_lang.c, 736 B of pointers gone) and the longest log lines are shorter; the image is 73,907 B, under the 74,000 B limit (tests/verify_fap.py).
- **VP-226** - Image and heap (request B): the accelerometer, the splash, the buzzer thread and the long stage texts are gone; the image is 67,935 B (README section 7).
- **VP-227** - A lastrun.txt of an earlier version that names the accelerometer probe (bit 2, VP_OP_RETIRED) is read with that bit dropped: the other switched-off features stay off, nothing is in flight for the removed probe.
- **VP-229** - Tests only (the app is unchanged).
- **VP-234** - A handset next to the Flipper no longer gives about 20 alerts in 3 seconds on neighbouring channels (the skirt of the 58 kHz filter and the TDMA burst of one slot in four made each channel drop and confirm again).

### Breaking changes

- About accordion "By Ciocanul lui Calin": the page is Romanian in every language; the English page and its constants (ABOUT_*_EN) are deleted from the sources and from the binary (VP-222). The GPS is Off by default and locked without an external board; a settings.cfg with gps=on is refused on such a unit.
- Request B (VP-228): removed the accelerometer and Shake to Mute (workers/vp_motion, core/vp_shake, the settings row, the radar's ACC field, images/s_shake.png, every I2C call, VpOpMotionProbe, the keys row_shake and radar_acc_off of the packs), the splash (ui/vp_view_splash, images/splash.png, the overlay switches SPLASH_*, tests/check_splash.py, the nooverlay simulation): the app starts on the radar, and the thread LesBuzzer (workers/vp_buzzer, BuzzerFlag). The settings list has 30 rows (23 shown with the Custom band off). The stage lines of trace.txt and the serial log are codes (VP-224).
- **VP-235** - The Custom band (range or list, CSV import, the frequency editor, the CU pill, custom.cfg) and the Custom siren sound (WAV file, duration, tone rows) were removed at the owner's request (2026-12-02), with all the code only they used (core/vp_custom.*, core/vp_wav.*, workers/vp_radio_custom.*, platform/vp_wav_*.*, ui/vp_view_freq_edit.*, the file browser). Modes: Hybrid, Tetra, PMR. A settings.cfg of 2.0 with the retired keys (siren_tone, sound_mode, wav_duration, wav_path, custom, custom_source, custom_start, custom_end) still loads, saved_mode=custom reads as hybrid; custom.cfg on the card is never read and never deleted.
- **VP-236** - The data band (384.000-385.000 MHz: its detection profile, its scan lane, the DATA banner, the DT pill) was removed: those channels are ordinary TETRA uplinks and are judged by the transmission tracker. A held carrier is one alert; the "Still active" re-announcements are log lines only (no alert, no vibration, no counter).
- **VP-237** - New row "Auto Scan" (Off / 30 / 60 / 90 m, Off by default; the old Remember Mode slot, row 2 of 22): the radio worker asks for the full calibration of BACK long (workers/vp_radio_worker.c: worker_auto_scan_due) when the period has passed and no transmission, alert or calibration is on; any calibration restarts the clock. Every setting is persistent now: mode, threshold, sensitivity, manual level, mute, stealth, siren volume and Auto Scan are mirrored into settings.cfg (vp_state_sync_prefs_locked) at every change and restored at the start (stealth switches the backlight off again). remember_mode is retired (the mode is always kept; a 2.0 file with it loads, saved_mode is read as mode). Fixed (found by the simulation): the centring of a new transmission looked one channel around the first channel to confirm; a handset two channels away from it (a strong PTT lights 2-3 channels) was announced on the neighbour (TX_CENTER_STEPS: it walks up to three channels towards the strongest one; a neighbour that missed a TDMA burst is measured twice).
- **VP-238** - Custom melody: rows "Custom" (On / Off) and "Custom File" (LEFT / RIGHT through the .csv of sounds/, the full name in a note under the row) right after Siren Volume; settings.cfg keys sound_type=builtin|custom and custom_file=<base name>. core/vp_melody.c: strict grammar (header freq_hz,freq_end_hz,duration_ms,volume_pct; directives repeat_count and pause_between_cycles_ms; ASCII, LF / CRLF), fixed table of 64 steps, frame of a moment by halves, glide every SIREN_STEP_MS; limits 2048 B, 100..5000 Hz, 10..5000 ms in whole frames, volume 0..100 % of Siren Volume, the whole sound <= 10 s. platform/vp_melody_store.c: sounds/ and the example (FSOM_CREATE_NEW, only into a folder without .csv), one folder pass per key, heap asked first (vp_heap_allows), one log line per refused file. platform/vp_sound.c: the session keeps the melody it started with; a new one is swapped in after the reap (furi_timer_flush). Fourteen languages: row_custom, row_custom_file, custom_no_file, custom_invalid. Reset Settings: builtin, no file chosen, the files stay.
- **VP-239** - Tests: tests/test_melody.inc (grammar, every refusal with its line, limits at and past each edge, frames of a glide up and down, pauses, cycles, the end, a late timer, settings.cfg round trip, rows and note); simulator scenarios melody_example_fallback, melody_custom, melody_missing (folder listing modelled in tests/sim/sim_impl.c); release step custom_sound; the settings tests follow the 24 rows.
- **VP-240** - Custom File row as a browser (request of the owner, 2026-12-03): LEFT / RIGHT show the previous / next file and play it at once (Custom On or Off) from the audition slot of the sound (VpMelodySlotAudition, one cycle) or, for a file that is not valid, the error beep (VpSoundError: 400 Hz, 90 - 70 - 90 ms, core/vp_siren.c vp_error_beep_frame); OK applies the shown file (custom_file, Custom On, confirmation beep), plays the file in use again, or gives the error beep. A browsing key cuts the settings sound before it (`cut`, fade-out) and replaces what waited, never a siren. Leaving the row shows the file in use again (vp_melody_store_browse_end). New text custom_ok_hint ("OK = use it") in fourteen languages; the pill is raised while a file is shown and not applied. The owner's sound_of_da_police.csv is a host test and a second example in docs_2_1.
- **VP-241** - docs_2_1/melodii_politie/: fourteen ready melodies (siren patterns of several countries: two-tone, hi-lo, wail, yelp, phaser, air horn; Morse POLITIE; original jingles; the owner's sound_of_da_police.csv), made by tools/make_melodies.py. No copyrighted tune is transcribed. tests/check_melody_files.py compiles core/vp_melody.c for the host (ASan + UBSan) and checks every shipped .csv and its name with the app's own parser; release step melody_files.

### Deprecated

- No feature is deprecated. MCSM0 0x18 is no longer used by the app's presets (0x08). The key shake= of settings.cfg is skipped like any unknown key (a file of a 2.0 beta keeps working) and no longer written.

### Roadmap

- Measure on a bench what this release only models: the PLL lock at 380-385 MHz on real chips (KNOWN_ISSUES KI-01, KI-02), the effect of TEST2 / TEST1 / FIFOTHR on sensitivity (KI-05), the RSSI of the first window sample (KI-04).
- Possible later: a per-channel cache of FSCAL1-3 (TI fast hopping, external chip only: the firmware calibrates the internal one at every tune), a GPS configuration command set.

## 1.1.0 - 2026-11-17

### Added

- **VP-198** - The 5 V of the GPIO header for the external module (from the review of task 3 of the audit of 2026-11-13; the firmware's own Sub-GHz app does the same before it looks for an external CC1101), with the rule the owner asked for on 2026-11-17: the app switches the 5 V of pin 1 on ...
- **VP-199** - GDO2 of the external module is driven high (IOCFG2 = HW | INV, a constant 1) while the module is in use and released to high impedance before it is put to sleep, as the firmware's cc1101_ext driver does in RX and in IDLE. Up to 1.0 GDO2 was left in high impedance while the ...
- **VP-200** - Failover to the internal CC1101 (audit task 3): a module that stops answering for good gives its pins and its 5 V back, and the Flipper's own chip measures from then on (vp_radio_hal_fail_over, asked first in every pass of the radio worker).
- **VP-201** - Settings row "Safe mode" after "Debug trace" (audit task 6; "Mod sigur" / "Safe Mode" since VP-208): it shows On while a feature is switched off after a crash (lastrun.txt q= not 00) and Off otherwise.
- **VP-202** - An alert ends the splash (audit task 4): vp_splash_done() returns true as soon as an alert is shown (vp_state_alert_active), so a detection in the first 2.9 s is on the radar at once.
- **VP-203** - Tests and tools of the audit part of 1.1: the SPI primitives of the external chip moved from vp_radio_hal.c into the new platform/vp_cc1101_spi.c (the HAL would have passed 400 lines); the source contracts know the split (the bus is used by the SPI primitives only, they are ...
- **VP-208** - Two languages on the screens, Romanian and English (the owner's request of 2026-11-17, "a full bilingual interface"; Romanian at the first start, by his answer).
- **VP-209** - The settings row "RO/EN" (the owner's request of 2026-11-17, 15:09): a switch with two positions, RO at its left end and EN at its right end (LEFT / RIGHT on the row, like every other switch of the list); the label is the same in both languages, so whoever cannot read the screen ...
- **VP-210** - The About page in two versions, Romanian and English (the owner's request of 2026-11-17: "two pages, one in English, one in Romanian"); the language of the screens picks the page and the label of the last row of the settings. core/vp_about.c holds one page per language: the ...
- **VP-211** - The Markdown report in the language of the screens at the moment of the export (the owner's request of 2026-11-17: "the exported report in the active language").
- **VP-212** - The siren tone "Orga" (the specification attached on 2026-11-17: a short organ theme in D Hijaz).
- **VP-213** - A build stamp after the version (the owner's request of 2026-11-17, 15:09: "after the version number a dot and the date: year month day hour minute").
- **VP-214** - Tests and tools of the second part of 1.1.
- **VP-204** - Verification record of this tree (numbers from the run logs of this session, see TECHNICAL_GAPS 8): 183 mutation-control rows; 2,312,408 logic checks; 298 source contracts; 86 files and 222 project includes in the architecture check; 83 CC1101 constant checks; 50 firmware-fact ...
- **VP-205** - Build record.

### Fixed

- **VP-206** - The texts about 380-385 MHz (audit task 1): section 5 of the report ("Limitări" / "Limitations"), the start log and the log of the uplink pass said that reception below 387 MHz is not guaranteed and was not confirmed on a device.
- **VP-207** - The motion probe waits for the start-up probe of the radio without a time limit (audit task 4).
- **VP-215** - Release tooling: the working copy of CHANGELOG.yaml for 1.1 carried placeholders in the record of 1.0.0 (VP-194, VP-195), and tests/fill_doc_tokens.py fills every placeholder of a document, so the record of the delivered 1.0.0 would have been written with the numbers, the digest ...

### Breaking changes

- The screens start in Romanian (VP-208): 1.0 showed them in English. The row "RO/EN" switches to English, and the choice is kept in settings.cfg. The mode MONITOR_UL is shown as "TETRA" in both languages (1.0: MONITOR_UL on the radar, MON_UL in the list).
- The report is written in the language of the screens (VP-211): with English chosen, its headings, labels and sentences are English (1.0 wrote Romanian only). A program that reads the Romanian headings must know both; the default language keeps the Romanian report of 1.0.
- The settings list has 23 rows (VP-201, VP-209, VP-212): "Ton sirena" / "Siren Tone" follows the siren volume, "Mod sigur" / "Safe Mode" follows "Debug trace", "RO/EN" follows it, then the separator and the About row; the labels are new in both languages.
- The version the app shows and writes carries the build stamp (VP-213): "v1.1.0.YYYYMMDDHHMM" on the splash and in the start log, "1.1.0.YYYYMMDDHHMM" in the trace and the report; a tool that read "v1.0.0" must accept the stamp.
- A lost external module is replaced by the internal chip for the rest of the run (up to 1.0 the app kept it and measured nothing until it answered again); its levels before and after the loss are not comparable, which the report says (VP-200).
- A start-up probe of the radio that takes longer than 3 s delays the probe of the accelerometer by as long as it takes (VP-207); MOTION_START_WAIT_MS no longer exists.
- The app switches on the 5 V of the GPIO header for the probe when nobody else has it on (VP-198): a device on the header that is fed from pin 1 gets power for 50 ms at every start even when no CC1101 answers (it is switched off again at once).

### Deprecated

- MOTION_START_WAIT_MS and the log line "MOTION: the radio worker did not finish within ... probing I2C anyway" are gone (VP-207).
- The fixed English names of the screens are gone, replaced by the language tables (VP-208, VP-211): vp_siren_level_name() (core/vp_siren.c; now vp_lang_siren_level), vp_radio_source_label() and vp_radio_source_label_ascii() (core/vp_cc1101.c; now vp_lang_antenna on the screens and the antenna texts of core/vp_report_text.c in the report), vp_export_result_text() (core/vp_report.c; now vp_lang_export_result), ABOUT_ROW_LABEL and its hand-folded twin ABOUT_ROW_LABEL_ASCII (core/vp_about.h; now ABOUT_CREDIT and ABOUT_CREDIT_EN, folded for the font by vp_settings_label). vp_author_info() and vp_about_blocks() take the language. vp_mode_name() stays: it is the English name of the logs.

### Roadmap

- Run 1.1.0 on the Flipper with the AIO board V1.4: the log must show "External module: 5 V on the GPIO header switched on for the probe" (or "was already on" when "5V on GPIO" is on) and then either "External CC1101 answered on ..." or "Radio: internal CC1101 (no external module ...
- On the device: the splash shows "v1.1.0." and the stamp of the build, the screens are Romanian at the first start, RO/EN switches every screen and survives a restart, the organ theme sounds like the specification on the piezo (TECHNICAL_GAPS checklist items 43-46).
- Run it where the hump of 381.45 MHz is (0.9.3, VP-185) and send the report.
- The audit items that were not adopted are listed with the reasons in AUDIT_REPORT.md (section "Audit of 2026-11-13"); a measurement on the device can reopen the +5 dB offset and the multi-pass discovery.

## 1.0.0 - 2026-11-12

### Added

- **VP-190** - Three modes in the order of the owner's request: HYBRID > MONITOR_UL ("Tetra") > PMR. The order of the AppMode enum is the order of the screen (ModeHybrid = 0, ModeMonitorUl, ModePmr) and the value index of the settings row "Mode", so the radar, the settings and the start cannot ...
- **VP-191** - LEFT / RIGHT no longer wrap: vp_mode_next() stops on PMR, vp_mode_prev() stops on HYBRID (the modulo of 0.9.3 is gone); a value that is not a mode gives MODE_AT_START. The settings row "Mode" has the same three values, and the firmware's VariableItemList never wraps, so it stops ...
- **VP-196** - A start without a usable uplink list runs the full calibration by itself, the one BACK long starts (the owner's message of 22:49): vp_app_alloc() asks for CalibrateFull when no list was loaded or the list holds no uplink (a missing file, a file without an uplink, uplink.cfg and ...
- **VP-193** - Tests: logic tests of the order, both ends, many presses and a value that is not a mode; the scenario pmr_hybrid walks the keys on the radar (start in HYBRID, RIGHT twice to PMR, RIGHT on PMR does nothing, LEFT twice to HYBRID, LEFT on HYBRID does nothing, six presses each way) ...
- **VP-194** - Verification record of this tree (numbers from the run logs of this session, see TECHNICAL_GAPS 8): 140 mutation-control rows; 2,131,259 logic checks; 267 source contracts; 76 files and 190 project includes in the architecture check; 79 CC1101 constant checks; 44 firmware-fact ...
- **VP-195** - Build record.

### Fixed

- **VP-197** - The motion worker could start its I2C probe while the start-up probe of the radio worker was still open (since 0.9.1). radio_ready was published inside vp_radio_hal_init() (publish_radio), before the preset of the internal chip, before vp_diag_leave(VpOpRadioProbe) and before ...

### Breaking changes

- The mode SCAN_DL no longer exists (VP-192): the stations are discovered by the full calibration only (BACK long, or the settings row "Calibrate + discover"), which sweeps the 200 downlink channels, re-measures the candidates and saves the uplink of every carrier it confirms. A sweep without end is no longer possible. The owner called the fourth mode redundant with BACK long (2026-11-12).
- The start mode is HYBRID, also with a saved list (it was MONITOR_UL with a list and SCAN_DL without one). "Clear uplink list" keeps the mode (it switched to SCAN_DL).
- In the report, a downlink found by the discovery is "prag depășit"; up to 0.9.3 a downlink detected by SCAN_DL counted as "eveniment confirmat". An event is now always an alert on a monitored uplink or PMR channel.
- A start without a usable list runs the full calibration (about 16 s in the simulator) before the radar measures, instead of the quick one (an estimate of 2.4 s) followed by SCAN_DL (VP-196). A start with a list is unchanged.
- The version is 1.0.0 (SemVer, as this file requires); the Flipper's app information shows 1.0 (fbt stores the major and minor number of fap_version).

### Deprecated

- **VP-192** - SCAN_DL removed: the downlink case of the scheduler, the discovery branch of the radio worker (worker_register_downlink) and the field Scheduler.scan. The downlink sweep, its confirmation and the save of the list live in the full calibration (workers/vp_calibration.c), which is unchanged.

### Roadmap

- Run 1.0.0 on the Flipper: the radar must start with "Mode: HYBRID"; LEFT must do nothing there; RIGHT twice must reach PMR and RIGHT again must do nothing (TECHNICAL_GAPS checklist item 36).
- Run it where the hump of 381.45 MHz is (0.9.3, VP-185) and send the report.
- 1.1: the UI-hardening round (TECHNICAL_GAPS 6c), saved settings, first run with the AIO board V1.4.

## 0.9.3 - 2026-11-12

### Added

- **VP-186** - Settings row "Debug trace" (On / Off, after "Antena"): Off stops the lines of the run trace (trace.txt) until it is switched on again; switching off and on is itself written to the trace; the END line of a clean exit is always written, so a clean run is never taken for a crash.
- **VP-187** - Tests: tests/test_baseline.inc replays the values measured on the device (the centre and the edge of the hump do not alert, a handset 15 dB over the hump does, a quiet channel is judged as before, a late steady carrier is adopted, a moving one is not, a strong steady signal is ...
- **VP-188** - Verification record of this tree (numbers from the run logs of this session, see TECHNICAL_GAPS 8): 132 mutation-control rows; 2,131,874 logic checks; 267 source contracts; 76 files and 190 project includes in the architecture check; 79 CC1101 constant checks; 44 firmware-fact ...
- **VP-189** - Build record.

### Fixed

- **VP-185** - False TETRA uplink alerts from a source that is always there.

### Breaking changes

- AUTO threshold: a channel that carries a steady signal weaker than -75 dBm is no longer reported for it. The resting level is learnt again at every start (it is not stored).
- The settings list has 20 rows (the Debug trace row after Antena).

### Roadmap

- Run 0.9.3 where the hump of 381.45 MHz is: the rows 381.2375 - 381.6375 MHz of the report must no longer show "eveniment confirmat" unless a handset was really there.
- Find what the hump is: the same place with the Flipper moved, or another receiver (the AIO board), says whether it is the Flipper's own spur or a real source.
- 0.9.4: the UI-hardening round (TECHNICAL_GAPS 6c), saved settings, first run with the AIO board V1.4.

## 0.9.2 - 2026-11-12

### Added

- **VP-173** - The run trace ("flight recorder") on the SD card: before every start-up stage, probe step and risky operation the app writes one line to /ext/apps_data/vine_politia/trace.txt and syncs it, so the last line is the last point the run reached (core/vp_trace.c formats the line ...
- **VP-174** - Where the trace starts and what it covers. vp_diag_open() is now the FIRST call of vine_app_main (it was in stage D of vp_app_alloc), so the entry, stages A to C and the first stack line are in the trace.
- **VP-183** - The simulator keeps the rows of its VariableItemList the way the firmware does: in the firmware's own lib/mlib array (so the block grows where the firmware's grows), moved like Furi's realloc(), with the old block wiped and kept; every call that receives a pointer into a block ...
- **VP-184** - tests/check_firmware_facts.py (step fw_facts of the release checks, also in the CI workflow): the facts about the firmware that the settings list depends on, read from the firmware's sources and measured by running its m-array.h with its VariableItem struct: rows by value, the ...
- **VP-175** - Tests for the trace. tests/test_trace.inc (the exact line, the longest header, the cut marker, control characters, every byte value, NULL arguments, a buffer that is too small, the limit of 400 lines, 3,000 random lines); the simulation scenarios trace_clean_run (stages in ...
- **VP-176** - Documentation.
- **VP-177** - Verification record of this tree (numbers from the run logs of this session, see TECHNICAL_GAPS 8): 126 mutation-control rows; 2,126,930 logic checks; 267 source contracts; 76 files and 189 project includes in the architecture check; 79 CC1101 constant checks; 44 firmware-fact ...
- **VP-178** - Build record.

### Fixed

- **VP-180** - The start-up BusFault of 0.9.0 and 0.9.1: dangling row pointers of the settings list.
- **VP-181** - Rows changed outside the list's own callbacks (the tick that updates "Export Report Now" and "Antena", the copy of the state when the screen is opened) are now changed with the model of the list locked (view_get_model / view_commit_model of the list's view).
- **VP-182** - External CC1101, after an SPI access failed: the HAL assumed that the chip was in IDLE and went on to tune, flush and receive.
- **VP-179** - The diagnostics of 0.9.1 could not locate a start-up crash without a USB cable and a terminal: the BOOT and STACK lines went to the serial log only, the breadcrumb on the card says which operation was in flight (the start, as a whole) and the firmware's crash screen shows only ...

### Breaking changes

- The app writes up to three more files in /ext/apps_data/vine_politia/: trace.txt (only while it runs), last_trace.txt and crash_trace.txt, and it syncs the card after every trace line (about as many syncs as there are lines in a start; the time this takes on a real card is not measured, TECHNICAL_GAPS 3).
- The source macros VP_STAGE and VP_LOG_CURRENT_STACK no longer exist (vp_diag_stage() and vp_diag_log_stack()); the field VineApp.settings_item[] no longer exists (no pointer to a row of the settings list may be kept). The stage and stack log lines on the serial port keep their text.

### Roadmap

- First run of this version on the real Flipper Zero.
- Every firmware module the app keeps a result of gets a line in tests/check_firmware_facts.py before it is used, and the simulator's fake of it is written from the firmware's source, not from its header.
- 0.9.3: the UI-hardening round (confirmation for destructive rows, transient feedback for the calibrate rows, the shake row without a sensor, the key legend of the radar; TECHNICAL_GAPS 6c), a persistent GDO0 binding and saved settings.

## 0.9.1 - 2026-11-11

### Added

- **VP-158** - The scan report is a Markdown document and the CSV is gone. core/vp_report_md.c (the layout), core/vp_md.c (escaping and the validator) and core/vp_datetime.c replace core/vp_csv.c and core/vp_report_csv.c; the row "Export CSV at exit" is now "Report at exit". The file is ...
- **VP-159** - Report content rules (core/vp_report_md.c, core/vp_about.h).
- **VP-160** - Checked, incremental write of the report (platform/vp_report_storage.c).
- **VP-161** - Breadcrumb and safe mode against a crash that leaves nothing to read (core/vp_safemode.c, platform/vp_diag.c, one-line file /ext/apps_data/vine_politia/lastrun.txt, format "VP1 a=<HEX2> q=<HEX2> l=<HEX2> c=<dec>").
- **VP-162** - Staged log for the start-up (vine_politia.c, app/vp_app.c, workers).
- **VP-163** - Hardware bisection switches and one risky operation at a time (core/vp_config.h, platform/vp_radio_hal.c, workers/vp_motion.c).
- **VP-164** - Section 7 of the report ("Diagnostic tehnic") and the stack watermark of the main thread.
- **VP-165** - Tests for the above. tests/test_safemode.inc (breadcrumb parser / formatter / recovery), tests/md_validate.inc (an independent Markdown validator that does not share code with the formatter), tests/check_report_md.py (builds the sample report with the real formatter and compares ...
- **VP-166** - Documentation of the audit.
- **VP-167** - tests/check_docs.py tells a source snapshot from a release artifact (VP-AUD-005).
- **VP-168** - Verification record of this tree (numbers from the run logs of this session, see TECHNICAL_GAPS 8): 109 mutation-control rows; 2,123,060 logic checks; 257 source contracts; 74 files and 186 project includes in the architecture check; 79 CC1101 constant checks; 1,846 Markdown ...
- **VP-169** - Build record.

### Fixed

- **VP-170** - VP-AUD-004: the motion worker returned from inside its loop when the sensor stopped answering, so motion_power_down() was skipped on that path and the chip stayed awake.
- **VP-171** - VP-AUD-006: the report export had no end-to-end validation (the CSV self-check of the audit environment could not even start the simulation).
- **VP-172** - Source-size rule (no .c file longer than 400 lines, tests/check_architecture.py): core/vp_report_md.c had grown to 535 lines.

### Breaking changes

- The report is a .md file in /ext/apps_data/vine_politia/reports/ and no longer a .csv: a reader (script, spreadsheet import) written against 0.9.0 has to be replaced. The name pattern is VinePolitia_YYYY-MM-DD_HHMMSS.md (or VinePolitia_R<8 hex>.md without a usable clock).
- The settings row "Export CSV at exit" is called "Report at exit"; the app writes a new file /ext/apps_data/vine_politia/lastrun.txt on every start. After a crash it switches the risky features off until that file is deleted.
- vp_radio_hal_init() takes a second argument (probe_external); the CSV note values of 0.9.0 (VP-157) no longer exist.

### Roadmap

- First run on a real Flipper Zero with the log open: read the last BOOT / STACK line before a reboot, then follow the bisection plan of README.md section 9 (one change per build).
- First run with the AIO board V1.4: which chip-select wiring answers (PA4 or PC3), the GDO0 edge, the level against the internal chip, and the reception of 380-385 MHz, which is below the 387 MHz that Texas Instruments specifies for the CC1101 (VP-AUD-007).
- 0.9.2: the UI-hardening round (confirmation for destructive rows, transient feedback for the calibrate rows, the shake row without a sensor, the key legend of the radar; TECHNICAL_GAPS 6c), a persistent GDO0 binding and saved settings.

## 0.9.0 - 2026-11-08

### Added

- **VP-134** - Back long = full recalibration (core/vp_keys.c, vp_radar_key): 200 downlink + 200 uplink + 16 PMR channels with discovery.
- **VP-135** - OK long opens the settings list (it was DOWN long in 0.8.2; DOWN long and LEFT long now do nothing).
- **VP-136** - Three-band calibration (workers/vp_calibration.c).
- **VP-137** - Progressive sonar and a progress bar that covers every phase (core/vp_feedback.c, platform/vp_alert.c). vp_sonar_interval_ms() is linear from SONAR_START_INTERVAL_MS (900 ms at 0 %) to SONAR_END_INTERVAL_MS (160 ms at 100 %), integer only, never zero, never rising. ...
- **VP-138** - Settings list of 19 rows: Mode, Threshold, Sensitivity, Manual dBm, Mute alerts, Stealth, Shake = mute, Siren volume, Calibrate (quick), Calibrate + discover, Clear uplink list, Export CSV at exit, Export Report Now, Noise DL, Noise UL, Noise PMR, Antena (read-only), a ...
- **VP-139** - About screen (ui/vp_view_about.c, core/vp_about.c, core/vp_text.c, key logic vp_about_key in core/vp_keys.c).
- **VP-140** - Data band 384.000-385.000 MHz (core/vp_config.h DATA_*, core/vp_channels.c, core/vp_profile.c).
- **VP-141** - Shake gesture rebuilt (core/vp_shake.c, workers/vp_motion.c).
- **VP-142** - Siren rebuilt (core/vp_siren.c, workers/vp_buzzer.c, platform/vp_alert.c).
- **VP-143** - CSV scan report on the SD card (core/vp_report.c, vp_report_csv.c, vp_csv.c, platform/vp_report_storage.c).
- **VP-144** - Dual radio: the Flipper's own CC1101 or an external CC1101 module (Ebyte E07 on the Flipper AIO board) (platform/vp_radio_hal.c and .h, core/vp_cc1101.c and .h, calls moved out of platform/vp_radio.c).
- **VP-145** - A lost module never produces a level.
- **VP-146** - Read-only settings row "Antena" ("Externa" / "Interna" on the ASCII font) and the last CSV column "Antenna" ("Externă" / "Internă") on every row, taken from VineApp.active_radio.
- **VP-147** - Author data in the places that carry them: manifest fap_author "Călin Cătălin Alexandru", the header of vine_politia.c, the About screen, the CSV author columns and the README. The biography ("DESPRE MINE") and the personal status line are on the About screen and in the README ...
- **VP-148** - tests/check_stack_frames.py (new): measures the stack frame of every function the app runs on a small stack from the ARM objects (-fstack-usage) and enforces a budget per thread: the GUI service thread has 2 KB, so the draw callbacks of the radar and About views are held to a ...
- **VP-149** - tests/check_cc1101_constants.py (new): compares the SPI header bits, strobes, status-register and register addresses, the frequency formula and the 46-byte RSSI preset of core/vp_cc1101.c with the CC1101 datasheet values and the Momentum sources; tests/test_cc1101.inc holds the ...
- **VP-150** - Test infrastructure of the release: the mutation controls (each copies the project, applies one deliberate defect and requires a failing exit code, after the unmodified copy passed the same tool; fast rows for the architecture, the contracts, the API symbols, the logic and the ...
- **VP-151** - Release build record.

### Fixed

- **VP-152** - GUI-thread stack overflow risk in the About screen found by check_stack_frames.py before release: the first draw callback kept its wrapped-text tables on the stack, a frame of 1856 B measured on the ARM object, on a thread whose whole stack is 2 KB ...
- **VP-153** - A mutation-control escape found and closed: removing the status-state check from get_rssi (control hal-rssi-state-unchecked) was not caught, because in every scenario that kills the module the next tune fails first and the read is never reached.
- **VP-154** - Documentation and grammar.
- **VP-155** - The KB runner (tests/run_kb_checks.py) failed to see a Python traceback printed by a block whose shell part went on and exited 0, so the siren entry (Q37) had reported ok while its Python part raised.
- **VP-156** - Data race in the test model, found by the TSan run of the simulation: the fault controls of the external chip model (so_stuck_high, dead_after, die_after_rssi) and its access counter were plain fields written by the scenario thread and read by the radio worker.
- **VP-157** - Five compiled strings changed in the grammar pass, so the tests that compare them changed with them: the CSV notes `audio_not_analyzed` and `..._labeled_data_by_band_plan_only...` (core/vp_report_csv.c), the two log lines "below the CC1101's specified range" (app/vp_app.c ...

### Breaking changes

- Keys: OK long opens the settings (DOWN long did in 0.8.2) and Back long starts a full recalibration instead of leaving the app (Back short leaves); the hidden message of OK long no longer exists.
- LEFT long no longer deletes the saved uplink list (it did from 0.6.0 to 0.8.2): the only way is the settings row "Clear uplink list". DOWN long and LEFT long do nothing.
- The siren sound is played by the application (a buzzer thread, three rising whoops) and ignores the sound setting of the Flipper; its volume is the row "Siren volume" (Off, Low, Mid, High). The notification sequence keeps only the lights and the vibration.
- A shake toggles MUTE (it toggled stealth in 0.8.2); the detector was rewritten (four strokes of at least 700 mg inside 1,200 ms, gravity removed), so the old gesture of three spikes no longer triggers it.
- Two CSV note values were respelled (VP-157); the CSV is new in 0.9.0, so only a reader written against an earlier 0.9.0 build of this session is affected.

### Roadmap

- First run on a real Flipper: the splash, the About screen and the 19-row list on the LCD, the siren and the sonar by ear, the progress of a full calibration, and the report file opened in a spreadsheet (UTF-8 BOM, CRLF; not opened in Excel or LibreOffice yet).
- First run with the AIO board V1.4: the photos of the board did not show whether the E07 chip select is PA4 or PC3, hence the two-wiring probe; confirm which one answers, the GDO0 edge, and the level against the internal chip on the same carrier.
- 0.9.1 UI-hardening round (TECHNICAL_GAPS 6c lists the 13 GUI findings and what each would take): confirmation for destructive rows, transient feedback for the calibrate rows, the shake row when no sensor is present, and the radar key legend.
- Confirm with the owner: export at exit is ON by default and the setting is not saved across starts (settings are not persisted).

## 0.8.2 - 2026-10-18

### Added

- **VP-129** - Faster PMR446 detection: PMR_WINDOW_MS 16 -> 6 (core/vp_config.h).
- **VP-130** - Compile-time bounds of the PMR window written with the constants they depend on: _Static_assert(PMR_WINDOW_MS >= 2U * MIN_HITS * SAMPLE_DELAY_MS) and _Static_assert(PMR_WINDOW_MS <= SCAN_WINDOW_MS) in core/vp_config.h, instead of the literals 4U and 16U of the request (the lower ...
- **VP-131** - Tests for the new window. tests/test_pure.c expects vp_window_ms_for_kind(KindPmr) == 6 (996,040 logic checks as before).
- **VP-132** - Real ARM build record for 0.8.2.

### Fixed

- **VP-133** - Documentation followed the change: KNOWLEDGE_BASE.md Q40 (new: the evaluation of the wideband and 4-group variants, the confirmation chain, the model and its runnable verification blocks), Q12 (the PMR window is 6 ms since 0.8.2, the probe expects it), Q27, Q32, Q38 (the new ...

### Roadmap

- On the device: time the PMR tour (log the tick at the first and the 17th visit), key a PMR handset for 0.3 s and 1 s and count the alerts, and with a DMR Tier I handset (if you have one) check that the alert comes within about half a second.
- Check the false alarms of PMR over a few hours in a place with electronics and traffic; if there are too many, raise the sensitivity step (DOWN) or set DETECT_CONFIRM per kind; if a handset is missed at the edge of its range, go UP.
- Optional, not done: a sliding confirmation (k hits out of the last n samples) instead of three separate windows, and a confirmation that depends on the margin above the threshold (a very strong carrier is confirmed in one window).
- Everything that was open in 0.8.1 stays open: the splash on the real LCD, the siren, the 380-385 MHz uplink band, the official toolchain, the GitHub workflow, the shake sensor.

## 0.8.1 - 2026-10-17

### Added

- **VP-122** - Your own start-up picture and icon, taken from the supplied visual asset pack (Vine_Politia_PRO_Visual_Assets_v0.6.1/01_DEVICE). images/splash.png is splash_screen_128x64.png (128 x 64, pure black and white, dark background with light lettering: shield with an antenna tower and ...
- **VP-123** - SPLASH_ART_DARK (core/vp_config.h, default 1) and the overlay geometry: on the LCD a black pixel is a drawn one, so the supplied picture is mostly drawn and its lettering is undrawn; the progress bar and the version text are therefore drawn white (canvas_set_color(canvas ...
- **VP-124** - Tests for the new polarity. tests/check_splash.py reads SPLASH_ART_DARK and SPLASH_STRIP_Y from vp_config.h and requires that the minority color above the strip is neither almost absent nor most of the area and that the strip is entirely in the background color (it failed ...
- **VP-125** - Real ARM build record for 0.8.1.

### Fixed

- **VP-126** - The overlay of 0.8.0 drew the progress bar and the version in black.
- **VP-127** - Documentation followed the change: README (splash section, section 0 row, layout), KB Q2 (new icon bytes and check), Q32 (module table, sizes: 23,796 B -> 32,236 B), Q33 (dark artwork, polarity, provenance by SHA-256, the illegible text line of the picture), Q38 (new controls) ...
- **VP-128** - Two timing-based simulation scenarios failed now and then in full runs on a two-core sandbox, with several simulations running at once: tick_wrap_alert (a re-alert 3.2 s after the first alert in one TSan run, "re-alert after the wrap: 1" in another) and siren_extreme ("no second ...

### Roadmap

- Look at the splash on the real LCD: contrast of the picture, whether the white bar and the 5 x 7 version text read well, and how the 100 ms redraw looks.
- Re-export the line of text under the rule of the picture (rows y 50..53): it is 4 px tall and not legible in the 1-bit file (the gray version reads "RF / RSSI MONITOR").
- Listen to the siren on a real Flipper (volume, sweep, the 100 ms margin); calibrate RSSI_EXTREME_THRESHOLD_DBM with a known transmitter; decide whether the siren should override the Flipper's own sound volume.
- Test the 380-385 MHz uplink band with your own TETRA terminal (TECHNICAL_GAPS.md 7); if the CC1101 does not receive it reliably, only the downlink scan and PMR446 are trustworthy on that unit.
- Run ./fbt fap_vine_politia on the Pi (official toolchain), check that the icon converter finds heatshrink2 or heatshrink, and work through the device checklist.
- Run the GitHub workflow once and fix what a real runner shows.
- Tune SHAKE_JERK_MG / SHAKE_SPIKES on a real MPU-6050 / LIS3DH.

## 0.8.0 - 2026-10-16

### Added

- **VP-111** - Police-siren "yelp" on the internal buzzer: sequence_police_yelp in platform/vp_alert.c, three chirps E6 -> A6 -> C7 (message_note_e6 / a6 / c7 held 50 + 50 + 100 ms, then message_sound_off), two silences of 300 ms (message_delay_250 + message_delay_50), red / blue / red LED ...
- **VP-112** - Trigger rule: vp_signal_is_extreme(peak_dbm) = peak_dbm >= RSSI_EXTREME_THRESHOLD_DBM (-65 dBm, inclusive, _Static_assert inside the RSSI range) in core/vp_detect.c.
- **VP-113** - Pause of 30 s of buzzer silence counted from the end of the sound. notification_message() only queues the sequence (queue of 8 in notification_app.c), so the end of the sound is computed, not observed: SIREN_COOLDOWN_MS = ALERT_SEQUENCE_MS (1200) + SIREN_END_SLACK_MS (100, a ...
- **VP-114** - Tests for the siren. tests/test_pure.c: boundary values -66 / -65 / -64 dBm, the pause at cooldown - 1 / cooldown / cooldown + 1, a start tick near the 32-bit wrap, the arithmetic of the constants. tests/check_source_contracts.py: threshold, durations, sum of the delays, only ...
- **VP-115** - tests/run_mutation_controls.py: nine new negative controls for the siren (threshold made exclusive, pause counted from the start of the sound, tick comparison that is not wrap-safe, the literal ALERT_COOLDOWN_MS = 1200 + 30000, a delay the firmware does not export, a blocking ...
- **VP-116** - Documentation and workflow for the siren: README (alerts table with a buzzer column, the five deviations from the request draft), KNOWLEDGE_BASE.md Q35 (trigger rule), Q36 (the 30 s pause), Q37 (the yelp sequence and the system volume), TECHNICAL_GAPS.md 3.11 ...
- **VP-117** - Real ARM build record for 0.8.0.

### Fixed

- **VP-118** - The draft sequence of the siren request did not add up to its own specification: three chirps of 60 + 60 + 100 ms with 100 ms gaps and a last chirp of 60 + 60 + 120 ms sum to 880 ms, not 1200 ms.
- **VP-119** - The draft used message_delay_60 and message_delay_120, which do not exist in notification_messages.h (the firmware exports 1 / 10 / 25 / 50 / 100 / 250 / 500 / 1000 ms); the build would stop with an undeclared identifier.
- **VP-120** - The draft set ALERT_COOLDOWN_MS = 31200 on the existing notification gate.
- **VP-121** - Test code only: AddressSanitizer reported a stack-buffer-overflow inside the simulated notification_message() because the recording buffer of message names held 200 bytes and the siren sequence has 34 messages.

### Roadmap

- Listen to the yelp on a real Flipper: volume of the piezo, sharpness of the sweep, and whether the 100 ms margin after the sound is enough.
- Calibrate RSSI_EXTREME_THRESHOLD_DBM (-65 dBm) with a known transmitter at known distances; turn it into a settings row if it has to change often.
- Decide whether the siren should override the Flipper's own sound volume (message_force_speaker_volume_setting_1f); today it respects it.
- Test the 380-385 MHz uplink band with your own TETRA terminal (TECHNICAL_GAPS.md 7); if the CC1101 does not receive it reliably, only the downlink scan and PMR446 are trustworthy on that unit.
- Run ./fbt fap_vine_politia on the Pi (official toolchain), check that the icon converter finds heatshrink2 or heatshrink, and work through the device checklist.
- Replace the placeholder splash (vine_politia/images/splash.png) with your own artwork.
- Run the GitHub workflow once and fix what a real runner shows.
- Tune SHAKE_JERK_MG / SHAKE_SPIKES on a real MPU-6050 / LIS3DH.

## 0.7.0 - 2026-10-15

### Added

- **VP-100** - Modular split of the 2,305-line vine_politia.c into 34 source files (17 .c, 17 .h) in five layers by directory: core (L0, no Furi), platform (L1), workers (L2), ui (L3), app (L4), plus the entry file vine_politia.c with vine_app_main() only.
- **VP-101** - tests/check_architecture.py: layers and the include graph (no upward include, core/ with no Furi and no platform/ui include), every header with #pragma once and compiling alone, every non-static function named vp_*, declared in its own header and used elsewhere, no GUI call ...
- **VP-102** - Start-up splash screen: ui/vp_view_splash.c shows images/splash.png (128 x 64, I_splash generated by fbt from fap_icon_assets="images", 439 B compressed) with the version text and a progress bar for at most SPLASH_MAX_MS = 2900 ms; _Static_assert(SPLASH_MAX_MS + UI_TICK_MS <= ...
- **VP-103** - tests/check_splash.py: the PNG is 128 x 64 and strictly black / white (fbt converts with convert("1"), which would dither gray), not blank, the rows below the overlay are empty, the bitmap used by the simulation equals what scripts/flipper/assets/icon.py builds, and with a built ...
- **VP-104** - Simulation adapted to the modules: every file of vine_politia/ is compiled unmodified, the icon header is built from images/splash.png the way fbt builds it (Pillow), new scenarios splash_timeout, splash_skip, splash_back and splash_tick_wrap, and a run with the overlay switched ...
- **VP-105** - tests/run_logic_tests.py compiles core/*.c as they are together with tests/test_pure.c (the 0.6.1 test compiled a copy cut out of the shipped file between BEGIN/END PURE LOGIC markers), under ASan + UBSan; tests/probe_pure.py links the same files.
- **VP-106** - tests/check_source_contracts.py and tests/check_api_symbols.py read the whole tree: contracts are located by function and file instead of by a single text, 84 contracts at this version; the symbol check covers 34 files.
- **VP-107** - tests/run_mutation_controls.py: negative controls.
- **VP-108** - Documentation for the split: KNOWLEDGE_BASE.md Q32 (why and how, with a measured size breakdown), Q33 (splash), Q34 (ownership of every VineApp field), Q38 (what the negative controls prove), Q39 (how fbt treats an app with sub-folders); README module map and installation by ...

### Fixed

- **VP-109** - A first negative control, "a ui/ file includes a workers/ header", was not caught because that include is legal (a higher layer may include a lower one); the baseline of the control table exposed it.
- **VP-110** - tests/check_splash.py used Image.getdata(), deprecated in current Pillow; it now uses tobytes().

### Breaking changes

- Installation: the project is a folder, not three files. Copy the folder with cp -r vine_politia /root/Momentum-Firmware/applications_user/ (it overwrites the old vine_politia.c, application.fam and icon.png). application.fam gained fap_icon_assets="images"; the build now needs heatshrink2 or a heatshrink tool for the splash picture. The .fap and the saved uplink.cfg are unchanged and compatible.

### Roadmap

- Replace the placeholder splash with your own artwork and look at it on the real LCD.
- Run ./fbt fap_vine_politia on the Pi and check that the icon converter finds heatshrink2 or heatshrink.

## 0.6.1 - 2026-10-14

### Added

- **VP-090** - Start-up recovery from uplink.cfg.tmp. storage_load_config() reads uplink.cfg first; when that file is missing or yields no usable uplink it falls back to uplink.cfg.tmp and, if that one is usable, moves it back with storage_common_rename() (no rewrite, so no second ...
- **VP-091** - CC1101 range caveat for the uplink band.
- **VP-092** - Host simulation: the fake storage_common_rename() now models the real API (existing destination deleted first; NOT_EXIST when the source is missing; sim_cut_in_rename injects a cut between the delete and the rename); storage_common_exists() added; thread-safe log accessors ...
- **VP-093** - tests/check_source_contracts.py: seven new contracts (loader falls back to the tmp file and in that order; tmp kept only as the sole copy; no "atomic" promise in the save comment and the phrase "NOT atomic" present; worker_reset_list removes both files; every malloc in the file ...
- **VP-094** - Real ARM build record for 0.6.1. vine_politia.c (md5 2d02e961bed02dd01d7d656c46b637aa), application.fam and icon.png built with the real fbt (./fbt fap_vine_politia, then DEBUG=1 COMPACT=0) against Momentum d3f89df (API 87.1) with arm-none-eabi-gcc 12.3.1: exit 0, zero warnings.

### Fixed

- **VP-095** - The comment above storage_save_config() and the README promised that the save leaves either the old or the new complete file.
- **VP-096** - An external audit asked for NULL checks after malloc().
- **VP-097** - ThreadSanitizer reported a data race at tests/sim/scenarios.c:139: the scenario thread called strstr() on sim_log_text while the radio thread was logging.
- **VP-098** - Documentation counts corrected to the measured values: 49 source contracts (was 38), 19 scenarios / 396 checks (was 15 / 311), the 0.6.1 .fap sizes and hashes, and the load/save description.
- **VP-099** - The 0.6.0 simulation modeled rename() as an atomic replace, which is why none of its scenarios could see the delete-then-rename window described in VP-095.

### Roadmap

- Test the 380-385 MHz uplink band with your own TETRA terminal (TECHNICAL_GAPS.md 7); if the CC1101 does not receive it reliably, only the downlink scan and PMR446 are trustworthy on that unit.
- Manual power-cut check on the device (copy uplink.cfg to uplink.cfg.tmp, delete uplink.cfg, start the app, expect "recovered N uplinks" in the CLI log).
- Run ./fbt fap_vine_politia on the Pi (official toolchain) and work through the device checklist; the release builds in a sandbox with GCC 12.3.1 but was never run on a Flipper.
- Field-confirm the +12.5 kHz (ETSI variant A) offset on the Romanian network.
- Tune SHAKE_JERK_MG / SHAKE_SPIKES on a real MPU-6050 / LIS3DH.

## 0.6.0 - 2026-10-12

### Added

- **VP-064** - PMR446 mode: the 16 analog channels 446.00625 + n * 12.5 kHz (n = 0..15), 16 ms window per channel, detector state per channel.
- **VP-065** - HYBRID mode: the scheduler alternates one saved uplink and one PMR channel (so a 200-entry list does not starve PMR).
- **VP-066** - Four modes in one cycle (SCAN_DL, MONITOR_UL, HYBRID, PMR).
- **VP-067** - Noise-floor calibration per band (DL / UL / PMR) = median of the window peaks of many channels.
- **VP-068** - Two threshold modes.
- **VP-069** - Hysteresis of 3 dB plus confirmation: an uplink or PMR alert needs DETECT_CONFIRM = 3 consecutive windows above the threshold (the extra windows are measured at once, as a dwell on the same channel); a downlink needs DISCOVER_CONFIRM = 2.
- **VP-070** - Differentiated alerts.
- **VP-071** - Dynamic S-meter: a frame (0,47,128x9) with a bar of up to 124 px.
- **VP-072** - Settings screen (VariableItemList, DOWN long): Mode, Threshold (Auto/Manual), Sensitivity, Manual dBm, Mute, Stealth, Shake=stealth, Calibrate, Calibrate + discover, Clear uplink list, and three read-only rows with the measured noise floors.
- **VP-073** - Optional motion sensor on the external I2C bus (pin 15 SCL, pin 16 SDA, 3V3, GND): MPU-6050 family (0x68 / 0x69, WHO_AM_I 0x68 / 0x70 / 0x71 / 0x73) or LIS3DH (0x18 / 0x19, WHO_AM_I 0x33).
- **VP-074** - Shake gesture: 3 spikes of at least 1800 mg sample-to-sample change within 800 ms (one spike per movement, 100 ms gap, 1.5 s refractory period) toggles stealth; a single vibration pulse confirms entering stealth.
- **VP-075** - Stealth: no LED, no vibration, backlight off (notification service sequence).
- **VP-076** - uplink.cfg is now plain text: a "# ..." comment, the magic line VPL3, then one uplink frequency in Hz per line.
- **VP-077** - tests/: host test of the pure logic extracted from the shipped source (382,742 checks under AddressSanitizer + UBSan) and text-level contract checks (manifest, exported-API usage, teardown order, I2C acquire/release balance).
- **VP-078** - _Static_assert that FrequencyList stays a plain uint32_t array plus a count, so the struct copies and memset calls on it can never silently become shallow copies.
- **VP-084** - tests/run_simulation.py + tests/sim/: the whole vine_politia.c, unmodified, runs on the host against fake Furi / CC1101 / I2C / SD / GUI headers (real u8g2 and Flipper fonts), 15 scenarios and 311 checks under AddressSanitizer + UBSan and under ThreadSanitizer.
- **VP-085** - tests/check_api_symbols.py: every external call and variable of the source must be marked '+' in targets/f7/api_symbols.csv; --self-test proves that the checker flags furi_hal_subghz_init and fminf.
- **VP-086** - tests/probe_pure.py (run C statements against the pure-logic block of the shipped file) and tests/run_kb_checks.py (runs every verification block of KNOWLEDGE_BASE.md: 27 run, 3 manual).
- **VP-087** - .github/workflows/build-fap.yml rebuilt around three jobs (checks, build, simulate): host tests first, then Momentum at the reviewed commit d3f89dfe..., API symbol check, ./fbt fap_vine_politia and the artifact vine_politia-fap; the simulation runs in parallel.
- **VP-088** - Real ARM build record.
- **VP-089** - Stack frames measured on the real ARM -Os build (-fstack-usage, -fcallgraph-info): radio_worker 320 B, motion_worker 120 B, deepest app-only chain 544 B (VineRadio, 4096 B stack) and 144 B (VineMotion, 2048 B).

### Fixed

- **VP-079** - Start-up showed the radar for a moment before the calibration screen and silently ignored keys in that time, because the screen followed the worker's "calibrating" flag while the keys already followed the queued request.
- **VP-080** - The CC1101 band guard (furi_hal_subghz_is_frequency_valid) lived only in the main worker loop although two other paths (calibration, discovery) also tune.
- **VP-081** - Shutdown race of 0.5.0 / 0.5.1 removed by design.
- **VP-082** - icon.png regenerated from the intended glyph.
- **VP-083** - Host-simulation findings fixed in the test models, not in the app: the accelerometer model wrapped around beyond 2 g instead of saturating, and the settings-list model had no lock against the GUI thread.

### Breaking changes

- Key map. LEFT short = previous mode (was: delete the list); LEFT long = delete the uplink list + file and restart SCAN_DL. RIGHT short = next mode in a four-mode cycle (was: SCAN_DL <-> MONITOR_UL); RIGHT long = stealth. UP long = full calibration, DOWN long = settings. OK short / long and Back are unchanged. UP / DOWN stay "sensitivity instant".
- Threshold semantics. Sensitivity is 0..17 and the AUTO threshold follows the measured noise floor of each band; 0.5.x used a fixed -70 dBm - 2 dB * sensitivity (0..20).
- uplink.cfg is text (magic line VPL3). The binary VPL1 files of 0.4.0 / 0.5.x are not read: the app starts in SCAN_DL, rediscovers the list in one sweep and overwrites the file on the first save.
- Persistence architecture. The VineStorage thread, the generation counters and storage_io_lock of 0.5.0 (VP-052, VP-053, VP-058, VP-059) are gone. Saves run inside the radio worker, only in SCAN_DL discovery and at the end of a calibration, never in MONITOR_UL / HYBRID / PMR; storage_load_config / storage_save_config keep the tmp + sync + rename sequence.
- Project files: icon.png replaces icon.xbm (adopted from 0.5.1 because Momentum documents fap_icon as a 1-bit 10x10 PNG); targets=["f7"] and requires without "subghz" are adopted from 0.5.1 as well.

### Roadmap

- Run ./fbt fap_vine_politia on the Pi (official toolchain) and work through the device checklist in TECHNICAL_GAPS.md section 7; the release builds in a sandbox with GCC 12.3.1 (VP-088) but was never run on a Flipper.
- Field-confirm the +12.5 kHz (ETSI variant A) offset on the Romanian network.
- Tune SHAKE_JERK_MG / SHAKE_SPIKES on a real MPU-6050 / LIS3DH (walking, car, pocket).
- Measure the real noise floor and the margin default (+6 dB) outdoors; the simulation assumes -102 dBm +- 2.5 dB.
- Neighbor-channel skirts of the 58 kHz filter (see TECHNICAL_GAPS.md); discovery adds the neighbors of a strong carrier, a local-maximum rule was deliberately not added.

## 0.5.1 - 2026-10-11

### Added

- **VP-060** - Restricted the FAP to the Flipper Zero F7 target.

### Fixed

- **VP-061** - Replaced the legacy XBM FAP icon with a 10x10, one-bit PNG, matching the format documented and consumed by Momentum's FAP manifest builder.
- **VP-062** - Removed the unnecessary Sub-GHz menu-app dependency.
- **VP-063** - Pinned checkout v7.0.1 and upload-artifact v7.0.2 to verified full commit SHAs (both run on Node 24), pinned the runner to Ubuntu 24.04, disabled persisted checkout credentials, and enabled the same checks on pull requests.

## 0.5.0 - 2026-10-10

### Added

- **VP-052** - Added a dedicated VineStorage worker.
- **VP-053** - Made runtime reset/delete a storage-worker command with an acknowledgment to the radio worker.
- **VP-054** - Made radio shutdown waits interruptible with Furi thread flags.

### Fixed

- **VP-055** - Config loading now validates the exact file length against the header and announced frequency count; truncated files and otherwise valid files with trailing bytes are rejected. storage_file_close() is also called after every attempted open, as required by the Momentum Storage ...
- **VP-056** - Config persistence now writes to uplink.cfg.tmp, checks full writes, synchronizes and closes the temporary file, then publishes it by the exported storage_common_rename() API. A failed temp write leaves the previous authoritative config intact in the usual case.
- **VP-057** - Added a null check for the top-level VineApp allocation.
- **VP-058** - Corrected storage-worker shutdown: after the radio worker has joined, STOP performs one final best-effort save for any dirty config generation before the storage thread exits.
- **VP-059** - Increased the dedicated storage worker's stack from 3072 to 4096 bytes to provide extra headroom for the 200-frequency snapshot plus Storage API call frames.

## 0.4.0 - 2026-10-04

### Added

- **VP-042** - Alert cooldown (ALERT_COOLDOWN_MS=1500) and an inverted on-screen banner "ALERT <uplink MHz>" (ALERT_BANNER_MS=1000) in addition to the vibration + red LED sequence.
- **VP-043** - RX channel filter narrowed from 270.8 kHz to 58.0 kHz: MDMCFG4 (reg 0x10) 0x67 -> 0xF7 in tetra_rssi_preset, every other byte identical to the official subghz_device_cc1101_preset_2fsk_dev47_6khz_async_regs (diffed programmatically against lib/subghz/devices/cc1101_configs.c).
- **VP-044** - Active threshold shown on screen ("RSSI: -87 Thr: -80 dBm") so sensitivity changes (UP/DOWN) can be judged against the measured value.
- **VP-045** - Compile-time guards (_Static_assert): the downlink range must be a whole number of 25 kHz steps and the list must be able to hold every channel (CHANNEL_COUNT <= MAX_FREQUENCIES).
- **VP-046** - FURI_LOG_I on start (version, loaded uplinks, mode) and on every new uplink (Hz, DL, save result) for debugging over the Flipper CLI "log".

### Fixed

- **VP-031** - CRITICAL. The screen was never drawn.
- **VP-032** - CRITICAL. No key press ever reached the app and Back could not exit it.
- **VP-033** - Three calls are not exported to external apps (status '-' in targets/f7/api_symbols.csv, API 87.1): furi_hal_subghz_init(), fminf() and fmaxf().
- **VP-034** - Build failure under -Werror=sign-compare in storage_save_config (line 239) and storage_load_config (line 283): storage_file_read/write return size_t and were compared with (int)(count * sizeof(...)).
- **VP-035** - CRITICAL. Detection could not work.
- **VP-036** - Uplink window is now time based and 60 ms (MONITOR_WINDOW_MS).
- **VP-037** - Mute no longer blocks discovery.
- **VP-038** - Scan mode no longer vibrates/flashes.
- **VP-039** - Last status line was drawn at y=70 and the others at 14/28/42/56 on a 128x64 screen (valid baselines 0..63): the bottom line was never visible.
- **VP-040** - MHz display truncated to 3 decimals: 390.0125 was shown as 390.012 and 380.0375 as 380.037.
- **VP-041** - "No detection history" was not honored: the config file stored the raw FrequencyPair structs (last_rssi, peak_rssi, detected).
- **VP-047** - ok_long_press_active workaround removed. input.c emits InputTypeShort only for a press released before the long-press threshold and InputTypeLong only for a longer one, so mute is toggled on InputTypeShort and the long press shows the message; the two can never both fire.
- **VP-048** - Redundant waits removed. furi_hal_subghz_idle() and furi_hal_subghz_rx() block until the CC1101 reports the requested state and furi_hal_subghz_set_frequency() runs the calibration and waits for IDLE (targets/f7/furi_hal/furi_hal_subghz.c), so the extra 2 ms after idle is gone ...
- **VP-049** - scan_index and monitor_index are locals of the radio worker (the only thread that uses them) instead of shared state / a function-level static.
- **VP-050** - The previously open question "view_dispatcher_free vs furi_record_close(RECORD_GUI) order" is closed by the source: view_dispatcher_free() removes its viewport from the GUI and furi_checks that all views were removed.
- **VP-051** - Timed overlays (alert banner, OK-long message) used a deadline initialized to 0 and compared with (int32_t)(now - deadline) >= 0, which is wrong once uptime exceeds 2^31 ticks (24.8 days).

### Breaking changes

- uplink.cfg format v2. Files written by 0.1.0-0.3.2 (version=1, raw FrequencyPair dumps; the 0.3.2 record is 20 bytes: two uint32, two float, one bool + padding) are rejected on load and the app starts in SCAN_DL; the list is rediscovered by one scan sweep (~4 s).

### Roadmap

- Compile with the real arm-none-eabi-gcc on the target machine (this release was verified with clang and the GCC frontend against the Momentum API 87.1 headers, never linked or run on hardware).
- Field-confirm the +12.5 kHz (ETSI variant A) offset on the Romanian network with a capture; see TECHNICAL_GAPS.md.
- Adjacent-channel skirts.
- Write uplink.cfg atomically (temporary file + rename); today a power loss during a save leaves a file that is rejected on load (safe, but the list is lost).

## 0.3.2 - 2026-09-25

### Fixed

- **VP-030** - app->freq_list.frequencies[0].uplink_freq read in vine_app_main without freq_list_lock.

## 0.3.1 - 2026-09-19

### Fixed

- **VP-029** - Added furi_delay_ms(1) between furi_hal_subghz_rx() and the start of the 8-sample RSSI window in radio_worker.

## 0.3.0 - 2026-09-17

### Added

- **VP-027** - CC1101 modulation preset (tetra_2fsk_dev47_preset, 2FSK ~47.6kHz deviation, 270kHz RX bandwidth) loaded via furi_hal_subghz_load_custom_preset() in subghz_init_safe(), before any frequency is tuned.

### Fixed

- **VP-028** - DOWNLINK_START/DOWNLINK_END corrected from 390025000/394975000 to 390012500/394987500 (390.0125/394.9875 MHz).

## 0.2.1 - 2026-09-12

### Fixed

- **VP-026** - Every long-press on OK (which shows "BY CIOCANUL LUI KAL1N") was silently toggling mute as well.

## 0.2.0 - 2026-09-10

### Added

- **VP-014** - Config file format header (magic=0x56504C31, version=1) written before count/frequency data in storage_save_config and verified in storage_load_config.

### Fixed

- **VP-015** - notification_message() call (blocking ~50-100ms for the vibro/LED sequence) moved outside state_lock in radio_worker.
- **VP-016** - storage_delete_config() now captures the FS_Error returned by storage_common_remove() and returns false on genuine failure instead of unconditionally returning true.
- **VP-017** - scan_index read/increment in radio_worker (ModeInitialScan branch) now wrapped in state_lock acquire/release, matching the locking discipline applied to every other VineApp shared field.
- **VP-018** - app_running read in the vine_app_main idle loop now goes through state_lock instead of a bare volatile read, for the same consistency reason as VP-017.
- **VP-019** - Frequency validation guard (furi_hal_subghz_is_frequency_valid) added before furi_hal_subghz_set_frequency_and_path in radio_worker.
- **VP-020** - furi_hal_subghz_flush_rx() added immediately before furi_hal_subghz_rx() on every frequency hop, so the first RSSI samples of a window are not read from FIFO data left over from the previous frequency.
- **VP-021** - special_msg_until_ms comparison in ui_draw_callback changed from furi_get_tick() >= app->special_msg_until_ms to the wraparound-safe form (int32_t)(furi_get_tick() - app->special_msg_until_ms) >= 0.
- **VP-022** - storage_ensure_dir signature changed from storage_ensure_dir(void) to storage_ensure_dir(Storage* storage).
- **VP-023** - storage_save_config in radio_worker's ModeInitialScan branch now only fires when freq_list.count actually increases (a genuinely new frequency).

## 0.1.0 - 2026-08-30

### Added

- **VP-001** - Initial vine_politia.c: downlink scan 390.025-394.975 MHz in 25 kHz steps, uplink derived as downlink - 10 MHz, dual mode (ModeInitialScan / ModeActiveMonitor), button controls (UP/DOWN sensitivity, RIGHT mode switch, LEFT reset, OK short mute, OK long special message) ...
- **VP-002** - Persistence layer: storage_save_config / storage_load_config / storage_delete_config against /ext/apps_data/vine_politia/uplink.cfg.

### Fixed

- **VP-003** - application.fam trailing comma after fap_icon removed; FBT's manifest parser treats the file as Python and a trailing comma after the last keyword argument caused a parse failure.
- **VP-004** - furi_mutex_release calls changed from the two-parameter form (lock, FuriWaitForever) to the single-parameter form required by the current Momentum SDK.
- **VP-005** - input_callback signature changed from void to bool return type, required by the current view_set_input_callback contract.
- **VP-006** - UI string formatting (frequency, RSSI, sensitivity) changed from %f with (double) casts to integer-only arithmetic and %lu/%ld format specifiers, avoiding software double-precision emulation on the Cortex-M4F during UI draw.
- **VP-007** - furi_hal_subghz_is_tx_allowed() removed; deprecated in current SDK and unnecessary for an RX-only application.

### Roadmap

- Investigate configurable RSSI sample window size (currently fixed at SAMPLE_WINDOW_MS=16) if field testing shows detection latency needs tuning per environment.
- Consider exposing MAX_FREQUENCIES as a runtime-adjustable value if 200 proves insufficient in dense-signal areas; currently a compile-time constant sized for typical single-region uplink counts.
