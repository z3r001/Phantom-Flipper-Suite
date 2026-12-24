# Phantom Flipper Suite: Sub-GHz Apps for Flipper Zero (Momentum Firmware)

[![Release](https://img.shields.io/github/v/release/z3r001/Phantom-Flipper-Suite)](https://github.com/z3r001/Phantom-Flipper-Suite/releases/latest)
[![License](https://img.shields.io/badge/license-Vine%20Poli%C8%9Bia%20PRO%201.0-blue)](LICENSE)
[![Momentum API](https://img.shields.io/badge/Momentum-API%2087.1-orange)](https://github.com/Next-Flip/Momentum-Firmware)

[![T.E.T.R.A. (Law Enforcement Sniffer) for Flipper Zero](docs/media/LES_social_banner_1920x1080.png)](https://z3r001.github.io/Phantom-Flipper-Suite/law-enforcement-sniffer/)

<a href="https://z3r001.github.io/Phantom-Flipper-Suite/law-enforcement-sniffer/"><img src="docs/media/screen_02_radar_tetra_framed.png" alt="T.E.T.R.A. (Law Enforcement Sniffer) radar screen showing TETRA signal strength" width="32%"></a> <a href="https://z3r001.github.io/Phantom-Flipper-Suite/law-enforcement-sniffer/"><img src="docs/media/screen_01_calibration_full_framed.png" alt="T.E.T.R.A. (Law Enforcement Sniffer) calibration screen measuring the noise floor" width="32%"></a> <a href="https://z3r001.github.io/Phantom-Flipper-Suite/law-enforcement-sniffer/"><img src="docs/media/screen_04_settings_disclaimer_mode_framed.png" alt="T.E.T.R.A. (Law Enforcement Sniffer) settings screen showing the disclaimer and mode" width="32%"></a>

Poster: [T.E.T.R.A. (Law Enforcement Sniffer) web poster (EN)](docs/media/LES_poster_web_vertical.png) · [Poster web T.E.T.R.A. (Law Enforcement Sniffer) (RO)](docs/media/VPP_poster_web_vertical.png)

**Phantom Flipper Suite** is a set of receive-only Sub-GHz tools for the **Flipper Zero** on **Momentum firmware**. Its main app,
**T.E.T.R.A. (Law Enforcement Sniffer)**, watches TETRA and PMR446 radio activity by signal strength and warns with vibration, LED
and a siren. It never decodes, records audio or transmits.

## Presentation video

[![Presentation video, 10 s: click to play](docs/media/prezentare-black-flipper-play.jpg)](https://z3r001.github.io/Phantom-Flipper-Suite/law-enforcement-sniffer/#video)

Click the picture to play it on the [project website](https://z3r001.github.io/Phantom-Flipper-Suite/law-enforcement-sniffer/#video),
or open the file: [`docs/media/prezentare-black-flipper.mp4`](docs/media/prezentare-black-flipper.mp4) (10 s, 1280×720, 2.6 MB).

| App | What it does | Firmware | Folder |
|---|---|---|---|
| **T.E.T.R.A. (Law Enforcement Sniffer)** | TETRA 380–395 MHz and PMR446 activity detector, RSSI only, alerts, session log, custom siren melodies | Momentum, API 87.1 | [`law-enforcement-sniffer/`](law-enforcement-sniffer/) |

Website: [Phantom Flipper Suite category](https://z3r001.github.io/Phantom-Flipper-Suite/phantom-flipper-suite/) — one category on the [personal landing page](https://z3r001.github.io/Phantom-Flipper-Suite/) of Călin Cătălin Alexandru.

## What is T.E.T.R.A. (Law Enforcement Sniffer) for Flipper Zero?

T.E.T.R.A. (Law Enforcement Sniffer) is a Flipper Zero app (`.fap`) that measures radio **presence**, not content. It sweeps the TETRA downlink band
(390–395 MHz), learns the paired uplinks (380–385 MHz), checks the 16 PMR446 channels, and alerts when a nearby transmitter keys up.
It runs on the internal CC1101 or on an external CC1101 module.

- **Bands:** TETRA uplink 380–385 MHz, TETRA downlink 390–395 MHz, PMR446 (446.00625–446.19375 MHz, 16 channels).
- **Detection:** one press of a handset's PTT gives one alert, centred on the strongest channel; a continuous carrier is muted after 12 s.
- **Alerts:** vibration, LED, an on-screen banner and, for a very strong signal, sound: a siren for TETRA (built-in or a melody of your own), a double beep
  for a walkie-talkie.
- **Extras:** a CSV report on the SD card for every session with an alert (its first line asks an assistant to explain it in your language),
  optional GPS position, 14 interface languages, automatic full scan (30 / 60 / 90 min) and quick recalibration (5 to 180 min).
- **Footprint:** a program image of {{REL_IMAGE}} B (limit 74,000 B), two threads, a third one only while the GPS is on.

## Is it a police scanner?

No. A scanner demodulates and plays audio; T.E.T.R.A. (Law Enforcement Sniffer) only reads the received signal strength (RSSI) of each channel and tells you
that something nearby is transmitting. TETRA traffic is encrypted and digital; this app does not try to decode it. It is closer to a
**police radio detector** than to a scanner.

## Which Flipper Zero firmware does it need?

**Momentum firmware**, API 87.1 (built and checked against Momentum commit `d3f89dfe`). The `.fap` imports 175 firmware functions,
all checked against Momentum's `api_symbols.csv`. Other firmwares (official, Unleashed, RogueMaster) are not tested.

## How do I install it?

1. Download [`law_enforcement_sniffer.fap`](https://github.com/z3r001/Phantom-Flipper-Suite/releases/download/v2.4.0/law_enforcement_sniffer.fap) from the [v2.4.0 release](https://github.com/z3r001/Phantom-Flipper-Suite/releases/tag/v2.4.0) (SHA-256 in the release notes).
2. Copy it to `/ext/apps/Sub-GHz/` on the Flipper's SD card (qFlipper or the card in a PC). It replaces the version you have; your settings stay.
3. Start **Apps → Sub-GHz → Law Enforcement Sniffer**. The first start measures the noise floor of every band and looks for nearby base stations (about 16 s plus the discovery).

Build from source: [`law-enforcement-sniffer/README.md`](law-enforcement-sniffer/README.md#build).

## Which button does what?

| Button | Short press | Held |
|---|---|---|
| **Up / Down** | previous / next mode: Hybrid, TETRA, PMR | **Down**: Stealth on / off |
| **Left / Right** | less / more sensitive | **Right**: full calibration |
| **OK** | mute on / off; three times quickly: Stealth | settings |
| **Back** | full calibration | leave the app |

## Can I use my own siren sound?

Yes. Put `.csv` melodies (frequency, end frequency, duration, volume per step) in `/ext/apps_data/law_enforcement_sniffer/sounds/`,
also in folders up to three deep. In **Settings → Custom File**, Left / Right play each file at once (two low beeps mean it is not
valid), OK opens a folder or picks a file, Back goes up a folder. Songs of the Flipper's Music Player (`.fmf`) work too.
Fourteen ready melodies (siren patterns of several countries, Morse "POLITIE", original jingles) are in
[`law-enforcement-sniffer/ghid/melodii_politie/`](law-enforcement-sniffer/ghid/melodii_politie/), 422 more in
[`Police_Sound_Pack_Complet/`](law-enforcement-sniffer/ghid/Police_Sound_Pack_Complet/).

## What is new in T.E.T.R.A. (Law Enforcement Sniffer) 2.4?

- The settings open and close with a short beep.
- The direction keys of the radar changed places: Up / Down walk through the modes, Left / Right set the sensitivity.
- Alerts come sooner, and a short press is caught more often: neighbouring channels are no longer visited one after the other.
- A walkie-talkie no longer silences the police siren for half a minute.
- Fixed: a crash when the app was closed from a phone or a computer while a melody was shown in the settings.

Everything else is in the [changelog](law-enforcement-sniffer/CHANGELOG.md).

## How was it tested?

On a computer, not on a radio bench: {{LOGIC_CHECKS}} checks of the logic, {{SCENARIOS}} scenarios of the whole app on a simulated Flipper (also with a
detector of conflicts between threads), and {{MUT_ROWS}} deliberate defects that the tests had to catch. What still needs a real Flipper is in
[`KNOWN_ISSUES.md`](law-enforcement-sniffer/KNOWN_ISSUES.md). The uplink band 380–385 MHz lies below the range Texas Instruments
specifies for the CC1101.

## Is it legal?

T.E.T.R.A. (Law Enforcement Sniffer) only receives. It never demodulates, decodes, records or transmits: it shows that a channel is busy, not what is said.
That is not a licence to use it for anything. Intercepting the content of communications is a criminal offence in Romania and in
most countries, and rules on monitoring radio services differ. Do not use the app to obstruct, evade or follow police or emergency
services; check your local law and use it at your own risk.

## Pe scurt, în română

**T.E.T.R.A. (Law Enforcement Sniffer / Vine Poliția)** este o aplicație pentru **Flipper Zero** cu firmware **Momentum** care detectează activitatea
radio **TETRA** (380–395 MHz) și **PMR446** după puterea semnalului (RSSI) și te avertizează prin vibrație, LED și sirenă. Nu
decodează și nu emite. Interfață în 14 limbi, inclusiv română; sirena poate cânta melodii proprii din fișiere `.csv`.
Interceptarea conținutului comunicațiilor este infracțiune; aplicația arată doar că un canal e ocupat. Nu o folosi ca să
împiedici, eviți sau urmărești echipajele de poliție sau de urgență. Butoanele, sunetele și toate setările, pe rând:
[`Ghid_setari.md`](law-enforcement-sniffer/ghid/Ghid_setari.md).

## Project documents

| Document | Contents |
|---|---|
| [README](law-enforcement-sniffer/README.md) | install, keys, alerts, settings, your own siren, build, how it works inside, tests |
| [Ghid](law-enforcement-sniffer/ghid/Ghid_setari.md) · [Audit](law-enforcement-sniffer/ghid/Audit.md) | the guide and the audit of this version, in Romanian |
| Manual [EN](docs/manual/law-enforcement-sniffer-manual-en.pdf) · [RO](docs/manual/law-enforcement-sniffer-manual-ro.pdf) | the illustrated manual, PDF |
| [CHANGELOG](law-enforcement-sniffer/CHANGELOG.md) | what changed, version by version |
| [KNOWLEDGE_BASE](law-enforcement-sniffer/KNOWLEDGE_BASE.md) | what went wrong along the way, why, and how to check it |
| [KNOWN_ISSUES](law-enforcement-sniffer/KNOWN_ISSUES.md) | the limits, and what nobody has tried yet |

Author: **Călin Cătălin Alexandru** (Ciocanul lui Călin, [tulceni.ro](https://tulceni.ro)), Tulcea, Romania. Contact: c4talin+flipper [at] googlemail [dot] com.
License: [Vine Poliția PRO Non-Commercial Copyleft License 1.0](LICENSE): free of charge for non-commercial use, source must be
shared, no sale. It is **not** an OSI open-source licence and **not** a GPL. To cite this project, see [`CITATION.cff`](CITATION.cff).
