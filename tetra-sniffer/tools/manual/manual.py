#!/usr/bin/env python3
"""Writes the two user manuals, docs/manual/tetra-sniffer-manual-{en,ro}.pdf.

The English and the Romanian text of a sentence stand next to each other below, so nobody changes one and forgets the other. The rows
of the settings are compared with the code (their order in core/vp_settings_rows.h, their names in core/vp_lang.c): a row that was
added, moved or renamed in the app stops the script. The pictures are frames of the simulator, that is, what the app draws.

    python3 tools/manual/manual.py                 both manuals
    python3 tools/manual/manual.py --screens       takes the pictures again first (needs MOMENTUM_DIR, about a minute)
    python3 tools/manual/manual.py --fonts DIR     reads the static .ttf files of Inter and JetBrains Mono from DIR

Needs Chrome or Chromium, Pillow and pypdf. With the .otf Inter of a Linux distribution Chrome writes the letters as drawings: the
pages look the same, the file is larger; --fonts avoids that.
"""
from __future__ import annotations

import argparse
import base64
import io
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unicodedata
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
APP = ROOT / "tetra_sniffer"
OUT = ROOT.parent / "docs" / "manual"
SITE = "z3r001.github.io/Phantom-Flipper-Suite"
DATA = "/ext/apps_data/tetra_sniffer/"

LOGO = """<svg viewBox="0 0 64 64" fill="none" stroke-linecap="round"><path d="M32 4 56 18v28L32 60 8 46V18z" stroke="#ff9326" stroke-width="3.4"
stroke-linejoin="round"/><circle cx="23" cy="41" r="3.4" fill="#ff9326"/><path d="M23 32.500a8.500 8.500 0 0 1 8.500 8.500M23 25.500a15.500 15.500 0 0 1 15.500
15.500M23 18.500a22.500 22.500 0 0 1 22.500 22.500" stroke="#4bd4f0" stroke-width="3.200"/></svg>"""


def app_value(pattern: str, path: str) -> str:
    return re.search(pattern, (APP / path).read_text(encoding="utf-8")).group(1)


def build_info() -> dict[str, str]:
    """dist/BUILD_INFO.txt, the record of the released file."""
    path = ROOT / "dist" / "BUILD_INFO.txt"
    return dict(line.split("=", 1) for line in path.read_text(encoding="utf-8").splitlines() if "=" in line)


def ascii_text(text: str) -> str:
    return unicodedata.normalize("NFKD", text).encode("ascii", "ignore").decode()


# ------------------------------------------------------------------------------------------------ the 28 rows of the settings
# id of the row in the code, (English, Romanian) name, (English, Romanian) values, (English, Romanian) explanation; a row without the
# last two is explained together with the one above it
ROWS = [
    ("ReadReports", ("Read Reports", "Citește rapoarte"), ("OK opens it", "OK îl deschide"),
     ("The reports on the card, in plain words.", "Rapoartele de pe card, în cuvinte.")),
    ("NfcReport", ("NFC Report", "Raport NFC"), ("<b>On</b> · Off", "<b>Da</b> · Nu"),
     ("A phone held to the open report gets its file.", "Telefonul lipit de Flipper primește raportul deschis.")),
    ("Mode", ("Mode", "Mod"), ("<b>Hybrid</b> · TETRA · PMR", "<b>Hibrid</b> · TETRA · PMR"),
     ("What the radar watches. The app starts in the mode you left it in.", "Ce urmărește radarul. Aplicația pornește în modul în care ai lăsat-o.")),
    ("Threshold", ("Threshold", "Prag"), ("<b>Auto</b> · Manual", "<b>Auto</b> · Manual"),
     ("Auto keeps the threshold above the noise of the place you are in. Manual is a fixed level.",
      "Auto ține pragul deasupra zgomotului din locul în care ești. Manual e o valoare fixă.")),
    ("Sensitivity", ("Sensitivity", "Sensibilitate"), ("+20 … +3 dB, <b>+6 dB</b>", "+20 … +3 dB, <b>+6 dB</b>"),
     ("With Auto: how far a signal must stand out from the noise. +3 dB catches weak ones, and more false alarms; +20 dB only what is next to you.",
      "La Auto: cu cât trebuie să iasă semnalul din zgomot. +3 dB prinde și semnale slabe, dar și mai multe alarme false; +20 dB doar ce e lângă tine.")),
    ("Manual", ("Manual Level", "Prag manual"), ("−90 … −60 dBm, <b>−80</b>", "−90 … −60 dBm, <b>−80</b>"),
     ("With Manual: the level itself. −90 catches more, −60 only what is very close.", "La Manual: pragul însuși. −90 prinde mai mult, −60 doar ce e foarte aproape.")),
    ("Antenna", ("Antenna", "Antenă"), ("to read", "de citit"),
     ("Which radio measures: the one inside the Flipper or an external CC1101.", "Ce radio măsoară: cel din Flipper sau un CC1101 extern.")),
    ("AutoScan", ("Auto Scan", "Scan auto"), ("<b>Off</b> · 30 · 60 · 90 min", "<b>Oprit</b> · 30 · 60 · 90 min"),
     ("Repeats the full calibration by itself, in a quiet moment. For about 7 seconds the radar sees nothing.",
      "Repetă singură calibrarea completă, într-o clipă de liniște. Vreo 7 secunde radarul nu vede nimic.")),
    ("AutoCal", ("Auto Calib.", "Calibrare auto"), ("<b>Off</b> · 5 · 20 · 40 · 60 · 120 · 180 min", "<b>Oprit</b> · 5 · 20 · 40 · 60 · 120 · 180 min"),
     ("Repeats the quick calibration by itself. Good on the road.", "Repetă singură calibrarea rapidă. Bună la drum.")),
    ("Mute", ("Mute Alerts", "Alerte mute"), ("On · <b>Off</b>", "Da · <b>Nu</b>"),
     ("On leaves only the LED. On the radar: OK, short.", "Da lasă doar LED-ul. Pe radar: OK scurt.")),
    ("Stealth", ("Stealth Mode", "Mod discret"), ("On · <b>Off</b>", "Da · <b>Nu</b>"),
     ("No LED, no vibration, no sound, no backlight. The radar goes on and the report is written.",
      "Fără LED, vibrație, sunet și lumina ecranului. Radarul merge mai departe și raportul se scrie.")),
    ("Siren", ("Siren Volume", "Volum sirenă"), ("Off · Low · <b>Mid</b> · High", "Oprit · Mic · <b>Mediu</b> · Mare"),
     ("How loud the siren and the beeps are. You hear a sample when you change it. Off keeps LED and vibration.",
      "Cât de tare se aud sirena și bipurile. Când îl schimbi, auzi o probă. La Oprit rămân LED-ul și vibrația.")),
    ("Custom", ("Custom", "Custom"), ("On · <b>Off</b>", "Da · <b>Nu</b>"),
     ("The siren plays the melody of the next row.", "Sirena cântă melodia din rândul următor.")),
    ("CustomFile", ("Custom File", "Fișier sunet"), ("a file of <code>sounds/</code>", "un fișier din <code>sounds/</code>"),
     ("Left / Right play the previous / next file at once. OK opens a folder, or makes the file your siren and turns Custom on.",
      "Stânga / Dreapta cântă pe loc fișierul anterior / următor. OK deschide un folder sau face fișierul sirena ta și pune Custom pe Da.")),
    ("CalibrateQuick", ("Quick Calibration", "Calibrare rapidă"), ("OK runs it", "OK o pornește"),
     ("Measures the noise of the three bands, about two seconds. Every start of the app does it.",
      "Măsoară zgomotul celor trei benzi, vreo două secunde. Se face la fiecare pornire.")),
    ("CalibrateFull", ("Full Calibration", "Calibrare completă"), ("OK runs it", "OK o pornește"),
     ("Measures all channels and looks for base stations; the uplink of each one it confirms joins the list of the radar.",
      "Măsoară toate canalele și caută relee; uplinkul fiecărui releu confirmat intră în lista radarului.")),
    ("ClearList", ("Clear Uplink List", "Șterge lista uplink"), ("OK runs it", "OK o pornește"),
     ("Empties the list of uplinks. The settings stay.", "Golește lista de uplinkuri. Setările rămân.")),
    ("ClearReports", ("Clear Reports", "Șterge rapoartele"), ("OK runs it", "OK o pornește"),
     ("Deletes the reports on the card, without asking. The button shows how many there were.",
      "Șterge rapoartele de pe card, fără să mai întrebe. Pe buton apare câte au fost.")),
    ("CsvLog", ("CSV Log", "Jurnal CSV"), ("<b>On</b> · Off", "<b>Da</b> · Nu"),
     ("A report on the card for every session with an alert. <code>SD!</code> next to the switch: the card refused the last write.",
      "Un raport pe card pentru fiecare sesiune cu alertă. <code>SD!</code> lângă întrerupător: cardul a refuzat ultima scriere.")),
    ("Gps", ("GPS", "GPS"), ("On · <b>Off</b>", "Da · <b>Nu</b>"),
     ("Writes the position on every line of the report. Locked while no external board with a GPS module answers.",
      "Scrie poziția pe fiecare linie din raport. Blocat cât timp nu răspunde o placă externă cu modul GPS.")),
    ("Debug", ("Debug Trace", "Jurnal depanare"), ("On · <b>Off</b>", "Da · <b>Nu</b>"),
     ("A technical journal on the card, for hunting a fault. Leave it Off.", "Un jurnal tehnic pe card, pentru căutat o defecțiune. Lasă-l pe Nu.")),
    ("SafeMode", ("Safe Mode", "Mod sigur"), ("switches itself on", "se pornește singur"),
     ("After a crash, the part that was running stays off until you clear this row with OK.",
      "După o blocare, partea care rula atunci rămâne oprită până cureți rândul cu OK.")),
    ("Language", ("Language", "Limba"), ("14 languages", "14 limbi"),
     ("Left / Right show a language, OK switches to it. The first start is in English.", "Stânga / Dreapta arată o limbă, OK trece pe ea. Prima pornire e în engleză.")),
    ("ResetSettings", ("Reset Settings", "Resetează setările"), ("OK runs it", "OK o pornește"),
     ("The app closes and starts again with the factory values. Uplinks, reports and melodies stay.",
      "Aplicația se închide și pornește din nou cu valorile din fabrică. Uplinkurile, rapoartele și melodiile rămân.")),
    ("NoiseDl", ("Noise DL", "Fond DL"), ("dBm, to read", "dBm, de citit"),
     ("The noise of the TETRA downlink, the TETRA uplink and PMR446 at the last calibration.", "Zgomotul din TETRA downlink, TETRA uplink și PMR446 la ultima calibrare.")),
    ("NoiseUl", ("Noise UL", "Fond UL"), None, None),
    ("NoisePmr", ("Noise PMR", "Fond PMR"), None, None),
    ("About", ("By Ciocanul lui Călin", "De Ciocanul lui Călin"), ("OK held", "OK ținut"),
     ("Opens the page with the version, the memory, the firmware, the radio and the author. OK three times quickly does the same.",
      "Deschide pagina cu versiunea, memoria, firmware-ul, radioul și autorul. Același lucru îl face OK de trei ori repede.")),
]


