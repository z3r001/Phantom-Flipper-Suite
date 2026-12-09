#!/usr/bin/env python3
"""Every number, digest and table of the documents that comes from a run is written by this script, from a log of that run.

The documents are written with placeholders in double braces (the name of the value between two pairs of braces). Two modes:

  python3 tests/fill_doc_tokens.py             fills the placeholders of the documents in place and writes dist/doc_values.json
  python3 tests/fill_doc_tokens.py --check     verifies a filled tree: no placeholder is left, every log belongs to the tree in front of
                                               you (its first line is `TREE <source tree digest>`), every value is recomputed from the logs
                                               and the files, and every place where the filled documents quote a value still holds that value
                                               (dist/doc_values.json keeps the text around each one). A number that was typed over by hand
                                               or that comes from an older run fails here.

Sources (dist/verification/*.log, written by tests/run_release_checks.py; dist/BUILD_INFO.txt, written when the .fap is built):
see VALUES below. A value whose log is missing, stale, or reports a failure is an error: the script never invents or rounds a number
(the only derived one is SIM_MINUTES, the elapsed time of the ASan run rounded to whole minutes).
The CHANGELOG keeps the record of every older release as it was delivered: a placeholder may stand in its newest entry only, so a run
of this tree can never overwrite the numbers of an older one.
"""
from __future__ import annotations

import hashlib
import json
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "law_enforcement_sniffer"
DIST = ROOT / "dist"
LOGS = DIST / "verification"
MANIFEST = DIST / "doc_values.json"
DOCS = ["README.md", "KNOWLEDGE_BASE.md", "CHANGELOG.yaml"]
TOKEN = re.compile(r"\{\{([A-Z0-9_]+)\}\}")
CONTEXT = 28  # characters kept on each side of a filled value


class Problem(Exception):
    pass


# ----------------------------------------------------------------------------------------------------- the tree
def source_files() -> list[Path]:
    return sorted((p for p in APP.rglob("*") if p.is_file()), key=lambda p: p.relative_to(ROOT).as_posix())


def tree_digest() -> str:
    listing = DIST / "SOURCES.sha256"
    expected = "".join("%s  %s\n" % (hashlib.sha256(p.read_bytes()).hexdigest(), p.relative_to(ROOT).as_posix()) for p in source_files())
    if not listing.is_file() or listing.read_text(encoding="utf-8") != expected:
        raise Problem("dist/SOURCES.sha256 is missing or does not match law_enforcement_sniffer/ (run tests/freeze_sources.py)")
    return hashlib.sha256(listing.read_bytes()).hexdigest()


def read_log(name: str, digest: str) -> list[str]:
    path = LOGS / f"{name}.log"
    if not path.is_file():
        raise Problem(f"dist/verification/{name}.log is missing (run tests/run_release_checks.py)")
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    if not lines or lines[0] != f"TREE {digest}":
        raise Problem(f"dist/verification/{name}.log belongs to another version of the sources (first line {lines[0] if lines else '<empty>'!r})")
    exits = [line for line in lines if line.startswith("EXIT ")]
    if not exits or exits[-1] != "EXIT 0":
        raise Problem(f"dist/verification/{name}.log did not end with EXIT 0 ({exits[-1] if exits else 'no EXIT line'})")
    return lines


def one(lines: list[str], pattern: str, what: str) -> re.Match[str]:
    hits = [m for m in (re.search(pattern, line) for line in lines) if m]
    if len(hits) != 1:
        raise Problem(f"{what}: expected exactly one line like {pattern!r}, found {len(hits)}")
    return hits[0]


def elapsed(lines: list[str]) -> int:
    return int(one(lines, r"^ELAPSED (\d+)$", "elapsed time").group(1))


def fmt(number: int) -> str:
    return f"{number:,}"


def sim_result(name: str, digest: str) -> tuple[int, int, list[str]]:
    lines = read_log(name, digest)
    m = one(lines, r"^(\d+) scenarios, (\d+) checks, 0 failures$", f"{name}: the result line")
    if not any(re.match(r"^== \w+: exit code 0 ==$", line) for line in lines):
        raise Problem(f"{name}: no `exit code 0` line of the simulation driver")
    return int(m.group(1)), int(m.group(2)), lines


