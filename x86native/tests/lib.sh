# Shared by the test scripts (. "$(dirname "$0")/lib.sh"): where temporary files go, and that they go away.
#
#   TESTTMP     where the tests' temporary directories are made (default out/x86_64/test-tmp in riscos-linux). It is on the disk,
#               not /tmp, which is RAM here: a test VM's copy of the image is more than a gigabyte.
#   mkwork TAG  sets $w, a new directory in TESTTMP, and TMPDIR to it (so what qemu and mktemp make goes there
#               too). It is removed when the script ends, is interrupted or is killed; KEEP=1 keeps it (and says so).
#               Directories left by a script that was killed with SIGKILL are removed (after 6 hours) by the next one.
#   track_pid P a process (a VM) to stop when the script ends
#   need_space MB   stops the script if the disk holding TESTTMP has less than MB free
#   x86_image       sets X86_IMG, the image to test (X86_IMG if set; else where `make image-x86_64` puts it)
: "${TESTTMP:=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)/out/x86_64/test-tmp}"
mkdir -p "$TESTTMP"
_tracked=()
track_pid() { _tracked+=("$1"); }
_cleanup() {
  local p
  for p in "${_tracked[@]:-}"; do [ -n "$p" ] && kill "$p" 2>/dev/null; done
  if [ -n "${w:-}" ] && [ -d "$w" ]; then
    if [ -n "${KEEP:-}" ]; then echo "kept: $w" >&2; else rm -rf -- "$w"; fi
  fi
}
reap_stale() { find "$TESTTMP" -mindepth 1 -maxdepth 1 -mmin +360 -exec rm -rf -- {} + 2>/dev/null || true; }
mkwork() {
  reap_stale
  w=$(mktemp -d -p "$TESTTMP" "${1:-test}.XXXXXX")
  export TMPDIR=$w
  trap _cleanup EXIT
  trap 'exit 130' INT
  trap 'exit 143' TERM HUP
}
need_space() {
  local avail
  avail=$(df -Pm "$TESTTMP" | awk 'NR==2 {print $4}')
  [ "${avail:-0}" -ge "$1" ] || { echo "not enough disk in $TESTTMP: ${avail:-?} MB free, $1 needed" >&2; exit 1; }
}
x86_image() {
  local new=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)/out/x86_64/build/riscos-x86_64.img
  if [ -z "${X86_IMG:-}" ]; then
    X86_IMG=$new
  fi
  [ -f "$X86_IMG" ] || { echo "no image at $X86_IMG (make image-x86_64)" >&2; exit 1; }
}
