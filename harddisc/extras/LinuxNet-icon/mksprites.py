#!/usr/bin/env python3
"""LinuxNet (Configure's Linux network plug-in): its sprite files from
linuxnet-icon.png, the owner's artwork (30 Dec 2026: a network socket with
Wi-Fi waves and a cog), as supplied, background transparent.

Copied from ROLUpdate-icon/mksprites.py (NativeApps-icon's, Strada's sprite
tool, BSD-2-Clause) with the picture and sprite names changed.

  mksprites.py [EXTRAS]   writes EXTRAS/!LinuxNet's !Sprites*, CoSprite*
"""
import os, struct, sys
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = Image.open(os.path.join(HERE, 'linuxnet-icon.png')).convert('RGBA')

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
write_app(os.path.join(extras, '!LinuxNet'), '!linuxnet', 'co_linuxnet')
