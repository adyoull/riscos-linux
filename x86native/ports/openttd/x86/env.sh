# Settings for the x86-64 build of the OpenTTD port (sourced). Everything it makes is in ../work.
# The upstream port is fetched (fetch-upstream.sh) and used as it is; our changes are in this directory.
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
PORT=$(cd "$HERE/.." && pwd)
: "${X86_TOOLCHAIN:=$HOME/riscos/riscos-crossdev/toolchain/env-x86_64}"
: "${ABI:=-m64}"                              # -m64 (the target) or -mx32
case $ABI in -m64) ABIDIR=m64;; -mx32) ABIDIR=x32;; *) echo "ABI?" >&2; exit 1;; esac
: "${WORK:=$PORT/work}"
: "${UP:=$WORK/upstream}"        # adyoull/riscos-openttd at the commit in UPSTREAM (fetch-upstream.sh)
: "${DL:=$WORK/dl}"
: "${STAGE:=$WORK/stage-$ABIDIR}"
: "${JOBS:=$(nproc)}"
T=x86_64-unknown-riscos
CROSS=$X86_TOOLCHAIN/bin/$T-
export PATH=$X86_TOOLCHAIN/bin:$PATH
LIB_CFLAGS="-O2 $ABI -ffile-prefix-map=$WORK=work"
export HERE PORT UP X86_TOOLCHAIN ABI ABIDIR WORK DL STAGE JOBS T CROSS LIB_CFLAGS

# fetch FILE: from $UP/build/SOURCES, or ours (x86/SOURCES); checked, in $DL. Prints the path.
fetch() {
  local f=$1 sum url line
  line=$(awk -v f="$f" '$1 == f' "$HERE/SOURCES" "$UP/build/SOURCES" | head -1)
  [ -n "$line" ] || { echo "no $f in SOURCES" >&2; return 1; }
  read -r _ sum url <<<"$line"
  mkdir -p "$DL"
  if [ ! -f "$DL/$f" ]; then
    echo "downloading $url" >&2
    curl -fsSL --retry 3 "$url" -o "$DL/$f.part" || { rm -f "$DL/$f.part"; return 1; }
    mv "$DL/$f.part" "$DL/$f"
  fi
  echo "$sum  $DL/$f" | sha256sum -c --quiet - >&2 || { echo "$f: sha256 mismatch" >&2; return 1; }
  echo "$DL/$f"
}
