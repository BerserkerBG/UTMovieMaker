#!/bin/bash
# Builds MMOpenAL.dll (64-bit Windows) with clang-cl and lld-link.
#
#   SDK=<OldUnreal 469f SDK> TOOLS=<toolchain> AUDEXT=<audio libs> ./build_windows_x64.sh [out dir]
#
# SDK     the OldUnreal SDK root
# TOOLS   a folder with clang-cl and msvc/ (MSVC CRT and Windows SDK)
# AUDEXT  inc/ (OpenAL Soft, libxmp, libsndfile, mpg123, ogg/vorbis headers),
#         lib/ and obj/ with their Windows x64 import/static libraries
set -e
SD=${SDK:?set SDK}; T=${TOOLS:?set TOOLS}; A=${AUDEXT:?set AUDEXT}
SRC=$(cd "$(dirname "$0")/.." && pwd)
O=${1:-$SRC/out}; shift || true
mkdir -p "$O"; rm -f "$O"/*.obj
M=$T/msvc
INC="/imsvc $M/crt/include /imsvc $M/sdk/include/ucrt /imsvc $M/sdk/include/um /imsvc $M/sdk/include/shared"
for d in Core/Inc Engine/Inc Render/Inc; do INC="$INC /I$SD/$d"; done
INC="$INC /I$SRC/Inc /I$A/inc /I$A/inc/AL"
# clang has the __m128 operators built in; the define skips the SDK's
# MSVC-only ones in UnX86.h.
DEF="/D__XNAMATHVECTOR_INL__ /D_WINDOWS /DUNICODE=1 /D_UNICODE=1 /DWIN32=1 /DWIN64=1 /D_CRT_SECURE_NO_WARNINGS=1 /DNDEBUG /DALAUDIO_API=__declspec(dllexport) /DAL_LIBTYPE_STATIC_NOT /DENGINE_ARCHITECTURE=\"amd64\""
FLAGS="--target=x86_64-pc-windows-msvc -fms-compatibility-version=19.40 /O2 /MD /EHsc /GR /std:c++17 /W0 /Zc:wchar_t -Wno-everything /utf-8"
for f in "$SRC"/Src/*.cpp "$SRC"/Src/KissFFT/*.cpp; do
  "$T/clang-cl" $FLAGS $INC $DEF "$@" /c "$f" /Fo"$O/$(basename "${f%.cpp}").obj" > "$O/$(basename "$f").log" 2>&1 || { echo "FAIL $f"; grep error "$O/$(basename "$f").log" | head; exit 1; }
done
lld-link /dll /out:"$O/MMOpenAL.dll" /machine:x64 /libpath:$M/crt/lib/x86_64 /libpath:$M/sdk/lib/um/x86_64 /libpath:$M/sdk/lib/ucrt/x86_64 \
  "$O"/*.obj $SD/Core/Lib/x64/Core.lib $SD/Engine/Lib/x64/Engine.lib \
  $A/lib/OpenAL32.lib $A/lib/libxmp.lib $A/lib/sndfile.lib $A/lib/mpg123.lib $A/obj/oggvorbis.lib \
  user32.lib kernel32.lib advapi32.lib winmm.lib ole32.lib oleaut32.lib comsuppw.lib
ls -la "$O/MMOpenAL.dll"
