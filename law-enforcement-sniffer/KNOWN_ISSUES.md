# Law Enforcement Sniffer 2.0.0 — Known Issues and Limits

Every item below is a limit that is known, measured or reasoned from a primary source, with what the app does about it.
Nothing here was measured on a radio bench: the app was built, run on the host simulator (ASan + UBSan, TSan) and checked
against the firmware sources (Momentum API 87.1); the owner's Flipper is the only real device it ran on.

## KI-01 — 380–385 MHz lies below the band TI specifies for the CC1101

* **Fact.** TI specifies the CC1101 for 300–348, 387–464 and 779–928 MHz (datasheet SWRS061). The TETRA uplinks
  (380–385 MHz) are 2–7 MHz under the 387 MHz edge. The firmware (Momentum, "extended range" of the YARD Stick One:
  281–361, 378–481, 749–962 MHz) accepts them; TI guarantees nothing there.
* **What happens.** The VCO runs at 4 × f, 1.52–1.54 GHz, at the bottom of its range. On some chips (temperature,
  process) the PLL may not lock. The owner's Flipper receives at 381 MHz (1.1).
* **What the app does (2.0).** After every calibration it reads FSCAL1: 0x3F means "no lock" (SWRS061 "VCO", errata
  SWRZ020). It then tries the other VCO core once (KI-02); a channel locked by neither core is **not measured** in that
  window (no false level from a free-running VCO) and the log says so at the 1st, 2nd, 4th, 8th … time
  (`CC1101: no PLL lock at <Hz> Hz with either VCO core`). The release log counts them (`Radio released, N tunes without a
  PLL lock`).