# ----------------------------------------------------------------------------------------------------- the module table
RESPONSIBILITY = {
    'core/vp_config': ('L0', 'every tunable constant, the version and its build stamp (APP_VERSION_FULL), compile-time assertions (grid, timing, transmission tracking, siren, diagnostics switch, settings geometry)'),
    'core/vp_util': ('L0', 'clamp, wrap-safe tick comparison, integer to decimal text'),
    'core/vp_text': ('L0', 'UTF-8 stepping, folding of Romanian letters to ASCII for the fonts, word wrap on a pixel width'),
    'core/vp_about': ('L0', 'author, brand, biography, status and quotation blocks, the Romanian page (2.0: the English page is deleted): the single source of the author data (the About accordion)'),
    'core/vp_lang': ('L0', 'the two languages of the screens (Romanian, the default, and English): one table with every on-screen text in both columns, the names of the values of the settings list'),
    'core/vp_settings_rows': ('L0', 'the 24 rows of the settings list in their order, and the label of each row in the language of the screens'),
    'core/vp_prefs': ('L0', 'settings.cfg text format and tolerant parser: the language and the switches that survive a restart; keys of older versions are read and dropped (no file I/O)'),
    'core/vp_present': ('L0', 'frequency and meter arithmetic for the screens'),
    'core/vp_channels': ('L0', 'downlink and PMR grids, uplink list, signal class (VOICE / PMR), mode cycle (Hybrid, Tetra, PMR), scan scheduler'),
    'core/vp_profile': ('L0', 'the detection profile of a signal class (window, hits, confirmation)'),
    'core/vp_detect': ('L0', 'RSSI to dBm, thresholds, hysteresis detector, calibration math, alert style, the siren rule (extreme peak, pause)'),
    'core/vp_feedback': ('L0', 'calibration progress plan and percent, sonar interval'),
    'core/vp_keys': ('L0', 'the key tables of the radar and About screens (action and "consumed" flag)'),
    'core/vp_cfgtext': ('L0', 'uplink.cfg text format and parser (no file I/O)'),
    'core/vp_siren': ('L0', 'the siren as a pure function of time: the glide, fades and volume of the classic tone, the length and the pause'),
    'core/vp_cc1101': ('L0', 'CC1101 SPI header bytes, status decoding, frequency registers, RSSI decoding, the 56-byte RSSI preset (23 register pairs), the rule that declares a module lost, the rule that says whose 5 V of the header it is'),
    'core/vp_datetime': ('L0', 'a calendar date and time and the rule that decides whether the device clock may be printed'),
    'core/vp_safemode': ('L0', 'the crash breadcrumb: format, strict parser (2.0: the retired bit of the accelerometer probe is dropped), recovery after a crash, which feature is switched off'),
    'core/vp_trace': ('L0', 'one line of the run trace kept on the card (tick, free heap, sanitised text, cut marker) and the limit of the file'),
    'core/vp_csvlog': ('L0', 'the session log line by line (2.0): one CSV line per event, the header, the BOM, the file names, escaping of data text'),
    'core/vp_lang_pack': ('L0', 'the twelve language packs (2.0): the .lng format, the strict parser, one pack on the heap'),
    'core/vp_nmea': ('L0', 'NMEA 0183 sentences of a GPS: checksum, talker rule ($GP / $GN only), latitude / longitude / satellites'),
    'core/vp_settings_nav': ('L0', 'the selection and the window of the settings list in pixels (2.0): rows, text blocks, the disclaimer head and its stop'),
    'core/vp_telemetry': ('L0', 'the live telemetry of the radar (1.2): confirmed events per band (TDL, TUL, PMR) and the last hit'),
    'core/vp_watchdog': ('L0', 'the carrier watchdog: a carrier that never goes away is muted'),
    'platform/vp_state': ('L1', '`VineApp` (the shared state), view model, UI snapshot, run flag, the transmission tracker'),
    'platform/vp_input': ('L1', 'Furi `InputEvent` to the pure key / press enums'),
    'platform/vp_alert': ('L1', 'LED / vibration alerts, siren and sonar requests, stealth'),
    'platform/vp_storage': ('L1', 'uplink.cfg and settings.cfg: save (tmp + sync + rename) and load with recovery'),
    'platform/vp_diag': ('L1', 'the breadcrumb file `lastrun.txt` and the run trace (`trace.txt` while a run is in progress, `last_trace.txt` after a clean end, `crash_trace.txt` after a crash), the stage codes (B.., R.., RP.., G.., S.., 2.0)'),
    'platform/vp_radio': ('L1', 'one RSSI measurement window, the band guard'),
    'platform/vp_cc1101_spi': ('L1', 'the SPI link to an external CC1101: one call is one complete chip access (ready wait, strobe, register, burst, state change)'),
    'platform/vp_radio_hal': ('L1', "dual radio: the Flipper's own CC1101 or an external CC1101 module (5 V of the header, detection, reset proof, preset, GDO2, EXTI self-test, tune, RSSI, failover to the internal chip)"),
    'platform/vp_csvlog_file': ('L1', 'the session log on the card (2.0): its file, its 1 KB buffer, its writes (open, append, close)'),
    'platform/vp_datadir': ('L1', 'the data folder of the app on the card and the read-only assets unpacked by the firmware (`/assets`): `vp_asset_copy` copies the report note and the example melody to the card without holding them in RAM'),
    'platform/vp_lang_store': ('L1', 'a language pack read from the card into the heap while it is in use (2.0)'),
    'platform/vp_power': ('L1', 'the 5 V of the GPIO header shared by the external CC1101 and the GPS (2.0)'),
    'platform/vp_sound': ('L1', "the speaker without a thread of the app (2.0): the siren, its preview and the beep rendered by a timer of the firmware's timer service, reaped by the main tick"),
    'platform/vp_sysinfo': ('L1', 'the facts of this Flipper that the About accordion shows (heap, firmware, size of the app)'),
    'workers/vp_radio_worker': ('L2', 'the radio thread: scan, detect, discovery, uplink.cfg and settings.cfg writes; every window goes to the transmission tracker'),
    'workers/vp_calibration': ('L2', 'noise-floor calibration (quick and full, three bands) and carrier discovery, progress and sonar'),
    'workers/vp_gps': ('L2', 'the GPS thread on the USART 13 / 14 at 9600 bps (2.0): on only while the switch is On, gives everything back when it stops'),
    'workers/vp_radio_files': ('L2', 'the file work of the radio worker: the uplink list'),
    'workers/vp_radio_log': ('L2', 'what the radio worker writes in the session log: the events of the scan (2.0), one Alert line per transmission (2.1)'),
    'ui/vp_view_radar': ('L3', 'the radar and calibration screens in the language of the screens: drawing, key handling, repaint tick'),
    'ui/vp_view_settings': ('L3', 'the settings list (22 rows, looked up by position, never kept as pointers; labels and values in the language of the screens, the RO/EN switch)'),
    'ui/vp_radar_draw': ('L3', 'the picture of the radar, the calibration and the telemetry (1.2)'),
    'ui/vp_settings_draw': ('L3', 'the picture of the settings screen (1.2; 2.0: the disclaimer head, the notes, the About accordion)'),
    'ui/vp_widgets': ('L3', 'the 1-bit controls the screens are drawn with: switch, pill, button, badges (1.2)'),
    'app/vp_app': ('L4', 'allocation, view dispatcher, tick (radar, settings, GPS, the end of a sound), run loop, shutdown order'),
    'core/vp_txtrack': ('L0', 'one transmission = one alert (2.1): the transmissions the scan follows, one per band (TETRA uplinks, PMR), and what a window says about them (new, repeat, moved, end)'),
    'core/vp_settings_text': ('L0', 'the numbers of the settings screen as text (2.1)'),
    'workers/vp_radio_tx': ('L2', 'one transmission = one alert (2.1): centring on the strongest neighbour, the alert (banner, LED, vibration, siren), the end of a transmission'),
    'core/vp_melody_fmf': ('L0', 'the Flipper Music Format (.fmf) of the firmware Music Player read into the same melody table (pure, host tested)'),
    'core/vp_melody': ('L0', 'the custom melody: the strict .csv grammar and its limits, the fixed table of steps, the frame of a moment (pure, host tested)'),
    'platform/vp_melody_store': ('L1', 'the melodies on the card (main thread): the sounds/ folder, the example, the choice of a file in name order, its check and its hand-over to the sound'),
}


