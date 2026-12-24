#!/bin/bash
# OpenTTD 16.0 with upstream's RISC OS patches (those that make sense on x86, plus x86/patches/*.patch),
# for x86_64-unknown-riscos (x32). The libraries come from riscos-recipes, built here if they are not up to date.
# Usage: x86/build-openttd.sh
# What is left out of upstream's series, and why: patches/skipped-upstream.
set -euo pipefail
. "$(dirname "$0")/env.sh"
V=16.0
SRC=$WORK/openttd-$V-$ABIDIR
SKIP=$(grep -E '^[0-9]+ ' "$HERE/patches/skipped-upstream" | cut -d' ' -f1 | tr '\n' ' ')
"$HERE/fetch-upstream.sh"
TOOLCHAIN=$X86_TOOLCHAIN "$RECIPES/rr" build zlib xz lzo libpng sdl2
if [ ! -d "$SRC" ]; then
  tarball=$(fetch openttd-$V.tar.gz)
  rm -rf "$WORK/OpenTTD-$V"; tar xzf "$tarball" -C "$WORK"; mv "$WORK/OpenTTD-$V" "$SRC"
  apply() { patch -d "$SRC" -p1 -s -f --no-backup-if-mismatch < "$1" || { echo "does not apply: $1" >&2; exit 1; }; }
  while read -r p; do
    case " $SKIP " in *" ${p%%-*} "*) continue;; esac
    apply "$UP/patches/openttd/$V/$p"
  done < "$UP/patches/openttd/$V/series"
  while read -r p; do [ -n "$p" ] && apply "$HERE/patches/$p"; done < "$HERE/patches/series"
  read -r rv rdate rhash < "$UP/patches/openttd/$V/OTTDREV"
  printf '%s\t%s\t2\t%s\t1\t1\t%s\n' "$rv" "$rdate" "$rhash" "${rdate:0:4}" > "$SRC/.ottdrev"
fi
cd "$SRC"
if [ ! -x build-host/tools/strgen/strgen ] && [ ! -d build-host/tools ]; then
  mkdir -p build-host
  (cd build-host && cmake .. -DOPTION_TOOLS_ONLY=ON -DCMAKE_BUILD_TYPE=Release >/dev/null && make -j"$JOBS" tools)
fi
B=build-$ABIDIR; mkdir -p $B; cd $B; rm -f CMakeCache.txt
FLAGS="$ABI -O2 -ffile-prefix-map=$SRC=openttd-$V ${OTTD_FLAGS:-}"
cmake .. -DCMAKE_TOOLCHAIN_FILE="$HERE/toolchain-x86.cmake" -DHOST_BINARY_DIR="$SRC/build-host" -DCMAKE_BUILD_TYPE=Release \
  -DPERSONAL_DIR="OpenTTD" -DGLOBAL_DIR='/<OpenTTD$Dir>' \
  -DCMAKE_CXX_FLAGS="$FLAGS" -DCMAKE_C_FLAGS="$FLAGS" -DCMAKE_EXE_LINKER_FLAGS="$ABI" -DCMAKE_FIND_LIBRARY_SUFFIXES=".a" \
  -DCMAKE_DISABLE_FIND_PACKAGE_CURL=ON -DCMAKE_DISABLE_FIND_PACKAGE_OpenGL=ON \
  -DCMAKE_DISABLE_FIND_PACKAGE_Freetype=ON -DCMAKE_DISABLE_FIND_PACKAGE_ICU=ON \
  -DCMAKE_DISABLE_FIND_PACKAGE_Harfbuzz=ON -DCMAKE_DISABLE_FIND_PACKAGE_Fluidsynth=ON \
  -DCMAKE_DISABLE_FIND_PACKAGE_Allegro=ON -DCMAKE_DISABLE_FIND_PACKAGE_Doxygen=ON > "$WORK/ottd-cmake-$ABIDIR.log" 2>&1 || { tail -25 "$WORK/ottd-cmake-$ABIDIR.log"; exit 1; }
make -j"$JOBS" openttd > "$WORK/ottd-make-$ABIDIR.log" 2>&1 || { grep -n "error\|Error" "$WORK/ottd-make-$ABIDIR.log" | head -20; exit 1; }
ls -l openttd
