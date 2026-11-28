#!/bin/bash
# Builds the FFmpeg DLLs MMOpenGL loads (LGPL configuration: no GPL
# or non-free parts), cross-compiled with MinGW-w64.
#
#   FFSRC=<FFmpeg n7.1.1 source> PREFIX=<install dir> ./build_ffmpeg.sh
#
# Needs nv-codec-headers and the AMF headers on the include path (FFINC).
set -e
cd "${FFSRC:?set FFSRC to the FFmpeg source folder}"
P=${PREFIX:?set PREFIX to the install folder}
./configure --prefix="$P" --target-os=mingw32 --arch=x86_64 \
  --cross-prefix=x86_64-w64-mingw32- --pkg-config=pkg-config --pkg-config-flags=--static \
  --enable-shared --disable-static --disable-programs --disable-doc \
  --disable-debug --disable-network --disable-autodetect \
  --disable-pthreads --enable-w32threads --disable-everything \
  --disable-avdevice --disable-avfilter --disable-swresample \
  --disable-postproc --enable-ffnvcodec --enable-nvenc --enable-amf --enable-mediafoundation \
  --enable-encoder=magicyuv,utvideo,ffv1,prores_ks,dnxhd,h264_nvenc,hevc_nvenc,av1_nvenc,h264_amf,hevc_amf,av1_amf,h264_mf,hevc_mf,mpeg4,aac,pcm_s16le,pcm_s24le,flac \
  --enable-muxer=avi,mov,matroska,mp4 --enable-protocol=file \
  --extra-cflags="-I${FFINC:-/usr/local/include} ${FFCFLAGS:-}" \
  --extra-ldflags="-static-libgcc -static"
make -j8
make install
x86_64-w64-mingw32-strip --strip-unneeded "$P"/bin/*.dll
