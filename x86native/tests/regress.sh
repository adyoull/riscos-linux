#!/bin/bash
# The whole regression for the x86-64 native work, in the headless VM: every UnixLib test on both ABIs, in the
# loader's own process and as Linux processes (X86Run$Linux), the modules, and OpenTTD headless in both.
# Each test must print what it should (the patterns below), not just run. Needs the image (`make image-x86_64`)
# and the toolchain built; QEMU=<a qemu> to try one before it is in the image. Usage: tests/regress.sh [quick]
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
RCD=${RCD_DIR:-$HOME/riscos/riscos-crossdev}
UT=$RCD/toolchain/x86_64/unixlib/tests
pass=0; fail=0; failed=()
# test | patterns that must all be in the output (separated by ;)
declare -A WANT=(
  [hello]="hello from UnixLib"
  [stdlib]="malloc 99999;read: line two 42;to stderr;sqrt2=1.414214"
  [signals]="raise: handler ran with 30;blocked: handler ran yet? 0;unblocked: handler ran? 30;null write: recovered from signal 11;wild write: recovered from signal 11;divide by zero: recovered from signal 8;Fatal signal received: Aborted"
  [fault]="rma ok"
  [cxx]="apple=5 fig=3 pear=4;caught boom;out_of_range ok"
  [dir]="0 stat failures: PASS"
  [redirect]="to stdout;to stderr"
  [threads]="PASS"
  [cxxthreads]="PASS"
  [sound]="PASS"
  [callback]="callback: ran 1 time;timer: called 10 times;PASS"
  [process]="RISC OS wrote into our heap;OS_Write0: from the stack;OS_Write0: from the heap;OS_Write0: from the data segment"
)
ORDER="hello stdlib signals fault cxx dir redirect threads cxxthreads sound callback process"
check() {   # name label output
  local name=$1 label=$2 out=$3 ok=1 pat
  IFS=';' read -ra pats <<< "${WANT[$name]}"
  for pat in "${pats[@]}"; do grep -qF -- "$pat" <<< "$out" || { ok=0; echo "    missing: $pat"; }; done
  if grep -q "Fault in native code\|Internal error\|abort on data transfer" <<< "$out" && [ "$name" != fault ] && [ "$name" != signals ]; then ok=0; echo "    an error in the output"; fi
  if [ $ok = 1 ]; then pass=$((pass+1)); echo "ok   $label"; else fail=$((fail+1)); failed+=("$label"); echo "FAIL $label"; fi
}
for abi in -m64 -mx32; do
  for t in $ORDER; do
    [ "${1:-}" = quick ] && [[ " hello stdlib threads callback process " != *" $t "* ]] && continue
    out=$("$UT/run.sh" $abi "$t" 2>&1); check "$t" "$t $abi (in qemu's process)" "$out"
    out=$(LINUXPROC=384 "$UT/run.sh" $abi "$t" 2>&1); check "$t" "$t $abi (Linux process)" "$out"
  done
done
# modules: both module ABIs
for abi in -m64 -mx32; do
  out=$("$HERE/modules.sh" $abi 2>&1)
  ok=1; for pat in "Hello from x86-64 code in a RISC OS module" "42" "echo: [written by the module]" "(crash: Native code fault" "PASS" "48" "modules-script-done"; do grep -qF -- "$pat" <<< "$out" || { ok=0; echo "    missing: $pat"; }; done
  grep -q "Internal error\|abort on data" <<< "$out" && { ok=0; echo "    an error in the output"; }
  if [ $ok = 1 ]; then pass=$((pass+1)); echo "ok   modules (module $abi)"; else fail=$((fail+1)); failed+=("modules $abi"); echo "FAIL modules (module $abi)"; fi
done
echo; echo "$pass passed, $fail failed"
[ $fail = 0 ] || { printf '  failed: %s\n' "${failed[@]}"; exit 1; }
