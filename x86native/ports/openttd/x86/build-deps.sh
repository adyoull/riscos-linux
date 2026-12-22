#!/bin/bash
# The libraries OpenTTD links with, for x86_64-unknown-riscos (ABI=-m64 or -mx32), into $STAGE.
# Mirrors upstream/build/build-deps.sh (zlib is built here: upstream's is the devkit's ARM one).
# SDL 2 is in build-sdl.sh. Usage: ABI=-m64 x86/build-deps.sh
set -euo pipefail
. "$(dirname "$0")/env.sh"
"$HERE/fetch-upstream.sh"
mkdir -p "$WORK/deps-$ABIDIR" "$STAGE/include" "$STAGE/lib"
export PKG_CONFIG_LIBDIR="$STAGE/lib/pkgconfig" PKG_CONFIG_PATH=
CONFIG_SUB=$(ls /usr/share/automake-*/config.sub 2>/dev/null | sort -V | tail -1)

unpack() {
  local tarball dir
  tarball=$(fetch "$1")
  dir=$WORK/deps-$ABIDIR/$(tar tf "$tarball" | head -1 | cut -d/ -f1)
  rm -rf "$dir"; tar xf "$tarball" -C "$WORK/deps-$ABIDIR"
  echo "$dir"
}
libtool_ignore_toolchain_la() {
  sed -i -e 's|^sys_lib_search_path_spec=.*|sys_lib_search_path_spec=""|' \
         -e 's|^compiler_lib_search_dirs=.*|compiler_lib_search_dirs=""|' \
         -e 's|^compiler_lib_search_path=.*|compiler_lib_search_path=""|' libtool
}
configure_lib() {
  [ -n "$CONFIG_SUB" ] && [ -f config.sub ] && cp "$CONFIG_SUB" config.sub
  CC="${CROSS}gcc" AR="${CROSS}ar" RANLIB="${CROSS}ranlib" CFLAGS="$LIB_CFLAGS" CPPFLAGS="-I$STAGE/include" \
    LDFLAGS="$ABI -L$STAGE/lib" ./configure --host="$T" --prefix="$STAGE" --disable-shared --enable-static "$@"
  [ -f libtool ] && libtool_ignore_toolchain_la
  return 0
}
have() { [ -f "$STAGE/.built-$1" ]; }

F=zlib-1.3.1.tar.gz
if ! have $F; then
  (cd "$(unpack $F)" && CC="${CROSS}gcc" AR="${CROSS}ar" RANLIB="${CROSS}ranlib" CFLAGS="$LIB_CFLAGS" \
     ./configure --static --prefix="$STAGE" && make -j"$JOBS" libz.a && make install)
  touch "$STAGE/.built-$F"
fi
F=xz-5.4.5.tar.xz
if ! have $F; then
  (cd "$(unpack $F)" && configure_lib --disable-xz --disable-xzdec --disable-lzmadec \
     --disable-lzmainfo --disable-lzma-links --disable-scripts --disable-doc --disable-nls --disable-threads &&
   make -j"$JOBS" -C src/liblzma && make -C src/liblzma install)
  touch "$STAGE/.built-$F"
fi
F=lzo2_2.10.orig.tar.gz
if ! have $F; then
  (cd "$(unpack $F)" && configure_lib && make -j"$JOBS" && make install)
  touch "$STAGE/.built-$F"
fi
F=libpng1.6_1.6.43.orig.tar.gz
if ! have $F; then
  (cd "$(unpack $F)" && configure_lib --enable-hardware-optimizations=no &&
   make -j"$JOBS" libpng16.la && make install-libLTLIBRARIES install-pkgincludeHEADERS \
     install-nodist_pkgincludeHEADERS install-pkgconfigDATA install-header-links install-library-links)
  touch "$STAGE/.built-$F"
fi
echo "built in $STAGE:"; ls "$STAGE/lib"/*.a
