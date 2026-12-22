#!/bin/bash
# Starts a benchmark window in the desktop of the x86-64 image's VM, clicks Go
# (through QEMU's monitor: the VM's own mouse, not yours) and saves screenshots
# of the VM's screen before and after:
#   x86native/tests/gui-vm.sh arm|x86 OUT-PREFIX
# The applications (x86native/out/!BenchARM or !BenchX86) are put in HardDisc4.x86demo
# on a copy of the image, beside the loader (x86run), as they are in the shared folder.
# Environment: X86_IMG, OVMF, OVMF_VARS, WAIT (seconds to the desktop, 100),
# RUNWAIT (seconds the run gets after the click, 100), GOX GOY (the button, in
# the monitor's 0-32767 units). AUTORUN=1: no click, the program presses Go itself
# (Bench$AutoRun), for when the monitor's mouse doesn't reach RISC OS. LINUXPROC=MB: the program runs as a Linux process
# of its own (X86Run$Linux, the proxy mode) with that heap.
#
# Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE).
set -euo pipefail
which=$1; pre=$2
here=$(cd "$(dirname "$0")/.." && pwd)
. "$(dirname "$0")/lib.sh"; x86_image
: "${OVMF:=/usr/share/OVMF/OVMF_CODE_4M.fd}" "${OVMF_VARS:=/usr/share/OVMF/OVMF_VARS_4M.fd}"
: "${WAIT:=100}" "${RUNWAIT:=100}" "${GOX:=1500}" "${GOY:=12900}"
mkwork vmshot; need_space 2500
cp --sparse=always "$X86_IMG" "$w/os.img"; cp "$OVMF_VARS" "$w/vars.fd"
off=$(( (1 + 128) * 1048576 ))
# the copy of the image may have been left dirty (a VM closed in a hurry): replay its journal first
e2fsck -fy "$w/os.img?offset=$off" >/dev/null 2>&1 || true
# the image's own run type for x86-64 programs points at HardDisc4.x86native: use the test's own loader
echo "rm /riscos/HardDisc4/!Boot/Choices/Boot/Tasks/x86native,feb" | debugfs -w -f - "$w/os.img?offset=$off" >/dev/null 2>&1 || true
d=/riscos/HardDisc4/x86demo
{
  echo "mkdir $d"
  echo "write $here/out/x86run,ff8 $d/x86run,ff8"; echo "sif $d/x86run,ff8 mode 0100644"
  case $which in
    arm)
      app='!BenchARM'
      echo "mkdir $d/$app"
      echo "write $here/out/$app/!Run,feb $d/$app/!Run,feb"
      echo "write $here/out/$app/!RunImage,ff8 $d/$app/!RunImage,ff8" ;;
    x86)
      app='!BenchX86'
      echo "mkdir $d/$app"
      echo "write $here/out/$app/!Run,feb $d/$app/!Run,feb"
      echo "write $here/out/$app/!RunImage $d/$app/!RunImage"; echo "sif $d/$app/!RunImage mode 0100755" ;;
    *) echo "arm or x86" >&2; exit 1 ;;
  esac
  {
    [ -z "${AUTORUN:-}" ] || echo "Set Bench\$AutoRun 1"
    [ -z "${LINUXPROC:-}" ] || echo "Set X86Run\$Linux $LINUXPROC"
    echo "Filer_Run IXFS:\$.riscos.HardDisc4.x86demo.$app"
  } > "$w/task"
  echo "write $w/task /riscos/HardDisc4/!Boot/Choices/Boot/Tasks/guitest,feb"
} > "$w/cmds"
debugfs -w -f "$w/cmds" "$w/os.img?offset=$off" > "$w/debugfs.log" 2>&1
if grep -qiE "not found|No such|error" "$w/debugfs.log"; then cat "$w/debugfs.log" >&2; echo "gui-vm: putting the files in the image failed" >&2; exit 1; fi
[ -z "${DRY:-}" ] || { cat "$w/debugfs.log"; exit 0; }
sock=$w/mon.sock
qemu-system-x86_64 -enable-kvm -cpu host -smp 2 -m 2048 \
  -drive if=pflash,format=raw,readonly=on,file="$OVMF" -drive if=pflash,format=raw,file="$w/vars.fd" \
  -drive if=none,id=hd0,format=raw,file="$w/os.img" -device virtio-blk-pci,drive=hd0 \
  -device virtio-vga -device qemu-xhci -device usb-kbd -device usb-tablet \
  -nic user,model=virtio-net-pci -display none -serial null -monitor unix:"$sock",server,nowait &
q=$!
mon () { echo "$1" | nc -U -q1 "$sock" >/dev/null; }
shot () { mon "screendump $w/$1.ppm"; sleep 1; python3 -c "
from PIL import Image
Image.open('$w/$1.ppm').save('$2')"; }
sleep "$WAIT"
shot a "$pre-before.png"
mon "mouse_move $((GOX - 200)) $((GOY - 200))"; sleep 1
mon "mouse_move $GOX $GOY"; sleep 1
mon "mouse_button 1"; sleep 0.5; mon "mouse_button 0"
sleep 3
shot b "$pre-running.png"
sleep "$RUNWAIT"
shot c "$pre-after.png"
mon quit || true
wait $q || true
echo "$pre-before.png $pre-running.png $pre-after.png"
