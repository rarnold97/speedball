# syntax=docker/dockerfile:1.7
ARG ARM=linux/arm/v7
FROM --platform=$BUILDPLATFORM ubuntu:24.04@sha256:2cdbdced2e493da98397988c0b9d4da21e8d4e4294a9bda51ee17d2df95e246a AS host
RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates build-essential binutils-arm-linux-gnueabihf flex bison gawk \
    libgmp-dev libmpfr-dev libmpc-dev texinfo xz-utils curl git cmake ninja-build \
    pkg-config python3 qemu-user && rm -rf /var/lib/apt/lists/*

FROM --platform=$ARM debian:buster-slim@sha256:b7caad7768d13eb44beeddb12eca37677b3c48e606fc301e30b1714d088e3629 AS runtime
COPY --from=host /etc/ssl/certs/ca-certificates.crt /etc/ssl/certs/ca-certificates.crt
# Keep apt signature and package hash verification; freeze both archived indexes.
RUN <<'EOF'
set -eu
printf '%s\n' 'deb https://archive.debian.org/debian buster main' \
    'deb https://archive.debian.org/debian-security buster/updates main' >/etc/apt/sources.list
apt-get -o Acquire::Check-Valid-Until=false update
sha256sum -c <<'SUMS'
d2126c57347cfe5ca81d912ddfecc02e9a741c6e100d8d8295b735f979bc1a9d  /var/lib/apt/lists/archive.debian.org_debian_dists_buster_InRelease
5a9bda70b67ba71088bc7576dd6ee078f75428ea6291ca7b22ac7d79a9ec73e8  /var/lib/apt/lists/archive.debian.org_debian-security_dists_buster_updates_InRelease
SUMS
apt-get install -y --no-install-recommends binutils python3 libasound2 libudev1 libdrm2 libgbm1 libegl1 libgles2
python3 -c 'import ctypes, sys; assert sys.version_info[:2] == (3, 7) and ctypes.sizeof(ctypes.c_void_p) == 4'
test "$(getconf GNU_LIBC_VERSION)" = 'glibc 2.28'
test "$(dpkg --print-architecture)" = armhf
EOF
# Run the same dlopen probe as the embedded offline installer.
COPY installer.py /opt/installer.py

FROM runtime AS sysroot
RUN apt-get install -y --no-install-recommends libc6-dev libasound2-dev libudev-dev \
    libdrm-dev libgbm-dev libegl1-mesa-dev libgles2-mesa-dev zlib1g-dev

FROM host AS compiler
COPY --from=sysroot /lib/ /opt/buster/lib/
COPY --from=sysroot /usr/lib/ /opt/buster/usr/lib/
COPY --from=sysroot /usr/include/ /opt/buster/usr/include/
COPY --from=sysroot /usr/share/pkgconfig/ /opt/buster/usr/share/pkgconfig/
COPY --from=sysroot /usr/share/doc/zlib1g/copyright /opt/notices/zlib
# Absolute Debian symlinks (notably the loader) must resolve inside the sysroot.
RUN python3 - <<'PY'
import os
from pathlib import Path
root = Path('/opt/buster')
for path in root.rglob('*'):
    if path.is_symlink() and (link := path.readlink()).is_absolute():
        path.unlink()
        path.symlink_to(os.path.relpath(root / link.relative_to('/'), path.parent))
PY

# Build the target runtimes too. An Ubuntu cross libstdc++.a can still reference
# recent glibc entry points, even when linked with -static-libstdc++.
RUN <<'EOF'
set -eu
cd /tmp
curl -fLSs --retry 4 https://gcc.gnu.org/pub/gcc/releases/gcc-14.2.0/gcc-14.2.0.tar.xz -o gcc.tar.xz
echo '932bdef0cda94bacedf452ab17f103c0cb511ff2cec55e9112fc0328cbf1d803b42595728ea7b200e0a057c03e85626f937012e49a7515bc5dd256b2bf4bc396  gcc.tar.xz' | sha512sum -c -
tar xf gcc.tar.xz
cp gcc-14.2.0/COPYING3 gcc-14.2.0/COPYING.RUNTIME /opt/notices/
mkdir gcc-build
cd gcc-build
CFLAGS='-O1 -g0' CXXFLAGS='-O1 -g0' ../gcc-14.2.0/configure \
    --prefix=/opt/gcc --target=arm-linux-gnueabihf --with-sysroot=/opt/buster \
    --with-as=/usr/bin/arm-linux-gnueabihf-as --with-ld=/usr/bin/arm-linux-gnueabihf-ld \
    --enable-multiarch --disable-multilib --with-arch=armv7-a --with-fpu=neon-vfpv4 --with-float=hard \
    --enable-languages=c,c++ --enable-threads=posix --disable-bootstrap --disable-nls \
    --disable-shared --disable-werror --disable-lto --disable-libsanitizer
make -j3 all-gcc all-target-libgcc all-target-libstdc++-v3
make install-gcc install-target-libgcc install-target-libstdc++-v3
cd /tmp
rm -rf gcc-build gcc-14.2.0 gcc.tar.xz
EOF
ENV PATH=/opt/gcc/bin:$PATH
COPY armhf.cmake /opt/armhf.cmake

FROM compiler AS builder
COPY required-kmsdrm.h /opt/required-kmsdrm.h
# The seven conanfile.txt versions, pinned to upstream commits. Install into
# the target prefix only; the source and intermediate builds stay out of it.
RUN <<'EOF'
set -eu
build() {
    project=$1 revision=$2 notice=$3
    shift 3
    name=${project##*/}
    mkdir /tmp/source
    curl -fLSs --retry 4 "https://codeload.github.com/$project/tar.gz/$revision" -o /tmp/source.tar.gz
    tar -xf /tmp/source.tar.gz --strip-components=1 -C /tmp/source
    cp "/tmp/source/$notice" "/opt/notices/$name"
    case $name in
        SDL_mixer) cp /tmp/source/src/codecs/minimp3/LICENSE /opt/notices/minimp3 ;;
        spdlog) sed -n '1, /\*\//p' /tmp/source/include/spdlog/fmt/bundled/format.h >/opt/notices/fmt ;;
    esac
    cmake -S /tmp/source -B /tmp/build -G Ninja --toolchain /opt/armhf.cmake \
        -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DCMAKE_INSTALL_PREFIX=/usr/local \
        -DCMAKE_INSTALL_LIBDIR=lib "$@"
    cmake --build /tmp/build --parallel 3
    if [ "$name" = SDL ]; then
        # Expand only mandatory lookups; the loader object also contains optional names.
        cc -E -P -x c -include /opt/required-kmsdrm.h /tmp/source/src/video/kmsdrm/SDL_kmsdrmsym.h > /tmp/symbols
        LC_ALL=C sort -u /tmp/symbols | sed "/^ *$/d" > /opt/kmsdrm-symbols.txt
        test -s /opt/kmsdrm-symbols.txt
    fi
    DESTDIR=/opt/buster cmake --install /tmp/build
    rm -rf /tmp/source /tmp/build /tmp/source.tar.gz
}
# SDL 2.32.10 and SDL_mixer 2.8.1 (built-in minimp3)
build libsdl-org/SDL 5d249570393f7a37e037abf22cd6012a4cc56a71 LICENSE.txt \
    -DSDL_STATIC=ON -DSDL_SHARED=OFF -DSDL_TEST=OFF -DSDL_RPI=OFF -DSDL_VULKAN=OFF \
    -DSDL_X11=OFF -DSDL_WAYLAND=OFF -DSDL_OPENGL=OFF -DSDL_OPENGLES=ON \
    -DSDL_KMSDRM=ON -DSDL_KMSDRM_SHARED=ON -DSDL_ALSA=ON -DSDL_ALSA_SHARED=ON \
    -DSDL_LIBUDEV=ON -DSDL_JOYSTICK=ON -DSDL_HIDAPI=ON -DSDL_VIRTUAL_JOYSTICK=ON \
    -DSDL_DBUS=OFF -DSDL_IBUS=OFF -DSDL_PIPEWIRE=OFF -DSDL_PULSEAUDIO=OFF
