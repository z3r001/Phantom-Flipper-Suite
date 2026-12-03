#!/usr/bin/env python3
"""Checks that the documents keep the required structure and agree with the code.

What it enforces (so that a later edit cannot silently drop it):
  * CHANGELOG.yaml  - valid YAML, SemVer versions in descending order, every version has
                      version / release_date / added / fixed / breaking_changes / deprecated / roadmap,
                      every added / fixed entry has a unique id (VP-nnn) and a technical description.
  * README.md       - the required sections: prompt refactoring, overview + architecture, build / install /
                      configuration, requirement specification (basic -> enterprise), code standards,
                      security principles, compatibility matrix.
  * KNOWLEDGE_BASE.md - the three agent sections ([Agent-Core], [Agent-Runtime], [Agent-Tooling]) and, for
                      every entry, the loop Problem -> Symptoms & Logs -> Root Cause -> Code Solution ->
                      Verification & Debugging Loop, in that order, with a runnable block in the last part.
  * consistency     - one version everywhere (core/vp_config.h, manifest, CHANGELOG, README, KB),
                      dist/SOURCES.sha256 equal to the real files of law_enforcement_sniffer/, its SHA-256 (the "source tree
                      digest") quoted in the documents, every source file named in the README module map and in KB Q32,
                      the number of contracts / scenarios quoted, no open placeholder, every quoted number tied to a
                      run log (tests/fill_doc_tokens.py --check) and CHANGELOG.md equal to what CHANGELOG.yaml produces.
                      Two kinds of tree are told apart (audit finding VP-AUD-005): a SOURCE SNAPSHOT has no .fap in
                      dist/ (the check passes and no document may quote a release .fap); a RELEASE ARTIFACT has exactly
                      one, and the documents must quote its size and SHA-256.
Usage (repository root):  python3 tests/check_docs.py
Exit code 0 = every check passed. PyYAML is needed for the CHANGELOG checks (pip install pyyaml); without it
those checks are reported as SKIP and the rest still runs.
"""
from __future__ import annotations

import datetime
import hashlib
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FAILED = 0


def check(ok: bool, message: str) -> None:
    global FAILED
    print(("PASS: " if ok else "FAIL: ") + message)
    if not ok:
        FAILED += 1


def read(name: str) -> str:
    return (ROOT / name).read_text(encoding="utf-8")


def digest(path: Path, algorithm: str) -> str:
    return hashlib.new(algorithm, path.read_bytes()).hexdigest()


# ------------------------------------------------------------------------------------------ CHANGELOG
def check_changelog() -> tuple[str, str]:
    try:
        import yaml  # type: ignore
    except ImportError:
        print("SKIP: CHANGELOG checks (PyYAML not installed): pip install pyyaml")
        match = re.search(r'^  - version: "([^"]+)"', read("CHANGELOG.yaml"), flags=re.M)
        return (match.group(1) if match else ""), ""

    text = read("CHANGELOG.yaml")
    data = yaml.safe_load(text)
    versions = data.get("versions", []) if isinstance(data, dict) else []
    check(len(versions) > 0, "CHANGELOG.yaml is valid YAML with a `versions` list (%d versions)" % len(versions))

    required = ["version", "release_date", "added", "fixed", "breaking_changes", "deprecated", "roadmap"]
    missing = [(v.get("version"), [k for k in required if k not in v]) for v in versions if any(k not in v for k in required)]
    check(not missing, "every version has version / release_date / added / fixed / breaking_changes / deprecated / roadmap %s" % (missing or ""))

    semver = re.compile(r"^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)$")
    numbers = [str(v.get("version")) for v in versions]
    check(all(semver.match(n) for n in numbers), "every version is SemVer (MAJOR.MINOR.PATCH)")
    tuples = [tuple(int(p) for p in n.split(".")) for n in numbers if semver.match(n)]
    check(tuples == sorted(tuples, reverse=True) and len(set(tuples)) == len(tuples), "versions are strictly descending")

    dates_ok = True
    previous = None
    for v in versions:
        try:
            day = datetime.date.fromisoformat(str(v["release_date"]))
        except (ValueError, KeyError):
            dates_ok = False
            break
        if previous is not None and day > previous:
            dates_ok = False
        previous = day
    check(dates_ok, "release_date is an ISO date and never increases going down the file")

    ids: list[str] = []
    weak: list[str] = []
    for v in versions:
        for key in ("added", "fixed", "deprecated"):
            for entry in v.get(key) or []:
                if key == "deprecated" and not isinstance(entry, dict):
                    continue  # a plain text note; an entry with an id is checked like the others
                ident = str(entry.get("id", ""))
                ids.append(ident)
                description = " ".join(str(entry.get("description", "")).split())
                if not re.fullmatch(r"VP-\d{3}", ident) or len(description) < 40:
                    weak.append(ident or "?")
    check(len(ids) == len(set(ids)) and len(ids) > 0, "all %d issue ids are unique" % len(ids))
    check(not weak, "every id looks like VP-nnn and has a technical description %s" % (weak or ""))

    top = versions[0] if versions else {}
    top_text = yaml.safe_dump(top)
    return str(top.get("version", "")), top_text


