#!/usr/bin/env python3
"""The page that a phone opens from the NFC tag of a report, in a real browser: what it shows, what it saves, what it does without a network.

    python3 tools/site/test_report.py --root ../z3r001.github.io --project docs [--shots DIR]

A report is packed here the way core/vp_pack.c packs it (tests/check_report_page.py compares that code with the page byte for byte). Checked at
360 px and on a desktop, light and dark: Yes saves the very file, No leaves the page as it is, a broken link shows the instructions, nothing
goes to another host, nothing is wider than the screen, no text is under 4.5:1. Needs playwright and Chrome.
"""
from __future__ import annotations

import argparse
import asyncio
import os
import subprocess
import sys
from pathlib import Path
from urllib.parse import quote

from playwright.async_api import async_playwright

HERE = Path(__file__).resolve().parent
NOTE = HERE.parents[1] / "tetra-sniffer" / "tetra_sniffer" / "assets" / "report" / "note.txt"
HEADER = "Date,Time,Uptime_s,Event,Band,Channel,Frequency_MHz,RSSI_dBm,Threshold_dBm,Margin_dB,Duration_s,Radio,Mode,Latitude,Longitude,Satellites,Detail"
NAME = "2026-12-25_14-07-09"
ROWS = [
    "2026-12-25,14:07:09,0.0,Session start,,,,,,,,Internal,Hybrid,,,,",
    "2026-12-25,14:32:07,1498.0,Alert,TETRA UL,49,381.212500,-58,-90,32,,Internal,Hybrid,45.1716154,28.7914400,8,",
    "2026-12-25,14:32:19,1510.0,Activity ended,TETRA UL,49,381.212500,-58,-90,32,12.3,Internal,Hybrid,45.1716154,28.7914400,8,",
    "2026-12-25,14:35:05,1676.0,Activity ended,PMR446,3,446.031250,-88,-95,7,125.4,Internal,Hybrid,,,,",
    '2026-12-25,14:40:00,1971.0,Session end,,,,,,,,Internal,Hybrid,,,,"2 alerts, <b>1</b> & 1"',
]
CONTRAST = """() => { const lum = (c) => { const v = c.match(/[\\d.]+/g).slice(0, 3).map((x) => { x /= 255; return x <= 0.04045 ? x / 12.92 : ((x + 0.055) / 1.055) ** 2.4; }); return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2]; };
  const bad = []; document.querySelectorAll('main *, footer *').forEach((e) => { if (!e.offsetParent || ![...e.childNodes].some((n) => n.nodeType === 3 && n.data.trim())) return;
  let b = e; while (b && /^rgba\\(.*, 0\\)$|transparent/.test(getComputedStyle(b).backgroundColor)) b = b.parentElement; const f = lum(getComputedStyle(e).color), g = lum(getComputedStyle(b || document.body).backgroundColor);
  const r = (Math.max(f, g) + 0.05) / (Math.min(f, g) + 0.05); if (r < 4.5) bad.push(e.textContent.trim().slice(0, 30) + ' ' + r.toFixed(2)); }); return bad; }"""


def link(language: str, missing: int = 0) -> str:
    def packed(text: str) -> str:
        return quote(text, safe="-._:()/").replace("%20", "+")
    before, out = [""] * 17, []
    for row in ROWS[missing:]:
        columns = row.split(",", 16)
        said = ["" if new == old else (packed(new) or "!") for new, old in zip(columns, before)]
        before = columns
        while said and not said[-1]:
            said.pop()
        out.append(",".join(said))
    return "#%s~%s.csv~%d~!~!~%s" % (language, NAME, missing, "~".join(out))


