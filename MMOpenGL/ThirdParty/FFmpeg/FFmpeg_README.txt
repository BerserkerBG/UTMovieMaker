FFmpeg libraries used by MMOpenGL for video takes
=================================================
Windows: avcodec-61.dll, avformat-61.dll, avutil-59.dll, swscale-8.dll
Linux:   libavcodec.so.61, libavformat.so.61, libavutil.so.59, libswscale.so.8

These are the FFmpeg libraries (https://ffmpeg.org), version 7.1.1 (git tag
n7.1.1), unchanged, built as shared libraries for 64-bit Windows and 64-bit
Linux. FFmpeg is licensed under the GNU Lesser General Public License
version 2.1 or later; the licence text is in FFmpeg_LICENSE.txt. These
builds have no GPL or non-free parts (configure reported "License: LGPL
version 2.1 or later").

MMOpenGL loads them by name from System/MMOpenGL/ when a video take
begins; they can be replaced by your own build of the same FFmpeg version
(same file names), or removed - then only the video formats are
unavailable.

The complete source code for these builds comes with UTMovieMaker's source,
at Source/MMOpenGL/ThirdParty/FFmpeg/FFmpeg-n7.1.1-source.tar.xz (FFmpeg's
own n7.1.1 tag, unchanged); it is also at
https://github.com/FFmpeg/FFmpeg/tree/n7.1.1 .
NVENC support uses the nv-codec-headers n12.2.72.0 (MIT licence,
https://github.com/FFmpeg/nv-codec-headers). AMD support (AMF) uses the
headers of AMD's AMF SDK (MIT licence, https://github.com/GPUOpen-LibrariesAndSDKs/AMF,
amf/public/include); the encoder itself is AMD's driver (amfrt64.dll on
Windows, libamfrt64.so.1 on Linux), loaded only when an AMD format is
used. NVENC likewise loads NVIDIA's driver library. Media Foundation
(Windows only) is Windows' own. VA-API (Linux only) is built against
libva 2.14 (MIT licence, https://github.com/intel/libva), so it runs with
the system's libva 2.14 or later; libva 2.22 comes with MMOpenGL for
systems without one (System/MMOpenGL/libva_LICENSE.txt). The encoder
itself is the system's VA driver (Mesa's for AMD, Intel's).

Windows, built on Linux with the MinGW-w64 GCC 13 cross compiler:

  ./configure --target-os=mingw32 --arch=x86_64 \
    --cross-prefix=x86_64-w64-mingw32- --pkg-config-flags=--static \
    --enable-shared --disable-static --disable-programs --disable-doc \
    --disable-debug --disable-network --disable-autodetect \
    --disable-pthreads --enable-w32threads --disable-everything \
    --disable-avdevice --disable-avfilter --disable-swresample \
    --disable-postproc --enable-ffnvcodec --enable-nvenc --enable-amf \
    --enable-mediafoundation \
    --enable-encoder=magicyuv,utvideo,ffv1,prores_ks,dnxhd,h264_nvenc,hevc_nvenc,av1_nvenc,h264_amf,hevc_amf,av1_amf,h264_mf,hevc_mf,mpeg4,aac,pcm_s16le,pcm_s24le,flac \
    --enable-muxer=avi,mov,matroska,mp4 --enable-protocol=file \
    --extra-cflags="-I<AMF include folder, as AMF/...>" \
    --extra-ldflags="-static-libgcc -static"
  make && make install
  x86_64-w64-mingw32-strip --strip-unneeded *.dll

Linux, built with GCC 12 on Ubuntu 22.04 (glibc 2.35, as the game):

  ./configure --cc=gcc-12 \
    --enable-shared --disable-static --disable-programs --disable-doc \
    --disable-debug --disable-network --disable-autodetect \
    --enable-pthreads --disable-everything \
    --disable-avdevice --disable-avfilter --disable-swresample \
    --disable-postproc --enable-ffnvcodec --enable-nvenc --enable-amf --enable-vaapi \
    --enable-encoder=magicyuv,utvideo,ffv1,prores_ks,dnxhd,h264_nvenc,hevc_nvenc,av1_nvenc,h264_amf,hevc_amf,av1_amf,h264_vaapi,hevc_vaapi,av1_vaapi,mpeg4,aac,pcm_s16le,pcm_s24le,flac \
    --enable-muxer=avi,mov,matroska,mp4 --enable-protocol=file \
    --extra-cflags="-I<AMF include folder, as AMF/...>" \
    --extra-ldflags="-static-libgcc"
  make && make install
  strip --strip-unneeded lib*.so.*.*
  (each installed under its soname: libavcodec.so.61 and so on)
