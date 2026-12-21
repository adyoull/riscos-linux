#!/usr/bin/env python3
# Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE).
"""mkfwvpn.py OUT NAME SIZE fw|vpn: a RISC OS sprite file with one 32bpp
sprite (180 dpi, 1bpp mask), drawn here: the Linux firewall plug-in's icon
(a brick wall with a shield) or the Linux VPN plug-in's (a globe with a
padlock). The sprite file format is mkprinter.py's."""
import struct, sys
from PIL import Image, ImageDraw

def wall(d, N, w):
    d.rectangle([N*0.06, N*0.30, N*0.94, N*0.92], fill=(190, 70, 50, 255), outline=(70, 30, 20, 255), width=w)
    mortar = (235, 225, 210, 255)
    rows = 5
    for i in range(1, rows):
        y = N*0.30 + i * N*0.62 / rows
        d.line([N*0.06, y, N*0.94, y], fill=mortar, width=w)
    for i in range(rows):
        y0 = N*0.30 + i * N*0.62 / rows; y1 = y0 + N*0.62 / rows
        off = 0 if i % 2 else N*0.11
        x = N*0.06 + off + N*0.22
        while x < N*0.94:
            d.line([x, y0, x, y1], fill=mortar, width=w)
            x += N*0.22

def shield(d, N, w, cx, cy, r):
    pts = [(cx - r, cy - r*1.05), (cx, cy - r*1.25), (cx + r, cy - r*1.05),
           (cx + r*0.95, cy + r*0.15), (cx, cy + r*1.25), (cx - r*0.95, cy + r*0.15)]
    d.polygon(pts, fill=(40, 90, 200, 255), outline=(20, 40, 100, 255), width=w)
    # a tick
    d.line([(cx - r*0.45, cy), (cx - r*0.1, cy + r*0.4), (cx + r*0.5, cy - r*0.45)],
           fill=(255, 255, 255, 255), width=max(2, int(r*0.22)), joint='curve')

def globe(d, N, w):
    b = [N*0.04, N*0.04, N*0.80, N*0.80]
    d.ellipse(b, fill=(60, 150, 220, 255), outline=(20, 60, 110, 255), width=w)
    c = (230, 245, 255, 255)
    d.ellipse([N*0.24, N*0.04, N*0.60, N*0.80], outline=c, width=w)
    d.line([N*0.42, N*0.04, N*0.42, N*0.80], fill=c, width=w)
    d.line([N*0.04, N*0.42, N*0.80, N*0.42], fill=c, width=w)
    d.line([N*0.10, N*0.24, N*0.74, N*0.24], fill=c, width=w)
    d.line([N*0.10, N*0.60, N*0.74, N*0.60], fill=c, width=w)

def padlock(d, N, w):
    d.arc([N*0.50, N*0.40, N*0.86, N*0.78], 180, 360, fill=(90, 90, 95, 255), width=max(2, int(N*0.07)))
    d.rectangle([N*0.50, N*0.58, N*0.86, N*0.58], fill=(90, 90, 95, 255))
    d.rounded_rectangle([N*0.42, N*0.58, N*0.94, N*0.96], radius=N*0.05, fill=(240, 190, 40, 255), outline=(110, 80, 10, 255), width=w)
    d.ellipse([N*0.64, N*0.68, N*0.72, N*0.76], fill=(80, 60, 10, 255))
    d.rectangle([N*0.665, N*0.74, N*0.695, N*0.86], fill=(80, 60, 10, 255))

def draw(n, kind):
    s = 4
    N = n * s
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    w = max(1, N // 40)
    if kind == 'fw':
        wall(d, N, w)
        shield(d, N, w, N*0.62, N*0.40, N*0.30)
    else:
        globe(d, N, w)
        padlock(d, N, w)
    return im.resize((n, n), Image.LANCZOS)

def sprite(name, im):
    w, h = im.size
    px = im.load()
    img = bytearray()
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            img += bytes((r, g, b, 0))
    mrow = (w + 31) // 32 * 4
    mask = bytearray()
    for y in range(h):
        row = bytearray(mrow)
        for x in range(w):
            if px[x, y][3] >= 128:
                row[x // 8] |= 1 << (x % 8)
        mask += row
    mode = (6 << 27) | (180 << 14) | (180 << 1) | 1
    hdr = 44
    size = hdr + len(img) + len(mask)
    return struct.pack('<I12s7I', size, name.encode().ljust(12, b'\0'), w - 1, h - 1, 0, 31,
                       hdr, hdr + len(img), mode) + img + mask

out, name, n, kind = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
if out.endswith('.png'):
    draw(n, kind).save(out)
else:
    spr = sprite(name, draw(n, kind))
    open(out, 'wb').write(struct.pack('<3I', 1, 16, 16 + len(spr)) + spr)
