#!/usr/bin/env python3
"""Runs a few C statements against the pure core (law_enforcement_sniffer/core/*.c) on the host.

The statements are placed inside main(); use CHECK(condition). Every core header is included.
Example:
    python3 tests/probe_pure.py 'CHECK(vp_scan_channel_downlink(0) == 390012500UL);'
Prints `PASS <n> checks` and returns 0, or lists the failed conditions and returns 1.
Needs python3 and gcc or clang (AddressSanitizer + UndefinedBehaviorSanitizer are enabled).
"""
from __future__ import annotations

import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "law_enforcement_sniffer"

# Every header of core/ (1.1: the list was fixed at seven headers, so a probe of a function declared elsewhere compiled with an
# implicit declaration; the compiler now refuses that, and the docstring's promise holds by construction).
PRELUDE = (
    "#include <stdint.h>\n#include <stdbool.h>\n#include <string.h>\n#include <stddef.h>\n"
    "#include <stdio.h>\n"
    + "".join('#include "core/%s"\n' % p.name for p in sorted((APP / "core").glob("*.h")))
)
HARNESS = """
static int probe_checks = 0, probe_failed = 0;
#define CHECK(cond) do { probe_checks++; if(!(cond)) { probe_failed++; printf("FAIL: %s (line %d)\\n", #cond, __LINE__); } } while(0)
int main(void) {
@@PROBE@@
    if(probe_failed) { printf("FAIL %d of %d checks\\n", probe_failed, probe_checks); return 1; }
    printf("PASS %d checks\\n", probe_checks);
    return 0;
}
"""


def main() -> int:
    if len(sys.argv) != 2:
        print("usage: probe_pure.py 'C statements using CHECK(...)'", file=sys.stderr)
        return 2
    program = PRELUDE + HARNESS.replace("@@PROBE@@", sys.argv[1])
    compiler = os.environ.get("CC") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        print("ERROR: gcc or clang is required", file=sys.stderr)
        return 2
    with tempfile.TemporaryDirectory(prefix="vine-probe-") as tmp:
        src = Path(tmp) / "probe.c"
        exe = Path(tmp) / "probe"
        src.write_text(program, encoding="utf-8")
        sources = sorted(str(p) for p in (APP / "core").glob("*.c"))
        build = subprocess.run(
            [compiler, "-std=gnu2x", "-O1", "-g", "-Wall", "-Wextra", "-Werror=implicit-function-declaration",
             "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", f"-I{APP}",
             str(src), *sources, "-o", str(exe)],
            check=False,
        )
        if build.returncode != 0:
            return 2
        return subprocess.run([str(exe)], check=False).returncode


if __name__ == "__main__":
    raise SystemExit(main())
