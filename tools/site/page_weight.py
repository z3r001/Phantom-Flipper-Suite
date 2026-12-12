#!/usr/bin/env python3
"""page_weight.py — what a first-time visitor downloads before touching anything: requests and bytes,
original release (git HEAD) vs final, for every page that exists in both.

Google is never contacted for measurement: the real gtag.js (downloaded once) is served from disk so its
size counts exactly, and every collect endpoint is answered locally with 204 and counted as a request.

  python3 page_weight.py --old-root A --old-project B --new-root C --new-project D
"""
from __future__ import annotations

import argparse
import asyncio
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import serve  # noqa: E402
from playwright.async_api import async_playwright  # noqa: E402

GTAG = "/tmp/gtag_real.js"
GOOGLE = ("googletagmanager.com", "google-analytics.com", "analytics.google.com", "doubleclick.net")
PAGES = ["/", "/Phantom-Flipper-Suite/", "/Phantom-Flipper-Suite/ro/", "/Phantom-Flipper-Suite/phantom-flipper-suite/",
         "/Phantom-Flipper-Suite/law-enforcement-sniffer/", "/Phantom-Flipper-Suite/ro/law-enforcement-sniffer/"]


async def weigh(browser, base: str, path: str) -> tuple[int, int, int]:
    gtag = open(GTAG, encoding="utf-8").read() if os.path.isfile(GTAG) else "/*gtag missing*/"
    ctx = await browser.new_context(viewport={"width": 412, "height": 915})
    google_hits = []

    async def g(route):
        google_hits.append(route.request.url)
        if "gtag/js" in route.request.url:
            await route.fulfill(status=200, content_type="application/javascript", body=gtag)
        else:
            await route.fulfill(status=204, body="")
    await ctx.route(lambda u: any(x in u for x in GOOGLE), g)
    total, n = 0, 0
    page = await ctx.new_page()
    responses = []
    page.on("response", lambda r: responses.append(r))
    await page.goto(base + path, wait_until="networkidle")
    await page.wait_for_timeout(1500)  # let preload=metadata video fetches and late beacons land
    for r in responses:
        try:
            body = await r.body()
        except Exception:  # noqa: BLE001 — aborted media ranges have no body
            body = b""
        total += len(body)
        n += 1
    await ctx.close()
    return n, total, len(google_hits)


async def main_async(a) -> int:
    so, po = serve.start(a.old_root, a.old_project)
    sn, pn = serve.start(a.new_root, a.new_project)
    rows = []
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path=os.environ.get("CHROME_PATH", "/usr/bin/google-chrome"), args=["--no-sandbox"])
        for path in PAGES:
            o = await weigh(b, f"http://127.0.0.1:{po}", path)
            n = await weigh(b, f"http://127.0.0.1:{pn}", path)
            rows.append((path, o, n))
        await b.close()
    so.shutdown()
    sn.shutdown()
    print("| Page | Before: requests / KB / Google calls | After (no consent yet): requests / KB / Google calls | Saved |")
    print("|---|---|---|---|")
    for path, o, n in rows:
        print(f"| `{path}` | {o[0]} / {o[1] / 1024:.0f} KB / {o[2]} | {n[0]} / {n[1] / 1024:.0f} KB / {n[2]} | {(o[1] - n[1]) / 1024:.0f} KB |")
    return 0


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--old-root", required=True)
    ap.add_argument("--old-project", required=True)
    ap.add_argument("--new-root", required=True)
    ap.add_argument("--new-project", required=True)
    sys.exit(asyncio.run(main_async(ap.parse_args())))
