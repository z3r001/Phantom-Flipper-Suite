#!/usr/bin/env python3
"""Writes CHANGELOG.md, the short readable form of CHANGELOG.yaml (the YAML file stays the source and keeps the full technical text).

Usage (repository root):  python3 tests/gen_changelog_md.py          writes CHANGELOG.md
                          python3 tests/gen_changelog_md.py --check  exits 1 when CHANGELOG.md is not what the YAML file produces
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LIMIT = 280


def short(text: str) -> str:
    flat = " ".join(str(text).split())
    match = re.search(r"(?<=[a-z0-9\)`])\. (?=[A-Z(`])", flat)
    sentence = flat[: match.start() + 1] if match else flat
    if len(sentence) > LIMIT:
        sentence = sentence[: sentence.rfind(" ", 0, LIMIT)].rstrip(" ,;:") + " ..."
    return sentence


def build() -> str:
    import yaml  # type: ignore

    data = yaml.safe_load((ROOT / "CHANGELOG.yaml").read_text(encoding="utf-8"))
    out = [
        "# Changelog",
        "",
        "Vine Politia PRO. Generated from `CHANGELOG.yaml` by `tests/gen_changelog_md.py`: do not edit it by hand. The YAML file keeps the full technical text of every entry",
        "(the first sentence is shown here) and the unique id of every change.",
        "",
    ]
    for version in data["versions"]:
        out += [f"## {version['version']} - {version['release_date']}", ""]
        for key, title in (("added", "Added"), ("fixed", "Fixed")):
            entries = version.get(key) or []
            if entries:
                out += [f"### {title}", ""]
                out += [f"- **{entry['id']}** - {short(entry['description'])}" for entry in entries]
                out.append("")
        for key, title, full in (("breaking_changes", "Breaking changes", True), ("deprecated", "Deprecated", True), ("roadmap", "Roadmap", False)):
            entries = version.get(key) or []
            if entries:
                out += [f"### {title}", ""]
                for e in entries:
                    if isinstance(e, dict):  # an entry with its own issue id (e.g. a removed feature)
                        out.append(f"- **{e['id']}** - {' '.join(str(e['description']).split())}")
                    else:
                        out.append(f"- {' '.join(str(e).split()) if full else short(e)}")
                out.append("")
    return "\n".join(out).rstrip("\n") + "\n"


def main() -> int:
    text = build()
    target = ROOT / "CHANGELOG.md"
    if "--check" in sys.argv[1:]:
        ok = target.is_file() and target.read_text(encoding="utf-8") == text
        print(("PASS" if ok else "FAIL") + ": CHANGELOG.md is the form of CHANGELOG.yaml that this script produces")
        return 0 if ok else 1
    target.write_text(text, encoding="utf-8")
    print(f"CHANGELOG.md written ({len(text.splitlines())} lines)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
