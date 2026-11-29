#!/bin/bash
# Builds MMOpenGL.dll (64-bit Windows) with clang-cl and lld-link.
#
#   SDK=<OldUnreal 469f SDK> TOOLS=<toolchain> ./build_windows_x64.sh [out dir] [extra cl flags]
#
# SDK    the OldUnreal SDK root (Core/, Engine/, Render/, Window/, WinDrv/)
# TOOLS  a folder with clang-cl, msvc/ (MSVC CRT and Windows SDK, e.g. from
#        xwin) and glm/
# MM_DEV=1 builds with the MMGL_* development switches (see Src/MM_Dev.cpp).
set -e
SD=${SDK:?set SDK to the OldUnreal SDK root}
T=${TOOLS:?set TOOLS to the toolchain folder}
SRC=$(cd "$(dirname "$0")/.." && pwd)
O=${1:-$SRC/out}; shift || true
mkdir -p "$O"; rm -f "$O"/*.obj
M=$T/msvc
INC="/imsvc $M/crt/include /imsvc $M/sdk/include/ucrt /imsvc $M/sdk/include/um /imsvc $M/sdk/include/shared"
for d in Core/Inc Engine/Inc Render/Inc Window/Inc WinDrv/Inc Engine/Src; do INC="$INC /I$SD/$d"; done
INC="$INC /I$SRC/Inc /I$T/glm"
# clang has the __m128 operators built in; the define skips the SDK's
# MSVC-only ones in UnX86.h.
DEF="/D__XNAMATHVECTOR_INL__ /D_WINDOWS /DUNICODE=1 /D_UNICODE=1 /DWIN32=1 /DWIN64=1 /D_CRT_SECURE_NO_WARNINGS=1 /D_CRT_NO_VA_START_VALIDATION /DNDEBUG /DRELEASE /D_RELEASE /DUTGLR_UT_BUILD /DUTGLR_USES_ALPHABLEND=1 /DENGINE_ARCHITECTURE=\"amd64\" /DOPENGLDRV_API=__declspec(dllexport) /DOLDUNREAL_TEXTURE_COMPRESSION=1 /DMM_DEV=${MM_DEV:-0}"
FLAGS="--target=x86_64-pc-windows-msvc -fms-compatibility-version=19.40 /O2 /MD /EHsc /GR /std:c++17 /W0 /Zc:wchar_t -Wno-everything /utf-8"
for f in "$SRC"/Src/*.cpp; do
  EXTRA=""; case "$(basename "$f")" in MM_fpng.cpp) EXTRA="-msse4.1 -mpclmul";; MM_Video.cpp) EXTRA="/I$SRC/Inc/ext/ffmpeg";; esac
  "$T/clang-cl" $FLAGS $EXTRA $INC $DEF "$@" /c "$f" /Fo"$O/$(basename "${f%.cpp}").obj" > "$O/$(basename "$f").log" 2>&1 || { echo "FAIL $f"; head -30 "$O/$(basename "$f").log"; exit 1; }
done
lld-link /dll /out:"$O/MMOpenGL.dll" /machine:x64 /libpath:$M/crt/lib/x86_64 /libpath:$M/sdk/lib/um/x86_64 /libpath:$M/sdk/lib/ucrt/x86_64 \
  "$O"/*.obj $SD/Core/Lib/x64/Core.lib $SD/Engine/Lib/x64/Engine.lib $SD/Render/Lib/x64/Render.lib \
  opengl32.lib user32.lib gdi32.lib kernel32.lib advapi32.lib ole32.lib shell32.lib dxgi.lib d3d11.lib
ls -la "$O/MMOpenGL.dll"
