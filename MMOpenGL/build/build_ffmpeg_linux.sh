#!/bin/bash
# Builds the FFmpeg shared libraries MMOpenGL.so loads (LGPL configuration:
# no GPL or non-free parts), with GCC 12 on glibc 2.35 like the game.
#
#   FFSRC=<FFmpeg n7.1.1 source> PREFIX=<install dir> ./build_ffmpeg_linux.sh
#
# Needs nv-codec-headers (PKG_CONFIG_PATH to its ffnvcodec.pc), the AMF
# headers (FFINC) and libva 2.14 (build_libva_linux.sh; its pkgconfig on
# PKG_CONFIG_PATH). NVENC and AMF load the driver's own library at run time;
# VA-API's libva.so.2 and libva-drm.so.2 are loaded by MMOpenGL before
# libavutil (the system's, else the ones in System/MMOpenGL).
# MMOpenGL loads them by full path, libavutil first, so each finds the
# ones before it by soname.
set -e
S=$(cd "${FFSRC:?set FFSRC to the FFmpeg source folder}" && pwd)
P=${PREFIX:?set PREFIX to the install folder}
B=${BUILD:-$P.build}; mkdir -p "$B"; cd "$B"
"$S"/configure --prefix="$P" --cc=${CC:-gcc-12} \
  --enable-shared --disable-static --disable-programs --disable-doc \
  --disable-debug --disable-network --disable-autodetect --enable-pthreads --disable-everything \
  --disable-avdevice --disable-avfilter --disable-swresample \
  --disable-postproc --enable-ffnvcodec --enable-nvenc --enable-amf --enable-vaapi \
  --enable-encoder=magicyuv,utvideo,ffv1,prores_ks,dnxhd,h264_nvenc,hevc_nvenc,av1_nvenc,h264_amf,hevc_amf,av1_amf,h264_vaapi,hevc_vaapi,av1_vaapi,mpeg4,aac,pcm_s16le,pcm_s24le,flac \
  --enable-muxer=avi,mov,matroska,mp4 --enable-protocol=file \
  --extra-cflags="-I${FFINC:-/usr/local/include} ${FFCFLAGS:-}" \
  --extra-ldflags="-static-libgcc"
make -j$(nproc)
make install
strip --strip-unneeded "$P"/lib/lib*.so.*.*