def check_rows() -> None:
    header = (APP / "core" / "vp_settings_rows.h").read_text(encoding="utf-8")
    order = re.findall(r"^    SettingsItem(\w+)\b", header.split("typedef enum {")[1].split("} SettingsItem;")[0], flags=re.M)[:-1]
    assert [row[0] for row in ROWS] == order, "the rows of the settings changed: %s" % sorted(set(order) ^ {row[0] for row in ROWS})
    label_of = dict(re.findall(r"\[SettingsItem(\w+)\] = (VpStrRow\w+)", (APP / "core" / "vp_settings_rows.c").read_text(encoding="utf-8")))
    texts = {name: (en, ro) for name, ro, en in re.findall(r'X\((VpStrRow\w+), "([^"]+)", "([^"]+)"\)', (APP / "core" / "vp_lang.c").read_text(encoding="utf-8"))}
    for item, names, _, _ in ROWS:
        shown = texts[label_of[item]]
        assert tuple(ascii_text(name) for name in names) == shown, "the row %s is called %s on the screen" % (item, shown)


# ------------------------------------------------------------------------------------------------ the manual in one language
class Manual:
    def __init__(self, language: str) -> None:
        self.en = language == "en"
        self.language = language
        self.version = app_value(r'#define\s+APP_VERSION\s+"([^"]+)"', "core/vp_config.h")
        self.title = "TETRA Sniffer" if self.en else "Vine Poliția PRO"
        self.pages: list[tuple[str, str]] = []  # (name in the contents, html)

    def t(self, english: str, romanian: str) -> str:
        return english if self.en else romanian

    def screen(self, name: str, caption: str = "") -> str:
        """One frame, orange on black and eight times larger: a PDF reader that smooths small pictures would blur the pixels."""
        from PIL import Image

        shot = Image.open(HERE / "screens" / ("%s_%s.png" % (name, self.language))).convert("L").resize((1024, 512), Image.NEAREST)
        shot = shot.point(lambda level: 1 if level < 128 else 0).convert("P")
        shot.putpalette([0, 0, 0, 255, 147, 38] + [0] * 762)
        data = io.BytesIO()
        shot.save(data, "PNG", bits=1)
        picture = '<span class="lcd"><img alt="%s" src="data:image/png;base64,%s"></span>' % (caption or name, base64.b64encode(data.getvalue()).decode())
        return "<figure>%s<figcaption>%s</figcaption></figure>" % (picture, caption) if caption else picture

    def table(self, head: list[str], rows: list[list[str]], first: str = "row") -> str:
        out = "<table>%s<tbody>" % ("<thead><tr>%s</tr></thead>" % "".join("<th>%s</th>" % cell for cell in head) if head else "")
        for row in rows:
            out += "<tr>" + "".join('<td class="%s">%s</td>' % (first if i == 0 else "", cell) for i, cell in enumerate(row)) + "</tr>"
        return out + "</tbody></table>"

    def add(self, name: str, html: str) -> None:
        self.pages.append((name, html))

    # ---- the pages ----
    def cover(self) -> str:
        t = self.t
        rings = "".join('<circle cx="105" cy="98" r="%d" fill="none" stroke="#4bd4f0" stroke-opacity="%.2f" stroke-width=".35"/>' % (r, .34 - r / 520) for r in range(28, 170, 20))
        return """<section class="page cover"><svg class="rings" viewBox="0 0 210 297"><defs><radialGradient id="g" cx="105" cy="98" r="150" gradientUnits="userSpaceOnUse">
<stop offset="0" stop-color="#ff9326" stop-opacity=".20"/><stop offset=".55" stop-color="#ff9326" stop-opacity=".04"/><stop offset="1" stop-color="#ff9326" stop-opacity="0"/>
</radialGradient></defs><rect width="210" height="297" fill="url(#g)"/>%s</svg><div class="mark">%s<span>%s</span></div>%s
<div class="words"><h1>%s</h1><p>%s</p><div class="facts"><div><span>%s</span>%s</div><div><span>Firmware</span>Momentum, API 87.1</div><div><span>%s</span>%s</div></div></div>
<div class="foot"><span>Călin Cătălin Alexandru · Ciocanul lui Călin</span><span>tulceni.ro</span></div></section>""" % (
            rings, LOGO, t("User manual", "Manual de utilizare"), self.screen("alert"), self.title,
            t("Your Flipper Zero tells you when a TETRA handset or a PMR446 walkie-talkie keys up near you, by the strength of its signal.",
              "Flipperul tău îți spune când emite lângă tine o stație TETRA sau un walkie-talkie PMR446, după cât de tare e semnalul."),
            t("Version", "Versiunea"), self.version, t("Screens", "În meniu apare ca"), t("in 14 languages", "TETRA Sniffer"))

    def glance(self) -> None:
        t = self.t
        self.add(t("At a glance", "Pe scurt"), """<h1>%s</h1><p class="lead">%s</p><div class="two"><div class="panel"><h3>%s</h3><ul>%s</ul></div>
<div class="panel"><h3>%s</h3><ul>%s</ul></div></div><h2>%s</h2>%s<h2>%s</h2>{{TOC}}""" % (
            t("At a glance", "Pe scurt"),
            t("The app measures how strong the signal is on the TETRA uplinks of the base stations around you and on the 16 PMR446 channels. When a transmitter comes up close "
              "to you, you get LED, vibration and a banner; when it is practically next to you, sound as well.",
              "Aplicația măsoară cât de tare e semnalul pe uplinkurile releelor TETRA din jurul tău și pe cele 16 canale PMR446. Când un emițător pornește aproape de tine, primești "
              "LED, vibrație și un banner; când e practic lângă tine, și sunet."),
            t("What it does not do", "Ce nu face"),
            "".join("<li>%s</li>" % s for s in (t("It does not decode, listen in or record.", "Nu decodează, nu ascultă, nu înregistrează."), t("It never transmits.", "Nu emite niciodată."),
                                                t("It cannot know who is talking or what is said.", "Nu are cum să știe cine vorbește sau ce se spune."))),
            t("What you need", "De ce ai nevoie"),
            "".join("<li>%s</li>" % s for s in (t("A Flipper Zero with Momentum firmware, API 87.1, and a microSD card.", "Un Flipper Zero cu firmware Momentum, API 87.1, și un card microSD."),
                                                t("Optional: an external CC1101 module with its own antenna, which receives better.", "Opțional: un modul CC1101 extern cu antena lui, care recepționează mai bine."),
                                                t("Optional: a GPS module, for the position in the report.", "Opțional: un modul GPS, pentru poziție în raport."))),
            t("Six things to know", "Șase lucruri de știut"),
            self.table([t("You want", "Vrei"), t("You press, on the radar", "Apeși, pe radar")], [
                [t("another mode", "alt mod"), t('<span class="key">Up</span> or <span class="key">Down</span>', '<span class="key">Sus</span> sau <span class="key">Jos</span>')],
                [t("what was heard before", "ce s-a auzit mai devreme"), t('<span class="key">Left</span>', '<span class="key">Stânga</span>')],
                [t("more or less sensitive", "mai sensibil sau mai puțin"), t('<span class="key">Right</span> or <span class="key">Left</span>, held', '<span class="key">Dreapta</span> sau <span class="key">Stânga</span>, ținut')],
                [t("silence, now", "liniște, acum"), t('<span class="key">OK</span> three times quickly', '<span class="key">OK</span> de trei ori repede')],
                [t("the settings", "setările"), t('<span class="key">OK</span> held', '<span class="key">OK</span> ținut')],
                [t("to leave", "să ieși"), t('<span class="key">Back</span> held', '<span class="key">Back</span> ținut')]]),
            t("Contents", "Cuprins")))

    def install(self) -> None:
        t = self.t
        self.add(t("Install and first start", "Instalare și prima pornire"), """<h1>%s</h1><div class="two" style="grid-template-columns: 1fr 66mm; gap: 8mm; margin-top: 5mm"><ol class="steps">%s</ol>
<div>%s<div style="height: 4mm"></div>%s<div style="height: 4mm"></div>%s</div></div><h2>%s</h2><div class="three">%s</div><div class="note"><p>%s</p></div>""" % (
            t("Install and first start", "Instalare și prima pornire"),
            "".join("<li><h3>%s</h3><p>%s</p></li>" % pair for pair in (
                (t("Get the file", "Ia fișierul"), t("<code>tetra_sniffer.fap</code>, from <code>%s</code>.", "<code>tetra_sniffer.fap</code>, de la <code>%s</code>.") % SITE),
                (t("Copy it to the card", "Copiază-l pe card"),
                 t("In <code>/ext/apps/Sub-GHz/</code>, with qFlipper, the phone app or the card in a computer. If <code>law_enforcement_sniffer.fap</code> is there, the name up to 2.5, delete it, or the menu shows both. Your settings move by themselves.",
                   "În <code>/ext/apps/Sub-GHz/</code>, cu qFlipper, cu aplicația de telefon sau cu cardul în calculator. Dacă e acolo <code>law_enforcement_sniffer.fap</code>, numele de până la 2.5, șterge‑l, altfel meniul le arată pe amândouă. Setările tale se mută singure.")),
                (t("Start it", "Pornește-l"),
                 t("<b>Apps → Sub-GHz → TETRA Sniffer</b>. It starts in English; the other 13 languages are in Settings, at <b>Language</b>.",
                   "<b>Apps → Sub-GHz → TETRA Sniffer</b>. Pornește în engleză; pentru română: Settings, rândul <b>Language</b>, alegi <b>Romana</b> și apeși OK.")),
                (t("Read two short pages", "Citește două pagini scurte"),
                 t("The first start shows what the buttons do: a page for the short presses, one for the long ones. Any button goes on. Behind them the app measures the noise of every band and looks for base stations, in about 7 seconds. Later starts take about two.",
                   "Prima pornire arată ce fac butoanele: o pagină pentru apăsările scurte, una pentru cele lungi. Orice buton trece mai departe. În spatele lor, aplicația măsoară zgomotul fiecărei benzi și caută relee, în vreo 7 secunde. Următoarele porniri durează cam două.")))),
            self.screen("keys_short", t("The first start: short presses", "Prima pornire: apăsări scurte")), self.screen("keys_long", t("then the long ones", "apoi cele lungi")),
            self.screen("first", t("Behind the two pages", "În spatele celor două pagini")),
            t("Three modes", "Trei moduri"),
            "".join('<div class="panel"><h3>%s</h3><p class="small">%s</p></div>' % pair for pair in (
                (t("Hybrid", "Hibrid"), t("Takes turns: TETRA uplinks, PMR446 channels, and so on. The best start.", "Pe rând: uplinkuri TETRA, canale PMR446 și tot așa. Cel mai bun început.")),
                ("TETRA", t("Only the TETRA uplinks. Each one is looked at more often.", "Doar uplinkurile TETRA. La fiecare se uită mai des.")),
                ("PMR", t("Only the 16 walkie-talkie channels.", "Doar cele 16 canale de walkie-talkie.")))),
            t("Changed the antenna or the town? Run <b>Quick Calibration</b> after a new antenna, and a full one, with <span class=\"key\">Back</span> on the radar, in a new place: the base stations there are others.",
              "Ai schimbat antena sau orașul? După o antenă nouă fă o <b>Calibrare rapidă</b>, iar într-un loc nou una completă, cu <span class=\"key\">Back</span> pe radar: acolo sunt alte relee.")))

    def radar(self) -> None:
        t = self.t
        marks = (("l", 5.5), ("r", 5.5), ("l", 15.8), ("r", 15.8), ("l", 25.6), ("l", 35.4), ("r", 35.4), ("l", 48.0), ("l", 60.6))
        dots = "".join('<span class="dot %s" style="top: %.1fmm">%d</span>' % (side, y, i + 1) for i, (side, y) in enumerate(marks))
        legend = (
            (t("Mode", "Modul"), t("Hybrid, TETRA or PMR. Up and Down change it.", "Hibrid, TETRA sau PMR. Se schimbă cu Sus și Jos.")),
            (t("State", "Starea"), t("LIVE while it scans; MUTE or STEALTH when you switched them on.", "ACTIV cât scanează; MUT sau DISCRET când le-ai pornit tu.")),
            (t("Frequency", "Frecvența"), t("Where the radio listens right now, in MHz. Between two neighbours it hears both.", "Unde ascultă radioul chiar acum, în MHz. Între doi vecini îi aude pe amândoi.")),
            (t("Which channels", "Ce canale"), t("UL and their place in the list of uplinks, or CH and the PMR446 channels.", "UL și locul lor în lista de uplinkuri, sau CH și canalele PMR446.")),
            (t("Level", "Nivelul"), t("How strong the signal is. The numbers are negative: −60 is louder than −90.", "Cât de tare e semnalul. Numerele sunt negative: −60 e mai tare decât −90.")),
            (t("Threshold", "Pragul"), t("Above this line a signal counts. A TETRA handset is recognised below it too, by its short bursts.", "Peste linia asta un semnal contează. O stație TETRA e recunoscută și sub ea, după rafalele ei scurte.")),
            (t("Sensitivity", "Sensibilitatea"), t("From 0 to 17. 14 means 6 dB above the noise, 17 means 3 dB. A Manual threshold shows its level here.", "De la 0 la 17. 14 înseamnă 6 dB peste zgomot, 17 înseamnă 3 dB. La pragul Manual apare aici valoarea lui.")),
            (t("Counters", "Contoarele"), t("Since the start: TDL, base stations found by a calibration; TUL, TETRA handsets; PMR, walkie-talkies.", "De la pornire: TDL, relee găsite la calibrare; TUL, stații TETRA; PMR, walkie-talkie-uri.")),
            (t("Last hit", "Ultima detecție"), t("Its band, channel and level. It stays until the next one.", "Banda, canalul și nivelul ei. Rămâne până la următoarea.")))
        self.add(t("The radar", "Radarul"), """<h1>%s</h1><p class="lead">%s</p><div class="radar">%s%s</div><div class="legend">%s</div>
<h2>%s</h2><div class="three">%s%s%s</div>""" % (
            t("The radar", "Radarul"), t("One screen shows everything: what is measured now, what counts, and what was caught.", "Un singur ecran arată tot: ce se măsoară acum, ce contează și ce s-a prins."),
            self.screen("alert"), dots,
            "".join('<div><span class="dot">%d</span><p style="margin: 0"><b>%s.</b> %s</p></div>' % (i + 1, *pair) for i, pair in enumerate(legend)),
            t("When something is caught", "Când se prinde ceva"),
            self.screen("banner", t("The first line becomes the banner of the alert", "Primul rând devine bannerul alertei")),
            self.screen("pmr_hit", t("A walkie-talkie, seen in the PMR mode", "Un walkie-talkie, văzut în modul PMR")),
            self.screen("hit", t("Left on the radar: the last 16, one by one", "Stânga pe radar: ultimele 16, pe rând"))))

    def keys(self) -> None:
        t = self.t
        held, short = t("Held: ", "Ținut: "), t("Short: ", "Scurt: ")

        def card(area: str, name: str, lines: list[str]) -> str:
            return '<div class="panel" style="%s"><span class="key">%s</span>%s</div>' % (area, name, "".join("<p>%s</p>" % line for line in lines))

        wheel = """<svg viewBox="0 0 100 100"><circle cx="50" cy="50" r="48" fill="#111a26" stroke="#243243"/><path d="M50 9 61 25H39zM50 91 39 75h22zM9 50l16-11v22zM91 50 75 61V39z" fill="#ff9326"/>
<circle cx="50" cy="50" r="17" fill="#ff9326"/><text x="50" y="54.500" text-anchor="middle" font-family="Inter" font-size="12" font-weight="800" fill="#1b0f02">OK</text></svg>"""
        pad = (card("grid-column: 2; grid-row: 1", t("Up", "Sus"), [short + t("the previous mode", "modul anterior"), held + t("the list of the buttons", "lista butoanelor")])
               + card("grid-column: 1; grid-row: 2", t("Left", "Stânga"), [short + t("an older detection", "detecția mai veche"), held + t("less sensitive", "mai puțin sensibil")])
               + '<div class="wheel">%s</div>' % wheel
               + card("grid-column: 3; grid-row: 2", t("Right", "Dreapta"), [short + t("a newer detection", "detecția mai nouă"), held + t("more sensitive", "mai sensibil")])
               + card("grid-column: 2; grid-row: 3", t("Down", "Jos"), [short + t("the next mode", "modul următor"), held + t("Stealth on / off", "Mod discret pornit / oprit")])
               + card("grid-column: 1; grid-row: 3", "OK", [short + t("mute on / off", "mut pornit / oprit"), t("Three times: Stealth", "De trei ori: Mod discret"), held + t("the settings", "setările")])
               + card("grid-column: 3; grid-row: 3", "Back", [short + t("full calibration", "calibrare completă"), held + t("leave the app", "ieși din aplicație")]))
        self.add(t("The buttons", "Butoanele"), """<h1>%s</h1><p class="lead">%s</p><div class="pad">%s</div><div class="note"><p>%s</p></div><ul class="small">%s</ul>
<h2>%s</h2>%s""" % (
            t("The buttons", "Butoanele"), t("On the radar: one job for a press, another when you hold it.", "Pe radar: o treabă la apăsare, alta când îl ții apăsat."), pad,
            t("<b>New in 2.5.</b> Left and Right walk through the detections; hold them for the sensitivity. Hold Up and the app itself shows what its buttons do.",
              "<b>Nou în 2.5.</b> Stânga și Dreapta te plimbă prin detecții; ținute, schimbă sensibilitatea. Ții apăsat Sus și aplicația îți arată ea ce fac butoanele."),
            "".join("<li>%s</li>" % s for s in (
                t("The detections are the last 16 transmissions. OK, Back, an alert or 8 seconds without a button close them.", "Detecțiile sunt ultimele 16 transmisii. OK, Back, o alertă sau 8 secunde fără nicio apăsare te duc înapoi la radar."),
                t("With the Manual threshold, Left and Right held move the threshold itself, 1 dBm at a time.", "La pragul Manual, Stânga și Dreapta ținute mută pragul însuși, câte 1 dBm."),
                t("The modes stop at both ends. Three times quickly means at most 0.4 seconds between two presses.", "Modurile se opresc la capete. De trei ori repede înseamnă cel mult 0,4 secunde între două apăsări."),
                t("While a calibration runs, only a short OK and the held Up, Down and Back do something.", "Cât rulează o calibrare răspund doar OK scurt și, ținute, Sus, Jos și Back."))),
            t("In the settings", "În setări"),
            self.table([t("Button", "Butonul"), t("What it does", "Ce face")], [
                [t('<span class="key">Up</span> <span class="key">Down</span>', '<span class="key">Sus</span> <span class="key">Jos</span>'),
                 t("The row above / below. Holding scrolls and stops at the ends.", "Rândul de deasupra / de dedesubt. Ținut, derulează și se oprește la capete.")],
                [t('<span class="key">Left</span> <span class="key">Right</span>', '<span class="key">Stânga</span> <span class="key">Dreapta</span>'), t("The previous / next value; on Custom File, another melody, played at once.", "Valoarea anterioară / următoare; la Fișier sunet, altă melodie, cântată pe loc.")],
                ['<span class="key">OK</span>', t("Flips a switch or runs an action; held on the last row, the page about the app.", "Comută sau pornește o acțiune; ținut pe ultimul rând, pagina despre aplicație.")],
                ['<span class="key">Back</span>', t("Closes the open page, goes up a folder at Custom File, otherwise returns to the radar. Your choices are kept by themselves.", "Închide pagina deschisă, urcă un folder la Fișier sunet, altfel te întoarce la radar. Alegerile se păstrează singure.")]])))

    def alerts(self) -> None:
        t = self.t
        self.add(t("Alerts and sounds", "Alerte și sunete"), """<h1>%s</h1><p class="lead">%s</p>%s<h2>%s</h2>%s<h2>%s</h2>%s<p class="small soft after">%s</p>""" % (
            t("Alerts and sounds", "Alerte și sunete"),
            t("A signal counts when it was recognised three times in a row. One transmission is one alert, however many channels it lights. The alert comes first; about a fifth of a second later the banner names the right channel.",
              "Un semnal contează când a fost recunoscut de trei ori la rând. O transmisie e o singură alertă, oricâte canale ar atinge. Întâi vine alerta; cam după o cincime de secundă bannerul spune canalul corect."),
            self.table(["", t("TETRA handset", "Stație TETRA"), t("PMR446 walkie-talkie", "Walkie-talkie PMR446")], [
                [t("Always", "Mereu"), t("red and blue LED, vibration, banner", "LED roșu și albastru, vibrație, banner"), t("green LED, vibration, banner", "LED verde, vibrație, banner")],
                [t("At −65 dBm or more, also later, when it comes close", "De la −65 dBm în sus, și mai târziu, când se apropie"), t("the siren, 1.2 seconds, or your own melody", "sirena, 1,2 secunde, sau melodia ta"), t("two quick beeps, the second higher", "două bipuri scurte, al doilea mai înalt")],
                [t("Then", "Apoi"), t("30 seconds without sound for TETRA", "30 de secunde fără sunet pentru TETRA"), t("30 seconds without sound for PMR446", "30 de secunde fără sunet pentru PMR446")]]),
            t("What the other sounds mean", "Ce înseamnă celelalte sunete"),
            self.table([t("You hear", "Auzi"), t("It means", "Înseamnă")], [
                [t("a short beep, 2000 Hz", "un bip scurt, 2000 Hz"), t("the settings opened", "s-au deschis setările")],
                [t("a short, lower beep, 1500 Hz", "un bip scurt, mai jos, 1500 Hz"), t("the settings closed", "s-au închis setările")],
                [t("a quick double beep, 1800 Hz", "un bip dublu scurt, 1800 Hz"), t("you left the app", "ai ieșit din aplicație")],
                [t("beeps that speed up, with vibration", "bipuri care se îndesesc, cu vibrație"), t("a calibration is running; the pace tells how much is left", "rulează o calibrare; ritmul spune cât mai e")],
                [t("two low beeps", "două bipuri joase"), t("the file at Custom File is not a valid melody", "fișierul de la Fișier sunet nu e o melodie validă")]]),
            t("How to make it quiet", "Cum faci liniște"),
            self.table(["", "LED", t("Vibration", "Vibrație"), t("Sound", "Sunet"), t("Screen light", "Lumina ecranului")], [
                [t("Mute <span class=\"soft\">(OK)</span>", "Mut <span class=\"soft\">(OK)</span>"), t("yes", "da"), "–", "–", t("yes", "da")],
                [t("Stealth <span class=\"soft\">(OK ×3)</span>", "Mod discret <span class=\"soft\">(OK ×3)</span>"), "–", "–", "–", "–"],
                [t("Siren Volume Off", "Volum sirenă Oprit"), t("yes", "da"), t("yes", "da"), "–", t("yes", "da")]]),
            t("The Flipper’s own Stealth Mode, in its lock menu, silences the speaker as well. A signal that never stops is muted after 12 seconds. The two bands count their 30 seconds apart, so a walkie-talkie never holds the siren back. "
              "Muted, a calibration keeps its vibration.",
              "Și Stealth Mode-ul Flipperului, din meniul lui de blocare, oprește difuzorul. Un semnal care nu se mai termină e trecut pe mut după 12 secunde. Cele două benzi își numără separat cele 30 de secunde, așa că un walkie-talkie nu ține sirena pe loc. "
              "Pe mut, calibrarea rămâne cu vibrația.")))

    def bands(self) -> None:
        t = self.t

        def x(mhz: float) -> float:  # 380..395 on the left three quarters, 446 on its own at the right
            return 4 + (mhz - 379.5) * 7.6 if mhz < 400 else 142 + (mhz - 445.9) * 80

        def band(a: float, b: float, color: str, name: str) -> str:
            return ('<rect x="%.1f" y="11" width="%.1f" height="9" rx="1.200" fill="%s"/><text x="%.1f" y="7.500" text-anchor="middle" font-size="3.900" font-weight="700" fill="%s">%s</text>'
                    % (x(a), x(b) - x(a), color, (x(a) + x(b)) / 2, color, name))

        ticks = "".join('<text x="%.1f" y="26.500" text-anchor="middle" font-size="3.500" fill="#aab8c7">%s</text>' % (x(m), label)
                        for m, label in ((380, "380"), (385, "385"), (390, "390"), (395, "395"), (446.1, "446.006 – 446.194" if self.en else "446,006 – 446,194")))
        ruler = """<svg class="ruler" viewBox="0 0 176 30" font-family="Inter"><path d="M2 20.500H122M134 20.500H174" stroke="#243243" stroke-width=".6"/><path d="m124.500 23 2.500-5M128 23l2.500-5" stroke="#243243" stroke-width=".6"/>%s%s</svg>""" % (
            band(380, 385, "#4bd4f0", "TETRA uplink") + band(390, 395, "#ff9326", "TETRA downlink") + band(446.00625, 446.19375, "#4ade8f", "PMR446"), ticks)
        number = (lambda mhz: "%.5f" % mhz) if self.en else (lambda mhz: ("%.5f" % mhz).replace(".", ","))
        channels = "".join("<div><span>%d</span>%s</div>" % (n + 1, number(446.00625 + n * 0.0125)) for n in range(16))
        self.add(t("Bands, radio, calibration", "Benzi, radio, calibrare"), """<h1>%s</h1><p class="lead">%s</p>%s<p>%s</p><h2>%s</h2>%s<h2>%s</h2><div class="channels">%s</div>
<h2>%s</h2><div class="two"><div class="panel"><h3>%s</h3><p class="small">%s</p></div><div class="panel"><h3>%s</h3><p class="small">%s</p></div></div>""" % (
            t("Bands, radio, calibration", "Benzi, radio, calibrare"), t("Why the app calibrates before it watches, and what it watches afterwards.", "De ce se calibrează aplicația înainte să urmărească ceva și ce urmărește apoi."), ruler,
            t("A handset talks to its base station on the <b>uplink</b>; the base station answers on the <b>downlink</b>, always 10 MHz higher. Base stations transmit all the time, so a calibration finds them on the downlink. "
              "From then on the radar watches only their uplinks: there, a signal means that a handset nearby is talking.",
              "O stație portabilă vorbește cu releul pe <b>uplink</b>; releul răspunde pe <b>downlink</b>, mereu cu 10 MHz mai sus. Releele emit tot timpul, așa că o calibrare le găsește pe downlink. "
              "De acolo înainte radarul urmărește doar uplinkurile lor: acolo, un semnal înseamnă că vorbește o stație de lângă tine."),
            t("The two calibrations", "Cele două calibrări"),
            self.table(["", t("Quick", "Rapidă"), t("Full", "Completă")], [
                [t("Measures", "Măsoară"), t("the noise, on 56 channels", "zgomotul, pe 56 de canale"), t("all 416 channels, then looks for base stations", "toate cele 416 canale, apoi caută relee")],
                [t("Takes", "Durează"), t("about 2 seconds", "vreo 2 secunde"), t("about 7 seconds", "vreo 7 secunde")],
                [t("Runs", "Pornește"), t("at every start; Quick Calibration; Auto Calib.", "la fiecare pornire; Calibrare rapidă; Calibrare auto"),
                 t("at the first start; Back on the radar; Full Calibration; Auto Scan", "la prima pornire; Back pe radar; Calibrare completă; Scan auto")]]),
            t("The 16 PMR446 channels, MHz", "Cele 16 canale PMR446, MHz"), channels, t("The radio", "Radioul"),
            t("Inside the Flipper", "Din Flipper"), t("Nothing to connect. 380–385 MHz lies below the 387 MHz from which the maker guarantees the chip: one Flipper receives there, another may not.",
                                                      "Nimic de conectat. 380–385 MHz e sub cei 387 MHz de la care producătorul garantează cipul: un Flipper recepționează acolo, altul poate nu."),
            t("External CC1101", "CC1101 extern"), t("An Ebyte E07 or an AIO board on the pins: the app finds it at the start and uses it. If it comes loose, the internal radio takes over after a quick calibration.",
                                                     "Un Ebyte E07 sau o placă AIO pusă pe pini: aplicația o găsește la pornire și o folosește. Dacă se desprinde, trece pe radioul intern după o calibrare rapidă.")))

    def settings(self) -> None:
        t = self.t

        def rows(first: int, last: int) -> str:
            k = 0 if self.en else 1
            body = ""
            for i in range(first - 1, last):
                if ROWS[i][3] is None:
                    continue
                end = next((j for j in range(i + 1, len(ROWS)) if ROWS[j][3] is not None), len(ROWS))  # the rows explained together
                number = "%d" % (i + 1) if end == i + 1 else "%d–%d" % (i + 1, end)
                names = "<br>".join(ROWS[j][1][k] for j in range(i, end))
                body += '<tr><td class="n">%s</td><td class="row">%s</td><td>%s</td><td class="value soft">%s</td></tr>' % (number, names, ROWS[i][3][k], ROWS[i][2][k])
            return "<table class=\"rows\"><thead><tr><th></th><th>%s</th><th>%s</th><th>%s</th></tr></thead><tbody>%s</tbody></table>" % (t("Row", "Rândul"), t("What it does", "Ce face"), t("Values", "Valori"), body)

        self.add(t("Settings: radar and sound", "Setări: radar și sunet"), """<h1>%s</h1><p class="lead">%s</p><div class="three">%s%s%s</div><h2>%s</h2>%s<h2>%s</h2>%s""" % (
            t("Settings", "Setări"), t("Hold OK on the radar. There are 28 rows; a short beep tells you that you are in, a lower one that you are out. The factory value is in bold.",
                                       "Ține apăsat OK pe radar. Sunt 28 de rânduri; un bip scurt îți spune că ai intrat, unul mai jos că ai ieșit. Valoarea din fabrică e îngroșată."),
            self.screen("set_mode"), self.screen("report"), self.screen("set_file"), t("Reports and the radar", "Rapoartele și radarul"), rows(1, 9), t("Alerts and sound", "Alerte și sunet"), rows(10, 14)))
        self.add(t("Settings: actions, log, system", "Setări: acțiuni, raport, sistem"), """<h1>%s</h1><div class="three" style="margin: 5mm 0 0">%s%s%s</div><h2>%s</h2>%s<h2>%s</h2>%s<h2>%s</h2>%s""" % (
            t("Settings, continued", "Setări, continuare"), self.screen("set_full"), self.screen("set_lang"), self.screen("about"),
            t("Actions", "Acțiuni"), rows(15, 18), t("Report, system, language", "Raport, sistem, limbă"), rows(19, 24), t("To read", "De citit"), rows(25, 28)))

    def siren(self) -> None:
        t = self.t
        self.add(t("Your own siren", "Sirena ta"), """<h1>%s</h1><p class="lead">%s</p><ol class="steps">%s</ol><h2>%s</h2><div class="two"><div><pre># repeat_count=2
# pause_between_cycles_ms=200
freq_hz,freq_end_hz,duration_ms,volume_pct
1200,1200,120,70
1500,1900,180,85
0,0,100,0</pre></div><div><p>%s</p><p>%s</p></div></div>%s<div class="note"><p>%s</p></div>""" % (
            t("Your own siren", "Sirena ta"), t("The TETRA alert can play any melody you put on the card.", "Alerta TETRA poate cânta orice melodie pui pe card."),
            "".join("<li><h3>%s</h3><p>%s</p></li>" % pair for pair in (
                (t("Put the files on the card", "Pune fișierele pe card"), t("In <code>%ssounds/</code>, or in folders there, up to three deep. The project comes with 436 ready ones, in <code>ghid/melodii_politie/</code> and <code>ghid/Police_Sound_Pack_Complet/</code>.",
                                                                            "În <code>%ssounds/</code> sau în foldere de acolo, până la trei niveluri. Proiectul vine cu 436 gata făcute, în <code>ghid/melodii_politie/</code> și <code>ghid/Police_Sound_Pack_Complet/</code>.") % DATA),
                (t("Listen", "Ascultă"), t("Settings, row <b>Custom File</b>: Left and Right play the previous and the next one. A new press stops what is playing.", "Setări, rândul <b>Fișier sunet</b>: Stânga și Dreapta cântă fișierul anterior și următor. O apăsare nouă oprește ce cânta.")),
                (t("Choose", "Alege"), t("OK makes the file your siren and turns <b>Custom</b> on. Leave the row without OK and the old melody stays.", "OK face din fișier sirena ta și pune <b>Custom</b> pe Da. Dacă pleci de pe rând fără OK, rămâne melodia de dinainte.")))),
            t("Write one yourself", "Scrie una"),
            t("A text file with the extension <code>.csv</code>. Each line is a step: start frequency, end frequency, length, volume.", "Un fișier text cu extensia <code>.csv</code>. Fiecare linie e un pas: frecvența de început, frecvența de sfârșit, durata, volumul."),
            t("The same frequency twice is a tone, two different ones a glide, <code>0,0</code> a pause. The first two lines are optional: how often an alert plays the melody and the pause between.",
              "Aceeași frecvență de două ori e un ton, două diferite o alunecare, <code>0,0</code> o pauză. Primele două linii sunt opționale: de câte ori cântă alerta melodia și pauza dintre repetări."),
            self.table([t("Limit", "Limita"), t("Value", "Valoarea")], [
                [t("frequency", "frecvența"), "100 … 5000 Hz"], [t("one step", "un pas"), t("10 … 5000 ms, rounded to 10 ms", "10 … 5000 ms, rotunjit la 10 ms")],
                [t("volume", "volumul"), t("0 … 100 % of Siren Volume", "0 … 100 % din Volum sirenă")],
                [t("the whole file", "tot fișierul"), t("96 steps, 10 seconds with its repeats, 2048 bytes", "96 de pași, 10 secunde cu tot cu repetări, 2048 de octeți")],
                [t("the name", "numele"), t("5 … 31 characters: letters, digits, <code>_ - .</code> and spaces inside", "5 … 31 de caractere: litere fără diacritice, cifre, <code>_ - .</code> și spații în interior")]]),
            t("The <code>.fmf</code> files of the Flipper’s Music Player work too; a longer song is cut at 10 seconds or 96 notes. When a file is not valid you hear two low beeps and the built-in siren stays in use.",
              "Merg și fișierele <code>.fmf</code> ale Music Player-ului din Flipper; o piesă mai lungă se taie la 10 secunde sau la 96 de note. Când un fișier nu e valid auzi două bipuri joase și rămâne sirena standard.")))

    def reports(self) -> None:
        t = self.t
        self.add(t("Reports, GPS, files", "Rapoarte, GPS, fișiere"), """<h1>%s</h1><p class="lead">%s</p><div class="two"><div class="panel"><h3>%s</h3><ul class="small">%s</ul></div>
<div class="panel"><h3>%s</h3><ul class="small">%s</ul></div></div><h2>%s</h2><p>%s</p>%s<h2>%s</h2><p>%s</p><pre>%s</pre><p>%s</p>""" % (
            t("Reports, GPS, files", "Rapoarte, GPS, fișiere"), t("Every session with at least one alert leaves a file on the card. A quiet one leaves none.", "Fiecare sesiune cu cel puțin o alertă lasă un fișier pe card. Una liniștită nu lasă nimic."),
            t("The report", "Raportul"),
            "".join("<li>%s</li>" % s for s in (
                t("A <code>.csv</code> file in <code>reports/</code>, named after the moment the session began.", "Un fișier <code>.csv</code> în <code>reports/</code>, cu data și ora la care a început sesiunea în nume."),
                t("In it: calibrations, base stations, every alert with channel and level, and how long it lasted.", "În el: calibrările, releele, fiecare alertă cu canal și nivel, și cât a ținut."),
                t("Line 1 says how to explain the file, in plain words; line 2 names the columns.", "Linia 1 spune cum se explică fișierul, pe înțelesul oricui; linia 2 are numele coloanelor."),
                t("<b>Read Reports</b>, the first row of the settings, tells it on the Flipper, in words. OK opens the newest, Left / Right go to the newer / older one, Back closes.",
                  "<b>Citește rapoarte</b>, primul rând din Setări, ți-l spune pe Flipper, în cuvinte. OK îl deschide pe cel mai nou, Stânga / Dreapta trec la unul mai nou / mai vechi, Back închide."),
                t("<b>On your phone</b>, by NFC: hold it to the Flipper while a report is open. It asks whether to save the file. Without internet, OK gives the plain text.",
                  "<b>Pe telefon</b>, prin NFC: lipește-l de Flipper cât e deschis un raport. Te întreabă dacă salvezi fișierul. Fără internet, OK dă textul simplu."))),
            t("The GPS", "GPS-ul"),
            "".join("<li>%s</li>" % s for s in (
                t("An NMEA module at 9600 baud (NEO-6M, NEO-M8N, ATGM336H) on pins 13 and 14 of an external board.", "Un modul NMEA la 9600 baud (NEO-6M, NEO-M8N, ATGM336H) pe pinii 13 și 14 ai unei plăci externe."),
                t("Next to the switch: <code>--</code> nothing heard, <code>...</code> looking for satellites, or how many it has.", "Lângă întrerupător: <code>--</code> nu se aude nimic, <code>...</code> caută sateliți, sau câți are."),
                t("With nothing valid for 3 seconds it switches itself off.", "Dacă 3 secunde nu vine nimic valid, se oprește singur."))),
            t("Files on the card", "Fișierele de pe card"), t("Everything is in <code>%s</code>:", "Totul e în <code>%s</code>:") % DATA,
            self.table([t("File", "Fișierul"), t("What it is", "Ce e")], [
                ["<code>uplink.cfg</code>", t("the uplinks the radar watches", "uplinkurile pe care le urmărește radarul")],
                ["<code>settings.cfg</code>", t("your choices", "alegerile tale")],
                ["<code>reports/</code>", t("the reports", "rapoartele")],
                ["<code>sounds/</code>", t("your melodies", "melodiile tale")],
                ["<code>lastrun.txt</code>", t("what was running, so that a crash can be told from a clean end", "ce rula, ca o blocare să se deosebească de o închidere curată")]]),
            t("Settings by hand", "Setări de mână"),
            t("With the app closed, <code>settings.cfg</code> can be edited on a phone or a computer. Above every key are its valid values:", "Cu aplicația închisă, <code>settings.cfg</code> se poate edita pe telefon sau pe calculator. Deasupra fiecărei chei sunt valorile valide:"),
            "# auto_calibration: off | 5 | 20 | 40 | 60 | 120 | 180 (minutes between two automatic quick calibrations)\nauto_calibration=20",
            t("A line the app does not understand is skipped, the rest applies. A file that no longer looks like settings at all is kept as <code>settings.cfg.bad</code> and the factory values are used.",
              "O linie pe care aplicația n-o înțelege e sărită, restul se aplică. Un fișier care nu mai seamănă deloc cu unul de setări e păstrat ca <code>settings.cfg.bad</code> și se folosesc valorile din fabrică.")))

    def trouble(self, info: dict[str, str]) -> None:
        t = self.t
        size = "{:,}".format(int(info["release_size"]))
        self.add(t("When something is off", "Când ceva nu merge"), """<h1 style="margin-bottom: 6mm">%s</h1>%s<h2>%s</h2><ul>%s</ul><div class="note stop"><h3>%s</h3><p>%s</p></div>
<h2>%s</h2>%s<p class="small soft after">Călin Cătălin Alexandru (z3r001) · <a href="mailto:c4talin+flipper@googlemail.com">c4talin+flipper@googlemail.com</a> · <a href="https://tulceni.ro">tulceni.ro</a><br><a href="https://%s/">%s</a></p>""" % (
            t("When something is off", "Când ceva nu merge"),
            self.table([t("You see", "Vezi"), t("What to do", "Ce faci")], [
                [t("<code>no uplinks</code>", "<code>fara uplink-uri</code>"), t("The list is empty. Run a full calibration (Back on the radar) where there is TETRA coverage.", "Lista e goală. Fă o calibrare completă (Back pe radar) acolo unde e acoperire TETRA.")],
                [t("too many alerts", "prea multe alerte"), t("Hold Left until the settings say +10 dB or more. After a new antenna, a quick calibration.", "Ține Stânga până când setările arată +10 dB sau mai mult. După o antenă nouă, o calibrare rapidă.")],
                [t("no alerts at all", "nicio alertă"), t("Hold Right, up to +3 dB. In a new town, a full calibration. An external antenna helps more than any setting.", "Ține Dreapta, până la +3 dB. Într-un oraș nou, o calibrare completă. O antenă externă ajută mai mult decât orice setare.")],
                [t("LED but no sound", "LED, dar fără sunet"), t("The signal is below −65 dBm, or the band is in its 30 seconds of silence, or Mute, Siren Volume Off or the Flipper’s Stealth Mode is on.",
                                                                  "Semnalul e sub −65 dBm, sau banda e în cele 30 de secunde de tăcere, sau e pornit mutul, Volum sirenă e pe Oprit ori Flipperul e în Stealth Mode-ul lui.")],
                ["<code>SD!</code>", t("The card refused a write: full, loose or worn out.", "Cardul a refuzat o scriere: e plin, prost așezat sau uzat.")],
                [t("<code>invalid, built-in siren</code>", "<code>invalid, sirena standard</code>"), t("The chosen file is not a valid melody. Compare it with the example on the page about the siren.", "Fișierul ales nu e o melodie validă. Compară-l cu exemplul de la pagina despre sirenă.")],
                [t("Safe Mode switched on", "Mod sigur pornit"), t("The last run ended in a crash. Clear the row with OK; if it comes back, write to the address below.", "Ultima rulare s-a terminat cu o blocare. Curăță rândul cu OK; dacă revine, scrie la adresa de jos.")],
                [t("GPS <code>Busy</code>", "GPS <code>Ocupat</code>"), t("Another program holds the serial port. Close it, then switch the GPS on again.", "Alt program ține portul serial. Închide-l, apoi pornește din nou GPS-ul.")]]),
            t("What it cannot do", "Ce nu poate"),
            "".join("<li>%s</li>" % s for s in (
                t("The filter of the radio hears two channels at once. The app asks which one it was, but with a very weak signal it can be one channel off.", "Filtrul radioului aude două canale deodată. Aplicația întreabă care din ele a fost, dar la un semnal foarte slab poate greși cu un canal."),
                t("It hears what transmits. A handset that only listens is invisible, to this app and to any other.", "Aude ce emite. O stație care doar ascultă e invizibilă, pentru aplicația asta și pentru oricare alta."),
                t("This version was checked on a simulator on a computer, not measured on a radio bench.", "Versiunea aceasta a fost verificată pe un simulator, pe calculator, nu măsurată pe un banc radio."))),
            t("The law", "Legea"),
            t("The app shows that a channel is busy, not what is said on it. Even so, the rules on monitoring radio services differ from country to country, and intercepting the content of communications is a crime in most of them. "
              "Check yours, and do not use the app to get in the way of emergency services.",
              "Aplicația arată că un canal e ocupat, nu ce se spune pe el. Chiar și așa, regulile despre urmărirea serviciilor radio diferă de la o țară la alta, iar interceptarea conținutului comunicațiilor e infracțiune în România și în cele mai multe țări. "
              "Verifică legea de la tine și nu folosi aplicația ca să încurci serviciile de urgență."),
            t("This version", "Versiunea aceasta"),
            self.table([], [[t("Version", "Versiunea"), "%s.%s" % (self.version, info["build_stamp"])], [t("File", "Fișierul"), "tetra_sniffer.fap, %s B" % (size if self.en else size.replace(",", "."))],
                                  ["SHA-256", "<code>%s</code>" % info["release_sha256"]]]), SITE, SITE))

    # ---- the whole document ----
    def html(self, fonts: Path | None) -> str:
        self.glance(); self.install(); self.radar(); self.keys(); self.alerts(); self.bands(); self.settings(); self.siren(); self.reports(); self.trouble(build_info())  # noqa: E702
        total = len(self.pages) + 1
        toc = '<ol class="toc">%s</ol>' % "".join('<li><a href="#p%d"><span>%s</span><b>%d</b></a></li>' % (i + 2, name, i + 2) for i, (name, _) in enumerate(self.pages) if i > 0)
        body = self.cover()
        for i, (name, html) in enumerate(self.pages):
            body += """<section class="page" id="p%d"><div class="top"><span class="name">%s%s</span><span>%s</span></div>%s<div class="foot"><span>%s %s</span><b>%d / %d</b></div></section>""" % (
                i + 2, LOGO, self.title, name, html.replace("{{TOC}}", toc), self.t("User manual, version", "Manual de utilizare, versiunea"), self.version, i + 2, total)
        faces = ""
        for family, weight, name in (("Inter", 400, "Inter-Regular"), ("Inter", 500, "Inter-Medium"), ("Inter", 600, "Inter-SemiBold"), ("Inter", 700, "Inter-Bold"), ("Inter", 800, "Inter-ExtraBold"),
                                     ("JetBrains Mono", 500, "JetBrainsMono-Medium"), ("JetBrains Mono", 700, "JetBrainsMono-Bold")):
            if fonts and (fonts / (name + ".ttf")).is_file():
                faces += '@font-face { font-family: "%s"; font-weight: %d; src: url("%s"); }\n' % (family, weight, (fonts / (name + ".ttf")).resolve().as_uri())
        return '<!doctype html><html lang="%s"><head><meta charset="utf-8"><title>%s %s · %s</title><style>%s%s</style></head><body>%s</body></html>' % (
            self.language, self.title, self.version, self.t("User manual", "Manual de utilizare"), faces, (HERE / "manual.css").read_text(encoding="utf-8"), body)


