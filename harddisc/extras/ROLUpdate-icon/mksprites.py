#!/usr/bin/env python3
"""Updates (Configure's Updates plug-in, !ROLUpdate, and its launcher
!Updates): their sprite files from rolupdate-icon.png.

Copied from NativeApps-icon/mksprites.py, itself from riscos-webkit's
package/minibrowser/icon/mksprites.py (Strada's sprite tool, the owner's,
BSD-2-Clause), with the source picture and the sprite names changed.

rolupdate-icon.png is the owner's artwork (27 Dec 2026: two arrows round a
dark disc with an orange up arrow), as he supplied it, on white: the
near-white joined to the edges is made transparent first (a flood fill from
the edges), which also clears the white ring inside the arrows, as it joins
the outside through the gaps between the arrow heads.

  mksprites.py [EXTRAS_DIR]   writes !ROLUpdate's !Sprites,ff9,
      !Sprites11,ff9, !Sprites22,ff9 (!rolupdate, sm!rolupdate) and
      CoSprite,ff9, CoSprite11,ff9, CoSprite22,ff9 (co_rolupdate), and
      !Updates' !Sprites files (!updates, sm!updates)

Sizes as NativeApps': application sprite 34 pixels at 90 dpi, 68 at 180;
small sprites half that; Configure's 40 and 80. 32 bits a pixel with 8-bit
alpha masks.

Copyright (c) 2026 Andrew Youll. BSD-2-Clause."""
import os, struct, sys
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = Image.open(os.path.join(HERE, 'rolupdate-icon.png')).convert('RGBA')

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

def write_app(out, app, co=None):
    """app: the application sprite's name (!x, with sm!x); co: Configure's"""
    def write(name, sprites):
        with open(os.path.join(out, name), 'wb') as f:
            f.write(area(sprites))
    for n in ('!Sprites,ff9', '!Sprites22,ff9'):
        write(n, [sprite(app, 34, DPI90), sprite(('sm' + app)[:12], 17, DPI90)])
    write('!Sprites11,ff9', [sprite(app, 68, DPI180), sprite(('sm' + app)[:12], 34, DPI180)])
    if co:
        for n in ('CoSprite,ff9', 'CoSprite22,ff9'):
            write(n, [sprite(co, 40, DPI90)])
        write('CoSprite11,ff9', [sprite(co, 80, DPI180)])

extras = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, '..')
write_app(os.path.join(extras, '!ROLUpdate'), '!rolupdate', 'co_rolupdate')
write_app(os.path.join(extras, '!Updates'), '!updates')
