#!/usr/bin/env python3
"""Host simulation of the whole application (no Flipper needed).

Every module of law_enforcement_sniffer/ (the shipped sources, unmodified) is compiled against small fake
headers (tests/sim/hdr) that implement Furi threads / mutexes / timers / ticks, a CC1101 with scripted
carriers, a GPS module on the USART, an SD card in a temp directory, a ViewDispatcher (with the real
dispatcher's input-ownership rules), the notification service and a Canvas that renders with
the real u8g2 library and the real Flipper fonts. The icons are the real images/*.png
(converted to the bitmaps that fbt would embed). The scenarios in
tests/sim/scenarios.c drive the app through key presses and check what it tunes, draws, saves
and signals.

Needs a Momentum checkout for lib/u8g2 (the font renderer) and Pillow for the pictures (every icon of images/, embedded the
way fbt embeds them):
    MOMENTUM_DIR=/root/Momentum-Firmware python3 tests/run_simulation.py [asan|tsan|noprobe|all]
SIM_SCENARIO=<name>[,<name>...] runs those scenarios only, in the order of the table at the end of
tests/sim/scenarios.c (names: the strings in that table, e.g. power_cut_recovery). SIM_FRAMES_DIR=<dir> keeps the screen dumps
(frames/*.pbm, 128 x 64 PBM) that the scenarios write, for looking at what the app draws.

asan = AddressSanitizer + UndefinedBehaviorSanitizer, tsan = ThreadSanitizer,
noprobe = the whole app built with -DVP_ENABLE_EXTERNAL_CC1101_PROBE=0
(no probe of the GPIO header at all), running the probes_off scenario.
`all` (the default; `both` is accepted as an alias) runs the three. A full asan or tsan run takes
a few minutes (the scenarios run in real time). Exit code 0 = every check passed and the
sanitizer reported nothing.
"""
from __future__ import annotations

import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SIM = ROOT / "tests" / "sim"
APP = ROOT / "law_enforcement_sniffer"
IMAGES = APP / "images"

SANITIZERS = {
    "asan": ["-fsanitize=address,undefined", "-fno-sanitize-recover=undefined"],
    "tsan": ["-fsanitize=thread"],
    "noprobe": ["-fsanitize=address,undefined", "-fno-sanitize-recover=undefined"],
}
KIND_SCENARIO = {"noprobe": "probes_off"}  # the kinds that exist for one scenario only
WARN = ["-Wall", "-Wextra", "-Wno-format", "-Wno-unused-parameter"]


def run(command: list[str], cwd: Path | None = None) -> None:
    subprocess.run(command, check=True, cwd=cwd)


def build_u8g2(compiler: str, u8g2_dir: Path, out: Path) -> list[Path]:
    objects: list[Path] = []
    for source in sorted(u8g2_dir.glob("*.c")):
        if source.name == "u8g2_glue.c":  # Flipper specific, not needed on the host
            continue
        obj = out / f"u8_{source.stem}.o"
        run([compiler, "-std=gnu11", "-O1", "-w", f"-I{u8g2_dir}", "-c", str(source), "-o", str(obj)])
        objects.append(obj)
    return objects


