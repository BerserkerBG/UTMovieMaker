#!/bin/bash
# Assembles the release zips.
#
#   ci/package.sh <version> <windows dir> <linux dir> <dir with UTMovieMaker.u> <dist dir>
#
# <version> is the release tag (v097); it has to match the version in the
# source. Each zip is flat: its files go straight into UnrealTournament/System.
. "$(dirname "$0")/common.sh"
V=${1:?version}; WIN=$(cd "${2:?}" && pwd); LIN=$(cd "${3:?}" && pwd); UD=$(cd "${4:?}" && pwd)
DIST=$(mkdir -p "${5:?dist dir}" && cd "$5" && pwd)
bash "$REPO/ci/version.sh" "$V"

stage() {  # stage <dir> <binaries dir>
  local S=$1 B=$2
  rm -rf "$S"; mkdir -p "$S/MMOpenGL"
  cp -r "$B"/. "$S/"
  mkdir -p "$S/MMOpenGL/CustomShaders"
  cp "$REPO"/MMOpenGL/CustomShaders/*.glsl "$REPO"/MMOpenGL/CustomShaders/ReadMe.txt "$S/MMOpenGL/CustomShaders/"
  cp "$UD/UTMovieMaker.u" "$REPO/UTMovieMaker/UTMovieMaker.int" "$S/"
  cp "$REPO"/MMOpenGL/System/*.int "$REPO"/MMOpenAL/System/*.int "$S/"
  cp "$REPO/UTMovieMaker_Readme.txt" "$S/"
  cp "$REPO/MMOpenGL/README.txt" "$S/MMOpenGL_Readme.txt"
  cp "$REPO/MMOpenAL/README.txt" "$S/MMOpenAL_Readme.txt"
  cp "$REPO"/MMOpenGL/ThirdParty/FFmpeg/FFmpeg_LICENSE.txt "$REPO"/MMOpenGL/ThirdParty/FFmpeg/FFmpeg_README.txt "$S/MMOpenGL/"
  [ ! -f "$S/MMOpenGL/libva.so.2" ] || cp "$REPO/MMOpenGL/ThirdParty/libva/libva_LICENSE.txt" "$S/MMOpenGL/"
  # Fixed timestamps and order, so the same files give the same zip.
  find "$S" -exec touch -h -d "$(git -C "$REPO" log -1 --format=%cI 2>/dev/null || echo 2000-01-01T00:00:00Z)" {} +
}
zipdir() {  # zipdir <dir> <zip>
  rm -f "$2"
  (cd "$1" && find . -type f | sed 's|^\./||' | LC_ALL=C sort | zip -q -X -9 -@ "$2")
}

rm -f "$DIST"/*.zip
stage "$WORK/stage-win" "$WIN"; zipdir "$WORK/stage-win" "$DIST/UTMovieMaker-${V}_64bit_Windows.zip"
stage "$WORK/stage-linux" "$LIN"; zipdir "$WORK/stage-linux" "$DIST/UTMovieMaker-${V}_64bit_Linux.zip"
# (the source: GitHub's own "Source code" downloads of the release, FFmpeg's
# source included, from MMOpenGL/ThirdParty/FFmpeg)
(cd "$DIST" && sha256sum *.zip)
for z in "$DIST"/*_64bit_*.zip; do echo "--- $(basename "$z")"; unzip -l "$z" | tail -n +4 | head -n -2; done
