#!/usr/bin/env python3
"""
github_pages_ping.py — Notificare autonomă IndexNow, WebSub, XML-RPC și Archive.org
calibrată pentru GitHub Pages (https://z3r001.github.io/Phantom-Flipper-Suite/).
Zero dependențe externe (doar Python 3.10+ stdlib).
"""

from __future__ import annotations

import argparse
import concurrent.futures
import dataclasses
import hashlib
import ipaddress
import json
import os
import re
import secrets
import socket
import sqlite3
import sys
import threading
import time
import unittest
import urllib.error
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET
from html.parser import HTMLParser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from xml.sax.saxutils import escape as xml_escape


DEFAULT_SITE_NAME = "Phantom Flipper Suite"
DEFAULT_BASE_URL = "https://z3r001.github.io/Phantom-Flipper-Suite/"
DEFAULT_TIMEOUT = 12.0
USER_AGENT = "PhantomPagesPinger/1.0 (+https://z3r001.github.io/Phantom-Flipper-Suite/)"

IGNORED_EXTENSIONS = {
    ".css", ".js", ".mjs", ".map", ".json",
    ".png", ".jpg", ".jpeg", ".gif", ".webp", ".svg", ".ico",
    ".woff", ".woff2", ".ttf", ".eot",
    ".fap", ".fal", ".zip", ".tar", ".gz", ".bin", ".hex",
}

KEY_PATTERN = re.compile(r"^[a-f0-9]{32}$")


class NoRedirectHandler(urllib.request.HTTPRedirectHandler):
    """Blochează redirect-urile HTTP către domenii terțe pe endpoint-urile de ping."""

    def redirect_request(self, req, fp, code, msg, headers, newurl):
        raise urllib.error.HTTPError(
            req.full_url, code, f"Redirect blocat către {newurl}", headers, fp
        )


def build_strict_opener() -> urllib.request.OpenerDirector:
    return urllib.request.build_opener(NoRedirectHandler())


def normalize_and_validate_url(
    raw_url: str,
    allowed_host: str,
    allowed_prefix: str,
    *,
    allow_private_for_test: bool = False,
) -> str:
    """
    Validează URL-ul:
    1. Schemă http/https și host exact (z3r001.github.io).
    2. Cale strict sub prefixul proiectului (/Phantom-Flipper-Suite/).
    3. Protecție SSRF: blochează IP-urile private/loopback/link-local.
    4. Elimină fragmentul (#...) pentru a evita duplicatele în IndexNow.
    """
    cleaned = raw_url.strip()
    parsed = urllib.parse.urlsplit(cleaned)
    if parsed.scheme not in ("http", "https") or not parsed.hostname:
        raise ValueError(f"URL invalid: {raw_url!r}")

    host = parsed.hostname.lower()
    if host != allowed_host.lower():
        raise ValueError(f"Host neautorizat: {host} (așteptat {allowed_host})")

    norm_prefix = allowed_prefix.rstrip("/")
    path = parsed.path or "/"
    if norm_prefix and not (path == norm_prefix or path.startswith(norm_prefix + "/")):
        raise ValueError(f"Cale în afara proiectului: {path} (prefix permis: {norm_prefix}/)")

    if not allow_private_for_test:
        try:
            infos = socket.getaddrinfo(host, None)
        except socket.gaierror as exc:
            raise ValueError(f"Rezoluție DNS eșuată pentru {host}: {exc}") from exc

        for info in infos:
            ip_obj = ipaddress.ip_address(info[4][0])
            if not ip_obj.is_global:
                raise ValueError(f"Blocare SSRF: {host} rezolvă spre IP non-public ({ip_obj})")

    # Elimină fragmentul (#secțiune)
    return urllib.parse.urlunsplit((parsed.scheme, parsed.netloc, path, parsed.query, ""))


class InternalLinkExtractor(HTMLParser):
    """Extrage link-urile HTML interne dintr-o pagină statică."""

    def __init__(self, page_url: str) -> None:
        super().__init__()
        self.page_url = page_url
        self.links: set[str] = set()

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        if tag.lower() != "a":
            return
        for attr_name, attr_val in attrs:
            if attr_name.lower() == "href" and attr_val:
                href = attr_val.strip()
                if href.startswith(("#", "mailto:", "tel:", "javascript:")):
                    continue
                resolved = urllib.parse.urljoin(self.page_url, href)
                ext = Path(urllib.parse.urlsplit(resolved).path).suffix.lower()
                if ext not in IGNORED_EXTENSIONS:
                    self.links.add(resolved)


