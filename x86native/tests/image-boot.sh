#!/bin/bash
# Boots an image the way a machine would, and checks that it comes up: the firmware (UEFI: OVMF, or BIOS: SeaBIOS), a
# USB stick or a SATA disk, and then asks it, over ssh, what is running. Nothing is written to the image (qemu runs it with a
# temporary overlay) unless WRITE=1.
#   tests/image-boot.sh IMAGE [uefi|bios] [usb|sata|nvme] [EXTRA_DISK_IMAGE] [-- COMMAND...]
# An EXTRA_DISK_IMAGE is attached as a second disk (an NVMe one: what the installer test installs to), written to.
# COMMAND is run in the booted system, over ssh, after the checks (its output is printed).
# The system must be a development image (DEV_TOOLS: sshd, root/riscos; ssh_port 2224 on localhost).
# Environment: SECBOOT=1 (UEFI with Secure Boot on, Microsoft keys enrolled; the output says if Linux sees it), NOSSH=1 (an image without the development login: judged from the console), PORT (2224), WAIT (seconds to wait for it to come up: 240), KEEP=1, SSH_KEY (a private key: log in
# as root with it, instead of the development image's password).
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
. "$HERE/lib.sh"
img=${1:?usage: image-boot.sh IMAGE [uefi|bios] [usb|sata|nvme] [EXTRA_DISK] [-- COMMAND...]}; shift
fw=uefi; media=usb; extra=
[ "${1:-}" = uefi ] || [ "${1:-}" = bios ] && { fw=$1; shift; }
[ "${1:-}" = usb ] || [ "${1:-}" = sata ] || [ "${1:-}" = nvme ] && { media=$1; shift; }
[ -n "${1:-}" ] && [ "$1" != -- ] && { extra=$1; shift; }
[ "${1:-}" = -- ] && shift
cmd=("$@")
: "${PORT:=2224}" "${WAIT:=240}"
: "${OVMF:=/usr/share/OVMF/OVMF_CODE_4M.fd}" "${OVMF_VARS:=/usr/share/OVMF/OVMF_VARS_4M.fd}"
mkwork imgboot; need_space 300
snap=snapshot=on; [ -n "${WRITE:-}" ] && snap=snapshot=off

q=(qemu-system-x86_64 -enable-kvm -cpu host -smp 2 -m 2048 -display none -serial "file:$w/serial.log"
   -netdev "user,id=n0,hostfwd=tcp:127.0.0.1:$PORT-:22" -device virtio-net-pci,netdev=n0
   -device virtio-vga -device qemu-xhci -device usb-kbd -device usb-tablet
   -audiodev none,id=a0 -device intel-hda -device hda-duplex,audiodev=a0)
if [ $fw = uefi ]; then
  if [ -n "${SECBOOT:-}" ]; then      # Secure Boot on, with Microsoft's keys enrolled (what a PC from the shop has)
    OVMF=/usr/share/OVMF/OVMF_CODE_4M.secboot.fd; OVMF_VARS=/usr/share/OVMF/OVMF_VARS_4M.ms.fd
    q+=(-machine q35,smm=on -global driver=cfi.pflash01,property=secure,value=on)
  fi
  cp "$OVMF_VARS" "$w/vars.fd"
  q+=(-drive "if=pflash,format=raw,readonly=on,file=$OVMF" -drive "if=pflash,format=raw,file=$w/vars.fd")
fi
q+=(-drive "if=none,id=boot,format=raw,file=$img,$snap,file.locking=off")
case $media in
  usb) q+=(-device usb-storage,drive=boot,bootindex=1);;
  sata) q+=(-device ahci,id=ahci -device ide-hd,drive=boot,bus=ahci.0,bootindex=1);;
  nvme) q+=(-device nvme,drive=boot,serial=boot0,bootindex=1);;
esac
[ -n "$extra" ] && q+=(-drive "if=none,id=extra,format=raw,file=$extra,file.locking=off" -device nvme,drive=extra,serial=extra0)
echo "booting $(basename "$img"): $fw firmware, $media${extra:+, with $(basename "$extra") as a second disk}"
"${q[@]}" >/dev/null 2>&1 &
vm=$!
track_pid $vm

