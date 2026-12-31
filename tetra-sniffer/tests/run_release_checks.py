#!/usr/bin/env python3
"""Runs every check of the release one after the other and keeps the logs in dist/verification/.

Every log starts with `TREE <source tree digest>` (the SHA-256 of dist/SOURCES.sha256) and ends with `EXIT <code>`; tests/fill_doc_tokens.py
takes every number of the documents from these logs and refuses a log whose digest is not the one of the tree in front of it, so a number
can never come from an older version of the sources. The steps run strictly one at a time: the simulation runs in real time and a
compile in parallel makes it flaky.

Order of a release (the documents quote the logs, and the Knowledge Base blocks check the finished documents):
    freeze_sources.py -> run_release_checks.py --skip kb -> build the .fap (dist/BUILD_INFO.txt) -> fill_doc_tokens.py ->
    run_release_checks.py --only kb -> check_docs.py

Usage (repository root):
    MOMENTUM_DIR=/path/to/Momentum-Firmware PATH=<arm-none-eabi-gcc>/bin:$PATH python3 -I tests/run_release_checks.py [--only a,b] [--skip a,b] [--list]
Exit code 0 = every step exited 0.
"""
from __future__ import annotations

import hashlib
import os
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOGS = ROOT / "dist" / "verification"
PY = [sys.executable, "-I"]

# name, extra environment, arguments after `python3 -I`
STEPS: list[tuple[str, dict[str, str], list[str]]] = [
    ("logic", {}, ["tests/run_logic_tests.py"]),
    ("arch", {}, ["tests/check_architecture.py"]),
    ("contracts", {}, ["tests/check_source_contracts.py"]),
    ("api", {}, ["tests/check_api_symbols.py"]),
    ("apiself", {}, ["tests/check_api_symbols.py", "--self-test"]),
    ("cc1101", {}, ["tests/check_cc1101_constants.py"]),
    ("fw_facts", {}, ["tests/check_firmware_facts.py"]),
    ("icons", {}, ["tests/check_icons.py"]),
    ("decode_fault", {}, ["tests/decode_fault.py", "--self-test"]),
    ("stack", {}, ["tests/check_stack_frames.py"]),
    ("static", {}, ["tests/run_static_analysis.py"]),
    ("melody_files", {}, ["tests/check_melody_files.py"]),
    ("report_page", {}, ["tests/check_report_page.py"]),
    ("custom_sound", {"SIM_SCENARIO": "melody_example_fallback melody_custom melody_missing"}, ["tests/run_simulation.py", "asan"]),
    ("sim_asan", {}, ["tests/run_simulation.py", "asan"]),
    ("sim_tsan", {}, ["tests/run_simulation.py", "tsan"]),
    ("sim_noprobe", {}, ["tests/run_simulation.py", "noprobe"]),
    ("sim_ext_pa4", {"SIM_EXT": "pa4"}, ["tests/run_simulation.py", "asan"]),
    ("sim_ext_pc3", {"SIM_EXT": "pc3"}, ["tests/run_simulation.py", "asan"]),
    ("mut_fast", {}, ["tests/run_mutation_controls.py", "fast"]),
    ("mut_sim", {}, ["tests/run_mutation_controls.py", "sim"]),
    ("kb", {}, ["tests/run_kb_checks.py"]),
]


def tree_digest() -> str:
    listing = ROOT / "dist" / "SOURCES.sha256"
    files = sorted((p for p in (ROOT / "tetra_sniffer").rglob("*") if p.is_file()), key=lambda p: p.relative_to(ROOT).as_posix())
    expected = "".join("%s  %s\n" % (hashlib.sha256(p.read_bytes()).hexdigest(), p.relative_to(ROOT).as_posix()) for p in files)
    if not listing.is_file() or listing.read_text(encoding="utf-8") != expected:
        raise SystemExit("dist/SOURCES.sha256 is missing or does not match tetra_sniffer/: run python3 tests/freeze_sources.py first")
    return hashlib.sha256(listing.read_bytes()).hexdigest()


def main() -> int:
    args = sys.argv[1:]
    only = set(args[args.index("--only") + 1].split(",")) if "--only" in args else None
    skip = set(args[args.index("--skip") + 1].split(",")) if "--skip" in args else set()
    names = [name for name, _, _ in STEPS]
    if "--list" in args:
        print("\n".join(names))
        return 0
    for wanted in (only or set()) | skip:
        if wanted not in names:
            raise SystemExit("unknown step %r (known: %s)" % (wanted, ", ".join(names)))
    digest = tree_digest()
    LOGS.mkdir(parents=True, exist_ok=True)
    summary: list[str] = []
    worst = 0
    for name, extra_env, command in STEPS:
        if (only is not None and name not in only) or name in skip:
            continue
        environment = {**os.environ, **extra_env}
        started = time.time()
        with (LOGS / f"{name}.log").open("w", encoding="utf-8") as log:
            prefix = "".join(f"{key}={value} " for key, value in extra_env.items())
            log.write(f"TREE {digest}\nCMD {prefix}{' '.join(PY + command)}\n")
            log.write("START " + time.strftime("%Y-%m-%d %H:%M:%S") + "\n")
            log.flush()
            run = subprocess.run(PY + command, cwd=ROOT, env=environment, stdout=log, stderr=subprocess.STDOUT, check=False)
            elapsed = int(time.time() - started)
            log.write(f"EXIT {run.returncode}\nELAPSED {elapsed}\n")
        summary.append(f"{name} {run.returncode} {elapsed}")
        print(summary[-1], flush=True)
        worst = max(worst, run.returncode)
    rows = []
    for name in names:
        path = LOGS / f"{name}.log"
        if path.is_file():
            text = path.read_text(encoding="utf-8", errors="replace").splitlines()
            code = next((line[5:] for line in reversed(text) if line.startswith("EXIT ")), "?")
            seconds = next((line[8:] for line in reversed(text) if line.startswith("ELAPSED ")), "?")
            rows.append(f"{name} {code} {seconds} {'TREE-OK' if text and text[0] == 'TREE ' + digest else 'STALE'}")
    (LOGS / "SUMMARY.txt").write_text(f"TREE {digest}\n" + "\n".join(rows) + "\n", encoding="utf-8")
    return 1 if worst else 0


if __name__ == "__main__":
    raise SystemExit(main())
