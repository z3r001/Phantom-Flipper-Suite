# Changelog of TETRA Sniffer

Written by `tests/gen_changelog_md.py` from `CHANGELOG.yaml`: change it there.

## 2.6.1 (2026-12-31)

### New

- Read Reports brings the newest report straight onto the whole screen, with OK, Left or Right. At the top stands the date, under it the name of the file, then what was heard. The Flipper gives a short vibration for every report it shows, none where there is no further one, and none in Stealth. (VP-305)
- The open report can be read with a phone. Hold the phone to the Flipper: by NFC it gets the report file itself, opens it as a page, asks whether to save it and stores the .csv. The report travels in the part of the link that a browser never sends out, so no site receives it. The bar at the top says when, and shows a tick once a phone has read it. (VP-306)
- OK on the open report changes the tag to plain text and back, for a place without a network. (VP-307)
- A new row under Read Reports, NFC Report, switches the tag off. It is on from the factory. (VP-308)

### Fixed

- Read Reports: Left goes to the newer report and Right to the older one, the way they are numbered on the screen, 1/12 being the newest. It was the other way round. The radar keeps its keys. (VP-303)
- What the app kept and never used is gone: the time and the date of the GPS, which the reports take from the clock of the Flipper, and a few flags nobody read. Nothing on the screen changes. (VP-304)

### Next

- Listen to the beeps, the walkie-talkie tone and a melody of your own on a real Flipper, and compare the channel and the time of the alert with a real handset (KNOWN_ISSUES KI-12).

Source tree digest e3950abf2e416bd8b67d0ad1febd6e0bdda78db94df01e7cc6cf9c7910355550. Release tetra_sniffer.fap, 198,812 B, build 202612311153, SHA-256 75b43059a49000c0024059a8afbd6e1f871a13c4ea9bd44763d82b40215431b4. Checked on a computer: 159 scenarios of the whole app in a simulator, 359 deliberate defects, all caught. The start and the move to the new name were seen on a real Flipper with 2.6.0.

## 2.6.0 (2026-12-30)

### New

- Read Reports, the first row of the settings, right under the disclaimer. OK opens the newest report of the card in plain words: how many transmissions, when each one began, what it was, how long it lasted, how strong it was. Left and Right go to the older and the newer reports, Up and Down scroll, Back closes it. In all fourteen languages, for old reports too, no computer needed. (VP-301)
- The app has a new name, TETRA Sniffer. At its first start it brings over everything it kept under the old one: settings, uplinks, melodies, reports. (VP-302)

### Changed, and you will notice

- The file is called tetra_sniffer.fap now and does not replace the old one. Delete law_enforcement_sniffer.fap from apps/Sub-GHz, or the menu shows both.

### Next

- Read a report on a real Flipper, and listen there to the beeps, the walkie-talkie tone and a melody of your own (KNOWN_ISSUES KI-12).

Source tree digest 433a899ce523035c3f0161b8c8fbc0db943a50dc13564975e0c4173344deab36. Release tetra_sniffer.fap, 188,004 B, build 202612301751, SHA-256 9b4c422d22d099ee1a719014078c27eeb063a14a868554fce5252edfb1310ac3. Checked on a computer only: 157 scenarios of the whole app in a simulator, 342 deliberate defects, all caught.

## 2.5.1 (2026-12-30)

### Fixed

- With a motor or a light clicking nearby, a handset that keyed up a second time could stay unannounced: its press passed for the one before it. Every press is told again. (VP-300)
- The first line of a report has a plain name now, INSTRUCTIONS, and says whose app wrote it. What it asks for is the same: explain the file in the language of its reader, in plain words. A script that reads the reports skips it as before, because the line begins with #. (VP-299)

### Next

- Listen to the beeps, the walkie-talkie tone and a melody of your own on a real Flipper, and compare the channel and the time of the alert with a real handset (KNOWN_ISSUES KI-12).

Source tree digest c347674888f42c0d35e58fa8f302cae6a9d91f77aea8ea2a6881afc92d879a9b. Release law_enforcement_sniffer.fap, 181,072 B, build 202612250914, SHA-256 24f080c0e9aa80e21137cec4eeed56d791fd17af4e8a91c9a401a8dd9594e55c. Checked on a computer only: 154 scenarios of the whole app in a simulator, 328 deliberate defects, all caught.