def icon_source(images: Path, out: Path) -> None:
    """images/*.png -> `const Icon I_<name>` (XBM, LSB first, black pixel = bit set), like fbt's converter. The simulator's Icon
    carries the name of its picture too, so a scenario can tell which icon a frame drew."""
    try:
        from PIL import Image
    except ImportError:
        print("ERROR: Pillow is required to embed the pictures of images/ (pip install pillow)", file=sys.stderr)
        raise SystemExit(2)
    parts = ['#include "sim_api.h"']
    for png in sorted(images.glob("*.png")):
        name = png.stem
        img = Image.open(png).convert("1")
        width, height = img.size
        row_bytes = (width + 7) // 8
        data = bytearray(row_bytes * height)
        for y in range(height):
            for x in range(width):
                if img.getpixel((x, y)) == 0:  # black pixel is drawn
                    data[y * row_bytes + (x // 8)] |= 1 << (x % 8)
        body = ", ".join(str(b) for b in data)
        parts.append(f"static const uint8_t {name}_xbm[{len(data)}] = {{{body}}};")
        parts.append(f'const Icon I_{name} = {{{width}, {height}, {name}_xbm, "{name}"}};')
    out.write_text("\n".join(parts) + "\n", encoding="utf-8")


def app_sources() -> list[Path]:
    return sorted(APP.rglob("*.c"))



def simulate(kind: str, compiler: str, u8g2_dir: Path, u8_objects: list[Path], work: Path) -> int:
    san = SANITIZERS[kind]
    obj = work / f"obj_{kind}"
    obj.mkdir()
    extra = (["-DVP_ENABLE_EXTERNAL_CC1101_PROBE=0"] if kind == "noprobe" else []) + [
        '-DVP_BUILD_STAMP=202609302359',  # a real stamp, so the About screen draws the build in words (its longest month name)
        f'-DSIM_ASSETS_DIR="{APP / "assets"}"',  # what the firmware unpacks from the .fap (the language packs)
    ]
    common = ["-O1", "-g", *WARN]
    app_objects: list[Path] = []
    for source in app_sources():
        target = obj / ("app_" + str(source.relative_to(APP)).replace("/", "_").replace(".c", ".o"))
        run([compiler, "-std=gnu2x", *common, *san, *extra, f"-I{SIM}", f"-I{SIM / 'hdr'}", f"-I{APP}",
             "-include", str(SIM / "sim_prelude.h"), "-c", str(source), "-o", str(target)])
        app_objects.append(target)
    icon_c = work / "icons.c"
    icon_source(IMAGES, icon_c)
    run([compiler, "-std=gnu11", *common, *san, f"-I{SIM / 'hdr'}", "-c", str(icon_c), "-o", str(obj / "icons.o")])
    run([compiler, "-std=gnu11", *common, *san, f"-I{u8g2_dir}", f"-I{SIM}", "-c", str(SIM / "sim_impl.c"), "-o", str(obj / "sim_impl.o")])
    # The scenario driver reads the simulator state without synchronization on purpose, so it
    # is not instrumented by ThreadSanitizer (the application code and the fakes are).
    driver_san = [] if kind == "tsan" else san
    run([compiler, "-std=gnu11", *common, "-Wno-misleading-indentation", *driver_san, *extra, f"-I{SIM}",
         f"-I{APP}", "-c", str(SIM / "scenarios.c"), "-o", str(obj / "scenarios.o")])
    exe = work / f"simrun_{kind}"
    run([compiler, *san, "-o", str(exe), *map(str, app_objects), str(obj / "icons.o"),
         str(obj / "sim_impl.o"), str(obj / "scenarios.o"), *map(str, u8_objects), "-lpthread", "-lm"])
    print(f"== running {kind} simulation ==", flush=True)
    only = KIND_SCENARIO.get(kind, os.environ.get("SIM_SCENARIO", ""))
    names = [name for name in only.replace(",", " ").split() if name]
    # the scenario melody_pack copies the owner's Police Sound Pack (a part of the project) into sounds/: the default is the project's own folder
    env = dict(os.environ)
    env.setdefault("SIM_PACK_DIR", str(ROOT / "ghid" / "Police_Sound_Pack_Complet"))
    # Every run has a simulated card of its own, in RAM when there is some: two runs at the same time would write over each other's files.
    memory = Path("/dev/shm")
    with tempfile.TemporaryDirectory(prefix="vine-sim-card-", dir=memory if os.access(memory, os.W_OK) else None) as card:
        env.setdefault("SIM_SD_BASE", card)
        result = subprocess.run([str(exe), *names], cwd=work, check=False, env=env)
    print(f"== {kind}: exit code {result.returncode} ==", flush=True)
    keep = os.environ.get("SIM_FRAMES_DIR")
    if keep and (work / "frames").is_dir():
        shutil.copytree(work / "frames", Path(keep) / kind, dirs_exist_ok=True)
    return result.returncode


def main() -> int:
    which = sys.argv[1] if len(sys.argv) > 1 else "all"
    if which == "both":
        which = "all"
    if which not in ("asan", "tsan", "noprobe", "all"):
        print("usage: run_simulation.py [asan|tsan|noprobe|all]", file=sys.stderr)
        return 2
    momentum = os.environ.get("MOMENTUM_DIR")
    if not momentum or not (Path(momentum) / "lib" / "u8g2").is_dir():
        print("ERROR: set MOMENTUM_DIR to a Momentum checkout (it provides lib/u8g2)", file=sys.stderr)
        return 2
    compiler = os.environ.get("CC") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        print("ERROR: gcc or clang is required", file=sys.stderr)
        return 2

    u8g2_dir = Path(momentum) / "lib" / "u8g2"
    kinds = ["asan", "tsan", "noprobe"] if which == "all" else [which]
    with tempfile.TemporaryDirectory(prefix="vine-sim-") as tmp:
        work = Path(tmp)
        u8_dir = work / "u8g2_obj"
        u8_dir.mkdir()
        u8_objects = build_u8g2(compiler, u8g2_dir, u8_dir)
        failed = 0
        for kind in kinds:
            if simulate(kind, compiler, u8g2_dir, u8_objects, work) != 0:
                failed += 1
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
