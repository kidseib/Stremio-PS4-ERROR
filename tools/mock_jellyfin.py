#!/usr/bin/env python3
"""A small mock Jellyfin server for tests, CI and screenshots.

Implements just enough of the real API for Prism's native client:
  POST /Users/AuthenticateByName
  GET  /Users/<id>/Views
  GET  /Users/<id>/Items
  GET  /Users/<id>/Items/<item>
  GET  /Shows/<id>/Episodes
  POST /Items/<id>/PlaybackInfo
  POST /Sessions/Playing[/Progress|/Stopped]
  GET  /Items/<id>/Images/<kind>   (a generated PNG)

It is deliberately strict about authentication: every request except the
sign-in must carry X-Emby-Token, so a client that puts the token in a URL
fails the test instead of quietly working.

    python3 tools/mock_jellyfin.py 8096 [--user owner] [--password prism]
                                       [--token TOKEN] [--name "Server name"]
"""
import argparse
import hashlib
import json
import struct
import sys
import zlib
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import urlparse, parse_qs

DEFAULT_TOKEN = "mock-jellyfin-token"

MOVIES = [
    {"Id": "m1", "Name": "Dune: Part Two", "Type": "Movie", "ProductionYear": 2024,
     "RunTimeTicks": 99600000000, "ImageTags": {"Primary": "t-m1"},
     "UserData": {"PlaybackPositionTicks": 45600000000}},
    {"Id": "m2", "Name": "The Bear", "Type": "Series", "ProductionYear": 2022,
     "ImageTags": {"Primary": "t-m2"}, "UserData": {}},
    {"Id": "m3", "Name": "Blade Runner 2049", "Type": "Movie", "ProductionYear": 2017,
     "RunTimeTicks": 98400000000, "ImageTags": {"Primary": "t-m3"}, "UserData": {}},
]

EPISODES = [
    {"Id": "e1", "Name": "System", "Type": "Episode", "SeriesId": "m2", "SeriesName": "The Bear",
     "ParentIndexNumber": 1, "IndexNumber": 1, "RunTimeTicks": 16200000000,
     "ImageTags": {"Primary": "t-e1"}, "UserData": {"Played": True}},
    {"Id": "e2", "Name": "Hands", "Type": "Episode", "SeriesId": "m2", "SeriesName": "The Bear",
     "ParentIndexNumber": 1, "IndexNumber": 2, "RunTimeTicks": 18000000000,
     "ImageTags": {"Primary": "t-e2"}, "UserData": {"PlaybackPositionTicks": 6000000000}},
]


def png(width, height, rgb):
    """A single-colour PNG, so artwork loads without shipping image files."""
    raw = b"".join(b"\x00" + bytes(rgb) * width for _ in range(height))

    def chunk(kind, data):
        return (struct.pack(">I", len(data)) + kind + data +
                struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF))

    return (b"\x89PNG\r\n\x1a\n" +
            chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


COLOURS = {
    "m1": (196, 112, 48), "m2": (40, 80, 120), "m3": (90, 60, 130),
    "e1": (70, 100, 80), "e2": (120, 80, 70),
}


class Handler(BaseHTTPRequestHandler):
    user = "owner"
    password = "prism"
    token = DEFAULT_TOKEN
    server_name = "Mock Jellyfin"
    seen = []

    def log_message(self, fmt, *args):
        pass  # quiet: the test asserts on responses, not on a log

    def send_json(self, payload, status=200):
        body = json.dumps(payload).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def authorised(self):
        return self.headers.get("X-Emby-Token") == self.token

    def do_GET(self):
        url = urlparse(self.path)
        path, query = url.path, parse_qs(url.query)
        if not self.authorised():
            self.send_json({"error": "missing token"}, 401)
            return
        Handler.seen.append(path)
        if path.endswith("/Views"):
            self.send_json({"Items": [
                {"Id": "lib-movies", "Name": "Movies", "CollectionType": "movies"},
                {"Id": "lib-shows", "Name": "TV Shows", "CollectionType": "tvshows"},
            ]})
            return
        if "/Items/" in path and "/Images/" not in path:
            item_id = path.rsplit("/", 1)[-1]
            for item in MOVIES + EPISODES:
                if item["Id"] == item_id:
                    self.send_json(item)
                    return
            self.send_json({"error": "not found"}, 404)
            return
        if path.endswith("/Items"):
            parent = (query.get("ParentId") or [""])[0]
            items = MOVIES if parent != "lib-shows" else [m for m in MOVIES if m["Type"] == "Series"]
            self.send_json({"Items": items})
            return
        if path.endswith("/Episodes"):
            self.send_json({"Items": EPISODES})
            return
        if "/Images/" in path:
            item_id = path.split("/Items/")[1].split("/")[0]
            kind = path.rsplit("/", 2)[-2]
            size = (480, 720) if kind == "Primary" else (1280, 720)
            data = png(size[0], size[1], COLOURS.get(item_id, (60, 60, 60)))
            self.send_response(200)
            self.send_header("Content-Type", "image/png")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return
        self.send_json({"error": "unknown path"}, 404)

    def do_POST(self):
        url = urlparse(self.path)
        path = url.path
        length = int(self.headers.get("Content-Length") or 0)
        body = json.loads(self.rfile.read(length) or b"{}")
        if path.endswith("/Users/AuthenticateByName"):
            auth = self.headers.get("Authorization", "")
            if "MediaBrowser" not in auth or "DeviceId=" not in auth:
                self.send_json({"error": "missing client identity"}, 400)
                return
            if body.get("Username") != self.user or body.get("Pw") != self.password:
                self.send_json({"error": "invalid credentials"}, 401)
                return
            self.send_json({"User": {"Id": "user-1", "Name": self.user},
                            "AccessToken": self.token, "ServerName": self.server_name,
                            "ServerVersion": "10.9.6"})
            return
        if not self.authorised():
            self.send_json({"error": "missing token"}, 401)
            return
        Handler.seen.append(path)
        if path.endswith("/PlaybackInfo"):
            item_id = path.split("/Items/")[1].split("/")[0]
            self.send_json({"MediaSources": [{
                "Id": "src-" + item_id, "Name": "1080p", "Container": "mkv",
                "SupportsDirectPlay": True,
                "DirectStreamUrl": "/Videos/%s/stream?static=true&mediaSourceId=src-%s" % (item_id, item_id),
            }]})
            return
        if path.startswith("/Sessions/Playing"):
            self.send_json({})
            return
        self.send_json({"error": "unknown path"}, 404)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("port", type=int)
    parser.add_argument("--user", default="owner")
    parser.add_argument("--password", default="prism")
    parser.add_argument("--token", default=DEFAULT_TOKEN)
    parser.add_argument("--name", default="Mock Jellyfin")
    args = parser.parse_args()
    Handler.user, Handler.password = args.user, args.password
    Handler.token, Handler.server_name = args.token, args.name
    server = HTTPServer(("127.0.0.1", args.port), Handler)
    print("mock jellyfin on http://127.0.0.1:%d (%s, user %s)" % (args.port, args.name, args.user), flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    sys.exit(main())
