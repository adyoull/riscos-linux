#!/bin/bash
# Says what the x86-64 build and its tests leave on the disk, and with --do removes it.
#   x86native/clean.sh [--do] [tests] [image] [qemu] [openttd] [toolchain] [all]
# Without --do nothing is removed: each kind is listed with its size. With no kind: tests, image, qemu.
#   tests      the test scripts' temporary directories (out/x86_64/test-tmp, or TESTTMP)
#   image      what the image build left in its work directory (WORK; out/x86_64/build): the intermediates
#              and the downloads, but not the image itself (`image-all` removes that too)
#   qemu       qemu's unpacked and built sources (qemu/work: `qemu/build.sh` makes them again; the binary stays in out/bin)
#   openttd    OpenTTD's and SDL's build trees (x86native/ports/openttd/work: its downloads are kept)
#   toolchain  the compiler's build trees (riscos-crossdev/toolchain/work-x86_64: GCC, binutils; not UnixLib's, which
#              the patch series is made in). The installed toolchain (env-x86_64) is not touched; to build GCC again
#              takes about an hour.
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
TOP=$(cd "$HERE/.." && pwd)
RCD=${RCD_DIR:-$HOME/riscos/riscos-crossdev}
: "${TESTTMP:=$TOP/out/x86_64/test-tmp}"
: "${WORK:=$TOP/out/x86_64/build}"
do_it=0; kinds=()
for a in "$@"; do case $a in --do) do_it=1;; *) kinds+=("$a");; esac; done
[ ${#kinds[@]} = 0 ] && kinds=(tests image qemu)
[[ " ${kinds[*]} " == *" all "* ]] && kinds=(tests image qemu openttd toolchain)   # (not the image itself: image-all)
total=0
declare -A seen
size_of() { du -sk -- "$1" 2>/dev/null | cut -f1; }
remove() {   # path...: each is listed; removed with --do. Only paths under a directory we know.
  local p k
  for p in "$@"; do
    [ -e "$p" ] || continue
    [ -n "${seen[$p]:-}" ] && continue
    seen[$p]=1
    case $p in "$HOME"/*|/tmp/riscos-*) ;; *) echo "  (not touching $p)"; continue;; esac
    k=$(size_of "$p"); total=$((total + k))
    printf '  %7s MB  %s\n' $((k / 1024)) "$p"
    [ $do_it = 1 ] && rm -rf -- "$p"
  done
}
for kind in "${kinds[@]}"; do
  echo "$kind:"
  case $kind in
    tests) remove "$TESTTMP"/* ;;
    image) remove "$WORK/stage" "$WORK/modstage" "$WORK/boot" "$WORK/risc3d" "$WORK/root" "$WORK/root.ext4" "$WORK/boot.img" \
                  "$WORK/unshare.err" "$WORK/debian/amd64" "$WORK/aptcache" "$WORK/grubout" ;;
    image-all) remove "$WORK" /tmp/riscos-x86_64-build ;;
    qemu) remove "$TOP/qemu/work" ;;
    openttd) w=$TOP/x86native/ports/openttd/work
             remove "$w"/openttd-* "$w"/deps-* "$w"/orig-* "$w"/app-* "$w"/run-* "$w"/*.log ;;
    toolchain) w=$RCD/toolchain/work-x86_64
               remove "$w"/gcc-16.2.0 "$w"/gcc-build "$w"/binutils-2.45.1 "$w"/binutils-build "$w"/*.log ;;
    *) echo "  unknown kind '$kind'" >&2; exit 1;;
  esac
done
if [ $do_it = 1 ]; then echo "removed about $((total / 1024)) MB"; else echo "would remove about $((total / 1024)) MB (nothing removed: add --do)"; fi
