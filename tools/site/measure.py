#!/usr/bin/env python3
"""measure.py — the scoreboard: Lighthouse + axe-core + W3C Nu validator, numbers only.

Every claim like "accessibility is fine" in the reports comes from this file's output, not from vibes.
Analytics is blocked at the network layer during measurement: a test run must never land in the
owner's Google Analytics property (the first manual run on 12 Dec did exactly that; never again).

  python3 measure.py --root ROOT_REPO --project DOCS_DIR --out result.json [--skip-lighthouse]
"""
from __future__ import annotations

import argparse
import asyncio
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import serve  # noqa: E402

NODE = os.path.join(HERE, "node", "node_modules")
CHROME = os.environ.get("CHROME_PATH", "/usr/bin/google-chrome")
BLOCK = ["*googletagmanager.com*", "*google-analytics.com*", "*analytics.google.com*", "*doubleclick.net*"]
AXE_TAGS = ["wcag2a", "wcag2aa", "wcag21a", "wcag21aa", "wcag22aa", "best-practice"]


def html_pages(root: str, project: str) -> list[tuple[str, str]]:
    """(url_path, fs_path) for every HTML page of both repos, 404s and verification stubs excluded."""
    out = []
    for base, prefix in ((root, "/"), (project, "/Phantom-Flipper-Suite/")):
        for d, dirs, files in os.walk(base):
            dirs[:] = [x for x in dirs if not x.startswith(".") and x != "node_modules"]
            for f in files:
                if not f.endswith(".html") or f == "404.html" or f.startswith("google"):
                    continue
                rel = os.path.relpath(os.path.join(d, f), base).replace(os.sep, "/")
                url = prefix + (rel[:-len("index.html")] if rel.endswith("index.html") else rel)
                out.append((url, os.path.join(d, f)))
    return sorted(out)


def run_vnu(files: list[str]) -> dict:
    jar = os.path.join(NODE, "vnu-jar", "build", "dist", "vnu.jar")
    p = subprocess.run(["java", "-jar", jar, "--format", "json", "--exit-zero-always", *files],
                       capture_output=True, text=True)
    raw = p.stderr + p.stdout  # the JVM chatters ("Picked up JAVA_TOOL_OPTIONS") before the JSON
    data = json.loads(raw[raw.index("{"):]) if "{" in raw else {"messages": []}
    res: dict = {}
    for m in data.get("messages", []):
        f = m.get("url", "").replace("file:", "")
        key = "error" if m.get("type") == "error" else ("warning" if m.get("subType") == "warning" else m.get("type", "info"))
        if key == "info" and m.get("subType") != "warning":
            continue
        if "Content Security Policy" in m.get("message", ""):
            # vnu validates file:// documents: 'self' is not https://z3r001.github.io there and it does not
            # evaluate sha256 sources, so every CSP note is an artefact. Real Chrome is the CSP authority
            # (test_browser.py records every CSP console report and requires zero).
            key = "csp-file-origin"
        res.setdefault(f, []).append({"type": key, "line": m.get("lastLine"), "msg": m.get("message", "")[:160]})
    return res


def run_lighthouse(url: str, form: str) -> dict:
    with tempfile.NamedTemporaryFile(suffix=".json", delete=False) as tf:
        out = tf.name
    cmd = ["node", os.path.join(NODE, "lighthouse", "cli", "index.js"), url, "--quiet", "--output=json",
           f"--output-path={out}", f"--chrome-flags=--headless=new --no-sandbox --disable-gpu",
           "--only-categories=performance,accessibility,best-practices,seo"]
    if form == "desktop":
        cmd.append("--preset=desktop")
    for b in BLOCK:
        cmd.append(f"--blocked-url-patterns={b}")
    env = dict(os.environ, CHROME_PATH=CHROME)
    subprocess.run(cmd, capture_output=True, text=True, env=env, timeout=240)
    try:
        with open(out, encoding="utf-8") as fh:
            r = json.load(fh)
    finally:
        os.unlink(out)
    cats = {k: round((v.get("score") or 0) * 100) for k, v in r.get("categories", {}).items()}
    failed = sorted({a_id for a_id, a in r.get("audits", {}).items()
                     if a.get("score") is not None and a.get("score") < 0.9
                     and a.get("scoreDisplayMode") in ("binary", "numeric", "metricSavings")})
    metrics = {k: r["audits"][k].get("numericValue") for k in
               ("largest-contentful-paint", "cumulative-layout-shift", "total-blocking-time", "first-contentful-paint")
               if k in r.get("audits", {})}
    return {"scores": cats, "failed_audits": failed, "metrics": metrics}


