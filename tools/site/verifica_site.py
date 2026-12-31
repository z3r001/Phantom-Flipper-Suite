#!/usr/bin/env python3
"""verifica_site.py — static gatekeeper for the two GitHub Pages sites that share z3r001.github.io.

It checks the whole origin at once (root repo + Phantom-Flipper-Suite/docs), because the bugs that
matter cross the boundary: a root card image living in the project, a robots.txt that only works at
the root, one Person entity referenced from both sites, one consent decision for the whole origin.

Exit code 1 on any ERR. WARN never fails the build but the target for a release is zero of both.

  python3 verifica_site.py --root repos/z3r001.github.io --project repos/Phantom-Flipper-Suite/docs
"""
from __future__ import annotations

import argparse
import base64
import hashlib
import json
import os
import re
import sys
import urllib.parse
import xml.etree.ElementTree as ET
from dataclasses import dataclass, field

SITE = "https://z3r001.github.io/"
PREFIX = "Phantom-Flipper-Suite/"
PERSON_ID = SITE + "#person"
GA_HOST = "www.googletagmanager.com"
TITLE_MAX, TITLE_WARN = 60, 58          # user's SEO standard: <= 58 (seo-content-engine), hard stop at 60
DESC_MIN, DESC_MAX, DESC_WARN = 50, 160, 145
# Regression guard: the ETSI standard is "TETRA", never with dots; the app is called TETRA Sniffer.
STANDARD_MISNAMED = re.compile(r"T\.E\.T\.R\.A\.\s+(?:and|&amp;|&|or|și|sau|shi)\s+PMR446|T\.E\.T\.R\.A\.\s+\(Terrestrial|"
                               r"T\.E\.T\.R\.A\.\s+(?:stands for|înseamnă|uplink|downlink)|What is T\.E\.T\.R\.A\.,|Ce este T\.E\.T\.R\.A\. și")


@dataclass
class Page:
    rel: str            # path relative to its site dir
    site: str           # "root" | "project"
    path: str           # filesystem path
    url: str            # public URL
    src: str = ""
    is404: bool = False
    noindex: bool = False
    is_reader: bool = False  # report/: opened by an NFC tag with a report behind the "#", never by a search engine


@dataclass
class Report:
    errs: list[str] = field(default_factory=list)
    warns: list[str] = field(default_factory=list)

    def E(self, where: str, msg: str) -> None:
        self.errs.append(f"ERR  {where}: {msg}")

    def W(self, where: str, msg: str) -> None:
        self.warns.append(f"WARN {where}: {msg}")


def sha256_b64(text: str) -> str:
    return "sha256-" + base64.b64encode(hashlib.sha256(text.encode("utf-8")).digest()).decode()


class Origin:
    """URL <-> file mapping that mirrors GitHub Pages for this origin."""

    def __init__(self, root: str, project: str):
        self.root = os.path.abspath(root)
        self.project = os.path.abspath(project)

    def file_for(self, url: str) -> str | None:
        if not url.startswith(SITE):
            return None
        path = urllib.parse.unquote(urllib.parse.urlsplit(url).path).lstrip("/")
        if path == PREFIX.rstrip("/") or path.startswith(PREFIX):
            base, rel = self.project, path[len(PREFIX):] if path.startswith(PREFIX) else ""
        else:
            base, rel = self.root, path
        full = os.path.normpath(os.path.join(base, rel))
        if not full.startswith(base):
            return None
        if os.path.isdir(full):
            full = os.path.join(full, "index.html")
            return full if os.path.isfile(full) else None
        if os.path.isfile(full):
            return full
        return None

    def url_for(self, site: str, rel: str) -> str:
        base = SITE if site == "root" else SITE + PREFIX
        rel = rel.replace(os.sep, "/")
        if rel.endswith("index.html"):
            rel = rel[: -len("index.html")]
        return base + rel