build libsdl-org/SDL_mixer 171eb2d420d5643e4ee11514a06e04a41a463bbd LICENSE.txt \
    -DSDL2MIXER_VENDORED=OFF -DSDL2MIXER_SAMPLES=OFF -DSDL2MIXER_CMD=OFF \
    -DSDL2MIXER_MP3_MINIMP3=ON -DSDL2MIXER_MP3_MPG123=OFF -DSDL2MIXER_FLAC=OFF \
    -DSDL2MIXER_MOD=OFF -DSDL2MIXER_MIDI=OFF -DSDL2MIXER_OPUS=OFF \
    -DSDL2MIXER_VORBIS=OFF -DSDL2MIXER_WAVPACK=OFF
# libpng 1.6.50, GLM 1.0.1, spdlog 1.15.3, JSON 3.12.0, GTest 1.17.0
build pnggroup/libpng 2b978915d82377df13fcbb1fb56660195ded868a LICENSE \
    -DPNG_SHARED=OFF -DPNG_STATIC=ON -DPNG_TESTS=OFF -DPNG_TOOLS=OFF
build g-truc/glm 0af55ccecd98d4e5a8d1fad7de25ba429d60e863 copying.txt -DGLM_BUILD_TESTS=OFF -DGLM_BUILD_LIBRARY=OFF
build gabime/spdlog 6fa36017cfd5731d617e1a934f0e5ea9c4445b13 LICENSE -DSPDLOG_BUILD_EXAMPLE=OFF
build nlohmann/json 55f93686c01528224f448c19128836e7df245f72 LICENSE.MIT -DJSON_BuildTests=OFF
build google/googletest 52eb8108c5bdec04579160ae17225d66034bd723 LICENSE -DBUILD_GMOCK=OFF
EOF