async def run_axe(base: str, urls: list[str]) -> dict:
    from playwright.async_api import async_playwright
    axe_src = open(os.path.join(NODE, "axe-core", "axe.min.js"), encoding="utf-8").read()
    res = {}
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path=CHROME, args=["--no-sandbox"])
        for scheme in ("light", "dark"):
            ctx = await b.new_context(viewport={"width": 1280, "height": 900}, color_scheme=scheme, bypass_csp=True)  # axe is injected inline; the CSP (correctly) refuses it
            for pat in ("**/*googletagmanager.com/**", "**/*google-analytics.com/**", "**/*analytics.google.com/**"):
                await ctx.route(pat, lambda r: r.abort())
            for u in urls:
                page = await ctx.new_page()
                await page.goto(base + u, wait_until="load")
                await page.add_script_tag(content=axe_src)
                r = await page.evaluate("(t)=>axe.run(document,{runOnly:t}).then(r=>r.violations.map(v=>({id:v.id,impact:v.impact,n:v.nodes.length,t:v.nodes.slice(0,3).map(x=>x.target.join(' '))})))", AXE_TAGS)
                res.setdefault(u, {})[scheme] = r
                await page.close()
            await ctx.close()
        await b.close()
    return res


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    ap.add_argument("--project", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--skip-lighthouse", action="store_true")
    a = ap.parse_args()
    pages = html_pages(a.root, a.project)
    srv, port = serve.start(a.root, a.project)
    base = f"http://127.0.0.1:{port}"
    result: dict = {"pages": [u for u, _ in pages]}
    try:
        result["vnu"] = run_vnu([f for _, f in pages] + [f for f in (os.path.join(a.root, "404.html"), os.path.join(a.project, "404.html")) if os.path.isfile(f)])
        result["axe"] = asyncio.run(run_axe(base, [u for u, _ in pages]))
        if not a.skip_lighthouse:
            result["lighthouse"] = {u: {"mobile": run_lighthouse(base + u, "mobile"), "desktop": run_lighthouse(base + u, "desktop")} for u, _ in pages}
    finally:
        srv.shutdown()
    with open(a.out, "w", encoding="utf-8") as fh:
        json.dump(result, fh, ensure_ascii=False, indent=1)
    # human summary
    vnu_err = sum(1 for v in result["vnu"].values() for m in v if m["type"] == "error")
    vnu_warn = sum(1 for v in result["vnu"].values() for m in v if m["type"] == "warning")
    vnu_csp = sum(1 for v in result["vnu"].values() for m in v if m["type"] == "csp-file-origin")
    axe_n = sum(len(v) for page in result["axe"].values() for v in page.values())
    print(f"vnu: {vnu_err} errors, {vnu_warn} warnings (+{vnu_csp} CSP notes = file:// artefacts) | axe: {axe_n} violation groups (light+dark)")
    for u, sch in result["axe"].items():
        for s, viol in sch.items():
            for v in viol:
                print(f"  axe {s:5s} {u}: {v['id']} ({v['impact']}) x{v['n']} {v['t'][:2]}")
    for f, msgs in result["vnu"].items():
        for m in msgs:
            if m["type"] == "csp-file-origin":
                continue
            print(f"  vnu {m['type']:7s} {os.path.relpath(f)}:{m['line']} {m['msg']}")
    for u, lh in result.get("lighthouse", {}).items():
        for form in ("mobile", "desktop"):
            s = lh[form]["scores"]
            print(f"  LH {form:7s} {u}: P{s.get('performance')} A{s.get('accessibility')} BP{s.get('best-practices')} SEO{s.get('seo')}  fail={lh[form]['failed_audits'][:8]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
