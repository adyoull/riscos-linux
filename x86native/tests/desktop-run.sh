#!/bin/bash
# Boots a copy of the x86-64 image headless, with the real desktop, a shared folder, and RISC OS commands of yours
# run as the desktop starts (a Tasks file); waits until a file you name appears in the share, or the time is up.
# For tests of what only a desktop does (Wimp tasks). Nothing of the image is changed (it is copied).
#   tests/desktop-run.sh SHARE_DIR COMMANDS_FILE DONE_FILE [SECONDS]
#     SHARE_DIR      appears in RISC OS as HardDisc4.Host (so <IXFS$HardDisc4>.Host.name)
#     COMMANDS_FILE  RISC OS commands (Obey syntax), run first thing by the desktop's boot
#     DONE_FILE      a name in SHARE_DIR: the script stops when it exists (and gives it a moment to finish)
# Two things that cost a day: a RISC OS path separates directories with '.', so a file called obs.txt is the file txt in a
# directory obs (which isn't there): name files in COMMANDS_FILE without dots. And a program started from the desktop's boot
# starts a little later, as a task, so the commands file finishing says nothing: have the program create DONE_FILE itself.
# Environment: IMG (the image; default where make image-x86_64 puts it), QEMU (a qemu to put in the
# copy), X86RUN (a loader to put in the copy: default x86native/out/x86run,ff8), PORT (ssh on localhost: 2223),
# KEEP=1 (leave the copy and its console log, and print where). The copy is made in TESTTMP (tests/lib.sh), on the
# disk, and goes when the script ends, is interrupted or is killed.
set -uo pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
share=$1; cmds=$2; done_=$3; limit=${4:-150}
: "${X86RUN:=$HERE/out/x86run,ff8}" "${PORT:=2223}"
: "${OVMF:=/usr/share/OVMF/OVMF_CODE_4M.fd}" "${OVMF_VARS:=/usr/share/OVMF/OVMF_VARS_4M.fd}"
. "$HERE/tests/lib.sh"
mkwork desktop; need_space 2500
if [ -z "${IMG:-}" ]; then x86_image; IMG=$X86_IMG; fi
cp --sparse=always "$IMG" $w/os.img
O="$w/os.img?offset=$(( (1 + 128) * 1048576 ))"
e2fsck -fy "$O" >/dev/null 2>&1 || true
{ echo 'Create <IXFS$HardDisc4>.Host.desktop-started 0'; cat "$cmds"; } > $w/RunTest,feb
T='/riscos/HardDisc4/!Boot/Choices/Boot/Tasks/RunTest,feb'
{
  printf 'write %s %s\nsif %s mode 0100666\nsif %s uid 1000\nsif %s gid 1000\n' $w/RunTest,feb "$T" "$T" "$T" "$T"
  [ -f "$X86RUN" ] && printf 'rm /riscos/HardDisc4/!Boot/Library/x86run,ff8\nwrite %s /riscos/HardDisc4/!Boot/Library/x86run,ff8\nsif /riscos/HardDisc4/!Boot/Library/x86run,ff8 mode 0100755\n' "$X86RUN"
  [ -n "${QEMU:-}" ] && printf 'rm /opt/riscos/qemu-arm-riscos\nwrite %s /opt/riscos/qemu-arm-riscos\nsif /opt/riscos/qemu-arm-riscos mode 0100755\n' "$QEMU"
} | debugfs -w -f - "$O" >/dev/null 2>&1
chmod -R a+rwX "$share"
rm -f "$share/desktop-started" "$share/$done_"
for attempt in 1 2; do
  cp "$OVMF_VARS" $w/vars.fd
  timeout $((limit + 40)) qemu-system-x86_64 -enable-kvm -cpu host -smp 2 -m 2048 \
    -drive if=pflash,format=raw,readonly=on,file="$OVMF" -drive if=pflash,format=raw,file=$w/vars.fd \
    -drive if=none,id=hd0,format=raw,file=$w/os.img -device virtio-blk-pci,drive=hd0 \
    -device virtio-vga -audiodev none,id=snd0 -device intel-hda -device hda-duplex,audiodev=snd0 \
    -device qemu-xhci -device usb-kbd -device usb-tablet -device virtio-net-pci,netdev=net0 \
    -netdev user,id=net0,hostfwd=tcp:127.0.0.1:$PORT-:22 \
    -virtfs local,path="$share",mount_tag=hostshare,security_model=none,id=hs0 \
    -display none -serial file:$w/serial.log >/dev/null 2>&1 &
  vm=$!
  track_pid $vm
  # the desktop's boot runs the commands: it has started if desktop-started appears (a retry if it doesn't: the
  # first boot of a fresh copy sometimes starts no tasks)
  for i in $(seq 90); do [ -e "$share/desktop-started" ] && break; sleep 1; done
  [ -e "$share/desktop-started" ] && break
  kill $vm 2>/dev/null; wait $vm 2>/dev/null
  e2fsck -fy "$O" >/dev/null 2>&1 || true
done
for i in $(seq "$limit"); do [ -e "$share/$done_" ] && break; sleep 1; done
sleep 2
kill $vm 2>/dev/null; wait $vm 2>/dev/null
[ -e "$share/$done_" ]
