#!/bin/bash
# Download the RISC OS for Linux ROM image named in rom/ROM into out/rom/
# and check its sha256. The URL is the image itself, or a riscos-rom package
# (.deb, as riscos-rolpkg publishes it), whose /opt/riscos/RISCOS.IMG it is. Set ROL_ROM_FILE to use a copy you already have.
#
# Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
: "${OUT:=$HERE/../out/rom}"
read -r name sum url < <(grep -v '^#' "$HERE/ROM")
mkdir -p "$OUT"
rm -f "$OUT/$name.part"      # left by a download that failed
if [ -n "${ROL_ROM_FILE:-}" ]; then
  cp "$ROL_ROM_FILE" "$OUT/$name.part"
elif ! echo "$sum  $OUT/$name" | sha256sum -c --status 2>/dev/null; then   # missing, or another version's
  case $url in
    *.deb)   # a riscos-rom package (riscos-rolpkg): the image is its /opt/riscos/RISCOS.IMG
      curl -fsSL --retry 3 -o "$OUT/${url##*/}" "$url"
      dpkg-deb --fsys-tarfile "$OUT/${url##*/}" | tar -xO ./opt/riscos/RISCOS.IMG > "$OUT/$name.part"
      rm -f "$OUT/${url##*/}" ;;
    *) curl -fsSL --retry 3 -o "$OUT/$name.part" "$url" ;;
  esac
fi
[ -f "$OUT/$name.part" ] && mv "$OUT/$name.part" "$OUT/$name"
echo "$sum  $OUT/$name" | sha256sum -c --quiet
chmod +x "$OUT/$name"
echo "$OUT/$name"
