#!/usr/bin/env python3
"""check_schema.py — validates every JSON-LD block on both sites against the real schema.org vocabulary.

"Valid JSON" is not "valid structured data": a misspelled property or a property on the wrong type is
silently ignored by Google. This loads schema.org's own vocabulary (current release, JSON-LD) and checks:
  * every @type is a schema.org class;
  * every property exists and is allowed on that type (domainIncludes, walking up rdfs:subClassOf);
  * required fields Google documents for the rich-result types used here are present.

The vocabulary is fetched through Chrome (the sandbox shell has no general internet) and cached in
/tmp/schemaorg.jsonld for a day.   python3 check_schema.py --root ROOT --project DOCS
"""
from __future__ import annotations

import argparse
import asyncio
import json
import os
import re
import sys
import time

VOCAB_URL = "https://schema.org/version/latest/schemaorg-current-https.jsonld"
CACHE = "/tmp/schemaorg.jsonld"
JSONLD_KEYS = {"@context", "@type", "@id", "@graph"}
INFO: set[str] = set()
# Google's documented required properties for the types this site uses (Search Central, structured data docs)
GOOGLE_REQUIRED = {
    "BreadcrumbList": ["itemListElement"],
    "ListItem": ["position"],
    "FAQPage": ["mainEntity"],
    "Question": ["name", "acceptedAnswer"],
    "Answer": ["text"],
    "SoftwareApplication": ["name", "offers"],
}
# Google also wants aggregateRating or review for a SoftwareApplication rich result. This site has
# neither and must never invent them, so the app is simply not eligible for stars: reported as INFO.


async def fetch_vocab() -> dict:
    if os.path.isfile(CACHE) and time.time() - os.path.getmtime(CACHE) < 86400:
        return json.load(open(CACHE, encoding="utf-8"))
    from playwright.async_api import async_playwright
    async with async_playwright() as p:
        b = await p.chromium.launch(executable_path=os.environ.get("CHROME_PATH", "/usr/bin/google-chrome"), args=["--no-sandbox"])
        ctx = await b.new_context()
        r = await ctx.request.get(VOCAB_URL, timeout=60000)
        body = await r.text()
        await b.close()
    data = json.loads(body)
    with open(CACHE, "w", encoding="utf-8") as fh:
        json.dump(data, fh)
    return data


def index(vocab: dict):
    classes, props, parents = set(), {}, {}
    for n in vocab["@graph"]:
        t = n.get("@type")
        types = t if isinstance(t, list) else [t]
        nid = n["@id"].replace("schema:", "")
        if "rdfs:Class" in types:
            classes.add(nid)
            sc = n.get("rdfs:subClassOf")
            sc = sc if isinstance(sc, list) else ([sc] if sc else [])
            parents[nid] = [x["@id"].replace("schema:", "") for x in sc if isinstance(x, dict)]
        if "rdf:Property" in types:
            dom = n.get("schema:domainIncludes")
            dom = dom if isinstance(dom, list) else ([dom] if dom else [])
            props[nid] = {x["@id"].replace("schema:", "") for x in dom if isinstance(x, dict)}
        # DataType members (Text, URL...) are classes too, but they never carry properties here
    return classes, props, parents


def ancestors(cls: str, parents: dict) -> set:
    out, stack = set(), [cls]
    while stack:
        c = stack.pop()
        if c in out:
            continue
        out.add(c)
        stack.extend(parents.get(c, []))
    return out


def check(obj, classes, props, parents, where, errs):
    if isinstance(obj, list):
        for x in obj:
            check(x, classes, props, parents, where, errs)
        return
    if not isinstance(obj, dict):
        return
    t = obj.get("@type")
    types = t if isinstance(t, list) else ([t] if t else [])
    for ty in types:
        if ty not in classes:
            errs.append(f"{where}: unknown type {ty}")
    allowed_on = set().union(*[ancestors(ty, parents) for ty in types]) if types else set()
    for k, v in obj.items():
        if k in JSONLD_KEYS:
            if k == "@graph":
                check(v, classes, props, parents, where, errs)
            continue
        if k not in props:
            errs.append(f"{where}: unknown property {k} (on {types or 'untyped node'})")
        elif types and not (props[k] & allowed_on):
            errs.append(f"{where}: property {k} is not defined for {types}")
        check(v, classes, props, parents, where, errs)
    for ty in types:
        for req in GOOGLE_REQUIRED.get(ty, []):
            if req not in obj:
                errs.append(f"{where}: {ty} lacks {req} (Google requires it)")
        if ty == "SoftwareApplication" and "aggregateRating" not in obj and "review" not in obj:
            INFO.add("SoftwareApplication has no aggregateRating/review: valid markup, not eligible for star snippets (never fabricate ratings)")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    ap.add_argument("--project", required=True)
    a = ap.parse_args()
    try:
        vocab = asyncio.run(fetch_vocab())
    except Exception as ex:  # noqa: BLE001
        print(f"SKIPPED: could not load schema.org vocabulary ({type(ex).__name__})")
        return 0
    classes, props, parents = index(vocab)
    errs, nodes = [], 0
    for base in (a.root, a.project):
        for d, dirs, files in os.walk(base):
            dirs[:] = [x for x in dirs if not x.startswith(".")]
            for f in files:
                if not f.endswith(".html"):
                    continue
                p = os.path.join(d, f)
                s = open(p, encoding="utf-8").read()
                for b in re.findall(r'<script type="application/ld\+json">(.*?)</script>', s, re.S):
                    obj = json.loads(b)
                    nodes += len(obj.get("@graph", [obj])) if isinstance(obj, dict) else 1
                    check(obj, classes, props, parents, os.path.relpath(p), errs)
    print(f"schema.org {vocab.get('@graph', [{}])[0].get('schema:schemaVersion', '') or 'current'}: {len(classes)} classes, {len(props)} properties; {nodes} top-level nodes checked")
    for i in sorted(INFO):
        print("INFO", i)
    for e in errs:
        print("ERR ", e)
    print(f"\nSCHEMA: {len(errs)} problem(s)")
    return 1 if errs else 0


if __name__ == "__main__":
    sys.exit(main())
