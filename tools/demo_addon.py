#!/usr/bin/env python3
"""A local Stremio add-on fixture for screenshot runs (never shipped).

It serves a stream resource for any id so the details page can be rendered
with a realistic mix of sources: compatible 1080p, a demanding 4K/HDR release,
a 720p fallback, HLS, AV1, and an unidentified direct link. That is exactly
the mixed-metadata case Smart Stream Selection has to label honestly.

    python3 tools/demo_addon.py [port]
    STREMIO_PS4_DEMO_ADDONS=http://127.0.0.1:8788/manifest.json
"""

import json
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlsplit

MANIFEST = {
    "id": "org.prism.screenshot-fixture",
    "version": "1.0.0",
    "name": "Prism Demo Sources",
    "description": "Local screenshot fixture. Not a real provider.",
    "resources": ["stream"],
    "types": ["movie", "series"],
    "catalogs": [],
    "idPrefixes": ["tt"],
}

# Deliberately mixed: name/description carry the metadata a real add-on would,
# and the URLs are unreachable placeholders (nothing here is ever played).
STREAMS = [
    {
        "name": "Prism Demo Sources\n1080p",
        "description": "WEB-DL 1080p x264 AAC MP4 8 Mbps 24fps\n💾 4.1 GB 👤 42",
        "url": "https://media.invalid/demo/1080p.mp4",
    },
    {
        "name": "Prism Demo Sources\n4K HDR",
        "description": "BluRay 2160p x265 HDR10 10bit MKV 45 Mbps 60fps\n💾 21.6 GB 👤 18",
        "url": "https://media.invalid/demo/2160p.mkv",
    },
    {
        "name": "Prism Demo Sources\n720p",
        "description": "HDTV 720p x264 AAC MP4 3 Mbps\n💾 1.2 GB 👤 7",
        "url": "https://media.invalid/demo/720p.mp4",
    },
    {
        "name": "Prism Demo Sources\nLive",
        "description": "Live channel, HLS playlist\n💾 0 B 👤 3",
        "url": "https://media.invalid/demo/live.m3u8",
    },
    {
        "name": "Prism Demo Sources\nAV1",
        "description": "WEB 2160p AV1 Opus MKV 12 Mbps\n💾 9.8 GB 👤 2",
        "url": "https://media.invalid/demo/av1.mkv",
    },
    {
        "name": "Prism Demo Sources\nDirect",
        "description": "Direct link from a debrid account",
        "url": "https://media.invalid/demo/download?id=42",
    },
]


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):  # noqa: N802 (http.server API)
        path = urlsplit(self.path).path
        if path.endswith("manifest.json"):
            body = MANIFEST
        elif path.startswith("/stream/"):
            body = {"streams": STREAMS}
        else:
            self.send_error(404)
            return
        data = json.dumps(body).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, fmt, *args):
        sys.stderr.write("demo-addon: " + fmt % args + "\n")


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8788
    print(f"demo add-on on http://127.0.0.1:{port}/manifest.json", flush=True)
    ThreadingHTTPServer(("127.0.0.1", port), Handler).serve_forever()
