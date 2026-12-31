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
APP = ROOT / "tetra_sniffer"
DIST = ROOT / "dist"
LOGS = DIST / "verification"
MANIFEST = DIST / "doc_values.json"
DOCS = ["README.md", "KNOWLEDGE_BASE.md", "CHANGELOG.yaml", "ghid/Audit.md"]
TOKEN = re.compile(r"\{\{([A-Z0-9_]+)\}\}")
CONTEXT = 28  # characters kept on each side of a filled value
RELEASE_FAP = "tetra_sniffer.fap"  # always this name: the version is inside the file and in dist/BUILD_INFO.txt


class Problem(Exception):
    pass


# ----------------------------------------------------------------------------------------------------- the tree
def source_files() -> list[Path]:
    return sorted((p for p in APP.rglob("*") if p.is_file()), key=lambda p: p.relative_to(ROOT).as_posix())


def tree_digest() -> str:
    listing = DIST / "SOURCES.sha256"
    expected = "".join("%s  %s\n" % (hashlib.sha256(p.read_bytes()).hexdigest(), p.relative_to(ROOT).as_posix()) for p in source_files())
    if not listing.is_file() or listing.read_text(encoding="utf-8") != expected:
        raise Problem("dist/SOURCES.sha256 is missing or does not match tetra_sniffer/ (run tests/freeze_sources.py)")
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
    'core/vp_config': ('0', 'every constant that can be tuned, the version and its build stamp, asserts that keep the constants consistent'),
    'core/vp_util': ('0', 'clamp, comparison of ticks across the wrap of the clock, numbers to text'),
    'core/vp_text': ('0', 'UTF-8, Romanian letters to ASCII for the fonts, breaking a text into lines by its width'),
    'core/vp_lang': ('0', 'every text of the screens in the two built-in languages, the names of the values'),
    'core/vp_lang_pack': ('0', 'the other twelve languages: the format of a pack and its strict parser'),
    'core/vp_about': ('0', 'the About page: author, credit, biography, quotation'),
    'core/vp_channels': ('0', 'the TETRA and PMR446 grids, the uplink list, the modes'),
    'core/vp_look': ('0', 'what one tuning covers, the order of the tour, the search for the channel of a transmission'),
    'core/vp_burst': ('0', 'is there a transmission in these levels: the judge of a frame'),
    'core/vp_detect': ('0', 'thresholds, the state of one look, its resting level, the median of a calibration, when the siren is due'),
    'core/vp_txtrack': ('0', 'which confirmations belong to one transmission, one per band'),
    'core/vp_watchdog': ('0', 'a carrier that never goes away is silenced'),
    'core/vp_telemetry': ('0', 'the counters of the radar and its last hit'),
    'core/vp_history': ('0', 'the last sixteen transmissions'),
    'core/vp_feedback': ('0', 'the plan and the percent of a calibration, the rhythm of the sonar'),
    'core/vp_present': ('0', 'frequency and level for the screen'),
    'core/vp_keys': ('0', 'what every key of the radar does, the pages of the list of the keys, the three quick OK'),
    'core/vp_siren': ('0', 'the built-in sounds as functions of time: siren, walkie-talkie, settings, goodbye'),
    'core/vp_melody': ('0', 'the melody of a .csv: the format, its limits, the table of steps, the frame of a moment'),
    'core/vp_melody_fmf': ('0', 'the notes of a .fmf turned into the same table'),
    'core/vp_cc1101': ('0', 'the CC1101 in numbers: headers, status, frequency word, level, preset, oscillator core'),
    'core/vp_cfgtext': ('0', 'the text of uplink.cfg'),
    'core/vp_prefs': ('0', 'the text of settings.cfg, read with patience'),
    'core/vp_csvlog': ('0', 'the lines of a report, their header, the names of the files'),
    'core/vp_reader': ('0', 'a report in words, for the screen'),
    'core/vp_sheet': ('0', 'a whole report as a page of text, the newest first'),
    'core/vp_pack': ('0', 'a report file packed into a link, so that a phone gets it back byte for byte'),
    'core/vp_tag': ('0', 'the NFC tag that carries it: its files, its answers'),
    'core/vp_datetime': ('0', 'date and time, and whether the clock was ever set'),
    'core/vp_nmea': ('0', 'the sentences of a GPS'),
    'core/vp_safemode': ('0', 'the crash record: its line, what it switches off'),
    'core/vp_trace': ('0', 'one line of the run trace'),
    'core/vp_settings_rows': ('0', 'the 28 rows of the settings, their labels and values'),
    'core/vp_settings_nav': ('0', 'the selection and the window of the settings list, in pixels'),
    'core/vp_settings_text': ('0', 'the numbers of the settings screen'),
    'platform/vp_state': ('1', '`VineApp`, the memory the threads share, and the copy the screens draw from'),
    'platform/vp_input': ('1', 'the key events of the firmware as the ones of `core/`'),
    'platform/vp_alert': ('1', 'light, vibration, sonar, the call for a sound, Stealth'),
    'platform/vp_sound': ('1', 'every sound, played by a timer of the firmware: who goes first, who gives way'),
    'platform/vp_melody_store': ('1', 'the melodies on the card: browsing folders, trying, keeping'),
    'platform/vp_radio': ('1', 'listening: the levels of one or two frequencies in turns, a window of a calibration'),
    'platform/vp_radio_hal': ('1', "the Flipper's own CC1101 or a module on the header behind one interface: probe, tune, lock, failover"),
    'platform/vp_cc1101_spi': ('1', 'one complete access to a CC1101 over SPI per function'),
    'platform/vp_power': ('1', 'the 5 V of the header, shared by the module and the GPS'),
    'platform/vp_storage': ('1', 'uplink.cfg and settings.cfg: saved through a temporary file, recovered after a power cut'),
    'platform/vp_datadir': ('1', 'the folders of the app, made when a write needs them; the assets copied to the card'),
    'platform/vp_csvlog_file': ('1', 'the file of a report: buffer, writes, names; Clear Reports'),
    'platform/vp_reports': ('1', 'the reports on the card: the next older or newer one, reading it'),
    'platform/vp_nfc': ('1', 'the open report as an NFC tag, on the chip of the Flipper'),
    'platform/vp_lang_store': ('1', 'a language pack read from the card'),
    'platform/vp_diag': ('1', 'the crash record and the run trace on the card'),
    'platform/vp_sysinfo': ('1', 'free memory, firmware, size of the app'),
    'workers/vp_radio_worker': ('2', 'the radio thread: where to listen next, what was heard, the wishes of the screens'),
    'workers/vp_radio_tx': ('2', 'a transmission: its alert, its channel, its end'),
    'workers/vp_radio_log': ('2', 'what the radio thread writes into the report'),
    'workers/vp_radio_files': ('2', 'clearing the uplink list'),
    'workers/vp_calibration': ('2', 'the quick and the full calibration, the discovery of stations'),
    'workers/vp_gps': ('2', 'the GPS thread'),
    'ui/vp_view_radar': ('3', 'the radar: its keys, its refresh'),
    'ui/vp_view_settings': ('3', 'the settings: keys, choices'),
    'ui/vp_settings_page': ('3', 'the texts that open under a row of the settings: a report, the About page'),
    'ui/vp_radar_draw': ('3', 'the picture of the radar, of a calibration, of a detection, of the list of the keys'),
    'ui/vp_settings_draw': ('3', 'the picture of the settings'),
    'ui/vp_widgets': ('3', 'switch, value, button, badge in one bit per pixel'),
    'app/vp_app': ('4', 'start, tick, shutdown, starting again after a reset'),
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
        rows.append(f"| {layer} | {names} | {text} | {lines} | {', '.join(f'`{d}`' for d in sorted(deps)) or '–'} |")
    entry = APP / "tetra_sniffer.c"
    rows.append(f"| 4 | `tetra_sniffer.c` | the entry point | {len(entry.read_text(encoding='utf-8').splitlines())} | "
                f"{', '.join(f'`{d}`' for d in sorted(includes(entry))) or '–'} |")
    return "\n".join(rows)


