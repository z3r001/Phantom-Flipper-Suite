#!/usr/bin/env python3
"""test_engines.py — the same promises, checked in Firefox (Gecko) and WebKit (Safari's engine).

Chrome passing is not "works everywhere": CSP hash matching, localStorage in private modes and
document.currentScript all have engine-specific edges. This runs the core flows per engine:
pages load clean (no CSP report, no JS error), the inline theme boot is allowed by its hash,
consent blocks Google until Accept, Refuse stays silent, storage-blocked mode still works,
no horizontal scroll at 360 px, and the 404s answer 404.

  python3 test_engines.py --root ROOT --project DOCS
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

GOOGLE = ("googletagmanager.com", "google-analytics.com", "analytics.google.com", "doubleclick.net")
PAGES = ["/", "/ro/", "/Phantom-Flipper-Suite/", "/Phantom-Flipper-Suite/ro/", "/Phantom-Flipper-Suite/phantom-flipper-suite/",
         "/Phantom-Flipper-Suite/ro/phantom-flipper-suite/", "/Phantom-Flipper-Suite/law-enforcement-sniffer/",
         "/Phantom-Flipper-Suite/ro/law-enforcement-sniffer/", "/Phantom-Flipper-Suite/privacy/", "/Phantom-Flipper-Suite/ro/confidentialitate/"]
CSP_MARKERS = ("Content Security Policy", "Content-Security-Policy", "Refused to", "blocked the loading", "blocked an inline")


async def ctx_for(browser, hits, errs, *, width=1280, block_storage=False, gtag=""):
    ctx = await browser.new_context(viewport={"width": width, "height": 900})

    async def g(route):
        hits.append(route.request.url)
        if "gtag/js" in route.request.url:
            await route.fulfill(status=200, content_type="application/javascript", body=gtag)
        else:
            await route.fulfill(status=204, body="")
    await ctx.route(lambda u: any(x in u for x in GOOGLE), g)
    if block_storage:
        await ctx.add_init_script("(()=>{try{Object.defineProperty(window,'localStorage',{get(){throw new DOMException('blocked','SecurityError')},configurable:true})}catch(e){}})();")

    def on_page(pg):
        def on_console(m):
            if m.type == "error" or any(k in m.text for k in CSP_MARKERS):
                loc = (m.location or {}).get("url", "")
                errs.append(f"console[{m.type}]: {m.text[:200]} @ {loc}")
        pg.on("console", on_console)
        pg.on("pageerror", lambda e: errs.append(f"pageerror: {str(e)[:200]}"))
    ctx.on("page", on_page)
    return ctx


async def run_engine(p, name: str, base: str, gtag: str) -> list[tuple[str, bool, str]]:
    out = []
    ok = lambda t, c, d="": out.append((f"{name}: {t}", bool(c), d))  # noqa: E731
    browser = await getattr(p, name).launch()
    try:
        hits, errs = [], []
        ctx = await ctx_for(browser, hits, errs, gtag=gtag)
        await ctx.add_init_script("try{if(!sessionStorage.getItem('s')){localStorage.setItem('pfs-consent',JSON.stringify({v:1,a:'granted',t:Date.now()}));localStorage.setItem('pfs-theme','dark');sessionStorage.setItem('s','1')}}catch(e){}")
        for path in PAGES:
            pg = await ctx.new_page()
            r = await pg.goto(base + path, wait_until="load")
            await pg.wait_for_timeout(250)
            theme = await pg.evaluate("document.documentElement.getAttribute('data-theme')")
            ok(f"{path} loads 200, theme boot ran (hash accepted)", r and r.status == 200 and theme == "dark", f"{r.status if r else None} theme={theme}")
            await pg.close()
        ok("all pages: zero CSP reports and JS errors (consent granted, real gtag.js)", not errs, " | ".join(errs[:3]))
        await ctx.close()

        hits, errs = [], []
        ctx = await ctx_for(browser, hits, errs, width=360, gtag=gtag)
        pg = await ctx.new_page()
        await pg.goto(base + "/Phantom-Flipper-Suite/ro/", wait_until="load")
        await pg.wait_for_timeout(300)
        banner = await pg.locator("#pfs-consent").count()
        sw = await pg.evaluate("[document.documentElement.scrollWidth, document.documentElement.clientWidth]")
        ok("first visit: banner shown, zero Google requests", banner == 1 and not hits, str(hits[:2]))
        ok("360 px with banner: no horizontal scroll", sw[0] <= sw[1], str(sw))
        await pg.locator('#pfs-consent button[data-cc="granted"]').click()
        await pg.wait_for_timeout(800)
        ok("Accept loads gtag.js", any("gtag/js" in h for h in hits), str(hits[:2]))
        await pg.close()
        await ctx.close()

        hits, errs = [], []
        ctx = await ctx_for(browser, hits, errs, gtag=gtag)
        pg = await ctx.new_page()
        await pg.goto(base + "/Phantom-Flipper-Suite/", wait_until="load")
        await pg.locator('#pfs-consent button[data-cc="denied"]').click()
        await pg.reload(wait_until="load")
        await pg.wait_for_timeout(300)
        ok("Refuse: no banner after reload, zero Google requests", await pg.locator("#pfs-consent").count() == 0 and not hits, str(hits[:2]))
        await ctx.close()

        hits, errs = [], []
        ctx = await ctx_for(browser, hits, errs, block_storage=True, gtag=gtag)
        pg = await ctx.new_page()
        await pg.goto(base + "/Phantom-Flipper-Suite/", wait_until="load")
        shown = await pg.locator("#pfs-consent").count()
        await pg.locator('#pfs-consent button[data-cc="denied"]').click()
        ok("storage blocked: banner works, no JS error", shown == 1 and not [e for e in errs if e.startswith("pageerror")], " | ".join(errs[:2]))
        await ctx.close()

        hits, errs = [], []
        ctx = await ctx_for(browser, hits, errs, gtag=gtag)
        for miss in ("/Phantom-Flipper-Suite/x/y/z/", "/nope"):
            pg = await ctx.new_page()
            r = await pg.goto(base + miss, wait_until="load")
            ok(f"404 {miss}: status 404, styled", r.status == 404 and await pg.evaluate("getComputedStyle(document.body).fontFamily.includes('system-ui')"))
            await pg.close()
        # WebKit logs the main document's own 404 status as a console error; that is the expected answer,
        # not a broken subresource. Anything else (CSP, JS, a missing asset) still fails the test.
        real = [e for e in errs if not (e.startswith("console[error]: Failed to load resource") and e.split(" @ ")[-1].rstrip("/").endswith(("/x/y/z", "/nope")))]
        ok("404 pages: no CSP/JS errors", not real, " | ".join(real[:2]))
        await ctx.close()
    finally:
        await browser.close()
    return out


async def main_async(a) -> int:
    srv, port = serve.start(a.root, a.project)
    base = f"http://127.0.0.1:{port}"
    gtag = open("/tmp/gtag_real.js", encoding="utf-8").read() if os.path.isfile("/tmp/gtag_real.js") else "window.__stub=1;"
    results = []
    try:
        async with async_playwright() as p:
            for engine in ("firefox", "webkit"):
                try:
                    results += await run_engine(p, engine, base, gtag)
                except Exception as ex:  # noqa: BLE001 — a missing engine is a reported gap, not a pass
                    results.append((f"{engine}: engine available", False, f"{type(ex).__name__}: {str(ex)[:160]}"))
    finally:
        srv.shutdown()
    for t, okk, d in results:
        if not okk:
            print(f"FAIL {t} :: {d}")
    print(f"\nENGINES: {sum(1 for r in results if r[1])}/{len(results)} passed")
    return 0 if all(r[1] for r in results) else 1


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    ap.add_argument("--project", required=True)
    sys.exit(asyncio.run(main_async(ap.parse_args())))