@dataclasses.dataclass(frozen=True)
class PageSnapshot:
    url: str
    content_hash: str


class StateDB:
    """Memorie SQLite locală pentru a trimite ping exclusiv la pagini noi sau modificate."""

    def __init__(self, db_path: str) -> None:
        self.conn = sqlite3.connect(db_path)
        self.conn.execute(
            """
            CREATE TABLE IF NOT EXISTS gh_pages_state (
                url TEXT PRIMARY KEY,
                content_hash TEXT NOT NULL,
                last_pinged INTEGER NOT NULL
            )
            """
        )
        self.conn.commit()

    def filter_changed(self, snapshots: list[PageSnapshot]) -> list[PageSnapshot]:
        changed: list[PageSnapshot] = []
        cur = self.conn.cursor()
        for snap in snapshots:
            cur.execute("SELECT content_hash FROM gh_pages_state WHERE url = ?", (snap.url,))
            row = cur.fetchone()
            if row is None or row[0] != snap.content_hash:
                changed.append(snap)
        return changed

    def mark_sent(self, snapshots: list[PageSnapshot]) -> None:
        now = int(time.time())
        with self.conn:
            for snap in snapshots:
                self.conn.execute(
                    """
                    INSERT INTO gh_pages_state (url, content_hash, last_pinged)
                    VALUES (?, ?, ?)
                    ON CONFLICT(url) DO UPDATE SET
                        content_hash = excluded.content_hash,
                        last_pinged = excluded.last_pinged
                    """,
                    (snap.url, snap.content_hash, now),
                )

    def close(self) -> None:
        self.conn.close()


def fetch_bytes(url: str, timeout: float = DEFAULT_TIMEOUT) -> tuple[int, bytes]:
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT}, method="GET")
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            return resp.getcode(), resp.read()
    except urllib.error.HTTPError as exc:
        return exc.code, b""
    except Exception:
        return 0, b""


def discover_github_pages_site(
    base_url: str,
    allowed_host: str,
    allowed_prefix: str,
    *,
    allow_private_for_test: bool = False,
) -> tuple[list[PageSnapshot], str | None]:
    """
    Descoperă automat paginile din site-ul GitHub Pages:
    - Verifică sitemap.xml
    - Verifică feed.xml / atom.xml (pentru activarea WebSub)
    - Scanează index.html și calculează amprenta SHA-256 pe fiecare pagină validă
    """
    base_clean = normalize_and_validate_url(
        base_url, allowed_host, allowed_prefix, allow_private_for_test=allow_private_for_test
    )
    if not base_clean.endswith("/"):
        base_clean += "/"

    candidate_urls: set[str] = {base_clean}
    discovered_feed: str | None = None

    # 1. Verifică sitemap.xml
    sitemap_url = urllib.parse.urljoin(base_clean, "sitemap.xml")
    sm_code, sm_body = fetch_bytes(sitemap_url)
    if sm_code == 200 and sm_body:
        try:
            root = ET.fromstring(sm_body)
            sm_ns = "{http://www.sitemaps.org/schemas/sitemap/0.9}"
            for loc in root.findall(f".//{sm_ns}loc"):
                if loc.text:
                    try:
                        u = normalize_and_validate_url(
                            loc.text,
                            allowed_host,
                            allowed_prefix,
                            allow_private_for_test=allow_private_for_test,
                        )
                        candidate_urls.add(u)
                    except ValueError:
                        continue
        except ET.ParseError:
            pass

    # 2. Verifică existența unui feed RSS/Atom pentru WebSub
    for feed_name in ("feed.xml", "atom.xml", "rss.xml"):
        f_url = urllib.parse.urljoin(base_clean, feed_name)
        f_code, f_body = fetch_bytes(f_url)
        if f_code == 200 and (b"<feed" in f_body or b"<rss" in f_body):
            discovered_feed = f_url
            break

    # 3. Extrage link-urile interne din pagina principală
    root_code, root_html = fetch_bytes(base_clean)
    snapshots: list[PageSnapshot] = []
    if root_code == 200 and root_html:
        snapshots.append(
            PageSnapshot(url=base_clean, content_hash=hashlib.sha256(root_html).hexdigest())
        )
        parser = InternalLinkExtractor(base_clean)
        parser.feed(root_html.decode("utf-8", errors="replace"))
        for raw_link in parser.links:
            try:
                valid_link = normalize_and_validate_url(
                    raw_link,
                    allowed_host,
                    allowed_prefix,
                    allow_private_for_test=allow_private_for_test,
                )
                candidate_urls.add(valid_link)
            except ValueError:
                continue

    # 4. Calculează hash-ul real pentru restul paginilor descoperite
    for target in sorted(candidate_urls):
        if target == base_clean and snapshots:
            continue
        code, body = fetch_bytes(target)
        if code == 200 and body:
            snapshots.append(
                PageSnapshot(url=target, content_hash=hashlib.sha256(body).hexdigest())
            )

    return snapshots, discovered_feed


