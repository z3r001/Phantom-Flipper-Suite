# T.E.T.R.A. (Law Enforcement Sniffer) 2.3.0 (Vine Poliția): T.E.T.R.A. and PMR446 detector for Flipper Zero

**Current version: 2.3.0** — Flipper Zero application (FAP) for Momentum firmware, API 87.1, `appid = law_enforcement_sniffer`,
shown as **T.E.T.R.A. (Law Enforcement Sniffer)** in *Apps → Sub-GHz*. Author: Călin Cătălin Alexandru — brand *Ciocanul lui Călin* — [tulceni.ro](https://tulceni.ro).

RF **presence** monitor: it sweeps the T.E.T.R.A. downlink grid (390–395 MHz), derives and remembers the paired uplinks (380–385 MHz),
watches them, the 16 PMR446 channels, and raises vibration + LED + banner alerts (plus a siren for a very
close T.E.T.R.A. transmitter). It measures **RSSI only**: it never demodulates, decodes or transmits.

**Quick answers.** *Firmware:* Momentum, API 87.1. *Install:* copy `dist/law_enforcement_sniffer_2.3.0.202612021639_api87.1.fap`
to `/ext/apps/Sub-GHz/`. *Radio:* the internal CC1101 or an external CC1101 module. *Scanner?* No: no audio, no decoding, a presence
detector. *Own siren:* `.csv` melodies in `/ext/apps_data/law_enforcement_sniffer/sounds/` (section 1.8), fourteen ready ones in
[`docs_2_1/melodii_politie/`](docs_2_1/melodii_politie/). *Romanian guide:* [`docs_2_1/Documentatie_Setari_Aplicatie.md`](docs_2_1/Documentatie_Setari_Aplicatie.md).

| Document | What it holds |
|---|---|
| `README.md` | this file: the task, architecture, build, configuration, specification, standards, compatibility |
| `CHANGELOG.yaml` / `CHANGELOG.md` | the history (SemVer, one id per entry); the `.md` is generated from the `.yaml` |
| `KNOWLEDGE_BASE.md` | debugging Q&A by agent: Problem → Symptoms & Logs → Root Cause → Code Solution → Verification loop |
| `KNOWN_ISSUES.md` | the known limits of 2.3.0 (RF below 387 MHz, VCO, RSSI timing, AGC, the sound timer, GPS, image size) |
| `GITHUB_UPLOAD.md` | the exact Termux commands that publish this release |

> **Law.** Check what your local law says about monitoring radio services before you use it. The app only receives.

---

## 0. The task, restated (prompt refactoring)

2.0.0 answers two requests of the owner, in this order of priority; the second one came before the freeze and is part of 2.0.0.

**Request A (2026-11-25, 05:00)**

1. **RF optimisation for 380–385 MHz.** Research TI's CC1101 documents (SWRS061 datasheet, DN022, DN505, errata SWRZ020, the
   TI E2E answers on VCO selection), the Momentum sources and public CC1101 projects; apply a per-band VCO profile on every band
   change, check the PLL lock after every calibration with a fallback, keep the narrow filter, add SmartRF's TEST2 / TEST1 /
   FIFOTHR values, decide AGC and RSSI timing from the documents, treat the internal and the external chip alike, and force the
   high VCO core from 430.5 MHz on → `core/vp_cc1101.[ch]`, `platform/vp_cc1101_spi.[ch]`, `platform/vp_radio_hal.c` (section 1.4).
2. **GPS row.** Locked (LEFT / RIGHT / OK ignored, a translated note shown) when no external dev board answered at the start;
   with the board an On / Off switch (`gps=on|off`, Off by default) with a 1-bit GPS icon; On starts USART pins 13 / 14 at
   9600 bps; a busy USART or no valid `$GP` / `$GN` sentence within 3 s closes the USART, frees the thread and the RAM and
   switches it back Off; Off by hand or safe mode stops and frees it → `app/vp_app.c` (`app_gps_tick`), `workers/vp_gps.c`,
   `core/vp_nmea.c`, `core/vp_settings_rows.c`, `ui/vp_settings_draw.c` (section 1.6).
3. **About accordion "By Ciocanul lui Calin".** Only the Romanian text (the dynamic facts, DESPRE MINE, STATUS, tulceni.ro,
   c4talin [at] googlemail [dot] com, the Sun Tzu quote in Romanian) for every language; the English page removed from the code and the
   image → `core/vp_about.[ch]`.
4. **Disclaimer.** At the very top of the Settings screen, right under the title, before the first row, translated into the
   14 languages, and removed from the accordion → `core/vp_settings_nav.c` (the head of the list), `ui/vp_settings_draw.c`,
   `core/vp_lang.c` + `assets/lang/*.lng`.
5. **Build and verify.** The image under 74,000 B, every test (unit, ASan + UBSan, TSan, fault injection, mutation
   controls), 1-bit icons, the documents, the archive, Google Drive and `GITHUB_UPLOAD.md`.

**Request B (2026-11-25, 10:10): free RAM and image without touching the radio, then remove the dead code**