def module_rows() -> str:
    def includes(path: Path) -> set[str]:
        return set(re.findall(r'^\s*#include\s+"([^"]+)"', path.read_text(encoding="utf-8"), flags=re.M))

    real = sorted({p.relative_to(APP).with_suffix("").as_posix() for p in APP.rglob("*") if p.suffix in (".c", ".h") and p.parent != APP})
    unknown = [name for name in real if name not in RESPONSIBILITY]
    stale = [name for name in RESPONSIBILITY if name not in real]
    if unknown or stale:
        raise Problem(f"the module table of tests/fill_doc_tokens.py is out of step with the tree: missing {unknown}, stale {stale}")
    rows = []
    for name, (layer, text) in RESPONSIBILITY.items():
        files = [APP / (name + ext) for ext in (".h", ".c") if (APP / (name + ext)).exists()]
        lines = sum(len(f.read_text(encoding="utf-8").splitlines()) for f in files)
        deps: set[str] = set()
        for f in files:
            deps |= includes(f)
        deps.discard(name + ".h")
        names = " ".join(f"`{name}{ext}`" for ext in (".h", ".c") if (APP / (name + ext)).exists())
        rows.append(f"| {layer} | {names} | {text} | {lines} | {', '.join(f'`{d}`' for d in sorted(deps)) or 'C library only'} |")
    entry = APP / "law_enforcement_sniffer.c"
    rows.append(f"| entry | `law_enforcement_sniffer.c` | `law_enforcement_sniffer_app()` only: allocate, run, free | {len(entry.read_text(encoding='utf-8').splitlines())} | "
                f"{', '.join(f'`{d}`' for d in sorted(includes(entry))) or 'C library only'} |")
    return "\n".join(rows)