def collect(origin: Origin) -> list[Page]:
    pages = []
    for site, base in (("root", origin.root), ("project", origin.project)):
        for d, dirs, files in os.walk(base):
            dirs[:] = [x for x in dirs if not x.startswith(".") and x not in ("node_modules",)]
            if site == "root" and os.path.abspath(d).startswith(origin.project):
                continue
            for f in files:
                if not f.endswith(".html") or re.match(r"google[0-9a-f]+\.html$", f):
                    continue
                rel = os.path.relpath(os.path.join(d, f), base)
                p = Page(rel=rel.replace(os.sep, "/"), site=site, path=os.path.join(d, f), url=origin.url_for(site, rel))
                p.src = open(p.path, encoding="utf-8").read()
                if (moved := re.search(r'<meta http-equiv="refresh" content="0; url=([^"]+)">', p.src)):  # an old address: only its target counts
                    target = moved.group(1)
                    here = os.path.join(origin.project, target.split("/Phantom-Flipper-Suite/", 1)[-1], "index.html")
                    if not os.path.isfile(here) or f'<link rel="canonical" href="{target}">' not in p.src:
                        sys.exit(f"{p.path}: sends people to {target}, which is not a page of the site or not its canonical address")
                    continue
                p.is404 = f == "404.html" and os.path.dirname(rel) == ""
                p.is_reader = site == "project" and rel.replace(os.sep, "/") == "report/index.html"
                p.noindex = bool(re.search(r'<meta name="robots" content="[^"]*noindex', p.src))
                pages.append(p)
    return sorted(pages, key=lambda p: (p.site, p.rel))


def meta(src: str, attr: str, val: str) -> str | None:
    m = re.search(r'<meta\s+%s="%s"\s+content="([^"]*)"' % (attr, re.escape(val)), src)
    return m.group(1) if m else None


def unescape(s: str) -> str:
    import html
    return html.unescape(s)


def resolve(page: Page, href: str) -> str:
    return urllib.parse.urljoin(page.url, href)


