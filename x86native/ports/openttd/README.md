# OpenTTD on x86-64 RISC OS

[Andrew's RISC OS port of OpenTTD](https://github.com/adyoull/riscos-openttd) (16.0, SDL 2 with a
RISC OS Wimp video driver), built as a native x86-64 program for the image's `x86run`. Nothing of
the upstream port is copied here: `x86/fetch-upstream.sh` fetches the commit named in `x86/UPSTREAM`
into `work/upstream`, and its build scripts, patch series, SDL overlay and application files are
used as they are. What is here is what differs:

| File | What |
|---|---|
| `x86/env.sh` | paths and the toolchain; `ABI=-m64` (default) or `-mx32` |
| `x86/build-deps.sh` | zlib, xz, LZO, libpng for x86-64 (upstream's zlib is the ARM devkit's) |
| `x86/build-sdl.sh` | SDL 2.32.10 with upstream's RISC OS overlay, all but its ARM SIMD configure step |
| `x86/build-openttd.sh` | OpenTTD 16.0 with upstream's patch series minus `x86/patches/skipped-upstream`, plus `x86/patches/series` |
| `x86/toolchain-x86.cmake` | the CMake toolchain file |
| `x86/stage-run.sh` | the stripped program, OpenGFX/OpenSFX/OpenMSX and the language packs, for the test VM |
| `x86/make-app.sh` | `work/app-m64/!OpenTTD`, the application folder (copy it next to `x86run`) |
| `x86/SOURCES` | what we download that upstream doesn't (zlib, OpenSFX, OpenMSX), with checksums |

    x86/build-deps.sh && x86/build-sdl.sh && x86/build-openttd.sh && x86/make-app.sh

What works: the game starts in a desktop window (SDL's Wimp driver), generates a map and plays;
headless it runs a game year of an empty map in a second or two. Sound effects go through SDL's
OSS driver and UnixLib's `/dev/dsp` over SharedSound (cooperative threads run SDL's audio thread);
music (MIDI) isn't ported, so it is off. `!Run` doesn't log (the redirect to a file would work now,
but this is how the first version was tried).

Everything it builds is in `work/` (large; not for the repository).
