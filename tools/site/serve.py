#!/usr/bin/env python3
"""serve.py — GitHub Pages, emulated well enough to catch the bugs that only show up on GitHub Pages.

Two repos share one origin in production:
  https://z3r001.github.io/                      <- repo z3r001.github.io (root)
  https://z3r001.github.io/Phantom-Flipper-Suite/ <- repo Phantom-Flipper-Suite, folder docs/

A plain `python -m http.server` on one folder hides the classic failures: root-absolute links
that point into the wrong repo, a 404.html with relative asset paths (dead on any deep URL),
and "/dir" without the trailing slash. This server reproduces all three the way Pages does:
  * /Phantom-Flipper-Suite/... is served from docs/, everything else from the root repo;
  * "/dir" -> 301 "/dir/";
  * a miss under the project prefix gets the project's 404.html, any other miss gets the
    root 404.html, both with status 404 (Pages falls back to its own page if neither exists).

  python3 serve.py --root REPO_ROOT --project DOCS_DIR [--port 8787]
"""
from __future__ import annotations

import argparse
import http.server
import os
import posixpath
import socketserver
import threading
import urllib.parse

PROJECT_PREFIX = "/Phantom-Flipper-Suite"


class GHPagesHandler(http.server.SimpleHTTPRequestHandler):
    root_dir = ""
    project_dir = ""

    def log_message(self, *args):  # the test output is noisy enough without access logs
        pass

    def _resolve(self, url_path: str) -> tuple[str, str]:
        """Map a URL path to (base_dir, relative fs path). No '..' escapes, ever."""
        path = posixpath.normpath(urllib.parse.unquote(url_path))
        if path == PROJECT_PREFIX or path.startswith(PROJECT_PREFIX + "/"):
            base, rel = self.project_dir, path[len(PROJECT_PREFIX):]
        else:
            base, rel = self.root_dir, path
        rel = rel.lstrip("/")
        full = os.path.realpath(os.path.join(base, rel))
        if not (full == os.path.realpath(base) or full.startswith(os.path.realpath(base) + os.sep)):
            return base, "\x00"  # traversal attempt: make it a guaranteed miss
        return base, rel

    def _send_404(self, url_path: str) -> None:
        in_project = url_path == PROJECT_PREFIX or url_path.startswith(PROJECT_PREFIX + "/")
        page = os.path.join(self.project_dir if in_project else self.root_dir, "404.html")
        body = b"<!doctype html><title>404</title><h1>404 (GitHub Pages default)</h1>"
        if os.path.isfile(page):
            with open(page, "rb") as fh:
                body = fh.read()
        self.send_response(404)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def _route(self) -> str | None:
        parsed = urllib.parse.urlsplit(self.path)
        base, rel = self._resolve(parsed.path)
        if rel == "\x00":
            self._send_404(parsed.path)
            return None
        full = os.path.join(base, rel)
        if os.path.isdir(full):
            if not parsed.path.endswith("/"):
                self.send_response(301)
                self.send_header("Location", parsed.path + "/" + (("?" + parsed.query) if parsed.query else ""))
                self.send_header("Content-Length", "0")
                self.end_headers()
                return None
            full = os.path.join(full, "index.html")
        if not os.path.isfile(full):
            self._send_404(parsed.path)
            return None
        return full

    def send_head(self):  # noqa: D401 — stdlib hook
        full = self._route()
        if full is None:
            return None
        ctype = self.guess_type(full)
        if ctype.startswith("text/") or ctype in ("application/javascript", "application/json", "image/svg+xml", "application/xml"):
            ctype += "; charset=utf-8"
        fh = open(full, "rb")
        size = os.fstat(fh.fileno()).st_size
        self.send_response(200)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(size))
        self.end_headers()
        return fh


class _Server(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True


def start(root_dir: str, project_dir: str, port: int = 0) -> tuple[_Server, int]:
    """Start in a background thread; returns (server, port). port=0 picks a free one."""
    handler = type("H", (GHPagesHandler,), {"root_dir": os.path.abspath(root_dir), "project_dir": os.path.abspath(project_dir)})
    srv = _Server(("127.0.0.1", port), handler)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv, srv.server_address[1]


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    ap.add_argument("--project", required=True)
    ap.add_argument("--port", type=int, default=8787)
    a = ap.parse_args()
    s, p = start(a.root, a.project, a.port)
    print(f"http://127.0.0.1:{p}/  (Ctrl+C stops)")
    try:
        threading.Event().wait()
    except KeyboardInterrupt:
        s.shutdown()