@dataclasses.dataclass
class DispatchResult:
    service: str
    ok: bool
    status: int
    detail: str


class GitHubPagesDispatcher:
    def __init__(
        self,
        site_name: str,
        base_url: str,
        indexnow_key: str | None = None,
        feed_url: str | None = None,
        include_archive: bool = False,
        indexnow_endpoint: str = "https://api.indexnow.org/indexnow",
        websub_hubs: tuple[str, ...] = (
            "https://pubsubhubbub.appspot.com/",
            "https://pubsubhubbub.superfeedr.com/",
        ),
        xmlrpc_endpoints: tuple[str, ...] = (
            "https://rpc.pingomatic.com/",
            "https://rpc.twingly.com/",
        ),
        timeout: float = DEFAULT_TIMEOUT,
    ) -> None:
        self.site_name = site_name
        self.base_url = base_url.rstrip("/") + "/"
        self.host = urllib.parse.urlsplit(self.base_url).hostname or ""
        self.indexnow_key = indexnow_key
        self.feed_url = feed_url
        self.include_archive = include_archive
        self.indexnow_endpoint = indexnow_endpoint
        self.websub_hubs = websub_hubs
        self.xmlrpc_endpoints = xmlrpc_endpoints
        self.timeout = timeout
        self.opener = build_strict_opener()

    def _post(self, url: str, data: bytes, content_type: str, label: str) -> DispatchResult:
        req = urllib.request.Request(
            url,
            data=data,
            headers={"Content-Type": content_type, "User-Agent": USER_AGENT},
            method="POST",
        )
        try:
            with self.opener.open(req, timeout=self.timeout) as resp:
                code = resp.getcode()
                return DispatchResult(label, 200 <= code < 300, code, "OK")
        except urllib.error.HTTPError as exc:
            # 3xx = ping livrat (ex. Archive.org redirecționează spre snapshot
            # după o salvare reușită). Redirect-ul nu este urmat, dar nu e eșec.
            return DispatchResult(label, 300 <= exc.code < 400, exc.code, str(exc.reason))
        except Exception as exc:
            return DispatchResult(label, False, 0, str(exc))

    def _get(self, url: str, label: str) -> DispatchResult:
        req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT}, method="GET")
        try:
            with self.opener.open(req, timeout=self.timeout) as resp:
                code = resp.getcode()
                return DispatchResult(label, 200 <= code < 300, code, "OK")
        except urllib.error.HTTPError as exc:
            # 3xx = ping livrat (vezi _post).
            return DispatchResult(label, 300 <= exc.code < 400, exc.code, str(exc.reason))
        except Exception as exc:
            return DispatchResult(label, False, 0, str(exc))

    def _ping_indexnow(self, urls: list[str]) -> DispatchResult:
        assert self.indexnow_key is not None
        # keyLocation indică fișierul <key>.txt din rădăcina proiectului GitHub Pages
        payload = json.dumps(
            {
                "host": self.host,
                "key": self.indexnow_key,
                "keyLocation": f"{self.base_url}{self.indexnow_key}.txt",
                "urlList": urls[:10000],
            }
        ).encode("utf-8")
        return self._post(
            self.indexnow_endpoint,
            payload,
            "application/json; charset=utf-8",
            "IndexNow (Bing/Yandex/Seznam/Naver)",
        )

    def _ping_websub(self, hub: str) -> DispatchResult:
        assert self.feed_url is not None
        form = urllib.parse.urlencode({"hub.mode": "publish", "hub.url": self.feed_url}).encode("utf-8")
        hub_host = urllib.parse.urlsplit(hub).hostname or hub
        return self._post(
            hub,
            form,
            "application/x-www-form-urlencoded",
            f"WebSub ({hub_host})",
        )

    def _ping_xmlrpc(self, rpc_url: str, target_url: str) -> DispatchResult:
        s_name = xml_escape(self.site_name)
        s_url = xml_escape(self.base_url)
        t_url = xml_escape(target_url)

        if self.feed_url:
            f_url = xml_escape(self.feed_url)
            xml_body = (
                '<?xml version="1.0" encoding="UTF-8"?>'
                "<methodCall>"
                "<methodName>weblogUpdates.extendedPing</methodName>"
                "<params>"
                f"<param><value>{s_name}</value></param>"
                f"<param><value>{s_url}</value></param>"
                f"<param><value>{t_url}</value></param>"
                f"<param><value>{f_url}</value></param>"
                "</params>"
                "</methodCall>"
            )
        else:
            xml_body = (
                '<?xml version="1.0" encoding="UTF-8"?>'
                "<methodCall>"
                "<methodName>weblogUpdates.ping</methodName>"
                "<params>"
                f"<param><value>{s_name}</value></param>"
                f"<param><value>{t_url}</value></param>"
                "</params>"
                "</methodCall>"
            )

        rpc_host = urllib.parse.urlsplit(rpc_url).hostname or rpc_url
        return self._post(
            rpc_url,
            xml_body.encode("utf-8"),
            "text/xml; charset=utf-8",
            f"XML-RPC ({rpc_host})",
        )

    def dispatch(self, urls: list[str]) -> list[DispatchResult]:
        if not urls:
            return []

        futures = []
        with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:
            if self.indexnow_key:
                futures.append(pool.submit(self._ping_indexnow, urls))

            if self.feed_url:
                for hub in self.websub_hubs:
                    futures.append(pool.submit(self._ping_websub, hub))

            primary_url = urls[0]
            for rpc in self.xmlrpc_endpoints:
                futures.append(pool.submit(self._ping_xmlrpc, rpc, primary_url))

            if self.include_archive:
                encoded = urllib.parse.quote(primary_url, safe=":/?&=")
                futures.append(
                    pool.submit(
                        self._get,
                        f"https://web.archive.org/save/{encoded}",
                        "Archive.org SavePageNow",
                    )
                )

            return [f.result() for f in concurrent.futures.as_completed(futures)]


