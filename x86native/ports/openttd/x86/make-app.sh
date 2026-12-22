#!/bin/bash
# Makes work/app-$ABIDIR/!OpenTTD: the application folder for the x86-64 RISC OS image (copy it into the
# folder shared with the VM, HOST_SHARE, or onto the disc, and double-click). Usage: ABI=-m64 x86/make-app.sh
set -euo pipefail
. "$(dirname "$0")/env.sh"
"$HERE/fetch-upstream.sh"
"$HERE/stage-run.sh" >/dev/null
A=$WORK/app-$ABIDIR/'!OpenTTD'
rm -rf "$WORK/app-$ABIDIR"; mkdir -p "$A"
cp -a "$UP/app/!OpenTTD/!Boot,feb" "$UP/app/!OpenTTD/!Help,fff" "$UP/app/!OpenTTD/!Sprites,ff9" "$A/"
mkdir -p "$A/docs"; cp -a "$UP/app/!OpenTTD/docs/"OpenGFX-copyright,fff "$UP/app/!OpenTTD/docs/"OpenSFX-copyright,fff "$A/docs/" 2>/dev/null || true
cp -a "$WORK/run-$ABIDIR/openttd" "$A/openttd"; chmod +x "$A/openttd"
cp -a "$WORK/run-$ABIDIR/baseset" "$WORK/run-$ABIDIR/lang" "$A/"
cat > "$A/!Run,feb" <<'RUN'
| !Run for !OpenTTD, the x86-64 build (a native program: it runs on the machine's own CPU through x86run)
Set OpenTTD$Dir <Obey$Dir>
| x86-64 programs (filetype &FE6) are run by x86run: the image's boot file sets that run type (!Boot.Library.x86run)
IconSprites <OpenTTD$Dir>.!Sprites
Unset SDL$IconSprite
| the program's heap is a dynamic area named openttd$Heap, as large as openttd$HeapMax (MB)
SetEval openttd$HeapMax 512
| a desktop window. Sound goes through SDL's OSS driver over /dev/dsp (SharedSound: the image loads
| its sound modules at start-up); music (MIDI) isn't ported, so it is off
Set OpenTTD$Video sdl:windowed
Set OpenTTD$Res -r 800x600
Set OpenTTD$Blitter 32bpp-optimized
Do Run <OpenTTD$Dir>.openttd -v <OpenTTD$Video> <OpenTTD$Res> -b <OpenTTD$Blitter> -s sdl -m null -I opengfx -d driver=1 %*0
RUN
echo "made $A"; du -sh "$A"