# ----------------------------------------------------------------------------------------------------- build info
def build_info() -> dict[str, str]:
    path = DIST / "BUILD_INFO.txt"
    if not path.is_file():
        raise Problem("dist/BUILD_INFO.txt is missing (it is written when the .fap is built)")
    info = dict(line.split("=", 1) for line in path.read_text(encoding="utf-8").splitlines() if "=" in line)
    for key in ("release_size", "release_sha256", "debug_size", "debug_sha256", "build_status", "build_controls", "build_stamp"):
        if key not in info:
            raise Problem(f"dist/BUILD_INFO.txt has no `{key}=` line")
    if not re.fullmatch(r"20\d{10}", info["build_stamp"]):
        raise Problem(f"dist/BUILD_INFO.txt: build_stamp={info['build_stamp']!r} is not YYYYMMDDHHMM")
    faps = sorted(DIST.glob("law_enforcement_sniffer_*.fap"))
    if len(faps) != 1:
        raise Problem(f"dist/ must hold exactly one release .fap, found {len(faps)}")
    fap = faps[0]
    wanted = f"law_enforcement_sniffer_{app_version()}.{info['build_stamp']}_api87.1.fap"
    if fap.name != wanted:
        raise Problem(f"the release .fap is {fap.name}, its name must carry the version and the build stamp: {wanted}")
    if hashlib.sha256(fap.read_bytes()).hexdigest() != info["release_sha256"] or fap.stat().st_size != int(info["release_size"]):
        raise Problem(f"dist/BUILD_INFO.txt does not describe {fap.name}")
    return info


def app_version() -> str:
    match = re.search(r'#define APP_VERSION "([^"]+)"', (APP / "core" / "vp_config.h").read_text(encoding="utf-8"))
    if match is None:
        raise Problem("APP_VERSION is not defined in law_enforcement_sniffer/core/vp_config.h")
    return match.group(1)


# ----------------------------------------------------------------------------------------------------- all values


