#!/bin/bash
# mkconfig.sh TREE [OUTDIR]: x86_64_defconfig + fragment -> config.
# TREE is mainline Linux v7.2. Writes kernel/x86_64-7.2/config (a full
# .config with modules, as kernel/generic-7.2/config is).
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
tree=$(readlink -f "$1"); o=$(readlink -f "${2:-$tree/build-x86_64}")
mkdir -p "$o"
cd "$tree"
make O="$o" x86_64_defconfig >/dev/null
scripts/kconfig/merge_config.sh -m -O "$o" "$o/.config" "$here/fragment" >/dev/null
make O="$o" olddefconfig >/dev/null
# options asked for that did not stick (a dependency is missing)
bad=0
while read -r l; do
  case $l in CONFIG_*=*) n=${l%%=*}; grep -qxF "$l" "$o/.config" || { echo "not set as asked: $l (now: $(grep "^$n[= ]" "$o/.config" || echo absent))"; bad=1; } ;; esac
done < "$here/fragment"
# then the modules (Wi-Fi, USB Ethernet...), as for the other kernels
cp "$o/.config" "$o/base.config"
LC_ALL=C ARCH=x86_64 "$here/../../images/kernel-modules.sh" "$tree" "$o/base.config" -rolx64 "$o/mod" >/dev/null
cp "$o/mod/.config" "$here/config"
exit $bad
