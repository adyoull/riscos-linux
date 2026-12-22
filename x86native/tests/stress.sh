#!/bin/bash
# Stress and leak tests in the headless VM (QEMU= a qemu, as for the other scripts). Usage: tests/stress.sh
#  - 40 runs of a program in qemu's process, then 40 as Linux processes: a leaked context slot (there are 16),
#    pipe or process would stop one of the later runs
#  - 40 loads and kills of the module (slots, dynamic areas, workspace)
#  - a module's SWIs called from a program that is a Linux process
#  - 3 million SWIs in a row, and a long compute with the 5 ms tick on
set -uo pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
RCD=${RCD_DIR:-$HOME/riscos/riscos-crossdev}
CC=$RCD/toolchain/env-x86_64/bin/x86_64-unknown-riscos-gcc
. "$(dirname "$0")/lib.sh"; mkwork stress
fails=0
verdict() { if [ "$2" = "$3" ]; then echo "ok   $1 ($2)"; else echo "FAIL $1: expected $3, got $2"; fails=$((fails+1)); fi; }
vm() { local cmd=$1; shift; JOB_TIMEOUT=${JOB_TIMEOUT:-170} TIMEOUT=${TIMEOUT:-220} "$HERE/tests/run-vm.sh" "$cmd" "$@" 2>&1 | sed -n '/^IXFS/,$p'; }

cat > $w/hello.c <<'C'
#include <stdio.h>
int main (void) { puts ("hello-ok"); return 0; }
C
$CC -m64 -O2 $w/hello.c -o $w/hello
cp "$HERE/out/x86run,ff8" $w/
make -s -C "$HERE/modules" RCD_DIR="$RCD" OUT="$w" >/dev/null
$CC -m64 -O2 "$HERE/modules/tests/modtest.c" -o $w/modtest

cmds=""; for i in $(seq 40); do cmds+="IXFS:\$.job.hello"$'\n'; done
verdict "40 runs, in qemu's process" "$(vm "$cmds" $w/hello $w/x86run,ff8 | grep -c '^hello-ok')" 40
verdict "40 runs, as Linux processes" "$(vm "Set X86Run\$Linux 64"$'\n'"$cmds" $w/hello $w/x86run,ff8 | grep -c '^hello-ok')" 40

cmds=""; for i in $(seq 40); do cmds+="RMLoad IXFS:\$.job.X86Test"$'\n'"X86TestSum $i 2"$'\n'"RMKill X86Test"$'\n'; done
out=$(vm "$cmds" $w/X86Test,ffa)
verdict "40 module load/use/kill cycles" "$(grep -c '^[0-9][0-9]*$' <<< "$out")" 40
grep -q "Internal error\|abort on data" <<< "$out" && { echo "FAIL module cycles: an error in the output"; fails=$((fails+1)); }

out=$(vm $'RMLoad IXFS:$.job.X86Test\nSet X86Run$Linux 64\nIXFS:$.job.modtest\nRMKill X86Test' $w/X86Test,ffa $w/modtest $w/x86run,ff8)
verdict "a module called from a Linux process" "$(grep -c '^PASS' <<< "$out")" 1

cat > $w/swis.c <<'C'
#include <stdio.h>
#include <stdint.h>
#include <swis.h>
int main (void)
{
  uint32_t t = 0, t0 = 0;
  _swix (OS_ReadMonotonicTime, _OUT (0), &t0);
  volatile unsigned long x = 0;
  for (int i = 0; i < 3000000; i++)
    {
      _swix (OS_ReadMonotonicTime, _OUT (0), &t);
      for (int k = 0; k < 100; k++) x += k;
    }
  for (unsigned long i = 0; i < 1500000000ul; i++) x += i * 3;	/* and no SWIs for a while: the tick */
  _swix (OS_ReadMonotonicTime, _OUT (0), &t);
  printf ("swis-ok %u cs\n", t - t0);
  return 0;
}
C
$CC -m64 -O2 $w/swis.c -o $w/swis
verdict "3M SWIs then 1.5G loop (qemu's process)" "$(vm 'IXFS:$.job.swis' $w/swis $w/x86run,ff8 | grep -c '^swis-ok')" 1
verdict "300k-SWI version as a Linux process" "$(sed 's/3000000/300000/' $w/swis.c > $w/swis2.c; $CC -m64 -O2 $w/swis2.c -o $w/swis2; vm $'Set X86Run$Linux 64\nIXFS:$.job.swis2' $w/swis2 $w/x86run,ff8 | grep -c '^swis-ok')" 1
echo; [ $fails = 0 ] && echo "all stress tests passed" || { echo "$fails failed"; exit 1; }
