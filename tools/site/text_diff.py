#!/usr/bin/env python3
"""text_diff.py — what did a visitor's eyes lose or gain? Visible-text diff of the six original pages
(git HEAD vs working tree), after normalising the one intended global change (standard renamed TETRA).
Everything left in the output is a deliberate content change and is listed in AUDIT_FINAL.md.

  python3 tools/text_diff.py repos/Phantom-Flipper-Suite > evidence/text_diff.md
"""
import difflib
import html
import re
import subprocess
import sys

REPO = sys.argv[1]
PAGES = ["docs/index.html", "docs/ro/index.html", "docs/phantom-flipper-suite/index.html",
         "docs/ro/phantom-flipper-suite/index.html", "docs/law-enforcement-sniffer/index.html",
         "docs/ro/law-enforcement-sniffer/index.html"]
STD = re.compile(r"T\.E\.T\.R\.A\.(?! \(Law Enforcement Sniffer)")


def visible(src: str) -> list[str]:
    body = src[src.find("<body"):]
    body = re.sub(r"<(script|style)[^>]*>.*?</\1>", " ", body, flags=re.S)
    body = re.sub(r'<img[^>]*alt="([^"]*)"[^>]*>', r" [img: \1] ", body)
    body = re.sub(r"<(br|/p|/h\d|/li|/tr|/figcaption|/blockquote|/footer|/nav|/div|/section|/article|/header)\b[^>]*>", "\n", body)
    text = html.unescape(re.sub(r"<[^>]+>", " ", body))
    lines = [re.sub(r"\s+", " ", l).strip() for l in text.split("\n")]
    return [l for l in lines if l]


out = ["# Visible-text diff, original (HEAD) vs final\n",
       "Old text was normalised first: every `T.E.T.R.A.` used for the ETSI standard became `TETRA` (the intended fix).",
       "So each `-`/`+` pair below is a real editorial change.\n"]
for p in PAGES:
    old = subprocess.run(["git", "-C", REPO, "show", f"HEAD:{p}"], capture_output=True, text=True).stdout
    new = open(f"{REPO}/{p}", encoding="utf-8").read()
    a, b = visible(STD.sub("TETRA", old)), visible(new)
    diff = [l for l in difflib.unified_diff(a, b, lineterm="", n=0) if not l.startswith(("---", "+++", "@@"))]
    out.append(f"\n## {p.replace('docs/', '')}  ({sum(l.startswith('-') for l in diff)} removed, {sum(l.startswith('+') for l in diff)} added lines)\n")
    out.append("```diff")
    out += [l[:400] for l in diff] or ["(no visible change)"]
    out.append("```")
print("\n".join(out))
