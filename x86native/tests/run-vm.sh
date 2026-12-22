#!/bin/bash
# Runs a RISC OS command line in the x86-64 image's VM (qemu-system-x86_64,
# KVM) with the image's test job mode, and prints what it wrote:
#   x86native/tests/run-vm.sh 'COMMAND' [FILE...]
# The FILEs go in the job disk (RISC OS: IXFS:$.job.NAME), then the command
# is run after the x86-64 run type is set. The job disk is a second disk
# (/dev/vdb): the image's init sees it, runs RISC OS headless under qemu
# with the guest at its own addresses (as in a normal boot), and powers off.
# Needs the image (make image-x86_64). The image is not changed and not copied: qemu runs it read-only with a
# temporary overlay (snapshot=on), which goes away with the VM.
#
# Environment: X86_IMG (the image), OVMF (firmware code), OVMF_VARS, TIMEOUT,
# HOST_SHARE (a host folder to share as HardDisc4.Host, as make run-x86_64), QEMU (a
# qemu-arm-riscos to run in place of the image's: a static build, copied to the job disk, which
# init uses if it finds /job/qemu; needs an image made after 20 Dec 2026), JOB_MB (the job disk's size).
#
# Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE).
set -euo pipefail
cmd=$1; shift
. "$(dirname "$0")/lib.sh"; x86_image
: "${OVMF:=/usr/share/OVMF/OVMF_CODE_4M.fd}" "${OVMF_VARS:=/usr/share/OVMF/OVMF_VARS_4M.fd}" "${TIMEOUT:=300}"
mkwork runvm; need_space 600
mkdir "$w/job"
for f in "$@"; do cp -rp "$f" "$w/job/"; done
echo qemu > "$w/job/mode"; echo "${JOB_TIMEOUT:-200}" > "$w/job/timeout"
cat > "$w/job/boot" <<BOOT
RMEnsure SharedUnixLibrary 0 RMLoad IXFS:\$.riscos.HardDisc4.TestBed.Modules.SharedULib
RMEnsure PThreadTicker 0 RMLoad IXFS:\$.riscos.HardDisc4.TestBed.Modules.PThrTicker
RMEnsure VFPSupport 0 RMLoad IXFS:\$.riscos.HardDisc4.TestBed.Modules.VFPSupport
RMEnsure ARMEABISupport 0 RMLoad IXFS:\$.riscos.HardDisc4.TestBed.Modules.ARMEABISupport
Set Alias\$@RunType_FE6 IXFS:\$.job.x86run %%*0
$cmd
Echo AFTER-COMMAND
BOOT
[ -n "${QEMU:-}" ] && { cp -p "$QEMU" "$w/job/qemu"; : "${JOB_MB:=160}"; }
truncate -s "${JOB_MB:-64}M" "$w/job.img"
mkfs.ext4 -q -F -d "$w/job" "$w/job.img"
cp "$OVMF_VARS" "$w/vars.fd"
timeout "$TIMEOUT" qemu-system-x86_64 -enable-kvm -cpu host -smp 2 -m 2048 \
  -drive if=pflash,format=raw,readonly=on,file="$OVMF" -drive if=pflash,format=raw,file="$w/vars.fd" \
  -drive if=none,id=hd0,format=raw,file="$X86_IMG",snapshot=on,file.locking=off -device virtio-blk-pci,drive=hd0 \
  -drive if=none,id=hd1,format=raw,file="$w/job.img" -device virtio-blk-pci,drive=hd1 \
  ${HOST_SHARE:+-virtfs local,path=$HOST_SHARE,mount_tag=hostshare,security_model=none,id=hs0} \
  -display none -serial null -net none || echo "(the VM did not finish in $TIMEOUT s)" >&2
for n in console result; do
  echo "== $n"; debugfs -R "cat /$n" "$w/job.img" 2>/dev/null || true
done
