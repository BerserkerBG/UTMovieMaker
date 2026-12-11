#!/bin/bash
# Builds the Linux x64 binaries:
#   MMOpenGL.so, MMOpenAL.so (GCC 12, linked against the 469 Linux build)
#   MMOpenGL/libavcodec.so.61 ... (FFmpeg), libva.so.2, libva-drm.so.2
#
#   ci/build_linux.sh <out dir>
#
# Release builds run on Ubuntu 22.04 (glibc 2.35), as the game's own Linux
# build does. Needs gcc-12, g++-12, libpulse-dev (headers only: libpulse is
# loaded at run time), nasm, pkg-config, make, meson, ninja, curl, git.
. "$(dirname "$0")/common.sh"
OUT=$(mkdir -p "${1:?out dir}" && cd "$1" && pwd)
export CC=${CC:-gcc-12} CXX=${CXX:-g++-12}

sdk
fetch "$LINUX_TAR" "$LINUX_SHA" "$UT_REL/$LINUX_TAR"
U=$WORK/ut-linux
if [ ! -f "$U/.done" ]; then
  rm -rf "$U"; mkdir -p "$U"
  tar xjf "$DL/$LINUX_TAR" -C "$U" System
  touch "$U/.done"
fi
SPARSE=include checkout sdl3 "$WORK/src/sdl3"
SPARSE=glm checkout glm "$WORK/src/glm"
say "audio libraries"
audext

MAP="-ffile-prefix-map=$WORK/= -ffile-prefix-map=$REPO/="

say "MMOpenGL.so"
SDK=$SDK UT=$U SDL3=$WORK/src/sdl3 GLM=$WORK/src/glm bash "$REPO/MMOpenGL/build/build_linux_x64.sh" "$WORK/obj-gl-linux" $MAP
say "MMOpenAL.so"
SDK=$SDK UT=$U AUDEXT=$AUDEXT bash "$REPO/MMOpenAL/build/build_linux_x64.sh" "$WORK/obj-al-linux" $MAP

say "libva (Linux)"
vabuild

say "FFmpeg (Linux)"
ffsrc linux
rm -rf "$FFROOT/linux" "$FFROOT/linux.build"
PKG_CONFIG_PATH="$PKG_CONFIG_PATH:$VAOLD/lib/pkgconfig" FFSRC=$FFSRC FFINC=$FFINC PREFIX=$FFROOT/linux FFCFLAGS="-ffile-prefix-map=$FFROOT/=" \
  bash "$REPO/MMOpenGL/build/build_ffmpeg_linux.sh" > "$WORK/ffmpeg-linux.log" 2>&1 || { tail -40 "$WORK/ffmpeg-linux.log"; exit 1; }
grep -q 'License: LGPL version 2.1 or later' "$WORK/ffmpeg-linux.log"

rm -rf "$OUT"; mkdir -p "$OUT/MMOpenGL"
cp "$WORK/obj-gl-linux/MMOpenGL.so" "$WORK/obj-al-linux/MMOpenAL.so" "$OUT/"
for l in libavcodec.so.61 libavformat.so.61 libavutil.so.59 libswscale.so.8; do cp -L "$FFROOT/linux/lib/$l" "$OUT/MMOpenGL/"; done
for l in libva.so.2 libva-drm.so.2; do cp -L "$VASHIP/lib/$l" "$OUT/MMOpenGL/"; done
strip --strip-unneeded "$OUT"/*.so
bash "$REPO/ci/check_paths.sh" "$OUT"
ls -lR "$OUT"
