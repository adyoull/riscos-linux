# Magnetoids for x86-64 RISC OS

[dpt/Magnetoids-in-C](https://github.com/dpt/Magnetoids-in-C) (David Thomas, MIT: a C translation of Oregan's 1994
Archimedes game), pinned at 243af6c, with `host/riscos.c` in place of its SDL3 host. The engine is unchanged.

    ./build.sh          # out/!Magnetoids (in the image as HardDisc4.Demo64-x86.!Magnetoids)
    tests/host.sh       # the host with a stand-in engine, in the VM: screen, 50 Hz, sound

**The game's files are not included.** Put the demo's `Proggy` (from `!MGNTOIDS`; public domain per its `!Help`) or
the full game's `Maincode` in `data/` before building to have it copied in, or drag it into `!Magnetoids` in RISC OS.
The demo is at arcarc.nl/games.html ("Magnetoids - Demo (Oregan).zip"); upstream's sister recipe
(itszor/magnetoids-demo) lists the zip's sha256 as `1417b569...`.

The host: a Wimp task that does not poll while playing; the 320 x 256 screen scaled by a whole number to the current
16-million-colour mode, written straight to screen memory; OS_Byte keys, the pointer re-centred each frame for the
mouse; 50 Hz from the monotonic timer; sound through `/dev/dsp`. Controls are the original's (upstream README);
Escape on the title screen quits.

Not yet tried with the real game. No joystick (as upstream).
