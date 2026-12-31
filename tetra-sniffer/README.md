# TETRA Sniffer 2.6.1

Your Flipper Zero tells you when a TETRA handset or a PMR446 walkie-talkie keys up near you, by the strength of its signal.

**Current version: 2.6.1** · Flipper Zero app (`.fap`) for Momentum firmware, API 87.1 · shown as **TETRA Sniffer** in
*Apps → Sub-GHz* · by Călin Cătălin Alexandru, *Ciocanul lui Călin*, [tulceni.ro](https://tulceni.ro)

It watches the TETRA uplinks (380–385 MHz) of the base stations it finds around you and the 16 PMR446 channels, and answers with
vibration, LED, a banner and, for a transmitter that is practically next to you, sound. It measures signal strength only: it does not
demodulate, decode, record or transmit anything, and it cannot know who is talking or what is said.

> **Law.** Rules on monitoring radio services differ from country to country. Check yours before you use it.

The illustrated manual, PDF: [English](../docs/manual/tetra-sniffer-manual-en.pdf),
[Romanian](../docs/manual/tetra-sniffer-manual-ro.pdf). Romanian guide to every setting:
[`ghid/Ghid_setari.md`](ghid/Ghid_setari.md). Limits, told straight: [`KNOWN_ISSUES.md`](KNOWN_ISSUES.md).
What changed: [`CHANGELOG.md`](CHANGELOG.md). How this version was audited, in Romanian: [`ghid/Audit.md`](ghid/Audit.md).

## Install

1. Copy `tetra_sniffer.fap` to `/ext/apps/Sub-GHz/` on the SD card. Up to 2.5 the app was called Law Enforcement Sniffer: if you have
   `law_enforcement_sniffer.fap` there, delete it. Your settings, uplinks, melodies and reports move to the new name at the first start.
2. Start **Apps → Sub-GHz → TETRA Sniffer**.
3. The first start shows what the keys do, on two short pages; any key goes on. Behind them the app measures the noise floor of every
   band and looks for base stations; the uplink of each station it confirms goes into the list the radar watches. That takes about
   7 seconds, and later starts about two.

The internal radio is enough. With an external CC1101 module on the GPIO header (Ebyte E07, AIO board) the app finds it by itself and
uses it instead.

## The radar

| Key | Short press | Held |
|---|---|---|
| **Up / Down** | previous / next mode: Hybrid, TETRA, PMR | **Up**: the list of the keys; **Down**: Stealth on / off |
| **Left / Right** | older / newer detection | less / more sensitive, step by step (in Manual: the threshold itself) |
| **OK** | mute on / off; three times quickly: Stealth on / off | settings |
| **Back** | full calibration | leave the app |

You need not learn that table: the app shows it by itself at the first start, and once more after an update from a version with other
keys. Hold Up to see it again.

The modes stop at both ends, they do not wrap. **Hybrid** alternates between the TETRA list and PMR446, **TETRA** and **PMR** give all
the time to one of them. The app starts in the mode you left it in. While a calibration runs, a short OK and the held Up, Down and Back
still work; the rest waits.

The screen shows where the radio listens now and how strong it is there, the threshold, three counters of the session (TDL: base stations
found by a calibration, TUL: TETRA handsets, PMR: walkie-talkies) and the last hit, which stays until the next one.

**Detections.** Left and Right walk through the last 16 transmissions of the session: channel, peak, time of day, how long it lasted, or
that it is still on the air. OK, Back or eight seconds without a key lead back to the radar, and so does an alert.

## When it alerts

A handset sends in short bursts, 12.8 ms out of every 56.7. The app looks for exactly that: a burst that stands out from the silence
around it, three times in a row, always in the same place of the frame. So a handset counts even when it is weaker than the threshold on
the screen, and the short clicks of a motor or a light switch do not. A walkie-talkie sends without a pause and counts when it is over the
threshold three times in a row.

One transmission is one alert, however many channels it lights. The alert comes first; which channel it was is asked right after it, and
the banner is corrected within about a fifth of a second. A press that follows on the same channel within 2.7 seconds belongs to the same
transmission.

| | TETRA handset | PMR446 walkie-talkie |
|---|---|---|
| always | red / blue LED, vibration, banner | green LED, vibration, banner |
| at −65 dBm or more | the siren, 1.2 s, or your own melody | the roger beep, 1000 Hz then 1500 Hz |
| then | 30 s without sound for this band | 30 s without sound for this band |

The sound also comes later, when a transmission that began far away has come close. The two bands count their 30 seconds apart, so a
walkie-talkie never costs the siren its turn. A carrier that never goes away is muted after 12 seconds. **Mute** leaves the LED only;
**Stealth** switches off LED, vibration, sound and backlight. The Flipper's own Stealth Mode (its lock menu) silences the speaker too.

Other sounds: a short beep when the settings open (2000 Hz) and a lower one when they close (1500 Hz), a double beep when you leave the
app, a sonar during a calibration that quickens as it progresses. The beeps follow Mute, Stealth and the Siren Volume; muted, the sonar keeps
its vibration.

## Settings

Hold OK on the radar. Read Reports and NFC Report come first, then 26 rows in five groups; everything you choose is kept in `settings.cfg` and comes back at the next start.

| Group | Rows |
|---|---|
| First | Read Reports: the reports on the card, in words ([below](#reports-and-gps)). NFC Report: the open report can be read with a phone |
| Radar | Mode, Threshold (Auto follows the noise floor, Manual is a fixed level), Sensitivity (+20 … +3 dB over the floor), Manual Level (−90 … −60 dBm), Antenna (which radio measures), Auto Scan (a full calibration every 30 / 60 / 90 min), Auto Calib. (a quick one every 5 … 180 min) |
| Alerts and sound | Mute Alerts, Stealth Mode, Siren Volume, Custom, Custom File |
| Actions | Quick Calibration (noise floors), Full Calibration (noise floors and base stations), Clear Uplink List, Clear Reports |
| Log and system | CSV Log, GPS, Debug Trace, Safe Mode, Language (14), Reset Settings |
| To read | Noise DL, Noise UL, Noise PMR, By Ciocanul lui Calin (version, memory, firmware, author) |

Up / Down move, Left / Right change the value, OK switches or runs, Back returns to the radar. The file can also be edited by hand, on a
phone or a PC: every key has a comment with its valid values, and a line the app does not understand is skipped, never the whole file.

**Safe Mode** switches itself on when a run ended in a crash: the part that was running stays off until you clear the row.

## Your own siren

Put `.csv` or `.fmf` files in `/ext/apps_data/tetra_sniffer/sounds/`, in folders up to three deep if you like. On the row
**Custom File**, Left / Right play the previous / next file at once, OK opens a folder or makes the file your siren, Back goes up a folder.
Two low beeps mean the file is not valid; the built-in siren then stays in use.

```csv
# repeat_count=2                      (optional, 1..10: how many times an alert plays it)
# pause_between_cycles_ms=200         (optional, 0..5000)
freq_hz,freq_end_hz,duration_ms,volume_pct
1200,1200,120,70                      a tone
1500,1900,180,85                      a glide
0,0,100,0                             a pause
```

| Limit | Value | Reason |
|---|---|---|
| file | 2048 B | it is read into the heap in one piece |
| steps | 96 | 10 B each, kept in memory while Custom is On |
| frequency | 100 … 5000 Hz | below, the piezo gives next to nothing; above, the pitch is off by more than 2 % |
| step | 10 … 5000 ms | rounded to the 10 ms frame of the sound timer |
| whole sound | 10 s | an alert must not hold the speaker longer; extra repeats are left out |
| name | 5 … 31 characters | letters, digits, `_ - .` and inner spaces |

`.fmf` files are those of the Flipper's own Music Player. A song longer than 10 s or 96 notes is cut there.

Ready to copy: [`ghid/melodii_politie/`](ghid/melodii_politie/) (14 files) and
[`ghid/Police_Sound_Pack_Complet/`](ghid/Police_Sound_Pack_Complet/) (422 files); examples of `.fmf` in
[`ghid/fmf_exemple/`](ghid/fmf_exemple/).

## Reports and GPS

A session with at least one alert leaves a CSV file in `reports/`, named after its start. Line 1 says how the file is to be
explained: in your language, in plain words. Line 2 holds the column names, the events follow: calibrations, base stations, alerts with channel,
level and margin, the end of each activity with its duration. A quiet session leaves no file. `SD!` next to the CSV Log switch means the
card refused the last write.

You can read them without a computer: **Read Reports**, the first row of the settings. OK opens the newest one over the whole screen, Left
and Right go to the newer and the older ones, with a short vibration for each, Up and Down scroll, Back closes it. At the top stand the
date and the name of the file, then how many transmissions there were and, for each one, the newest first, when it began, what it was, how
long it lasted and how strong it was:

```text
25.12.2026 14:07 (1/12)
2026-12-25_14-07-09
Detections: 2
14:32 TETRA 381.2125
12 s, strong signal
14:20 PMR CH 3
2 min 5 s, weak signal
```

The last 24 are listed, the rest are counted. Strong means −65 dBm or more, medium −85 or more. That is the strength of the signal, not a distance.

### On your phone, by NFC

While a report is open the Flipper is also an NFC tag; the bar at the top says so. Hold the phone to the Flipper and it opens a page with the
report, asks whether to save it, and stores the same `.csv` that is on the card. The file travels inside the link, behind the `#`, and a
browser keeps that part to itself: the site never receives the report. The first time the page needs a network, later it opens without one.
Without a network at all, press OK on the open report: the bar shows `TXT` and the phone gets the plain text. A phone shows it in its own
tag reader; some, iPhones among them, need an NFC app for that.

A tag holds what the free memory allows, some hundreds of rows. A longer report arrives without its oldest rows, and the page says how many.
The radio rests for the second or two in which a phone reads. **NFC Report** in the settings switches it all off.

With a GPS module (NMEA 0183, 9600 baud) on pins 13 and 14 of an external dev board, every line also carries the position. The row is
locked while no dev board answers, and it switches itself off when nothing valid is heard for 3 seconds.

## Files on the card

Everything is in `/ext/apps_data/tetra_sniffer/`:

| File | What it is |
|---|---|
| `uplink.cfg` | the uplinks of the base stations found so far |
| `settings.cfg` | your choices |
| `reports/`, `sounds/` | the session reports, your melodies |
| `lastrun.txt` | what was running, so a crash can be told apart from a clean end |
| `trace.txt`, `last_trace.txt`, `crash_trace.txt` | the run trace, only with Debug Trace On |

Coming straight from version 1.x? Its folder `/ext/apps_data/vine_politia/` is no longer taken over: copy `uplink.cfg` by hand, or let
a full calibration find the stations again.

## Build

```bash
# in a Momentum checkout at API 87.1
cp -r tetra_sniffer /path/to/Momentum-Firmware/applications_user/
cd /path/to/Momentum-Firmware
./fbt fap_tetra_sniffer
# build/f7-firmware-C/.extapps/tetra_sniffer.fap
```

`VP_BUILD_STAMP=YYYYMMDDHHMM` in the environment fixes the build stamp: two builds with the same stamp are the same file, byte for byte.

## Inside

| Folder | Layer | Rule |
|---|---|---|
| `core/` | 0 | pure C: no firmware, no heap, no files; runs in the host tests as it is |
| `platform/` | 1 | the only code that touches the radio, the card, the speaker, the power |
| `workers/` | 2 | the threads: radio (with calibration, reports, transmissions) and GPS |
| `ui/` | 3 | the two screens and their keys |
| `app/`, `tetra_sniffer.c` | 4 | start, tick, shutdown |

A file includes its own layer and the ones below, never one above; no `.c` file is longer than 400 lines. The module table is in
[`KNOWLEDGE_BASE.md`](KNOWLEDGE_BASE.md) (Q32).

**Threads.** The main thread runs the screens, the radio thread measures and writes the files, a third one reads the GPS while it is On.
Sounds have no thread: a timer of the firmware computes each frame. `state_lock` guards what the screens show, `freq_list_lock` the uplink
list; they are never held together, and no lock is held while the card works, except the small one of the crash record.

**Radio.** A 58 kHz filter, the narrowest the CC1101 has, is still wider than two TETRA channels. Tuned to the middle between two
neighbours it hears both whole, so channels that stand side by side in the list share one look, and four looks cover the 16 PMR channels.
After every tune the app checks that the synthesizer locked, tries the other oscillator core if it did not, and skips the look rather than
report the level of another frequency.

**Order of the scan.** Two looks take turns within one frame of TETRA, 5 ms each, back again before a burst could pass unheard. That
makes up to four channels in 57 ms, and a list of 34 that mostly stand side by side is done in 0.6 s. A tour takes every other look first and then the ones between them: a
strong handset, which is heard next door too, gets a second chance half a tour later.

**Which channel.** Inside the filter all channels sound alike. After the alert the radio listens on both sides of the channel it
suspects, just far enough for the signal to sit on the edge of the filter; the louder side is the way to go.

**Memory.** The program itself lives in RAM (81,399 B; the limit is 82,000 B), so whatever is optional takes memory only while it is on.
The pages of the keys and the list of detections take no memory of their own when they are shown.

## Compatibility

| | Supported |
|---|---|
| Firmware | Momentum, API 87.1 (`mntm-012`, commit `d3f89df`). Other firmwares are not tested |
| Flipper Zero | f7 |
| External CC1101 | chip select on pin 4 (PA4) or pin 7 (PC3), 5 V on pin 1 |
| GPS | NMEA 0183 at 9600 baud, `$GP` or `$GN` sentences (NEO-6M, NEO-M8N, ATGM336H) |

380–385 MHz lies below the 387 MHz from which Texas Instruments guarantees the CC1101. The author's Flipper receives there; another one
may not.

## Tests

```bash
export MOMENTUM_DIR=/path/to/Momentum-Firmware      # and its arm-none-eabi-gcc on the PATH
python3 -I tests/run_logic_tests.py                 # the pure code, under ASan and UBSan
python3 -I tests/check_architecture.py              # layers, includes, file sizes
python3 -I tests/check_source_contracts.py          # rules a test cannot see from outside
python3 -I tests/run_simulation.py asan             # the whole app on a simulated Flipper (tsan, noprobe)
python3 -I tests/run_mutation_controls.py fast      # deliberate defects the tests must catch (sim: the slow ones)
python3 -I tests/check_stack_frames.py              # the stack of every thread, on the ARM objects
python3 -I tests/verify_fap.py <file.fap> --expect-version 2.6.1
```

`python3 -I tests/run_release_checks.py` runs the whole chain, one step at a time, and keeps the logs in `dist/verification/`.

`tools/` draws what is not code: `make_icons.py` the icons, `make_melodies.py` the 14 melodies, `manual/manual.py` the two PDF manuals, with
pictures taken from the simulator.

### Verification status

Host computer only: the radio, the card, the speaker and the GPS are simulated. Nothing was measured on a radio bench
([`KNOWN_ISSUES.md`](KNOWN_ISSUES.md), KI-09). `tests/fill_doc_tokens.py` writes these numbers from the logs of the source tree named below.

| What | Result |
|---|---|
| Logic tests, ASan + UBSan | 5,237,854 checks, 0 failures |
| Source rules | 339 contracts |
| Architecture | 130 files, 358 project includes |
| CC1101 constants against the firmware | 101 checks, 0 failures |
| Firmware facts the app relies on | 1,367 checks, 0 failures |
| Whole app, ASan + UBSan | 159 scenarios, 50,814 checks, 0 failures (about 28 min) |
| Whole app, ThreadSanitizer | 159 scenarios, 51,127 checks, 0 failures |
| Whole app, the module probe compiled out | 74 checks, 0 failures |
| Deliberate defects | 359, all caught |
| Static analysis | static analysis of every `.c` file against the firmware headers: GCC `-fanalyzer` 9 warning(s) of kind `-Wanalyzer-null-dereference`, `-Wanalyzer-possible-null-argument`, `-Wanalyzer-possible-null-dereference`; clang `--analyze` no diagnostic |
| Largest stack frame | 384 B (`vp_csvlog_file.c:csvlog_open.constprop.0`) |
| Build | the build ended with exit code 0, no warning from this app, fbt's SDKCHK and APPCHK passed; a second build with the same stamp gave the same bytes |
| Release `.fap` | `dist/tetra_sniffer.fap`, 198,812 B, SHA-256 `75b43059a49000c0024059a8afbd6e1f871a13c4ea9bd44763d82b40215431b4` |
| Version of the build | `2.6.1.202612311153` |
| A warning in the build | an unused static variable added to core/vp_util.c stops the build (-Werror=unused-variable, exit code 2) |

Source tree digest `e3950abf2e416bd8b67d0ad1febd6e0bdda78db94df01e7cc6cf9c7910355550` (188 files of `tetra_sniffer/`, listed in `dist/SOURCES.sha256`).

## Author and licence

Călin Cătălin Alexandru (z3r001) · c4talin+flipper@googlemail.com · [tulceni.ro](https://tulceni.ro)

[Vine Poliția PRO Non-Commercial Copyleft License 1.0](LICENSE): free for non-commercial use, the source must be shared, no sale.
