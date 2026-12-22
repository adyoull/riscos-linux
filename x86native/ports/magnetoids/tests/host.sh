#!/bin/bash
# The RISC OS host alone (stub-engine.c) in the desktop VM: screen writes, 50 Hz, sound, keys, mouse.
set -euo pipefail
P=$(cd "$(dirname "$0")/.." && pwd); X=$(cd "$P/../.." && pwd)
: "${RCD_DIR:=$HOME/riscos/riscos-crossdev}"
[ -d "$P/work/src" ] || "$P/build.sh" >/dev/null
S=$P/work/share; rm -rf "${S:?}"; mkdir -p "$S"
$RCD_DIR/toolchain/env-x86_64/bin/x86_64-unknown-riscos-gcc -mx32 -O2 -I"$P/work/src/include" "$P/host/riscos.c" \
  "$P/tests/stub-engine.c" -o "$S/stub,fe6"
H='IXFS:$.riscos.HardDisc4.Host'
{ echo "Run $H.stub x 2> $H.log"; echo "Create $H.alldone 0"; } > "$P/work/cmds"
"$X/tests/desktop-run.sh" "$S" "$P/work/cmds" alldone 90 >/dev/null 2>&1 || true
cat "$S/log" 2>/dev/null
if grep -q '150 frames in' "$S/log" && grep -q destroyed "$S/log"; then echo "host test passed"; else echo FAIL; exit 1; fi
