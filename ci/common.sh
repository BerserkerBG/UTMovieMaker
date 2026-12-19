# Shared by the ci/ scripts. Sourced, not run.
#
#   REPO  repository root (set here)
#   WORK  scratch folder for downloads and builds (default: <repo>/.ci)
#   DL    downloads, kept between runs (default: $WORK/dl)

set -euo pipefail
REPO=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
. "$REPO/ci/inputs.sh"
WORK=${WORK:-$REPO/.ci}
DL=${DL:-$WORK/dl}
mkdir -p "$WORK" "$DL"
WORK=$(cd "$WORK" && pwd)
DL=$(cd "$DL" && pwd)
export WORK DL
JOBS=$(nproc)

say() { printf '\n== %s\n' "$*"; }

# fetch <file> <sha256> <url>...  -> $DL/<file>, verified
fetch() {
  local f=$1 sha=$2 u; shift 2
  if [ -f "$DL/$f" ] && echo "$sha  $DL/$f" | sha256sum -c --status; then return 0; fi
  for u in "$@"; do
    rm -f "$DL/$f.part"
    if curl -fL --retry 3 --retry-delay 5 -sS -o "$DL/$f.part" "$u"; then
      if echo "$sha  $DL/$f.part" | sha256sum -c --status; then mv "$DL/$f.part" "$DL/$f"; return 0; fi
      echo "hash mismatch: $u" >&2
    fi
  done
  rm -f "$DL/$f.part"; echo "could not fetch $f" >&2; return 1
}

# checkout <name> <dest>  -> shallow clone of a GIT_PINS entry, commit verified
# (a server's passing error - an HTTP 500 mid-clone - gets two more tries)
checkout() {
  local name=$1 dest=$2 n url tag commit try
  while read -r n url tag commit; do
    [ "$n" = "$name" ] || continue
    if [ ! -d "$dest/.git" ] || [ "$(git -C "$dest" rev-parse HEAD)" != "$commit" ]; then
      for try in 1 2 3; do
        rm -rf "$dest"
        git -c advice.detachedHead=false clone -q --depth 1 --filter=blob:none ${SPARSE:+--sparse} -b "$tag" "$url" "$dest" && break
        [ "$try" = 3 ] && { echo "$name: could not clone $url" >&2; return 1; }
        echo "$name: clone failed, trying again in $((try * 30)) s" >&2
        sleep $((try * 30))
      done
      [ -z "${SPARSE:-}" ] || git -C "$dest" sparse-checkout set $SPARSE
    fi
    [ "$(git -C "$dest" rev-parse HEAD)" = "$commit" ] || { echo "$name: $tag is not $commit" >&2; return 1; }
    return 0
  done <<< "$GIT_PINS"
  echo "no pin for $name" >&2; return 1
}

# The SDK headers (Core/Engine/Render/... Inc and Lib).
sdk() {
  if [ ! -f "$WORK/sdk/.done" ]; then
    fetch "$SDK_ZIP" "$SDK_SHA" "$UT_REL/$SDK_ZIP"
    rm -rf "$WORK/sdk"; mkdir -p "$WORK/sdk"
    unzip -q "$DL/$SDK_ZIP" -d "$WORK/sdk"
    touch "$WORK/sdk/.done"
  fi
  SDK=$WORK/sdk
}

