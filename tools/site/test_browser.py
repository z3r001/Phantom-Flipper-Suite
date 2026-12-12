#!/usr/bin/env python3
"""test_browser.py — the behaviour tests: a real Chrome, the GitHub Pages layout, and the user flows
that a static linter can never prove (consent, CSP at runtime, keyboard, no-JS, 404s, link rot).

Google is never reached with a measurement: the REAL gtag.js is downloaded once (a plain script
download, no hit) and served from disk; every collect/beacon endpoint is answered locally with 204.
So CSP is tested against Google's actual code paths without a single fake visit in the owner's GA.

  python3 test_browser.py --root ROOT_REPO --project DOCS_DIR [--external] [--shots DIR]
"""
from __future__ import annotations

import argparse
import asyncio
import json
import os
import sys
import time
import urllib.parse

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import serve  # noqa: E402
from playwright.async_api import async_playwright  # noqa: E402

CHROME = os.environ.get("CHROME_PATH", "/usr/bin/google-chrome")
GA_ID = "G-JPNQBTJHPJ"
GOOGLE = ("googletagmanager.com", "google-analytics.com", "analytics.google.com", "doubleclick.net", "google.com/ccm", "google.com/g/collect")
GTAG_CACHE = "/tmp/gtag_real.js"

PAGES = ["/", "/ro/", "/Phantom-Flipper-Suite/", "/Phantom-Flipper-Suite/ro/",
         "/Phantom-Flipper-Suite/phantom-flipper-suite/", "/Phantom-Flipper-Suite/ro/phantom-flipper-suite/",
         "/Phantom-Flipper-Suite/law-enforcement-sniffer/", "/Phantom-Flipper-Suite/ro/law-enforcement-sniffer/",
         "/Phantom-Flipper-Suite/privacy/", "/Phantom-Flipper-Suite/ro/confidentialitate/"]
PROJECT_PAGES = [p for p in PAGES if p.startswith("/Phantom-Flipper-Suite/")]


class Results:
    def __init__(self):
        self.items: list[tuple[str, bool, str]] = []

    def ok(self, name: str, cond: bool, detail: str = "") -> bool:
        self.items.append((name, bool(cond), detail))
        return bool(cond)

    @property
    def failed(self):
        return [i for i in self.items if not i[1]]


class Probe:
    """Per-context recorder: Google requests, console errors, CSP violations, page errors."""

    def __init__(self):
        self.google: list[str] = []
        self.console: list[str] = []
        self.csp: list[str] = []
        self.pageerrors: list[str] = []

    def attach_page(self, page):
        def on_console(m):
            t = m.text
            if "Content Security Policy" in t or "Content-Security-Policy" in t:
                self.csp.append(t[:220])
            elif m.type == "error":
                self.console.append(t[:220])
        page.on("console", on_console)
        page.on("pageerror", lambda e: self.pageerrors.append(str(e)[:220]))


async def new_context(browser, probe: Probe, *, js=True, scheme="light", width=1280, height=900, block_storage=False, gtag_src=None):
    ctx = await browser.new_context(viewport={"width": width, "height": height}, color_scheme=scheme, java_script_enabled=js)

    async def google_route(route):
        url = route.request.url
        probe.google.append(url)
        if "googletagmanager.com/gtag/js" in url and gtag_src is not None:
            await route.fulfill(status=200, content_type="application/javascript", body=gtag_src)
        else:
            await route.fulfill(status=204, body="")
    await ctx.route(lambda u: any(g in u for g in GOOGLE), google_route)
    if block_storage:
        await ctx.add_init_script("""(() => {
          const boom = () => { throw new DOMException('blocked', 'SecurityError'); };
          try { Object.defineProperty(window, 'localStorage', { get: boom, configurable: true }); } catch (e) {}
        })();""")
    ctx.on("page", probe.attach_page)
    return ctx


async def fetch_real_gtag(browser) -> str | None:
    if os.path.isfile(GTAG_CACHE) and time.time() - os.path.getmtime(GTAG_CACHE) < 86400:
        return open(GTAG_CACHE, encoding="utf-8").read()
    ctx = await browser.new_context()
    try:
        r = await ctx.request.get(f"https://www.googletagmanager.com/gtag/js?id={GA_ID}", timeout=20000)
        if r.ok:
            body = await r.text()
            with open(GTAG_CACHE, "w", encoding="utf-8") as fh:
                fh.write(body)
            return body
    except Exception:  # noqa: BLE001 — offline is a reportable condition, not a crash
        return None
    finally:
        await ctx.close()
    return None