# ------------------------------------------------------------------------------------------ README
def check_readme() -> None:
    text = read("README.md")
    wanted = [
        ("prompt refactoring", r"^## 0\. The task, restated \(prompt refactoring\)"),
        ("overview and architecture", r"^## 1\. Overview and architecture"),
        ("build / install / configure", r"^## 2\. Build, install, configure"),
        ("requirement specification (basic to enterprise)", r"^## 3\. Requirement specification \(basic to enterprise\)"),
        ("code standards", r"^## 4\. Code standards"),
        ("security principles", r"^## 5\. Security principles"),
        ("compatibility matrix", r"^## 6\. Compatibility matrix"),
    ]
    positions = []
    for label, pattern in wanted:
        match = re.search(pattern, text, flags=re.M)
        check(match is not None, "README section: " + label)
        positions.append(match.start() if match else -1)
    check(positions == sorted(positions), "README sections are in the required order")
    check("./fbt fap_law_enforcement_sniffer" in text, "README gives the compile command ./fbt fap_law_enforcement_sniffer")
    levels = [line for line in text.splitlines() if line.startswith("| Basic") or line.startswith("| Intermediate") or line.startswith("| Enterprise")]
    check(any(l.startswith("| Basic") for l in levels) and any(l.startswith("| Enterprise") for l in levels),
          "README specification table runs from Basic to Enterprise")


# ------------------------------------------------------------------------------------------ KB
LOOP = ["**Problem**", "**Symptoms & Logs**", "**Root Cause**", "**Code Solution**", "**Verification & Debugging Loop**"]


def check_kb() -> None:
    text = read("KNOWLEDGE_BASE.md")
    agents = [m.start() for m in re.finditer(r"^## \[Agent-(Core|Runtime|Tooling)\]", text, flags=re.M)]
    names = re.findall(r"^## \[Agent-(Core|Runtime|Tooling)\]", text, flags=re.M)
    check(names == ["Core", "Runtime", "Tooling"], "KB has the sections [Agent-Core], [Agent-Runtime], [Agent-Tooling] in that order")

    entries = list(re.finditer(r"^### Q(\d+)\. (.+?)\n(.*?)(?=^### Q|^## \[Agent|\Z)", text, flags=re.S | re.M))
    numbers = [int(m.group(1)) for m in entries]
    check(len(numbers) == len(set(numbers)) and sorted(numbers) == list(range(1, len(numbers) + 1)),
          "KB question numbers are unique and contiguous (%d entries)" % len(numbers))
    check(all(any(a < m.start() for a in agents) for m in entries), "every KB entry sits under an agent section")

    bad_order: list[str] = []
    no_block: list[str] = []
    for m in entries:
        body = m.group(3)
        found = []
        for label in LOOP:
            lines = [i for i, line in enumerate(body.splitlines()) if line.startswith(label)]
            found.append(lines[0] if lines else -1)
        if -1 in found or found != sorted(found):
            bad_order.append("Q" + m.group(1))
            continue
        tail = body[body.index(LOOP[-1]):]
        if "```" not in tail:
            no_block.append("Q" + m.group(1))
    check(not bad_order, "every KB entry follows Problem -> Symptoms & Logs -> Root Cause -> Code Solution -> Verification & Debugging Loop %s" % (bad_order or ""))
    check(not no_block, "every KB entry has a code block in its Verification & Debugging Loop %s" % (no_block or ""))