# ssh with the development image's password (no sshpass here: ssh asks a helper)
printf '#!/bin/sh\necho riscos\n' > "$w/askpass"; chmod +x "$w/askpass"
sshc() {
  if [ -n "${SSH_KEY:-}" ]; then      # (an installed system: root with a key)
    ssh -i "$SSH_KEY" -o IdentitiesOnly=yes -o BatchMode=yes -o ConnectTimeout=4 -o StrictHostKeyChecking=no \
      -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -p "$PORT" root@127.0.0.1 "$@"
  else
    DISPLAY= SSH_ASKPASS="$w/askpass" SSH_ASKPASS_REQUIRE=force ssh -o ConnectTimeout=4 -o StrictHostKeyChecking=no \
      -o UserKnownHostsFile=/dev/null -o PubkeyAuthentication=no -o LogLevel=ERROR -p "$PORT" root@127.0.0.1 "$@"
  fi
}
if [ -n "${NOSSH:-}" ]; then
  # an image without the development login (DEV_TOOLS=0): there is no ssh to ask, so the console says
  start=$SECONDS
  while [ $((SECONDS - start)) -lt "$WAIT" ] && ! strings "$w/serial.log" | grep -q "Starting RISC OS"; do sleep 2; done
  sleep 15
  log=$(strings "$w/serial.log")
  echo "$log" | grep -E "initramfs: root is|Network:|Starting RISC OS|sshd" | sed 's/^/    /'
  if grep -q "Starting RISC OS" <<< "$log"; then echo "ok   booted to the point where RISC OS starts (UEFI/BIOS: $fw, $media)"; else echo "FAIL: RISC OS did not start"; echo "$log" | tail -8; exit 1; fi
  if grep -q "sshd: started" <<< "$log"; then echo "FAIL: sshd is running in an image without it"; exit 1; else echo "ok   no sshd"; fi
  echo "image boot test passed (console only)"; exit 0
fi
up=0
start=$SECONDS
while [ $((SECONDS - start)) -lt "$WAIT" ]; do
  kill -0 $vm 2>/dev/null || { echo "FAIL: the VM stopped"; break; }
  if sshc true 2>/dev/null; then up=1; break; fi
  sleep 1
done
i=$((SECONDS - start))
fails=0
check() { if [ "$2" = ok ]; then echo "ok   $1"; else echo "FAIL $1: $2"; fails=$((fails+1)); fi; }
if [ $up = 0 ]; then
  echo "FAIL: no ssh after $WAIT s; the console's end:"; tail -c 1500 "$w/serial.log" | strings | tail -12
  exit 1
fi
echo "up after $i s"
sleep 25   # (RISC OS starts after the network and sshd)
out=$(sshc 'uname -r; ps -eo comm | sort | uniq -c | grep -E " (rol-fb|qemu-arm-riscos|rol-modd|rol-netd|rol-cmd)$"; ls /dev/dri 2>/dev/null | tr "\n" " "; echo; findmnt -n -o SOURCE,FSTYPE /; echo "firmware: $([ -d /sys/firmware/efi ] && echo uefi || echo bios)"; cat /proc/cmdline')
echo "$out" | sed 's/^/    /'
rel=$(echo "$out" | head -1)
case $rel in *deb*) check "the Debian kernel ($rel)" ok;; *) check "kernel" "not a Debian kernel: $rel";; esac
for p in rol-fb qemu-arm-riscos rol-modd rol-netd; do grep -q " $p\$" <<< "$out" && check "$p is running" ok || check "$p is running" "no"; done
if [ -n "${SECBOOT:-}" ]; then
  sb=$(sshc 'dmesg | grep -iE "secure boot|lockdown" | head -3')
  echo "$sb" | sed 's/^/    /'
  grep -qi "secure boot enabled" <<< "$sb" && check "Secure Boot is on, as Linux sees it" ok || check "Secure Boot is on" "Linux doesn't say so"
fi
grep -q "firmware: $fw" <<< "$out" && check "booted by $fw firmware" ok || check "booted by $fw firmware" "no"
if [ ${#cmd[@]} -gt 0 ]; then echo "--- ${cmd[*]}"; sshc "${cmd[*]}"; fi
[ $fails = 0 ] && echo "image boot test passed" || { echo "$fails failed"; exit 1; }