## 2.5.0 (2026-12-25)

### New

- The first start shows what the keys do: a page for the short presses, one for the long ones, in all fourteen languages. Any key goes on. It comes up by itself once, also after this update, because the keys have changed; hold Up to see it again. Asked for by a user on GitHub. (VP-285)
- Left and Right walk through the last 16 transmissions of the session: channel, peak, time of day and how long each lasted. An alert, OK, Back or eight seconds without a key lead back to the radar. (VP-286)
- The tour of the channels is three times as fast. Two channels that stand side by side in the list are heard at once, and two such pairs take turns within one frame of TETRA. For a list with 31 of 34 channels side by side that makes 0.6 s instead of 1.9, and a press of half a second by a strong handset is caught 96 times out of 100 instead of 61 (calculated). (VP-287)
- Weak handsets are heard. The app no longer asks only how loud a channel is, it recognises the short burst of a handset by its shape, even far under the threshold. A handset 6 to 8 dB over the noise that talks for one second is always caught at the default sensitivity; until now it never was (calculated). (VP-288)
- The alert comes sooner: about 0.2 s after the handset keys up instead of 0.27, in the simulator with one channel to watch, and 0.3 s instead of 0.54 with the list of 34 (calculated). (VP-289)
- The channel is named more surely. Right after the alert the radio listens on both sides of the channel it suspects and follows the louder one. The line in the report is written a second after the alert, with the channel and the level known by then. (VP-290)
- The siren and the beep of a walkie-talkie also come when a transmission that began far away comes close. Until now only its first moment counted. (VP-291)
- The 16 PMR446 channels are heard four at a time, so a tour takes 36 ms instead of 144. (VP-292)

### Fixed

- Sensitivity 15, 16 and 17 changed nothing in Auto. They do now: 17 also hears handsets 2 to 4 dB over the noise, with the channel wrong by one now and then. (VP-293)
- The clicks of a motor or a light switch could pass for a handset, or have a channel muted as a carrier that never goes away. A single look no longer decides, and loudness alone does not count. With 25 clicks a second the old version gave a false alarm every minute, the new one none in six hours (calculated). (VP-294)
- A pause of two seconds between two presses gave one alert but two "Activity ended" lines in the report. One transmission now has one of each, and the breath belongs to it. (VP-295)
- A base station close by was registered on the two channels beside its own too, which made every tour longer. For a list from an earlier version, Clear Uplink List and a full calibration tidy it up. (VP-296)
- A key pressed right after Back, while the card was still being written, acted on the radar although a calibration was about to begin. It could change the mode behind the calibration screen. (VP-297)
- An external CC1101 module could be taken for absent when the Flipper was busy with something else at the moment the module woke up. The app then measured with the inner radio for the whole session. The module is now asked once more before the app gives up. (VP-298)

### Changed, and you will notice

- Left and Right no longer set the sensitivity with a short press, they show the detections. Hold them for the sensitivity: it changes step by step while the key is down.
- Holding Right no longer calibrates. A short Back does, as before.
- What version 1.x left on the card is no longer taken over, and two words that only version 2.0 wrote into settings.cfg are skipped. Everything from 2.1 on is read as it is.

### Next

- Listen to the beeps, the walkie-talkie tone and a melody of your own on a real Flipper, and compare the channel and the time of the alert with a real handset (KNOWN_ISSUES KI-12).

Source tree digest 60b647c854cf3eea7a5f1d7caccd8af4b72aaf9504251bf1092b662f323a1fe7. Release law_enforcement_sniffer.fap, 181,028 B, build 202612250606, SHA-256 b830199d4a9d2b55a05296efbcdb636125f32ec9fb698678cdc911eb1c726fb6. Checked on a computer only: 154 scenarios of the whole app in a simulator, 327 deliberate defects, all caught.

## 2.4.0 (2026-12-24)

### New

