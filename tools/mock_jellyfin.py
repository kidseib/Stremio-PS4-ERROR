#!/usr/bin/env python3
"""A small mock Jellyfin server for tests, CI and screenshots.

Implements just enough of the real API for Prism's native client:
  POST /Users/AuthenticateByName
  GET  /Users/Me              (Test connection)
  GET  /Users/<id>/Views
  GET  /Users/<id>/Items
  GET  /Users/<id>/Items/<item>
  GET  /Shows/<id>/Episodes
  POST /Items/<id>/PlaybackInfo
  POST /Sessions/Playing[/Progress|/Stopped]
  GET  /Items/<id>/Images/<kind>   (a generated PNG)

It is deliberately strict about authentication: every request except the
sign-in must carry the current Jellyfin scheme,
`Authorization: MediaBrowser ... Token="..."`. The legacy X-Emby-Token header
is refused, matching Jellyfin 12.x where it is disabled by default, so a client
that keeps using it fails the test instead of quietly working.

    python3 tools/mock_jellyfin.py 8096 [--user owner] [--password prism]
                                       [--token TOKEN] [--name "Server name"]
"""
import argparse
import hashlib
import json
import os
import struct
import sys
import time
import zlib
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import urlparse, parse_qs

# A real, tiny H.264/AAC clip so the client can open, seek and report on an
# actual media stream through the same headers it uses against a server.
DEFAULT_VIDEO = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fixtures", "jellyfin-test.mp4")
VIDEO = os.environ.get("MOCK_JELLYFIN_VIDEO") or DEFAULT_VIDEO
RUNTIME_TICKS = int(os.environ.get("MOCK_JELLYFIN_RUNTIME_TICKS", "30000000"))
CHUNK_DELAY = float(os.environ.get("MOCK_JELLYFIN_CHUNK_DELAY", "0"))
HLS = os.environ.get("MOCK_JELLYFIN_HLS") == "1"
HLS_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fixtures", "hls")

DEFAULT_TOKEN = "mock-jellyfin-token"

MOVIES = [
    {"Id": "m1", "Name": "Dune: Part Two", "Type": "Movie", "ProductionYear": 2024, "OfficialRating": "PG-13",
     "DateCreated": "2024-01-05T12:00:00.0000000Z",
     "RunTimeTicks": 99600000000, "ImageTags": {"Primary": "t-m1"},
     "ProviderIds": {"Imdb": "tt15239678", "Tmdb": "693134"},
     "BackdropImageTags": ["b-m1"],
     "Overview": "Paul Atreides unites with the Fremen to wage war against the House Harkonnen.",
     "UserData": {"PlaybackPositionTicks": 45600000000}},
    {"Id": "m2", "Name": "The Bear", "Type": "Series", "ProductionYear": 2022,
     "DateCreated": "2024-02-10T12:00:00.0000000Z",
     "ImageTags": {"Primary": "t-m2"}, "BackdropImageTags": ["b-m2"],
     "ProviderIds": {"Imdb": "tt14452776", "Tmdb": "136315"},
     "Overview": "A young chef joins her brother's sandwich shop and fights to make it her own.",
     "UserData": {}},
    {"Id": "m3", "Name": "Blade Runner 2049", "Type": "Movie", "ProductionYear": 2017,
     "DateCreated": "2024-03-20T12:00:00.0000000Z",
     "RunTimeTicks": 98400000000, "ImageTags": {"Primary": "t-m3"},
     "ProviderIds": {"Imdb": "tt1856101", "Tmdb": "335984"}, "UserData": {}},
]

# Forty extra films, so a category cannot be exhausted by one page. They reuse
# the fixture artwork; the owner's real server has its own.
for _i in range(1, 61):
    MOVIES.append({"Id": f"mx{_i}", "Name": f"Catalog Test {_i:02d}", "Type": "Movie" if _i % 3 else "Series",
                   "DateCreated": f"2023-01-01T12:00:00.{(62 - _i):07d}Z",
                   "ProductionYear": 1990 + (_i % 30), "OfficialRating": "R" if _i % 5 == 0 else "PG",
                   "RunTimeTicks": 54000000000, "ImageTags": {"Primary": "t-m1"},
                   "ProviderIds": {"Imdb": f"tt99{_i:06d}"},
                   "Overview": "A synthetic catalogue entry used to prove paging."})

# A server-only title with no ids and no year: Prism must still open it from the
# card's own item id instead of falling back to title/year matching.
MOVIES.append({"Id": "m-local", "Name": "Local Home Video", "Type": "Movie",
               "OfficialRating": "PG", "RunTimeTicks": 54000000000,
               "ImageTags": {"Primary": "t-m-local"},
               "Overview": "A home recording with no provider metadata at all.",
               "UserData": {}})

