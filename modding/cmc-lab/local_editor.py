"""Optional loopback authoring UI. Never binds a public network interface."""

import argparse
import base64
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import secrets
import tempfile
import threading
import webbrowser

from engine import artwork
from engine.catalog import N
from engine.compiler import generate, validate
from engine.contracts import handler, structure
from engine.model import dump, new_project, save, templates
from engine.service import build, doctor, export_source, inspect, pin, sha

ROOT = Path(__file__).resolve().parent
TOKEN = secrets.token_urlsafe(32)
WORK = Path.home() / ".cmclab" / "builds"
RECEIPTS = {}
LOCK = threading.Lock()


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass

    def send(self, content, status=200, typ="application/json"):
        if not isinstance(content, bytes):
            content = content.encode("utf8")
        self.send_response(status)
        self.send_header("Content-Type", typ)
        self.send_header("Content-Length", str(len(content)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Referrer-Policy", "no-referrer")
        self.send_header(
            "Content-Security-Policy",
            "default-src 'self'; style-src 'self' 'unsafe-inline'; script-src 'self'; img-src 'self' data:; "
            "connect-src 'self'; frame-ancestors 'none'",
        )
        self.end_headers()
        self.wfile.write(content)

    def authorized_host(self):
        return self.headers.get("Host") == "127.0.0.1:" + str(self.server.server_port)

    def do_GET(self):
        if not self.authorized_host():
            return self.send("Forbidden", 403, "text/plain")
        paths = {
            "/": ("index.html", "text/html; charset=utf-8"),
            "/app.js": ("app.js", "text/javascript; charset=utf-8"),
            "/style.css": ("style.css", "text/css; charset=utf-8"),
        }
        for name, mime in [
            ("jump.ttf", "font/ttf"),
            ("race.ttf", "font/ttf"),
            ("sky.png", "image/png"),
            ("logo.png", "image/png"),
        ]:
            if self.path == "/theme/" + name:
                return self.send((ROOT / "fallback/theme" / name).read_bytes(), typ=mime)
        if self.path == "/viewer":
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header(
                "Content-Security-Policy",
                "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src data:; "
                "frame-ancestors 'none'",
            )
            self.end_headers()
            self.wfile.write((artwork.PREVIEW / "Billboard-Viewer.html").read_bytes())
            return
        paths["/studio.js"] = ("studio.js", "text/javascript; charset=utf-8")
        paths["/studio.css"] = ("studio.css", "text/css; charset=utf-8")
        if self.path not in paths:
            return self.send("Not found", 404, "text/plain")
        file, typ = paths[self.path]
        content = (
            (ROOT / "fallback" / file).read_text("utf8").replace("__CMC_TOKEN__", TOKEN)
            if file == "index.html"
            else (ROOT / "fallback" / file).read_text("utf8")
        )
        self.send(content, typ=typ)

    def do_POST(self):
        expected = "http://127.0.0.1:" + str(self.server.server_port)
        if (
            not self.authorized_host()
            or self.headers.get("Origin") not in (expected, None)
            or self.headers.get("X-CMC-Token") != TOKEN
        ):
            return self.send(dump({"error": "Unauthorized local request"}), 403)
        try:
            size = int(self.headers.get("Content-Length", "0"))
            if not 0 < size <= (180 if self.path == "/api/art" else 8) * 1024 * 1024:
                raise ValueError("Invalid request size")
            v = json.loads(self.rfile.read(size))
            cmd = self.path.removeprefix("/api/")
            if cmd == "catalog":
                r = {
                    "nodes": list(N.values()),
                    "templates": templates(),
                    "assets": artwork.catalogue(),
                    "layout": json.loads((ROOT / "registry/starting-layout.json").read_bytes()),
                }
            elif cmd == "art":
                with LOCK:
                    r, pack = artwork.compose(v, browser=True)
                if v.get("export") is True:
                    r.update(name=r["id"] + ".dkrassets", data=base64.b64encode(pack).decode())
            elif cmd == "new":
                r = new_project(v["template"], v.get("name"))
            elif cmd in ("open", "handler"):
                project = v["project"]
                structure(project)
                r = {"project": project}
                if cmd == "handler":
                    destination = handler(project, v["action"], v.get("create") is True)
                    if destination:
                        r.update(destination)
            elif cmd == "doctor":
                r = doctor()
            elif cmd == "pin":
                if v.get("confirmed") is not True:
                    raise ValueError("Explicit trusted-tool confirmation required")
                r = pin(v["clang"], v["lld"], v["modtool"])
            elif cmd == "validate":
                r = {"issues": validate(v["project"])}
            elif cmd == "preview":
                r = {"files": generate(v["project"])}
            elif cmd in ("export-source", "build"):
                with tempfile.TemporaryDirectory() as temp:
                    p = Path(temp) / "project.cmclab"
                    save(p, v["project"])
                    if cmd == "build":
                        if v.get("confirmed") is not True:
                            raise ValueError("Explicit compilation confirmation required")
                        with LOCK:
                            r = build(v["project"], p, WORK, bool(v.get("sourceMap")))
                            RECEIPTS[r["id"]] = r
                    else:
                        dest = Path(temp) / "source.zip"
                        export_source(v["project"], p, dest)
                        r = {
                            "data": base64.b64encode(dest.read_bytes()).decode(),
                            "name": v["project"]["metadata"]["id"] + "-source.zip",
                        }
            elif cmd == "export-nrm":
                r = RECEIPTS.get(v["id"])
                if not r or r["status"] != "inspected":
                    raise ValueError("No inspected build selected")
                f = Path(r["package"]["path"])
                if sha(f) != r["package"]["sha256"]:
                    raise ValueError("Package has changed")
                inspect(f)
                r = {"data": base64.b64encode(f.read_bytes()).decode(), "name": f.name}
            else:
                raise ValueError("Unknown request")
            self.send(dump(r))
        except Exception as e:
            self.send(dump({"error": str(e)}), 400)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--no-browser", action="store_true")
    p.add_argument("--port", type=int, default=59321)
    a = p.parse_args()
    server = ThreadingHTTPServer(("127.0.0.1", a.port), Handler)
    url = "http://127.0.0.1:" + str(server.server_port)
    print("CMC Lab local editor: " + url + " (Ctrl+C to stop)", flush=True)
    if not a.no_browser:
        webbrowser.open(url)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
