"""Mutation tests for verifica_site.py: a gate that never fails is decoration.

Each test breaks ONE thing in a throwaway copy of the real sites and demands that the verifier exits 1
with the right complaint. The untouched copy must pass with 0 ERR and 0 WARN.
Files are hard-linked, then the one file being mutated is rewritten (os.replace), so the originals
can never be modified by a test.
"""
from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys

import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
BASE = os.path.dirname(TOOLS)
ROOT = os.environ.get("SITE_ROOT", os.path.join(BASE, "repos", "z3r001.github.io"))
DOCS = os.environ.get("SITE_DOCS", os.path.join(BASE, "repos", "Phantom-Flipper-Suite", "docs"))


def _copy(tmp):
    r, d = os.path.join(tmp, "root"), os.path.join(tmp, "docs")
    ign = shutil.ignore_patterns(".git", "node_modules")
    shutil.copytree(ROOT, r, ignore=ign, copy_function=os.link)
    shutil.copytree(DOCS, d, ignore=ign, copy_function=os.link)
    return r, d


def _edit(path, fn):
    with open(path, encoding="utf-8") as fh:
        s = fh.read()
    new = fn(s)
    assert new != s, f"mutation did not change {path}"
    tmp = path + ".mut"
    with open(tmp, "w", encoding="utf-8") as fh:
        fh.write(new)
    os.replace(tmp, path)  # breaks the hard link: the original file is untouched


def _run(r, d):
    p = subprocess.run([sys.executable, os.path.join(TOOLS, "verifica_site.py"), "--root", r, "--project", d],
                       capture_output=True, text=True)
    return p.returncode, p.stdout


def test_clean_tree_passes(tmp_path):
    r, d = _copy(str(tmp_path))
    code, out = _run(r, d)
    assert code == 0, out
    assert "RESULT: 0 ERR, 0 WARN" in out, out


