#!/usr/bin/env python3
# Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE).
"""grub-bios-embed.py DISK_IMAGE BOOT_IMG CORE_IMG: what grub-bios-setup does for a disk whose first partition starts
after the gap that follows the MBR (here 1 MiB): GRUB's boot sector over the first 440 bytes of the MBR (the disk
signature and the partition table stay), and the core image from sector 1. The core image's first sector (diskboot.img)
has the list of the sectors that follow it: the only thing to patch is how many there are (its start, sector 2, and
the load segment are what diskboot.img has already; boot.img's own pointer to the core image is already sector 1).
grub-bios-setup itself can't be used by an unprivileged build: it opens the build machine's own root device first."""
import struct, sys
img, boot, core = sys.argv[1:4]
b = open(boot, 'rb').read()
c = bytearray(open(core, 'rb').read())
assert len(b) == 512, 'boot.img is not 512 bytes'
assert struct.unpack_from('<Q', b, 0x5c)[0] == 1, 'boot.img does not look for the core image at sector 1'
assert struct.unpack_from('<Q', c, 500)[0] == 2, 'the core image does not start with diskboot.img'
sectors = (len(c) + 511) // 512
assert (sectors + 1) * 512 <= 1024 * 1024, 'the core image does not fit before the first partition (1 MiB)'
struct.pack_into('<H', c, 508, sectors - 1)
b = bytearray(b)
b[0x66:0x68] = b'\x90\x90'          # a hard disk: the check for a floppy goes (as grub-bios-setup does)
with open(img, 'r+b') as f:
    mbr = bytearray(f.read(512))
    assert mbr[510:512] == b'\x55\xaa', 'no MBR on the image'
    mbr[0:440] = b[0:440]
    f.seek(0); f.write(mbr)
    f.seek(512); f.write(c)
print(f'GRUB: boot sector, and {sectors} sectors of core image from sector 1')
