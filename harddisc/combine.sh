#!/bin/bash
# harddisc/combine.sh BASE OUT EXCLUDE LAYER...: a fuller hard disc in OUT, made from BASE (RISC OS Open's
# HardDisc4, as harddisc/fetch.sh sets it up) and the layers laid over it in order (riscos-recipes' disc layers:
# trees laid out as HardDisc4 is, filetypes as ",xxx" suffixes). The base always wins:
#  - an application (a "!" directory) comes from a layer only if no application of that name is already there,
#    anywhere; it then comes whole, at the layer's path;
#  - everything else is added only where nothing of that name is there already, file by file: that includes what is
#    in !Boot, !System, !Fonts and !Scrap, which hold what many packages share (modules, fonts) and are merged, not
#    taken whole;
#  - EXCLUDE lists what never comes from a layer, one a line: "!Name" (an application, wherever it is) or a path
#    relative to the disc (shell patterns allowed, "*" matching "/" too).
# OUT/../combine.log lists what was added and what was left out, and why.
#
# MIT licence (see LICENSE).
set -euo pipefail
[ $# -ge 3 ] || { echo "usage: harddisc/combine.sh BASE OUT EXCLUDE LAYER..." >&2; exit 1; }
base=$1 out=$2 excl=$3; shift 3
[ -d "$base/!Boot" ] || { echo "combine.sh: no HardDisc4 at $base (make harddisc)" >&2; exit 1; }
mkdir -p "$(dirname "$out")"
log=$(dirname "$out")/combine.log tmp=$out.tmp
rm -rf "$tmp"; cp -a "$base" "$tmp"
: > "$log"

pats=()
[ ! -f "$excl" ] || mapfile -t pats < <(grep -v '^[[:space:]]*\(#\|$\)' "$excl")
excluded() {   # relative-path name
  local p
  for p in "${pats[@]}"; do
    case $p in
      '!'*) [ "$2" = "$p" ] && return 0 ;;
      *) [[ $1 == $p ]] && return 0 ;;
    esac
  done
  return 1
}

# the shared directories, merged file by file (as find tests)
shared="-name !Boot -o -name !System -o -name !Fonts -o -name !Scrap"
set -f   # (so that $shared's "!" names are passed as they are)

# every application name already there (",xxx" never ends a directory's name)
declare -A have
while read -r n; do have[$n]=1; done < <(cd "$tmp" && find . -type d -name '!*' -printf '%f\n')

for layer in "$@"; do
  [ -d "$layer" ] || { echo "combine.sh: no layer $layer" >&2; exit 1; }
  echo "== $layer" >> "$log"
  # applications: the outermost "!" directories, looking inside the shared ones
  while IFS= read -r -d '' a; do
    rel=${a#./}; n=${rel##*/}
    if excluded "$rel" "$n"; then echo "excluded  $rel" >> "$log"
    elif [ -n "${have[$n]:-}" ]; then echo "kept base $rel (there is a $n already)" >> "$log"
    else
      mkdir -p "$tmp/$(dirname "$rel")"; cp -a "$layer/$rel" "$tmp/$rel"; have[$n]=1
      echo "added     $rel" >> "$log"
    fi
  done < <(cd "$layer" && find . -type d \( $shared \) -o -type d -name '!*' -print0 -prune)
  # everything else: files outside those applications
  while IFS= read -r -d '' f; do
    rel=${f#./}
    if excluded "$rel" "${rel##*/}"; then echo "excluded  $rel" >> "$log"
    elif [ -e "$tmp/$rel" ] || [ -L "$tmp/$rel" ]; then echo "kept base $rel" >> "$log"
    else mkdir -p "$tmp/$(dirname "$rel")"; cp -a "$layer/$rel" "$tmp/$rel"; echo "added     $rel" >> "$log"
    fi
  done < <(cd "$layer" && find . -type d -name '!*' ! \( $shared \) -prune -o \( -type f -o -type l \) -print0)
done

rm -rf "$out"; mv "$tmp" "$out"
echo "combine.sh: $out ($(grep -c '^added' "$log") added, $(grep -c '^kept base' "$log") kept from the base, $(grep -c '^excluded' "$log") excluded; $log)" >&2
