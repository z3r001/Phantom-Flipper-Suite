#!/usr/bin/env python3
"""sync_css.py — one stylesheet, twelve pages. Copies tools/site.css into the <style> block of every
HTML page of both sites, so the design system can't drift (verifica_site.py fails the build if it does).

  python3 tools/sync_css.py repos/z3r001.github.io repos/Phantom-Flipper-Suite/docs
"""
import os
import re
import sys

css = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "site.css"), encoding="utf-8").read().strip("\n")
changed = 0
for base in sys.argv[1:]:
    for d, dirs, files in os.walk(base):
        dirs[:] = [x for x in dirs if not x.startswith(".")]
        for f in files:
            if not f.endswith(".html") or f.startswith("google"):
                continue
            p = os.path.join(d, f)
            s = open(p, encoding="utf-8").read()
            if 'http-equiv="refresh"' in s:
                continue  # an old address that only sends people on
            new, n = re.subn(r"<style>\n.*?\n</style>", lambda m: "<style>\n" + css + "\n</style>", s, count=1, flags=re.S)
            if n != 1:
                sys.exit(f"no <style> block in {p}")
            if new != s:
                open(p, "w", encoding="utf-8").write(new)
                changed += 1
print(f"stylesheet synced, {changed} page(s) updated")
