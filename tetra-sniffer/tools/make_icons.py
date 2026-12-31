#!/usr/bin/env python3
"""The app's 1-bit icons (1.2), drawn here as pixel art and written to tetra_sniffer/images/*.png.

Every picture below is the source of one PNG: '#' = a black pixel (drawn), '.' = white. The PNGs are pure 1-bit images (mode "1",
no grey, no alpha), the format fbt converts into tetra_sniffer_icons.h (`const Icon I_<name>`). tests/check_icons.py rebuilds every
picture from this file and compares it with the PNG pixel by pixel, so the two can never drift apart.

Where they come from. The owner's asset pack (graphics_archive/, v0.6.1) draws its UI icons as 128 px line art with strokes about
10 px wide; scaled down to 12 px those strokes fall between pixels and the lines break up (tried, and rejected for that reason).
So every motif of the pack that the screens need is redrawn here at its real size, one pixel at a time, keeping the pack's shapes:
  scan        -> s_cal_quick, g_target          calibrate (sliders) -> s_threshold     rssi  -> s_sens
  mute        -> s_mute (speaker + X)           stealth (the eye, closed) -> s_stealth  save  -> s_report
  antenna     -> s_radio, a_external            shield (tick)  -> s_safe               monitor (pulse) -> s_noise
  hybrid      -> s_mode (a radar scope)         the brand symbol and its shield with the tower -> s_about
The rest have no motif in the pack and are drawn in the same style: the speaker with 0..3 waves (siren volume), the whoop and the
waveform (siren tone), the bug (debug trace), the globe (RO / EN), the list, the
Flipper with its internal antenna, the bin and the radar sweep of the buttons, the phone with the waves (NFC), and a 3 x 5 pixel lettering
for the tags of the radar (UL, DL, PMR, LAST) and the unit dBm. The k_* are the keys of the Flipper in the list of the keys.

It also writes the simulator's stand-in for the header fbt generates (tests/sim/hdr/tetra_sniffer_icons.h: one declaration per
picture of images/), so the host build of the views knows every icon the real build knows.

Usage:  python3 tools/make_icons.py            writes the PNGs into tetra_sniffer/images/ and the simulator's icon header
        python3 tools/make_icons.py --check    only compares (exit code 1 when a PNG or the header differs or is missing)
        python3 tools/make_icons.py --preview out.png   a magnified sheet of every icon, for looking at them
"""
from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
IMAGES = ROOT / "tetra_sniffer" / "images"
SIM_HEADER = ROOT / "tests" / "sim" / "hdr" / "tetra_sniffer_icons.h"

# ---- the 3 x 5 lettering of the tags (one letter = 5 rows of 3 pixels; M is 5 wide) ----
LETTERS = {
    "A": [".#.", "#.#", "###", "#.#", "#.#"],
    "B": ["##.", "#.#", "##.", "#.#", "##."],
    "D": ["##.", "#.#", "#.#", "#.#", "##."],
    "L": ["#..", "#..", "#..", "#..", "###"],
    "M": ["#...#", "##.##", "#.#.#", "#...#", "#...#"],
    "P": ["##.", "#.#", "##.", "#..", "#.."],
    "R": ["##.", "#.#", "##.", "#.#", "#.#"],
    "S": [".##", "#..", ".#.", "..#", "##."],
    "T": ["###", ".#.", ".#.", ".#.", ".#."],
    "U": ["#.#", "#.#", "#.#", "#.#", "###"],
    "d": ["..#", "..#", ".##", "#.#", ".##"],
    "m": [".....", ".....", "##.#.", "#.#.#", "#.#.#"],
}

def lettering(word: str) -> list[str]:
    rows = ["" for _ in range(5)]
    for index, letter in enumerate(word):
        glyph = LETTERS[letter]
        for r in range(5):
            rows[r] += ("." if index else "") + glyph[r]
    return rows


