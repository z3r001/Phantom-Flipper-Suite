#!/usr/bin/env python3
"""Host unit test of the pure core (law_enforcement_sniffer/core/*.c). No Flipper SDK needed.

The modules under law_enforcement_sniffer/core/ are the shipped code, compiled unchanged together with
tests/test_pure.c under AddressSanitizer + UndefinedBehaviorSanitizer, using nothing but the C
library: `-I law_enforcement_sniffer` is the only include path, so a core file that reached for a Furi
header would not compile. Needs python3 and gcc or clang with sanitizer support; exit code
0 = every check passed and the sanitizers reported nothing.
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
TEST = ROOT / "tests" / "test_pure.c"


def core_sources() -> list[str]:
    return sorted(str(p) for p in (APP / "core").glob("*.c"))


def main() -> int:
    compiler = os.environ.get("CC") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        print("ERROR: gcc or clang is required", file=sys.stderr)
        return 2
    sources = core_sources()
    if not sources:
        print("ERROR: no core sources found", file=sys.stderr)
        return 2
    with tempfile.TemporaryDirectory(prefix="vine-logic-") as tmp:
        exe = Path(tmp) / "test_pure"
        command = [
            compiler, "-std=gnu2x", "-O1", "-g", "-Wall", "-Wextra", "-Werror", "-Wundef",
            "-Wdouble-promotion", "-Wredundant-decls",
            "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
            "-fno-omit-frame-pointer", "-DVP_HOST_TESTS", f"-DVP_ASSETS_DIR=\"{APP / 'assets'}\"", f"-I{APP}", str(TEST), *sources, "-o", str(exe), "-lm",
        ]
        subprocess.run(command, check=True)
        subprocess.run([str(exe)], check=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
