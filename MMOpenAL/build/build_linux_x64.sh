#!/bin/bash
# Builds MMOpenAL.so (64-bit Linux, UT 469f) with GCC 12.
#
#   SDK=<OldUnreal 469f SDK> UT=<469f Linux install> AUDEXT=<audio libs> ./build_linux_x64.sh [out dir] [extra flags]
#
# Built as the engine is: GCC 12 on glibc 2.35 (Ubuntu 22.04), the C++
# runtime linked in. Linked against the game's own Core.so and Engine.so and
# the sound libraries the game ships in System/ (OpenAL Soft, libxmp,
# libsndfile, mpg123), as its ALAudio.so is. Ogg and Vorbis are built in
# from source.
#
# AUDEXT  inc/ (OpenAL Soft, libxmp, libsndfile, mpg123, ogg headers),
#         ogg/ and vorbis/ (their sources)
set -e
SD=${SDK:?set SDK to the OldUnreal SDK root}
U=${UT:?set UT to a 469f Linux install}
A=${AUDEXT:?set AUDEXT}
CXX=${CXX:-g++-12}; CC=${CC:-gcc-12}
SRC=$(cd "$(dirname "$0")/.." && pwd)
O=${1:-$SRC/out-linux}; shift || true
mkdir -p "$O"; rm -f "$O"/*.o
INC=""
for d in Core/Inc Engine/Inc Render/Inc; do INC="$INC -I$SD/$d"; done
INC="$INC -I$SRC/Inc -I$A/inc -I$A/inc/AL"
DEF="-DLINUX=1 -D__LINUX_X86__=1 -DUNICODE=1 -D_UNICODE=1 -D_REENTRANT=1 -DHAVE_PRAGMA_PACK=1 -DSDLBUILD=1 -DSDL3BUILD=1 \
 -DNDEBUG -DGPackage=LocalPackageNameMMOpenAL -DENGINE_ARCHITECTURE=\"amd64\" -D__declspec(x)="
FLAGS="-std=c++17 -O2 -fPIC -msse -msse2 -msse3 -fno-strict-aliasing -fvisibility=default -w"
for f in "$SRC"/Src/*.cpp "$SRC"/Src/KissFFT/*.cpp; do
  b=$(basename "$f")
  $CXX $FLAGS $INC $DEF "$@" -c "$f" -o "$O/${b%.cpp}.o" > "$O/$b.log" 2>&1 || { echo "FAIL $f"; grep -m20 "error" "$O/$b.log"; exit 1; }
done
CINC="-I$A/inc -I$A/vorbis/include -I$A/vorbis/lib"
for f in "$A"/ogg/src/bitwise.c "$A"/ogg/src/framing.c; do
  $CC -O2 -fPIC -w $CINC -c "$f" -o "$O/ogg_$(basename "${f%.c}").o"
done
for f in analysis bitrate block codebook envelope floor0 floor1 info lookup lpc lsp mapping0 mdct psy registry res0 sharedbook smallft synthesis vorbisenc vorbisfile window; do
  $CC -O2 -fPIC -w $CINC -c "$A/vorbis/lib/$f.c" -o "$O/v_$f.o"
done
$CXX -shared -o "$O/MMOpenAL.so" "$O"/*.o -Wl,--no-undefined -Wl,-soname,MMOpenAL.so -Wl,-rpath,'$ORIGIN' \
  "$U/System/Engine.so" "$U/System/Core.so" "$U/System/libopenal.so.1" "$U/System/libxmp.so.4" \
  "$U/System/libsndfile.so.1" "$U/System/libmpg123.so" \
  -static-libstdc++ -static-libgcc -ldl -lpthread -lm
ls -la "$O/MMOpenAL.so"