# ----------------------------------------------------------------------------------------------------- build info
def build_info() -> dict[str, str]:
    path = DIST / "BUILD_INFO.txt"
    if not path.is_file():
        raise Problem("dist/BUILD_INFO.txt is missing (it is written when the .fap is built)")
    info = dict(line.split("=", 1) for line in path.read_text(encoding="utf-8").splitlines() if "=" in line)
    for key in ("release_size", "release_sha256", "build_status", "build_controls", "build_stamp"):
        if key not in info:
            raise Problem(f"dist/BUILD_INFO.txt has no `{key}=` line")
    if not re.fullmatch(r"20\d{10}", info["build_stamp"]):
        raise Problem(f"dist/BUILD_INFO.txt: build_stamp={info['build_stamp']!r} is not YYYYMMDDHHMM")
    fap = DIST / RELEASE_FAP
    if not fap.is_file():
        raise Problem(f"dist/{RELEASE_FAP} is missing")
    if hashlib.sha256(fap.read_bytes()).hexdigest() != info["release_sha256"] or fap.stat().st_size != int(info["release_size"]):
        raise Problem(f"dist/BUILD_INFO.txt does not describe dist/{fap.name}")
    if f"{app_version()}.{info['build_stamp']}".encode() not in fap.read_bytes():
        raise Problem(f"dist/{fap.name} does not carry the version {app_version()}.{info['build_stamp']}")
    return info


