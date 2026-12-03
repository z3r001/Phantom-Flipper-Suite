#!/usr/bin/env python3
"""Every .csv melody shipped in docs_2_1/ (the example, the owner's file, melodii_politie/) is checked by the app's own parser
(core/vp_melody.c, compiled for the host with -Wall -Wextra -Werror) and its name by vp_melody_name_ok(): what passes here is what the
Custom File row accepts on the Flipper. No Flipper SDK needed.
Usage (repository root):  python3 tests/check_melody_files.py
"""
from __future__ import annotations

import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "law_enforcement_sniffer"
DOCS = ROOT / "docs_2_1"

PROGRAM = r"""
#include <stdio.h>
#include <string.h>
#include "core/vp_melody.h"
int main(int argc, char** argv) {
    int bad = 0;
    for(int i = 1; i < argc; i++) {
        static char buf[MELODY_FILE_MAX + 2];
        FILE* f = fopen(argv[i], "rb");
        if(f == NULL) { printf("FAIL: %s cannot be read\n", argv[i]); bad++; continue; }
        const size_t n = fread(buf, 1, sizeof buf, f);
        fclose(f);
        VpMelody m;
        const VpMelodyParse r = vp_melody_parse(buf, n, &m);
        const char* name = strrchr(argv[i], '/');
        name = (name != NULL) ? name + 1 : argv[i];
        const int name_ok = vp_melody_name_ok(name, strlen(name));
        if((r.error != MelodyOk) || !name_ok) {
            printf("FAIL: %s: %s (line %u)%s\n", name, vp_melody_error_name(r.error), (unsigned)r.line, name_ok ? "" : ", the name is refused");
            bad++;
        } else {
            printf("PASS: %s: %u steps, cycle %u ms x %u, pause %u ms, %u ms in all\n", name, (unsigned)m.steps, (unsigned)m.cycle_ms,
                   (unsigned)m.repeat, (unsigned)m.pause_ms, (unsigned)m.total_ms);
        }
    }
    return bad != 0;
}
"""


def main() -> int:
    files = sorted(str(p) for p in DOCS.rglob("*.csv"))
    if not files:
        print("FAIL: no .csv melody in docs_2_1/")
        return 1
    with tempfile.TemporaryDirectory(prefix="vp-melody-") as tmp:
        src = Path(tmp) / "check.c"
        exe = Path(tmp) / "check"
        src.write_text(PROGRAM, encoding="utf-8")
        cmd = ["cc", "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined", "-I", str(APP), str(src),
               str(APP / "core" / "vp_melody.c"), str(APP / "core" / "vp_siren.c"), "-o", str(exe)]
        subprocess.run(cmd, check=True)
        run = subprocess.run([str(exe), *files], text=True, capture_output=True, check=False)
        print(run.stdout, end="")
        print(("PASS: all %d melody files are accepted by the app's parser" % len(files)) if run.returncode == 0 else "FAIL: a melody file is refused")
        return run.returncode


if __name__ == "__main__":
    raise SystemExit(main())
