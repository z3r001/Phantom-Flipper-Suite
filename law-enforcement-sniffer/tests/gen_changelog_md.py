#!/usr/bin/env python3
"""Writes CHANGELOG.md from CHANGELOG.yaml.

Usage (repository root):  python3 tests/gen_changelog_md.py          writes CHANGELOG.md
                          python3 tests/gen_changelog_md.py --check  exits 1 when CHANGELOG.md is not what the YAML file gives
"""
from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SECTIONS = (("added", "New"), ("fixed", "Fixed"), ("breaking_changes", "Changed, and you will notice"), ("deprecated", "On its way out"), ("roadmap", "Next"))


def flat(text: object) -> str:
    return " ".join(str(text).split())


def build() -> str:
    import yaml  # type: ignore

    data = yaml.safe_load((ROOT / "CHANGELOG.yaml").read_text(encoding="utf-8"))
    out = ["# Changelog of Law Enforcement Sniffer", "", "Written by `tests/gen_changelog_md.py` from `CHANGELOG.yaml`: change it there.", ""]
    for version in data["versions"]:
        out += [f"## {version['version']} ({version['release_date']})", ""]
        for key, title in SECTIONS:
            entries = version.get(key) or []
            if not entries:
                continue
            out += [f"### {title}", ""]
            out += [f"- {flat(e['description'])} ({e['id']})" if isinstance(e, dict) else f"- {flat(e)}" for e in entries]
            out.append("")
        if version.get("verification"):
            out += [flat(version["verification"]), ""]
    return "\n".join(out).rstrip("\n") + "\n"


def main() -> int:
    text = build()
    target = ROOT / "CHANGELOG.md"
    if "--check" in sys.argv[1:]:
        if not target.is_file() or target.read_text(encoding="utf-8") != text:
            print("FAIL: CHANGELOG.md is not what CHANGELOG.yaml gives (run python3 tests/gen_changelog_md.py)", file=sys.stderr)
            return 1
        print("PASS: CHANGELOG.md matches CHANGELOG.yaml")
        return 0
    target.write_text(text, encoding="utf-8")
    print(f"CHANGELOG.md written ({len(text):,} characters)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
