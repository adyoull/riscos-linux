#!/bin/bash
# Starts x86-64 programs in the desktop of the x86-64 image's VM and saves a
# screenshot of the VM's own screen (QEMU's monitor, not your display):
#   x86native/tests/desktop-vm.sh OUT.png PROGRAM...
# The programs are put in HardDisc4.x86demo on a copy of the image, with the
# loader (out/x86run,ff8) and the run type for &FE6 set in the boot's Tasks.
# Environment: X86_IMG, OVMF, OVMF_VARS, WAIT (seconds before the shot, 110),
# HOST_SHARE (a host folder shared as HardDisc4.Host).
#
# Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE).
set -euo pipefail
png=$1; shift
here=$(cd "$(dirname "$0")/.." && pwd)
. "$(dirname "$0")/lib.sh"; x86_image
: "${OVMF:=/usr/share/OVMF/OVMF_CODE_4M.fd}" "${OVMF_VARS:=/usr/share/OVMF/OVMF_VARS_4M.fd}" "${WAIT:=110}"
mkwork vmshot; need_space 2500
cp --sparse=always "$X86_IMG" "$w/os.img"; cp "$OVMF_VARS" "$w/vars.fd"
off=$(( (1 + 128) * 1048576 ))   # the root partition (START_MB + BOOT_MB)
d=/riscos/HardDisc4/x86demo
{
  echo "mkdir $d"
  echo "write $here/out/x86run,ff8 $d/x86run,ff8"; echo "sif $d/x86run,ff8 mode 0100644"
  for p in "$@"; do
    echo "write $p $d/$(basename "$p")"; echo "sif $d/$(basename "$p") mode 0100755"
  done
  {
    echo 'Set Alias$@RunType_FE6 IXFS:$.riscos.HardDisc4.x86demo.x86run %%*0'
    for p in "$@"; do echo "Filer_Run IXFS:\$.riscos.HardDisc4.x86demo.$(basename "$p")"; done
  } > "$w/tasks"
  echo "write $w/tasks /riscos/HardDisc4/!Boot/Choices/Boot/Tasks/x86demo,feb"
} > "$w/cmds"
debugfs -w -f "$w/cmds" "$w/os.img?offset=$off" >/dev/null
sock=$w/mon.sock
qemu-system-x86_64 -enable-kvm -cpu host -smp 2 -m 2048 \
  -drive if=pflash,format=raw,readonly=on,file="$OVMF" -drive if=pflash,format=raw,file="$w/vars.fd" \
  -drive if=none,id=hd0,format=raw,file="$w/os.img" -device virtio-blk-pci,drive=hd0 \
  -device virtio-vga -device qemu-xhci -device usb-kbd -device usb-tablet -net none \
  ${HOST_SHARE:+-virtfs local,path=$HOST_SHARE,mount_tag=hostshare,security_model=none,id=hs0} \
  -nic user,model=virtio-net-pci -display none -serial null -monitor unix:"$sock",server,nowait &
q=$!
sleep "$WAIT"
echo "screendump $w/shot.ppm" | nc -U -q1 "$sock" >/dev/null
sleep 1
echo quit | nc -U -q1 "$sock" >/dev/null || true
wait $q || true
python3 -c "
from PIL import Image
Image.open('$w/shot.ppm').save('$png')"
echo "$png"
