# TETRA Sniffer 2.6.1: known issues and limits

What the app cannot do, what may surprise you, and what nobody has tried yet. Everything was run on a simulated Flipper and checked against
the sources of the firmware (Momentum, API 87.1). The author's Flipper is the only real one it has been on, and nothing was measured on
a radio bench.

## The radio

### KI-01: 380–385 MHz is below the band TI guarantees
The CC1101 is specified for 300–348, 387–464 and 779–928 MHz. The TETRA uplinks lie 2 to 7 MHz lower. The author's Flipper receives at 381 MHz; yours
may not. After every tune the app reads whether the synthesizer locked, tries its other oscillator core if it did not, and leaves the
channel out rather than report the level of another frequency. The log counts these: `Radio released, N tunes without a PLL lock`.

### KI-02: the oscillator core follows TI's rule, not a measurement of your chip
High core from 430.5 MHz on (PMR446), the reset values below (TETRA). If the registers of the inner chip cannot be reached, the firmware tunes it alone and the log
says so once: `Internal CC1101: no register access, no lock check`.

### KI-03: the Flipper hears 380 MHz through its 433 MHz path
Filter and matching are made for 433.92 MHz. At 380 MHz the level is lower than on a receiver built for it; how much lower was not measured. The app works
best with an external board and antenna.

### KI-04: the level needs a moment to settle
In a 58 kHz filter a level is valid 1.3 to 2.1 ms after the receiver starts (TI DN505). The app takes the first one at the third millisecond after it began to
tune, and never sooner than 1.6 ms after the receiver started. That is worked out from the documents and tried on a model of the chip; a chip that is slower
would show a level that belongs to the frequency before. `RSSI_SETTLE_TICKS` and `RSSI_VALID_US` in `core/vp_config.h` are the numbers to raise.

### KI-05: levels may differ by a few dB from other apps
The gain control and the test registers are SmartRF's values for a narrow filter. Compare levels within this app, not with the Sub-GHz app of the firmware.

### KI-12: one press, one alert, the right channel: tuned on a model
How wide a handset spills over, how its bursts fall and what the edge of the filter does to them were taken from TI's documents and from a model, not from a
handset. So were the figures in the changelog: a tour of 0.6 s for a list with 31 of 34 channels side by side, a press of half a second caught 96 times
out of 100, a handset 6 to 8 dB over the noise caught at all.
- What follows on the same channel within 2.7 s belongs to the same transmission. If a handset of yours is announced twice, the spans to turn are
  `TX_HANG_MS`, `TX_POST_GUARD_MS`, `TX_GUARD_HZ` and `TX_RECENTER_DB` in `core/vp_config.h`.
- The banner shows the frequency the radio was tuned to and corrects it within about 0.2 s. A handset that stops talking in that moment keeps the first name,
  which can be one channel off. So can a very weak one: at Sensitivity 17 and 2 dB over the noise one in seven, from 4 dB on one in a hundred.
- A handset is recognised by its bursts. A TETRA carrier that is always on, such as a repeater in direct mode, still has to pass the threshold.

### KI-20: a weak detection may not be what it seems
Below the threshold the app trusts the shape of a signal: 10 ms of it, three times, in the same place of a 57 ms frame. In 60 hours of simulated noise nothing else
did that. Real air holds more than noise: a radar, a switching supply that happens to run at that rhythm. If weak alerts come where nobody is, lower the
Sensitivity; Manual ignores everything under your own number.

## Sound, light and keys

### KI-10: the timer that plays the sounds is shared
Sounds are played by the timer service of the firmware. A frame may come late when another thread is busy; the tone stays right, because every frame is
computed from the clock. If another program holds the speaker, the sound is lost and the light and vibration are not.

### KI-14: what your own melody sounds like on the piezo
- Above about 2.5 kHz the firmware cuts loud steps: 5 kHz at High is quieter than its volume says.
- A song is cut at 10 s, 96 notes or 2 KB. A repeat count that would pass 10 s is lowered. A misspelled directive (`# repeat_cout=3`) is taken for a comment.
- While the alerts are muted, in Stealth or at volume Off, trying a valid melody is silent.
- The file in use is read again at the next start, when *Custom* is switched or when you move on its row, not while you edit it.

### KI-16: a sound that cannot end
At the exit the app waits up to a second for a sound to finish. If the timer service of the firmware hung for longer, the speaker would stay taken until
the Flipper restarts. This has not been seen.

### KI-17: three quick OK
Two presses may be at most 0.4 s apart. The mute flickers during the first two and ends up as it was. An OK that closes a page is none of the three.

