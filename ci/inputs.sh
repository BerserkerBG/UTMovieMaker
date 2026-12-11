# Pinned build inputs. Every download is checked against the hash below and
# every git checkout against its commit, so a release can only be built from
# these exact files.

UT_PATCH=469f-rc7
UT_REL=https://github.com/OldUnreal/UnrealTournamentPatches/releases/download/v469f-rc7

SDK_ZIP=OldUnreal-UTPatch469f-SDK-Windows.zip
SDK_SHA=07d18e085ee10e1912296dab20d320b9601f292da85cf927c9c4a1ae46e88e92
LINUX_TAR=OldUnreal-UTPatch469f-Linux-amd64.tar.bz2
LINUX_SHA=bcd45160ab25752b33b88f155bf102a6fe6f9c7cff3e60a5c8b71a39848c4499
WIN_ZIP=OldUnreal-UTPatch469f-Windows-amd64.zip
WIN_SHA=b32335f3d37091c3e3b994aa3249372403af8fe6a42b952c30a5ac84a3428114

# UT GOTY CD 1, for the few retail packages udemo needs to load when
# UTMovieMaker.u is compiled (nothing from it is shipped).
UT_ISO=UT_GOTY_CD1.ISO
UT_ISO_SHA=e184984ca88f001c5ddd52035d76cd64e266e26c74975161b5ed72366c74704f
UT_ISO_URLS="https://files.oldunreal.net/UT_GOTY_CD1.ISO https://files2.oldunreal.net/UT_GOTY_CD1.ISO https://files3.oldunreal.net/UT_GOTY_CD1.ISO https://archive.org/download/ut-goty/UT_GOTY_CD1.iso"
UT_ISO_FILES="Textures/Palettes.utx Sounds/Announcer.uax Sounds/BossVoice.uax Sounds/Female1Voice.uax Sounds/Female2Voice.uax Sounds/Male1Voice.uax Sounds/Male2Voice.uax"

# MSVC CRT and Windows SDK headers/libraries, fetched from Microsoft by xwin.
XWIN_VER=0.7.0
XWIN_TAR=xwin-0.7.0-x86_64-unknown-linux-musl.tar.gz
XWIN_URL=https://github.com/Jake-Shadle/xwin/releases/download/0.7.0/xwin-0.7.0-x86_64-unknown-linux-musl.tar.gz
XWIN_SHA=f1bffe5319728fca9cde5bb03fcb6c88cdf44922bd003fca8b4b9ce5b6f259d2
WINSDK_VER=10.0.22621

MPG123_TAR=mpg123-1.33.4.tar.bz2
MPG123_URLS="https://www.mpg123.de/download/mpg123-1.33.4.tar.bz2 https://downloads.sourceforge.net/project/mpg123/mpg123/1.33.4/mpg123-1.33.4.tar.bz2"
MPG123_SHA=3ae8c9ff80a97bfc0e22e89fbcd74687eca4fc1db315b12607f27f01cb5a47d9

# name  repository  tag  commit
GIT_PINS="
sdl3      https://github.com/libsdl-org/SDL                       release-3.2.24  a8589a84226a6202831a3d49ff4edda4acab9acd
glm       https://github.com/g-truc/glm                           1.0.1           0af55ccecd98d4e5a8d1fad7de25ba429d60e863
openal    https://github.com/kcat/openal-soft                     1.24.3          dc7d7054a5b4f3bec1dc23a42fd616a0847af948
libxmp    https://github.com/libxmp/libxmp                        libxmp-4.7.0    8a4fdf7d09aedc921de537853b59e1d15b534f24
sndfile   https://github.com/libsndfile/libsndfile                1.2.2           72f6af15e8f85157bd622ed45b979025828b7001
ogg       https://github.com/xiph/ogg                             v1.3.6          be05b13e98b048f0b5a0f5fa8ce514d56db5f822
vorbis    https://github.com/xiph/vorbis                          v1.3.7          0657aee69dec8508a0011f47f3b69d7538e9d262
nvcodec   https://github.com/FFmpeg/nv-codec-headers              n12.2.72.0      c69278340ab1d5559c7d7bf0edf615dc33ddbba7
amf       https://github.com/GPUOpen-LibrariesAndSDKs/AMF         v1.4.36         16f7d73e0b45c473e903e46981ed0b91efc4c091
libdrm    https://gitlab.freedesktop.org/mesa/drm.git               libdrm-2.4.124  38ec7dbd4df3141441afafe5ac62dfc9df36a77e
libva214  https://github.com/intel/libva                          2.14.0          eec9f7132d4677575f929fc1dd3babc349cc56da
libva     https://github.com/intel/libva                          2.22.0          217da1c28336d6a7e9c0c4cb8f1c303968a675f1
"

FFMPEG_TAR=MMOpenGL/ThirdParty/FFmpeg/FFmpeg-n7.1.1-source.tar.xz