def detect_key_in_directory(directory: Path) -> str | None:
    """Caută automat un fișier <32-hex>.txt în rădăcina repository-ului local."""
    if not directory.is_dir():
        return None
    for entry in directory.iterdir():
        if entry.is_file() and entry.suffix == ".txt" and KEY_PATTERN.match(entry.stem):
            content = entry.read_text(encoding="utf-8").strip()
            if content == entry.stem:
                return entry.stem
    return None


def init_repository_files(repo_dir: Path, script_source: Path, custom_key: str | None = None) -> tuple[str, Path, Path]:
    """
    Pregătește repository-ul GitHub Pages:
    1. Creează <cheie>.txt în rădăcină pentru validarea IndexNow.
    2. Copiază scriptul în scripts/github_pages_ping.py.
    3. Creează .github/workflows/auto-ping.yml pentru rulare automată la fiecare push.
    """
    resolved_dir = repo_dir.resolve()
    if not resolved_dir.is_dir():
        raise FileNotFoundError(f"Directorul nu există: {resolved_dir}")

    key = custom_key or detect_key_in_directory(resolved_dir) or secrets.token_hex(16)
    if not KEY_PATTERN.match(key):
        raise ValueError("Cheia IndexNow trebuie să aibă exact 32 caractere hexazecimale mici.")

    key_file = resolved_dir / f"{key}.txt"
    key_file.write_text(f"{key}\n", encoding="utf-8")

    scripts_dir = resolved_dir / "scripts"
    scripts_dir.mkdir(parents=True, exist_ok=True)
    target_script = scripts_dir / "github_pages_ping.py"
    if script_source.resolve() != target_script.resolve():
        target_script.write_text(script_source.read_text(encoding="utf-8"), encoding="utf-8")

    workflows_dir = resolved_dir / ".github" / "workflows"
    workflows_dir.mkdir(parents=True, exist_ok=True)
    workflow_file = workflows_dir / "auto-ping.yml"
    workflow_file.write_text(
        """name: Auto-Ping Search Engines (GitHub Pages)

on:
  push:
    branches: ["main", "gh-pages"]
  workflow_dispatch:

jobs:
  ping-search-engines:
    runs-on: ubuntu-latest
    steps:
      - name: Checkout repository
        uses: actions/checkout@v4

      - name: Setup Python
        uses: actions/setup-python@v5
        with:
          python-version: "3.12"

      - name: Așteaptă propagarea CDN GitHub Pages
        run: sleep 30

      - name: Rulează GitHub Pages Pinger
        run: |
          python3 scripts/github_pages_ping.py \\
            --site-name "Phantom Flipper Suite" \\
            --base-url "https://z3r001.github.io/Phantom-Flipper-Suite/" \\
            --key-dir . \\
            --force \\
            --archive
""",
        encoding="utf-8",
    )

    return key, key_file, workflow_file


