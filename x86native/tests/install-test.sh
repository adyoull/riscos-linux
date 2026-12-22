#!/bin/bash
# The installer, end to end, in VMs: the live image (UEFI, from a "USB stick") with a blank NVMe disk; riscos-install run
# on it, over ssh, with a key; then the installed disk, alone, booted by BIOS firmware and by UEFI, and logged in to
# with the key. Needs the image with the development login (make image-x86_64).
#   tests/install-test.sh [IMAGE]
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
. "$HERE/lib.sh"
img=${1:-$HERE/../../out/x86_64/build/riscos-x86_64.img}
[ -f "$img" ] || { echo "no image $img" >&2; exit 1; }
mkwork installtest; need_space 6000
ssh-keygen -q -t ed25519 -N '' -f "$w/key"
truncate -s 8G "$w/target.img"
pub=$(cat "$w/key.pub")
fails=0
echo "== install, from the live image"
out=$("$HERE/image-boot.sh" "$img" uefi usb "$w/target.img" -- "riscos-install --disk /dev/nvme0n1 --hostname installtest --ssh yes --ssh-key '$pub' --yes 2>&1 | tail -25; echo rc=\${PIPESTATUS[0]}")
echo "$out" | tail -32
grep -q "rc=0" <<< "$out" && grep -q "Done: /dev/nvme0n1" <<< "$out" || { echo "FAIL: the installer did not finish"; exit 1; }
for fw in uefi bios; do
  echo "== the installed disk alone, $fw firmware, as an NVMe disk"
  out=$(SSH_KEY="$w/key" "$HERE/image-boot.sh" "$w/target.img" $fw nvme -- 'cat /etc/hostname; findmnt -n -o SOURCE,FSTYPE,LABEL /; lsblk -no NAME,SIZE,FSTYPE,LABEL | head -8; ls /boot/efi/EFI/BOOT 2>/dev/null' 2>&1)
  echo "$out" | grep -v "^    "
  grep -q "image boot test passed" <<< "$out" || fails=$((fails+1))
  grep -q "^installtest$" <<< "$out" || { echo "FAIL: not the installed hostname"; fails=$((fails+1)); }
done
[ $fails = 0 ] && echo "install test passed" || { echo "install test: $fails failed"; exit 1; }
