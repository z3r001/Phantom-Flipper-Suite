#!/usr/bin/env python3
"""Static analysis of every .c file of the app against the real firmware headers.

  * GCC -fanalyzer (arm-none-eabi-gcc, the firmware's own compile flags and include paths)
  * clang --analyze (the same include paths, ARM target)

It prints one line per file and file, "TOTAL n" per tool, and the warnings themselves, so that a person can judge each one. The
exit code is 0 when the tools ran (a warning is not a failure here: the verdicts on the warnings are written down in
AUDIT_REPORT.md, VP-AUD-008 / VP-AUD-009); it is 2 when a tool could not run at all.
Usage (repository root):  MOMENTUM_DIR=/path/to/Momentum-Firmware python3 -I tests/run_static_analysis.py
"""
from __future__ import annotations

import importlib.util
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "law_enforcement_sniffer"


def load_stack_module():
    spec = importlib.util.spec_from_file_location("check_stack_frames", ROOT / "tests" / "check_stack_frames.py")
    module = importlib.util.module_from_spec(spec)  # type: ignore[arg-type]
    spec.loader.exec_module(module)  # type: ignore[union-attr]
    return module


def main() -> int:
    mom_env = os.environ.get("MOMENTUM_DIR") or os.environ.get("MOM")
    if not mom_env or not Path(mom_env).is_dir():
        print("ERROR: set MOMENTUM_DIR to a Momentum checkout (API 87.1)", file=sys.stderr)
        return 2
    mom = Path(mom_env)
    gcc, clang = shutil.which("arm-none-eabi-gcc"), shutil.which("clang")
    if gcc is None or clang is None:
        print("ERROR: arm-none-eabi-gcc and clang must be on PATH", file=sys.stderr)
        return 2
    stack = load_stack_module()
    includes = [f"-I{mom / 'build/f7-firmware-C/.extapps/law_enforcement_sniffer'}", f"-I{APP}"]
    sysroot = subprocess.run([gcc, "-print-sysroot"], text=True, capture_output=True, check=False).stdout.strip()
    newlib = Path(sysroot) / "include" if sysroot else None
    if newlib is None or not newlib.is_dir():
        newlib = Path(gcc).resolve().parents[1] / "arm-none-eabi" / "include"
    defines = [flag for flag in stack.FLAGS if flag.startswith("-D")]
    sources = sorted(p for p in APP.rglob("*.c"))
    status = 0
    for tool in ("gcc", "clang"):
        total = 0
        for path in sources:
            relative = path.relative_to(APP).as_posix()
            if tool == "gcc":
                command = [gcc, *stack.FLAGS, *stack.INCLUDES, *includes, "-fanalyzer", "-c", str(path), "-o", os.devnull]
            else:
                command = [clang, "--analyze", "--target=arm-none-eabi", "-mcpu=cortex-m4", "-mfloat-abi=hard", "-mfpu=fpv4-sp-d16", "-mthumb",
                           "-std=gnu2x", "-Wno-unknown-attributes", "-isystem", str(newlib), *defines, *stack.INCLUDES, *includes,
                           "-Xclang", "-analyzer-output=text", "-o", os.devnull, str(path)]
            run = subprocess.run(command, cwd=mom, text=True, capture_output=True, check=False)
            output = run.stderr + run.stdout
            hits = [line for line in output.splitlines() if re.search(r"warning:", line) and str(APP) in line]
            if run.returncode != 0:
                print(f"== {relative} rc {run.returncode} (the tool failed)")
                print("\n".join(output.splitlines()[:12]))
                status = 2
                continue
            word = "warnings" if tool == "gcc" else "diag"
            print(f"== {relative} rc 0 {word} {len(hits)}")
            for line in hits:
                print("   " + line.strip()[:240])
            total += len(hits)
        print(f"TOTAL {total} ({tool}, {len(sources)} files)")
    return status


if __name__ == "__main__":
    raise SystemExit(main())
