#!/usr/bin/env python3
"""Generate the Prism PS4 icon (sce_sys/icon0.png) from geometry.

The icon is drawn, not painted: the same original mark the app draws in its
rail and splash — a triangular prism splitting a white beam into cyan, violet
and aqua — on an ink-navy canvas. Pure Python + zlib, so it needs no image
library and is reproducible from source.

    python3 tools/make_icon.py [output] [size]
"""

import math
import struct
import sys
import zlib

INK = (0x05, 0x07, 0x0E)
NAVY = (0x0D, 0x16, 0x2C)
CYAN = (0x3C, 0xC9, 0xF2)
VIOLET = (0x8B, 0x7B, 0xFF)
AQUA = (0x5F, 0xE3, 0xC0)
WHITE = (0xE8, 0xF6, 0xFF)
DEEP = (0x18, 0x22, 0x3A)


def mix(a, b, t):
    t = max(0.0, min(1.0, t))
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


def add_glow(colour, glow_colour, amount):
    return tuple(min(255.0, colour[i] + glow_colour[i] * max(0.0, amount)) for i in range(3))


def tri(px, py, a, b, c):
    def sign(p, q, r):
        return (p[0] - r[0]) * (q[1] - r[1]) - (q[0] - r[0]) * (p[1] - r[1])

    d1 = sign((px, py), a, b)
    d2 = sign((px, py), b, c)
    d3 = sign((px, py), c, a)
    has_neg = d1 < 0 or d2 < 0 or d3 < 0
    has_pos = d1 > 0 or d2 > 0 or d3 > 0
    return not (has_neg and has_pos)


def rect(px, py, x0, y0, x1, y1):
    return x0 <= px <= x1 and y0 <= py <= y1


def render(size):
    # Geometry in a 512 reference frame, scaled.
    k = size / 512.0
    apex = (256 * k, 96 * k)
    left = (118 * k, 392 * k)
    right = (394 * k, 392 * k)
    mid = (256 * k, 328 * k)
    inner_scale, icx, icy = 0.52, 256 * k, 292 * k

    def inset(p):
        return (icx + (p[0] - icx) * inner_scale, icy + (p[1] - icy) * inner_scale)

    iapex, ileft, iright = inset(apex), inset(left), inset(right)
    # Edge light: the triangle grown about its centroid.
    gcx, gcy = (apex[0] + left[0] + right[0]) / 3, (apex[1] + left[1] + right[1]) / 3
    grow = 1.06

    def grown(p):
        return (gcx + (p[0] - gcx) * grow, gcy + (p[1] - gcy) * grow)

    gapex, gleft, gright = grown(apex), grown(left), grown(right)
    beams = [
        (rect, (22 * k, 258 * k, 224 * k, 270 * k), WHITE, 0.92),
        (rect, (322 * k, 244 * k, 494 * k, 256 * k), CYAN, 0.95),
        (rect, (322 * k, 286 * k, 494 * k, 298 * k), VIOLET, 0.95),
        (rect, (322 * k, 328 * k, 494 * k, 340 * k), AQUA, 0.95),
    ]

    rows = []
    for y in range(size):
        row = bytearray()
        for x in range(size):
            # 2x2 supersampling for smooth edges.
            acc = [0.0, 0.0, 0.0]
            for sy in (0.25, 0.75):
                for sx in (0.25, 0.75):
                    px, py = x + sx, y + sy
                    t = py / size
                    colour = mix(INK, NAVY, t * 0.9)
                    # Two soft brand lights in opposite corners.
                    d1 = math.hypot(px - 430 * k, py - 80 * k) / (430 * k)
                    colour = add_glow(colour, CYAN, 0.16 * max(0.0, 1.0 - d1) ** 2)
                    d2 = math.hypot(px - 60 * k, py - 470 * k) / (430 * k)
                    colour = add_glow(colour, VIOLET, 0.18 * max(0.0, 1.0 - d2) ** 2)
                    # Incoming beam, behind the prism.
                    if rect(px, py, 22 * k, 258 * k, 224 * k, 270 * k):
                        colour = mix(colour, WHITE, 0.92)
                    # Edge light then facets.
                    if tri(px, py, gapex, gleft, gright):
                        colour = mix(colour, WHITE, 0.30)
                    if tri(px, py, apex, left, mid):
                        colour = mix(colour, mix(CYAN, WHITE, 0.18), 1.0)
                    elif tri(px, py, apex, mid, right):
                        colour = mix(colour, mix(VIOLET, WHITE, 0.10), 1.0)
                    elif tri(px, py, left, mid, right):
                        colour = mix(colour, mix(DEEP, VIOLET, 0.45), 1.0)
                    # The glass window.
                    if tri(px, py, (iapex[0], iapex[1] + 8 * k), ileft, iright):
                        colour = mix(colour, INK, 0.30)
                    # Refracted beams, in front of the prism.
                    for hit, box, tint, alpha in beams[1:]:
                        if hit(px, py, *box):
                            colour = mix(colour, tint, alpha)
                    # Vignette.
                    dx, dy = (px - size / 2) / (size / 2), (py - size / 2) / (size / 2)
                    v = min(1.0, math.hypot(dx, dy) / 1.45)
                    colour = mix(colour, INK, 0.35 * v ** 2)
                    acc[0] += colour[0]
                    acc[1] += colour[1]
                    acc[2] += colour[2]
            row += bytes(int(max(0, min(255, round(c / 4)))) for c in acc)
        rows.append(bytes(row))
    return rows


def write_png(path, rows):
    height = len(rows)
    width = len(rows[0]) // 3
    raw = b"".join(b"\x00" + r for r in rows)

    def chunk(kind, data):
        return (struct.pack(">I", len(data)) + kind + data +
                struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF))

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "sce_sys/icon0.png"
    size = int(sys.argv[2]) if len(sys.argv) > 2 else 512
    write_png(out, render(size))
    print(f"wrote {out} ({size}x{size})")
