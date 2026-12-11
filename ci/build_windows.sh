#!/bin/bash
# Builds the Windows x64 binaries on Linux:
#   MMOpenGL.dll, MMOpenAL.dll (clang-cl, lld-link, MSVC CRT from xwin)
#   MMD3D11.dll too with D3D11=1 (not released yet)
#   MMOpenGL/avcodec-61.dll ... (FFmpeg, MinGW-w64 GCC)
#
#   ci/build_windows.sh <out dir>
#
# Needs clang-$LLVM, clang-tools-$LLVM (clang-cl), lld-$LLVM, llvm-$LLVM
# (default 20), mingw-w64, nasm, pkg-config, make, curl, git, unzip.
. "$(dirname "$0")/common.sh"
OUT=$(mkdir -p "${1:?out dir}" && cd "$1" && pwd)
LLVM=${LLVM:-20}
T=$WORK/tools-win
mkdir -p "$T"

say "toolchain"
for b in clang-cl lld-link llvm-lib llvm-dlltool llvm-readobj; do
  p=/usr/lib/llvm-$LLVM/bin/$b
  [ -x "$p" ] || { echo "missing $p (packages clang-$LLVM clang-tools-$LLVM lld-$LLVM llvm-$LLVM)" >&2; exit 1; }
  ln -sf "$p" "$T/$b"
done
export PATH=$T:$PATH
if [ ! -f "$T/msvc/.done" ]; then
  fetch "$XWIN_TAR" "$XWIN_SHA" "$XWIN_URL"
  tar xzf "$DL/$XWIN_TAR" -C "$WORK"
  rm -rf "$T/msvc"
  "$WORK/xwin-$XWIN_VER-x86_64-unknown-linux-musl/xwin" --accept-license --arch x86_64 \
    --sdk-version "$WINSDK_VER" --cache-dir "$WORK/xwin-cache" splat --output "$T/msvc"
  rm -rf "$WORK/xwin-cache"
  touch "$T/msvc/.done"
fi
ls "$T/msvc/crt/lib/x86_64" > /dev/null
SPARSE=glm checkout glm "$WORK/src/glm"
rm -rf "$T/glm"; cp -r "$WORK/src/glm" "$T/glm"

sdk
say "audio libraries"
audext
fetch "$WIN_ZIP" "$WIN_SHA" "$UT_REL/$WIN_ZIP"
D=$WORK/win-dlls; rm -rf "$D"; mkdir -p "$D"
unzip -q -j "$DL/$WIN_ZIP" System/OpenAL32.dll System/libxmp.dll System/mpg123.dll System/sndfile.dll -d "$D"
mkdir -p "$AUDEXT/lib" "$AUDEXT/obj"
# Import libraries for the patch's own sound DLLs, from their export tables.
for d in OpenAL32 libxmp mpg123 sndfile; do
  { echo "LIBRARY $d.dll"; echo EXPORTS
    llvm-readobj --coff-exports "$D/$d.dll" | sed -n 's/^ *Name: \(.\+\)$/\1/p'; } > "$D/$d.def"
  llvm-dlltool -m i386:x86-64 -d "$D/$d.def" -l "$AUDEXT/lib/$d.lib"
done
# Ogg and Vorbis, static.
VO=$WORK/oggvorbis-win; rm -rf "$VO"; mkdir -p "$VO"
M=$T/msvc
CINC="/imsvc $M/crt/include /imsvc $M/sdk/include/ucrt /imsvc $M/sdk/include/um /imsvc $M/sdk/include/shared /I$AUDEXT/inc /I$AUDEXT/vorbis/lib"
CFL="--target=x86_64-pc-windows-msvc -fms-compatibility-version=19.40 /O2 /MD /W0 -Wno-everything /D_CRT_SECURE_NO_WARNINGS /D_USE_MATH_DEFINES /clang:-ffile-prefix-map=$WORK/="
for f in "$AUDEXT"/ogg/src/bitwise.c "$AUDEXT"/ogg/src/framing.c; do
  clang-cl $CFL $CINC /c "$f" /Fo"$VO/ogg_$(basename "${f%.c}").obj"
done
for f in analysis bitrate block codebook envelope floor0 floor1 info lookup lpc lsp mapping0 mdct psy registry res0 sharedbook smallft synthesis vorbisenc vorbisfile window; do
  clang-cl $CFL $CINC /c "$AUDEXT/vorbis/lib/$f.c" /Fo"$VO/v_$f.obj"
done
llvm-lib /out:"$AUDEXT/obj/oggvorbis.lib" "$VO"/*.obj

MAP="/clang:-ffile-prefix-map=$WORK/= /clang:-ffile-prefix-map=$REPO/="

say "MMOpenGL.dll"
SDK=$SDK TOOLS=$T bash "$REPO/MMOpenGL/build/build_windows_x64.sh" "$WORK/obj-gl-win" $MAP
say "MMOpenAL.dll"
SDK=$SDK TOOLS=$T AUDEXT=$AUDEXT bash "$REPO/MMOpenAL/build/build_windows_x64.sh" "$WORK/obj-al-win" $MAP
if [ "${D3D11:-0}" = 1 ]; then
  say "MMD3D11.dll"
  SDK=$SDK TOOLS=$T bash "$REPO/MMD3D11/build/build_windows_x64.sh" "$WORK/obj-d3d-win" $MAP
fi

say "FFmpeg (Windows)"
ffsrc win
rm -rf "$FFROOT/win"
FFSRC=$FFSRC FFINC=$FFINC PREFIX=$FFROOT/win FFCFLAGS="-ffile-prefix-map=$FFROOT/=" \
  bash "$REPO/MMOpenGL/build/build_ffmpeg.sh" > "$WORK/ffmpeg-win.log" 2>&1 || { tail -40 "$WORK/ffmpeg-win.log"; exit 1; }
grep -q 'License: LGPL version 2.1 or later' "$WORK/ffmpeg-win.log"

rm -rf "$OUT"; mkdir -p "$OUT/MMOpenGL"
cp "$WORK/obj-gl-win/MMOpenGL.dll" "$WORK/obj-al-win/MMOpenAL.dll" "$OUT/"
[ "${D3D11:-0}" = 1 ] && cp "$WORK/obj-d3d-win/MMD3D11.dll" "$OUT/"
for l in avcodec-61 avformat-61 avutil-59 swscale-8; do cp "$FFROOT/win/bin/$l.dll" "$OUT/MMOpenGL/"; done
bash "$REPO/ci/check_paths.sh" "$OUT"
ls -lR "$OUT"
