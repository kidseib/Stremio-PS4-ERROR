#!/bin/bash
# Builds FFmpeg for the PS4 (OpenOrbis) as static libraries with just what
# Stremio PS4 needs: common containers (MKV, MP4, TS...), video and audio
# decoders, subtitles, WebP (artwork), swscale/swresample. Ordinary input comes
# through our own AVIOContext (HTTPS via libSceHttp). FFmpeg's own HTTP/HLS is
# used for playlists and segments, which a single range reader cannot fetch.
# mbedTLS adds verified HTTPS/TLS for those requests; its PS4 package is pinned
# below (the same OpenOrbis mbedTLS build used by PlayfinPS4).
# x86 assembly (nasm) matters: HEVC is several times slower without it.
#
#   tools/build_ffmpeg_ps4.sh     -> ffmpeg_ps4/install/{include,lib}
# (outside build_ps4, so `make -f Makefile.ps4 clean` keeps it)
#
# Needs OO_PS4_TOOLCHAIN, clang/lld/llvm-ar and nasm.
set -e
VERSION=7.1
SHA256=40973d44970dbc83ef302b0609f2e74982be2d85916dd2ee7472d30678a7abe6
MBEDTLS_PKG=ps4-openorbis-mbedtls-3.6.7-2-any.pkg.tar.gz
MBEDTLS_SHA256=39c9a8d069462a6ddb108623151b2effbf0172cda97408ae711f7c19658c9320
MBEDTLS_URL=https://github.com/LowganDev/PlayfinPS4/releases/download/deps/$MBEDTLS_PKG
HERE="$(cd "$(dirname "$0")/.." && pwd)"
WORK="$HERE/ffmpeg_ps4/src"
PREFIX="$HERE/ffmpeg_ps4/install"
MBEDTLS_PREFIX="$HERE/mbedtls_ps4/install"
OO=$OO_PS4_TOOLCHAIN
mkdir -p "$WORK" "$MBEDTLS_PREFIX"

if [ ! -f "$MBEDTLS_PREFIX/lib/libmbedtls.a" ]; then
  mkdir -p "$HERE/mbedtls_ps4"
  if [ ! -f "$HERE/mbedtls_ps4/$MBEDTLS_PKG" ]; then
    curl -fsSL -o "$HERE/mbedtls_ps4/$MBEDTLS_PKG" "$MBEDTLS_URL"
  fi
  echo "$MBEDTLS_SHA256  $HERE/mbedtls_ps4/$MBEDTLS_PKG" | sha256sum -c -
  tar xzf "$HERE/mbedtls_ps4/$MBEDTLS_PKG" -C "$HERE/mbedtls_ps4"
  rm -rf "$MBEDTLS_PREFIX"
  mkdir -p "$MBEDTLS_PREFIX"
  # Some Playfin dependency archives carry a root/ prefix and some do not.
  src="$HERE/mbedtls_ps4/root/opt/pacbrew/ps4/openorbis/usr"
  [ -d "$src" ] || src="$HERE/mbedtls_ps4/opt/pacbrew/ps4/openorbis/usr"
  cp -a "$src/." "$MBEDTLS_PREFIX/"
  rm -rf "$HERE/mbedtls_ps4/root" "$HERE/mbedtls_ps4/opt" "$HERE/mbedtls_ps4/.BUILDINFO" \
         "$HERE/mbedtls_ps4/.MTREE" "$HERE/mbedtls_ps4/.PKGINFO"
fi

mkdir -p "$MBEDTLS_PREFIX/lib/pkgconfig"
cat > "$MBEDTLS_PREFIX/lib/pkgconfig/mbedtls.pc" <<PC
prefix=$MBEDTLS_PREFIX
exec_prefix=${prefix}
libdir=${exec_prefix}/lib
includedir=${prefix}/include

Name: mbedtls
Description: mbedTLS for PlayStation 4
Version: 3.6.7
Libs: -L${libdir} -lmbedtls -lmbedx509 -lmbedcrypto
Cflags: -I${includedir}
PC
cd "$WORK"
if [ ! -d ffmpeg-$VERSION ]; then
  curl -fsSL -o ffmpeg-$VERSION.tar.xz https://ffmpeg.org/releases/ffmpeg-$VERSION.tar.xz
  echo "$SHA256  ffmpeg-$VERSION.tar.xz" | sha256sum -c -
  tar xf ffmpeg-$VERSION.tar.xz
fi
cd ffmpeg-$VERSION
ARCH="--target=x86_64-pc-freebsd12-elf"
CFLAGS="$ARCH -fPIC -funwind-tables -D__PS4__ -D__OPENORBIS__ -D__BSD_VISIBLE -D_BSD_SOURCE -isysroot $OO -isystem $OO/include -I$MBEDTLS_PREFIX/include"
LDFLAGS="$ARCH -fuse-ld=lld -nostdlib -Wl,-m,elf_x86_64 -Wl,-pie -Wl,--script=$OO/link.x -Wl,--eh-frame-hdr -L$OO/lib -L$MBEDTLS_PREFIX/lib $OO/lib/crt1.o"
LIBS="-lc -lkernel -lclang_rt.builtins-x86_64 -lmbedtls -lmbedx509 -lmbedcrypto"
PKG_CONFIG_PATH="$MBEDTLS_PREFIX/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}" \
./configure --prefix="$PREFIX" \
  --enable-cross-compile --arch=x86_64 --target-os=freebsd \
  --cc=clang --cxx=clang++ --host-cc=clang --ar=llvm-ar --ranlib=llvm-ranlib --nm=llvm-nm --strip=llvm-strip \
  --extra-cflags="$CFLAGS" --extra-ldflags="$LDFLAGS" --extra-libs="$LIBS" \
  --disable-shared --enable-static --enable-pic \
  --disable-programs --disable-doc --disable-debug --disable-autodetect \
  --disable-avdevice --disable-avfilter \
  --disable-everything \
  --enable-network --enable-version3 --enable-mbedtls --enable-protocol=file,http,https,tcp,tls,crypto,httpproxy \
  --enable-demuxer=matroska,mov,mpegts,avi,flv,ogg,wav,mp3,aac,ac3,eac3,hls,webm_dash_manifest \
  --enable-decoder=h264,hevc,mpeg4,mpeg2video,vp8,vp9,av1 \
  --enable-decoder=aac,aac_latm,ac3,eac3,mp3,mp2,opus,vorbis,flac,dca,truehd,mlp,alac,pcm_s16le,pcm_s24le,pcm_s32le,pcm_f32le \
  --enable-decoder=subrip,ass,ssa,webvtt,mov_text,dvd_subtitle,hdmv_pgs_subtitle \
  --enable-decoder=webp \
  --enable-parser=h264,hevc,mpeg4video,mpegvideo,vp8,vp9,av1,aac,aac_latm,ac3,mpegaudio,opus,vorbis,flac,dca,mlp \
  --enable-bsf=h264_mp4toannexb,hevc_mp4toannexb,aac_adtstoasc,extract_extradata \
  --enable-swscale --enable-swresample \
  --x86asmexe=nasm

# av_cpu_count's sysctl path isn't usable on PS4 (same fix as PacBrew's
# recipe); the player sets its thread count itself.
sed -i 's|^#define HAVE_SYSCTL 1|#define HAVE_SYSCTL 0|' config.h
make -j"$(nproc)"
make install
echo "FFmpeg for PS4 installed in $PREFIX"