# ------------------------------------------------------------------------------------------------ pictures and printing
def run_walk(names: tuple[str, ...], sources: tuple[str, ...], keep: Path) -> list[Path]:
    """Runs the walks `names` of the files `sources` through the app on the simulator, in a copy of the tests, and leaves the frames they took in `keep`."""
    with tempfile.TemporaryDirectory(prefix="manual-screens-") as folder:
        copy = Path(folder)
        for name in ("tetra_sniffer", "tests", "ghid"):
            shutil.copytree(ROOT / name, copy / name)
        table = copy / "tests" / "sim" / "scenarios.c"
        text = table.read_text(encoding="utf-8")
        first = text.index('{"', text.index("static const Scenario"))
        text = text[:first] + "".join('{"%s", s_%s}, ' % (name, name) for name in names) + text[first:]
        table.write_text(text, encoding="utf-8")
        with (copy / "tests" / "sim" / "scenarios_latency.inc").open("a", encoding="utf-8") as scenarios:
            scenarios.write("".join((HERE / source).read_text(encoding="utf-8") for source in sources))
        runner = copy / "tests" / "run_simulation.py"  # it stamps its builds with a date of its own; the About page shows the stamp
        runner.write_text(re.sub(r"VP_BUILD_STAMP=\d{12}", "VP_BUILD_STAMP=" + build_info()["build_stamp"], runner.read_text(encoding="utf-8")), encoding="utf-8")
        env = dict(os.environ, SIM_SCENARIO=",".join(names), SIM_FRAMES_DIR=str(copy / "frames"), SIM_MELODIES=str(copy / "ghid" / "melodii_politie"))
        subprocess.run([sys.executable, "-I", str(runner), "asan"], check=True, env=env)
        frames = [Path(shutil.copy(frame, keep)) for frame in sorted((copy / "frames").rglob("*.pbm"))]
        assert frames, "the simulator left no frame"
        return frames