### KI-18: Back
Held, it takes about half a second before the app leaves. A short press starts a full calibration, about 7 s in which nothing is watched; to stop one, hold Back.

### KI-19: new in 2.5 and not yet seen on a Flipper
The list of the keys, the detections on Left / Right, the two channels in one look, the judge of a frame, the search for the channel and the siren that comes
later were checked in the simulator and by calculation. So were the beeps of the settings from 2.4.0. The keys have changed again: Left / Right show the
detections, held they set the sensitivity.

### KI-21: more tunes a second
The radio tunes about 140 times a second instead of 18. A tune keeps the processor busy for most of a millisecond, so the battery will last a little less. How much
was not measured.

## GPS

### KI-06: when it works and when it gives up
It needs an external board that answered at the start and a module that talks NMEA at 9600 baud with `$GP` or `$GN` sentences. Without them the row is locked
or switches itself off after 3 s. A board plugged in later is found at the next start. The app sends nothing to the module, so it cannot change its speed.

## Memory, card and settings

### KI-07: the program has a limit of 82,000 B
It lives in RAM, so every byte of it is memory the app does not have, and `tests/verify_fap.py` refuses more. Up to 2.5 the limit was 74,000 B; reading
the reports on the screen took 3 KB and the NFC tag 4.5 KB more, so it was raised twice. On the author's Flipper version 1.2, a program of 77.5 KB,
found 51 KB free at its start. 2.6 takes at most 27 KB while it runs (in the simulator, with everything switched on), and 4 KB more while a report opens.
If the Flipper has less to give at that moment, the report stays closed and the radar goes on.

### KI-24: the report on the phone
New in 2.6.1 and tried on a model of a phone, not yet on a real one. The tag takes what memory is left: 11 KB for the firmware's part and the report beside
it, about 10 KB on a Flipper with 30 KB free, which is some 400 rows. A longer report arrives without its oldest rows, and the page says how many are
missing; the whole file is on the card. With less than 20 KB free there is no tag and the bar shows the usual title: switch the GPS and the debug trace off.
Android opens the page by itself. The radio pauses while a phone reads, for a second or two. The first visit of the page needs a network, later ones do not;
without one, OK on the open report puts its plain text on the tag, up to the same size.

### KI-08: languages
Romanian and English are built in, twelve more are files the firmware unpacks to the card; a missing or damaged one shows English. The fonts have no letters
beyond ASCII, so diacritics are dropped on the screen (not in the reports).

### KI-13: calibrations that start by themselves
While one runs, the radar watches nothing: about 7 s for the full one, 2 s for the quick one. They wait for a quiet moment. The clock was moved
forward in the simulator; nobody has waited 30, 60 or 90 minutes on a Flipper. A choice made during a calibration is written when it ends.

### KI-15: folders, reports, reset
- Every press on *Custom File* reads the folder once. With several hundred files in one folder it may feel slow; 50 to 100 per folder are quick. Names with diacritics
  are not shown.
- A quiet session writes no report, so a missing report does not mean a broken card. `SD!` appears after a write the card refused.
- *Reset Settings* ends the app and asks the firmware to start it again. If it does not come back, start it by hand: the settings are reset all the same.
- If the folder `apps_assets/tetra_sniffer` was emptied by hand, reports lack their first line and the languages are gone. Delete the whole folder and start
  the app: the firmware unpacks it again.

## Diagnostics

### KI-22: reading a report on the Flipper
The screen lists the last 24 transmissions, the file keeps them all. A transmission that is still on the air, or
that ended less than a write ago, is not in the file yet. The radio goes on listening while a report opens; the screen waits for the card, and for
a report of thousands of lines that can be felt.

### KI-23: the new name
Up to 2.5 the app was called Law Enforcement Sniffer. The first start of 2.6 moves `apps_data/law_enforcement_sniffer` to `apps_data/tetra_sniffer`; on the
author's Flipper the settings came over by themselves. If the card refuses, the old folder stays as it was and the app starts with the factory values: move the folder by hand. The
old `.fap` does not go away by itself, and starting it again makes a new, empty folder with the old name.

### KI-11: codes instead of sentences
`trace.txt` holds codes such as `RP3`. The table is in [`KNOWLEDGE_BASE.md`](KNOWLEDGE_BASE.md), Q86.

### KI-09: what was not tested
No radio bench, no spectrum analyser, no second Flipper. The external module, the GPS, the behaviour of the synthesizer, the speaker and the timer service are
models (`tests/sim/`). Sound, vibration, battery life and the time a real card needs were not measured.