# ---- the pictures ----
ICONS: dict[str, list[str]] = {
    # Settings rows, 12 x 12. Mode: a radar scope with its sweep and a blip.
    "s_mode": [
        "....####....",
        "..##.#..##..",
        ".#...#...##.",
        ".#...#..#.#.",
        "#....#.#...#",
        "#....##....#",
        "######.....#",
        "#..........#",
        ".#.##.....#.",
        ".#.##.....#.",
        "..##....##..",
        "....####....",
    ],
    # 2.0, GPS: a map pin.
    "s_gps": [
        "....####....",
        "...#....#...",
        "..#..##..#..",
        "..#.#..#.#..",
        "..#.#..#.#..",
        "..#..##..#..",
        "...#....#...",
        "...#....#...",
        "....#..#....",
        "....#..#....",
        ".....##.....",
        "............",
    ],
    # 2.1, Auto Scan: a clock (the full calibration that comes by itself, after a time).
    "s_autoscan": [
        "...######...",
        "..#......#..",
        ".#...##...#.",
        "#....##....#",
        "#....##....#",
        "#....####..#",
        "#..........#",
        ".#........#.",
        "..#......#..",
        "...######...",
        "............",
        "............",
    ],
    # Threshold: three sliders (the pack's "calibrate").
    "s_threshold": [
        "...#........",
        "############",
        "...#........",
        "............",
        "........#...",
        "############",
        "........#...",
        "............",
        ".....#......",
        "############",
        ".....#......",
        "............",
    ],
    # Sensitivity: four rising bars (the pack's "rssi").
    "s_sens": [
        "............",
        ".........##.",
        ".........##.",
        "......##.##.",
        "......##.##.",
        "...##.##.##.",
        "...##.##.##.",
        "##.##.##.##.",
        "##.##.##.##.",
        "##.##.##.##.",
        "############",
        "............",
    ],
    # Manual level: a hand-set marker pointing at the threshold line.
    "s_manual": [
        "....###.....",
        "....###.....",
        "....###.....",
        "..#######...",
        "...#####....",
        "....###.....",
        ".....#......",
        "############",
        "............",
        "#.#.#.#.#.#.",
        "............",
        "............",
    ],
    # Mute alerts: the speaker crossed out (the pack's "mute").
    "s_mute": [
        "....#.......",
        "...##.......",
        "..###.......",
        "#####.#...#.",
        "#####..#.#..",
        "#####...#...",
        "#####..#.#..",
        "#####.#...#.",
        "..###.......",
        "...##.......",
        "....#.......",
        "............",
    ],
    # Stealth: the eye of the pack's "stealth", drawn closed (with its lashes): at 12 px a slashed eye is a blot.
    "s_stealth": [
        "............",
        "............",
        "............",
        "#..........#",
        ".#........#.",
        "..##....##..",
        "....####....",
        "..#..#..#...",
        ".#...#...#..",
        "............",
        "............",
        "............",
    ],
    # Siren volume: the speaker with 0 .. 3 waves (Off, Low, Mid, High).
    "s_vol0": [
        "....#.......",
        "...##.......",
        "..###.......",
        "#####.......",
        "#####.......",
        "#####.......",
        "#####.......",
        "#####.......",
        "..###.......",
        "...##.......",
        "....#.......",
        "............",
    ],
    "s_vol1": [
        "....#.......",
        "...##.......",
        "..###.......",
        "#####.#.....",
        "#####..#....",
        "#####..#....",
        "#####..#....",
        "#####.#.....",
        "..###.......",
        "...##.......",
        "....#.......",
        "............",
    ],
    "s_vol2": [
        "....#.......",
        "...##...#...",
        "..###....#..",
        "#####.#...#.",
        "#####..#..#.",
        "#####..#..#.",
        "#####..#..#.",
        "#####.#...#.",
        "..###....#..",
        "...##...#...",
        "....#.......",
        "............",
    ],
    "s_vol3": [
        "....#.....#.",
        "...##...#..#",
        "..###....#.#",
        "#####.#...##",
        "#####..#..##",
        "#####..#..##",
        "#####..#..##",
        "#####.#...##",
        "..###....#.#",
        "...##...#..#",
        "....#.....#.",
        "............",
    ],
    # Siren tone: the classic whoop (a glide up and down) or a WAV (a waveform).
    # Custom sound: a waveform; the file row (a page with the waveform); the duration (an hourglass).
    # Quick calibration: the target (the pack's "scan").
    "s_cal_quick": [
        ".....#......",
        "...#####....",
        "..#..#..#...",
        ".#...#...#..",
        ".#..###..#..",
        "#####.#####.",
        ".#..###..#..",
        ".#...#...#..",
        "..#..#..#...",
        "...#####....",
        ".....#......",
        "............",
    ],
    # Full calibration: the target and the discovery (a magnifier over it).
    "s_cal_full": [
        "..#####.....",
        ".#.....#....",
        "#...#...#...",
        "#..###..#...",
        "#.##.##.#...",
        "#..###..#...",
        "#...#...#...",
        ".#.....##...",
        "..#####.###.",
        "........###.",
        ".........###",
        "..........##",
    ],
    # Clear uplink list: the list.
    "s_list": [
        "............",
        "##.#########",
        "##.#########",
        "............",
        "##.#########",
        "##.#########",
        "............",
        "##.#########",
        "##.#########",
        "............",
        "##.#####....",
        "##.#####....",
    ],
    # 2.0: the session log (CSV Log): the page of a log.
    # The bar over an open report, which is an NFC tag too: the waves, and the tick once a phone has read it.
    "h_nfc": [
        "......#..",
        "...#...#.",
        "#...#..#.",
        ".#..#..#.",
        ".#..#..#.",
        ".#..#..#.",
        "#...#..#.",
        "...#...#.",
        "......#..",
    ],
    "h_read": [
        ".........",
        "........#",
        ".......##",
        "......##.",
        "##...##..",
        ".##.##...",
        "..###....",
        "...#.....",
        ".........",
    ],
    # The row that switches it: a phone and the waves.
    "s_nfc": [
        "#####.......",
        "#...#....#..",
        "#...#.....#.",
        "#...#..#..#.",
        "#...#...#..#",
        "#...#...#..#",
        "#...#...#..#",
        "#...#..#..#.",
        "#...#.....#.",
        "#...#....#..",
        "#.#.#.......",
        "#####.......",
    ],
    "s_report": [
        "#######.....",
        "#.....##....",
        "#.....#.#...",
        "#.###.####..",
        "#.........#.",
        "#.#######.#.",
        "#.........#.",
        "#.#######.#.",
        "#.........#.",
        "#.#####...#.",
        "#.........#.",
        "###########.",
    ],
    # Noise floors: a noisy trace (the pack's "monitor" pulse, without its spike).
    "s_noise": [
        "............",
        "............",
        ".....#......",
        ".....#...#..",
        "..#..#...#..",
        "..#.##.#.#.#",
        "#.#.#.#.##.#",
        "#.##..#.#..#",
        "##....#....#",
        "#..........#",
        "############",
        "............",
    ],
    # Antenna: the mast with its waves (the pack's "antenna").
    "s_radio": [
        ".#.......#..",
        "#..#...#..#.",
        "#.#..#..#.#.",
        "#.#.###.#.#.",
        "#..#.#.#..#.",
        ".#..###..#..",
        "....#.#.....",
        "....#.#.....",
        "...#.#.#....",
        "...#.#.#....",
        "..#..#..#...",
        "..#######...",
    ],
    # Debug trace: the bug.
    "s_debug": [
        "..#.....#...",
        "...#...#....",
        "....###.....",
        "#..#####..#.",
        ".#.#.#.#.#..",
        "..#######...",
        "#..#.#.#..#.",
        ".#.#####.#..",
        "...#.#.#....",
        "..#.###.#...",
        ".#...#...#..",
        "............",
    ],
    # Safe mode: the shield with its tick (the pack's "shield").
    "s_safe": [
        ".##########.",
        ".#........#.",
        ".#.......##.",
        ".#......#.#.",
        ".#.#...#..#.",
        ".#..#.#...#.",
        ".#...#....#.",
        "..#......#..",
        "..#......#..",
        "...#....#...",
        "....#..#....",
        ".....##.....",
    ],
    # RO / EN: the globe.
    "s_lang": [
        "....####....",
        "..##.##.##..",
        ".#..#..#..#.",
        ".#..#..#..#.",
        "############",
        "#...#..#...#",
        "#...#..#...#",
        "############",
        ".#..#..#..#.",
        ".#..#..#..#.",
        "..##.##.##..",
        "....####....",
    ],
    # About: the brand's emblem, a badge: the shield of the brand symbol, filled, with the transmitter tower and
    # its wave in white.
    "s_about": [
        "############",
        "####....####",
        "###.####.###",
        "#####..#####",
        "#####..#####",
        "####.##.####",
        ".###....###.",
        ".###.##.###.",
        "..#.####.#..",
        "..##....##..",
        "...######...",
        ".....##.....",
    ],
    # 1.2, the Custom band. The band: a tuning scale with its needle.
    # The source of its channels: a fork (a range or a list).
    # Start and End of the range: a bracket and the direction of the sweep.
    # Upload CSV: the memory card and the arrow out of it.
    # Delete Custom: the CSV table (the bin is on its button).
    # The channels of the band: a comb of channels on its scale.
    # The antenna row: the Flipper's own case (screen, D-pad, and the wave of the radio inside it) or an external whip with its
    # waves. 12 x 11.
    "a_internal": [
        ".##########.",
        "#..........#",
        "#.####..##.#",
        "#.#..#.#..##",
        "#.#..#.#..##",
        "#.####..##.#",
        "#..........#",
        "#..##...##.#",
        "#.#..#.#..##",
        ".##########.",
        "............",
    ],
    "a_external": [
        ".#...#...#..",
        "#..#.#.#..#.",
        "#.#..#..#.#.",
        "#..#.#.#..#.",
        ".#...#...#..",
        ".....#......",
        ".....#......",
        ".....#......",
        ".....#......",
        "....###.....",
        "..#######...",
    ],
    # The glyphs of the action buttons, 7 x 7: target, radar sweep, bin.
    "g_target": [
        "..###..",
        ".#.#.#.",
        "#..#..#",
        "#######",
        "#..#..#",
        ".#.#.#.",
        "..###..",
    ],
    "g_radar": [
        "..###..",
        ".#...#.",
        "#...#.#",
        "#..#..#",
        "#.##..#",
        ".#...#.",
        "..###..",
    ],
    "g_trash": [
        "..###..",
        "#######",
        ".#.#.#.",
        ".#.#.#.",
        ".#.#.#.",
        ".#.#.#.",
        ".#####.",
    ],
    # The tags of the radar and the unit dBm, in the 3 x 5 lettering.
    "t_ul": lettering("TUL"),  # 2.1: TETRA uplink (the radar reads TDL, TUL, PMR)
    "t_dl": lettering("TDL"),  # 2.1: TETRA downlink
    "t_pmr": lettering("PMR"),
    "t_last": lettering("LAST"),
    "t_dbm": lettering("dBm"),
    # The keys in the list of the keys (the first start, UP held on the radar), 7 px high.
    "k_updown": [
        "...............",
        "...#....#######",
        "..###....#####.",
        ".#####....###..",
        "#######....#...",
        "...............",
        "...............",
    ],
    "k_up": [
        "...........",
        ".....#.....",
        "....###....",
        "...#####...",
        "..#######..",
        "...........",
        "...........",
    ],
    "k_down": [
        "...........",
        "...........",
        "..#######..",
        "...#####...",
        "....###....",
        ".....#.....",
        "...........",
    ],
    "k_sides": [
        "...#...#...",
        "..##...##..",
        ".###...###.",
        "####...####",
        ".###...###.",
        "..##...##..",
        "...#...#...",
    ],
    "k_ok": [
        ".###..#..#.",
        "#...#.#.#..",
        "#...#.##...",
        "#...#.##...",
        "#...#.#.#..",
        ".###..#..#.",
        "...........",
    ],
    "k_ok3": [
        "###........###..#..#.",
        "...#......#...#.#.#..",
        ".##.......#...#.##...",
        "...#.#.#..#...#.##...",
        "...#..#...#...#.#.#..",
        "###..#.#...###..#..#.",
        ".....................",
    ],
    "k_back": [
        "..#........",
        ".##........",
        "########...",
        ".##.....#..",
        "..#.....#..",
        "........#..",
        "...#####...",
    ],
}


