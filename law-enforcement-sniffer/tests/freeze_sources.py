#!/usr/bin/env python3
"""Writes dist/SOURCES.sha256: the SHA-256 of every file of law_enforcement_sniffer/ (sorted by path). The SHA-256 of that file is the
"source tree digest" that the documents and the verification logs quote. Run it after the last change to the app sources and
before tests/run_release_checks.py; any later change to law_enforcement_sniffer/ makes check_docs.py fail until it is run again.
Usage (repository root):  python3 tests/freeze_sources.py
"""
from __future__ import annotations

import hashlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def main() -> int:
    files = sorted((p for p in (ROOT / "law_enforcement_sniffer").rglob("*") if p.is_file()), key=lambda p: p.relative_to(ROOT).as_posix())
    text = "".join("%s  %s\n" % (hashlib.sha256(p.read_bytes()).hexdigest(), p.relative_to(ROOT).as_posix()) for p in files)
    (ROOT / "dist").mkdir(exist_ok=True)
    (ROOT / "dist" / "SOURCES.sha256").write_text(text, encoding="utf-8")
    print("dist/SOURCES.sha256: %d files, source tree digest %s" % (len(files), hashlib.sha256(text.encode()).hexdigest()))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
