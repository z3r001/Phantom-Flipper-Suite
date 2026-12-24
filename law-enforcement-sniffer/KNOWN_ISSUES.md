# Law Enforcement Sniffer 2.4.0: known issues and limits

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

### KI-04: the first sample of a window may be stale
In a 58 kHz filter a level is valid 1.3 to 2.1 ms after the receiver starts (TI DN505). The app waits 1 ms, which lasts one to two. A window
needs two samples above the threshold, so one stale sample never makes a hit. A longer wait would let digital walkie-talkies slip through.

### KI-05: levels may differ by a few dB from other apps
The gain control and the test registers are SmartRF's values for a narrow filter. Compare levels within this app, not with the Sub-GHz app of the firmware.

### KI-12: one press, one alert, tuned on a model
How wide a handset spills over, how its bursts fall and how long the search for its centre takes were taken from a model. A new press counts as new after
about 2.7 s of silence. If a handset of yours is announced twice, the spans to turn are `TX_HANG_MS`, `TX_POST_GUARD_MS`, `TX_GUARD_HZ`, `TX_RECENTER_DB`
and `TX_CENTER_DB` in `core/vp_config.h`.

The order in which channels are visited (new in 2.4.0) helps with strong handsets, the ones that are also heard on the channels beside their own. The gain, a
press of one second caught always instead of 44 % of the time in TETRA mode, is a calculation for a list with 31 of 34 channels side by side. A weak handset
gains only from the shorter look at each channel: 45 % instead of 38 %. That look, 52 ms instead of 60, is worked out from the TETRA frame and
the CC1101's settling time; if short presses are missed on your chip, `MONITOR_WINDOW_MS` in `core/vp_config.h` is the number to raise.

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
Two presses may be at most 0.4 s apart. The mute flickers during the first two and ends up as it was.

### KI-18: Back
Held, it takes about half a second before the app leaves. A short press starts a full calibration, about 7 s in which nothing is watched; to stop one, hold Back.

### KI-19: new in 2.4.0 and not yet heard or felt on a Flipper
The two beeps of the settings, the turned direction keys, the order of the scan, the shorter look at each uplink and the shorter full calibration were checked in
the simulator and by calculation. The keys changed their meaning in this version: Up / Down walk through the modes, Left / Right set the sensitivity.

## GPS

### KI-06: when it works and when it gives up
It needs an external board that answered at the start and a module that talks NMEA at 9600 baud with `$GP` or `$GN` sentences. Without them the row is locked
or switches itself off after 3 s. A board plugged in later is found at the next start. The app sends nothing to the module, so it cannot change its speed.

## Memory, card and settings

### KI-07: the program has a limit of 74,000 B
It lives in RAM, so every byte of it is memory the app does not have. `tests/verify_fap.py` refuses more and warns below 2,000 B of room.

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
- If the folder `apps_assets/law_enforcement_sniffer` was emptied by hand, reports lack their first line and the languages are gone. Delete the whole folder and start
  the app: the firmware unpacks it again.

## Diagnostics

### KI-11: codes instead of sentences
`trace.txt` holds codes such as `RP3`. The table is in [`KNOWLEDGE_BASE.md`](KNOWLEDGE_BASE.md), Q86.

### KI-09: what was not tested
No radio bench, no spectrum analyser, no second Flipper. The external module, the GPS, the behaviour of the synthesizer, the speaker and the timer service are
models (`tests/sim/`). Sound, vibration, battery life and the time a real card needs were not measured.
