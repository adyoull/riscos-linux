#!/usr/bin/env python3
"""NativeApps (Configure's NativeSupport plug-in): its sprite files from
nativeapps-icon.png.

Copied from the owner's sprite tool, mksprites.py, from another of his projects (
sprite tool, the owner's, BSD-2-Clause) and changed only where this needs
it: the source picture, the sprite names and sizes (a Configure plug-in's),
no Splash, and a check that the picture's background is transparent.

nativeapps-icon.png is the owner's artwork (27 Dec 2026: a screen of 0s
with three 1s and a sticking plaster), as he supplied it. Its background is
already transparent (alpha 0); if a version with an opaque white background
is ever put here, the near-white pixels joined to the edge are made
transparent first (a flood fill from the edges, so the monitor frame's own
white highlights inside it stay).

The artwork is wider than it is high: a sprite is as big as the artwork
itself, with no empty rows above and below it.

  mksprites.py OUT_DIR    writes !Sprites,ff9, !Sprites11,ff9, !Sprites22,ff9
                          (!nativeapps and sm!nativeapps) and CoSprite,ff9,
                          CoSprite11,ff9, CoSprite22,ff9 (co_nativeapps,
                          Configure's icon)

Sizes, as RISC OS's own and ROL's other plug-ins (!LinuxNet's CoSprite is
40 pixels at 90 dpi, 80 at 180 dpi; application sprites 34 and 68): the
application sprite 34 pixels wide at 90 dpi (!Sprites, !Sprites22), 68 at
180 dpi (!Sprites11), its small sprite half that; Configure's 40 at 90 dpi,
80 at 180 dpi. Each is 32 bits a pixel (&00BBGGRR words) with an 8-bit
alpha mask (bit 31 of the mode word; RISC OS 5.2x), so that the outline
blends into whatever is behind it.

Copyright (c) 2026 Andrew Youll. BSD-2-Clause."""
import os, struct, sys
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = Image.open(os.path.join(HERE, 'nativeapps-icon.png')).convert('RGBA')

def clear_background(im):
    """Near-white joined to the edges made transparent, if the corners are
    opaque (a picture on white); a transparent one is left as it is"""
    w, h = im.size
    corners = [(0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1)]
    if all(im.getpixel(c)[3] < 16 for c in corners):
        return im
    rgb = im.convert('RGB')
    key = (255, 0, 255)
    for c in corners:
        if rgb.getpixel(c) != key and min(rgb.getpixel(c)) > 235:
            ImageDraw.floodfill(rgb, c, key, thresh=40)
    out = im.copy()
    a = out.getchannel('A')
    a.putdata([0 if p == key else v for p, v in zip(rgb.getdata(), a.getdata())])
    out.putalpha(a)
    return out

SOURCE = clear_background(SOURCE)
ARTWORK = SOURCE.crop(SOURCE.getchannel('A').point(lambda v: 255 if v > 16 else 0).getbbox())

def sprite(name, width, mode):
    height = round(ARTWORK.height * width / ARTWORK.width)
    # premultiplied, so that the outline keeps its own colour at the edges
    im = ARTWORK.convert('RGBa').resize((width, height), Image.LANCZOS).convert('RGBA')
    words = width  # 32 bits a pixel: a word each
    mask_bytes = (width + 3) & ~3  # 8 bits a pixel, each row a whole number of words
    image = bytearray()
    mask = bytearray()
    for y in range(height):
        row = bytearray(mask_bytes)
        for x in range(width):
            r, g, b, a = im.getpixel((x, y))
            if not a:
                r = g = b = 0
            row[x] = a
            image += struct.pack('<I', r | g << 8 | b << 16)
        mask += row
    header_size = 44
    total = header_size + len(image) + len(mask)
    header = struct.pack('<I12s7I', total, name.encode().ljust(12, b'\0'),
                         words - 1, height - 1, 0, 31,
                         header_size, header_size + len(image), mode | 1 << 31)
    return header + bytes(image) + bytes(mask)

def area(sprites):
    body = b''.join(sprites)
    # The file is a sprite area without its first word (the area's size)
    return struct.pack('<3I', len(sprites), 16, 16 + len(body)) + body

DPI90, DPI180 = 0x301680B5, 0x302D0169
out = sys.argv[1] if len(sys.argv) > 1 else '.'
def write(name, sprites):
    with open(os.path.join(out, name), 'wb') as f:
        f.write(area(sprites))
for n in ('!Sprites,ff9', '!Sprites22,ff9'):
    write(n, [sprite('!nativeapps', 34, DPI90), sprite('sm!nativeapps', 17, DPI90)])
write('!Sprites11,ff9', [sprite('!nativeapps', 68, DPI180), sprite('sm!nativeapps', 34, DPI180)])
for n in ('CoSprite,ff9', 'CoSprite22,ff9'):
    write(n, [sprite('co_nativeapps', 40, DPI90)])
write('CoSprite11,ff9', [sprite('co_nativeapps', 80, DPI180)])
