#!/usr/bin/env python3
"""The page behind the NFC link gives back the very file that the app packed: core/vp_pack.c packs, docs/report/report.js unpacks.

A small host program writes reports with the app's own writer (every event, both languages of the log, a position, no clock), adds lines
that no app wrote, packs them in pieces of odd sizes, once whole and once with the oldest rows left out, and node compares every byte.
Usage (repository root):  python3 tests/check_report_page.py        needs python3, gcc or clang, node
"""
from __future__ import annotations

import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "tetra_sniffer"
PAGE = Path(os.environ.get("REPORT_PAGE") or ROOT.parent / "docs" / "report" / "report.js")  # a copy of the project alone has no site beside it

PACK = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core/vp_pack.h"
static char file[400000], out[1200000];
int main(int argc, char** argv) {
    const char* folder = argv[1]; int made = 0; unsigned seed = 7U;
    for(int kind = 0; kind < 8; kind++) for(int rows = 0; rows <= 900; rows = rows * 5 + 3) {
        size_t n = 0;
        const VpLanguage language = (kind & 1) ? VpLanguageRo : VpLanguageEn;
        FILE* note = fopen(argv[2], "rb");
        n += (size_t)sprintf(file, "%s", (kind & 2) ? "# another first line, 100%, a+b ~ \"q\"\r\n" : CSVLOG_BOM);
        if(!(kind & 2)) n += fread(&file[n], 1, 4096, note);
        fclose(note);
        n += (kind == 6) ? (size_t)sprintf(&file[n], "Data,Ora\r\n") : vp_csvlog_header(language, &file[n], CSVLOG_LINE_MAX);
        for(int i = 0; i < rows; i++) {
            seed = seed * 1103515245U + 12345U;
            VpLogRow row; memset(&row, 0, sizeof row);
            row.has_time = kind != 5; row.when = (VpDateTime){.year = 2026, .month = 12, .day = 25, .hour = (uint8_t)(i / 60 % 24), .minute = (uint8_t)(i % 60), .second = (uint8_t)(seed >> 16) % 60};
            row.event = (VpLogEvent)((seed >> 8) % VpLogEventCount);
            if(seed & 1U << 20) { row.has_channel = true; row.kind = (seed & 1U << 21) ? KindUplink : KindPmr; row.freq_hz = (row.kind == KindPmr) ? 446006250U : 381212500U; row.channel = 1U + seed % 16U; }
            row.has_rssi = (seed & 1U << 22) != 0U; row.rssi_dbm = -(int)(seed % 100U);
            row.has_duration = (seed & 1U << 23) != 0U; row.duration_ms = seed % 100000U;
            if((kind & 4) && (i % 11 == 0)) n += (size_t)sprintf(&file[n], (i % 2) ? "one, two, \"three\"\r\n" : "\r\n");
            if((kind & 4) && (i % 13 == 0)) n += (size_t)sprintf(&file[n], "2026-12-25,14:32:07,1.0,x~y+z,\xC8\x99,1,446.006250,-60,-80,20,1.0,Intern,Hibrid,45.17,28.79,8,\"a, b, %d%%\"\r\n", i);
            n += vp_csvlog_line(language, &row, &file[n], CSVLOG_LINE_MAX);
        }
        for(int cut = 0; cut < 2; cut++) {
            static VpPack pack; const char* name = (kind == 5) ? "session_0A1B2C3D.csv" : "2026-12-25_14-07-09.csv"; const size_t piece = 1U + (size_t)(kind * 97 + cut * 31);
            vp_pack_begin(&pack, NULL, 0, name, 0, 0); for(size_t at = 0; at < n; at += piece) vp_pack_feed(&pack, &file[at], n - at < piece ? n - at : piece);
            unsigned need = pack.at, skip = 0, cap = cut ? need / 2U + 600U : need;
            if(need > cap) { vp_pack_begin(&pack, NULL, 0, name, 0, need - cap + 400U); for(size_t at = 0; at < n; at += piece) vp_pack_feed(&pack, &file[at], n - at < piece ? n - at : piece); skip = pack.fit; }
            memset(out, 'X', cap + 8U);
            vp_pack_begin(&pack, out, cap, name, skip, 0); for(size_t at = 0; at < n; at += piece) vp_pack_feed(&pack, &file[at], n - at < piece ? n - at : piece);
            if(pack.at > cap || out[cap] != 'X' || (need > cap && skip == 0)) { printf("FAIL: %u bytes in %u, %u rows left out\n", pack.at, cap, skip); return 1; }
            char path[600]; snprintf(path, sizeof path, "%s/%03d.csv", folder, made); FILE* f = fopen(path, "wb"); fwrite(file, 1, n, f); fclose(f);
            snprintf(path, sizeof path, "%s/%03d.link", folder, made++); f = fopen(path, "wb"); fprintf(f, "#%s~", (kind & 1) ? "ro" : "en"); fwrite(out, 1, pack.at, f); fclose(f);
        }
    }
    printf("%d reports packed\n", made);
    return 0;
}
"""

UNPACK = r"""
const fs = require("fs"), path = require("path");
const { unpack, transmissions } = require(process.argv[2]);
let bad = 0, count = 0, cut = 0, heard = 0;
for (const file of fs.readdirSync(process.argv[3]).filter((f) => f.endsWith(".link")).sort()) {
  const link = fs.readFileSync(path.join(process.argv[3], file), "utf8"), want = fs.readFileSync(path.join(process.argv[3], file.replace(".link", ".csv")), "utf8");
  const report = unpack(link); count++;
  if (!/^#[A-Za-z0-9\-._:,()\/+*!%~]*$/.test(link)) { console.log("FAIL: " + file + " holds a character an address does not take"); bad++; }
  if (!report) { console.log("FAIL: " + file + " is not understood"); bad++; continue; }
  let lines = want.split("\r\n");
  if (report.missing) { lines.splice(2, report.missing); cut++; }
  if (report.csv !== lines.join("\r\n")) { console.log("FAIL: " + file + " is not the same file"); bad++; }
  if ((report.missing > 0) !== report.name.endsWith("_part.csv")) { console.log("FAIL: " + file + " is called " + report.name); bad++; }
  heard += transmissions(report.rows).length;
}
for (const wrong of ["", "#", "#main", "#ro~a.csv~0", "#ro~../x~0~!~!", "#ro~a.csv~0~!~!~%E0", "#ro~<b>~0~!~!", "#ro~a.csv~x~!~!"]) if (unpack(wrong)) { console.log("FAIL: '" + wrong + "' passes for a report"); bad++; }
if (!cut || !heard) { console.log("FAIL: nothing was cut or heard"); bad++; }
console.log(count + " reports unpacked, " + cut + " of them without their oldest rows, " + heard + " transmissions, " + bad + " differences");
process.exit(bad ? 1 : 0);
"""


def main() -> int:
    compiler = os.environ.get("CC") or shutil.which("gcc") or shutil.which("clang")
    node = shutil.which("node")
    if not compiler or not node:
        print("ERROR: gcc or clang and node are required", file=sys.stderr)
        return 2
    with tempfile.TemporaryDirectory(prefix="vine-page-") as tmp:
        folder = Path(tmp)
        (folder / "pack.c").write_text(PACK, encoding="utf-8")
        (folder / "unpack.js").write_text(UNPACK, encoding="utf-8")
        (folder / "reports").mkdir()
        subprocess.run([compiler, "-std=gnu2x", "-O1", "-g", "-w", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", f"-I{APP}", str(folder / "pack.c"),
                        *map(str, sorted((APP / "core").glob("*.c"))), "-o", str(folder / "pack"), "-lm"], check=True)
        if subprocess.run([str(folder / "pack"), str(folder / "reports"), str(APP / "assets" / "report" / "note.txt")]).returncode:
            return 1
        return subprocess.run([node, str(folder / "unpack.js"), str(PAGE), str(folder / "reports")]).returncode


if __name__ == "__main__":
    raise SystemExit(main())