async def consent_tests(browser, base: str, gtag_src: str | None, R: Results, shots: str | None = None) -> None:
    home = base + "/Phantom-Flipper-Suite/"
    app = base + "/Phantom-Flipper-Suite/law-enforcement-sniffer/"

    # T1 first visit: nothing from Google, banner up, both buttons equal, first after the skip link
    pr = Probe()
    ctx = await new_context(browser, pr, gtag_src=gtag_src)
    page = await ctx.new_page()
    await page.goto(home, wait_until="networkidle")
    R.ok("T1 no Google request before a decision", not pr.google, ", ".join(pr.google[:3]))
    R.ok("T1 banner visible on first visit", await page.locator("#pfs-consent").is_visible())
    if shots:
        await page.screenshot(path=os.path.join(shots, "banner_en_1280_light.png"))
        for sch, w, path, nm in (("dark", 360, "/Phantom-Flipper-Suite/ro/", "banner_ro_360_dark.png"), ("light", 360, "/Phantom-Flipper-Suite/law-enforcement-sniffer/", "banner_en_360_light.png")):
            c2 = await new_context(browser, Probe(), scheme=sch, width=w, height=780, gtag_src=gtag_src)
            p2 = await c2.new_page()
            await p2.goto(base + path, wait_until="networkidle")
            await p2.screenshot(path=os.path.join(shots, nm))
            await c2.close()
    order = await page.evaluate("[...document.body.children].slice(0,3).map(e=>e.id||e.className)")
    R.ok("T1 banner is first in DOM after the skip link", order[:2] == ["skip-link", "pfs-consent"], str(order))
    boxes = await page.evaluate("[...document.querySelectorAll('#pfs-consent button')].map(b=>{const r=b.getBoundingClientRect();return [Math.round(r.width),Math.round(r.height)]})")
    R.ok("T1 Accept and Refuse have the same size", len(boxes) == 2 and abs(boxes[0][0] - boxes[1][0]) <= 2 and boxes[0][1] == boxes[1][1], str(boxes))
    R.ok("T1 cookie-settings button revealed by JS", await page.locator("footer [data-cc-open]").is_visible())
    dl = await page.evaluate("JSON.stringify(window.dataLayer.map(a=>Array.from(a)))")
    R.ok("T1 consent default=denied is the first dataLayer entry", '"consent","default"' in dl and '"analytics_storage":"denied"' in dl, dl[:160])

    # T8 keyboard: Tab 1 = skip link, Tab 2 = Accept
    await page.keyboard.press("Tab")
    f1 = await page.evaluate("document.activeElement.className")
    await page.keyboard.press("Tab")
    f2 = await page.evaluate("document.activeElement.getAttribute('data-cc')")
    R.ok("T8 keyboard: skip link, then Accept", f1 == "skip-link" and f2 == "granted", f"{f1} -> {f2}")

    # T2 accept → gtag loads with consent update before config; choice stored; focus to #main
    await page.keyboard.press("Enter")
    await page.wait_for_timeout(1200)
    R.ok("T2 gtag.js requested after Accept", any("gtag/js" in u for u in pr.google), str(pr.google[:2]))
    dl = await page.evaluate("JSON.stringify(window.dataLayer.map(a=>Array.isArray(a)||a&&a.length!==undefined?Array.from(a):a))")
    i_upd, i_cfg = dl.find('"consent","update"'), dl.find('"config"')
    R.ok("T2 consent update(granted) precedes config", 0 <= i_upd < i_cfg, dl[:240])
    st = await page.evaluate("localStorage.getItem('pfs-consent')")
    R.ok("T2 choice stored as granted", st and json.loads(st).get("a") == "granted", str(st))
    R.ok("T2 banner closed", await page.locator("#pfs-consent").count() == 0)
    R.ok("T2 focus moved to #main", await page.evaluate("document.activeElement && document.activeElement.id") == "main")
    await page.goto(app, wait_until="networkidle")
    await page.wait_for_timeout(800)
    R.ok("T2 next page: no banner, GA loads directly", await page.locator("#pfs-consent").count() == 0 and sum("gtag/js" in u for u in pr.google) >= 2)

    # T4 reopen from footer, Esc closes and returns focus, then revoke deletes _ga and sets the opt-out flag
    await ctx.add_cookies([{"name": "_ga", "value": "GA1.1.123.456", "domain": "127.0.0.1", "path": "/"},
                           {"name": "_ga_JPNQBTJHPJ", "value": "GS1.1.1", "domain": "127.0.0.1", "path": "/"}])
    btn = page.locator("footer [data-cc-open]")
    await btn.click()
    R.ok("T4 reopened banner shows the current choice", "accepted" in (await page.locator("#pfs-consent .cc-state").inner_text()))
    await page.keyboard.press("Escape")
    R.ok("T4 Esc closes a reopened banner", await page.locator("#pfs-consent").count() == 0)
    R.ok("T4 focus returns to Cookie settings", await page.evaluate("document.activeElement && document.activeElement.hasAttribute('data-cc-open')"))
    await btn.click()
    await page.locator('#pfs-consent button[data-cc="denied"]').click()
    cookies = [c["name"] for c in await ctx.cookies() if c["name"].startswith("_ga")]
    R.ok("T4 revoke deletes _ga cookies", not cookies, str(cookies))
    R.ok("T4 revoke sets ga-disable flag", await page.evaluate(f"window['ga-disable-{GA_ID}'] === true"))
    st = await page.evaluate("localStorage.getItem('pfs-consent')")
    R.ok("T4 choice stored as denied", json.loads(st).get("a") == "denied")
    # T4b change of heart on the same page: Accept again must lift the opt-out switch without a second gtag.js
    n_gtag = sum("gtag/js" in u for u in pr.google)
    await btn.click()
    await page.locator('#pfs-consent button[data-cc="granted"]').click()
    await page.wait_for_timeout(300)
    flag = await page.evaluate(f"window['ga-disable-{GA_ID}']")
    last = await page.evaluate("(()=>{const c=window.dataLayer.map(a=>Array.from(a)).filter(a=>a[0]==='consent');return JSON.stringify(c[c.length-1])})()")
    R.ok("T4b re-accept on the same page lifts ga-disable and re-grants", flag is False and '"granted"' in last, f"flag={flag} last={last}")
    R.ok("T4b re-accept does not inject gtag.js twice", sum("gtag/js" in u for u in pr.google) == n_gtag)
    R.ok("T1-T4 zero CSP violations (real gtag.js)", not pr.csp, " | ".join(pr.csp[:3]))
    R.ok("T1-T4 zero JS errors", not pr.pageerrors and not pr.console, " | ".join(pr.pageerrors[:2] + pr.console[:2]))
    await ctx.close()

    # T3 refuse → nothing, also after reload
    pr = Probe()
    ctx = await new_context(browser, pr, gtag_src=gtag_src)
    page = await ctx.new_page()
    await page.goto(home, wait_until="networkidle")
    await page.locator('#pfs-consent button[data-cc="denied"]').click()
    await page.reload(wait_until="networkidle")
    await page.goto(app, wait_until="networkidle")
    R.ok("T3 refuse: no banner after reload", await page.locator("#pfs-consent").count() == 0)
    R.ok("T3 refuse: zero Google requests", not pr.google, ", ".join(pr.google[:3]))
    await ctx.close()

    # T5 storage blocked (Safari private mode style): banner works in memory, no crash
    pr = Probe()
    ctx = await new_context(browser, pr, block_storage=True, gtag_src=gtag_src)
    page = await ctx.new_page()
    await page.goto(home, wait_until="networkidle")
    vis = await page.locator("#pfs-consent").is_visible()
    await page.locator('#pfs-consent button[data-cc="granted"]').click()
    await page.wait_for_timeout(600)
    R.ok("T5 storage blocked: banner shown and Accept works", vis and any("gtag/js" in u for u in pr.google))
    R.ok("T5 storage blocked: no JS errors", not pr.pageerrors, " | ".join(pr.pageerrors[:2]))
    await ctx.close()

    # T6 corrupt / expired / future-dated / wrong-version storage → ask again
    for label, value in (("corrupt", "{bad json"), ("expired", json.dumps({"v": 1, "a": "granted", "t": int(time.time() * 1000) - 400 * 86400000})),
                         ("future", json.dumps({"v": 1, "a": "granted", "t": int(time.time() * 1000) + 30 * 86400000})),
                         ("old version", json.dumps({"v": 0, "a": "granted", "t": int(time.time() * 1000)})),
                         ("bad value", json.dumps({"v": 1, "a": "yes", "t": int(time.time() * 1000)}))):
        pr = Probe()
        ctx = await new_context(browser, pr, gtag_src=gtag_src)
        await ctx.add_init_script(f"try{{if(!sessionStorage.getItem('x')){{localStorage.setItem('pfs-consent',{json.dumps(value)});sessionStorage.setItem('x','1')}}}}catch(e){{}}")
        page = await ctx.new_page()
        await page.goto(home, wait_until="networkidle")
        R.ok(f"T6 {label} storage → banner again, no GA", await page.locator("#pfs-consent").is_visible() and not pr.google)
        await ctx.close()

    # T7 Romanian strings and a working privacy link
    pr = Probe()
    ctx = await new_context(browser, pr, gtag_src=gtag_src)
    page = await ctx.new_page()
    await page.goto(base + "/Phantom-Flipper-Suite/ro/law-enforcement-sniffer/", wait_until="networkidle")
    txt = await page.locator("#pfs-consent").inner_text()
    href = await page.locator("#pfs-consent a").get_attribute("href")
    resp = await ctx.request.get(href)
    R.ok("T7 RO banner in Romanian", "Refuz" in txt and "Setări cookie" in txt, txt[:80])
    R.ok("T7 RO privacy link resolves", href.endswith("/Phantom-Flipper-Suite/ro/confidentialitate/") and resp.status == 200, f"{href} {resp.status}")
    await ctx.close()


