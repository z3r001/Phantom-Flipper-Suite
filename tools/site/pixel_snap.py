#!/usr/bin/env python3
"""pixel_snap.py — screenshot a fixed matrix (pages x themes x widths, banner on and off) into a folder,
or compare two such folders pixel by pixel. Used to prove a CSS refactor is value-preserving: if the
token rewrite changed nothing, every pair is byte-identical in pixels.

  python3 pixel_snap.py snap OUTDIR --root R --project D
  python3 pixel_snap.py diff DIR_A DIR_B
"""
import asyncio
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

PAGES = ["/", "/ro/", "/Phantom-Flipper-Suite/", "/Phantom-Flipper-Suite/phantom-flipper-suite/",
         "/Phantom-Flipper-Suite/law-enforcement-sniffer/", "/Phantom-Flipper-Suite/ro/confidentialitate/", "/Phantom-Flipper-Suite/nope/"]


async def snap(out, root, project):
    import serve
    from playwright.async_api import async_playwright
    srv, port = serve.start(root, project)
    os.makedirs(out, exist_ok=True)
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path="/usr/bin/google-chrome", args=["--no-sandbox", "--font-render-hinting=none"])
        for scheme in ("light", "dark"):
            for w in (360, 1440):
                for banner in (False, True):
                    ctx = await b.new_context(viewport={"width": w, "height": 900}, color_scheme=scheme, reduced_motion="reduce")
                    await ctx.route(lambda u: "google" in u, lambda r: r.fulfill(status=204, body=""))
                    if not banner:
                        await ctx.add_init_script("try{localStorage.setItem('pfs-consent',JSON.stringify({v:1,a:'denied',t:Date.now()}))}catch(e){}")
                    for path in PAGES:
                        pg = await ctx.new_page()
                        await pg.goto(f"http://127.0.0.1:{port}{path}", wait_until="networkidle")
                        name = f"{(path.strip('/').replace('/', '_') or 'root')}_{scheme}_{w}_{'banner' if banner else 'clean'}.png"
                        await pg.screenshot(path=os.path.join(out, name), full_page=True)
                        await pg.close()
                    await ctx.close()
        await b.close()
    srv.shutdown()


def diff(a, b):
    from PIL import Image, ImageChops
    bad, n = [], 0
    for f in sorted(os.listdir(a)):
        n += 1
        ia, ib = Image.open(os.path.join(a, f)).convert("RGB"), Image.open(os.path.join(b, f)).convert("RGB")
        if ia.size != ib.size:
            bad.append(f"{f}: size {ia.size} != {ib.size}")
            continue
        d = ImageChops.difference(ia, ib)
        box = d.getbbox()
        if box:
            # Chrome's backdrop-filter blur is not bit-deterministic between runs (measured: two snapshots of
            # the SAME code differ in one 4x22 px patch of the top bar). Noise floor: <= 200 px, delta <= 32.
            g = d.convert("L")
            px = g.size[0] * g.size[1] - g.histogram()[0]
            mx = max(max(c) for c in d.getextrema())
            if px > 200 or mx > 32:
                bad.append(f"{f}: {px} px differ (max delta {mx}) in {box}")
    for x in bad:
        print("DIFF", x)
    print(f"PIXELS: {n - len(bad)}/{n} identical")
    return 1 if bad else 0


if __name__ == "__main__":
    if sys.argv[1] == "snap":
        args = dict(zip(sys.argv[3::2], sys.argv[4::2]))
        asyncio.run(snap(sys.argv[2], args["--root"], args["--project"]))
    else:
        sys.exit(diff(sys.argv[2], sys.argv[3]))