def compute(need_build: bool, strict: bool) -> dict[str, str]:
    digest = tree_digest()
    v: dict[str, str] = {"TREE_DIGEST": digest}
    sources = [p for p in source_files() if p.suffix in (".c", ".h")]
    v["FILES"] = fmt(len(sources))
    v["CFILES"] = fmt(sum(1 for p in sources if p.suffix == ".c"))
    v["TREE_FILES"] = fmt(len(source_files()))
    v["MODULE_ROWS"] = module_rows()

    lines = read_log("logic", digest)
    v["LOGIC_CHECKS"] = fmt(int(one(lines, r"^(\d+) checks, 0 failures$", "logic").group(1)))
    lines = read_log("arch", digest)
    m = one(lines, r"^(\d+) files, (\d+) project includes$", "architecture")
    if int(m.group(1)) != len(sources):
        raise Problem(f"the architecture check saw {m.group(1)} files, the tree has {len(sources)} .c / .h files")
    v["ARCH_FILES"], v["ARCH_INCLUDES"] = fmt(int(m.group(1))), fmt(int(m.group(2)))
    lines = read_log("contracts", digest)
    passes = [line for line in lines if line.startswith("PASS:")]
    if not passes or passes[-1] != "PASS: all source-contract checks":
        raise Problem("the contracts log does not end with the summary line")
    v["CONTRACTS"] = fmt(len(passes) - 1)
    lines = read_log("cc1101", digest)
    v["CC1101_CHECKS"] = v["CC_CHECKS"] = fmt(int(one(lines, r"^(\d+) checks, 0 failures$", "cc1101").group(1)))
    lines = read_log("fw_facts", digest)
    v["FW_FACTS_CHECKS"] = fmt(int(one(lines, r"^(\d+) checks, 0 failures$", "fw_facts").group(1)))

    scenarios, checks, asan_lines = sim_result("sim_asan", digest)
    v["SCENARIOS"], v["ASAN_CHECKS"] = fmt(scenarios), fmt(checks)
    t_scenarios, t_checks, _ = sim_result("sim_tsan", digest)
    v["TSAN_CHECKS"] = fmt(t_checks)
    for name in ("sim_ext_pa4", "sim_ext_pc3"):
        if sim_result(name, digest)[0] != scenarios:
            raise Problem(f"{name} ran another number of scenarios than the ASan run")
    if t_scenarios != scenarios:
        raise Problem("the TSan run ran another number of scenarios than the ASan run")
    p_scenarios, p_checks, _ = sim_result("sim_noprobe", digest)
    if p_scenarios != 1:
        raise Problem("the noprobe run must run exactly one scenario")
    v["NOPROBE_CHECKS"] = fmt(p_checks)
    v["SIM_MINUTES"] = str(max(1, round(elapsed(asan_lines) / 60)))

    fast, sim = read_log("mut_fast", digest), read_log("mut_sim", digest)
    mf = one(fast, r"^(\d+) defects caught, 0 escaped, 0 void, (\d+) skipped$", "mut_fast")
    ms = one(sim, r"^(\d+) defects caught, 0 escaped, 0 void, (\d+) skipped$", "mut_sim")
    rows = len(re.findall(r"^    \(\"", (ROOT / "tests" / "run_mutation_controls.py").read_text(encoding="utf-8"), flags=re.M))
    caught = int(mf.group(1)) + int(ms.group(1))
    if caught != rows or int(mf.group(2)) != int(ms.group(1)) or int(ms.group(2)) != int(mf.group(1)):
        raise Problem(f"the mutation logs ({mf.group(1)} fast + {ms.group(1)} sim) do not cover the {rows} rows of the table")
    v["MUT_ROWS"] = fmt(caught)

    entries = len(re.findall(r"^### Q\d+\. ", (ROOT / "KNOWLEDGE_BASE.md").read_text(encoding="utf-8"), flags=re.M))
    v["KB_ENTRIES"] = fmt(entries)
    if strict and os.environ.get("VP_KB_RUN") != "1":  # the blocks of the Knowledge Base check the finished documents, so their log comes last
        kb = one(read_log("kb", digest), r"^(\d+) blocks run, (\d+) skipped, 0 failed$", "kb")
        if int(kb.group(1)) < entries:
            raise Problem(f"the KB log ran {kb.group(1)} blocks for {entries} entries")

    lines = read_log("static", digest)
    totals = [int(m.group(1)) for m in (re.match(r"^TOTAL (\d+) \((gcc|clang), \d+ files\)$", line) for line in lines) if m]
    if len(totals) != 2:
        raise Problem("the static-analysis log must hold one TOTAL line for gcc and one for clang")
    kinds = sorted(set(re.findall(r"\[(-Wanalyzer-[a-z-]+)\]", "\n".join(lines))))
    gcc_part = "no warning" if totals[0] == 0 else f"{totals[0]} warning(s) of kind {', '.join('`%s`' % k for k in kinds)}"
    clang_part = "no diagnostic" if totals[1] == 0 else f"{totals[1]} diagnostic(s)"
    v["CLANG_STATUS"] = f"static analysis of every `.c` file against the firmware headers: GCC `-fanalyzer` {gcc_part}; clang `--analyze` {clang_part}"

    v.update(stack_tokens(read_log("stack", digest)))

    if need_build:
        info = build_info()
        v["REL_SIZE"], v["DBG_SIZE"] = fmt(int(info["release_size"])), fmt(int(info["debug_size"]))
        v["REL_SHA"], v["DBG_SHA"] = info["release_sha256"], info["debug_sha256"]
        v["BUILD_STATUS"], v["BUILD_CONTROLS"] = info["build_status"], info["build_controls"]
        v["BUILD_STAMP"] = info["build_stamp"]
        v["VERSION_FULL"] = f"{app_version()}.{info['build_stamp']}"
        # 2.0: the image the loader copies into RAM (.text + .rodata + .data), measured by tests/verify_fap.py on the release .fap
        verify = LOGS / "fap_verify_release.log"
        lines = verify.read_text(encoding="utf-8").splitlines() if verify.is_file() else []
        if not lines or lines[0] != f"TREE {digest}" or any(line.startswith("FAIL") for line in lines):
            raise Problem("dist/verification/fap_verify_release.log is missing, stale or reports a failure")
        image = one(lines, r"^sections .*image=(\d+)$", "fap_verify_release")
        if int(image.group(1)) > 74000:
            raise Problem(f"the release image is {image.group(1)} B, over the limit of 74,000 B")
        v["REL_IMAGE"] = fmt(int(image.group(1)))
        v["REL_NAME"] = f"law_enforcement_sniffer_{v['VERSION_FULL']}_api87.1.fap"
    return v