- The settings open with a short beep and close with a lower one. Both follow Siren Volume, stay silent with Mute Alerts, Stealth or volume Off, and never play over an alert. (VP-270)
- A short press of a handset is caught more often. The app no longer visits neighbouring channels one after the other but far apart, so a strong handset, which is also heard on the channels beside its own, gets several chances in one tour. It also looks at each uplink for 52 ms instead of 60, the shortest look that cannot miss a handset, so a tour is an eighth shorter. For a list with 31 of 34 channels side by side, a press of one second of a strong handset is caught always instead of 44 % of the time in TETRA mode and 40 % in Hybrid; a weak one in 45 % instead of 38 % (calculated). (VP-271)
- A full calibration takes 7 seconds instead of 16, and so does the first start. Every channel is still measured, with a shorter look at each uplink. The radar sees nothing while it runs, so this matters most with Auto Scan. (VP-284)
- The alert comes sooner: 266 ms after the handset keys up instead of 463, in the simulator with one channel to watch. The line in the report is written after the alert, so a slow card no longer holds it up. (VP-272)
- A melody you are trying in the settings is cut when a siren is due. Until now the siren waited for its end, up to ten seconds. (VP-273)
- Stealth Mode of the Flipper itself also silences the speaker of the app. (VP-274)
- The start is shorter. The quick calibration measures 56 channels instead of 86, and the radio no longer waits until the melodies have been read. (VP-275)
- Less work for nothing: no look-ups of folders that exist, one pass over a folder for each key instead of two, no refresh of the screen that is not shown, and a GPS that wakes the app 30 times a second instead of 960. (VP-276)
- The two PDF manuals were redone from the code, with the new keys and real screens. There is also a guide to the buttons and the settings in Romanian (ghid/Ghid_setari.md), and README, the known issues and the knowledge base were written anew. (VP-277)

### Fixed

- A walkie-talkie next to you no longer silences the police siren for half a minute, nor the TETRA alert that comes right after its own. Every band now has its own pauses. (VP-278)
- The app no longer crashes when it is closed from a phone, a computer or the command line while a melody is shown in the settings and not yet kept. (VP-279)
- With a radio that cannot tune to any channel of its list, holding Back or OK did nothing and the app could not be left. The keys answer again. (VP-280)
- Changing the mode in the middle of a transmission wrote its end into the report although it went on. And a handset that was on the air when you came back to its band raised no alert. (VP-281)
- Clear Reports during a transmission left an "Activity ended" without its alert in the next report. (VP-282)
- Clear Uplink List on a card that refuses to delete the file changes nothing any more. Until now it kept the list but ended the transmission being followed. (VP-283)

### Changed, and you will notice

- The direction keys of the radar changed places. Up / Down walk through the modes, Left / Right set the sensitivity. The held keys moved with them: Down for Stealth (it was Right), Right for a full calibration (it was Up).
- The app is always called law_enforcement_sniffer.fap. Its version is on the About page and in dist/BUILD_INFO.txt.
- In the repository, docs_2_1/ is now ghid/.

### Next

- Listen to the beeps, the walkie-talkie tone and a melody of your own on a real Flipper, and measure a real handset against the spans in KNOWN_ISSUES KI-12.

Source tree digest 0ac889e7fdaac89d97a4155d32db6a464389638ced58d5b29390a54daa055d99. Release law_enforcement_sniffer.fap, 173,700 B, build 202612241953, SHA-256 83dfb8b70c5600a995f79d631d9d03d4f63dcffbd55e667affc356379b4aba7f. Checked on a computer only: 143 scenarios of the whole app in a simulator, 291 deliberate defects, all caught.

## 2.3.0 (2026-12-09)

### New