async def page_sweep(browser, base: str, gtag_src: str | None, R: Results, shots: str | None) -> None:
    """Every page × themes × widths: no CSP reports, no errors, no horizontal scroll, target sizes."""
    pr = Probe()
    for scheme in ("light", "dark"):
        for width in (320, 360, 768, 1280, 1440):
            ctx = await new_context(browser, pr, scheme=scheme, width=width, height=900, gtag_src=gtag_src)
            await ctx.add_init_script("try{localStorage.setItem('pfs-consent',JSON.stringify({v:1,a:'granted',t:Date.now()}))}catch(e){}")
            for path in PAGES:
                page = await ctx.new_page()
                r = await page.goto(base + path, wait_until="networkidle")
                if not R.ok(f"S {path} {scheme} {width}: HTTP 200", r and r.status == 200, str(r.status if r else None)):
                    await page.close()
                    continue
                m = await page.evaluate("""() => {
                  const de = document.documentElement;
                  const inText = el => !!el.closest('p, li, td, figcaption, blockquote, dd') && el.tagName === 'A' && !el.closest('.footer-legal, .card-actions, .top-links, .breadcrumb, .cc-b');
                  const small = [...document.querySelectorAll('a[href], button, summary')].filter(el => {
                    const r = el.getBoundingClientRect(); if (!r.width || !r.height) return false;
                    if (inText(el)) return false;
                    return r.width < 24 || r.height < 24;
                  }).map(el => (el.textContent || '').trim().slice(0, 30) + ' ' + Math.round(el.getBoundingClientRect().width) + 'x' + Math.round(el.getBoundingClientRect().height));
                  return {sw: de.scrollWidth, cw: de.clientWidth, small, theme: getComputedStyle(document.body).backgroundColor,
                          broken: [...document.images].filter(i => i.complete && i.naturalWidth === 0).map(i => i.src)};
                }""")
                R.ok(f"S {path} {scheme} {width}: no horizontal scroll", m["sw"] <= m["cw"], f"{m['sw']}>{m['cw']}")
                R.ok(f"S {path} {scheme} {width}: targets ≥ 24 px", not m["small"], "; ".join(m["small"][:4]))
                if width == 1280:
                    # lazy images: scroll through once, then everything must have decoded
                    await page.evaluate("async()=>{for(let y=0;y<document.documentElement.scrollHeight;y+=700){window.scrollTo(0,y);await new Promise(r=>setTimeout(r,40))}}")
                    await page.wait_for_timeout(300)
                    br = await page.evaluate("[...document.images].filter(i=>i.complete&&i.naturalWidth===0).map(i=>i.src)")
                    R.ok(f"S {path} {scheme}: no broken images", not br, ", ".join(br[:3]))
                if shots and width in (360, 1280) and path in ("/", "/Phantom-Flipper-Suite/", "/Phantom-Flipper-Suite/law-enforcement-sniffer/", "/Phantom-Flipper-Suite/privacy/", "/Phantom-Flipper-Suite/ro/confidentialitate/", "/ro/"):
                    name = (path.strip("/").replace("/", "_") or "root") + f"_{width}_{scheme}.png"
                    await page.evaluate("window.scrollTo(0,0)")
                    await page.screenshot(path=os.path.join(shots, name))
                await page.close()
            await ctx.close()
    R.ok("S zero CSP violations across all pages", not pr.csp, " | ".join(sorted(set(pr.csp))[:3]))
    R.ok("S zero JS/console errors across all pages", not pr.pageerrors and not pr.console, " | ".join(sorted(set(pr.pageerrors + pr.console))[:3]))


