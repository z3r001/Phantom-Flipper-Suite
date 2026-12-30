#!/usr/bin/env python3
"""Films the app for the front page: docs/media/les_film_en.gif.

    python3 tools/site/film_screens.py [--font FILE]      (needs MOMENTUM_DIR, two minutes)

The frames are what the app itself draws. The simulator runs it, tools/manual/film.inc presses the keys, and every tenth of a second is
kept; only the calibration is shown faster than it is. The display and its dots are the ones of frame_screens.py. Needs Pillow and numpy.
"""
from __future__ import annotations

import argparse
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path[:0] = [str(HERE), str(REPO / "law-enforcement-sniffer" / "tools" / "manual")]
import frame_screens  # noqa: E402
import manual  # noqa: E402

TARGET = REPO / "docs" / "media" / "les_film_en.gif"
WIDTH, HEIGHT, CAPTION = 760, 467, 58
FONT = "/usr/share/fonts/opentype/inter/Inter-SemiBold.otf"
SCENES = {
    "press": "First start: what a press does",
    "hold": "... and what holding does",
    "calibration": "It measures the noise and looks for base stations",
    "radar": "The radar goes round its channels",
    "alert": "A handset keys up next to you",
    "older": "Left: what was heard before",
    "settings": "OK, held: the settings",
}


def displayed(frame: Image.Image, blank: np.ndarray) -> Image.Image:
    """The same picture as frame_screens.framed(), computed at once instead of dot by dot."""
    dot, left, top = frame_screens.DOT, frame_screens.LEFT, frame_screens.TOP
    ink = np.kron(np.asarray(frame.convert("L")) < 128, np.ones((dot, dot), dtype=bool))
    ink[0, :] = ink[-1, :] = ink[:, 0] = ink[:, -1] = False
    orange = np.empty((*ink.shape, 3))
    orange[:] = frame_screens.LIT
    orange[1::dot] = frame_screens.SEAM
    picture = blank.copy()
    part = picture[top : top + ink.shape[0], left : left + ink.shape[1], :3]
    part[ink] = (orange + (255 - orange) * part / 255 + 0.5).astype(np.uint8)[ink]
    return Image.fromarray(picture)


def main() -> None:
    options = argparse.ArgumentParser(description="Films the app for the front page.")
    options.add_argument("--font", default=FONT, help="the font of the captions")
    font = ImageFont.truetype(options.parse_args().font, 25)
    blank = np.asarray(Image.open(HERE / "frame_blank.png").convert("RGBA"))
    pictures: list[Image.Image] = []
    times: list[int] = []
    with tempfile.TemporaryDirectory(prefix="film-") as folder:
        last = None
        for path in [f for f in manual.run_walk(("film",), ("screens.inc", "film.inc"), Path(folder)) if f.name.startswith("film_")]:
            now = (path.stem.split("_", 2)[2], path.read_bytes())
            if now == last:
                times[-1] += 100
                continue
            last = now
            canvas = Image.new("RGB", (WIDTH, HEIGHT + CAPTION), "black")
            shown = displayed(Image.open(path), blank).resize((WIDTH, HEIGHT), Image.LANCZOS)
            canvas.paste(shown, (0, 0), shown)
            ImageDraw.Draw(canvas).text((WIDTH // 2, HEIGHT + CAPTION // 2 - 4), SCENES[now[0]], font=font, fill=(236, 240, 245), anchor="mm")
            pictures.append(canvas)
            times.append(100)
    # one palette for the whole film: the colours of the display do not flicker from frame to frame
    sample = Image.new("RGB", (WIDTH * 4, HEIGHT + CAPTION))
    for i in range(4):
        sample.paste(pictures[i * (len(pictures) - 1) // 3], (i * WIDTH, 0))
    palette = sample.quantize(colors=64, method=Image.Quantize.MEDIANCUT)
    small = [p.quantize(palette=palette, dither=Image.Dither.NONE) for p in pictures]
    small[0].save(TARGET, save_all=True, append_images=small[1:], duration=times, loop=0, optimize=False, disposal=1)
    print("%s: %d pictures, %.1f s, %d KB" % (TARGET.name, len(small), sum(times) / 1000, TARGET.stat().st_size // 1024))


if __name__ == "__main__":
    main()