1. **RF registers** (TI DN022 / DN505, SmartRF): MDMCFG4 = 0xF5 (58 kHz filter, 1.2 kBaud), MDMCFG2 = 0x00, FSCTRL0 = 0x00,
   FSCAL3 = 0xE9, and the narrow-band AGC AGCCTRL2 / 1 / 0 = 0x03 / 0x40 / 0x91 (the owner's choice); MCSM0 0x08, FSCTRL1 0x06,
   FREND1 0x56, FIFOTHR 0x47, TEST2 0x81, TEST1 0x35, the VCO rule (TEST0 / FSCAL2 per band, 0x09 / 0x2A from 430.5 MHz) and
   the lock check with the fallback core stay. Three points of the request contradict the documents it cites; the owner
   decided on each (answers of 10:13): the uplink window stays **60 ms** (a 16–18 ms window catches a mobile's burst, one slot in
   four of a 56.67 ms TDMA frame, on about one visit in three), the RSSI settle stays **1 ms + MIN_HITS = 2** (DN505: about
   1.3–2.1 ms with a 58 kHz filter, not 450 µs), and **no FSCAL cache** (the firmware calibrates the internal chip in every
   `furi_hal_subghz_set_frequency()`; TI's fast hopping caches FSCAL3 + FSCAL2 + FSCAL1, not FSCAL1 alone; the gain is ≈ 1 % of a
   window) → section 1.4.
2. **Removed**: the accelerometer and Shake to Mute (`workers/vp_motion.*`, `core/vp_shake.*`, the row, `s_shake.png`, every
   I2C call, the keys of the 14 languages); the thread `LesBuzzer` (`workers/vp_buzzer.*`): the sounds are rendered by a timer
   of the firmware's timer service, started and reaped from `app_tick_callback` (`platform/vp_sound.c`), with the classic tone
   and the organ tone (`vp_orga_frame_hz`) unchanged; the splash (`ui/vp_view_splash.*`, `splash.png`): the app starts on the
   radar; the long texts of the start-up stages in `trace.txt` and the serial log, now short codes (`B..`, `R..`, `RP..`, `G..`,
   `S..`, the table in `platform/vp_diag.h`; `lastrun.txt` keeps its format and safe mode works as before).
3. **Kept untouched**: the organ tone (`tone_orga`, `vp_orga_frame_hz`, `s_tone_organ.png`) and the frequency editor of the
   Custom band (Start / End with the keys, besides Upload CSV).
4. The GPS row, the disclaimer and the deliverables as in request A; then **dead code**: every function, macro, text, field,
   include and test fixture that nothing uses any more is removed (section 4).

Content the owner withdrew is not in the program or the documents.

---

## 1. Overview and architecture

### 1.1 Layers

Five layers; a file includes only its own layer and the layers below it (`tests/check_architecture.py`), no `.c` file has more
than 400 lines, every build uses `-Werror`.

| Layer | Folder | Rule |
|---|---|---|
| 0 core | `core/` | pure C: no Furi, no heap, no I/O; unit-tested on the host (`tests/test_*.inc`) |
| 1 platform | `platform/` | the only code that touches the firmware HAL (radio, SPI, storage, power, notifications) |
| 2 workers | `workers/` | the threads: radio (with calibration, files, log, the transmission tracker) and GPS |
| 3 ui | `ui/` | views, drawing, input callbacks |
| 4 app | `app/`, `law_enforcement_sniffer.c` | allocation, the main tick, teardown |

### 1.2 Module map

| File | Role |
|---|---|
| `law_enforcement_sniffer.c` | entry point (`law_enforcement_sniffer_app`) and the diagnostics around the start |
| `app/vp_app.c`, `app/vp_app.h` | lifecycle: allocate, run, free; the main tick (radar, settings, GPS, the end of a sound) |
| `core/vp_about.c`, `core/vp_about.h` | the About accordion: the facts of the build and of the Flipper, the author's Romanian page |
| `core/vp_cc1101.c`, `core/vp_cc1101.h` | CC1101 constants, frequency words, the RSSI preset, TI's VCO rule per band |
| `core/vp_cfgtext.c`, `core/vp_cfgtext.h` | the text format of uplink.cfg |
| `core/vp_channels.c`, `core/vp_channels.h` | channel grids, the uplink list, modes, the scheduler |
| `core/vp_config.h` | every tunable constant |
| `core/vp_csvlog.c`, `core/vp_csvlog.h` | the CSV lines of the session log |
| `core/vp_datetime.c`, `core/vp_datetime.h` | calendar arithmetic, the clock rule |
| `core/vp_detect.c`, `core/vp_detect.h` | thresholds, hysteresis, calibration math, untuned windows |
| `core/vp_feedback.c`, `core/vp_feedback.h` | progress bar and sonar arithmetic |
| `core/vp_keys.c`, `core/vp_keys.h` | the key maps as pure tables |
| `core/vp_lang.c`, `core/vp_lang.h` | the 14 languages, the built-in Romanian / English texts (one block, 16-bit offsets) |
| `core/vp_lang_pack.c`, `core/vp_lang_pack.h` | the parser of a language pack (VPT1) |
| `core/vp_nmea.c`, `core/vp_nmea.h` | NMEA 0183 GGA / RMC, the `$GP` / `$GN` talker rule |
| `core/vp_prefs.c`, `core/vp_prefs.h` | settings.cfg |
| `core/vp_present.c`, `core/vp_present.h` | presentation arithmetic |
| `core/vp_profile.c`, `core/vp_profile.h` | signal classes and detection profiles |
| `core/vp_safemode.c`, `core/vp_safemode.h` | the crash breadcrumb and what it switches off |
| `core/vp_settings_nav.c`, `core/vp_settings_nav.h` | the settings list in pixels: the head (disclaimer), rows, blocks, the window |
| `core/vp_settings_rows.c`, `core/vp_settings_rows.h` | the rows: order, kinds, values, texts, the effect of a key |
| `core/vp_settings_text.c`, `core/vp_settings_text.h` | the numbers of the settings screen as text |
| `core/vp_siren.c`, `core/vp_siren.h` | the siren sound as a function of time |
| `core/vp_melody.c`, `core/vp_melody.h` | the custom melody: the .csv grammar and limits, the table of steps, the frame of a moment |
| `core/vp_melody_fmf.c`, `core/vp_melody_fmf.h` | the .fmf (Flipper Music Format) reader: notes to steps in 32-bit arithmetic, a long song cut at 10 s / 96 steps |
| `core/vp_telemetry.c`, `core/vp_telemetry.h` | the radar telemetry |
| `core/vp_text.c`, `core/vp_text.h` | UTF-8 fold to ASCII, word wrap |
| `core/vp_trace.c`, `core/vp_trace.h` | the run trace lines |
| `core/vp_txtrack.c`, `core/vp_txtrack.h` | the transmissions the scan follows: one per band, one alert each (new / repeat / moved / end) |
| `core/vp_util.c`, `core/vp_util.h` | integer helpers |
| `core/vp_watchdog.c`, `core/vp_watchdog.h` | the continuous-carrier watchdog |
| `platform/vp_alert.c`, `platform/vp_alert.h` | LED / vibration / siren requests, stealth, the confirmation beep and the one-shot vibration |
| `platform/vp_cc1101_spi.c`, `platform/vp_cc1101_spi.h` | one call = one CC1101 access: strobes, registers, the calibration with FSCAL1, the VCO core, the GDO0 self-test |
| `platform/vp_csvlog_file.c`, `platform/vp_csvlog_file.h` | the CSV file on the card: buffer, flush, never a half line |
| `platform/vp_diag.c`, `platform/vp_diag.h` | the stage codes and their table, stack watermarks, breadcrumb, run trace |
| `platform/vp_input.c`, `platform/vp_input.h` | Furi input → the pure key enums |
| `platform/vp_lang_store.c`, `platform/vp_lang_store.h` | a language pack read from the card into the heap |
| `platform/vp_power.c`, `platform/vp_power.h` | the shared 5 V of the GPIO header |
| `platform/vp_radio.c`, `platform/vp_radio.h` | one measurement window |
| `platform/vp_radio_hal.c`, `platform/vp_radio_hal.h` | the internal or the external CC1101: probe, bring-up, tune (VCO + lock + fallback), RSSI, failover |
| `platform/vp_state.c`, `platform/vp_state.h` | the shared state and its snapshot |
| `platform/vp_sound.c`, `platform/vp_sound.h` | the speaker without a thread: siren, preview and beep rendered by a timer of the timer service |
| `platform/vp_melody_store.c`, `platform/vp_melody_store.h` | the melodies on the card: sounds/, the example, the choice of a file, its check |
| `platform/vp_storage.c`, `platform/vp_storage.h` | uplink.cfg / settings.cfg with tmp + rename |
| `platform/vp_datadir.c`, `platform/vp_datadir.h` | 2.3: the app data folder, made once for every writer (diagnostics, session log, melody store) |
| `platform/vp_sysinfo.c`, `platform/vp_sysinfo.h` | the facts of the accordion, the heap guard (`vp_heap_allows`) |
| `ui/vp_radar_draw.c`, `ui/vp_radar_draw.h` | the radar picture |
| `ui/vp_settings_draw.c`, `ui/vp_settings_draw.h` | the settings picture: disclaimer head, rows, accordion, GPS note |
| `ui/vp_view_radar.c`, `ui/vp_view_radar.h` | the radar view and its keys |
| `ui/vp_view_settings.c`, `ui/vp_view_settings.h` | the settings view and its keys |
| `ui/vp_widgets.c`, `ui/vp_widgets.h` | the 1-bit controls |
| `workers/vp_calibration.c`, `workers/vp_calibration.h` | noise floors and discovery |
| `workers/vp_gps.c`, `workers/vp_gps.h` | the GPS on the USART |
| `workers/vp_radio_files.c`, `workers/vp_radio_files.h` | the radio worker's file work |
| `workers/vp_radio_log.c`, `workers/vp_radio_log.h` | what the radio worker writes in the session log |
| `workers/vp_radio_tx.c`, `workers/vp_radio_tx.h` | one transmission = one alert: the centring of a new transmission, the alert, the end |
| `workers/vp_radio_worker.c`, `workers/vp_radio_worker.h` | the radio worker thread |

Resources: `application.fam`, `icon.png` (10 × 10, 1 bit), `images/*.png` (55 pure 1-bit icons drawn pixel by pixel in
`tools/make_icons.py`, the GPS icon `s_gps.png` included; 2.0: no splash picture), `assets/lang/*.lng` (the twelve language packs).

### 1.3 Threads

| Thread | Owns |
|---|---|
| main (GUI dispatcher) | views, the tick (`UI_TICK_MS`): the GPS's lifetime, the reaping of a finished sound |
| radio worker "LesRadio" (4 KB stack) | the radio HAL, calibration, detection, the session log |
| GPS "LesGps" (optional, 1 KB stack) | the USART reader, only while the GPS runs |
| the firmware's timer service (no thread of the app) | one sound at a time: the speaker from its first frame to its last (`platform/vp_sound.c`) |

Shared state is under `state_lock`; the settings model is a locking view model drawn from a copy of the values. 2.0: the
buzzer thread (2 KB of stack for the whole run) and the motion thread are gone; the sound's timer callback never waits (the
speaker is taken with a timeout of 0, the state with a try-lock) and never logs (the timer service has a 1 KB stack).

