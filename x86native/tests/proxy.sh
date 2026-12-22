#!/bin/bash
# The proxy loop of a Linux process: while a Wimp task that runs as a Linux process computes without polling, the
# rest of the desktop goes on. In the desktop (tests/desktop-run.sh), an observer task counts the null events it gets
# in each quarter second while it starts a hog (about 4 s of computing, no SWIs) as a task: in qemu's own process
# (the observer is starved: a run of empty quarter seconds) and as a Linux process (it isn't).
# QEMU= and X86RUN= to try ones not yet in the image. Usage: tests/proxy.sh
set -uo pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
RCD=${RCD_DIR:-$HOME/riscos/riscos-crossdev}
CC=$RCD/toolchain/env-x86_64/bin/x86_64-unknown-riscos-gcc
. "$(dirname "$0")/lib.sh"; mkwork proxy
mkdir $w/share
$CC -m64 -O2 "$HERE/tests/wimp/proxy-hog.c" -o $w/share/proxyhog
$CC -m64 -O2 "$HERE/tests/wimp/proxy-observer.c" -o $w/share/observer
H='<IXFS$HardDisc4>.Host'
HP='IXFS::ROL.$.riscos.HardDisc4.Host'
cp "${X86RUN:-$HERE/out/x86run,ff8}" $w/share/x86run,ff8
# (a program run from the desktop's boot starts as a task a little later: the observer says when it is done)
for mode in inprocess linux; do
  printf 'Do Run %s.observer %s.proxyhog %s %s.done-%s > %s.obs-%s\n' $H $H $mode $HP $mode $H $mode > $w/cmds-$mode
  "$HERE/tests/desktop-run.sh" $w/share $w/cmds-$mode done-$mode ${LIMIT:-100} || { echo "FAIL: the $mode desktop run did not finish"; exit 1; }
done
fails=0
for mode in inprocess linux; do
  nums=$(strings $w/share/obs-$mode 2>/dev/null | grep "nulls per quarter" | sed 's/.*://')
  longest=$(echo $nums | awk '{m=0;c=0;for(i=2;i<NF;i++){if($i==0){c++;if(c>m)m=c}else c=0}print m+0}')
  total=$(echo $nums | awk '{s=0;for(i=1;i<=NF;i++)s+=$i;print s}')
  echo "$mode: longest starved run $longest quarter-seconds, $total null events"
  echo "    $nums"
  if [ $mode = inprocess ]; then [ "$longest" -ge 8 ] || { echo "FAIL: expected the observer starved for 2 s or more"; fails=$((fails+1)); }
  else [ "$longest" -le 2 ] && [ "$total" -gt 100 ] || { echo "FAIL: the observer should keep running while the Linux process computes"; fails=$((fails+1)); }; fi
done
[ $fails = 0 ] && echo "proxy test passed" || exit 1
