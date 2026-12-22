#!/bin/bash
# SDL 2.32.10 with upstream's RISC OS overlay (the Wimp video driver, audio) for x86_64-unknown-riscos.
# The overlay is used as it is, except configure.ac.simd (ARM SIMD/NEON blitters). Usage: ABI=-m64 x86/build-sdl.sh
set -euo pipefail
. "$(dirname "$0")/env.sh"
"$HERE/fetch-upstream.sh"
export PKG_CONFIG_LIBDIR="$STAGE/lib/pkgconfig" PKG_CONFIG_PATH=
OVERLAY=$UP/gccsdk-overlay/autobuilder/libraries/sdl/libsdl2
F=SDL-release-2.32.10.tar.gz
tarball=$(fetch $F)
d=$WORK/deps-$ABIDIR/SDL-release-2.32.10
rm -rf "$d"; mkdir -p "$WORK/deps-$ABIDIR"; tar xf "$tarball" -C "$WORK/deps-$ABIDIR"
(cd "$d" && for p in "$OVERLAY"/*.p; do
   case $p in *simd.p) continue;; esac
   patch -s -p0 < "$p" || { echo "does not apply: $(basename "$p")" >&2; exit 1; }
 done
 for p in "$HERE"/sdl/*.p; do [ -f "$p" ] && { patch -s -p0 < "$p" || { echo "does not apply: $p" >&2; exit 1; }; }; done
 ./autogen.sh >/dev/null)
mkdir -p "$d/build"
(cd "$d/build" &&
 CC="${CROSS}gcc" CXX="${CROSS}g++" AR="${CROSS}ar" RANLIB="${CROSS}ranlib" \
 CFLAGS="-O2 $ABI -ffile-prefix-map=$WORK=work" LDFLAGS="$ABI" \
   ../configure --host="$T" --prefix="$STAGE" --disable-shared --enable-static ${SDL_CONFIG:-} \
     --disable-video-opengles --disable-video-rpi --disable-video-x11 --disable-video-wayland \
     --disable-pulseaudio --disable-jack --disable-esd > "$WORK/sdl-configure-$ABIDIR.log" 2>&1 &&
 grep -q "define SDL_VIDEO_DRIVER_RISCOS 1" include/SDL_config.h &&
 grep -q "define SDL_AUDIO_DRIVER_RISCOS 1" include/SDL_config.h &&
 make -j"$JOBS" > "$WORK/sdl-make-$ABIDIR.log" 2>&1 && make install > "$WORK/sdl-install-$ABIDIR.log" 2>&1)
ls "$STAGE/lib"/libSDL2*.a