def check_page(p: Page, origin: Origin, rep: Report, all_pages: dict[str, Page]) -> None:
    s, where = p.src, f"{p.site}:{p.rel}"
    head = s.split("</head>")[0] if "</head>" in s else s
    if not re.match(r"<!doctype html>", s, re.I):
        rep.E(where, "missing <!doctype html>")
    if not re.search(r'<html[^>]+lang="(en|ro)"', s):
        rep.E(where, "<html lang> missing or not en/ro")
    cs = head.find('<meta charset="utf-8">')
    if cs < 0 or cs > 1024:
        rep.E(where, "<meta charset=utf-8> missing or not in the first 1024 bytes")
    if '<meta name="viewport" content="width=device-width, initial-scale=1">' not in head:
        rep.E(where, "viewport meta missing")

    # ---- CSP: present, early, and actually covering every inline script on the page
    csp = meta(head, "http-equiv", "Content-Security-Policy")
    if not csp:
        rep.E(where, "no Content-Security-Policy meta")
        csp = ""
    else:
        if head.find("Content-Security-Policy") > min([i for i in (head.find("<script"), head.find("<style")) if i >= 0] or [10**9]):
            rep.E(where, "CSP meta must come before the first <script>/<style> it governs")
        for must in ("default-src 'none'", "base-uri 'none'", "form-action 'none'") if p.is_reader else ("default-src 'self'", "object-src 'none'", "base-uri 'none'"):
            if must not in csp:
                rep.E(where, f"CSP lacks {must}")
        if "'unsafe-eval'" in csp or re.search(r"script-src[^;]*'unsafe-inline'", csp):
            rep.E(where, "CSP script-src allows unsafe-inline/unsafe-eval")
    script_src = re.search(r"script-src ([^;]*)", csp)
    script_src = script_src.group(1).split() if script_src else []
    for m in re.finditer(r"<script(?![^>]*\bsrc=)(?![^>]*type=\"application/ld\+json\")[^>]*>(.*?)</script>", s, re.S):
        h = sha256_b64(m.group(1))
        if f"'{h}'" not in script_src:
            rep.E(where, f"inline script not allowed by CSP (add '{h}' or move it to a file)")
    for m in re.finditer(r'<script[^>]*\bsrc="([^"]+)"', s):
        u = urllib.parse.urlsplit(resolve(p, m.group(1)))
        if u.netloc not in ("z3r001.github.io",) and not any(t.strip("'") in (f"https://{u.netloc}",) for t in script_src):
            rep.E(where, f"external script host {u.netloc} not in CSP script-src")
        if u.netloc == GA_HOST:
            rep.E(where, "gtag.js loaded straight from HTML: analytics must stay behind consent (assets/site.js)")
    if re.search(r"\son[a-z]+\s*=\s*\"", s):
        rep.E(where, "inline event handler attribute (blocked by CSP, and bad practice)")
    if "javascript:" in s:
        rep.E(where, "javascript: URL")
    n_style = len(re.findall(r'\sstyle="', s))
    if n_style:
        rep.W(where, f"{n_style} inline style attribute(s): keep styling in the stylesheet")
    if "googletagmanager" in s and "assets/site.js" not in s:
        rep.E(where, "mentions Google tag without the consent-gated loader")

    # ---- title / description
    t = re.search(r"<title>([^<]*)</title>", s)
    title = unescape(t.group(1)) if t else ""
    if not title:
        rep.E(where, "missing <title>")
    elif len(title) > TITLE_MAX:
        rep.E(where, f"title {len(title)} chars > {TITLE_MAX}: {title}")
    elif len(title) > TITLE_WARN and not p.is404:
        rep.W(where, f"title {len(title)} chars > {TITLE_WARN}: {title}")
    d = meta(head, "name", "description")
    desc = unescape(d) if d else ""
    if not desc:
        rep.E(where, "missing meta description")
    elif not DESC_MIN <= len(desc) <= DESC_MAX:
        rep.E(where, f"description {len(desc)} chars outside {DESC_MIN}-{DESC_MAX}")
    elif len(desc) > DESC_WARN and not p.is404:
        rep.W(where, f"description {len(desc)} chars > {DESC_WARN}")
    if STANDARD_MISNAMED.search(s):
        rep.E(where, "the radio standard is written 'T.E.T.R.A.': the ETSI standard is TETRA")

    # ---- 404 pages: noindex, no canonical, every reference root-absolute (served at any depth)
    if p.is404:
        if not p.noindex:
            rep.E(where, "404 page must be noindex")
        if 'rel="canonical"' in s:
            rep.E(where, "404 page must not declare a canonical")
        for m in re.finditer(r'(?:href|src)="([^"#][^"]*)"', s):
            v = m.group(1)
            if not re.match(r"(https?:|/|mailto:|data:)", v):
                rep.E(where, f"relative reference in 404 page breaks on deep URLs: {v}")
    elif p.is_reader:
        # what a report says must stay on the phone: no analytics, no other host, nothing for a search engine to keep
        if not p.noindex:
            rep.E(where, "the report page must be noindex")
        if "site.js" in s or "google" in s or re.search(r"(?:script|connect|img|worker)-src[^;]*https?:", csp):
            rep.E(where, "the report page must load nothing but its own files")
        if '<meta name="referrer" content="no-referrer">' not in s:
            rep.E(where, "the report page must send no referrer")
        code = open(os.path.join(os.path.dirname(p.path), "report.js"), encoding="utf-8").read()
        if re.search(r"\b(fetch|XMLHttpRequest|sendBeacon|WebSocket|innerHTML|eval)\b", code):
            rep.E(where, "report.js must neither talk to a server nor write HTML")
    else:
        c = re.search(r'<link rel="canonical" href="([^"]+)"', head)
        if not c:
            rep.E(where, "missing canonical")
        elif c.group(1) != p.url:
            rep.E(where, f"canonical {c.group(1)} != {p.url}")
        for k in ("og:type", "og:title", "og:description", "og:image", "og:url", "og:image:alt"):
            if meta(head, "property", k) is None:
                rep.E(where, f"missing {k}")
        if meta(head, "property", "og:url") not in (None, p.url):
            rep.E(where, "og:url differs from canonical")
        if meta(head, "name", "twitter:card") != "summary_large_image":
            rep.E(where, "twitter:card missing")
        ogt = meta(head, "property", "og:title")
        if ogt is not None and unescape(ogt) != title:
            rep.W(where, "og:title differs from <title>")
        robots = meta(head, "name", "robots") or ""
        if "noindex" in robots:
            rep.E(where, "indexable page carries noindex")
        # without it Google shows a thumbnail at most, and Discover needs the large one
        if "max-image-preview:large" not in robots:
            rep.E(where, "robots meta without max-image-preview:large")
    if "://flipperzero.one" in s:
        rep.E(where, "flipperzero.one redirects to flipper.net: link to the final address")

    # ---- structure
    h1 = len(re.findall(r"<h1[\s>]", s))
    if h1 != 1:
        rep.E(where, f"{h1} <h1> elements (exactly one expected)")
    if len(re.findall(r'<main id="main"', s)) != 1:
        rep.E(where, 'exactly one <main id="main"> landmark expected')
    if '<a class="skip-link" href="#main">' not in s:
        rep.E(where, "skip link missing")
    if not re.search(r'<header class="topbar">', s):
        rep.E(where, "top bar is not a <header> landmark")
    ids = re.findall(r'\sid="([^"]+)"', s)
    for i in sorted({x for x in ids if ids.count(x) > 1}):
        rep.E(where, f"duplicate id: {i}")
    for tag in re.findall(r"<a\b[^>]*target=\"_blank\"[^>]*>", s):
        if "noopener" not in tag:
            rep.E(where, "target=_blank without rel=noopener")
    for im in re.findall(r"<img\b[^>]*>", s):
        if not re.search(r'\salt="[^"]+"', im):
            rep.E(where, f"<img> without meaningful alt: {im[:80]}")
        if "width=" not in im or "height=" not in im:
            rep.E(where, f"<img> without width/height (layout shift): {im[:80]}")
    m = re.search(r'<button class="theme-toggle"[^>]*>(.*?)</button>', s, re.S)
    if m:
        if "aria-label" in m.group(0):
            rep.E(where, "theme button aria-label hides the visible label (WCAG 2.5.3)")
        if 'class="vh theme-state"' not in m.group(1):
            rep.E(where, "theme button lacks the spoken state span")
    if "data-cc-open" in s and not re.search(r"<button[^>]*data-cc-open[^>]*\bhidden\b", s):
        rep.E(where, "cookie-settings button must ship hidden (shown by JS only)")
    if p.site == "project" and not p.is_reader and "data-cc-open" not in s:
        rep.E(where, "project page without the Cookie settings button")
    if p.site == "project" and not re.search(r'href="[^"]*(privacy/|confidentialitate/)"', s):
        rep.E(where, "project page without a link to the privacy notice")

    # ---- JSON-LD
    blocks = re.findall(r'<script type="application/ld\+json">(.*?)</script>', s, re.S)
    if not blocks and not p.is404 and not p.is_reader:
        rep.E(where, "no JSON-LD")
    for b in blocks:
        try:
            obj = json.loads(b)
        except Exception as ex:  # noqa: BLE001 — any parse failure is the finding
            rep.E(where, f"JSON-LD does not parse: {ex}")
            continue
        def walk(x):
            if isinstance(x, dict):
                if x.get("@type") == "Person" and x.get("@id") != PERSON_ID:
                    rep.E(where, f"Person node without the shared @id {PERSON_ID}")
                if x.get("@type") == "VideoObject":
                    for k in ("contentUrl", "thumbnailUrl"):
                        if x.get(k) and not origin.file_for(x[k]):
                            rep.E(where, f"VideoObject {k} does not exist: {x[k]}")
                # Google dropped the FAQ result in May 2026; the answers stay on the page, once, as text
                if x.get("@type") == "FAQPage":
                    rep.E(where, "FAQPage markup: a second copy of the answers that no longer earns anything")
                for v in x.values():
                    walk(v)
            elif isinstance(x, list):
                for v in x:
                    walk(v)
        walk(obj)

    # ---- links, images, scripts: every same-origin reference must exist (srcset candidates included)
    refs = [m.group(1) for m in re.finditer(r'(?:href|src|poster)="([^"]+)"', s)]
    for m in re.finditer(r'srcset="([^"]+)"', s):
        cands = [c.strip().split()[0] for c in m.group(1).split(",") if c.strip()]
        refs += cands
        tag = s[s.rfind("<img", 0, m.start()):s.find(">", m.end()) + 1]
        if "sizes=" not in tag and any(c.strip().endswith("w") for c in m.group(1).split(",")):
            rep.E(where, "srcset with w-descriptors needs a sizes attribute")
    for v in refs:
        if v.startswith(("mailto:", "tel:", "data:", "#")) or v.startswith("//"):
            continue
        u = resolve(p, v)
        if not u.startswith(SITE):
            continue
        frag = urllib.parse.urlsplit(u).fragment
        target = origin.file_for(u.split("#")[0].split("?")[0])
        if not target:
            rep.E(where, f"broken same-origin reference: {v}")
            continue
        if frag and target.endswith(".html"):
            tsrc = open(target, encoding="utf-8").read()
            if not re.search(r'\sid="%s"' % re.escape(frag), tsrc):
                rep.E(where, f"fragment #{frag} does not exist in {u.split('#')[0]}")

    # ---- hreflang: self-reference, x-default, reciprocity, targets exist
    hl = re.findall(r'<link rel="alternate" hreflang="([^"]+)" href="([^"]+)"', head)
    if not p.is404 and not p.is_reader and not hl:
        rep.E(where, "no hreflang alternates")
    if hl:
        langs = dict(hl)
        if p.url not in langs.values():
            rep.E(where, "hreflang set without self-reference")
        if "x-default" not in langs:
            rep.E(where, "hreflang x-default missing")
        for lang, u in hl:
            tf = origin.file_for(u)
            if not tf:
                rep.E(where, f"hreflang {lang} points to a missing page: {u}")
                continue
            tp = all_pages.get(u)
            if tp and p.url not in [x for _, x in re.findall(r'<link rel="alternate" hreflang="([^"]+)" href="([^"]+)"', tp.src)]:
                rep.E(where, f"hreflang not reciprocal: {u} does not point back")
            if tp:
                tl = re.search(r'<html[^>]+lang="([a-z]+)"', tp.src)
                if lang in ("en", "ro") and tl and tl.group(1) != lang:
                    rep.E(where, f"hreflang {lang} points to a page declared lang={tl.group(1)}")