async def theme_nojs_404(browser, base: str, R: Results) -> None:
    pr = Probe()
    ctx = await new_context(browser, pr, scheme="light")
    await ctx.add_init_script("try{localStorage.setItem('pfs-consent',JSON.stringify({v:1,a:'denied',t:Date.now()}))}catch(e){}")
    page = await ctx.new_page()
    await page.goto(base + "/Phantom-Flipper-Suite/", wait_until="load")
    name0 = await page.evaluate("(()=>{const b=document.querySelector('.theme-toggle');return b.innerText+'|'+b.textContent})()")
    await page.locator(".theme-toggle").click()
    t = await page.evaluate("[document.documentElement.getAttribute('data-theme'), localStorage.getItem('pfs-theme'), document.querySelector('.theme-state').textContent]")
    R.ok("T9 theme toggles to dark and is stored", t[0] == "dark" and t[1] == "dark" and t[2] == ": dark", str(t))
    acc = await page.evaluate("(()=>{const b=document.querySelector('.theme-toggle');return (b.textContent||'').replace(/\\s+/g,' ').trim()})()")
    R.ok("T9 accessible name contains visible label 'Theme'", acc.startswith("Theme"), acc)
    await page.goto(base + "/", wait_until="load")
    R.ok("T9 theme persists on the root site (inline boot allowed by CSP hash)", await page.evaluate("document.documentElement.getAttribute('data-theme')") == "dark")
    await page.goto(base + "/ro/", wait_until="load")
    R.ok("T9 RO state label", (await page.locator(".theme-state").text_content()) == ": întunecată")
    R.ok("T9 no CSP violations", not pr.csp, " | ".join(pr.csp[:2]))
    await ctx.close()

    # T14 CSP is not decoration: injected inline and foreign scripts must be refused by the browser
    pr = Probe()
    ctx = await new_context(browser, pr)
    page = await ctx.new_page()
    await page.goto(base + "/Phantom-Flipper-Suite/privacy/", wait_until="load")
    await page.evaluate("""() => { const s = document.createElement('script'); s.textContent = 'window.__pwned = 1'; document.head.appendChild(s);
                                   const e = document.createElement('script'); e.src = 'https://evil.example/x.js'; document.head.appendChild(e); }""")
    await page.wait_for_timeout(500)
    pwned = await page.evaluate("window.__pwned === 1")
    R.ok("T14 CSP blocks an injected inline script", not pwned and any("inline" in c.lower() for c in pr.csp), " | ".join(pr.csp[:2]))
    R.ok("T14 CSP blocks a script from a foreign host", any("evil.example" in c for c in pr.csp), " | ".join(pr.csp[:2]))
    await ctx.close()

    # T10 JavaScript off: content intact, no banner, cookie button stays hidden
    pr = Probe()
    ctx = await new_context(browser, pr, js=False)
    for path in PAGES:
        page = await ctx.new_page()
        await page.goto(base + path, wait_until="load")
        h1 = await page.locator("h1").inner_text()
        hidden = await page.evaluate("[...document.querySelectorAll('[data-cc-open]')].every(b=>b.hidden)")
        R.ok(f"T10 no-JS {path}: h1 + content, no banner, settings hidden",
             bool(h1.strip()) and await page.locator("#pfs-consent").count() == 0 and hidden and await page.locator("main p").count() > 0)
        await page.close()
    await ctx.close()

    # T12 404s at depth: status 404, styled, every link on them resolves
    pr = Probe()
    ctx = await new_context(browser, pr)
    for miss, expect in (("/Phantom-Flipper-Suite/no/such/deep/page/", "Phantom Flipper Suite"), ("/no/such/thing", "z3r001")):
        page = await ctx.new_page()
        r = await page.goto(base + miss, wait_until="load")
        styled = await page.evaluate("getComputedStyle(document.body).fontFamily.includes('system-ui')")
        title = await page.title()
        links = await page.evaluate("[...document.querySelectorAll('a[href]')].filter(a=>!a.getAttribute('href').startsWith('#')).map(a=>a.href).filter(h=>h.startsWith(location.origin))")
        bad = []
        for h in links:
            rr = await ctx.request.get(h)
            if rr.status != 200:
                bad.append(f"{h} {rr.status}")
        R.ok(f"T12 {miss}: HTTP 404 + styled + right site", r.status == 404 and styled and expect in title, f"{r.status} {styled} {title}")
        R.ok(f"T12 {miss}: all links on the 404 resolve", not bad, "; ".join(bad[:3]))
        await page.close()
    R.ok("T12 404 pages: no CSP/JS errors", not pr.csp and not pr.pageerrors, " | ".join((pr.csp + pr.pageerrors)[:2]))
    await ctx.close()


