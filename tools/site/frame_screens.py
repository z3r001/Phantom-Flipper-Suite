#!/usr/bin/env python3
"""Draws the framed screens of the site, docs/media/screen_*_framed.webp, from the frames the manual uses.

    python3 tools/site/frame_screens.py

The frames are what the app itself draws, 128x64 dots, taken from the simulator by
tetra-sniffer/tools/manual/manual.py --screens. frame_blank.png is the display switched off: its soft gloss is
in the picture, so a lit dot is only the orange below that gloss. Needs Pillow with WebP.
"""
from __future__ import annotations

from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
FRAMES = REPO / "tetra-sniffer" / "tools" / "manual" / "screens"
MEDIA = REPO / "docs" / "media"

DOT = 8  # one dot of the Flipper, in pixels
LEFT, TOP = 188, 174  # where the first dot lies on frame_blank.png
LIT, SEAM = (255, 140, 41), (219, 120, 35)  # the orange, and the darker second line of every dot

# frame of the manual -> picture of the site; the first four Romanian names are older than the English pictures and stay,
# because other sites link to them
PICTURES = {
    "first_ro": "screen_01_calibration_full_framed",
    "first_en": "screen_01_calibration_full_en_framed",
    "radar_ro": "screen_02_radar_tetra_framed",
    "radar_en": "screen_02_radar_tetra_en_framed",
    "set_mode_ro": "screen_04_settings_disclaimer_mode_framed",
    "set_mode_en": "screen_04_settings_disclaimer_mode_en_framed",
    "set_sound_ro": "screen_08_settings_sound_framed",
    "set_sound_en": "screen_08_settings_sound_en_framed",
    "keys_short_en": "screen_09_buttons_short_en_framed",
    "keys_short_ro": "screen_09_buttons_short_ro_framed",
    "keys_long_en": "screen_10_buttons_long_en_framed",
    "keys_long_ro": "screen_10_buttons_long_ro_framed",
    "hit_en": "screen_11_detection_en_framed",
    "hit_ro": "screen_11_detection_ro_framed",
    "report_en": "screen_12_report_en_framed",
    "report_ro": "screen_12_report_ro_framed",
}


# the pages show the .webp; a .png is kept only where the README shows it or where another site may link to it
AS_PNG = ("first_en", "radar_en", "keys_short_en", "keys_long_en", "report_en", "first_ro", "radar_ro", "set_mode_ro", "set_sound_ro")


def framed(frame: Image.Image) -> Image.Image:
    dots = frame.convert("L")
    assert dots.size == (128, 64), "a frame of the Flipper is 128x64, not %dx%d" % dots.size
    picture = Image.open(HERE / "frame_blank.png").convert("RGBA")
    pixels = picture.load()
    right, bottom = LEFT + 128 * DOT, TOP + 64 * DOT
    for y in range(TOP + 1, bottom - 1):  # the outermost pixel all round belongs to the bezel
        orange = SEAM if (y - TOP) % DOT == 1 else LIT
        for x in range(LEFT + 1, right - 1):
            if dots.getpixel(((x - LEFT) // DOT, (y - TOP) // DOT)) >= 128:
                continue  # paper is dark on this display, ink is lit
            gloss = pixels[x, y][:3]
            pixels[x, y] = tuple(int(c + (255 - c) * g / 255 + 0.5) for c, g in zip(orange, gloss)) + (255,)
    return picture


def main() -> None:
    for frame, name in PICTURES.items():
        picture = framed(Image.open(FRAMES / (frame + ".png")))
        if frame in AS_PNG:
            picture.save(MEDIA / (name + ".png"), compress_level=9)
        picture.resize((760, 467), Image.LANCZOS).save(MEDIA / (name + ".webp"), quality=82, method=6)
        print(name)


if __name__ == "__main__":
    main()