EPISODES = [
    {"Id": "e1", "Name": "System", "Type": "Episode", "SeriesId": "m2", "SeriesName": "The Bear",
     "ParentIndexNumber": 1, "IndexNumber": 1, "RunTimeTicks": 16200000000,
     "SeriesProviderIds": {"Imdb": "tt14452776"},
     "ImageTags": {"Primary": "t-e1"}, "UserData": {"Played": True}},
    {"Id": "e2", "Name": "Hands", "Type": "Episode", "SeriesId": "m2", "SeriesName": "The Bear",
     "ParentIndexNumber": 1, "IndexNumber": 2, "RunTimeTicks": 18000000000,
     "SeriesProviderIds": {"Imdb": "tt14452776"},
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
        """Only the MediaBrowser Authorization scheme, like current Jellyfin."""
        auth = self.headers.get("Authorization", "")
        if "MediaBrowser" not in auth:
            return False
        for part in auth.split("MediaBrowser", 1)[1].split(","):
            key, _, value = part.strip().partition("=")
            if key.strip().lower() == "token" and value.strip().strip('"') == self.token:
                return True
        return False

    def do_GET(self):
        url = urlparse(self.path)
        path, query = url.path, parse_qs(url.query)
        if path.endswith("/echo"):
            # Test-only: what actually arrived after a redirect (no auth, so a
            # stripped token is observable rather than a 401).
            self.send_json({"authorization": self.headers.get("Authorization", ""),
                            "test": self.headers.get("X-Prism-Test", "")})
            return
        if not self.authorised():
            self.send_json({"error": "missing token"}, 401)
            return
        Handler.seen.append(path)
        if path.endswith("/Users/Me"):
            self.send_json({"Id": "user-1", "Name": self.user})
            return
        if path.endswith("/redirect"):
            target = (query.get("to") or [""])[0]
            if not target.startswith("http://127.0.0.1:"):
                self.send_json({"error": "target not allowed"}, 400)
                return
            self.send_response(302)
            self.send_header("Location", target)
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        if path.endswith("/Views"):
            # A household's usual setup: a movies library, a shows library and a
            # mixed one. The mixed library has no CollectionType at all, exactly
            # like Jellyfin's "Mixed Movies and Shows", which 1.6.3 dropped.
            # More than four libraries and more than 30 titles, so demand-driven
            # paging can be proven rather than assumed.
            self.send_json({"Items": [
                {"Id": "lib-movies", "Name": "Movies", "CollectionType": "movies"},
                {"Id": "lib-shows", "Name": "TV Shows", "CollectionType": "tvshows"},
                {"Id": "lib-mixed", "Name": "Movies & Shows"},
                {"Id": "lib-kids", "Name": "Kids Movies", "CollectionType": "movies"},
                {"Id": "lib-docs", "Name": "Documentaries", "CollectionType": "movies"},
            ]})
            return
        if path.endswith("/Items/Resume"):
            limit = int((query.get("Limit") or ["12"])[0])
            self.send_json({"Items": [MOVIES[0], EPISODES[1]][:limit]})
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
            # Server-side search, as Jellyfin does it: the client sends a term
            # (or a provider id) and the server decides what matches. The mock
            # matches names and series names case-insensitively.
            term = (query.get("SearchTerm") or [""])[0].strip().lower()
            provider_id = (query.get("AnyProviderIdEquals") or [""])[0]
            if provider_id:
                key, _, value = provider_id.partition(".")
                items = [m for m in MOVIES + EPISODES
                         if (m.get("ProviderIds", {}) | m.get("SeriesProviderIds", {})).get(key) == value]
            elif term:
                items = [m for m in MOVIES if term in m["Name"].lower()]
                items += [e for e in EPISODES if term in e["Name"].lower() or term in e["SeriesName"].lower()]
            else:
                items = list(MOVIES)
                if parent == "lib-kids":
                    items = [m for m in MOVIES if m.get("OfficialRating") in ("G", "PG")]
                elif parent == "lib-docs":
                    items = [m for m in MOVIES if m.get("OfficialRating") in ("PG", "PG-13")]
            enabled = query.get("EnableImageTypes", ["Primary,Backdrop"])[0].split(",")
            if "Backdrop" not in enabled:
                items = [{k: v for k, v in item.items() if k != "BackdropImageTags"} for item in items]
            if provider_id or term:
                limit = int((query.get("Limit") or ["0"])[0] or 0)
                self.send_json({"Items": items[:limit] if limit else items})
                return
            latest = (query.get("SortBy") or [""])[0] == "DateCreated"
            if latest:
                # Newest first by the same DateCreated field the client requests.
                items = sorted(MOVIES, key=lambda m: m.get("DateCreated", ""), reverse=True)
                if parent == "lib-shows":
                    items = [m for m in items if m["Type"] == "Series"]
                if parent == "lib-movies":
                    items = [m for m in items if m["Type"] == "Movie"]
            else:
                # Each library answers with its own item types; the mixed
                # library keeps everything. A grid request without a ParentId
                # is the whole server, as Jellyfin answers it.
                if parent == "lib-movies":
                    items = [m for m in MOVIES if m["Type"] == "Movie"]
                elif parent == "lib-shows":
                    items = [m for m in MOVIES if m["Type"] == "Series"]
                elif parent == "lib-mixed":
                    items = list(MOVIES)
                else:
                    items = list(MOVIES)
            limit = int((query.get("Limit") or ["0"])[0] or 0)
            start = int((query.get("StartIndex") or ["0"])[0] or 0)
            page = items[start:]
            self.send_json({"Items": page[:limit] if limit else page})
            return
        if path.endswith("/Episodes"):
            self.send_json({"Items": EPISODES})
            return
        if path.startswith("/Videos/") and path.endswith("/stream"):
            self.send_video()
            return
        if path.startswith("/Videos/") and path.endswith("/master.m3u8"):
            with open(os.path.join(HLS_DIR, "index.m3u8"), "rb") as fh:
                body = fh.read()
            self.send_response(200)
            self.send_header("Content-Type", "application/vnd.apple.mpegurl")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        if path.startswith("/Videos/") and path.endswith(".ts"):
            name = os.path.basename(path)
            if not name.startswith("seg") or not name.endswith(".ts"):
                self.send_json({"error": "not found"}, 404)
                return
            try:
                with open(os.path.join(HLS_DIR, name), "rb") as fh:
                    body = fh.read()
            except OSError:
                self.send_json({"error": "not found"}, 404)
                return
            self.send_response(200)
            self.send_header("Content-Type", "video/mp2t")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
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

    def send_video(self):
        with open(VIDEO, "rb") as fh:
            data = fh.read()
        start, end = 0, len(data) - 1
        status = 200
        rng = self.headers.get("Range")
        if rng and rng.startswith("bytes="):
            first, _, last = rng[6:].partition("-")
            try:
                if first:
                    start = int(first)
                    if last:
                        end = min(int(last), len(data) - 1)
                elif last:  # suffix range
                    start = max(0, len(data) - int(last))
            except ValueError:
                start, end = 0, len(data) - 1
            if start > end or start >= len(data):
                self.send_response(416)
                self.send_header("Content-Range", "bytes */%d" % len(data))
                self.end_headers()
                return
            status = 206
        body = data[start:end + 1]
        self.send_response(status)
        self.send_header("Content-Type", "video/mp4")
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Content-Length", str(len(body)))
        if status == 206:
            self.send_header("Content-Range", "bytes %d-%d/%d" % (start, end, len(data)))
        self.end_headers()
        try:
            for i in range(0, len(body), 65536):
                self.wfile.write(body[i:i + 65536])
                self.wfile.flush()
                if CHUNK_DELAY > 0:
                    time.sleep(CHUNK_DELAY)
        except (BrokenPipeError, ConnectionResetError):
            pass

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
            if HLS:
                self.send_json({"MediaSources": [{
                    "Id": "hls-" + item_id, "Name": "1080p HLS", "Container": "ts",
                    "SupportsDirectPlay": False, "SupportsDirectStream": False,
                    "TranscodingUrl": "/Videos/%s/master.m3u8?mediaSourceId=hls-%s" % (item_id, item_id),
                    "TranscodingContainer": "ts", "TranscodingSubProtocol": "hls",
                    "RunTimeTicks": RUNTIME_TICKS,
                    "MediaStreams": [
                        {"Type": "Video", "Codec": "h264", "Height": 1080, "Width": 1920},
                        {"Type": "Audio", "Codec": "aac", "Channels": 2},
                    ],
                }]})
            else:
                self.send_json({"MediaSources": [{
                    "Id": "src-" + item_id, "Name": "1080p", "Container": "mkv",
                    "SupportsDirectPlay": True,
                    "DirectStreamUrl": "/Videos/%s/stream?static=true&mediaSourceId=src-%s" % (item_id, item_id),
                    "RunTimeTicks": RUNTIME_TICKS,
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