def validate() -> None:
    for name, rows in ICONS.items():
        width = len(rows[0])
        if any(len(row) != width for row in rows) or any(set(row) - {"#", "."} for row in rows):
            raise SystemExit(f"{name}: every row must have the same width and use only '#' and '.'")


def image_of(rows: list[str]):
    from PIL import Image

    image = Image.new("1", (len(rows[0]), len(rows)), 255)  # 255 = white (a mode "1" pixel is 0 or 255)
    for y, row in enumerate(rows):
        for x, cell in enumerate(row):
            if cell == "#":
                image.putpixel((x, y), 0)
    return image


def sim_header() -> str:
    names = sorted(ICONS)
    lines = [
        "#pragma once",
        "// Stand-in for the header fbt generates from images/ (written by tools/make_icons.py: do not edit). tests/run_simulation.py",
        "// builds the bitmaps themselves from the PNGs, the way fbt embeds them.",
        '#include "sim_api.h"',
        *(f"extern const Icon I_{name};" for name in names),
    ]
    return "\n".join(lines) + "\n"


def write_all() -> None:
    IMAGES.mkdir(parents=True, exist_ok=True)
    for name, rows in ICONS.items():
        image_of(rows).save(IMAGES / f"{name}.png", optimize=True)
    SIM_HEADER.write_text(sim_header(), encoding="utf-8")
    print(f"{len(ICONS)} icons written to {IMAGES}, their declarations to {SIM_HEADER.relative_to(ROOT)}")


