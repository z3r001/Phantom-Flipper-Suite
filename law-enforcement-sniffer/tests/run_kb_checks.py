#!/usr/bin/env python3
"""Runs every "Verification & Debugging Loop" shell block of KNOWLEDGE_BASE.md.

Each block is executed with bash from the repository root. A block passes when it exits with 0 and prints no
line that starts with FAIL or with a Python traceback (a python3 heredoc that crashes in the middle of a block
does not change the exit code of the later commands, so the traceback itself is the failure signal), and no
diagnostic of a C compiler that says `error:` (1.1: a probe that no longer compiles, because a function of the
code changed its signature, used to pass silently when a later command of the block ended with 0; a block that
expects a compile to fail sends the compiler's output to /dev/null).
Blocks whose text contains `# [manual]` (device, long simulation) are skipped.
Usage:  MOM=/root/Momentum-Firmware python3 tests/run_kb_checks.py [Q-number ...]
Without MOM the blocks that need a Momentum checkout fall back to /root/Momentum-Firmware.
Exit code 0 = every non-manual block passed.
"""
from __future__ import annotations

import os
import re

COMPILER_ERROR = re.compile(r"^\S+:\d+:(\d+:)? (fatal )?error: ")
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
KB = ROOT / "KNOWLEDGE_BASE.md"


def entries(text: str) -> list[tuple[int, str, list[str]]]:
    result = []
    for match in re.finditer(r"^### Q(\d+)\. (.+?)\n(.*?)(?=^### Q|\Z)", text, flags=re.S | re.M):
        number, title, body = int(match.group(1)), match.group(2), match.group(3)
        marker = body.find("**Verification & Debugging Loop**")
        blocks = re.findall(r"```bash\n(.*?)```", body[marker:], flags=re.S) if marker >= 0 else []
        result.append((number, title, blocks))
    return result


def main() -> int:
    wanted = {int(arg) for arg in sys.argv[1:]}
    env = dict(os.environ)
    env.setdefault("MOM", "/root/Momentum-Firmware")
    env["VP_KB_RUN"] = "1"  # tests/fill_doc_tokens.py --check does not ask for the log of this very run
    failed = skipped = ran = 0
    for number, title, blocks in entries(KB.read_text(encoding="utf-8")):
        if wanted and number not in wanted:
            continue
        if not blocks:
            print(f"Q{number:<2} NO VERIFICATION BLOCK  {title}")
            failed += 1
            continue
        for index, block in enumerate(blocks, 1):
            label = f"Q{number}.{index}"
            if "# [manual]" in block:
                print(f"{label:<6} skipped (manual)  {title}")
                skipped += 1
                continue
            run = subprocess.run(["bash", "-c", block], cwd=ROOT, env=env, text=True,
                                 capture_output=True, check=False)
            output = run.stdout + run.stderr
            bad = [line for line in output.splitlines() if line.startswith(("FAIL", "Traceback (most recent call last)")) or COMPILER_ERROR.match(line)]
            if "SKIP (" in output:
                print(f"{label:<6} skipped ({output.strip().splitlines()[-1]})")
                skipped += 1
                continue
            ran += 1
            if run.returncode != 0 or bad or not output.strip():
                failed += 1
                print(f"{label:<6} FAILED rc={run.returncode}  {title}")
                print("\n".join("        " + line for line in output.strip().splitlines()[-12:]))
            else:
                print(f"{label:<6} ok      {title}")
    print(f"\n{ran} blocks run, {skipped} skipped, {failed} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
