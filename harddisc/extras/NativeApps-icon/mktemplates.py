#!/usr/bin/env python3
"""NativeApps (Configure's NativeSupport plug-in): its Templates file.

  mktemplates.py OUT      writes OUT (the plug-in's Templates,fec)

Two windows, laid out as Configure's Boot plug-in's "Run at startup" and
"Boot at startup" windows (RISC OS 5.31's BootSetup):
  main  the dialogue: a sunken frame (icon 0) that the pane sits in, the
        buttons down the right (1 Remove selection, 2 Select all, 3 Clear
        selection, 4 Cancel, 5 Set: the default action, R6), and one line
        of text under the frame (6)
  pane  the Filer-like pane opened nested in the frame (a vertical scroll
        bar, work area clicks reported), whose icons the program makes: one
        large icon per program, its sprite above its name

Standard Wimp colours, the desktop font (no font handles), action buttons
52 OS units high (the default 64) and 16 apart, as BootSetup's.

The format is the Wimp's (Wimp_LoadTemplate): a header (font data offset,
-1: none; three reserved words), an index of {offset, size, type 1, name
12 bytes CR-terminated} ended by a zero word, then each window's
Wimp_CreateWindow block with its icons, whose indirected data follows the
icons and is given as offsets from the start of the window's data.

Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE)."""
import struct, sys

def window(vis, flags, extent, title, wa_button, icons, colours=(7, 2, 7, 1, 3, 1, 12, 0)):
    """vis, extent: (x0, y0, x1, y1); icons: (bbox, flags, text, validation, buflen)"""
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
    assert len(blk) == 88
    ib = bytearray()
    for bbox, f, text, val, buflen in icons:
        o, ln = put(text, buflen)
        v, _ = put(val)
        ib += struct.pack('<4iIiii', *bbox, f | 0x100, o, v, ln)
    return bytes(blk) + bytes(ib) + bytes(data)

W, H = 1120, 444
BX0, BX1 = W - 300, W - 24          # the buttons' column
B = 0x1700313D                      # text, border, centred, filled, click
main = window((200, 300, 200 + W, 300 + H), 0x87000012, (0, -H, W, 0),
              'Programs left unpatched', 0, [
    ((16, -372, BX0 - 24, -16), 0x17000035, '', 'R2', 1),          # 0 frame
    ((BX0, -68, BX1, -16), B, 'Remove selection', 'R5,3', 0),       # 1
    ((BX0, -136, BX1, -84), B, 'Select all', 'R5,3', 0),            # 2
    ((BX0, -204, BX1, -152), B, 'Clear selection', 'R5,3', 0),      # 3
    ((BX0, -272, BX1, -220), B, 'Cancel', 'R5,3', 0),               # 4
    ((BX0 - 8, -352, BX1 + 8, -288), B, 'Set', 'R6,3', 0),          # 5
    ((16, -428, W - 16, -380), 0x17000111,
     'Programs here run more slowly if they use privileged instructions often.', '', 0),  # 6
])
pane = window((216, 316, 216 + 600, 316 + 340), 0x90000032, (0, -340, 760, 0),
              '', 3, [])
names = [('main', main), ('pane', pane)]
out = bytearray(struct.pack('<4i', -1, 0, 0, 0))
index_len = 24 * len(names) + 4
offset = 16 + index_len
body = bytearray()
for name, d in names:
    nm = name.encode() + b'\r'
    out += struct.pack('<3i', offset + len(body), len(d), 1) + nm.ljust(12, b'\0')
    body += d
    while len(body) % 4:
        body.append(0)
out += struct.pack('<i', 0) + body
open(sys.argv[1], 'wb').write(out)