### 1.4 The radio for 380–385 MHz (2.0)

**What TI says.** The CC1101 is specified for 300–348, 387–464 and 779–928 MHz. Momentum accepts 281–361, 378–481 and
749–962 MHz (the YARD Stick One extended range) and routes 378–481 MHz to the 433 MHz RF path. 380–385 MHz is 2–7 MHz under
TI's band: the VCO runs at 4 × f = 1.52–1.54 GHz, at the bottom of its range, and a lock is not guaranteed.

**The preset** (`core/vp_cc1101.c`, the same registers for the internal and the external chip, loaded by
`furi_hal_subghz_load_custom_preset()` or written and read back over SPI):

| Reg | Name | Value | Why |
|---|---|---|---|
| 0x02 | IOCFG0 | 0x0D | as the firmware preset |
| 0x0B | FSCTRL1 | 0x06 | IF = 26 MHz / 2^10 × 6 = 152.3 kHz |
| 0x08 / 0x07 | PKTCTRL0 / 1 | 0x32 / 0x04 | async, no packet engine |
| 0x14 / 0x13 / 0x11 | MDMCFG0 / 1 / 3 | 0x00 / 0x02 / 0x83 | channel spacing / data rate mantissa as the firmware |
| 0x12 | MDMCFG2 | **0x00** | 2-FSK, SYNC_MODE 000: no preamble, no sync word, no carrier sense (firmware: 0x04) |
| 0x10 | MDMCFG4 | **0xF5** | CHANBW_E = 3, CHANBW_M = 3 → **58.0 kHz**, the narrowest filter; DRATE_E 5 → 1.2 kBaud with MDMCFG3 (firmware: 0x67 = 270.8 kHz) |
| 0x15 | DEVIATN | 0x47 | unused (no demodulation) |
| 0x18 | MCSM0 | **0x08** | FS_AUTOCAL = 00: no second calibration on SRX (firmware: 0x18); the app calibrates and checks the lock itself |
| 0x19 | FOCCFG | 0x16 | as the firmware |
| 0x1D / 0x1C / 0x1B | AGCCTRL0 / 1 / 2 | 0x91 / **0x40** / **0x03** | SmartRF's narrow-band AGC (the owner's choice): every LNA / DVGA step allowed, MAGN_TARGET 33 dB, the LNA lowered first; the RSSI stays input-referred, the floor is measured at every start (firmware: 0x91 / 0x00 / 0x07) |
| 0x20 | WORCTRL | 0xFB | as the firmware |
| 0x22 / 0x21 | FREND0 / FREND1 | 0x10 / 0x56 | as the firmware |
| 0x03 | FIFOTHR | **0x47** | ADC_RETENTION = 1 (SmartRF, filter below 325 kHz): a chip that slept wakes with the TEST values below |
| 0x2C | TEST2 | **0x81** | SmartRF, filter below 325 kHz (reset 0x88) |
| 0x2D | TEST1 | **0x35** | SmartRF, filter below 325 kHz (reset 0x31) |
| 0x0C | FSCTRL0 | 0x00 | no frequency offset (the reset value, written so that no earlier user of the chip leaves one) |
| 0x23 | FSCAL3 | **0xE9** | CHP_CURR_CAL_EN = 11: the charge-pump current is calibrated with the VCO (SmartRF; reset 0xA9) |
| 0x3E | PATABLE | C0 00 00 00 00 00 00 00 | the firmware's default; the app never transmits |