* **Not done.** No temperature compensation, no FSCAL1/FSCAL2/FSCAL3 cache of a known-good calibration per channel
  (TI's "fast frequency hopping"): every tune calibrates (≈ 720 µs), which costs ≤ 1.2 % of a 60 ms uplink window.

## KI-02 — The VCO core per band follows TI's rule, not a measurement of this unit

* TI (SmartRF Studio, TI E2E "CC1101 VCO selection"): from 322.88 MHz (band 300–348), 430.5 MHz (387–464) and 861 MHz
  (779–928) the high core is forced (TEST0 = 0x09, FSCAL2 = 0x2A); below, the calibration chooses the core
  (TEST0 = 0x0B, FSCAL2 = 0x0A, the reset values). The firmware's extended bands use the rule of the TI band they extend.
* Consequence: 380–385 and 390–395 MHz keep the reset values; PMR446 (446.00625–446.19375 MHz) gets the high core.
* The registers are written only when the choice changes (band change: scan ↔ PMR), for the internal chip over the
  firmware's own SPI handle (`furi_hal_spi_bus_handle_subghz`), between two `furi_hal_subghz_*` calls. If that access
  ever fails, the internal chip is tuned by the firmware alone from then on, as in 1.x (logged once:
  `Internal CC1101: no register access, no lock check`).
* Not measured on hardware: the simulator models TI's rule, not a real VCO.

## KI-03 — The internal Flipper front end is a 433 MHz path

* `furi_hal_subghz_set_frequency_and_path()` puts every frequency of 378–481 MHz on the 433 MHz RF path. Its filter and
  matching are made for 433.92 MHz; at 380 MHz the received level is lower than with an antenna and front end made for
  380–400 MHz. How much lower was not measured. The settings disclaimer says it: *works best with an external dev board
  and external antenna*.

## KI-04 — RSSI timing: the first sample of a window may be stale

* TI DN505: with a 58 kHz filter the RSSI is valid ≈ 1.3–2.1 ms after RX starts. The app waits `RX_SETTLE_MS` (1 ms;
  `furi_delay_ms(1)` lasts 1–2 ms) and samples once per tick. The first sample may still carry the level of the previous
  channel; `MIN_HITS = 2` (two samples above the threshold per window) keeps a single stale sample from making a hit.
* Not changed in 2.0 on purpose: a longer settle (2 ms) would push three PMR windows past one 27.5 ms DMR Tier I burst
  (KB Q40), which the short PMR window exists to catch. MCSM0 = 0x08 (2.0) removed the second calibration on SRX
  (≈ 720 µs per window), so the window starts earlier than in 1.x.

## KI-05 — AGC and test registers

* 2.0 (the owner's choice, request B): SmartRF's narrow-band AGC, AGCCTRL2 = 0x03 (every LNA and DVGA gain step allowed,
  MAGN_TARGET 33 dB), AGCCTRL1 = 0x40 (AGC_LNA_PRIORITY: the LNA gain is lowered first), AGCCTRL0 = 0x91. Until then the app kept
  the firmware's values (0x07 / 0x00 / 0x91). The CC1101 reports an input-referred RSSI (it subtracts its own gain), and the
  noise floor of every band is measured at every start (no floor is saved), so the thresholds follow; the absolute levels may
  differ by a few dB from those the firmware's Sub-GHz app shows for the same signal. Not measured on hardware.
* MDMCFG4 = 0xF5 (2.0, request B; 0xF7 before): the same 58 kHz filter, DRATE_E 5 instead of 7 (1.2 instead of 4.8 kBaud with
  MDMCFG3 0x83). The data rate only matters for a demodulator, which this app never uses. MDMCFG2 = 0x00 drops the
  carrier-sense qualifier of SYNC_MODE 100, which nothing in the app reads.
* TEST2 = 0x81, TEST1 = 0x35, FIFOTHR.ADC_RETENTION (0x47) and FSCAL3 = 0xE9 are SmartRF's values for a receive filter below
  325 kHz (datasheet, FIFOTHR; FSCAL3: the charge-pump calibration). Their effect on sensitivity was not measured here.

## KI-06 — The GPS

* The GPS row is usable only when the external CC1101 (the dev board) answered at the start; otherwise it is locked:
  Off, LEFT / RIGHT / OK do nothing, the note "Works only with an external dev board." is shown. A module plugged in later
  needs a restart of the app. A board lost during the run keeps the GPS it had (the GPS has its own pins).
* Safe mode (a feature switched off after a crash) locks the row and stops the GPS.
* A start that finds the USART held by another program, or hears no `$GP` / `$GN` sentence with a right checksum within
  3 s (`GPS_NMEA_WAIT_MS`), stops the GPS (interrupt, thread, USART, expansion service, stream buffer, share of the 5 V)
  and switches it Off in settings.cfg. A module that sends only another talker (`$GL` GLONASS-only, `$GA`, `$BD`) counts
  as silent.
* 9600 bps only (`GPS_BAUD`); no configuration of the module is sent (the app never transmits on the USART).

## KI-07 — Image size

* The image the loader copies into RAM is kept under 74,000 B (`tests/verify_fap.py`): every byte of it is heap the app
  does not have. 2.0 moved the language table to 16-bit offsets into one block and the twelve extra languages into packs
  on the SD card (73,907 B), then removed the accelerometer, the splash, the buzzer thread and the long texts of the stages
  (request B): the image of this release is in README section 7. The 62–64 KB the request expected were not reached: the
  removed parts were about 6 KB of the image; the rest is the radio, the detection, the screens, the session log and the GPS,
  which the request keeps. The buzzer thread's 2 KB of stack and its thread record are heap that no longer exists.
* 2.2: the .fmf support and the audit's remedies left about 1.2 KB under the limit (the figure is in README section 7).
  `tests/verify_fap.py` prints a WARN under 2,000 B: a new feature must free image first.

## KI-08 — Languages

* Romanian and English are built in; the other twelve are packs (`assets/lang/<token>.lng`, unpacked by the firmware).
  A missing or damaged pack shows English. The fonts hold ASCII only: every text is folded (ă → a, ș → s …).
* The disclaimer at the head of the settings list must fit three lines (118 px) in every language; the simulator checks
  all fourteen (`settings_head`).

## KI-09 — What was not tested

* No RF bench, no spectrum analyzer, no second Flipper, no AIO board in this environment: the external CC1101, the GPS
  module, the PLL behaviour and the timer service are simulated (tests/sim/sim_ext_radio.inc, tests/sim/sim_impl.c).

## KI-10 — The sound without a thread (2.0)

* The siren, its preview and the beep are rendered by a timer of the firmware's timer service (`platform/vp_sound.c`). That
  task runs at the firmware's timer priority (`configTIMER_TASK_PRIORITY` = 2, below the app's threads at 16) on a 1 KB stack,
  shared with the firmware's own timers. A frame comes late only while a thread of higher priority computes (the radio worker
  sleeps between its samples); the frame of the moment is computed from `furi_get_tick()`, so a late frame never shifts the
  tone, it is only played late. On the device the jitter was not measured (KI-09); in the simulator every scenario of the siren
  passes with the frames of 1.x (`siren_extreme`, `siren_organ`, `siren_mute_mid`, `siren_busy`, `siren_quit_mid`).
* The callback takes the speaker with a timeout of 0: another program that holds it costs the sound, never the LED and the
  vibration (1.x waited up to 100 ms).

## KI-11 — Short stage codes in trace.txt (2.0)

