#!/bin/bash
# Tests of x86-64 modules in the VM (needs an image, `make image-x86_64`; QEMU= a qemu with
# NativeSupport_X86ModuleLoad until the image has one). Usage: tests/modules.sh [-m64|-mx32]
# (the module's ABI; the test program is always -m64). Builds modules/ and the test, then runs:
# RMLoad the module, its commands, the test program (SWIs, nesting, a service call), RMKill, a reload.
set -euo pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
: "${RCD_DIR:=$HOME/riscos/riscos-crossdev}"
abi=${1:--m64}
CC=$RCD_DIR/toolchain/env-x86_64/bin/x86_64-unknown-riscos-gcc
. "$(dirname "$0")/lib.sh"; mkwork modules
make -s -C "$HERE/modules" RCD_DIR="$RCD_DIR" ABI="$abi" OUT="$w" >/dev/null
$CC -m64 -O2 "$HERE/modules/tests/modtest.c" -o "$w/modtest"
cp "$HERE/out/x86run,ff8" "$w/"
"$HERE/tests/run-vm.sh" 'RMLoad IXFS:$.job.X86Test
X86TestHello
X86TestSum 40 2
IXFS:$.job.modtest
RMKill X86Test
RMLoad IXFS:$.job.X86Test
X86TestSum &10 &20
RMKill X86Test
IXFS:$.job.modtest after-kill
Echo modules-script-done' "$w/X86Test,ffa" "$w/modtest" "$w/x86run,ff8" 2>&1 | sed -n '/^IXFS/,$p' | grep -v '^$\|HAL_Debug\|^\*$'