- One press of the talk button is one alert, on the right channel. Before, a handset next to you gave twenty in three seconds, on its neighbours too. (VP-230)
- After every tune the app checks that the radio locked on the frequency. A channel without a lock is left out instead of showing the level of another one. (VP-217)
- The oscillator core of the CC1101 is chosen by TI's rule for each band. (VP-216)
- Registers for a narrow receive filter (SmartRF's values), the same for the inner radio and an external module. (VP-218)
- Your own siren: a table of tones in a .csv file on the card, tried and chosen in the settings. Whole folders can be browsed. (VP-238)
- Songs of the Flipper's Music Player (.fmf) work as sirens too. What is longer than 10 seconds is cut there. (VP-253)
- Fourteen melodies ready to copy: sirens of several countries, Morse, jingles. (VP-241)
- The Police Sound Pack, 422 melodies in folders. (VP-251)
- A strong walkie-talkie is announced with a double beep, and three quick OK switch Stealth. (VP-259)
- GPS: the position goes onto every line of the report. The row is locked without an external board, and the GPS switches itself off when no module answers within three seconds. (VP-219)
- A report for every session with at least one alert, with a first line that says how to explain it. A quiet session leaves no file. (VP-246)
- Clear Reports deletes them from the settings. (VP-247)
- Auto Scan repeats the full calibration every 30, 60 or 90 minutes, Auto Calibration the quick one every 5 to 180 minutes. (VP-237)
- Every choice survives a restart. settings.cfg lists the valid values above each key and forgives an edit on a phone: capitals, notes, a byte order mark. (VP-243)
- Reset Settings starts the app again with the defaults. (VP-249)
- 26 settings in five groups, with a note about the board and the antenna at the top, and twelve more languages. (VP-248)
- Sounds are played by a timer of the firmware instead of a thread, which frees 2 KB. (VP-223)
- Short codes in trace.txt instead of sentences: 2 KB of program less. (VP-224)

### Fixed

- The app holds 1.4 KB less memory while it runs, and the program itself is 1.6 KB smaller. (VP-269)

### Changed, and you will notice

- Back: a short press starts a full calibration, held it leaves the app, with two beeps. It was the other way round.
- The first line of a report is a comment, the names of the columns are on the second one and always in English.
- Gone at the author's request: the accelerometer and Shake to Mute, the splash screen, the Custom band, WAV sounds, the separate data band, the Markdown report, the English About page.

## 1.1.0 (2026-11-17)

### New

- The screens in Romanian and English, switched in the settings. (VP-208)
- An external module gets the 5 V of the header while the app uses it, and only when nobody else had switched them on. (VP-198)
- The antenna switch of an external module is held in its receive position. (VP-199)
- A module that is lost for good is replaced by the inner radio for the rest of the run. (VP-200)
- Safe mode after a crash can be cleared from the settings. (VP-201)
- The date and minute of the build follow the version number. (VP-213)

### Fixed

- The texts about 380-385 MHz say what is known: received at 381 MHz on the author's Flipper, not guaranteed on another. (VP-206)

### Changed, and you will notice

- The report follows the language of the screens.
- The list of settings has 23 rows.

## 1.0.0 (2026-11-12)

### New

- Three modes in the order Hybrid, TETRA, PMR. The keys stop at both ends. (VP-190)
- A start without a saved list looks for the stations by itself. (VP-196)

### Fixed

- The probe of the motion sensor could start while the radio was still being probed. (VP-197)

### Changed, and you will notice

- The separate scan mode is gone: the full calibration finds the stations.
- The app starts in Hybrid.

## 0.9.3 (2026-11-12)

### New

- A switch for the debug trace in the settings. (VP-186)

### Fixed

- Alerts that never stopped on channels with something steady on them. Every channel now learns its own resting level. (VP-185)

### Changed, and you will notice

- In Auto, a steady signal weaker than -75 dBm is no longer reported.

## 0.9.2 (2026-11-12)

### New

- The run trace: every step of the start is written to the card before it is taken, so the last line of a crashed run names the culprit. (VP-173)
- The facts about the firmware that the app relies on are read from its sources by a check. (VP-184)

### Fixed

- The crash at the start of 0.9.0 and 0.9.1. The firmware moves the rows of a settings list when it grows, and the app kept pointers to the old ones. (VP-180)
- After a failed access the external module was taken for idle although it was not. (VP-182)

### Changed, and you will notice

- Up to three trace files appear next to the settings on the card.

## 0.9.1 (2026-11-11)

### New

- A crash record on the card. What was running when the app died stays switched off at the next start. (VP-161)
- The report as a Markdown document. (VP-158)
- Build switches that leave out the risky probes. (VP-163)

### Fixed

- The motion sensor stayed awake when it stopped answering. (VP-170)

### Changed, and you will notice

- The report is a .md file, no longer a .csv.

## 0.9.0 (2026-11-08)

### New

- An external CC1101 on the header is found and used by itself. (VP-144)
- A module that disappears never produces a level. (VP-145)
- The calibration covers all three bands, with a progress bar and a sonar you can follow with the Flipper in your pocket. (VP-136)
- A new siren, three rising whoops, with a volume of its own. (VP-142)
- The About page. (VP-139)
- A report of the session on the card. (VP-143)

### Fixed

- The About page needed more stack than its thread has. Found before the release by a check that measures it. (VP-152)

### Changed, and you will notice

- OK held opens the settings (it was Down).
- Left held no longer deletes the uplink list; there is a row for it in the settings.

## 0.8.2 (2026-10-18)

### New

- PMR446 is watched more than twice as fast: 6 ms per channel instead of 16. (VP-129)

## 0.8.1 (2026-10-17)

### New

- The icon of the app, from the author's own artwork. (VP-122)

### Fixed

- The version and the progress bar of the start screen were drawn black on black. (VP-126)

## 0.8.0 (2026-10-16)

### New

- The siren: a TETRA transmitter at -65 dBm or stronger sounds, then 30 seconds of silence. (VP-111)

## 0.7.0 (2026-10-15)

### New

- One file of 2,305 lines became 34 in five layers. Nothing changed on the screen. (VP-100)
- Deliberate defects that every check has to catch. (VP-107)

### Changed, and you will notice

- The project is a folder now: copy it whole into applications_user/.

## 0.6.1 (2026-10-14)

### New

- A list of uplinks lost to a power cut in the middle of a save is recovered at the next start. (VP-090)

### Fixed

- The documents promised that a save is atomic. On this firmware it is not, and now they say so. (VP-095)

## 0.6.0 (2026-10-12)

### New

- PMR446: the sixteen channels of the walkie-talkies, and a Hybrid mode that watches them together with TETRA. (VP-064)
- Thresholds that follow the background noise of the place, measured at every start. (VP-067)
- An alert needs three windows in a row, and a channel lets go only 3 dB below its threshold. (VP-069)
- A settings screen, and Stealth. (VP-072)
- The uplink list is a text file you can read and edit. (VP-076)
- The whole app runs on a computer, on a simulated Flipper, in every check. (VP-084)

### Fixed

- Two paths could tune the radio to a frequency the firmware refuses with a crash. (VP-080)
- At the exit one thread could answer another that had already been freed. (VP-081)

### Changed, and you will notice

- New keys, a new meaning of the sensitivity, a new format of the uplink list.

## 0.5.1 (2026-10-11)

### Fixed

- The icon of the app has the format Momentum expects. (VP-061)

## 0.5.0 (2026-10-10)

### New

- Files are written by a thread of their own. (VP-052)

### Fixed

- The uplink list is written to a temporary file first, so a failed write leaves the old one alone. (VP-056)

## 0.4.0 (2026-10-04)

### New

- A banner with the frequency for every alert, at most one alert per 1.5 seconds. (VP-042)
- A receive filter of 58 kHz instead of 271. (VP-043)
- The threshold is on the screen next to the level. (VP-044)

### Fixed

- The screen was never drawn. (VP-031)
- No key ever reached the app, and Back could not leave it. (VP-032)
- Nothing could ever be detected: all channels shared one average. (VP-035)
- Half of the short TETRA bursts were missed. A window now lasts longer than a TETRA frame. (VP-036)
- Frequencies were shown without their last digit. (VP-040)

### Changed, and you will notice

- The file of the uplink list has a new format.

## 0.3.2 (2026-09-25)

### Fixed

- One read of the uplink list was not protected against the other thread. (VP-030)

## 0.3.1 (2026-09-19)

### Fixed

- The level was read before the receiver had settled. (VP-029)

## 0.3.0 (2026-09-17)

### New

- Registers of its own for the radio. (VP-027)

### Fixed

- The TETRA grid was half a channel off: it runs from 390.0125 to 394.9875 MHz. (VP-028)

## 0.2.1 (2026-09-12)

### Fixed

- Holding OK also switched the mute. (VP-026)

## 0.2.0 (2026-09-10)

### New

- The file of the uplink list carries a version. (VP-014)

### Fixed

- Every alert froze the screen for a moment. (VP-015)
- A frequency outside the bands of the radio could crash the Flipper. (VP-019)

## 0.1.0 (2026-08-30)

### New

- First version: looks for TETRA base stations at 390-395 MHz and watches their uplinks 10 MHz below. (VP-001)
- The uplinks it found are kept on the card. (VP-002)
