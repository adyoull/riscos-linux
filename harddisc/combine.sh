#!/bin/bash
# harddisc/combine.sh BASE OUT EXCLUDE LAYER...: a fuller hard disc in OUT, made from BASE (RISC OS Open's
# HardDisc4, as harddisc/fetch.sh sets it up) and the layers laid over it in order (riscos-recipes' disc layers:
# trees laid out as HardDisc4 is, filetypes as ",xxx" suffixes). The base always wins:
#  - an application (a "!" directory) comes from a layer only if no application of that name is already there,
#    anywhere; it then comes whole, at the layer's path (in Documents, Programming and Sources, where they are
#    examples, only if nothing is at that path);
#  - everything else is added only where nothing of that name is there already, file by file: that includes what is
#    in !Boot, !System, !Fonts and !Scrap, which hold what many packages share (modules, fonts) and are merged, not
#    taken whole;
#  - EXCLUDE lists what never comes from a layer, one a line: "!Name" (an application, wherever it is) or a path
#    relative to the disc (shell patterns allowed, "*" matching "/" too).
#  - PackMan's records (riscos-recipes writes one for each package in !Boot.Resources.!Packages: Info.NAME and a line
#    in Status) come with the files, so PackMan knows what is installed: Status lines are added to the disc's, and a
#    package whose application the base kept gets no record (the base's copy isn't that package). The components a
#    package's Control marks LookAt are looked at when the desktop starts, as PackMan has it: a Filer_Boot line in the
#    Desktop boot file's BootBoot section (the section riscos-harddisc's installer adds to as well).
# OUT/../combine.log lists what was added and what was left out, and why. OUT/../manifest.tsv has a line for each
# file on the disc: path, where it came from (BASE_NAME, default HardDisc4, or the layer), package, version, licence,
# source, taken from each layer's LAYER.manifest beside it (riscos-recipes writes them).
#
# MIT licence (see LICENSE).
set -euo pipefail
[ $# -ge 3 ] || { echo "usage: harddisc/combine.sh BASE OUT EXCLUDE LAYER..." >&2; exit 1; }
base=$1 out=$2 excl=$3; shift 3
[ -d "$base/!Boot" ] || { echo "combine.sh: no HardDisc4 at $base (make harddisc)" >&2; exit 1; }
mkdir -p "$(dirname "$out")"
log=$(dirname "$out")/combine.log tmp=$out.tmp man=$(dirname "$out")/manifest.tsv added=$(dirname "$out")/.added
rm -rf "$tmp"; cp -a "$base" "$tmp"
: > "$log"; : > "$added"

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

# example programs in books and source folders (Documents, Programming, Sources) are not installed applications: a
# name there that is elsewhere already (a tutorial's !Munchie, one for each step) is still added, at its own path
docs() { case $1 in Documents/*|Programming/*|Sources/*) return 0 ;; *) return 1 ;; esac; }

# the shared directories, merged file by file (as find tests)
shared="-name !Boot -o -name !System -o -name !Fonts -o -name !Scrap -o -name !Packages"
pk='!Boot/Resources/!Packages' status='!Boot/Resources/!Packages/Status,fff'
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
    elif [ -n "${have[$n]:-}" ] && ! docs "$rel"; then echo "kept base $rel (there is a $n already)" >> "$log"
    elif [ -e "$tmp/$rel" ]; then echo "kept base $rel" >> "$log"
    else
      mkdir -p "$tmp/$(dirname "$rel")"; cp -a "$layer/$rel" "$tmp/$rel"; have[$n]=1
      echo "added     $rel" >> "$log"; printf '%s\t%s/\n' "$layer" "$rel" >> "$added"
    fi
  done < <(cd "$layer" && find . -type d \( $shared \) -o -type d -name '!*' -print0 -prune)
  # everything else: files outside those applications
  while IFS= read -r -d '' f; do
    rel=${f#./}
    if excluded "$rel" "${rel##*/}"; then echo "excluded  $rel" >> "$log"
    elif [ "$rel" = "$status" ]; then :   # (below, line by line)
    elif [ -e "$tmp/$rel" ] || [ -L "$tmp/$rel" ]; then echo "kept base $rel" >> "$log"
    else mkdir -p "$tmp/$(dirname "$rel")"; cp -a "$layer/$rel" "$tmp/$rel"; echo "added     $rel" >> "$log"
         printf '%s\t%s\n' "$layer" "$rel" >> "$added"
    fi
  done < <(cd "$layer" && find . -type d -name '!*' ! \( $shared \) -prune -o \( -type f -o -type l \) -print0)
  # PackMan's records: each package's Status line (none for one already recorded, or whose application the base
  # kept), and its LookAt components looked at
  if [ -f "$layer/$status" ]; then
    while IFS=$'\t' read -r n rest || [ -n "$n" ]; do
      [ -n "$n" ] || continue
      if [ -f "$tmp/$status" ] && cut -f1 "$tmp/$status" | grep -qxF "$n"; then echo "kept base PackMan's record of $n" >> "$log"; continue; fi
      [ -f "$layer/$pk/Info/$n/Files,fff" ] && [ -f "$layer/$pk/Info/$n/Control,fff" ] ||
        { echo "no record $n (the layer has no Info for it)" >> "$log"; continue; }
      apps=$(tr '\r' '\n' < "$layer/$pk/Info/$n/Files,fff" | sed -n 's|^\([^!]*\.![^.]*\)\..*|\1|p' | sort -u | tr . /)
      kept=
      for a in $apps; do grep -qxF "kept base $a (there is a ${a##*/} already)" "$log" && kept=$a; done
      if [ -n "$kept" ]; then
        rm -rf "${tmp:?}/$pk/Info/$n"; sed -i "/^added     ${pk//\//\\/}\/Info\/$n\//d" "$log"
        echo "no record $n (the base kept $kept)" >> "$log"; continue
      fi
      if [ -s "$tmp/$status" ] && [ -n "$(tail -c1 "$tmp/$status")" ]; then printf '\n' >> "$tmp/$status"; fi
      printf '%s\t%s' "$n" "$rest" >> "$tmp/$status"
      echo "added     PackMan's record of $n" >> "$log"
      grep -q "^$layer"$'\t'"$status\$" "$added" || printf '%s\t%s\n' "$layer" "$status" >> "$added"
      # LookAt (Components: "Apps.Document.!PipeDream (Movable LookAt), ..."): the boot looks at it, as PackMan has it
      tr '\r' '\n' < "$layer/$pk/Info/$n/Control,fff" | sed -n 's/^Components: *//p' | tr ',' '\n' | { grep 'LookAt' || true; } |
        sed 's/(.*)//; s/^ *//; s/ *$//' | while read -r c; do
        case $c in
          Resources.*) d=!Boot/Resources/${c#Resources.}; ro=BootResources:${c#Resources.} ;;
          System.*) d=!Boot/Resources/!System/${c#System.}; ro=System:${c#System.} ;;
          *) d=$c; ro=Boot:^.$c ;;
        esac
        d=$(printf '%s' "$d" | tr . /)
        [ -d "$tmp/$d" ] || { echo "no look at $c (not on the disc)" >> "$log"; continue; }
        dt="$tmp/!Boot/Choices/Boot/Desktop,fea" line="Filer_Boot $ro"
        [ -f "$dt" ] || { echo "no look at $c (no Desktop boot file)" >> "$log"; continue; }
        grep -qxF "$line" "$dt" && continue
        if grep -q '^|Start RISCOS BootBoot' "$dt"; then
          awk -v l="$line" '/^\|Start RISCOS BootBoot/ { inb = 1 } inb && /^\|End/ { print l; inb = 0 } { print }' "$dt" > "$dt.new"
          cat "$dt.new" > "$dt"; rm -f "$dt.new"
        else
          printf '\n%s\n%s\n%s\n' "|Start RISCOS BootBoot 0.01 Auto tasks" "$line" "|End" >> "$dt"
        fi
        echo "look at   $c" >> "$log"
      done
    done < "$layer/$status"
  fi
