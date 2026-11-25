#!/bin/bash
# Builds MMOpenGL.so (64-bit Linux, UT 469f) with GCC 12.
#
#   SDK=<OldUnreal 469f SDK> UT=<469f Linux install> SDL3=<SDL3 source> GLM=<glm> ./build_linux_x64.sh [out dir] [extra flags]
#
# Built as the engine is: GCC 12 on glibc 2.35 (Ubuntu 22.04), the C++
# runtime linked in, so it loads where the 469f Linux build does. Linked
# against the game's own Core.so, Engine.so and Render.so (UT/System) and
# its libSDL3; only SDL3's headers are needed from SDL3.
# MM_DEV=1 builds with the MMGL_* development switches (see Src/MM_Dev.cpp).
set -e
SD=${SDK:?set SDK to the OldUnreal SDK root}
U=${UT:?set UT to a 469f Linux install}
S3=${SDL3:?set SDL3 to an SDL3 source folder}
G=${GLM:?set GLM to a glm folder}
CXX=${CXX:-g++-12}
SRC=$(cd "$(dirname "$0")/.." && pwd)
O=${1:-$SRC/out-linux}; shift || true
mkdir -p "$O"; rm -f "$O"/*.o
INC="-I$S3/include"
for d in Core/Inc Engine/Inc Render/Inc Engine/Src; do INC="$INC -I$SD/$d"; done
INC="$INC -I$SRC/Inc -I$G"
DEF="-DLINUX=1 -D__LINUX_X86__=1 -DUNICODE=1 -D_UNICODE=1 -D_REENTRANT=1 -DHAVE_PRAGMA_PACK=1 -DSDLBUILD=1 -DSDL2BUILD=0 -DSDL3BUILD=1 \
 -DNDEBUG -DRELEASE -D_RELEASE -DUTGLR_UT_BUILD -DUTGLR_USES_ALPHABLEND=1 -DENGINE_ARCHITECTURE=\"amd64\" -DOLDUNREAL_TEXTURE_COMPRESSION=1 \
 -DGPackage=LocalPackageNameMMOpenGL -DMM_DEV=${MM_DEV:-0}"
FLAGS="-std=c++17 -O2 -fPIC -msse -msse2 -msse3 -fno-strict-aliasing -fvisibility=default -w"
SKIP="OpenGL_Windows.cpp OpenGL_DXGI_Interop.cpp"
for f in "$SRC"/Src/*.cpp; do
  b=$(basename "$f"); case " $SKIP " in *" $b "*) continue;; esac
  EXTRA=""; case "$b" in MM_fpng.cpp) EXTRA="-msse4.1 -mpclmul";; MM_Video.cpp) EXTRA="-I$SRC/Inc/ext/ffmpeg";; esac
  $CXX $FLAGS $EXTRA $INC $DEF "$@" -c "$f" -o "$O/${b%.cpp}.o" > "$O/$b.log" 2>&1 || { echo "FAIL $f"; grep -m20 "error" "$O/$b.log"; exit 1; }
done
$CXX -shared -o "$O/MMOpenGL.so" "$O"/*.o -Wl,--no-undefined -Wl,-soname,MMOpenGL.so -Wl,-rpath,'$ORIGIN' \
  "$U/System/Engine.so" "$U/System/Core.so" "$U/System/Render.so" "$U/System/libSDL3.so.0" \
  -static-libstdc++ -static-libgcc -ldl -lpthread -lm
ls -la "$O/MMOpenGL.so"