# ==============================================================================
# Suită integrată de teste unitare (TDD)
# ==============================================================================

class _MockEndpointHandler(BaseHTTPRequestHandler):
    hits: list[tuple[str, bytes]] = []
    lock = threading.Lock()

    def do_POST(self):
        size = int(self.headers.get("Content-Length", "0"))
        body = self.rfile.read(size)
        with self.lock:
            self.hits.append((self.path, body))
        self.send_response(200)
        self.end_headers()
        self.wfile.write(b"OK")

    def log_message(self, format, *args):
        return


class GitHubPagesPingTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        _MockEndpointHandler.hits.clear()
        cls.server = ThreadingHTTPServer(("127.0.0.1", 0), _MockEndpointHandler)
        cls.port = cls.server.server_address[1]
        cls.thread = threading.Thread(target=cls.server.serve_forever, daemon=True)
        cls.thread.start()

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.server.server_close()

    def test_subpath_isolation_and_fragment_stripping(self):
        host = "z3r001.github.io"
        prefix = "/Phantom-Flipper-Suite"

        clean = normalize_and_validate_url(
            "https://z3r001.github.io/Phantom-Flipper-Suite/index.html#install",
            host,
            prefix,
            allow_private_for_test=True,
        )
        self.assertEqual(clean, "https://z3r001.github.io/Phantom-Flipper-Suite/index.html")

        # Link spre alt repo pe același host trebuie respins
        with self.assertRaises(ValueError):
            normalize_and_validate_url(
                "https://z3r001.github.io/Alt-Proiect/",
                host,
                prefix,
                allow_private_for_test=True,
            )

    def test_html_link_extraction_filters_binaries(self):
        html = """
        <a href="docs.html#top">Docs</a>
        <a href="releases/le_sniffer.fap">Download FAP</a>
        <a href="https://github.com/z3r001/Phantom-Flipper-Suite">GitHub</a>
        """
        parser = InternalLinkExtractor("https://z3r001.github.io/Phantom-Flipper-Suite/")
        parser.feed(html)
        self.assertIn("https://z3r001.github.io/Phantom-Flipper-Suite/docs.html#top", parser.links)
        self.assertFalse(any(l.endswith(".fap") for l in parser.links))

    def test_dispatch_payloads(self):
        _MockEndpointHandler.hits.clear()
        base = f"http://127.0.0.1:{self.port}"
        key = "0123456789abcdef0123456789abcdef"
        dispatcher = GitHubPagesDispatcher(
            site_name="Phantom Flipper Suite",
            base_url="https://z3r001.github.io/Phantom-Flipper-Suite/",
            indexnow_key=key,
            feed_url=None,
            indexnow_endpoint=f"{base}/indexnow",
            xmlrpc_endpoints=(f"{base}/rpc",),
        )
        res = dispatcher.dispatch(["https://z3r001.github.io/Phantom-Flipper-Suite/"])
        self.assertEqual(len(res), 2)
        self.assertTrue(all(r.ok for r in res))

        in_payload = json.loads([b for p, b in _MockEndpointHandler.hits if p == "/indexnow"][0])
        self.assertEqual(
            in_payload["keyLocation"],
            f"https://z3r001.github.io/Phantom-Flipper-Suite/{key}.txt",
        )


