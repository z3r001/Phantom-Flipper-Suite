#!/usr/bin/env python3
"""test_ux.py — the UI/UX gate (skill ui-ux-architect-pro, modules 1, 5 and 7):
  * one dominant primary CTA above the fold on every landing-type page, at 360 / 768 / 1440 px;
  * INP-style interaction latency from the Event Timing API, with the CPU throttled 4x
    (mid-range phone), for every interactive control the site owns: theme, Accept, Refuse, settings;
  * :focus-visible ring present and >= 3:1 against its background (WCAG 1.4.11), both themes;
  * CLS = 0 during load (layout-shift entries).

  python3 test_ux.py --root ROOT --project DOCS [--shots DIR]
"""
from __future__ import annotations

import argparse
import asyncio
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import serve  # noqa: E402
from playwright.async_api import async_playwright  # noqa: E402

CHROME = os.environ.get("CHROME_PATH", "/usr/bin/google-chrome")
CTA_PAGES = ["/", "/ro/", "/Phantom-Flipper-Suite/", "/Phantom-Flipper-Suite/ro/", "/Phantom-Flipper-Suite/phantom-flipper-suite/",
             "/Phantom-Flipper-Suite/ro/phantom-flipper-suite/", "/Phantom-Flipper-Suite/law-enforcement-sniffer/",
             "/Phantom-Flipper-Suite/ro/law-enforcement-sniffer/"]
OBS = """window.__ev=[];window.__cls=0;
new PerformanceObserver(l=>{for(const e of l.getEntries()){if(e.interactionId)window.__ev.push(e.duration)}}).observe({type:'event',durationThreshold:16,buffered:true});
new PerformanceObserver(l=>{for(const e of l.getEntries()){if(!e.hadRecentInput)window.__cls+=e.value}}).observe({type:'layout-shift',buffered:true});"""


def lum(rgb):
    def f(v):
        v /= 255
        return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
    r, g, b = rgb
    return 0.2126 * f(r) + 0.7152 * f(g) + 0.0722 * f(b)


def ratio(a, b):
    la, lb = sorted((lum(a), lum(b)), reverse=True)
    return (la + 0.05) / (lb + 0.05)


def rgb(s):
    return tuple(int(float(x)) for x in re.findall(r"[\d.]+", s)[:3])