# ------------------------------------------------------------------------------------------ placeholders, quoted values
GENERATED_DOCS = ["README.md", "KNOWLEDGE_BASE.md", "KNOWN_ISSUES.md", "GITHUB_UPLOAD.md", "CHANGELOG.yaml", "CHANGELOG.md"]


def check_documents_complete() -> None:
    missing = [name for name in GENERATED_DOCS if not (ROOT / name).is_file()]
    check(not missing, "all documents exist: %s %s" % (", ".join(GENERATED_DOCS), missing or ""))
    open_tokens = {}
    for name in GENERATED_DOCS:
        if (ROOT / name).is_file():
            found = sorted(set(re.findall(r"\{\{[A-Z0-9_]+\}\}|@@[A-Z_]+@@", read(name))))
            if found:
                open_tokens[name] = found
    check(not open_tokens, "no document has an open placeholder %s" % (open_tokens or ""))
    generator = subprocess.run([sys.executable, "-I", str(ROOT / "tests" / "gen_changelog_md.py"), "--check"], cwd=ROOT, text=True, capture_output=True, check=False)
    check(generator.returncode == 0, "CHANGELOG.md is the short form of CHANGELOG.yaml (python3 tests/gen_changelog_md.py)")
    values = subprocess.run([sys.executable, "-I", str(ROOT / "tests" / "fill_doc_tokens.py"), "--check"], cwd=ROOT, text=True, capture_output=True, check=False)
    message = (values.stdout + values.stderr).strip().splitlines()
    check(values.returncode == 0, "every number quoted in the documents comes from a run log of this source tree: %s" % (message[-1] if message else "no output"))


# ------------------------------------------------------------------------------------------ consistency
APP = ROOT / "law_enforcement_sniffer"


def scenario_count(text: str) -> int:
    """Scenarios of the default build: the table entries that are not inside an #if ... #endif (the scenario `probes_off` exists only in the build with both probes compiled out)."""
    start = text.index("static const Scenario")  if "static const Scenario" in text else text.index("{\"")
    depth, count = 0, 0
    for line in text[start:].splitlines():
        stripped = line.strip()
        if stripped.startswith("#if"):
            depth += 1
        elif stripped.startswith("#endif"):
            depth = max(0, depth - 1)
        elif stripped.startswith("};"):
            break
        elif depth == 0:
            count += len(re.findall(r'\{"\w+", s_\w+\}', stripped))
    return count


def source_files() -> list[Path]:
    return sorted((p for p in APP.rglob("*") if p.is_file()), key=lambda p: p.relative_to(ROOT).as_posix())