def stack_tokens(lines: list[str]) -> dict[str, str]:
    rows = []
    shown = []
    for line in lines:
        m = re.match(r"^(ok\s+(\S+)\s+chain\s+(\d+) B\s+\(limit (\d+), (.*?); margin (\d+) B of (\d+)\))", line)
        if m:
            rows.append((m.group(2), m.group(5), int(m.group(3)), int(m.group(4)), int(m.group(6)), int(m.group(7))))
            shown.append(m.group(1))
    if not rows:
        raise Problem("the stack log has no `ok <function> chain N B (limit L, what; margin M B of S)` line")
    one(lines, r"^(\d+) functions measured, 0 failures$", "stack")
    frames = [m for m in (re.match(r"^frame\s+(\d+) B\s+(\S+)$", line) for line in lines) if m]
    if not frames:
        raise Problem("the stack log has no `frame N B <function>` line")
    biggest = max(frames, key=lambda m: int(m.group(1)))
    table = ["| Root of the chain | Thread | Chain (own frames) | Limit | Stack left for the firmware's own calls |", "|---|---|---:|---:|---:|"]
    table += [f"| `{fn}` | {what} | {chain} B | {limit} B | {margin} B of {size} B |" for fn, what, chain, limit, margin, size in rows]
    main_lines = [line for line, row in zip(shown, rows) if row[1].startswith("main thread")]
    block = ["  ```text"] + [f"  {line}" for line in main_lines] + ["  ```"]
    return {"STACK_RESULTS": "\n".join(table), "STACK_LINES": "\n".join(block), "STACK_LARGEST": f"{biggest.group(1)} B (`{biggest.group(2)}`)"}