def app_version() -> str:
    match = re.search(r'#define APP_VERSION "([^"]+)"', (APP / "core" / "vp_config.h").read_text(encoding="utf-8"))
    if match is None:
        raise Problem("APP_VERSION is not defined in tetra_sniffer/core/vp_config.h")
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
        if int(kb.group(1)) + int(kb.group(2)) < entries:
            raise Problem(f"the KB log has {kb.group(1)} + {kb.group(2)} blocks for {entries} entries")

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
        v["REL_SIZE"], v["REL_SHA"] = fmt(int(info["release_size"])), info["release_sha256"]
        v["BUILD_STATUS"], v["BUILD_CONTROLS"] = info["build_status"], info["build_controls"]
        v["BUILD_STAMP"] = info["build_stamp"]
        v["VERSION_FULL"] = f"{app_version()}.{info['build_stamp']}"
        # the image the loader copies into RAM (.text + .rodata + .data), measured by tests/verify_fap.py on the release .fap
        verify = LOGS / "fap_verify_release.log"
        lines = verify.read_text(encoding="utf-8").splitlines() if verify.is_file() else []
        if not lines or lines[0] != f"TREE {digest}" or any(line.startswith("FAIL") for line in lines):
            raise Problem("dist/verification/fap_verify_release.log is missing, stale or reports a failure")
        image = one(lines, r"^sections .*image=(\d+)$", "fap_verify_release")
        if int(image.group(1)) > 82000:
            raise Problem(f"the release image is {image.group(1)} B, over the limit of 82,000 B")
        v["REL_IMAGE"] = fmt(int(image.group(1)))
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
def in_language_of(doc: str, values: dict[str, str]) -> dict[str, str]:
    """The documents of ghid/ are in Romanian: thousands are separated by points there."""
    if not doc.startswith("ghid/"):
        return values
    return {name: value.replace(",", ".") if re.fullmatch(r"\d{1,3}(,\d{3})+", value) else value for name, value in values.items()}


def render(text: str, values: dict[str, str], doc: str, record: list[dict[str, str]]) -> str:
    values = in_language_of(doc, values)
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
        values = compute(need_build=build_ready or bool(used & {"REL_SIZE", "REL_SHA", "REL_IMAGE", "BUILD_STATUS", "BUILD_CONTROLS", "BUILD_STAMP", "VERSION_FULL"}), strict=False)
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