* The stage lines of the start, of the radio probe and of the GPS are codes (`BA`, `R01`, `RP3`, `S10 1536` …); the table is in
  `platform/vp_diag.h` and in KNOWLEDGE_BASE Q86. A trace of 1.x (long texts) is still readable by a person; the scripts of 1.x
  that looked for the long texts do not apply to a trace of 2.0.

## KI-12 — One transmission = one alert: tuned in a model, not on a Flipper (2.1)

* The de-duplication (`core/vp_txtrack.c`) and the centring (`workers/vp_radio_tx.c`) were verified against the simulator's model of a
  handset (`sim_rf_skirt_db_per_khz`, a TDMA burst of one slot in four): scenarios `ptt_one_alert`, `pmr_splatter_centre`,
  `carrier_watchdog`, `siren_*`. The real width of the skirt, the real burst timing and the time to measure the neighbours
  were not measured on a Flipper (KI-09). If a handset of another kind is announced twice, the spans to tune are `TX_HANG_MS`
  (1500 ms), `TX_POST_GUARD_MS` (1200 ms), `TX_GUARD_HZ`, `TX_RECENTER_DB` and `TX_CENTER_DB` in `core/vp_config.h`.
* A new press needs a pause of more than about 2.7 s (the hang and the guard) after the end of the previous one, otherwise it is
  the tail of the same transmission and is not announced again; a carrier that stays on is one alert and ends only when it is quiet.
* The Custom band, the Custom (WAV) siren sound and the data band were removed at the owner's request. `custom.cfg` of an older
  version stays on the card, never read and never deleted; the retired keys of `settings.cfg` are read and dropped.

## KI-14 — The custom melody: tested on the host and in the simulator, not heard on a Flipper

* The parser, the limits and the frames are host tests; the folder, the example, the choice, `settings.cfg`, the preview, the alert,
  mute, a broken or removed file and Reset Settings run in the simulator. The sound on the piezo was not heard (HARDWARE REQUIRED).
* The speaker HAL clips the volume to half the PWM period: above about 2.5 kHz a loud step at High is quieter than its `volume_pct`
  says (the built-in siren at 3.2 kHz has the same limit). Frequencies come from 128 kHz / an integer: 5 kHz plays as 5120 Hz.
* The Custom File row reads the folder at each LEFT / RIGHT and at the Custom switch (one pass, no list in RAM): a folder with
  hundreds of files makes those keys slower; the row counts at most 99 ("99+").
* 2.2: a .fmf (Flipper Music Format) is played by the same table: a song over 10 s or 96 notes is cut where it stops fitting (the log
  says after how many notes), a note over 5 s is refused, a .fmf over 2048 B is read in part. With 96 steps the melody block is about
  970 B of heap while Custom is On, plus a 2 KB read buffer while a file is read; the heap with a 96-step melody was not measured on a
  Flipper (HARDWARE REQUIRED). A directive of a .csv spelled wrongly (`# repeat_cout=3`) is a comment: the file is accepted and the
  repeat is not applied.
* A file changed on the card while it is the choice is read again only at the next start, the Custom switch, a move of the row or OK.
* Browsing plays the shown file under the same rules as the siren preview: while Mute is on, in Stealth or at volume Off a valid file is
  silent (only the note says it is valid); the error beep obeys only Stealth.
* The pause between two sirens (SIREN_COOLDOWN_MS) is counted for the 1.2 s built-in siren: a melody of up to 10 s still plays
  whole, and a siren asked for meanwhile waits for its end (one waits, never a queue), so two close alerts can sound back to back.

## KI-13 — Auto Scan and the persistent settings: tested in the simulator, not for hours on a Flipper (2.1)

* Auto Scan (`SettingsItemAutoScan`, Off / 30 / 60 / 90 m, Off by default) asks for the full calibration of BACK short: for its
  duration (about 16 s plus the discovery) the radar shows the calibration screen and does not watch, exactly as after BACK short.
  It starts only while no transmission is followed, no alert is on and no calibration runs; a scan held back by a long transmission
  runs in the first quiet pass. The clock is the tick counter (wrap-safe); the simulator moves it forward (`auto_scan`), the real
  30 / 60 / 90 mutes were not run on a Flipper (HARDWARE REQUIRED). A scan that discovers nothing new keeps the saved uplinks.
* The settings are mirrored into `settings.cfg` by the radio worker once per pass (a pass during a calibration waits for the
  calibration), so a change made in the last seconds of a scan is written when the scan ends; a power cut inside that window loses it.
* The mode is always kept now: the Remember Mode row is gone and a 2.0 file with `remember_mode=off` and a `saved_mode` starts in that mode.

