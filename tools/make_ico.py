#!/usr/bin/env python3
"""Write assets/prism.ico from the same geometry as the PS4 icon.

Windows asks for several sizes: 16 px in the taskbar and the file list, 32 px
in Alt-Tab and the small details pane, 48 px on the desktop and 256 px in the
large icon views and in the program's own Properties page. Each size is drawn
by tools/make_icon.py at that size, then wrapped in one .ico container. The
entries are PNG, which Windows has read since Vista.

    python3 tools/make_ico.py [output]

No image library is needed: make_icon.py draws the mark with plain Python.
"""

import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_icon  # noqa: E402

SIZES = (16, 32, 48, 256)


def png_bytes(size):
    rows = make_icon.render(size)
    height = len(rows)
    width = len(rows[0]) // 3
    raw = b"".join(b"\x00" + r for r in rows)
    import zlib

    def chunk(kind, data):
        return (
            struct.pack(">I", len(data))
            + kind
            + data
            + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
        )

    out = b"\x89PNG\r\n\x1a\n"
    out += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    out += chunk(b"IDAT", zlib.compress(raw, 9))
    out += chunk(b"IEND", b"")
    return out


def write_ico(path):
    images = [png_bytes(size) for size in SIZES]
    header = struct.pack("<HHH", 0, 1, len(images))
    offset = 6 + 16 * len(images)
    entries = b""
    for size, data in zip(SIZES, images):
        # 256 is stored as 0 in the one-byte width/height fields.
        wide = 0 if size >= 256 else size
        entries += struct.pack("<BBBBHHII", wide, wide, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    with open(path, "wb") as f:
        f.write(header + entries + b"".join(images))
    print(f"wrote {path} ({len(SIZES)} sizes: {', '.join(str(s) for s in SIZES)})")


if __name__ == "__main__":
    write_ico(sys.argv[1] if len(sys.argv) > 1 else "assets/prism.ico")