done

# the manifest: the base's files, then what each layer added (an application: everything under it), with what that
# layer's manifest says of it
{ printf '# path\tfrom\tpackage\tversion\tlicence\tsource\n'
  ( cd "$base" && find . \( -type f -o -type l \) | sort ) | sed 's|^\./||' |
    awk -v b="${BASE_NAME:-HardDisc4}" 'BEGIN { OFS = "\t" } { print $0, b, b, "", "see Documents/Licences", b }'
  while IFS=$'\t' read -r layer rel; do
    lm=$layer.manifest
    ( cd "$tmp" && if [ "${rel%/}" != "$rel" ]; then find "./${rel%/}" \( -type f -o -type l \); else echo "./$rel"; fi ) |
      sed 's|^\./||' | sort |
      awk -F'\t' -v l="$(basename "$layer")" -v m="$lm" 'BEGIN { OFS = "\t"
          if ((getline line < m) > 0) do { if (line !~ /^#/) { split(line, a, "\t"); info[a[1]] = substr(line, length(a[1]) + 2) } } while ((getline line < m) > 0) }
        { print $0, l, ($0 in info ? info[$0] : "unknown\t\tunknown\t") }'
  done < "$added"
} > "$man"
rm -f "$added"

rm -rf "$out"; mv "$tmp" "$out"
echo "combine.sh: $out ($(grep -c '^added' "$log") added, $(grep -c '^kept base' "$log") kept from the base, $(grep -c '^excluded' "$log") excluded; $log, $man)" >&2
