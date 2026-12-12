#!/usr/bin/env python3
"""Draw the Prism mouse pointers and write them as C arrays.

The app hides the system pointer and Windows has no idea what Prism is, so the
program supplies its own three cursors:

  * arrow - the Prism mark as a pointer. The tip does the pointing (it is the
            hot spot, so a click lands exactly under the point), and the body
            of the pointer is the mark.
  * hand  - for buttons and rows that take a click.
  * text  - an I-beam for text fields, so typing places the caret.

Every cursor has a dark outline and a bright inner edge, so it reads on a dark
picture and on a white page. Sizes are 32 and 48 px, which is what Windows uses
at 100% to 200% display scale. The hot spot is passed as the exact pixel.

    python3 tools/make_cursors.py            # writes src/platform/cursor_data.h
"""

import sys
from pathlib import Path

# The Prism palette, from the icon: a cyan tip into a violet base.
CYAN = (0x7F, 0xE8, 0xFF)
VIOLET = (0x8A, 0x6B, 0xFF)
INK = (0x05, 0x0A, 0x14)      # outline, dark: reads on light pages
PAPER = (0xF4, 0xF8, 0xFF)    # bright edge: reads on dark pictures

SS = 4  # supersampling, so edges are smooth at 32 px


def blend(dst, src, alpha, px, i):
    dst[px][0] = dst[px][0] * (1 - alpha) + src[0] * alpha
    dst[px][1] = dst[px][1] * (1 - alpha) + src[1] * alpha
    dst[px][2] = dst[px][2] * (1 - alpha) + src[2] * alpha
    dst[px][3] = max(dst[px][3], 255 * alpha)


def new_canvas(size):
    return [[0.0, 0.0, 0.0, 0.0] for _ in range(size * size)]


def in_poly(px, py, pts):
    inside = False
    n = len(pts)
    for i in range(n):
        x0, y0 = pts[i]
        x1, y1 = pts[(i + 1) % n]
        if (y0 > py) != (y1 > py):
            x = x0 + (py - y0) * (x1 - x0) / (y1 - y0)
            if px < x:
                inside = not inside
    return inside


def fill_poly(canvas, size, pts, color, scale):
    """Fill a polygon given in 0..1 units, supersampled."""
    box = [(x * size, y * size) for x, y in pts]
    for py in range(size):
        for px in range(size):
            hits = 0
            for sy in range(SS):
                for sx in range(SS):
                    x = px + (sx + 0.5) / SS
                    y = py + (sy + 0.5) / SS
                    if in_poly(x, y, box):
                        hits += 1
            if hits:
                blend(canvas, color, (hits / (SS * SS)) * scale, py * size + px, 0)


def dilate(canvas, size, radius, color):
    """Outline pass: any transparent pixel near the shape takes the outline."""
    src = [tuple(p) for p in canvas]
    for py in range(size):
        for px in range(size):
            if src[py * size + px][3] > 0.5:
                continue
            near = False
            for dy in range(-radius, radius + 1):
                for dx in range(-radius, radius + 1):
                    X, Y = px + dx, py + dy
                    if 0 <= X < size and 0 <= Y < size and src[Y * size + X][3] > 0.5:
                        near = True
                        break
                if near:
                    break
            if near:
                blend(canvas, color, 0.95, py * size + px, 0)


def arrow_shape():
    """A pointer whose tip is the top-left corner and whose tail is the mark."""
    return [
        (0.02, 0.02),   # tip - the hot spot
        (0.02, 0.74),
        (0.20, 0.58),
        (0.34, 0.93),
        (0.48, 0.87),
        (0.35, 0.54),
        (0.56, 0.52),
    ]


def prism(inset):
    """The Prism mark inside the pointer body, scaled by `inset`."""
    cx, cy = 0.22, 0.44
    w, h = 0.24 * inset, 0.30 * inset
    return [(cx, cy - h), (cx - w, cy + h * 0.7), (cx + w, cy + h * 0.7)]


