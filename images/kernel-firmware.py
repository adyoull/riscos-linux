#!/usr/bin/env python3
# Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE).
"""kernel-firmware.py IMAGE OUTDIR NAME...: copies the firmware files a
released arm64 kernel (Image, kernel8.img, BOOTAA64.EFI) carries built in
(CONFIG_EXTRA_FIRMWARE) out of it, by the kernel's own table of them
(.builtin_fw: name, data, size), into OUTDIR/NAME: the firmware/ that a
rebuild of the same kernel needs, byte for byte the same.

The table's pointers are R_AARCH64_RELATIVE relocations (the Image has
them unapplied), found by their addends. BASE is the kernel's link address:
0xffff800080000000 (7.2, the default) or 0xffffffc080000000 (the Pi's 6.6,
39-bit addresses), from the environment."""
import sys,struct,os,hashlib
img=open(sys.argv[1],'rb').read(); out=sys.argv[2]; names=sys.argv[3:]
BASE=int(os.environ.get("BASE","0xffff800080000000"),16)
rel={}
for o in range(0,len(img)-24,8):
    off,info,add=struct.unpack_from('<QQq',img,o)
    if info==0x403 and BASE<=off<BASE+len(img): rel[off]=add & 0xffffffffffffffff
print('relocs',len(rel))
byadd={}
for k,v in rel.items(): byadd.setdefault(v,[]).append(k)
for n in names:
    s=n.encode()+b'\0'; i=img.find(s)
    found=False
    while i>=0:
        va=BASE+i
        for ent in byadd.get(va,[]):
            data=rel.get(ent+8); fo=ent+16-BASE
            if data is None: continue
            size,=struct.unpack_from('<Q',img,fo)
            if 0<size<2**24:
                blob=img[data-BASE:data-BASE+size]
                p=os.path.join(out,n); os.makedirs(os.path.dirname(p) or out,exist_ok=True)
                open(p,'wb').write(blob); print(n,size,hashlib.sha256(blob).hexdigest()[:8]); found=True; break
        if found: break
        i=img.find(s,i+1)
    if not found: print('MISSING',n)
