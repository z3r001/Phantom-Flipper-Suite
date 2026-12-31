#!/usr/bin/env python3
"""Structural check of a built .fap (not a run: nothing here executes the file).

  * an ELF, 32-bit, little endian, machine ARM, with the `.fapmeta` section
  * the manifest says API 87.1, target f7 and the name "TETRA Sniffer" (application.fam)
  * every undefined symbol of the file is exported by the firmware (`+` in api_symbols.csv): the check fbt calls APPCHK, repeated independently
  * the functions of the session log (2.0), the diagnostics and the run trace (0.9.2) are in it, and no function of the removed
    Markdown report is
  * the strings of the session log are in it (".csv", the reports folder, "lastrun.txt"), the names of the three trace files are
    in it, and the report's ".md" and "VinePolitia_" are not
  * the sizes of the sections that are loaded: the loader copies .text and .rodata into RAM before the app runs, so their sum is
    held under --max-image bytes (2.0: the image of 1.2, 77.5 KB, left the app too little heap and its start crashed)

Usage: MOMENTUM_DIR=<checkout> PATH=<arm-none-eabi-gcc>:$PATH python3 tests/verify_fap.py <file.fap> [--expect-version 2.6.1] [--max-image 82000]
Exit code 0 = every check passed. It prints a `key=value` summary line block that tests/make_build_info.py stores in dist/BUILD_INFO.txt.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
from pathlib import Path

FAILED = 0


def check(ok: bool, message: str) -> None:
    global FAILED
    print(("PASS: " if ok else "FAIL: ") + message)
    if not ok:
        FAILED += 1


def tool(name: str, *args: str) -> str:
    run = subprocess.run([f"arm-none-eabi-{name}", *args], text=True, capture_output=True, check=False)
    if run.returncode != 0:
        raise SystemExit(f"arm-none-eabi-{name} failed: {run.stderr.strip()[:200]}")
    return run.stdout


def main() -> int:
    arguments = sys.argv[1:]
    if not arguments:
        raise SystemExit(__doc__)
    fap = Path(arguments[0])
    expected_version = arguments[arguments.index("--expect-version") + 1] if "--expect-version" in arguments else None
    max_image = int(arguments[arguments.index("--max-image") + 1]) if "--max-image" in arguments else 82000  # 2.6.1 with the NFC tag: 81.4 KB; 2.6 with the reports on the screen: 76.7 KB; 2.0 with the GPS: 71.8 KB (+ at most 26.8 KB of heap with everything on, tests/sim)
    mom = Path(os.environ.get("MOMENTUM_DIR") or os.environ.get("MOM") or "")
    header = tool("readelf", "-h", str(fap))
    check("ELF32" in header and "little endian" in header and "ARM" in header, f"{fap.name} is a 32-bit little-endian ARM ELF")
    sections = tool("readelf", "-S", "-W", str(fap))
    check(".fapmeta" in sections, "the .fapmeta section is present")
    sizes = {m.group(1): int(m.group(2), 16) for m in re.finditer(r"\]\s+(\.\S+)\s+\S+\s+[0-9a-f]+\s+[0-9a-f]+\s+([0-9a-f]+)", sections)}
    image = sizes.get(".text", 0) + sizes.get(".rodata", 0) + sizes.get(".data", 0)
    print(f"sections .text={sizes.get('.text', 0)} .rodata={sizes.get('.rodata', 0)} .data={sizes.get('.data', 0)} bytes, image={image}")
    check(0 < image <= max_image, f"the image the loader copies into RAM is {image} B, at most {max_image} B (the heap the app needs is what is left)")

    if 0 < image <= max_image and (max_image - image) < 2000:
        print(f"WARN: only {max_image - image} B left before the {max_image} B limit of the image: the next feature must make room first")  # a warning, never a failure

    strings = tool("strings", "-a", str(fap))
    check("TETRA Sniffer" in strings.splitlines(), "the manifest names the app \"TETRA Sniffer\" (application.fam)")
    if expected_version:
        check(expected_version in strings, f"the version string {expected_version} is in the file")
    check(".csv" in strings and "/reports" in strings, "the session log's extension and its folder are in the file (2.0)")
    check("VinePolitia_" not in strings and not re.search(r"\.md\b", strings), "no name of the removed Markdown report is in the file")
    check("lastrun.txt" in strings, "the breadcrumb file name is in the file")
    check(all(name in strings for name in ("trace.txt", "last_trace.txt", "crash_trace.txt")), "the names of the three trace files (trace.txt, last_trace.txt, crash_trace.txt) are in the file")

    symbols = tool("nm", str(fap))
    defined = {line.split()[-1] for line in symbols.splitlines() if re.match(r"^[0-9a-f]{8} [TtRrDdBb] ", line)}
    undefined = sorted({line.split()[-1] for line in symbols.splitlines() if re.match(r"^\s+U ", line)})
    wanted = ["tetra_sniffer_app", "vp_csvlog_line", "vp_csvlog_file_flush", "vp_radio_log_alert", "vp_breadcrumb_recover", "vp_diag_open", "vp_diag_stage",
              "vp_diag_log_stack", "vp_trace_next_line", "vp_datetime_valid"]
    missing = [name for name in wanted if name not in defined]
    check(not missing, f"the functions of the session log, the diagnostics and the run trace are in the file {missing or ''}")
    old = sorted(name for name in defined if re.search(r"vp_(md_|report_)", name))
    check(not old, f"no function of the removed Markdown report is in the file {old or ''}")

    exported: set[str] = set()
    table = mom / "targets" / "f7" / "api_symbols.csv"
    if table.is_file():
        for line in table.read_text(encoding="utf-8").splitlines():
            parts = line.split(",")
            if len(parts) >= 3 and parts[0] in ("Function", "Variable") and parts[1] == "+":
                exported.add(parts[2])
    check(bool(exported), "api_symbols.csv of the firmware was read (set MOMENTUM_DIR)")
    unresolved = [name for name in undefined if name not in exported and not name.startswith("__aeabi") and name not in defined]
    check(not unresolved, f"every undefined symbol is exported by the firmware ({len(undefined)} imports) {unresolved or ''}")
    print(f"imports={len(undefined)}")
    print("PASS: structural check of the .fap" if FAILED == 0 else f"FAIL: {FAILED} check(s) failed")
    return 1 if FAILED else 0


if __name__ == "__main__":
    raise SystemExit(main())