## KI-15 — 2.2: the restart of Reset Settings, the folders of sounds/, the report rule: tested in the simulator, not on a Flipper

- **Reset Settings** ends the app and asks Momentum's loader to start the same `.fap` again (`loader_enqueue_launch`, path from
  `loader_get_application_launch_path`, flag `LoaderDeferredLaunchFlagGui`: a launch error is shown by the firmware). The simulator
  models the loader's queue and checks the request and its path; the real relaunch on a Flipper is **HARDWARE REQUIRED**. If the loader
  cannot give the launch path, the log says so and the app simply ends with `settings.cfg` deleted (start it again by hand).
- **Folders of sounds/**: one pass over the shown folder per key, nothing kept in RAM. The pass costs time on the SD bus: a folder of a
  few hundred files was not timed on a Flipper (**HARDWARE REQUIRED**); keeping 50-100 files per folder keeps each key short. Names in
  UTF-8 (diacritics) are not listed (the Flipper's fonts cannot draw them); spaces inside a name are accepted.
- **Reports**: created by the first alert only. A session that sees no alert writes nothing, so a quiet session cannot prove that the
  card works; the "SD!" mark of the CSV Log row appears only once a write was tried. Before the first alert at most `CSVLOG_BUFFER`
  (1,024 B) of lines wait: the first lines (start, calibrations) are kept, later ones are dropped (not counted as lost).
- **Auto Calibration** runs a quick calibration every N minutes; its clock was moved forward in the simulator, not run for hours on a
  Flipper (**HARDWARE REQUIRED**). During a calibration the radar does not alert (a few seconds).

## KI-18 — 2.3: Back swapped and the exit beep: tested in the simulator, not on a Flipper

- **Back**: short = full recalibration, long = leave the app (the radar). The long press needs the firmware's hold time (about 0.5 s)
  before the app ends, so leaving takes half a second longer than the short press of 2.0 - 2.2. A short Back during a calibration is
  swallowed on purpose (no second request); to stop a run, hold Back.
- **Exit beep**: 1800 Hz, 2 x 40 ms, computed exactly and checked against the speaker log of the simulator; how it sounds on the piezo is
  **HARDWARE REQUIRED**. It blocks the exit for about 120 ms (the main thread, after the radio worker is gone). It is not played in stealth,
  with mute, with the volume Off, in the safe mode of the siren, or when another app holds the speaker.
- **Assets (RAM audit)**: the note for an AI of a report and the example melody are copied from `/ext/apps_assets/law_enforcement_sniffer`
  (unpacked by the firmware from the .fap). If that folder is deleted while its `.assets.signature` stays, the firmware does not unpack it
  again: reports then start with the header (no note) and no example melody is written, as for the language packs. Deleting the whole
  `apps_assets/law_enforcement_sniffer` folder (signature included) restores them at the next start.

## KI-17 — 2.3: the triple OK and the roger beep: tested in the simulator, not on a Flipper

- **Triple OK**: the window between two short OK is 400 ms (`OK_TRIPLE_WINDOW_MS`); the simulator presses with exact times, a hand may
  need practice. The first two presses toggle the mute at once (the HUD shows it), the third puts it back: for a moment the mute flickers.
  A long OK after one or two short ones keeps the mute they toggled (the row is cut, nothing is restored).
- **Roger beep**: the sound is computed exactly (55 / 25 / 85 ms on a 5 ms frame, checked in the simulator against the speaker log), but
  how loud and how clean it is on the piezo is **HARDWARE REQUIRED**. The beep ends with the 50 ms fade-out of every sound of the app
  (no click), so the second tone is heard for about 85 ms plus that fade. It shares the pause of the TETRA siren (`SIREN_COOLDOWN_MS`):
  a siren and a roger beep within that pause are not both heard.

## KI-16 — 2.2: the sound's exit and a blocked timer service

- At the end of the app `vp_sound_deinit` waits up to `SIREN_RELEASE_MS + 1000` ms for a playing sound to end. The speaker is taken and
  released by the timer service's thread (the mutex has an owner), so the main thread cannot release it. If the timer service were
  blocked for longer than that, the sound is reaped, the log says `SOUND: last sound over N ms` and the speaker stays held until the
  Flipper restarts (other apps would have no sound). Not seen in the simulator or in use; a blocked timer service would stop the
  firmware's own timers too. Documented, not worked around.
- A `settings.cfg` that is there but is not a settings file is kept as `settings.cfg.bad` (one older copy is replaced) before the
  defaults are written; the owner's text is never lost, but only one `.bad` is kept.
