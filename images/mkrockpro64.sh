#!/bin/bash
# The RockPro64 card image: the generic image with Debian's U-Boot for the
# RockPro64 (u-boot-rockchip, board rockpro64-rk3399) written at sector 64,
# as Debian's README.Debian says. The generic image's first partition starts
# at sector 32768 (16 MiB) and its MBR leaves sectors 1-32767 empty, so
# u-boot-rockchip.bin (to sector 18718 for 2025.01) fits without moving
# anything. U-Boot then boots the generic image's EFI/BOOT/BOOTAA64.EFI
# (the kernel's EFI stub) with its own device tree; the generic kernel has
# the RK3399's drivers (display, Ethernet, USB, PCIe/NVMe, SD/eMMC, sound).
#
#   mkrockpro64.sh GENERIC.img U-BOOT-ROCKCHIP.deb OUT.img
#
# U-Boot only from Debian's package (the firmware rule). The RK3399's boot
# ROM tries SPI flash first: a board with a boot loader in SPI flash uses
# that one, which must then boot the card by UEFI itself.
set -euo pipefail
gen=$1 deb=$2 out=$3
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
dpkg-deb -x "$deb" "$tmp"
ub="$tmp/usr/lib/u-boot/rockpro64-rk3399/u-boot-rockchip.bin"
[ -f "$ub" ] || { echo "mkrockpro64.sh: no rockpro64-rk3399/u-boot-rockchip.bin in $deb" >&2; exit 1; }
end=$((64 + ($(stat -c%s "$ub") + 511) / 512))
first=$(sfdisk -d "$gen" | awk -F'start= *' '/start=/{split($2,a,","); print a[1]; exit}')
[ "$end" -le "$first" ] || { echo "mkrockpro64.sh: U-Boot (to sector $end) overlaps the first partition ($first)" >&2; exit 1; }
python3 - "$gen" "$first" <<'P'
import sys
f = open(sys.argv[1], 'rb'); f.seek(64 * 512)
if any(f.read((int(sys.argv[2]) - 64) * 512)):
    sys.exit("mkrockpro64.sh: the image has data between sector 64 and its first partition")
P
cp --sparse=always "$gen" "$out"
dd if="$ub" of="$out" bs=512 seek=64 conv=notrunc,fsync status=none
echo "$out: U-Boot $(dpkg-deb -f "$deb" Version) at sectors 64-$((end - 1))"
