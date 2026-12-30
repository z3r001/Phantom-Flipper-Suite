#!/usr/bin/env python3
"""Checks the module architecture of tetra_sniffer/ (layers, include graph, exports, size).

Layer = directory:   core (0)  <  platform (1)  <  workers (2)  <  ui (3)  <  app (4)  <  entry
A file may include its own layer and the layers BELOW it, never above. Two further rules:
  * core/ includes nothing but core/ and the C library (it is compiled on the host without Furi)
  * workers/ may not include workers/ siblings, except the radio worker -> its calibration run and its file work
  * ui/ may not include ui/ siblings, except the pairs of UI_SIBLINGS_ALLOWED: a view and the module that draws its picture
    (1.2: radar -> radar_draw, settings -> settings_draw), the two picture modules and the 1-bit controls they are drawn with
    (-> widgets), and a view that opens another one (radar -> settings, settings -> about, settings -> freq_edit)
  * the header fbt generates from images/ (tetra_sniffer_icons.h) is included only by the ui/ files that draw pictures
and these are checked on the text:
  * every header has `#pragma once` and compiles on its own (core headers without any Furi header)
  * every non-static function is named vp_* (the entry point tetra_sniffer_app is the one exception),
    is declared in the header of its own module and is used somewhere else (or by the unit tests)
  * layers keep out of each other's APIs: no GUI call below ui/, no HAL / storage call in ui/
  * no source file is longer than MAX_LINES (the point of the split)
Exit code 0 = every rule holds. Needs python3 and gcc or clang (for the header compile check).
"""
from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "tetra_sniffer"
TESTS = ROOT / "tests"
LAYER = {"core": 0, "platform": 1, "workers": 2, "ui": 3, "app": 4, ".": 5}
MAX_LINES = 400
ENTRY_POINT = "tetra_sniffer_app"
LIBC = {
    "stdint.h", "stdbool.h", "stddef.h", "string.h", "stdlib.h", "stdio.h", "math.h", "limits.h", "inttypes.h",
}
GENERATED = {"tetra_sniffer_icons.h"}  # written by fbt from images/ (declares I_splash and, since 1.2, every icon I_<name>)
GENERATED_USERS = {  # the files that draw the app's pictures
    "ui/vp_view_splash.c",  # the splash picture
    "ui/vp_view_about.c",  # the emblem of the About screen
    "ui/vp_widgets.c",  # the glyphs of the controls (tags, digits, the unit dBm)
    "ui/vp_settings_draw.c",  # the icons of the settings rows and the glyphs of the buttons
    "ui/vp_radar_draw.c",  # the tags of the radar's counters and of the LAST bar
}
UI_SIBLINGS_ALLOWED = {
    ("ui/vp_view_radar.c", "ui/vp_view_settings.h"),  # opening the settings screen
    ("ui/vp_view_radar.c", "ui/vp_radar_draw.h"),  # the picture of the radar view
    ("ui/vp_view_settings.c", "ui/vp_view_about.h"),  # the About row opens the About view
    ("ui/vp_view_settings.c", "ui/vp_view_freq_edit.h"),  # Custom Start / End open the frequency editor
    ("ui/vp_view_settings.c", "ui/vp_settings_reset.h"),  # Reset Settings
    ("ui/vp_view_settings.c", "ui/vp_settings_files.h"),  # the file browser of the CSV and WAV rows
    ("ui/vp_view_settings.c", "ui/vp_settings_draw.h"),  # the picture of the settings view
    ("ui/vp_view_settings.c", "ui/vp_settings_page.h"),  # the texts that open under a row (About, a report)
    ("ui/vp_settings_page.h", "ui/vp_settings_draw.h"),  # they hang on the model of the settings
    ("ui/vp_settings_draw.c", "ui/vp_widgets.h"),  # the controls of the settings rows
    ("ui/vp_radar_draw.c", "ui/vp_widgets.h"),  # the counters and the tags of the radar
}
WORKER_SIBLINGS_ALLOWED = {
    ("workers/vp_radio_worker.c", "workers/vp_calibration.h"),  # the calibration runs on the radio worker thread, it is part of that worker
    ("workers/vp_radio_worker.c", "workers/vp_radio_files.h"),  # its file work (the uplink list), the same thread
    ("workers/vp_radio_worker.c", "workers/vp_radio_log.h"),  # the session log it writes, the same thread
    ("workers/vp_radio_worker.c", "workers/vp_radio_tx.h"),  # one transmission = one alert: the tracker's verdicts, the same thread
    ("workers/vp_radio_tx.c", "workers/vp_radio_log.h"),  # the "Alert" / "Still active" / "Activity ended" lines of the session log, the same thread
    ("workers/vp_calibration.c", "workers/vp_radio_log.h"),  # the calibration writes its floors and stations in the session log
}
GUI_CALLS = re.compile(r"\b(view_\w+|canvas_\w+|gui_\w+|variable_item\w*|view_dispatcher_\w+)\s*\(")
HAL_CALLS = re.compile(r"\b(furi_hal_\w+|storage_\w+|furi_thread_\w+)\s*\(")