async def crawl(browser, base: str, R: Results, external: bool) -> None:
    """T13: BFS over both sites; every same-origin URL answers 200; optional external link check."""
    ctx = await browser.new_context()
    await ctx.route(lambda u: any(g in u for g in GOOGLE), lambda r: r.fulfill(status=204, body=""))
    seen, queue, ext, bad = set(), ["/", "/Phantom-Flipper-Suite/"], set(), []
    page = await ctx.new_page()
    while queue:
        path = queue.pop(0)
        if path in seen:
            continue
        seen.add(path)
        r = await page.goto(base + path, wait_until="domcontentloaded")
        if not r or r.status != 200:
            bad.append(f"{path} {r.status if r else 'none'}")
            continue
        if not (r.headers.get("content-type", "").startswith("text/html")):
            continue
        hrefs = await page.evaluate("[...document.querySelectorAll('a[href],link[href],img[src],script[src]')].map(e=>e.href||e.src)")
        for h in hrefs:
            u = urllib.parse.urlsplit(h)
            if h.startswith(base):
                p = u.path + (("?" + u.query) if u.query else "")
                if p not in seen:
                    if p.endswith((".html", "/")) or "." not in p.rsplit("/", 1)[-1]:
                        queue.append(p)
                    else:
                        rr = await ctx.request.get(base + p)
                        seen.add(p)
                        if rr.status != 200:
                            bad.append(f"{p} {rr.status}")
            elif u.scheme in ("http", "https") and "z3r001.github.io" not in u.netloc:
                ext.add(h.split("#")[0])
    R.ok(f"T13 crawl: {len(seen)} same-origin URLs, all 200", not bad, "; ".join(bad[:5]))
    if external:
        dead = []
        for h in sorted(ext):
            try:
                rr = await ctx.request.get(h, timeout=20000, max_redirects=5)
                if rr.status >= 400 and rr.status not in (403, 429, 999):
                    dead.append(f"{h} {rr.status}")
            except Exception as ex:  # noqa: BLE001
                dead.append(f"{h} {type(ex).__name__}")
        R.ok(f"T13 external links: {len(ext)} checked", not dead, "; ".join(dead[:6]))
    await ctx.close()


