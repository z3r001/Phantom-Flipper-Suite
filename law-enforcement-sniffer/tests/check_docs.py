#!/usr/bin/env python3
"""Checks that the documents have what a reader looks for and agree with the code.

  * CHANGELOG.yaml    valid YAML, SemVer in descending order, the same fields in every version, unique ids (VP-nnn)
  * README.md         install, keys, alerts, settings, build, layers, compatibility, tests, author and licence, in that order
  * KNOWLEDGE_BASE.md every entry goes Problem, Symptoms & Logs, Root Cause, Code Solution, Verification & Debugging Loop and ends
                      with commands that can be run
  * the numbers       one version everywhere, dist/SOURCES.sha256 equal to the files of law_enforcement_sniffer/ and its SHA-256 (the
                      "source tree digest") in README and CHANGELOG, every source file in the module table of the knowledge base, no
                      open placeholder, every number tied to the log of a run (tests/fill_doc_tokens.py --check), CHANGELOG.md
                      equal to what CHANGELOG.yaml gives
  * the release       dist/law_enforcement_sniffer.fap, or without it (a checkout from GitHub: the .fap is an asset of the release)
                      dist/BUILD_INFO.txt: the documents give its size and SHA-256
  * the PDF manuals   ../docs/manual/*.pdf name this version and this build (needs pypdf; skipped without it)
Usage (repository root):  python3 tests/check_docs.py
Exit code 0 = every check passed. Without PyYAML the CHANGELOG is skipped and the rest still runs.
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
                if not re.fullmatch(r"VP-\d{3}", ident) or len(description) < 12 or not description.endswith("."):
                    weak.append(ident or "?")
    check(len(ids) == len(set(ids)) and len(ids) > 0, "all %d issue ids are unique" % len(ids))
    check(not weak, "every id looks like VP-nnn and has a whole sentence %s" % (weak or ""))

    top = versions[0] if versions else {}
    top_text = yaml.safe_dump(top)
    return str(top.get("version", "")), top_text


# ------------------------------------------------------------------------------------------ README
def check_readme() -> None:
    text = read("README.md")
    wanted = ["Install", "The radar", "When it alerts", "Settings", "Your own siren", "Reports and GPS", "Files on the card", "Build", "Inside",
              "Compatibility", "Tests", "Author and licence"]
    found = re.findall(r"^## (.+)$", text, flags=re.M)
    missing = [name for name in wanted if name not in found]
    check(not missing, "README has the sections a reader looks for %s" % (missing or ""))
    check([name for name in found if name in wanted] == wanted, "README sections are in the usual order")
    check("./fbt fap_law_enforcement_sniffer" in text, "README gives the build command")
    links = [link for link in re.findall(r"\]\(([^)#]+)\)", text) if "://" not in link and not link.startswith("mailto:")]
    dead = [link for link in links if not (ROOT / link).exists() and link != "dist/" + RELEASE_FAP]
    check(not dead, "every file README links to exists %s" % (dead or ""))


# ------------------------------------------------------------------------------------------ KB
LOOP = ["**Problem**", "**Symptoms & Logs**", "**Root Cause**", "**Code Solution**", "**Verification & Debugging Loop**"]


def check_kb() -> None:
    text = read("KNOWLEDGE_BASE.md")
    entries = list(re.finditer(r"^### Q(\d+)\. (.+?)\n(.*?)(?=^### Q|^## |\Z)", text, flags=re.S | re.M))
    numbers = [int(m.group(1)) for m in entries]
    check(len(numbers) > 0 and len(numbers) == len(set(numbers)), "KB: every entry has a number of its own (%d entries)" % len(numbers))
    lost = sorted({int(q) for q in re.findall(r"\bQ(\d+)\b", text)} - set(numbers))
    check(not lost, "KB: no entry refers to one that does not exist %s" % (lost or ""))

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
GENERATED_DOCS = ["README.md", "KNOWLEDGE_BASE.md", "KNOWN_ISSUES.md", "CHANGELOG.yaml", "CHANGELOG.md", "ghid/Ghid_setari.md", "ghid/Audit.md"]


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
RELEASE_FAP = "law_enforcement_sniffer.fap"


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
    for name, pattern in (("README.md", r"\*\*Current version: ([\d.]+)\*\*"), ("KNOWN_ISSUES.md", r"^# .*?(\d+\.\d+\.\d+)"), ("ghid/Audit.md", r"^# .*?(\d+\.\d+\.\d+)"), ("ghid/Ghid_setari.md", r"\*\*Versiunea ([\d.]+)\*\*")):
        found = re.search(pattern, read(name), flags=re.M)
        check(found is not None and found.group(1) == app_version, "%s names version %s" % (name, app_version))
    kb = re.search(r"^# .*\(v([^)]+)\)", read("KNOWLEDGE_BASE.md"), flags=re.M)
    check(kb is not None and kb.group(1) == app_version, "KNOWLEDGE_BASE.md title version == APP_VERSION")

    # dist/SOURCES.sha256 lists every file of law_enforcement_sniffer/ with its SHA-256; its own SHA-256 is the "source tree digest"
    dist = ROOT / "dist"
    readme_text, kb_text = read("README.md"), read("KNOWLEDGE_BASE.md")
    listing = dist / "SOURCES.sha256"
    expected = "".join("%s  %s\n" % (digest(p, "sha256"), p.relative_to(ROOT).as_posix()) for p in source_files())
    check(listing.is_file() and listing.read_text(encoding="utf-8") == expected,
          "dist/SOURCES.sha256 lists exactly the %d files of law_enforcement_sniffer/ with their SHA-256" % len(source_files()))
    tree = digest(listing, "sha256") if listing.is_file() else ""
    quoted = re.search(r"Source tree digest `([0-9a-f]{64})`", readme_text)
    check(quoted is not None and quoted.group(1) == tree, "README gives the source tree digest")
    if top_text:
        check(tree in top_text.replace("\n", " "), "the newest CHANGELOG entry quotes the source tree digest")

    # every source file is in the module table of the knowledge base, and no document names one that does not exist
    sources = [p.relative_to(APP).as_posix() for p in source_files() if p.suffix in (".c", ".h")]
    missing = [name for name in sources if name not in kb_text]
    check(not missing, "the module table of the knowledge base (Q32) has every source file %s" % (missing or ""))
    listed = set(re.findall(r"`((?:core|platform|workers|ui|app)/vp_[a-z_]+\.[ch])`", readme_text + kb_text))
    stale = sorted(name for name in listed if name not in sources)
    check(not stale, "no document names a source file that does not exist %s" % (stale or ""))

    # The .fap is an asset of the GitHub release and is not kept in Git: a checkout has dist/BUILD_INFO.txt, the record of that build,
    # a delivered project has both. The documents are checked against whichever is there.
    info_path = dist / "BUILD_INFO.txt"
    info = dict(l.split("=", 1) for l in info_path.read_text(encoding="utf-8").splitlines() if "=" in l) if info_path.is_file() else {}
    stamp, sha, size = info.get("build_stamp", ""), info.get("release_sha256", ""), info.get("release_size", "")
    check(info.get("version") == app_version and re.fullmatch(r"20\d{10}", stamp) is not None and re.fullmatch(r"[0-9a-f]{64}", sha) is not None and size.isdigit(),
          "dist/BUILD_INFO.txt is the record of version %s: stamp, size, SHA-256" % app_version)
    others = sorted(p.name for p in dist.glob("*.fap") if p.name != RELEASE_FAP)
    check(not others, "dist/ holds no other .fap than %s %s" % (RELEASE_FAP, others or ""))
    fap = dist / RELEASE_FAP
    if fap.is_file():
        check(digest(fap, "sha256") == sha and str(fap.stat().st_size) == size, "dist/%s is the file of that record" % RELEASE_FAP)
    sums = dist / "SHA256SUMS"
    check(sums.is_file() and sums.read_text(encoding="utf-8") == "%s  %s\n" % (sha, RELEASE_FAP), "dist/SHA256SUMS names %s" % RELEASE_FAP)
    row = re.search(r"^\| Release `\.fap` \| `dist/law_enforcement_sniffer\.fap`, ([\d,]+) B, SHA-256 `([0-9a-f]{64})`", readme_text, flags=re.M)
    check(row is not None and row.group(1).replace(",", "") == size and row.group(2) == sha, "README gives the size and the SHA-256 of the release")
    check("`%s.%s`" % (app_version, stamp) in readme_text, "README gives the full version %s.%s" % (app_version, stamp))
    if top_text:
        check(sha in top_text.replace("\n", " "), "the newest CHANGELOG entry gives the SHA-256 of the release")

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


def check_manuals() -> None:
    """The two PDF manuals are printed by tools/manual/manual.py: after a new build they have to be printed again."""
    try:
        from pypdf import PdfReader  # type: ignore
    except ImportError:
        print("SKIP: the PDF manuals (pypdf not installed): pip install pypdf")
        return
    version = re.search(r'#define\s+APP_VERSION\s+"([^"]+)"', (APP / "core" / "vp_config.h").read_text(encoding="utf-8")).group(1)
    info = dict(l.split("=", 1) for l in read("dist/BUILD_INFO.txt").splitlines() if "=" in l)
    for language in ("en", "ro"):
        path = ROOT.parent / "docs" / "manual" / ("law-enforcement-sniffer-manual-%s.pdf" % language)
        if not path.is_file():
            print("SKIP: %s is not in this copy" % path.name)
            continue
        manual = PdfReader(path)
        last = re.sub(r"\s+", "", manual.pages[-1].extract_text())
        check(version in (manual.metadata.title or "") and "%s.%s" % (version, info.get("build_stamp")) in last and info.get("release_sha256", "-") in last,
              "%s is the manual of version %s, of this build" % (path.name, version))


def main() -> int:
    top_version, top_text = check_changelog()
    check_readme()
    check_kb()
    check_consistency(top_version, top_text)
    check_manuals()
    check_documents_complete()
    print("PASS: all document checks" if FAILED == 0 else "FAIL: %d document check(s) failed" % FAILED)
    return 1 if FAILED else 0


if __name__ == "__main__":
    raise SystemExit(main())