def draw_arrow(size):
    c = new_canvas(size)
    body = arrow_shape()
    # A bright edge under a dark outline, so one cursor reads on both floors.
    fill_poly(c, size, body, PAPER, 1.0)
    inner = [(x * 0.86 + 0.02, y * 0.86 + 0.02) for x, y in body]
    fill_poly(c, size, inner, INK, 1.0)
    # The mark: a cyan-to-violet triangle in the middle of the pointer body.
    mark = prism(1.0)
    fill_poly(c, size, mark, VIOLET, 1.0)
    tip = [(mark[0][0], mark[0][1]),
           ((mark[0][0] + mark[1][0]) / 2, (mark[0][1] + mark[1][1]) / 2),
           ((mark[0][0] + mark[2][0]) / 2, (mark[0][1] + mark[2][1]) / 2)]
    fill_poly(c, size, tip, CYAN, 1.0)
    # A white edge just inside the silhouette, over the dark fill.
    edge = [(x * 0.92 + 0.01, y * 0.92 + 0.01) for x, y in body]
    fill_poly(c, size, edge, PAPER, 0.0)
    dilate(c, size, max(1, size // 24), INK)
    return c


def draw_text(size):
    c = new_canvas(size)
    # I-beam: top and bottom bars, one stem.
    bars = [(0.30, 0.06, 0.70, 0.20), (0.30, 0.80, 0.70, 0.94), (0.43, 0.18, 0.57, 0.82)]
    for x0, y0, x1, y1 in bars:
        fill_poly(c, size, [(x0, y0), (x1, y0), (x1, y1), (x0, y1)], PAPER, 1.0)
    for x0, y0, x1, y1 in bars:
        ix, iy = (x1 - x0) * 0.28, (y1 - y0) * 0.22
        fill_poly(c, size, [(x0 + ix, y0 + iy), (x1 - ix, y0 + iy), (x1 - ix, y1 - iy), (x0 + ix, y1 - iy)], INK, 1.0)
    fill_poly(c, size, [(0.47, 0.32), (0.53, 0.32), (0.53, 0.68), (0.47, 0.68)], VIOLET, 1.0)
    dilate(c, size, max(1, size // 24), INK)
    return c


def draw_hand(size):
    c = new_canvas(size)
    # A pointing hand: one raised finger, a folded palm and a thumb.
    finger = [(0.42, 0.06), (0.56, 0.06), (0.56, 0.44), (0.42, 0.44)]
    palm = [(0.24, 0.40), (0.74, 0.40), (0.78, 0.66), (0.70, 0.90), (0.34, 0.90), (0.24, 0.66)]
    for poly in (finger, palm):
        fill_poly(c, size, poly, PAPER, 1.0)
    for poly in (finger, palm):
        inner = [(x * 0.88 + 0.06, y * 0.88 + 0.06) for x, y in poly]
        fill_poly(c, size, inner, INK, 1.0)
    # The mark on the back of the hand, so the hand is still Prism.
    fill_poly(c, size, [(0.49, 0.54), (0.38, 0.74), (0.60, 0.74)], VIOLET, 1.0)
    fill_poly(c, size, [(0.49, 0.54), (0.44, 0.66), (0.54, 0.66)], CYAN, 1.0)
    dilate(c, size, max(1, size // 24), INK)
    return c


def to_array(name, canvas, size):
    out = [f"static const unsigned char {name}[{size * size * 4}] = {{"]
    row = []
    for px in canvas:
        row.extend([int(round(px[0])), int(round(px[1])), int(round(px[2])), int(round(px[3]))])
        if len(row) >= 16:
            out.append(",".join(str(v) for v in row) + ",")
            row = []
    if row:
        out.append(",".join(str(v) for v in row) + ",")
    out.append("};")
    return "\n".join(out)


def main():
    target = Path(sys.argv[1] if len(sys.argv) > 1 else "src/platform/cursor_data.h")
    parts = [
        "// Generated by tools/make_cursors.py - do not edit by hand.",
        "//",
        "// The Prism pointers as RGBA pixels, top row first. The arrow's tip is",
        "// pixel (0,0), which is also its hot spot, so a click lands exactly on the",
        "// point the user aims with. Every image has a dark outline and a bright",
        "// edge, so it reads on a dark picture and on a light page.",
        "#pragma once",
        "",
    ]
    spec = []
    for size in (32, 48):
        parts.append(to_array(f"kArrow{size}", draw_arrow(size), size))
        parts.append("")
        spec.append(("arrow", size, 0, 0, f"kArrow{size}"))
    for kind, fn in (("hand", draw_hand), ("text", draw_text)):
        for size in (32, 48):
            parts.append(to_array(f"k{kind.title()}{size}", fn(size), size))
            parts.append("")
            hot = (10, 6) if kind == "hand" else (16, 16)
            hot = (hot[0] * size // 32, hot[1] * size // 32)
            spec.append((kind, size, hot[0], hot[1], f"k{kind.title()}{size}"))
    parts.append("struct CursorImage { const char *name; int size; int hot_x; int hot_y; const unsigned char *rgba; };")
    parts.append("static const CursorImage kCursorImages[] = {")
    for name, size, hx, hy, arr in spec:
        parts.append(f'\t{{ "{name}", {size}, {hx}, {hy}, {arr} }},')
    parts.append("};")
    parts.append("")
    target.write_text("\n".join(parts), encoding="utf-8")
    print(f"wrote {target} ({len(spec)} images)")


if __name__ == "__main__":
    main()
