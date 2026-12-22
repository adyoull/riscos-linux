#!/bin/bash
# The Debian-kernel image, on every combination of firmware (BIOS, UEFI) and the kind of disk a machine boots from (USB, SATA,
# NVMe), then the installer end to end (tests/install-test.sh). Needs the development image: `make image-x86_64`
# (out/x86_64/build/riscos-x86_64.img). About 10 minutes. Usage: tests/images.sh [IMAGE]
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
img=${1:-$HERE/../../out/x86_64/build/riscos-x86_64.img}
fails=0
for combo in "uefi usb" "bios usb" "uefi sata" "bios sata" "uefi nvme" "bios nvme"; do
  if out=$(WAIT=${WAIT:-180} "$HERE/image-boot.sh" "$img" $combo 2>&1) && grep -q "image boot test passed" <<< "$out"; then echo "ok   boot: $combo"
  else echo "FAIL boot: $combo"; echo "$out" | grep -E "FAIL|no ssh" | sed 's/^/     /'; fails=$((fails+1)); fi
done
if "$HERE/install-test.sh" "$img" > /tmp/install-test.$$.log 2>&1; then echo "ok   installer (live -> NVMe disk -> boots under UEFI and BIOS)"; else echo "FAIL installer"; tail -15 /tmp/install-test.$$.log | sed 's/^/     /'; fails=$((fails+1)); fi
rm -f /tmp/install-test.$$.log
[ $fails = 0 ] && echo "image tests passed" || { echo "$fails failed"; exit 1; }
