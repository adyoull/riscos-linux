#!/bin/bash
# The proxy loop of a Linux process: a Wimp task that computes in the middle of a redraw loop must not have the proxy
# poll the Wimp for it (Wimp_GetRectangle would fail, and a program that doesn't look for that redraws for ever).
# QEMU= and X86RUN= to try ones not yet in the image. Usage: tests/redraw.sh
set -uo pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
RCD=${RCD_DIR:-$HOME/riscos/riscos-crossdev}
CC=$RCD/toolchain/env-x86_64/bin/x86_64-unknown-riscos-gcc
. "$(dirname "$0")/lib.sh"; mkwork redraw
mkdir $w/share
$CC -m64 -O2 "$HERE/tests/wimp/redraw-slow.c" -o $w/share/redrawslow
H='<IXFS$HardDisc4>.Host'
HP='IXFS::ROL.$.riscos.HardDisc4.Host'
printf 'Set X86Run$Linux 64\nDo Run %s.redrawslow %s.result\n' "$H" "$HP" > $w/cmds
"$HERE/tests/desktop-run.sh" $w/share $w/cmds result ${LIMIT:-60} || { echo "FAIL: the desktop run did not finish"; exit 1; }
cat $w/share/result
grep -qx 'redraws 10 errors 0' $w/share/result && echo "redraw test passed" || { echo "FAIL redraw test"; exit 1; }
