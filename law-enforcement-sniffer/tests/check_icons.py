#!/usr/bin/env python3
"""Checks the pictures of the app (law_enforcement_sniffer/images/*.png and the app icon) and their use in the code.

What can go wrong with a picture is not a compile error until the very last moment (fbt converts every PNG of images/ into
`const Icon I_<name>` while it builds), or not an error at all (a grey pixel is rounded, a picture that nothing draws stays in the
package for ever). This checker fails when:

  * a PNG is not a pure 1-bit image (fbt's converter wants black and white; a grey, an alpha channel or a palette is rounded in a way
    nobody looked at), is empty or solid, or is larger than the screen (128 x 64);
  * the app icon (`fap_icon` of application.fam) is not 10 x 10 and 1-bit (the launcher draws exactly that size);
  * an icon the code draws (`I_<name>`) has no picture in images/, or a picture of images/ is drawn by no code (a dead asset);
  * the pictures drifted from their source: tools/make_icons.py --check rebuilds every picture it draws (and the simulator's icon
    header) from the pixel art in that file and compares pixel by pixel (2.0: every picture of images/ is drawn there).

Usage (repository root):  python3 -I tests/check_icons.py
Exit code 0 = everything agrees. Pillow is needed (the same as for the simulator).
"""
from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "law_enforcement_sniffer"
failures: list[str] = []
checks = 0


def check(condition: bool, message: str) -> None:
    global checks
    checks += 1
    if not condition:
        failures.append(message)


def strip_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", " ", text)


def main() -> int:
    try:
        from PIL import Image
    except ImportError:
        print("ERROR: Pillow is required (pip install pillow)", file=sys.stderr)
        return 2

    pictures = sorted((APP / "images").glob("*.png"))
    check(len(pictures) > 0, "law_enforcement_sniffer/images/ holds no picture")
    names = [path.stem for path in pictures]
    check(len(names) == len(set(names)) and all(re.fullmatch(r"[a-z][a-z0-9_]*", name) for name in names),
          "the pictures of images/ must have unique names of lowercase letters, digits and underscores (they become I_<name>)")

    for path in pictures:
        with Image.open(path) as image:
            image.load()
            width, height = image.size
            mode = image.mode
            black = image.convert("1").histogram()[0]  # the black pixels of a 1-bit image
        check(mode == "1", f"images/{path.name} is mode '{mode}', not a pure 1-bit image")
        check(0 < width <= 128 and 0 < height <= 64, f"images/{path.name} is {width} x {height}: outside 1 .. 128 x 1 .. 64")
        check(0 < black < width * height, f"images/{path.name} is blank or solid ({black} black pixels of {width * height})")

    fam = (APP / "application.fam").read_text(encoding="utf-8")
    icon_name = re.search(r'fap_icon="([^"]+)"', fam)
    check(icon_name is not None and (APP / icon_name.group(1)).is_file(), "the app icon named by fap_icon is missing")
    if icon_name and (APP / icon_name.group(1)).is_file():
        with Image.open(APP / icon_name.group(1)) as icon:
            icon.load()
            check(icon.size == (10, 10) and icon.mode == "1", f"the app icon is {icon.size} mode '{icon.mode}', the launcher wants 10 x 10 pure 1-bit")

    used: set[str] = set()
    for path in sorted(APP.rglob("*.[ch]")):
        used |= set(re.findall(r"\bI_([a-z][a-z0-9_]*)\b", strip_comments(path.read_text(encoding="utf-8"))))
    missing = sorted(used - set(names))
    dead = sorted(set(names) - used)
    check(not missing, f"the code draws icons that have no picture in images/: {missing}")
    check(not dead, f"pictures of images/ that no code draws (dead assets): {dead}")

    source = subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "make_icons.py"), "--check"], cwd=ROOT, capture_output=True, text=True, check=False)
    check(source.returncode == 0, "tools/make_icons.py --check: the pictures or the simulator's icon header drifted from their source: " + (source.stdout + source.stderr).strip()[-300:])

    for failure in failures:
        print("FAIL:", failure)
    print(f"{len(pictures)} pictures, {len(used)} icons drawn")
    print(f"{checks} checks, {len(failures)} failures")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
