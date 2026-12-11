#!/bin/bash
# Builds MMD3D11.dll with clang-cl and lld-link against the 469f SDK, the
# MSVC runtime and the Windows SDK, like MMOpenGL's build_windows_x64.sh.
#
#   SDK=<469f SDK root> TOOLS=<toolchain folder> ./build_windows_x64.sh [out]
set -e
SD=${SDK:?set SDK to the OldUnreal SDK root}
T=${TOOLS:?set TOOLS to the toolchain folder}
SRC=$(cd "$(dirname "$0")/.." && pwd)
O=${1:-$SRC/out}; shift || true
mkdir -p "$O"; rm -f "$O"/*.obj "$O"/*.o
M=$T/msvc
INC="/imsvc $M/crt/include /imsvc $M/sdk/include/ucrt /imsvc $M/sdk/include/um /imsvc $M/sdk/include/shared"
for d in Core/Inc Engine/Inc Render/Inc; do INC="$INC /I$SD/$d"; done
INC="$INC /I$SRC/Src"
DEF="/D__XNAMATHVECTOR_INL__ /D_WINDOWS /DUNICODE=1 /D_UNICODE=1 /DWIN32=1 /DWIN64=1 /D_CRT_SECURE_NO_WARNINGS=1 /DNDEBUG /DRELEASE /D_RELEASE /D_USRDLL /DUTGLR_UT_BUILD /DOLDUNREAL_TEXTURE_COMPRESSION=1"
FLAGS="--target=x86_64-pc-windows-msvc -fms-compatibility-version=19.40 /O2 /MD /EHsc /GR /std:c++17 /W0 /Zc:wchar_t -Wno-everything /utf-8"
for f in "$SRC"/Src/*.cpp; do
  "$T/clang-cl" $FLAGS $INC $DEF "$@" /c "$f" /Fo"$O/$(basename "${f%.cpp}").obj" > "$O/$(basename "$f").log" 2>&1 || { echo "FAIL $f"; head -30 "$O/$(basename "$f").log"; exit 1; }
done
# shared with MMOpenGL: the mesh hook (Brighter Pawns, MeshDetail), the
# clocks (FrameLimit, the take and texture clocks, MOVIESTATS), the takes
# and live recordings (MM_Capture.cpp) with the writers behind them, the
# colour grade (MM_Grade.cpp), the notes' layout (MM_Note.cpp) and the
# matte's rules (MM_Matte.cpp), the wireframe (MM_Wire.cpp) and the motion
# layer (MM_Fill.cpp)
GL=$SRC/../MMOpenGL
for f in MM_ActorHook MM_Time MM_Frame MM_Capture MM_Grade MM_Note MM_Matte MM_Wire MM_Fill MM_Encoders MM_Video MM_fpng MM_LiveAudio; do
  EXTRA=""; case $f in MM_fpng) EXTRA="-msse4.1 -mpclmul";; MM_Video) EXTRA="/I$GL/Inc/ext/ffmpeg";; esac
  "$T/clang-cl" $FLAGS $EXTRA $INC /I$GL/Inc $DEF /DMMD3D11 "$@" /c "$GL/Src/$f.cpp" /Fo"$O/$f.obj" > "$O/$f.cpp.log" 2>&1 || { echo "FAIL $f.cpp"; head -30 "$O/$f.cpp.log"; exit 1; }
done
"$T/clang-cl" --target=x86_64-pc-windows-msvc /c "$SRC/build/guardname.s" /Fo"$O/guardname.obj" > /dev/null 2>&1 || clang --target=x86_64-pc-windows-msvc -c "$SRC/build/guardname.s" -o "$O/guardname.obj"
lld-link /dll /out:"$O/MMD3D11.dll" /machine:x64 /libpath:$M/crt/lib/x86_64 /libpath:$M/sdk/lib/um/x86_64 /libpath:$M/sdk/lib/ucrt/x86_64 \
  "$O"/*.obj $SD/Core/Lib/x64/Core.lib $SD/Engine/Lib/x64/Engine.lib $SD/Render/Lib/x64/Render.lib \
  user32.lib gdi32.lib kernel32.lib advapi32.lib ole32.lib shell32.lib d3d11.lib dxgi.lib d3dcompiler.lib
ls -la "$O/MMD3D11.dll"
