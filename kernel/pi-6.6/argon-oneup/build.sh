#!/bin/sh
# build.sh KERNEL_SRC KERNEL_BUILD MODULES_ROOT
# Builds oneUpPower.ko against a built Pi kernel and puts it in
# MODULES_ROOT/lib/modules/RELEASE/extra, then runs depmod there. Run it
# after every Pi kernel build, before packaging riscos-kernel-pi: it is
# built out of tree, and riscos-kernel-pi 6.6.78-17 to -20 went out without
# it (the Argon ONE UP's battery icon disappeared; 6.6.78-20.1 put it back).
set -e
src=$1 build=$2 root=$3
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
cp "$here/oneUpPower.c" "$work/"
echo 'obj-m += oneUpPower.o' > "$work/Makefile"
make -s ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- -C "$src" O="$build" M="$work" modules
aarch64-linux-gnu-strip --strip-debug "$work/oneUpPower.ko"
rel=$(cat "$build/include/config/kernel.release")
mkdir -p "$root/lib/modules/$rel/extra"
cp "$work/oneUpPower.ko" "$root/lib/modules/$rel/extra/"
depmod -b "$root" "$rel"
rm -rf "$work"
echo "oneUpPower.ko for $rel in $root/lib/modules/$rel/extra"