def take_screens() -> None:
    """The pictures of the manual, as PNG."""
    from PIL import Image

    with tempfile.TemporaryDirectory(prefix="manual-frames-") as folder:
        frames = [f for f in run_walk(("manual_en", "manual_ro"), ("screens.inc",), Path(folder)) if f.name.startswith("manual_")]
        for old in (HERE / "screens").glob("*.png"):
            old.unlink()
        (HERE / "screens").mkdir(exist_ok=True)
        for frame in frames:
            Image.open(frame).convert("1").save(HERE / "screens" / (frame.stem.removeprefix("manual_") + ".png"))


# marks the pages whose text reaches the footer: a fixed page height would hide the overflow instead of making a new page
MEASURE = """<script>addEventListener("load", () => document.fonts.ready.then(() => { document.documentElement.dataset.over = [...document.querySelectorAll(".page:not(.cover)")]
.filter((page) => Math.max(...[...page.children].filter((e) => !e.matches(".foot")).map((e) => e.getBoundingClientRect().bottom)) > page.querySelector(".foot").getBoundingClientRect().top - 6)
.map((page) => page.id).join(" "); }));</script>"""


def print_pdf(html: str, target: Path, title: str, bookmarks: list[str]) -> None:
    chrome = next((path for path in map(shutil.which, ("google-chrome", "chromium", "chromium-browser", "chrome")) if path), None)
    assert chrome, "Chrome or Chromium is needed to print the pages"
    from pypdf import PdfReader, PdfWriter

    with tempfile.TemporaryDirectory(prefix="manual-") as folder:
        source, raw = Path(folder) / "manual.html", Path(folder) / "manual.pdf"
        source.write_text(html.replace("</body>", MEASURE + "</body>"), encoding="utf-8")
        command = [chrome, "--headless=new", "--no-sandbox", "--disable-gpu", "--user-data-dir=%s/profile" % folder]
        page = subprocess.run([*command, "--virtual-time-budget=4000", "--dump-dom", source.as_uri()], check=True, capture_output=True, text=True).stdout
        over = re.search(r'<html[^>]* data-over="([^"]*)"', page)
        assert over, "the pages could not be measured"
        assert not over.group(1), "%s: the text runs over the footer on %s" % (target.name, over.group(1))
        subprocess.run([*command, "--no-pdf-header-footer", "--print-to-pdf=%s" % raw, source.as_uri()], check=True, capture_output=True)
        pages = PdfWriter(clone_from=PdfReader(raw))
        pages.add_metadata({"/Title": title, "/Author": "Călin Cătălin Alexandru", "/Creator": "tools/manual/manual.py"})
        for number, name in enumerate(bookmarks):
            pages.add_outline_item(name, number)
        target.parent.mkdir(parents=True, exist_ok=True)
        pages.write(target)


def main() -> None:
    options = argparse.ArgumentParser(description="Writes the two user manuals.")
    options.add_argument("--screens", action="store_true", help="take the pictures of the screens again first")
    options.add_argument("--fonts", type=Path, help="folder with the static .ttf files of Inter and JetBrains Mono")
    options.add_argument("--out", type=Path, default=OUT)
    given = options.parse_args()
    check_rows()
    if given.screens:
        take_screens()
    for language in ("en", "ro"):
        manual = Manual(language)
        target = given.out / ("tetra-sniffer-manual-%s.pdf" % language)
        html, name = manual.html(given.fonts), manual.t("User manual", "Manual de utilizare")
        print_pdf(html, target, "%s %s · %s" % (manual.title, manual.version, name), [name] + [page for page, _ in manual.pages])
        print("%s: %d pages, %d KB" % (target.name, len(manual.pages) + 1, target.stat().st_size // 1024))


if __name__ == "__main__":
    main()