MUTANTS = [
    ("report page with analytics", "docs/report/index.html", lambda s: s.replace('<script src="report.js">', '<script src="../assets/site.js"></script>\n<script src="report.js">', 1), "must load nothing but its own files"),
    ("report page can call out", "docs/report/index.html", lambda s: s.replace("connect-src 'self'", "connect-src 'self' https://example.org", 1), "must load nothing but its own files"),
    ("report page indexable", "docs/report/index.html", lambda s: s.replace('content="noindex, nofollow, noarchive, nosnippet"', 'content="index"', 1), "the report page must be noindex"),
    ("report page sends a referrer", "docs/report/index.html", lambda s: s.replace('  <meta name="referrer" content="no-referrer">\n', "", 1), "must send no referrer"),
    ("report page talks to a server", "docs/report/report.js", lambda s: s.replace("function save(report) {", "function save(report) {\n    fetch('/x', { method: 'POST', body: report.csv });", 1), "must neither talk to a server"),
    ("no CSP", "docs/index.html", lambda s: re.sub(r'\s*<meta http-equiv="Content-Security-Policy"[^>]*>', "", s, count=1), "no Content-Security-Policy meta"),
    ("inline boot edited, hash stale", "docs/index.html", lambda s: s.replace('localStorage.getItem("pfs-theme")', 'localStorage.getItem("pfs-theme" )', 1), "inline script not allowed by CSP"),
    ("gtag in HTML", "docs/index.html", lambda s: s.replace("</head>", '<script async src="https://www.googletagmanager.com/gtag/js?id=X"></script>\n</head>', 1), "gtag.js loaded straight from HTML"),
    ("privacy link removed", "docs/tetra-sniffer/index.html", lambda s: s.replace('<a href="../privacy/">Privacy</a>', "", 1), "without a link to the privacy notice"),
    ("hreflang not reciprocal", "docs/ro/index.html", lambda s: s.replace('hreflang="en" href="https://z3r001.github.io/Phantom-Flipper-Suite/"', 'hreflang="en" href="https://z3r001.github.io/Phantom-Flipper-Suite/privacy/"', 1), "hreflang"),
    ("two h1", "docs/privacy/index.html", lambda s: s.replace("</main>", "<h1>again</h1></main>", 1), "<h1> elements"),
    ("title too long", "docs/privacy/index.html", lambda s: re.sub(r"<title>[^<]*</title>", "<title>" + "x" * 70 + "</title>", s, count=1), "title 70 chars"),
    ("description too short", "docs/privacy/index.html", lambda s: re.sub(r'(<meta name="description" content=")[^"]*"', r'\g<1>short"', s, count=1), "description 5 chars"),
    ("standard misnamed again", "docs/tetra-sniffer/index.html", lambda s: s.replace("detects TETRA and PMR446", "detects T.E.T.R.A. and PMR446", 1), "ETSI standard is TETRA"),
    ("page dropped from sitemap", "docs/sitemap.xml", lambda s: re.sub(r"\s*<url>\s*<loc>https://z3r001\.github\.io/Phantom-Flipper-Suite/privacy/</loc>.*?</url>", "", s, count=1, flags=re.S), "indexable page missing from sitemap"),
    ("robots blocks everyone", "root/robots.txt", lambda s: s.replace("User-agent: *\nAllow: /", "User-agent: *\nDisallow: /", 1), "blocks the whole site for"),
    ("robots shuts a search engine out", "root/robots.txt", lambda s: s.replace("User-agent: Bytespider", "User-agent: Bingbot\nUser-agent: Bytespider", 1), "blocks the whole site for Bingbot"),
    ("robots forgets its sitemap", "root/robots.txt", lambda s: s.replace("Sitemap: https://z3r001.github.io/sitemap.xml", "", 1), "does not announce"),
    ("robots announces a second sitemap", "root/robots.txt", lambda s: s + "Sitemap: https://z3r001.github.io/Phantom-Flipper-Suite/sitemap.xml\n", "does not announce"),
    ("root sitemap drops a project page", "root/sitemap.xml", lambda s: re.sub(r"\s*<url>\s*<loc>https://z3r001\.github\.io/Phantom-Flipper-Suite/privacy/</loc>.*?</url>", "", s, count=1, flags=re.S), "indexable page missing from sitemap"),
    ("relative link in 404", "docs/404.html", lambda s: s.replace('href="/Phantom-Flipper-Suite/privacy/"', 'href="privacy/"', 1), "relative reference in 404"),
    ("inline handler", "docs/privacy/index.html", lambda s: s.replace("<main id=\"main\">", '<main id="main" onclick="x()">', 1), "inline event handler"),
    ("Person @id changed", "root/index.html", lambda s: s.replace('"@id": "https://z3r001.github.io/#person"', '"@id": "https://z3r001.github.io/#me"', 1), "defined nowhere on the origin"),
    ("Person node @id changed", "root/index.html", lambda s: s.replace('"@type": "Person",\n      "@id": "https://z3r001.github.io/#person"', '"@type": "Person",\n      "@id": "https://z3r001.github.io/#me"', 1), "Person node without the shared @id"),
    ("stylesheet drift", "docs/privacy/index.html", lambda s: s.replace("--radius:16px;", "--radius:15px;", 1), "stylesheets drifted"),
    ("FAQ markup back", "docs/tetra-sniffer/index.html", lambda s: s.replace("</head>", '<script type="application/ld+json">{"@context":"https://schema.org","@type":"FAQPage","mainEntity":[]}</script>\n</head>', 1), "FAQPage markup"),
    ("small previews only", "docs/tetra-sniffer/index.html", lambda s: s.replace("index,follow,max-image-preview:large", "index,follow", 1), "max-image-preview:large"),
    ("old address of the Flipper site", "docs/index.html", lambda s: s.replace("https://flipper.net/", "https://flipperzero.one/", 1), "redirects to flipper.net"),
    ("dead fragment", "docs/privacy/index.html", lambda s: s.replace('<a class="skip-link" href="#main">', '<a class="skip-link" href="#nowhere">', 1), "skip link missing"),
    ("cookie button visible without JS", "docs/index.html", lambda s: s.replace("data-cc-open hidden", "data-cc-open", 1), "must ship hidden"),
    ("blank target without noopener", "root/index.html", lambda s: s.replace('target="_blank" rel="noopener">Visit tulceni.ro', 'target="_blank">Visit tulceni.ro', 1), "noopener"),
    ("img without alt", "root/index.html", lambda s: re.sub(r'(<img src="/Phantom-Flipper-Suite/media/TS_youtube[^>]*?) alt="[^"]*"', r"\1", s, count=1), "without meaningful alt"),
    ("theme aria-label back", "docs/privacy/index.html", lambda s: s.replace('<button class="theme-toggle" type="button">', '<button class="theme-toggle" type="button" aria-label="Toggle">', 1), "WCAG 2.5.3"),
    ("sitemap alternates disagree", "docs/sitemap.xml", lambda s: s.replace('hreflang="x-default" href="https://z3r001.github.io/Phantom-Flipper-Suite/privacy/"', 'hreflang="x-default" href="https://z3r001.github.io/Phantom-Flipper-Suite/ro/confidentialitate/"', 1), "differ from the page's hreflang"),
    ("GA id in HTML", "docs/privacy/index.html", lambda s: s.replace("</main>", "<p>G-JPNQBTJHPJ</p></main>", 1), "GA measurement ID hard-coded"),
    ("consent default removed", "docs/assets/site.js", lambda s: s.replace("gtag('consent', 'default'", "gtag('consent', 'deflt'", 1), "missing consent default"),
    ("broken srcset candidate", "docs/ro/index.html", lambda s: s.replace("VPP_social_banner_960x540.webp 960w", "VPP_social_banner_9x5.webp 960w", 1), "broken same-origin reference"),
    ("canonical wrong", "docs/ro/confidentialitate/index.html", lambda s: s.replace('<link rel="canonical" href="https://z3r001.github.io/Phantom-Flipper-Suite/ro/confidentialitate/">', '<link rel="canonical" href="https://z3r001.github.io/Phantom-Flipper-Suite/privacy/">', 1), "canonical"),
    ("Person url disagrees", "docs/tetra-sniffer/index.html", lambda s: s.replace('"url": "https://z3r001.github.io/"', '"url": "https://tulceni.ro"', 1), "Person.url disagrees"),
    ("noindex on a real page", "root/ro/index.html", lambda s: s.replace('content="index,follow,max-image-preview:large"', 'content="noindex"', 1), "sitemap lists a noindex page"),
]


@pytest.mark.parametrize("name,rel,fn,expect", MUTANTS, ids=[m[0] for m in MUTANTS])
def test_mutant_is_caught(tmp_path, name, rel, fn, expect):
    r, d = _copy(str(tmp_path))
    target = os.path.join(r if rel.startswith("root/") else d, rel.split("/", 1)[1])
    _edit(target, fn)
    code, out = _run(r, d)
    assert code == 1, f"{name}: verifier did not fail\n{out}"
    assert expect in out, f"{name}: expected '{expect}' in output\n{out}"