async def main() -> int:
    options = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    options.add_argument("--root", required=True)
    options.add_argument("--project", required=True)
    options.add_argument("--port", default="8791")
    options.add_argument("--shots", type=Path)
    options = options.parse_args()
    failures = 0

    def ok(what: str, passed: bool, seen: object = "") -> None:
        nonlocal failures
        failures += not passed
        print("%s  %s%s" % ("PASS" if passed else "FAIL", what, "" if passed else "  (%s)" % seen))

    server = subprocess.Popen([sys.executable, str(HERE / "serve.py"), "--root", options.root, "--project", options.project, "--port", options.port], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    await asyncio.sleep(1.5)
    page_url = "http://127.0.0.1:%s/Phantom-Flipper-Suite/report/" % options.port
    try:
        async with async_playwright() as play:
            chrome = os.environ.get("CHROME", "/usr/bin/google-chrome")
            browser = await play.chromium.launch(executable_path=chrome if os.path.exists(chrome) else None)
            for language, scheme, width in (("ro", "light", 360), ("en", "dark", 360), ("en", "light", 1280)):
                name = "%s, %s, %d px" % (language, scheme, width)
                context = await browser.new_context(viewport={"width": width, "height": 800}, color_scheme=scheme, accept_downloads=True)
                page = await context.new_page()
                errors, hosts = [], []
                page.on("pageerror", lambda e: errors.append(str(e)))
                page.on("console", lambda m: errors.append(m.text) if m.type == "error" else None)
                page.on("request", lambda r: hosts.append(r.url) if not r.url.startswith(("http://127.0.0.1", "blob:", "data:")) else None)
                await page.goto(page_url + link(language))
                await page.wait_for_function("navigator.serviceWorker.controller || navigator.serviceWorker.ready")
                ask = "Salvezi raportul în telefon?" if language == "ro" else "Save the report on this phone?"
                ok(name + ": the date, the question, what was heard", await page.inner_text("h1") == "25.12.2026, 14:07" and await page.inner_text("#question") == ask
                   and await page.locator("#list li").count() == 2 and "14:33:00" in await page.locator("#list li").first.inner_text(), await page.inner_text("main"))
                ok(name + ": a report is text, never markup", await page.locator("main b").count() == 0)
                if options.shots:
                    options.shots.mkdir(parents=True, exist_ok=True)
                    await page.screenshot(path=str(options.shots / ("report-%s-%s-%d.png" % (language, scheme, width))), full_page=True)
                contrast = await page.evaluate(CONTRAST)
                ok(name + ": every text is readable", not contrast, contrast)
                ok(name + ": nothing is wider than the screen", await page.evaluate("document.documentElement.scrollWidth") <= width)
                small = await page.evaluate("[...document.querySelectorAll('main button, main summary')].filter((e) => e.offsetParent && e.getBoundingClientRect().height < 44).map((e) => e.textContent)")
                ok(name + ": the buttons are large enough for a thumb", not small, small)
                async with page.expect_download() as download:
                    await page.click("#yes")
                saved = await download.value
                want = b"\xef\xbb\xbf" + NOTE.read_bytes().removeprefix(b"\xef\xbb\xbf") + (HEADER + "\r\n" + "\r\n".join(ROWS) + "\r\n").encode()
                ok(name + ": Yes saves the very file", saved.suggested_filename == NAME + ".csv" and Path(await saved.path()).read_bytes() == want, saved.suggested_filename)
                await page.reload()
                await page.click("#no")
                ok(name + ": No closes the question, a button to save stays", await page.is_hidden("#answer") and await page.is_visible("#later"))
                await context.set_offline(True)
                await page.reload()
                ok(name + ": it opens without a network, too", await page.inner_text("h1") == "25.12.2026, 14:07")
                await context.set_offline(False)
                errors[:] = [e for e in errors if "ERR_INTERNET_DISCONNECTED" not in e]
                await page.goto("about:blank")
                await page.goto(page_url + link(language, 2))
                async with page.expect_download() as download:
                    await page.click("#yes")
                ok(name + ": a shortened report says so and is called so", "2" in await page.inner_text("#part") and (await download.value).suggested_filename == NAME + "_part.csv")
                for wrong in ("", "#", "#main", "#ro~<b>~0~!~!", "#ro~a.csv~0~!~!~%E0"):
                    await page.goto("about:blank")
                    await page.goto(page_url + wrong)
                    ok(name + ": %r shows the instructions" % wrong, await page.is_visible("#empty") and await page.is_hidden("#report") and await page.inner_text("h1") == "A report, read by NFC")
                ok(name + ": no error, no other host", not errors and not hosts, errors + hosts)
                await context.close()
            await browser.close()
    finally:
        server.terminate()
    print("RESULT: %d failure(s)" % failures)
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(asyncio.run(main()))