def check_all() -> int:
    from PIL import Image

    failures = 0
    for name, rows in ICONS.items():
        path = IMAGES / f"{name}.png"
        if not path.is_file():
            print(f"FAIL: {path} is missing")
            failures += 1
            continue
        with Image.open(path) as png:
            expected = image_of(rows)
            same = png.mode == "1" and png.size == expected.size and png.convert("L").tobytes() == expected.convert("L").tobytes()
        if not same:
            print(f"FAIL: {path} differs from its picture in tools/make_icons.py")
            failures += 1
    if not SIM_HEADER.is_file() or SIM_HEADER.read_text(encoding="utf-8") != sim_header():
        print(f"FAIL: {SIM_HEADER.relative_to(ROOT)} does not declare exactly the pictures of images/ (run tools/make_icons.py)")
        failures += 1
    print(f"{len(ICONS)} icons and the simulator's header compared, {failures} differences")
    return 1 if failures else 0


def preview(out: Path) -> None:
    from PIL import Image, ImageDraw

    scale, cell = 8, 16
    names = list(ICONS)
    columns = 8
    lines = (len(names) + columns - 1) // columns
    sheet = Image.new("RGB", (columns * (cell * scale + 8), lines * (cell * scale + 24)), (200, 200, 200))
    draw = ImageDraw.Draw(sheet)
    for i, name in enumerate(names):
        image = image_of(ICONS[name]).convert("RGB").resize((len(ICONS[name][0]) * scale, len(ICONS[name]) * scale), Image.NEAREST)
        x = (i % columns) * (cell * scale + 8) + 4
        y = (i // columns) * (cell * scale + 24) + 4
        sheet.paste(image, (x, y))
        draw.text((x, y + cell * scale + 4), name, fill=(0, 0, 0))
    sheet.save(out)


def main() -> int:
    validate()
    if len(sys.argv) > 1 and sys.argv[1] == "--check":
        return check_all()
    if len(sys.argv) > 2 and sys.argv[1] == "--preview":
        preview(Path(sys.argv[2]))
        return 0
    write_all()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