async def main_async(a) -> int:
    srv, port = serve.start(a.root, a.project)
    base = f"http://127.0.0.1:{port}"
    R = Results()
    try:
        async with async_playwright() as p:
            browser = await p.chromium.launch(executable_path=CHROME, args=["--no-sandbox"])
            gtag_src = await fetch_real_gtag(browser)
            R.ok("gtag.js obtained for CSP testing (real Google code, served locally)", gtag_src is not None and "gtag" in (gtag_src or ""))
            if gtag_src is None:
                gtag_src = "window.__stub=1;"
            if a.shots:
                os.makedirs(a.shots, exist_ok=True)
            await consent_tests(browser, base, gtag_src, R, a.shots)
            await theme_nojs_404(browser, base, R)
            await page_sweep(browser, base, gtag_src, R, a.shots)
            await crawl(browser, base, R, a.external)
            await browser.close()
    finally:
        srv.shutdown()
    passed = len(R.items) - len(R.failed)
    for name, ok, detail in R.items:
        if not ok:
            print(f"FAIL {name} :: {detail}")
    print(f"\nBROWSER: {passed}/{len(R.items)} passed, {len(R.failed)} failed")
    if a.json:
        with open(a.json, "w", encoding="utf-8") as fh:
            json.dump([{"test": n, "ok": o, "detail": d} for n, o, d in R.items], fh, ensure_ascii=False, indent=1)
    return 1 if R.failed else 0


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    ap.add_argument("--project", required=True)
    ap.add_argument("--external", action="store_true", help="also check external links (needs network)")
    ap.add_argument("--shots", help="directory for screenshots")
    ap.add_argument("--json", help="write per-test results here")
    sys.exit(asyncio.run(main_async(ap.parse_args())))