**Per frequency** (`platform/vp_radio_hal.c`, `vp_radio_hal_set_frequency`):

1. *VCO core (TI's rule, `vp_cc1101_vco_high`)*: from 322.88 MHz in 281–361, from **430.5 MHz** in 378–481 and from 861 MHz in
   749–962 the high core is forced (TEST0 = 0x09, FSCAL2 = 0x2A); below, the calibration chooses it (TEST0 = 0x0B,
   FSCAL2 = 0x0A, the reset values). 380–385 and 390–395 MHz keep the reset values, PMR446 gets the high core. The two
   registers are written **only when the choice changes** (a band change); the cache is reset by every bring-up (SRES, the
   firmware's preset load) and invalidated by a failed write. The internal chip is written over the firmware's own handle
   `furi_hal_spi_bus_handle_subghz`, between two `furi_hal_subghz_*` calls.
2. *Frequency and calibration*: the internal chip through `furi_hal_subghz_set_frequency_and_path()` (FREQ, SCAL, the RF path);
   the external chip gets FREQ2..0 in one burst and up to `EXT_PLL_CAL_TRIES` (3) SCAL strobes.
3. *Lock*: FSCAL1 is read after the calibration; 0x3F = no lock (SWRS061, SWRZ020).
4. *Fallback*: no lock → the other core, steps 2–3 once more. A channel locked by neither is **not measured** in that window
   (`WindowResult.tuned = false`: the window keeps the channel's state, no false level from a free-running VCO), counted and
   logged at the 1st, 2nd, 4th … time.
5. *Robustness*: an internal chip whose registers do not answer is tuned by the firmware alone from then on (logged once).

Examples (26 MHz crystal, word = f × 2^16 / 26 MHz, truncated as the firmware does):

| Channel | FREQ2 FREQ1 FREQ0 | Synthesized | VCO setting (TEST0 / FSCAL2) |
|---|---|---|---|
| 380.000 MHz | 0E 9D 89 | 379,999,664 Hz | 0x0B / 0x0A |
| 381.0125 MHz | 0E A7 81 | 381,012,115 Hz | 0x0B / 0x0A |
| 384.000 MHz | 0E C4 EC | 383,999,877 Hz | 0x0B / 0x0A |
| 390.0125 MHz | 0F 00 1F | 390,012,298 Hz | 0x0B / 0x0A |
| 446.00625 MHz | 11 27 72 | 446,006,164 Hz | 0x09 / 0x2A |

**Timing.** Uplink windows last 60 ms (≥ one 56.67 ms T.E.T.R.A. frame), scan windows 16 ms, PMR windows 6 ms, one RSSI sample per
tick after `RX_SETTLE_MS` (1 ms). TI DN505 puts the first valid RSSI at about 1.3–2.1 ms with a 58 kHz filter; the first sample
may be stale and `MIN_HITS = 2` keeps one stale sample from making a hit (KNOWN_ISSUES KI-04). Not adopted, decided by the owner
on the documents (section 0, request B): a per-channel FSCAL cache (impossible on the internal chip, ≈ 1 % of an uplink window
on the external one), a 16–18 ms uplink window (shorter than a T.E.T.R.A. frame: a burst would be missed), a 450 µs settle (shorter
than DN505's RSSI response).

### 1.5 The session log (CSV streaming)

`core/vp_csvlog.c` formats one line per event (start, alert, still active, activity end, carrier muted / released, failover, session end) with the
position of the GPS when there is a fresh fix; `platform/vp_csvlog_file.c` keeps the lines in a `CSVLOG_BUFFER` (1,024 B) buffer
on the heap **only while the log is On** and writes them when the buffer is nearly full, after `CSVLOG_FLUSH_MS` (5 s) and at
the end of the session. A write opens, appends and closes (no file stays open; a pulled card costs one write, never the file
system). **2.2:** the report is created only by the **first alert** (T.E.T.R.A. or PMR446): the lines before it (the start, the
calibrations, the base stations) wait in the buffer and reach the card with it; a session without an alert leaves **no file**.
The file starts with a UTF-8 BOM, then **line 1** is a `#` note for an AI that reads the report ("Generated by Ciocanul lui Calin |
AI_INSTRUCTIONS: …": reply in the user's language, name the antenna, the mode and the GPS, explain every number in plain words),
**line 2** the header in English in every language (`Date,Time,Uptime_s,Event,Band,Channel,Frequency_MHz,RSSI_dBm,Threshold_dBm,
Margin_dB,Duration_s,Radio,Mode,Latitude,Longitude,Satellites,Detail`), the events from line 3. The Session start line names
neither the app nor the firmware API. The name is one no other file has (`YYYY-MM-DD_HH-MM-SS.csv`, then `_2` … `_99`); a write cut
short is cut back to the last whole line; lost lines are counted. **Settings → Clear Reports** deletes every `.csv` / `.tmp` of
`reports/` (the folder and any other file stay) and shows how many.

### 1.6 The GPS (2.0)

* **Lock.** The row is usable only when the external CC1101 (the dev board) answered at the start (`dev_board`, set once by the
  radio worker) and no safe mode is in force; otherwise it shows Off, ignores LEFT / RIGHT / OK and shows the note
  *Works only with an external dev board.* in the language of the screens. settings.cfg keeps the owner's choice for the
  next start with the board.
* **On.** `vp_gps_start()`: the heap guard (`vp_heap_allows`), the 5 V of the header (shared with the external CC1101), the
  expansion service disabled, the USART (pins 13 TX / 14 RX) at 9600 bps, a 512 B stream buffer, the thread "LesGps", then the
  receive interrupt.
* **Auto-off.** A start that finds the USART held by another program, or hears no sentence with a right checksum from a
  `$GP` / `$GN` talker within `GPS_NMEA_WAIT_MS` (3 s), is stopped in reverse order (interrupt, thread joined and freed, USART
  released, expansion service enabled, stream buffer freed, 5 V share released) and switched Off in settings.cfg.
* **Off by hand / safe mode.** The same stop; the position is forgotten (the log's columns are empty from then on).

### 1.7 The settings screen (2.0)

Title bar, then **the disclaimer** ("Disclaimer: Works best with an external dev board and external antenna.", translated),
wrapped to 118 px in at most three lines, then the rows. Whenever the first row is selected the window stands at the head
(disclaimer and first row whole). The last row is the About accordion **"By Ciocanul lui Calin"** (three quick OK or OK long):
the facts read when it opens (version, build in words, size of the .fap, heap free / total / lowest, firmware and API, the radio),
then the author's Romanian page in every language: name, e-mail c4talin [at] googlemail [dot] com, tulceni.ro, DESPRE MINE, STATUS and the
quote „Toate războaiele se bazează pe înșelăciune." (Sun Tzu, Arta războiului, cap. I, adaptare), folded to ASCII for the
font. Opening it gives one short vibration; applying Romanian in the Language row gives a short 1 kHz beep (60 ms).

### 1.8 The custom melody (Settings -> Custom, Custom File)

The siren and its preview can play a melody of the owner's instead of the built-in whoops. The files are `.csv` in
`/ext/apps_data/law_enforcement_sniffer/sounds/` and **2.2:** in its folders, up to three deep (made at the start; when sounds/ is
empty, the example `custom_melody.csv` is written there, never over an existing file). The Custom File row browses **one folder at
a time**: `..` first (outside sounds/ itself), then the folders, then the files, each group in name order; **OK on a folder opens
it**, **OK on `..` or Back goes up** one folder; no list is kept in RAM (one pass over the folder per key), so hundreds of files in
many folders cost nothing. Right after **Siren Volume**: **Custom** (On / Off, Off by default) and **Custom
File**, a browser to listen before choosing: LEFT / RIGHT show the previous / next file in name order (no wrap) and play it at
once (Custom On or Off): one cycle of a valid melody, or two low beeps (400 Hz) for a file that is not valid; a new key cuts the
sound of the key before. The shown file is not applied yet (the pill is raised, the note says "<name> - OK = use it"); **OK**
makes it the siren's melody (Custom On, kept, a confirmation beep), on the file in use OK plays it again, on an invalid file OK gives
the error beep and changes nothing. Leaving the row without OK shows the file in use again. The note under the row: the whole name,
"No valid melody in sounds/", "<name> - invalid, built-in siren", "<folder>/ - OK = open" or ".. - OK/Back = up". Both choices are kept in
`settings.cfg` (`sound_type=builtin|custom`, `custom_file=<path relative to sounds/>`, e.g. `custom_file=Sirene RO/rapid/yelp.csv`);
the row opens in the folder of the file in use. Reset Settings leaves the files.

```csv
# repeat_count=2                      (optional, 1..10: the cycles an alert plays; the preview plays one)
# pause_between_cycles_ms=200         (optional, 0..5000, whole 10 ms)
freq_hz,freq_end_hz,duration_ms,volume_pct
1200,1200,120,70                      a fixed tone (start = end)
1500,1900,180,85                      a glide, a new frequency every 20 ms
0,0,100,0                             a pause (both frequencies 0)
```

| Limit | Value | Why |
|---|---|---|
| file | 2048 B (.csv and .fmf) | 96 rows of the longest step are 1920 B; a heap block only while a file is read |
| steps | 96 (a .csv row or a .fmf note) | 10 B each: the melody is one block of about 970 B while Custom is On |
| frequency | 100..5000 Hz, or 0,0 | the speaker HAL divides 128 kHz by it into a 16-bit autoreload; above 5 kHz the pitch is off by > 2 % |
| duration | 10..5000 ms, rounded to 10 ms | the sound timer's frame: a .csv time such as 55 becomes 60 (2.2); a note of a .fmf longer than 5 s is refused |
| volume | 0..100 % | of the Siren Volume level (Low / Mid / High); Off is silent |
| whole sound | <= 10 s | repeat x cycle + (repeat - 1) x pause; an alert must not hold the speaker longer. A .csv whose repeats pass it plays fewer cycles; a .fmf song longer than that is cut |
| name | 5..31 characters, `A-Z a-z 0-9 _ - .`, `.csv` or `.fmf` (any case) | a base name; the path (up to 3 folders) at most 95 characters |

Grammar of a .csv: ASCII, LF or CRLF, the header exactly once, four plain decimal numbers per row (no sign, point, blank or quote),
only `repeat_count` and `pause_between_cycles_ms` are directives (any other `# word=value` is a comment, so a misspelled directive is
silently a comment), `#` comments and blank lines anywhere. A file that breaks a rule is not played at all: the built-in siren plays, the row says so, the log has one line with the reason and the
line number. Mute, Stealth, the volume, a busy speaker and safe mode rule the melody as they rule the siren.

**2.3: three short OK = Stealth, the roger beep.** On the radar, OK short toggles the mute and OK long opens the Settings, as before;
three short OK in a row (each within 400 ms of the one before) switch Stealth instead: the first two toggle the mute, the third gives it
back as it was and switches Stealth (the same action as RIGHT long; it is kept in `settings.cfg`). A strong PMR446 transmission (a peak
at or above the siren threshold, in PMR and in HYBRID mode) ends the alert with the walkie-talkie **roger beep**, built into the image:
1000 Hz 55 ms, a 25 ms pause, 1500 Hz 85 ms, in the Siren Volume; it is heard with `sound_type=custom` too (the melody replaces the siren
only), and never with mute, stealth, the volume Off or the safe mode of the siren. It shares the pause of the T.E.T.R.A. siren. See KNOWLEDGE_BASE Q97, KNOWN_ISSUES KI-17.

**2.3: Back swapped, exit beep.** On the radar, **Back short** now starts the full recalibration (not while one is already queued or
running) and **Back long** leaves the app, also in the middle of a calibration; in 2.0 - 2.2 it was the other way round. Leaving with Back
long ends with a short **double beep** (1800 Hz 40 ms, 40 ms pause, 1800 Hz 40 ms, in the Siren Volume), silent with mute, stealth and the
volume Off. See KNOWLEDGE_BASE Q98, KNOWN_ISSUES KI-18.

**2.3: more free RAM.** The block the app keeps for the whole run is 1,464 B smaller (5,612 -> 4,148 B: the uplink list in one byte per
entry, a 12-byte detection state per channel), the save of the uplink list asks for 2 KB less, and the image is 71,143 B: the note for an AI of the reports and the example melody
are now files of the app's assets (`assets/report/note.txt`, `assets/sounds/custom_melody.csv`), which the loader does not copy into
RAM. See
KNOWLEDGE_BASE Q99.

**`.fmf` songs (2.2).** The Flipper Music Player's own file (`Filetype: Flipper Music Format`, `Version: 0`, `BPM`, `Duration`, `Octave`,
`Notes: 4A, 8D#., 4P`) is accepted next to the `.csv`, in the same folders, with the same browser, audition, OK and `settings.cfg` entry.
One note is one step at 100 % of the Siren Volume; keys in any case and order, `#` comments, a BOM and CRLF are fine; `repeat_count` and
`pause_between_cycles_ms` are optional additions of this app. A song longer than 10 s or 96 notes is **cut** where it stops fitting (the
log says after how many notes), a `.fmf` over 2048 B is read in part, a note or pause over 5 s or outside 100..5000 Hz refuses the file.
Examples and the exact rules: `docs_2_1/fmf_exemple/`. The sound on a real piezo was not heard (KNOWN_ISSUES KI-14).

Ready melodies: `docs_2_1/melodii_politie/` (fourteen files: siren patterns of several countries, Morse "POLITIE", original jingles,
the owner's `sound_of_da_police.csv`; list in `CITESTE_MELODII.txt`), generated by `tools/make_melodies.py` and checked by the app's
own parser in `tests/check_melody_files.py` (release step `melody_files`).

### 1.9 Languages

English and Romanian are built in; Dansk, Deutsch, Español, Suomi, Français, Magyar, Italiano, Nederlands, Norsk, Polski,
Português and Svenska are packs (`assets/lang/<token>.lng`, VPT1, ASCII), read into the heap only while that language is in
use (a missing key shows English).

---

## 2. Build, install, configure

```bash
# a Momentum checkout at API 87.1 (e.g. /root/Momentum-Firmware)
cp -r law_enforcement_sniffer /root/Momentum-Firmware/applications_user/
cd /root/Momentum-Firmware
./fbt fap_law_enforcement_sniffer
# result: build/f7-firmware-C/.extapps/law_enforcement_sniffer.fap
```

Copy the `.fap` to `/ext/apps/Sub-GHz/` and start **Apps → Sub-GHz → T.E.T.R.A. (Law Enforcement Sniffer)**. The language packs are unpacked by the
firmware from `fap_file_assets="assets"` at the first start. `VP_BUILD_STAMP=YYYYMMDDHHMM ./fbt fap_law_enforcement_sniffer`
gives several builds the same stamp.

Files on the card (`/ext/apps_data/law_enforcement_sniffer/`): `uplink.cfg` (the uplink list), `settings.cfg` (**2.2:** every one of
the fifteen keys, each under a comment with its valid values: language, the switches, `gps=on|off`, the mode, the threshold and its
levels, mute, stealth, the siren volume, `auto_scan=off|30|60|90`, `auto_calibration=off|5|20|40|60|120|180`, `sound_type`,
`custom_file`; it can be edited by hand on any device: a BOM, CRLF, any case, comments after a value, any order, up to 4 KB read;
a `custom.cfg` of an older version is never read or deleted), the reports (`reports/*.csv`), the melodies (`sounds/`), `lastrun.txt` (crash breadcrumb),
`trace.txt` / `crash_trace.txt` (the run trace while "Debug Trace" is On).

Host checks (repository root, `MOMENTUM_DIR` = the Momentum checkout, an `arm-none-eabi-gcc` on `PATH` for the ARM steps):

| Command | What it checks |
|---|---|
| `python3 -I tests/run_logic_tests.py` | every `core/*.c` under ASan + UBSan |
| `python3 -I tests/check_architecture.py` | layers, includes, exports, 400 lines per file |
| `python3 -I tests/check_source_contracts.py` | source-level contracts |
| `python3 -I tests/check_api_symbols.py`, `check_cc1101_constants.py`, `check_firmware_facts.py` | the firmware's exports, registers, pins and behaviours the app relies on |
| `python3 -I tests/check_stack_frames.py`, `run_static_analysis.py` | stack budget on the ARM objects, GCC `-fanalyzer` / clang `--analyze` |
| `python3 -I tests/run_simulation.py asan\|tsan\|noprobe` | the whole app on simulated Furi (threads, mutexes, the timer service) / CC1101 (internal and external) / USART / SD / GUI |
| `python3 -I tests/run_mutation_controls.py fast\|sim` | deliberate defects that the checkers must catch |
| `python3 -I tests/verify_fap.py <fap> --expect-version 2.3.0` | the built image: version, imports, size < 74,000 B |

---

## 3. Requirement specification (basic to enterprise)

| Level | Requirement | Implementation | Verified by |
|---|---|---|---|
| Basic | Tune 380–385 MHz on either chip | `vp_cc1101_frequency_regs`, `vp_radio_hal_set_frequency` | unit tests, sim `ext_pa4`, `vco_bands_internal` |
| Basic | GPS row On / Off, Off by default | `SettingsItemGps`, `gps=` in settings.cfg | unit tests, sim `gps` |
| Basic | Every setting is kept at every change and comes back at the next start | `vp_state_sync_prefs_locked`, `VpPrefs`, `vp_prefs_parse` / `vp_prefs_format` | unit tests, sim `settings_persist`, `reset_settings` |
| Intermediate | Auto Scan: the full calibration of BACK short by itself, Off / 30 / 60 / 90 m, Off by default | `SettingsItemAutoScan`, `worker_auto_due`, `vp_auto_scan_period_ms` | unit tests, sim `auto_scan` (the tick is moved forward; HARDWARE REQUIRED for the real clock) |
| Intermediate | 2.2: Auto Calibration: a quick calibration by itself, Off / 5 / 20 / 40 / 60 / 120 / 180 m, the uplink list kept | `SettingsItemAutoCal`, `worker_auto_due`, `vp_auto_cal_period_ms` | unit tests, sim `auto_calibration` (the tick moved forward) |
| Advanced | 2.2: settings.cfg edited by hand is taken as meant; written whole with comments, tmp + sync + rename | `vp_prefs_parse`, `vp_prefs_format`, `storage_read_head`, `storage_replace_file` | unit tests, sim `prefs_hand_edit`, `settings_persist` |
| Advanced | 2.2: folders of sounds/ (3 deep), path in custom_file, no list in RAM | `platform/vp_melody_store.c` (`folder_scan`, `Work`), `vp_melody_path_ok` | unit tests, sim `melody_folders`, `melody_missing` |
| Advanced | 2.2: report: AI note on line 1, English header on line 2, created by the first alert only; Clear Reports | `CSVLOG_AI_NOTE`, `vp_csvlog_file_arm`, `vp_csvlog_reports_clear` | unit tests, sim `csvlog_*`, `clear_reports` |
| Advanced | 2.2: Reset Settings ends the app, deletes settings.cfg and restarts it through the loader | `vp_state_request_restart`, `vp_app_relaunch` (`loader_enqueue_launch`) | sim `reset_settings` (the loader's queue modelled; HARDWARE REQUIRED for the real relaunch) |
| Basic | Romanian About page, disclaimer on top | `vp_about_accordion_text`, `vp_settings_layout` | unit tests, sim `about_accordion`, `settings_head` |
| Intermediate | VCO core per TI band, written only on change | `vp_cc1101_vco_high`, `vco_select` | sim `vco_bands_internal` / `vco_bands_external` (writes = 2 × band changes) |
| Intermediate | PLL lock check and fallback core | `vp_cc1101_spi_calibrate`, the two-core loop | sim `vco_fallback_internal`, `vco_bands_external`, `ext_pll_*` |
| Intermediate | GPS locked without the dev board / in safe mode | `gps_locked`, `app_gps_tick` | sim `gps_locked`, `gps_safe_mode` |
| Advanced | GPS auto-off: busy USART or no `$GP`/`$GN` in 3 s, everything freed | `app_gps_tick`, `vp_gps_stop`, `vp_nmea_gnss_talker` | sim `gps_busy`, `gps_silent_off` (heap back to its value) |
| Advanced | Disclaimer and GPS note fit in 14 languages | packs + `SettingsNote.cut` | sim `settings_head`, `gps_locked` |
| Enterprise | Image < 74,000 B | language block with 16-bit offsets, packs on the card; 2.0 (B): no motion, buzzer thread, splash, long stage texts | `tests/verify_fap.py` |
| Enterprise | Siren tones unchanged without a thread | `platform/vp_sound.c` renders `vp_siren_tone_frame()` at 10 / 5 ms from a timer | sim `siren_extreme`, `siren_organ`, `siren_mute_mid`, `siren_busy`, `siren_quit_mid` |
| Enterprise | Old files still read | settings.cfg `shake=` skipped, the retired bit of lastrun.txt dropped | unit tests, sim `diag_retired_motion_bit` |
| Enterprise | No data race, no leak, no UB | locks, heap accounting in the simulator | ASan + UBSan, TSan, heap-at-rest checks |
| Enterprise | Every new rule guarded | mutation rows | `tests/run_mutation_controls.py` |

---

## 4. Code standards

C (gnu2x), `-Wall -Wextra -Werror`, no dynamic allocation in `core/`, every optional heap block guarded by `vp_heap_allows()`
(4 KB reserve), no 64-bit division in the image, ≤ 400 lines per `.c`, one place per class of firmware call (the internal tune,
the speaker, the USART, the 5 V), comments that say why, a test next to every rule.

**Dead code (2.0, request B).** No exported function without a user (`tests/check_architecture.py`), no unused static function
or variable (`-Werror`), no macro, text, field or include that nothing reads; functions that only the host tests need are compiled
only with `VP_HOST_TESTS` (`vp_csvlog_event_name`, `vp_orga_duration_ms`, `vp_lang_pack_key_hash`, `vp_lang_pack_key`). Removed
in this pass besides the three modules: `vp_isqrt_u32`, `vp_progress_percent`, `vp_signal_class_name`, `vp_lang_on_off`,
`vp_state_alert_active`, `vp_alert_toggle_mute` and its pulses, `vp_splash_done` / `vp_splash_bar_px`, `ABOUT_BRAND_NAME`,
`APP_SHORT_NAME`, `REPORT_PLATFORM`, `SPEAKER_ACQUIRE_TIMEOUT_MS`, the texts `VpStrAppName` / `VpStrRadarAccOff` / `VpStrRowShake`,
three unused includes, the simulator's I2C model and every scenario of the removed features. Kept on purpose: the register names
FREQ1 / FREQ0 of the CC1101 map (checked against the firmware's `cc1101_regs.h`) and the full enum of the chip's states.

## 5. Security principles

Receive only: no TX strobe exists in the code (contracts), PATABLE holds the firmware default. No network. Files are written
with tmp + rename; an existing log is never overwritten. The USART, the SPI pins, the speaker and the 5 V are given back on
every path (stop, failure, exit). A crash switches the risky feature off at the next start (safe mode). Only the public contact
(c4talin [at] googlemail [dot] com) is in the program and the documents.

## 6. Compatibility matrix

| Item | Supported | Notes |
|---|---|---|
| Firmware | Momentum, API 87.1 (`mntm-012`, `d3f89df`) | a `.fap` is tied to its API version |
| Target | f7 (Flipper Zero) | F18 has no `furi_hal_subghz_*` exports |
| Internal CC1101 | yes | 378–481 MHz on the 433 MHz path (KNOWN_ISSUES KI-03) |
| External CC1101 | Ebyte E07 / AIO board, CS = PA4 or PC3, 5 V on pin 1 | VERSION 0x14 or 0x04 |
| GPS | NMEA 0183 at 9600 bps on pins 13 / 14 (NEO-6M, NEO-M8N, ATGM336H) | `$GP` / `$GN` talkers |
| Motion sensor | — | removed in 2.0 (a `shake=` line of settings.cfg is skipped) |
| Languages | 14 (2 built in, 12 packs) | ASCII fonts |

## 7. Verification status

> The numbers below are those of the full release chain (`python3 tests/run_release_checks.py`, then `python3 tests/fill_doc_tokens.py`)
> on the source tree named in the last row; the logs are in `dist/verification/`.

Everything below ran on a host (the simulator of `tests/sim/`, the ARM objects of the real build); nothing was measured on a radio
bench (KNOWN_ISSUES KI-09). The numbers are written into this file by `tests/fill_doc_tokens.py` from the logs in `dist/verification/`,
which belong to the source tree named in the last row.

| What | Result |
|---|---|
| Pure-logic checks (ASan + UBSan) | 1,873,744 checks, 0 failures |
| Source-level contracts | 315 contracts |
| Architecture (layers, includes, 400 lines) | 112 files, 306 project includes |
| CC1101 constants and pins against the firmware | 101 checks, 0 failures |
| Firmware facts the app depends on | 1,345 checks, 0 failures |
| Whole-app simulation, ASan + UBSan | 126 scenarios, 39,994 checks, 0 failures (about 26 min) |
| Whole-app simulation, ThreadSanitizer | 126 scenarios, 39,934 checks, 0 failures |
| Probe of the external CC1101 compiled out | 62 checks, 0 failures |
| Mutation controls (deliberate defects) | 254 defects, all caught |
| Static analysis | static analysis of every `.c` file against the firmware headers: GCC `-fanalyzer` 6 warning(s) of kind `-Wanalyzer-possible-null-argument`, `-Wanalyzer-possible-null-dereference`; clang `--analyze` no diagnostic |
| Stack of the threads (ARM objects) | largest frame 400 B (`vp_csvlog_file.c:csvlog_open.constprop.0`) |
| Build | both builds ended with exit code 0 (release and debug), no warning from this app, fbt's SDKCHK and APPCHK passed; two clean rebuilds gave the same SHA-256 for both files |
| Build controls | an unused static variable added to core/vp_util.c stops the build (-Werror=unused-variable, exit code 2), checked on the 2.3 tree |
| Release `.fap` | `dist/law_enforcement_sniffer_2.3.0.202612021639_api87.1.fap`, 172,188 B, SHA-256 `f1c6482018d015218ba75e1712670c47170aedfc27a7e226f0dde246007f17f7` |
| Version of the build | `2.3.0.202612021639` (stamp 202612021639) |
| Image in RAM | 71,143 B (.text + .rodata + .data, `tests/verify_fap.py`; the limit is 74,000 B; the `.fap` file is 172,188 B) |
| Debug `.fap` | 195,632 B, SHA-256 `699d5d886b4c80f3fd4e9283f5d769bc982666505c9c59f7fda087edf749761a` |

Source tree digest `6a32bcec7666d49d368ad30e81726aba7b238f05d060578f30798e9945046137` (160 files of `law_enforcement_sniffer/`, listed in `dist/SOURCES.sha256`).