def check_sitemap(origin: Origin, site: str, base_dir: str, pages: list[Page], rep: Report, covers: tuple = ()) -> None:
    # `covers`: sites whose indexable pages MUST be listed here (the root sitemap is the one robots.txt announces)
    f = os.path.join(base_dir, "sitemap.xml")
    where = f"{site}:sitemap.xml"
    if not os.path.isfile(f):
        rep.E(where, "missing")
        return
    try:
        tree = ET.parse(f)
    except ET.ParseError as ex:
        rep.E(where, f"not well-formed XML: {ex}")
        return
    ns = {"s": "http://www.sitemaps.org/schemas/sitemap/0.9", "x": "http://www.w3.org/1999/xhtml"}
    locs = []
    for u in tree.getroot().findall("s:url", ns):
        loc = u.findtext("s:loc", default="", namespaces=ns).strip()
        locs.append(loc)
        if not origin.file_for(loc):
            rep.E(where, f"URL does not exist: {loc}")
        lm = u.findtext("s:lastmod", default="", namespaces=ns)
        if not re.match(r"\d{4}-\d{2}-\d{2}", lm):
            rep.E(where, f"lastmod missing/invalid for {loc}")
        alts = {a.get("hreflang"): a.get("href") for a in u.findall("x:link", ns)}
        page = next((p for p in pages if p.url == loc), None)
        if page and page.noindex:
            rep.E(where, f"sitemap lists a noindex page: {loc}")
        if page:
            page_alts = dict(re.findall(r'<link rel="alternate" hreflang="([^"]+)" href="([^"]+)"', page.src))
            if alts and alts != page_alts:
                rep.E(where, f"xhtml:link alternates for {loc} differ from the page's hreflang")
            if not alts and page_alts:
                rep.W(where, f"{loc} has hreflang on the page but none in the sitemap")
    if len(locs) != len(set(locs)):
        rep.E(where, "duplicate <loc> entries")
    for p in pages:
        if p.site in (covers or (site,)) and not p.is404 and not p.noindex and p.url not in locs:
            rep.E(where, f"indexable page missing from sitemap: {p.url}")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True, help="checkout of z3r001.github.io")
    ap.add_argument("--project", required=True, help="Phantom-Flipper-Suite/docs")
    a = ap.parse_args()
    origin = Origin(a.root, a.project)
    rep = Report()
    pages = collect(origin)
    by_url = {p.url: p for p in pages if not p.is404}
    for p in pages:
        check_page(p, origin, rep, by_url)

    # JSON-LD graph integrity: every {"@id": X} reference must point at a node defined somewhere on the origin
    defined, refs = set(), []
    for p in pages:
        for b in re.findall(r'<script type="application/ld\+json">(.*?)</script>', p.src, re.S):
            try:
                obj = json.loads(b)
            except Exception:  # noqa: BLE001 — already reported per page
                continue
            def walk(x, page=p):
                if isinstance(x, dict):
                    if "@id" in x and "@type" in x:
                        defined.add(x["@id"])
                    elif set(x) == {"@id"}:
                        refs.append((page, x["@id"]))
                    for v in x.values():
                        walk(v, page)
                elif isinstance(x, list):
                    for v in x:
                        walk(v, page)
            walk(obj)
    # one Person, one identity: language-neutral facts must agree on every page that describes it
    facts: dict[str, dict[str, set]] = {}
    for p in pages:
        for b in re.findall(r'<script type="application/ld\+json">(.*?)</script>', p.src, re.S):
            try:
                obj = json.loads(b)
            except Exception:  # noqa: BLE001
                continue
            def collect_person(x, page=p):
                if isinstance(x, dict):
                    if x.get("@type") == "Person" and x.get("@id") == PERSON_ID:
                        for k in ("name", "alternateName", "url", "sameAs"):
                            if k in x:
                                facts.setdefault(k, {}).setdefault(json.dumps(x[k], sort_keys=True), set()).add(f"{page.site}:{page.rel}")
                    for v in x.values():
                        collect_person(v, page)
                elif isinstance(x, list):
                    for v in x:
                        collect_person(v, page)
            collect_person(obj)
    for k, vals in facts.items():
        if len(vals) > 1:
            rep.E("origin", f"Person.{k} disagrees across pages: " + " vs ".join(f"{v} ({len(w)} pages, e.g. {sorted(w)[0]})" for v, w in vals.items()))
    for p, ref in refs:
        if ref not in defined:
            rep.E(f"{p.site}:{p.rel}", f"JSON-LD reference to an @id defined nowhere on the origin: {ref}")
    if PERSON_ID not in defined:
        rep.E("origin", f"the shared Person {PERSON_ID} is not defined on any page")

    # one design system: identical stylesheet on every page of the origin
    css = {}
    for p in pages:
        m = re.search(r"<style>(.*?)</style>", p.src, re.S)
        css.setdefault(hashlib.sha1((m.group(1) if m else "").encode()).hexdigest()[:10], []).append(f"{p.site}:{p.rel}")
    if len(css) > 1:
        rep.E("origin", "stylesheets drifted between pages: " + "; ".join(f"{k}={len(v)} pages ({v[0]}…)" for k, v in css.items()))

    # GA id only in the consent-gated loader
    for p in pages:
        if "G-JPNQBTJHPJ" in p.src:
            rep.E(f"{p.site}:{p.rel}", "GA measurement ID hard-coded in HTML; it belongs in assets/site.js only")
    sj = os.path.join(a.project, "assets", "site.js")
    if not os.path.isfile(sj):
        rep.E("project:assets/site.js", "missing")
    else:
        js = open(sj, encoding="utf-8").read()
        for needle, why in (("gtag('consent', 'default'", "consent default"), ("analytics_storage: 'denied'", "denied default"),
                            ("ga-disable-", "opt-out switch on revoke"), ("allow_google_signals: false", "signals off")):
            if needle not in js:
                rep.E("project:assets/site.js", f"missing {why} ({needle})")
        i_def, i_load = js.find("gtag('consent', 'default'"), js.find("function loadAnalytics")
        if i_def < 0 or i_load < 0 or i_def > i_load:
            rep.E("project:assets/site.js", "consent default must be pushed before the loader is defined/used")

    # The root sitemap lists every page of both sites and is the only one robots.txt announces.
    # The project's own sitemap stays (footer links + Search Console property) and is checked too.
    check_sitemap(origin, "root", a.root, pages, rep, covers=("root", "project"))
    check_sitemap(origin, "project", a.project, pages, rep)
    rb = os.path.join(a.root, "robots.txt")
    if not os.path.isfile(rb):
        rep.E("root:robots.txt", "missing (crawlers only read the root robots.txt)")
    else:
        txt = open(rb, encoding="utf-8").read()
        sms = re.findall(r"^Sitemap:\s*(\S+)\s*$", txt, re.M)
        if sms != [SITE + "sitemap.xml"]:
            rep.E("root:robots.txt", f"does not announce {SITE}sitemap.xml as the single sitemap (found: {sms})")
        # A blanket `Disallow: /` is fine for scrapers; it is an error for anyone who should find the site.
        import urllib.robotparser as _rp
        rpz = _rp.RobotFileParser()
        rpz.parse(txt.splitlines())
        for agent in ("*", "Bingbot", "DuckDuckBot", "Slackbot"):
            if not rpz.can_fetch(agent, SITE) or not rpz.can_fetch(agent, SITE + PREFIX):
                rep.E("root:robots.txt", f"blocks the whole site for {agent}")
        for agent in ("AhrefsBot", "CCBot", "Bytespider"):
            if rpz.can_fetch(agent, SITE):
                rep.W("root:robots.txt", f"{agent} is not blocked (intended policy blocks scrapers and dataset crawlers)")
    for site, base in (("root", a.root), ("project", a.project)):
        if not os.path.isfile(os.path.join(base, "favicon.svg")):
            rep.E(f"{site}:favicon.svg", "missing (browsers request /favicon.ico otherwise → console 404)")

    print(f"Pages checked: {len(pages)} ({sum(p.site == 'root' for p in pages)} root, {sum(p.site == 'project' for p in pages)} project)")
    for line in rep.warns + rep.errs:
        print(line)
    print(f"\nRESULT: {len(rep.errs)} ERR, {len(rep.warns)} WARN")
    return 1 if rep.errs else 0


if __name__ == "__main__":
    sys.exit(main())
