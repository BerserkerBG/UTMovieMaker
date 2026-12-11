#!/bin/bash
# Builds libva (libva.so.2, libva-drm.so.2) for FFmpeg's VA-API encoders on
# Linux, with GCC 12 on glibc 2.35 like the game.
#
#   DRMSRC=<libdrm source> VASRC=<libva source> PREFIX=<install dir> ./build_libva_linux.sh
#
# Two builds use it: libva 2.14 to build FFmpeg against (FFmpeg then needs
# nothing newer from the system's libva), and libva 2.22, shipped in
# System/MMOpenGL for systems without one. libdrm is linked into
# libva-drm statically with its symbols hidden, so both need only the C
# library; the VA driver itself (the AMD or Intel one) is the system's,
# found in the usual driver folders of the main distributions.
set -e
D=$(cd "${DRMSRC:?set DRMSRC to the libdrm source folder}" && pwd)
V=$(cd "${VASRC:?set VASRC to the libva source folder}" && pwd)
P=${PREFIX:?set PREFIX to the install folder}
B=${BUILD:-$P.build}
rm -rf "$B"; mkdir -p "$B"
export CC=${CC:-gcc-12}
export CFLAGS="-O2 ${VACFLAGS:-}"
DRIVERS=/usr/lib/x86_64-linux-gnu/dri:/usr/lib64/dri:/usr/lib/dri:/usr/local/lib/dri:/run/opengl-driver/lib/dri

meson setup "$B/drm" "$D" --prefix="$P" --libdir=lib --buildtype=plain \
  -Ddefault_library=static -Db_staticpic=true \
  -Dintel=disabled -Dradeon=disabled -Damdgpu=disabled -Dnouveau=disabled -Dvmwgfx=disabled \
  -Domap=disabled -Dexynos=disabled -Dfreedreno=disabled -Dtegra=disabled -Dvc4=disabled \
  -Detnaviv=disabled -Dcairo-tests=disabled -Dman-pages=disabled -Dvalgrind=disabled \
  -Dfreedreno-kgsl=false -Dinstall-test-programs=false -Dudev=false -Dtests=false
ninja -C "$B/drm" install

PKG_CONFIG_PATH="$P/lib/pkgconfig" LDFLAGS="-Wl,--exclude-libs,ALL -static-libgcc" \
meson setup "$B/va" "$V" --prefix="$P" --libdir=lib --buildtype=plain \
  -Ddriverdir="$DRIVERS" -Ddisable_drm=false \
  -Dwith_x11=no -Dwith_glx=no -Dwith_wayland=no -Denable_docs=false
ninja -C "$B/va" install
strip --strip-unneeded "$P"/lib/libva.so.2.* "$P"/lib/libva-drm.so.2.*
