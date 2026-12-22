#!/bin/bash
# finish-usb.sh IMAGE OUT: the stick image from the built (and tested) x86-64 image. A copy; with DEV_TOOLS=0 the
# development login is taken out of it (no sshd at boot, root's password locked). riscos-install can turn sshd on.
set -euo pipefail
img=${1:?image} out=${2:?output}
cp --sparse=always "$img" "$out"
if [ "${DEV_TOOLS:-1}" = 0 ]; then
  fs="$out?offset=$(( (1 + 128) * 1048576 ))"     # the second partition (mkimage-x86_64.sh: START_MB + BOOT_MB)
  t=$(mktemp -d "$(dirname "$out")/finish.XXXXXX"); trap 'rm -rf "${t:?}"' EXIT
  debugfs -R "dump /etc/shadow $t/shadow" "$fs" >/dev/null 2>&1
  grep -q '^root:' "$t/shadow" || { echo "finish-usb: cannot read /etc/shadow in $out" >&2; exit 1; }
  sed -i 's/^root:[^:]*:/root:!:/' "$t/shadow"
  printf '%s\n' 'rm /etc/ssh/riscos-sshd' 'rm /etc/ssh/sshd_config.d/00-riscos-dev.conf' 'rm /etc/shadow' \
    "write $t/shadow /etc/shadow" 'sif /etc/shadow mode 0100640' 'sif /etc/shadow uid 0' 'sif /etc/shadow gid 42' |
    debugfs -w -f - "$fs" >/dev/null 2>&1
  debugfs -R 'stat /etc/ssh/riscos-sshd' "$fs" 2>&1 | grep -q 'not found' || { echo "finish-usb: the development login is still there" >&2; exit 1; }
  e2fsck -fn "$fs" >/dev/null || { echo "finish-usb: file system check failed" >&2; exit 1; }
  echo "finish-usb: development login removed"
fi
ls -lh "$out"
