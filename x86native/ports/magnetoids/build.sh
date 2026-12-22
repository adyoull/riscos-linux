#!/bin/bash
# !Magnetoids for x86-64 RISC OS: dpt/Magnetoids-in-C (pinned) with host/riscos.c. -> out/!Magnetoids
# The game's own files are not part of it: put the demo's Proggy (or the full game's Maincode) in data/ to have it
# copied into the application, or drag it into !Magnetoids in RISC OS.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
: "${RCD_DIR:=$HOME/riscos/riscos-crossdev}"
CC=$RCD_DIR/toolchain/env-x86_64/bin/x86_64-unknown-riscos-gcc
C=243af6c
S=$HERE/work/src
if [ "$(git -C "$S" rev-parse --short=7 HEAD 2>/dev/null)" != $C ]; then
  rm -rf "${S:?}"; git clone -q https://github.com/dpt/Magnetoids-in-C "$S"; git -C "$S" checkout -q $C
fi
A=$HERE/out/'!Magnetoids'; rm -rf "${HERE:?}/out"; mkdir -p "$A"
E=$S/libraries/Magnetoids/Engine
$CC -mx32 -O2 -g0 -std=gnu99 -fwrapv -fno-common -Wall -I"$S/include" \
  "$E"/Create.c "$E"/DSymphony.c "$E"/Main.c "$E"/Os.c "$E"/Workspace.c "$HERE/host/riscos.c" -o "$A/!RunImage,fe6" -lm
cp "$HERE/app/Run,feb" "$A/!Run,feb"; cp "$S/LICENSE" "$A/Licence,fff"
for f in "$HERE"/data/Proggy* "$HERE"/data/Maincode*; do [ ! -f "$f" ] || cp "$f" "$A/"; done
echo "$A"