async def main_async(a) -> int:
    srv, port = serve.start(a.root, a.project)
    base = f"http://127.0.0.1:{port}"
    res = []
    ok = lambda t, c, d="": res.append((t, bool(c), d))  # noqa: E731
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path=CHROME, args=["--no-sandbox"])

        # 1. one dominant CTA above the fold
        for w, h in ((360, 800), (768, 1024), (1440, 900)):
            ctx = await b.new_context(viewport={"width": w, "height": h})
            await ctx.route(lambda u: "google" in u, lambda r: r.fulfill(status=204, body=""))
            await ctx.add_init_script("try{localStorage.setItem('pfs-consent',JSON.stringify({v:1,a:'denied',t:Date.now()}))}catch(e){}")
            for path in CTA_PAGES:
                pg = await ctx.new_page()
                await pg.goto(base + path, wait_until="load")
                r = await pg.evaluate("""()=>{const el=document.querySelector('main .btn-primary');if(!el)return null;
                  const r=el.getBoundingClientRect();const cs=getComputedStyle(el);
                  return {top:r.top,bottom:r.bottom,bg:cs.backgroundColor,fg:cs.color,
                          above:[...document.querySelectorAll('main .btn-primary')].filter(e=>e.getBoundingClientRect().bottom<=innerHeight).length}}""")
                ok(f"CTA {w}px {path}: first primary CTA fully above the fold", r and r["bottom"] <= h, str(r and round(r["bottom"])))
                ok(f"CTA {w}px {path}: exactly one primary CTA in the first screen", r and r["above"] == 1, str(r and r["above"]))
                ok(f"CTA {w}px {path}: CTA text contrast >= 4.5", r and ratio(rgb(r["fg"]), rgb(r["bg"])) >= 4.5,
                   str(r and round(ratio(rgb(r["fg"]), rgb(r["bg"])), 2)))
                await pg.close()
            await ctx.close()

        # 2. INP-style latency with 4x CPU throttle, and CLS during load
        worst = 0.0
        for scheme in ("light", "dark"):
            ctx = await b.new_context(viewport={"width": 412, "height": 915}, color_scheme=scheme, has_touch=False)
            await ctx.route(lambda u: "google" in u, lambda r: r.fulfill(status=204, body=""))
            await ctx.add_init_script(OBS)
            pg = await ctx.new_page()
            cdp = await ctx.new_cdp_session(pg)
            await cdp.send("Emulation.setCPUThrottlingRate", {"rate": 4})
            await pg.goto(base + "/Phantom-Flipper-Suite/law-enforcement-sniffer/", wait_until="networkidle")
            await pg.locator(".theme-toggle").click()
            await pg.locator(".theme-toggle").click()
            await pg.locator('#pfs-consent button[data-cc="denied"]').click()
            await pg.locator("footer [data-cc-open]").click()
            await pg.locator('#pfs-consent button[data-cc="granted"]').click()
            await pg.keyboard.press("Tab")
            await pg.wait_for_timeout(600)
            ev = await pg.evaluate("window.__ev")
            cls = await pg.evaluate("window.__cls")
            m = max(ev) if ev else 0
            worst = max(worst, m)
            ok(f"INP {scheme}: {len(ev)} interactions measured, worst {m:.0f} ms (CPU 4x) <= 200", ev and m <= 200, str([round(x) for x in ev]))
            ok(f"CLS {scheme}: {cls:.3f} < 0.1 during load and banner", cls < 0.1)
            await ctx.close()

        # 3. :focus-visible ring on our controls, >= 3:1 against the surface it sits on
        for scheme in ("light", "dark"):
            ctx = await b.new_context(viewport={"width": 1440, "height": 900}, color_scheme=scheme)
            await ctx.route(lambda u: "google" in u, lambda r: r.fulfill(status=204, body=""))
            pg = await ctx.new_page()
            await pg.goto(base + "/Phantom-Flipper-Suite/", wait_until="load")
            for i in range(1, 6):
                await pg.keyboard.press("Tab")
                info = await pg.evaluate("""()=>{const e=document.activeElement;const cs=getComputedStyle(e);
                  let n=e.parentElement,bg='rgba(0, 0, 0, 0)';while(n){const c=getComputedStyle(n).backgroundColor;if(!c.startsWith('rgba(0, 0, 0, 0')){bg=c;break}n=n.parentElement}
                  if(bg.startsWith('rgba(0, 0, 0, 0'))bg=getComputedStyle(document.body).backgroundColor;
                  return {t:(e.textContent||e.className).trim().slice(0,24),style:cs.outlineStyle,w:parseFloat(cs.outlineWidth),col:cs.outlineColor,bg}}""")
                ring = info["style"] != "none" and info["w"] >= 2
                ok(f"FOCUS {scheme} tab {i} '{info['t']}': visible ring >= 2px and >= 3:1",
                   ring and ratio(rgb(info["col"]), rgb(info["bg"])) >= 3, f"{info['style']} {info['w']} {round(ratio(rgb(info['col']), rgb(info['bg'])), 2)}")
                if a.shots and i in (1, 2):
                    await pg.screenshot(path=os.path.join(a.shots, f"focus_{scheme}_tab{i}.png"))
            await ctx.close()
        await b.close()
    srv.shutdown()
    for t, c, d in res:
        if not c:
            print(f"FAIL {t} :: {d}")
        elif t.startswith(("INP", "CLS")) or (t.startswith("FOCUS") and a.verbose):
            print(f"ok   {t} {d}")
    print(f"\nUX: {sum(1 for r in res if r[1])}/{len(res)} passed")
    return 0 if all(r[1] for r in res) else 1


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    ap.add_argument("--project", required=True)
    ap.add_argument("--shots")
    ap.add_argument("--verbose", action="store_true")
    a = ap.parse_args()
    if a.shots:
        os.makedirs(a.shots, exist_ok=True)
    sys.exit(asyncio.run(main_async(a)))
