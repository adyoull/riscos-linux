#!/usr/bin/env python3
"""ROLAbout (Configure's About plug-in): its Templates file.

  mktemplates.py OUT      writes OUT (the plug-in's Templates,fec)

Two windows. "about" (1.02, shown first): the picture, RISC OS's version,
four plain rows and More info.... "main" ("More about this computer"): three groups of rows (a label on the
left, the value in a sunken display field), then three buttons. The
program fills the fields. Icon numbers:
  0-5  each group's box (R4, no text) and its title over the box's top
       edge (filled, so the edge doesn't run through it), as Configure's
       Updates plug-in draws its groups
  6..  each row: label, field (7 + 2 * row is the field)
  30-32  Save as text, Refresh, Close
Rows: RISC OS: Version, Memory, NativeSupport, Screen; Computer: Model,
Processor, Memory, Display, Sound; Linux: Distribution, Kernel, Running
for. Standard Wimp colours, the desktop font, action buttons 52 OS units
high as BootSetup's (see NativeApps-icon/mktemplates.py for the format).

Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE)."""
import struct, sys

def window(vis, flags, extent, title, wa_button, icons, colours=(7, 2, 7, 1, 3, 1, 12, 0)):
    n = len(icons)
    base = 88 + 32 * n
    data = bytearray()
    def put(s, length=None):
        b = s.encode('latin-1') + b'\0'
        if length and length > len(b):
            b += b'\0' * (length - len(b))
        off = base + len(data)
        data.extend(b)
        while len(data) % 4:
            data.append(0)
        return off, len(b)
    t_off, t_len = put(title)
    tv_off, _ = put('')
    blk = struct.pack('<4i2iiI8B4iIIiHH3ii', *vis, 0, 0, -1, flags, *colours, *extent,
                      0x0700013D, wa_button << 12, 1, 0, 0, t_off, tv_off, t_len, n)
    ib = bytearray()
    for bbox, f, text, val, buflen in icons:
        o, ln = put(text, buflen)
        v, _ = put(val)
        ib += struct.pack('<4iIiii', *bbox, f | 0x100, o, v, ln)
    return bytes(blk) + bytes(ib) + bytes(data)

GROUPS = [('RISC OS', ['Version', 'Memory', 'NativeSupport', 'Screen']),
          ('This computer', ['Model', 'Processor', 'Memory', 'Display', 'Sound']),
          ('Linux', ['Distribution', 'Kernel', 'Running for'])]
W = 1240
LX0, LX1, FX0, FX1 = 24, 284, 300, W - 40
ROW, FH = 46, 40
LABEL = 0x17000211          # text, vertically centred, right-aligned
FIELD = 0x17000035          # text, border, vertically centred, filled (R2)
GROUP = 0x1700011D          # a group box (R4), as Updates' groups
GTITLE = 0x17000139         # its title: centred, filled
B = 0x1700313D              # action buttons
icons_groups, icons_rows = [], []
y = -36
for title, rows in GROUPS:
    top = y
    y -= 40
    for r in rows:
        icons_rows.append(((LX0, y - FH, LX1, y), LABEL, r, '', 0))
        icons_rows.append(((FX0, y - FH, FX1, y), FIELD, '', 'R2', 160))
        y -= ROW
    icons_groups.append(((12, y - 4, W - 12, top), GROUP, '', 'R4', 0))
    icons_groups.append(((44, top - 24, 44 + len(title) * 16 + 24, top + 24), GTITLE, title, '', 0))
    y -= 36
by = y - 8
buttons = [((W - 24 - 3 * 232 - 32, by - 52, W - 24 - 2 * 232 - 32, by), B, 'Save as text', 'R5,3', 0),
           ((W - 24 - 2 * 232 - 16, by - 52, W - 24 - 232 - 16, by), B, 'Refresh', 'R5,3', 0),
           ((W - 24 - 232 - 8, by - 60, W - 24 + 8, by + 8), B, 'Close', 'R6,3', 0)]
H = -(by - 76)
main = window((200, 200, 200 + W, 200 + H), 0x87000012, (0, -H, W, 0),
              'About this computer', 0, icons_groups + icons_rows + buttons)
# (1.02) the About window, shown first (radrestoration: "more human"): the
# picture, RISC OS's version as a headline (Homerton.Bold, set by the
# program), a line under it, four plain rows, then More info... (the window
# above, now titled "More about this computer"), Save as text and Close.
#   0 picture  1 headline  2 line under it
#   3-10 the rows: label, value (4 + 2 * row is the value)
#   11 More info...  12 Save as text  13 Close
AW = 1120
TEXT = 0x17000011           # text, vertically centred
TEXTR = 0x17000211          # right-aligned
SPRITE = 0x1700011B         # text and sprite, centred: the sprite from S, no text
about_icons = [((40, -260, 232, -60), SPRITE, '', 'Srolabout_big', 0),
               ((272, -120, AW - 40, -56), TEXT, 'RISC OS', '', 80),
               ((272, -168, AW - 40, -124), TEXT, '', '', 120)]
ay = -212
for r in ['Computer', 'Processor', 'Memory', 'Screen']:
    about_icons.append(((272, ay - 44, 452, ay), TEXTR, r, '', 0))
    about_icons.append(((480, ay - 44, AW - 40, ay), TEXT, '', '', 160))
    ay -= 50
aby = ay - 24
about_icons += [((AW - 24 - 3 * 232 - 32, aby - 52, AW - 24 - 2 * 232 - 32, aby), B, 'More info...', 'R5,3', 0),
                ((AW - 24 - 2 * 232 - 16, aby - 52, AW - 24 - 232 - 16, aby), B, 'Save as text', 'R5,3', 0),
                ((AW - 24 - 232 - 8, aby - 60, AW - 24 + 8, aby + 8), B, 'Close', 'R6,3', 0)]
AH = -(aby - 84)
about = window((240, 240, 240 + AW, 240 + AH), 0x87000012, (0, -AH, AW, 0),
               'About this computer', 0, about_icons)
main = window((200, 200, 200 + W, 200 + H), 0x87000012, (0, -H, W, 0),
              'More about this computer', 0, icons_groups + icons_rows + buttons)
names = [('about', about), ('main', main)]
out = bytearray(struct.pack('<4i', -1, 0, 0, 0))
offset = 16 + 24 * len(names) + 4
body = bytearray()
for name, d in names:
    out += struct.pack('<3i', offset + len(body), len(d), 1) + (name.encode() + b'\r').ljust(12, b'\0')
    body += d
    while len(body) % 4:
        body.append(0)
out += struct.pack('<i', 0) + body
open(sys.argv[1], 'wb').write(out)
print('rows', len(icons_rows) // 2, 'buttons from', len(icons_groups) + len(icons_rows), 'height', H, 'about height', AH)
