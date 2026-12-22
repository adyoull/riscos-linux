#!/bin/bash
# Stage OpenTTD (stripped) and OpenGFX into work/run-$ABIDIR, to share into the test VM (HOST_SHARE).
# The program is executable (IXFS gives it type &FE6, run by x86run). Usage: ABI=-m64 x86/stage-run.sh
set -euo pipefail
. "$(dirname "$0")/env.sh"
"$HERE/fetch-upstream.sh"
R=$WORK/run-$ABIDIR
mkdir -p "$R/baseset"
${CROSS}strip -o "$R/openttd" "$WORK/openttd-16.0-$ABIDIR/build-$ABIDIR/openttd"
deb=$(fetch openttd-opengfx_7.1-3_all.deb)
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
dpkg-deb -x "$deb" "$t"
find "$t" -path '*baseset*' -type f | head -5
cp -a "$t"/usr/share/games/openttd/baseset/. "$R/baseset/"
ls -l "$R" "$R/baseset"
# language packs (built with the game; OpenTTD refuses to start without them)
mkdir -p "$R/lang"; cp "$WORK/openttd-16.0-$ABIDIR/build-$ABIDIR/lang/"*.lng "$R/lang/"
# OpenSFX (OpenTTD requires a sounds set to start, even with the null sound driver)
sfx=$(fetch openttd-opensfx_1.0.3-3_all.deb)
t2=$(mktemp -d); dpkg-deb -x "$sfx" "$t2"
mkdir -p "$R/baseset"; cp -a "$t2"/usr/share/games/openttd/baseset/. "$R/baseset/"; rm -rf "$t2"
# OpenMSX (a music set is required too)
msx=$(fetch openttd-openmsx_0.4.2-2_all.deb)
t3=$(mktemp -d); dpkg-deb -x "$msx" "$t3"
cp -a "$t3"/usr/share/games/openttd/baseset/. "$R/baseset/"; rm -rf "$t3"