def check_consistency(top_version: str, top_text: str) -> None:
    source = (APP / "core" / "vp_config.h").read_text(encoding="utf-8")
    match = re.search(r'#define\s+APP_VERSION\s+"([^"]+)"', source)
    app_version = match.group(1) if match else ""
    manifest = re.search(r'fap_version\s*=\s*"([^"]+)"', (APP / "application.fam").read_text(encoding="utf-8"))
    check(manifest is not None and manifest.group(1) == app_version, "application.fam fap_version == APP_VERSION (%s)" % app_version)
    check(top_version == app_version, "newest CHANGELOG version == APP_VERSION (%s)" % app_version)
    readme = re.search(r"\*\*Current version: ([^*]+)\*\*", read("README.md"))
    check(readme is not None and readme.group(1) == app_version, "README current version == APP_VERSION")
    kb = re.search(r"^# .*\(v([^)]+)\)", read("KNOWLEDGE_BASE.md"), flags=re.M)
    check(kb is not None and kb.group(1) == app_version, "KNOWLEDGE_BASE.md title version == APP_VERSION")

    # dist/SOURCES.sha256 lists every file of law_enforcement_sniffer/ with its SHA-256; its own SHA-256 is the "source tree digest"
    dist = ROOT / "dist"
    gaps_text = read("README.md")
    listing = dist / "SOURCES.sha256"
    expected = "".join("%s  %s\n" % (digest(p, "sha256"), p.relative_to(ROOT).as_posix()) for p in source_files())
    check(listing.is_file() and listing.read_text(encoding="utf-8") == expected,
          "dist/SOURCES.sha256 lists exactly the %d files of law_enforcement_sniffer/ with their SHA-256" % len(source_files()))
    tree = digest(listing, "sha256") if listing.is_file() else ""
    quoted = re.search(r"Source tree digest `([0-9a-f]{64})`", gaps_text)
    check(quoted is not None and quoted.group(1) == tree, "README section 7 quotes the source tree digest")
    if top_text:
        check(tree in top_text.replace("\n", " "), "the newest CHANGELOG entry quotes the source tree digest")

    # every source file is named in the README module map and in KB Q32 (and no stale file name is listed)
    readme_text, kb_text = read("README.md"), read("KNOWLEDGE_BASE.md")
    sources = [p.relative_to(APP).as_posix() for p in source_files() if p.suffix in (".c", ".h")]
    for label, text in (("README module map", readme_text), ("KB Q32 module table", kb_text)):
        missing = [name for name in sources if name not in text]
        check(not missing, "%s names every source file %s" % (label, missing or ""))
    listed = set(re.findall(r"`((?:core|platform|workers|ui|app)/vp_[a-z_]+\.[ch])`", readme_text + kb_text))
    stale = sorted(name for name in listed if name not in sources)
    check(not stale, "no document names a source file that does not exist %s" % (stale or ""))

    # A release artifact carries exactly one .fap. 1.2: the binaries live in the GitHub Release, not in the Git tree (.gitignore), so a
    # checkout from GitHub carries no .fap but still carries dist/BUILD_INFO.txt, the record of the release that was built from
    # these sources (its size and SHA-256, the same ones the documents quote and dist/SHA256SUMS lists): the documents are then
    # checked against that record. A source snapshot without a record carries no .fap and no document may quote one.
    faps = sorted(dist.glob("*.fap")) if dist.is_dir() else []
    check(len(faps) <= 1, "dist/ holds at most one .fap (%d found)" % len(faps))
    quoted_rows = [line for line in gaps_text.splitlines() if line.startswith("| Release `.fap`")]
    info_path = dist / "BUILD_INFO.txt"
    info = dict(l.split("=", 1) for l in info_path.read_text(encoding="utf-8").splitlines() if "=" in l) if info_path.is_file() else {}
    stamp = info.get("build_stamp", "")
    full = "%s.%s" % (app_version, stamp)
    artifact = None  # (file name, SHA-256, size, where the numbers come from)
    if len(faps) == 1:
        artifact = (faps[0].name, digest(faps[0], "sha256"), faps[0].stat().st_size, "dist/%s" % faps[0].name)
    elif not faps and {"release_size", "release_sha256", "build_stamp"} <= set(info):
        check(info.get("version") == app_version, "dist/BUILD_INFO.txt records the release of this version (%s, record says %s)" % (app_version, info.get("version")))
        check(re.fullmatch(r"[0-9a-f]{64}", info["release_sha256"]) is not None and info["release_size"].isdigit(),
              "dist/BUILD_INFO.txt: release_size and release_sha256 are a number and a SHA-256")
        if re.fullmatch(r"[0-9a-f]{64}", info["release_sha256"]) and info["release_size"].isdigit():
            artifact = ("law_enforcement_sniffer_%s_api87.1.fap" % full, info["release_sha256"], int(info["release_size"]), "dist/BUILD_INFO.txt (the .fap is the asset of the GitHub Release)")
    if artifact is None:
        check(not quoted_rows, "source snapshot (no .fap in dist/): README section 7 does not quote a release .fap")
        check(not re.search(r"Release `\.fap`[^\n]*\d{2},\d{3} B", gaps_text), "source snapshot: no document quotes the size of a .fap as a measured result")
    else:
        name, sha, size, source_of_numbers = artifact
        sums = dist / "SHA256SUMS"
        check(sums.is_file() and ("%s  %s" % (sha, name)) in sums.read_text(encoding="utf-8"), "dist/SHA256SUMS matches %s" % name)
        row = re.search(r"Release `\.fap`.*?[|,] ([\d,]+) B, SHA-256 `([0-9a-f]{64})`", gaps_text)  # 2.0: "`dist/<file>`, <size> B" in one cell
        check(row is not None and row.group(2) == sha and int(row.group(1).replace(",", "")) == size,
              "release artifact: README section 7 quotes the size and SHA-256 of %s" % source_of_numbers)
        # 1.1: the build carries its stamp (YYYYMMDDHHMM): in the name of the file, in dist/BUILD_INFO.txt and in the README
        check(re.fullmatch(r"20\d{10}", stamp) is not None and name == "law_enforcement_sniffer_%s_api87.1.fap" % full,
              "release artifact: the name of the .fap carries the version and the build stamp of dist/BUILD_INFO.txt (%s)" % name)
        check(bool(stamp) and ("`%s`" % full) in read("README.md") and ("`dist/%s`" % name) in gaps_text,
              "release artifact: README quotes the full version %s and README section 7 names the file" % full)
        if top_text:
            check(sha in top_text.replace("\n", " "), "the newest CHANGELOG entry quotes the SHA-256 of the release .fap")

    # numbers quoted in the documents
    run = subprocess.run([sys.executable, "-I", str(ROOT / "tests" / "check_source_contracts.py")],
                         cwd=ROOT, text=True, capture_output=True, check=False)
    passes = [l for l in run.stdout.splitlines() if l.startswith("PASS:")]
    contracts = len(passes) - 1  # the last PASS line is the summary
    check(run.returncode == 0 and contracts > 0, "check_source_contracts.py passes (%d contracts)" % contracts)
    scenarios = scenario_count(read("tests/sim/scenarios.c"))
    pairs: set[tuple[str, str]] = set()
    for name in ("README.md", "KNOWLEDGE_BASE.md"):
        doc = read(name)
        for number in re.findall(r"(\d+) source-level contracts|(\d+) contracts", doc):
            value = int(number[0] or number[1])
            check(value == contracts, "%s says %d contracts (actual %d)" % (name, value, contracts))
        for number in re.findall(r"\b(\d+) (?:simulation )?scenarios\b", doc):
            check(int(number) == scenarios, "%s says %s scenarios (actual %d)" % (name, number, scenarios))
        pairs.update(re.findall(r"(\d+) scenarios, ([\d,]+) checks", doc))
    # ASan and TSan totals differ by a few: some checks sit in loops that run until a real-time condition holds
    check(len(pairs) <= 2 and len({p[0] for p in pairs}) == 1, "the documents quote one scenario count and at most two check totals (ASan / TSan) %s" % sorted(pairs))


def main() -> int:
    top_version, top_text = check_changelog()
    check_readme()
    check_kb()
    check_consistency(top_version, top_text)
    check_documents_complete()
    print("PASS: all document checks" if FAILED == 0 else "FAIL: %d document check(s) failed" % FAILED)
    return 1 if FAILED else 0


if __name__ == "__main__":
    raise SystemExit(main())