# ----------------------------------------------------------------------------------------------------- fill and check
def render(text: str, values: dict[str, str], doc: str, record: list[dict[str, str]]) -> str:
    out: list[str] = []
    position = 0
    pending: list[tuple[str, int, int]] = []
    length = 0
    for m in TOKEN.finditer(text):
        name = m.group(1)
        if name not in values:
            raise Problem(f"{doc}: the placeholder {{{{{name}}}}} has no source (known: {', '.join(sorted(values))})")
        chunk = text[position:m.start()]
        out.append(chunk)
        length += len(chunk)
        pending.append((name, length, length + len(values[name])))
        out.append(values[name])
        length += len(values[name])
        position = m.end()
    out.append(text[position:])
    result = "".join(out)
    for name, start, end in pending:
        if "\n" in values[name]:
            record.append({"doc": doc, "token": name, "block": hashlib.sha256(values[name].encode()).hexdigest()})
        else:
            record.append({"doc": doc, "token": name, "value": values[name], "before": result[max(0, start - CONTEXT):start], "after": result[end:end + CONTEXT]})
    return result


def changelog_history_has_tokens(text: str) -> list[str]:
    starts = [m.start() for m in re.finditer(r'^  - version: "', text, flags=re.M)]
    return sorted(set(TOKEN.findall(text[starts[1]:]))) if len(starts) > 1 else []


def main() -> int:
    check = "--check" in sys.argv[1:]
    try:
        texts = {doc: (ROOT / doc).read_text(encoding="utf-8") for doc in DOCS}
        history = changelog_history_has_tokens(texts["CHANGELOG.yaml"])
        if history:
            raise Problem(f"CHANGELOG.yaml: placeholders below the newest version would overwrite the record of an older release: {history}")
        if check:
            open_tokens = {doc: sorted(set(TOKEN.findall(text))) for doc, text in texts.items() if TOKEN.search(text)}
            if open_tokens:
                raise Problem(f"open placeholders: {open_tokens}")
            if not MANIFEST.is_file():
                raise Problem("dist/doc_values.json is missing: the documents were never filled by this script")
            saved = json.loads(MANIFEST.read_text(encoding="utf-8"))
            values = compute(need_build=bool(saved.get("build")), strict=True)
            wrong = [k for k, value in saved["values"].items() if values.get(k) != value]
            if wrong:
                raise Problem(f"values recorded when the documents were filled differ from the logs now: {wrong}")
            lost = []
            for item in saved["places"]:
                text = texts[item["doc"]]
                if "block" in item:
                    if hashlib.sha256(values[item["token"]].encode()).hexdigest() != item["block"] or values[item["token"]] not in text:
                        lost.append(f"{item['doc']}:{item['token']}")
                elif (item["before"] + item["value"] + item["after"]) not in text:
                    lost.append(f"{item['doc']}:{item['token']}={item['value']}")
            if lost:
                raise Problem("a quoted value was changed by hand or is stale: " + ", ".join(lost[:12]) + (" ..." if len(lost) > 12 else ""))
            print(f"PASS: {len(saved['places'])} quoted values in {len(DOCS)} documents match the logs of source tree {values['TREE_DIGEST'][:12]}")
            return 0
        build_ready = (DIST / "BUILD_INFO.txt").is_file()
        used = {name for text in texts.values() for name in TOKEN.findall(text)}
        values = compute(need_build=build_ready or bool(used & {"REL_SIZE", "REL_SHA", "DBG_SIZE", "DBG_SHA", "BUILD_STATUS", "BUILD_CONTROLS", "BUILD_STAMP", "VERSION_FULL", "REL_NAME"}), strict=False)
        places: list[dict[str, str]] = []
        for doc, text in texts.items():
            if TOKEN.search(text):
                (ROOT / doc).write_text(render(text, values, doc, places), encoding="utf-8")
        MANIFEST.write_text(json.dumps({"tree": values["TREE_DIGEST"], "build": "REL_SHA" in values, "values": values, "places": places},
                                       indent=1, ensure_ascii=False) + "\n", encoding="utf-8")
        print(f"filled {len(places)} placeholders; dist/doc_values.json written (source tree {values['TREE_DIGEST'][:12]})")
        return 0
    except Problem as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