# Audio headers and the Ogg/Vorbis sources, laid out as MMOpenAL's AUDEXT:
#   inc/  AL/, xmp.h, sndfile.h, mpg123.h, fmt123.h, ogg/, vorbis/
#   ogg/ vorbis/  their source trees
audext() {
  local s=$WORK/src A=$WORK/audext
  mkdir -p "$s"
  checkout openal "$s/openal"; checkout libxmp "$s/libxmp"; checkout sndfile "$s/sndfile"
  checkout ogg "$s/ogg"; checkout vorbis "$s/vorbis"
  fetch "$MPG123_TAR" "$MPG123_SHA" $MPG123_URLS
  rm -rf "$A"; mkdir -p "$A/inc/AL" "$A/inc/ogg" "$A/inc/vorbis"
  cp "$s"/openal/include/AL/*.h "$A/inc/AL/"
  cp "$s"/libxmp/include/xmp.h "$s"/sndfile/include/sndfile.h "$s"/sndfile/include/sndfile.hh "$A/inc/"
  tar xjf "$DL/$MPG123_TAR" -C "$A" --strip-components=3 mpg123-1.33.4/src/include/mpg123.h mpg123-1.33.4/src/include/fmt123.h
  mv "$A/mpg123.h" "$A/fmt123.h" "$A/inc/"
  cp "$s"/ogg/include/ogg/ogg.h "$s"/ogg/include/ogg/os_types.h "$A/inc/ogg/"
  sed -e 's/@INCLUDE_INTTYPES_H@/1/; s/@INCLUDE_STDINT_H@/1/; s/@INCLUDE_SYS_TYPES_H@/1/' \
      -e 's/@SIZE16@/int16_t/; s/@USIZE16@/uint16_t/; s/@SIZE32@/int32_t/; s/@USIZE32@/uint32_t/' \
      -e 's/@SIZE64@/int64_t/; s/@USIZE64@/uint64_t/' \
      "$s"/ogg/include/ogg/config_types.h.in > "$A/inc/ogg/config_types.h"
  cp "$s"/vorbis/include/vorbis/*.h "$A/inc/vorbis/"
  cp -r "$s/ogg" "$A/ogg"; cp -r "$s/vorbis" "$A/vorbis"
  AUDEXT=$A
}

# FFmpeg's source (from the repository) and the NVENC/AMF headers it builds
# with, under FFROOT (default /opt/utmm). FFmpeg keeps its configure line in
# the libraries, so it is built in a fixed folder rather than one that
# depends on the machine.
#   ffsrc <name>  -> FFSRC=$FFROOT/<name>-src, FFINC, PKG_CONFIG_PATH
ffsrc() {
  local s=$WORK/src F=${FFROOT:-/opt/utmm}
  mkdir -p "$F" 2>/dev/null || { sudo mkdir -p "$F" && sudo chown "$(id -u):$(id -g)" "$F"; }
  mkdir -p "$s"
  checkout nvcodec "$s/nvcodec"
  SPARSE=amf/public/include checkout amf "$s/amf"
  rm -rf "$F/inc"; mkdir -p "$F/inc"
  make -s -C "$s/nvcodec" PREFIX="$F/inc" install
  cp -r "$s/amf/amf/public/include" "$F/inc/include/AMF"
  rm -rf "$F/$1-src"; mkdir -p "$F/$1-src"
  tar xJf "$REPO/$FFMPEG_TAR" -C "$F/$1-src" --strip-components=1
  FFROOT=$F
  FFSRC=$F/$1-src
  FFINC=$F/inc/include
  export PKG_CONFIG_PATH=$F/inc/lib/pkgconfig
}

# libva for FFmpeg's VA-API encoders (Linux): 2.14 to build FFmpeg against,
# 2.22 to ship (MMOpenGL/build/build_libva_linux.sh), under FFROOT like
# FFmpeg so no machine's folder ends up in them.
#   vabuild  -> VAOLD=$FFROOT/va214, VASHIP=$FFROOT/va (each with lib/)
vabuild() {
  local s=$WORK/src F=${FFROOT:-/opt/utmm} v
  mkdir -p "$F" 2>/dev/null || { sudo mkdir -p "$F" && sudo chown "$(id -u):$(id -g)" "$F"; }
  mkdir -p "$s"
  checkout libdrm "$s/libdrm"
  checkout libva214 "$s/libva214"
  checkout libva "$s/libva"
  for v in libdrm libva214 libva; do rm -rf "$F/$v-src"; cp -r "$s/$v" "$F/$v-src"; done
  for v in libva214:va214 libva:va; do
    DRMSRC=$F/libdrm-src VASRC=$F/${v%%:*}-src PREFIX=$F/${v#*:} VACFLAGS="-ffile-prefix-map=$F/=" \
      bash "$REPO/MMOpenGL/build/build_libva_linux.sh" > "$WORK/${v#*:}.log" 2>&1 || { tail -40 "$WORK/${v#*:}.log"; return 1; }
  done
  VAOLD=$F/va214
  VASHIP=$F/va
}