failures: list[str] = []


def check(condition: bool, message: str) -> None:
    if condition:
        print(f"PASS: {message}")
    else:
        failures.append(message)
        print(f"FAIL: {message}", file=sys.stderr)


def strip(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    text = re.sub(r"//[^\n]*", "", text)
    text = re.sub(r"'(\\.|[^'\\])'", "''", text)  # character literals ('"' would otherwise open a string)
    return re.sub(r'"(\\.|[^"\\])*"', '""', text)


files = {str(p.relative_to(APP)): p.read_text(encoding="utf-8") for p in sorted(APP.rglob("*")) if p.suffix in (".c", ".h")}


def layer_of(name: str) -> int:
    return LAYER[name.split("/")[0] if "/" in name else "."]


def includes(name: str) -> list[tuple[str, str]]:
    """(kind, header) for every #include: kind 'project' ("dir/file.h") or 'system' (<...>)."""
    out = []
    for kind, header in re.findall(r'^\s*#include\s+([<"])([^>"]+)[>"]', files[name], flags=re.M):
        out.append(("system" if kind == "<" else "project", header))
    return out


def main() -> int:
    # ---- layers and include graph -----------------------------------------------------
    graph: dict[str, set[str]] = {}
    for name in files:
        graph[name] = set()
        for kind, header in includes(name):
            if kind == "system":
                if layer_of(name) == 0:
                    check(header in LIBC, f"{name}: core includes only the C library (<{header}>)")
                continue
            if header in GENERATED:
                check(name in GENERATED_USERS, f"{name}: includes the generated {header} (only the ui files that draw pictures may)")
                continue
            check(header in files, f"{name}: #include \"{header}\" exists")
            if header not in files:
                continue
            graph[name].add(header)
            if header[:-2] == name[:-2]:  # a module's own header
                continue
            mine, theirs = layer_of(name), layer_of(header)
            same_dir = name.split("/")[0] == header.split("/")[0]
            if same_dir and mine == LAYER["ui"]:
                check((name, header) in UI_SIBLINGS_ALLOWED, f"{name} -> {header}: a ui sibling include listed in UI_SIBLINGS_ALLOWED")
            elif same_dir and mine == LAYER["workers"]:
                check((name, header) in WORKER_SIBLINGS_ALLOWED, f"{name} -> {header}: workers do not include each other, except the radio worker -> its calibration and file work")
            else:
                check(theirs <= mine, f"{name} -> {header}: includes the same layer or below ({mine} -> {theirs})")
    # acyclic at file level
    state: dict[str, int] = {}

    def visit(node: str, trail: list[str]) -> None:
        if state.get(node) == 2:
            return
        if state.get(node) == 1:
            check(False, "include cycle: " + " -> ".join(trail + [node]))
            return
        state[node] = 1
        for nxt in sorted(graph[node]):
            visit(nxt, trail + [node])
        state[node] = 2

    for name in files:
        visit(name, [])
    check(all(v == 2 for v in state.values()), "the include graph has no cycle")

    # ---- headers ----------------------------------------------------------------------
    for name, text in files.items():
        if name.endswith(".h"):
            check("#pragma once" in text, f"{name}: has #pragma once")
    compiler = os.environ.get("CC") or shutil.which("gcc") or shutil.which("clang")
    check(compiler is not None, "a C compiler is available for the header self-containment check")
    if compiler:
        with tempfile.TemporaryDirectory(prefix="vine-hdr-") as tmp:
            for name in sorted(n for n in files if n.endswith(".h")):
                unit = Path(tmp) / "unit.c"
                unit.write_text(f'#include "{name}"\n', encoding="utf-8")
                core = name.startswith("core/")
                command = [compiler, "-std=gnu2x", "-fsyntax-only", "-Wall", "-Wextra", "-Werror", f"-I{APP}"]
                if not core:  # headers above core use Furi types: build them against the simulator's stand-ins
                    command += [f"-I{TESTS / 'sim' / 'hdr'}"]
                result = subprocess.run(command + [str(unit)], capture_output=True, text=True)
                check(result.returncode == 0, f"{name}: compiles on its own{'' if not core else ' (no Furi header on the include path)'}")
                if result.returncode != 0:
                    print(result.stderr, file=sys.stderr)

    # ---- exports: vp_ prefix, declared in the module header, used elsewhere -----------------
    definition = re.compile(r"^(?!static\b)(?:const\s+)?[A-Za-z_][\w\s\*]*?\b([A-Za-z_]\w*)\s*\([^;{]*\)\s*\{", re.M)
    exported: dict[str, str] = {}
    for name, text in files.items():
        if name.endswith(".c"):
            for fn in definition.findall(strip(text)):
                if fn in ("if", "for", "while", "switch"):
                    continue
                exported[fn] = name
    check(ENTRY_POINT in exported and exported[ENTRY_POINT] == "tetra_sniffer.c", f"{ENTRY_POINT} lives in tetra_sniffer.c")
    for fn, name in sorted(exported.items()):
        if fn == ENTRY_POINT:
            continue
        check(fn.startswith("vp_"), f"{name}: exported {fn}() has the vp_ prefix")
        header = name[:-2] + ".h"
        if header not in files and name == "workers/vp_radio_worker.c":
            header = "workers/vp_radio_worker.h"
        check(header in files and re.search(rf"\b{fn}\s*\(", strip(files[header])) is not None,
              f"{fn}() is declared in {header}")
    # a function declared in a header must have a definition
    for name, text in files.items():
        if not name.endswith(".h"):
            continue
        for fn in re.findall(r"^[A-Za-z_][\w\s\*]*?\b(vp_\w+)\s*\([^;{]*\)\s*;", strip(text), flags=re.M):
            check(fn in exported, f"{name}: declared {fn}() has a definition")
    # no dead exports: used in another source file, or by the unit tests / probes
    test_text = "\n".join(p.read_text(encoding="utf-8") for p in [*TESTS.glob("*.c"), *TESTS.glob("*.inc")])
    for fn, name in sorted(exported.items()):
        if fn == ENTRY_POINT:
            continue
        users = [n for n, t in files.items() if n != name and re.search(rf"\b{fn}\b", strip(t)) and not (n.endswith(".h") and n[:-2] + ".c" == name)]
        # a function called through a macro of its own header (VP_STAGE -> vp_diag_stage) is used where the macro is used
        own_header = files.get(name[:-2] + ".h", "")
        for macro in re.findall(rf"^#define\s+(\w+)\([^)]*\)\s+{fn}\(", own_header, flags=re.M):
            users += [n for n, t in files.items() if n != name[:-2] + ".h" and re.search(rf"\b{macro}\(", strip(t))]
        used_in_own_file = len(re.findall(rf"\b{fn}\s*\(", strip(files[name]))) > 1
        in_tests = re.search(rf"\b{fn}\b", test_text) is not None
        where = ", ".join(users[:2]) if users else ("the unit tests" if in_tests else "its own file")
        check(bool(users) or in_tests or used_in_own_file, f"{fn}() is used (by {where})")

    # ---- layers keep out of each other's APIs ---------------------------------------------
    for name, text in files.items():
        if not name.endswith(".c"):
            continue
        body = strip(text)
        top = name.split("/")[0]
        if top in ("platform", "workers", "core"):
            hits = sorted(set(m.group(1) for m in GUI_CALLS.finditer(body)))
            check(not hits, f"{name}: no GUI call below the ui layer{' (' + ', '.join(hits) + ')' if hits else ''}")
        if top == "ui":
            hits = sorted(set(m.group(1) for m in HAL_CALLS.finditer(body)))
            check(not hits, f"{name}: no HAL / storage / thread call in a view{' (' + ', '.join(hits) + ')' if hits else ''}")
        if top == "core":
            check(re.search(r"\b(furi_\w+|FURI_\w+|notification_\w+|malloc|free)\b", body) is None,
                  f"{name}: core code uses no Furi API and no heap")

    # ---- size --------------------------------------------------------------------------------
    for name, text in files.items():
        if name.endswith(".c"):
            lines = text.count("\n")
            check(lines <= MAX_LINES, f"{name}: {lines} lines (limit {MAX_LINES})")
    entry = strip(files["tetra_sniffer.c"])
    check(len(re.findall(r"\)\s*\{", entry)) == 1, "tetra_sniffer.c contains the entry point only")

    print(f"{len(files)} files, {sum(len(v) for v in graph.values())} project includes")
    if failures:
        print(f"FAIL: {len(failures)} architecture rule(s) broken", file=sys.stderr)
        return 1
    print("PASS: all architecture checks")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
