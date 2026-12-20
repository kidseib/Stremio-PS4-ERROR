#!/usr/bin/env python3
"""Small Plex Media Server fixture for the live adapter test.

    python3 tools/mock_plex.py 32401
    build/plex_live http://127.0.0.1:32401

It serves JSON (the adapter sends Accept: application/json), one movie with
IMDb/TMDB/TVDB GUIDs and a direct MP4 part, one show with two episodes, a
search reply, a transcode playlist and the progress endpoints.
"""
import json
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

MOVIE = {
    "ratingKey": "10", "type": "movie", "title": "Dune", "year": 2021,
    "librarySectionID": "1",
    "summary": "A desert planet and a family at war.", "contentRating": "PG-13",
    "duration": 9360000, "addedAt": 1700000000, "viewOffset": 600000,
    "thumb": "/library/metadata/10/thumb/1", "art": "/library/metadata/10/art/2",
    "Guid": [{"id": "imdb://tt1160419"}, {"id": "tmdb://438631"}, {"id": "tvdb://12345"}],
    "Media": [{
        "id": "100", "title": "1080p", "videoCodec": "h264", "audioCodec": "aac",
        "height": 1080, "bitrate": 8000, "duration": 9360000,
        "Part": [{"id": "5", "key": "/library/parts/5/file.mp4", "container": "mp4"}],
    }],
}

SHOW = {
    "ratingKey": "20", "type": "show", "title": "The Expanse", "year": 2015,
    "librarySectionID": "2",
    "summary": "A missing woman and a solar system on edge.", "contentRating": "TV-14",
    "addedAt": 1700000100, "thumb": "/library/metadata/20/thumb/1",
    "art": "/library/metadata/20/art/2",
    "Guid": [{"id": "imdb://tt3230854"}, {"id": "tmdb://63639"}, {"id": "tvdb://280619"}],
}

EPISODES = [
    {"ratingKey": "21", "type": "episode", "title": "Dulcinea", "librarySectionID": "2", "grandparentTitle": "The Expanse",
     "grandparentRatingKey": "20", "parentIndex": 1, "index": 1, "duration": 2700000,
     "summary": "A rescue turns into a mystery.", "contentRating": "TV-14",
     "grandparentGuid": "imdb://tt3230854", "addedAt": 1700000200,
     "Media": [{"id": "210", "videoCodec": "h264", "audioCodec": "aac", "height": 1080,
                "Part": [{"id": "6", "key": "/library/parts/6/episode.mp4", "container": "mp4"}]}]},
    {"ratingKey": "22", "type": "episode", "title": "The Big Empty", "librarySectionID": "2", "grandparentTitle": "The Expanse",
     "grandparentRatingKey": "20", "parentIndex": 1, "index": 2, "duration": 2700000,
     "summary": "The crew follows a signal.", "contentRating": "TV-14",
     "grandparentGuid": "imdb://tt3230854", "addedAt": 1700000300,
     "Media": [{"id": "220", "videoCodec": "h264", "audioCodec": "aac", "height": 1080,
                "Part": [{"id": "7", "key": "/library/parts/7/episode2.mp4", "container": "mp4"}]}]},
]


def container(*items, size=None):
    return {"MediaContainer": {"size": size if size is not None else len(items),
                               "Metadata": list(items)}}


class Handler(BaseHTTPRequestHandler):
    server_version = "MockPlex/1.0"

    def log_message(self, *_):
        pass

    def send_json(self, value, status=200):
        body = json.dumps(value).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        parsed = urlparse(self.path)
        path, query = parsed.path, parse_qs(parsed.query)
        if path == "/identity":
            if self.headers.get("X-Plex-Token") != "secret-token":
                self.send_json({"error": "unauthorized"}, 401)
                return
            self.send_json({"MediaContainer": {"friendlyName": "Mock Plex", "version": "1.40.0"}})
            return
        if path == "/library/sections":
            self.send_json({"MediaContainer": {"size": 2, "Directory": [
                {"key": "1", "title": "Movies", "type": "movie"},
                {"key": "2", "title": "TV Shows", "type": "show"},
            ]}})
            return
        if path == "/library/sections/1/all":
            start = int(self.headers.get("X-Plex-Container-Start", "0"))
            size = int(self.headers.get("X-Plex-Container-Size", "60"))
            items = [MOVIE] if start == 0 and size > 0 else []
            self.send_json(container(*items, size=1))
            return
        if path == "/library/sections/2/all":
            self.send_json(container(SHOW, size=1))
            return
        if path == "/library/recentlyAdded":
            self.send_json(container(MOVIE, SHOW, size=2))
            return
        if path == "/library/onDeck":
            item = dict(MOVIE, viewOffset=900000)
            self.send_json(container(item, size=1))
            return
        if path == "/search":
            term = (query.get("query") or [""])[0].lower()
            hits = [x for x in (MOVIE, SHOW) if term in x["title"].lower() or term in "tt1160419"]
            self.send_json(container(*hits, size=len(hits)))
            return
        if path == "/library/metadata/10":
            self.send_json(container(MOVIE, size=1))
            return
        if path == "/library/metadata/20":
            self.send_json(container(SHOW, size=1))
            return
        if path in ("/library/metadata/20/children", "/library/metadata/20/allLeaves"):
            self.send_json(container(*EPISODES, size=2))
            return
        if path.startswith("/library/metadata/21") or path.startswith("/library/metadata/22"):
            item = EPISODES[0] if "/21" in path else EPISODES[1]
            self.send_json(container(item, size=1))
            return
        if path == "/video/:/transcode/universal/start.m3u8":
            body = b"#EXTM3U\n#EXT-X-VERSION:3\n#EXT-X-TARGETDURATION:2\n#EXTINF:2,\nseg.ts\n#EXT-X-ENDLIST\n"
            self.send_response(200)
            self.send_header("Content-Type", "application/vnd.apple.mpegurl")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        if path.startswith("/library/parts/"):
            if self.headers.get("X-Plex-Token") != "secret-token":
                self.send_json({"error": "unauthorized"}, 401)
                return
            body = b"\x00\x00\x00\x18ftypmp42" + b"\x00" * 256
            self.send_response(200)
            self.send_header("Content-Type", "video/mp4")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        if path.startswith("/:/"):
            self.send_response(200)
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        self.send_json({"error": "not found", "path": path}, 404)

    def do_POST(self):
        self.send_response(200)
        self.send_header("Content-Length", "0")
        self.end_headers()

    def do_PUT(self):
        self.do_POST()


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 32401
    ThreadingHTTPServer(("127.0.0.1", port), Handler).serve_forever()
