#!/bin/sh
# Fetches CoreMark 1.01 (EEMBC's own release tag) into ../../out/coremark-src, checked
# against the checksum of the archive. Nothing of CoreMark is kept in this repository:
# it is downloaded when you build the benchmark. Its README sets the run rules for
# reporting a score (10 seconds or more, validated output, only the core_portme files
# changed): this port changes only those.
set -e
dest=${1:?usage: fetch.sh DEST}
want=99c5a6d63af85a281b4e4d6ccb522c446653c435dfec9455ad73ef9e71f28bde
[ -f "$dest/core_main.c" ] && exit 0
mkdir -p "$dest"
t=$(mktemp)
curl -fsSL -o "$t" https://github.com/eembc/coremark/archive/refs/tags/v1.01.tar.gz
got=$(sha256sum "$t" | cut -d' ' -f1)
[ "$got" = "$want" ] || { echo "coremark v1.01: sha256 $got is not $want" >&2; rm -f "$t"; exit 1; }
tar xzf "$t" -C "$dest" --strip-components=1
rm -f "$t"
