#!/usr/bin/env python3
"""Write the Prism mouse pointers as C arrays.

The arrow is the user's own mark, tools/prism-mark.png: the picture is cut to
the mark, its dark panel becomes transparent, and the pixels are scaled with
nearest-neighbour so each pixel stays a crisp square. Nothing is added, so the
shape is exactly the picture. The hot spot is the top tip of the triangle, so a
click lands on the point.

The hand and the I-beam are drawn in the mark's own colours, so the three
pointers look like one family.

    python3 tools/make_cursors.py [mark.png] [out.h]
"""

import struct
import sys
import zlib
from pathlib import Path

# The mark's palette, read from tools/prism-mark.png.
CYAN = (0x6C, 0xC8, 0xFF)
PINK = (0xE0, 0x8B, 0xFF)
INK = (0x1B, 0x0E, 0x24)      # the mark's own dark, for outlines on light pages

SIZES = (32, 48)


def read_png(path):
    """RGBA pixels of a PNG, top row first. No image library needed."""
    data = Path(path).read_bytes()
    width, height = struct.unpack(">II", data[16:24])
    depth, colour = data[24], data[25]
    if depth != 8 or colour not in (2, 6):
        raise SystemExit(f"{path}: expected an 8-bit RGB or RGBA PNG")
    ident = b""
    pos = 8
    while pos < len(data):
        length = struct.unpack(">I", data[pos:pos + 4])[0]
        kind = data[pos + 4:pos + 8]
        if kind == b"IDAT":
            ident += data[pos + 8:pos + 8 + length]
        pos += 12 + length
    raw = zlib.decompress(ident)
    bpp = 4 if colour == 6 else 3
    stride = width * bpp
    rows = []
    previous = bytearray(stride)
    i = 0
    for _ in range(height):
        filt = raw[i]
        i += 1
        line = bytearray(raw[i:i + stride])
        i += stride
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            b = previous[x]
            c = previous[x - bpp] if x >= bpp else 0
            if filt == 1:
                line[x] = (line[x] + a) & 255
            elif filt == 2:
                line[x] = (line[x] + b) & 255
            elif filt == 3:
                line[x] = (line[x] + (a + b) // 2) & 255
            elif filt == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pred = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[x] = (line[x] + pred) & 255
        pixels = []
        for x in range(width):
            r, g, b = line[x * bpp], line[x * bpp + 1], line[x * bpp + 2]
            a = line[x * bpp + 3] if bpp == 4 else 255
            pixels.append((r, g, b, a))
        rows.append(pixels)
        previous = line
    return rows


def mark_pixels(path):
    """The mark alone: the dark panel becomes transparent, then it is cropped."""
    rows = read_png(path)
    background = rows[0][0]

    def far(pixel):
        return (abs(pixel[0] - background[0]) + abs(pixel[1] - background[1])
                + abs(pixel[2] - background[2])) > 30

    kept = []
    for row in rows:
        kept.append([(r, g, b, 255) if far((r, g, b, a)) else (0, 0, 0, 0)
                     for r, g, b, a in row])
    xs = [x for row in kept for x, p in enumerate(row) if p[3]]
    ys = [y for y, row in enumerate(kept) for p in row if p[3]]
    if not xs:
        raise SystemExit(f"{path}: the whole picture is one colour")
    left, right, top, bottom = min(xs), max(xs), min(ys), max(ys)
    return [row[left:right + 1] for row in kept[top:bottom + 1]]


def scale_nearest(pixels, width, height):
    """Nearest-neighbour: every output pixel copies one input pixel."""
    src_h = len(pixels)
    src_w = len(pixels[0])
    out = []
    for y in range(height):
        sy = min(src_h - 1, y * src_h // height)
        row = []
        for x in range(width):
            sx = min(src_w - 1, x * src_w // width)
            row.append(pixels[sy][sx])
        out.append(row)
    return out


def arrow_at(mark, size):
    """The mark at `size` px on its longest side, canvas `size` x `size`."""
    src_h = len(mark)
    src_w = len(mark[0])
    if src_w >= src_h:
        width = size
        height = max(1, round(src_h * size / src_w))
    else:
        height = size
        width = max(1, round(src_w * size / src_h))
    scaled = scale_nearest(mark, width, height)
    canvas = [[(0, 0, 0, 0)] * size for _ in range(size)]
    for y in range(min(height, size)):
        for x in range(min(width, size)):
            canvas[y][x] = scaled[y][x]
    # The hot spot is the middle of the top tip, which is the point of the mark.
    top = next(y for y in range(size) if any(p[3] for p in canvas[y]))
    xs = [x for x, p in enumerate(canvas[top]) if p[3]]
    return canvas, (xs[0] + xs[-1] + 1) // 2, top


# --- the hand and the I-beam, in the mark's colours ------------------------

def new_canvas(size):
    return [[(0, 0, 0, 0)] * size for _ in range(size)]


def fill(canvas, rect, colour):
    x0, y0, x1, y1 = rect
    for y in range(max(0, y0), min(len(canvas), y1)):
        for x in range(max(0, x0), min(len(canvas[0]), x1)):
            canvas[y][x] = (colour[0], colour[1], colour[2], 255)


def draw_hand(size):
    u = size / 32.0
    r = lambda v: int(round(v * u))
    c = new_canvas(size)
    # A pointing hand: raised finger, palm, thumb, all in the mark's violet.
    fill(c, (r(12), r(3), r(18), r(16)), CYAN)
    fill(c, (r(8), r(14), r(24), r(29)), PINK)
    fill(c, (r(4), r(16), r(9), r(24)), PINK)
    fill(c, (r(9), r(15), r(23), r(21)), CYAN)
    # A dark edge, one pixel, so it reads on a white page.
    for y in range(size):
        for x in range(size):
            if c[y][x][3]:
                for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                    yy, xx = y + dy, x + dx
                    if 0 <= yy < size and 0 <= xx < size and not c[yy][xx][3]:
                        c[yy][xx] = (INK[0], INK[1], INK[2], 255)
    return c, 12 * size // 32, 3 * size // 32


def draw_text(size):
    u = size / 32.0
    r = lambda v: int(round(v * u))
    c = new_canvas(size)
    fill(c, (r(10), r(3), r(22), r(6)), CYAN)
    fill(c, (r(10), r(26), r(22), r(29)), CYAN)
    fill(c, (r(14), r(5), r(18), r(27)), PINK)
    for y in range(size):
        for x in range(size):
            if c[y][x][3]:
                for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                    yy, xx = y + dy, x + dx
                    if 0 <= yy < size and 0 <= xx < size and not c[yy][xx][3]:
                        c[yy][xx] = (INK[0], INK[1], INK[2], 255)
    return c, size // 2, size // 2


def to_array(name, canvas):
    height = len(canvas)
    width = len(canvas[0])
    out = [f"static const unsigned char {name}[{width * height * 4}] = {{"]
    row = []
    for line in canvas:
        for p in line:
            row.extend(p)
            if len(row) >= 16:
                out.append(",".join(str(v) for v in row) + ",")
                row = []
    if row:
        out.append(",".join(str(v) for v in row) + ",")
    out.append("};")
    return "\n".join(out)


def main():
    mark_path = sys.argv[1] if len(sys.argv) > 1 else "tools/prism-mark.png"
    target = Path(sys.argv[2] if len(sys.argv) > 2 else "src/platform/cursor_data.h")
    mark = mark_pixels(mark_path)
    parts = [
        "// Generated by tools/make_cursors.py - do not edit by hand.",
        "//",
        "// The pointer is the user's own mark (tools/prism-mark.png), cut to the",
        "// shape, with its panel made transparent and its pixels scaled by nearest",
        "// neighbour. RGBA, top row first; the arrow's hot spot is the top tip.",
        "#pragma once",
        "",
    ]
    spec = []
    for size in SIZES:
        canvas, hx, hy = arrow_at(mark, size)
        arr = f"kArrow{size}"
        parts.append(to_array(arr, canvas))
        parts.append("")
        spec.append(("arrow", size, hx, hy, arr))
    for name, fn in (("hand", draw_hand), ("text", draw_text)):
        for size in SIZES:
            canvas, hx, hy = fn(size)
            arr = f"k{name.title()}{size}"
            parts.append(to_array(arr, canvas))
            parts.append("")
            spec.append((name, size, hx, hy, arr))
    parts.append("struct CursorImage { const char *name; int size; int hot_x; int hot_y; const unsigned char *rgba; };")
    parts.append("static const CursorImage kCursorImages[] = {")
    for name, size, hx, hy, arr in spec:
        parts.append(f'\t{{ "{name}", {size}, {hx}, {hy}, {arr} }},')
    parts.append("};")
    parts.append("")
    target.write_text("\n".join(parts), encoding="utf-8")
    hot = [s for s in spec if s[0] == "arrow"]
    print(f"wrote {target}; arrow hot spots " + ", ".join(f"{s[1]}px=({s[2]},{s[3]})" for s in hot))


if __name__ == "__main__":
    main()