def main() -> int:
    parser = argparse.ArgumentParser(
        description="GitHub Pages Search Engine Pinger (Phantom-Flipper-Suite)."
    )
    parser.add_argument("--self-test", action="store_true", help="Rulează testele unitare.")
    parser.add_argument("--init-repo", type=Path, help="Generează <cheie>.txt și GitHub Action în repo-ul local.")
    parser.add_argument("--site-name", default=DEFAULT_SITE_NAME)
    parser.add_argument("--base-url", default=DEFAULT_BASE_URL)
    parser.add_argument("--indexnow-key", default=os.environ.get("INDEXNOW_KEY"))
    parser.add_argument("--key-dir", type=Path, default=Path("."), help="Folderul unde se caută <cheie>.txt.")
    parser.add_argument("--db", default="gh_ping_state.db", help="Baza SQLite pentru deduplicare.")
    parser.add_argument("--force", action="store_true", help="Ignoră cache-ul SQLite și trimite ping acum.")
    parser.add_argument("--archive", action="store_true", help="Salvează snapshot și pe Archive.org.")

    args = parser.parse_args()

    if args.self_test:
        suite = unittest.defaultTestLoader.loadTestsFromTestCase(GitHubPagesPingTest)
        result = unittest.TextTestRunner(verbosity=2).run(suite)
        return 0 if result.wasSuccessful() else 1

    if args.init_repo:
        key, key_file, wf_file = init_repository_files(
            args.init_repo, Path(__file__), args.indexnow_key
        )
        print(f"[OK] Cheie IndexNow generată: {key}")
        print(f"[OK] Fișier verificare creat: {key_file}")
        print(f"[OK] Workflow GitHub Actions creat: {wf_file}")
        print("\nUrmătorul pas în Termux:")
        print(f"  cd {args.init_repo} && git add . && git commit -m 'Add IndexNow & auto-ping workflow' && git push")
        return 0

    parsed_base = urllib.parse.urlsplit(args.base_url)
    if not parsed_base.hostname:
        print("Eroare: --base-url invalid.", file=sys.stderr)
        return 2

    active_key = args.indexnow_key or detect_key_in_directory(args.key_dir)
    if not active_key:
        print(
            "[AVERTISMENT] Nicio cheie IndexNow detectată. IndexNow va fi sărit.\n"
            "Rulează cu --init-repo /cale/catre/Phantom-Flipper-Suite ca să creezi fișierul .txt.",
            file=sys.stderr,
        )

    print(f"[SCAN] Scanez {args.base_url} ...")
    snapshots, feed_url = discover_github_pages_site(
        args.base_url, parsed_base.hostname, parsed_base.path
    )
    if not snapshots:
        print("Eroare: Nu am putut descărca pagina principală.", file=sys.stderr)
        return 1

    print(f"[INFO] Pagini HTML detectate: {len(snapshots)} | Feed RSS/Atom: {feed_url or 'absent'}")

    db = StateDB(args.db)
    try:
        targets = snapshots if args.force else db.filter_changed(snapshots)
        if not targets:
            print("[OK] Nicio modificare de conținut față de ultimul ping.")
            return 0

        urls = [s.url for s in targets]
        dispatcher = GitHubPagesDispatcher(
            site_name=args.site_name,
            base_url=args.base_url,
            indexnow_key=active_key,
            feed_url=feed_url,
            include_archive=args.archive,
        )

        results = dispatcher.dispatch(urls)
        for r in results:
            tag = "OK" if r.ok else "FAIL"
            print(f"[{tag}] {r.service} -> HTTP {r.status} ({r.detail})")

        if any(r.ok for r in results):
            db.mark_sent(targets)

        # IndexNow e notificarea principală; XML-RPC/Archive sunt best-effort.
        # Un timeout la un serviciu vechi de ping nu trebuie să marcheze
        # rularea GitHub Actions ca eșuată dacă IndexNow a reușit.
        indexnow = [r for r in results if r.service.startswith("IndexNow")]
        if indexnow:
            return 0 if indexnow[0].ok else 1
        return 0 if any(r.ok for r in results) else 1
    finally:
        db.close()


if __name__ == "__main__":
    raise SystemExit(main())
