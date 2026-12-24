#!/usr/bin/env bash
set -euo pipefail
inside=false
if [[ ${1:-} == --inside ]]; then inside=true; shift; fi
[[ $# == 3 ]] || { echo 'Usage: build-and-test.sh STAGE VERSION OUTPUT_DIRECTORY' >&2; exit 2; }
repo=$(cd "$(dirname "$0")/../.." && pwd)
cd "$repo"
case $1 in
    steamdeck-x86_64) stage=steamdeck; machine=x86_64; docker_arch=amd64 ;;
    ubuntu-amd64) stage=ubuntu; target=ubuntu:24.04; arch=amd64; machine=x86_64; docker_arch=amd64 ;;
    debian-arm64) stage=debian; target=debian:12-slim; arch=arm64; machine=aarch64; docker_arch=arm64 ;;
    el9-x86_64) stage=el9; target=rockylinux/rockylinux:9; arch=x86_64; machine=x86_64; docker_arch=amd64 ;;
    *) echo "Unknown Linux stage: $1" >&2; exit 2 ;;
esac
version=$(python3 packaging/release_assets.py version --version "$2")
if [[ $stage == el9 ]]; then
    rpm_version=$(python3 packaging/release_assets.py version --version "$version" --field rpm_version)
    rpm_release=$(python3 packaging/release_assets.py version --version "$version" --field rpm_release)
    package_version="$rpm_version-$rpm_release.el9"
elif [[ $stage != steamdeck ]]; then
    package_version=$(python3 packaging/release_assets.py version --version "$version" --field debian)
fi
name=$(python3 packaging/release_assets.py names --version "$version" --stage "$1")
mkdir -p "$3"
output=$(cd "$3" && pwd)

if [[ $inside == false ]]; then
    image="speedball-build-$1"
    builder=$stage
    if [[ $stage == steamdeck ]]; then builder=debian; fi
    docker build --platform "linux/$docker_arch" --target "$builder" -t "$image" packaging/linux
    docker run --rm --platform "linux/$docker_arch" -v "$repo:/src:ro" -v "$output:/out" \
        "$image" bash /src/packaging/linux/build-and-test.sh --inside "$1" "$version" /out
    if [[ $stage == steamdeck ]]; then
        docker build --platform linux/amd64 --target deck-smoke -t speedball-deck-smoke packaging/linux
        docker run --rm --platform linux/amd64 --network none -v "$repo/packaging/steamdeck:/tools:ro" \
            -v "$output:/out:ro" speedball-deck-smoke bash /tools/smoke-install.sh "/out/$name"
        exit
    fi
    docker run --rm --platform "linux/$docker_arch" -v "$repo/packaging/linux:/tools:ro" -v "$output:/out:ro" \
        "$target" bash /tools/smoke-install.sh "/out/$name" "$arch" "$package_version"
    exit
fi

[[ $(uname -m) == "$machine" ]]
if [[ $stage == el9 ]]; then
    # shellcheck disable=SC1091
    source /opt/rh/gcc-toolset-13/enable
fi
git config --global --add safe.directory "$repo/extern/Hazel"
work=$(mktemp -d /tmp/speedball.XXXXXXXX)
conan profile detect --exist-ok
# Use X11 (also available via XWayland) and ALSA. Avoid depending on builder-only audio or window stacks.
options=(-o '*:shared=False')
configure=(-DCMAKE_BUILD_TYPE=Release)
if [[ $stage == steamdeck ]]; then
    # Use SteamOS's ALSA configuration and audio plugins.
    options+=(-o 'libalsa/*:shared=True')
    configure+=(-DSPEEDBALL_STEAM_DECK=ON)
fi
conan install . -of "$work/deps" -s compiler.cppstd=23 -s build_type=Release \
    "${options[@]}" -o 'sdl/*:pulse=False' -o 'sdl/*:wayland=False' -o 'sdl/*:libunwind=False' \
    -c 'tools.cmake.cmaketoolchain:user_presets=' --build=missing --format=json --out-file "$work/conan-graph.json"
cmake -S . -B "$work/build" -G Ninja "${configure[@]}" \
    -DCMAKE_TOOLCHAIN_FILE="$work/deps/conan_toolchain.cmake" \
    '-DCMAKE_EXE_LINKER_FLAGS=-static-libstdc++ -static-libgcc'
cmake --build "$work/build" --parallel 3
SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0x0000/0x0000 ctest --test-dir "$work/build" --output-on-failure --no-tests=error
stage_root="$work/stage"
cmake --install "$work/build" --prefix "$stage_root/usr"
cd "$stage_root/usr"
readelf -d bin/speedball > "$work/imports.txt"
if grep -Eq 'RUNPATH|RPATH|\[(libSDL|libpng|libspdlog|libfmt)' "$work/imports.txt"; then
    echo 'Unexpected developer path or game-library import:' >&2
    cat "$work/imports.txt" >&2
    exit 1
fi
if [[ $stage == steamdeck ]]; then
    readelf -h bin/speedball | grep -q 'Machine:.*X86-64'
    nm bin/speedball > "$work/symbols.txt"
    for backend in X11_bootstrap ALSA_bootstrap SDL_UDEV_Init SDL_LINUX_JoystickDriver; do
        grep -q " $backend$" "$work/symbols.txt" || { echo "Missing SDL backend: $backend" >&2; exit 1; }
    done
    mkdir Speedball
    mv bin Speedball/game
    cp "$repo"/packaging/steamdeck/{install.sh,README.txt} Speedball/
    python3 "$repo/packaging/dependency_notices.py" "$work/conan-graph.json" Speedball/game/licenses
    tar --owner=0 --group=0 -cf - Speedball | gzip -1 > "$output/$name"
    exit
fi
mkdir -p lib/speedball share/speedball
mv bin/speedball lib/speedball/
for item in sprites title-screen audio icon.png; do
    mv "bin/$item" share/speedball/
    ln -s "../../share/speedball/$item" "lib/speedball/$item"
done
printf '#!/bin/sh\nexec /usr/lib/speedball/speedball "$@"\n' > bin/speedball
chmod 755 bin/speedball
python3 "$repo/packaging/dependency_notices.py" "$work/conan-graph.json" share/speedball/licenses
cd "$work"
if [[ $stage == el9 ]]; then
    cat > speedball.spec <<SPEC
Name: speedball
Version: $rpm_version
Release: $rpm_release.el9
Summary: Speedball local multiplayer arcade game
License: LicenseRef-Speedball
%global debug_package %{nil}
%global _build_id_links none
%global _binary_payload w3.gzdio

%description
Local shared-screen arcade soccer for two or four players.

%install
rmdir %{buildroot}
mv "$stage_root" %{buildroot}

%files
%{_bindir}/speedball
%{_prefix}/lib/speedball
%{_datadir}/speedball
%{_datadir}/applications/speedball.desktop
%{_datadir}/icons/hicolor/*/apps/speedball.png
SPEC
    rpmbuild -bb --define "_topdir $work/rpm" speedball.spec
    cp "$work/rpm/RPMS/$arch/speedball-$package_version.$arch.rpm" "$output/$name"
else
    mkdir -p debian "$stage_root/DEBIAN"
    printf 'Source: speedball\nPackage: speedball\nArchitecture: any\n' > debian/control
    dependencies=$(dpkg-shlibdeps -O -e"$stage_root/usr/lib/speedball/speedball" | sed 's/^shlibs:Depends=//')
    cat > "$stage_root/DEBIAN/control" <<CONTROL
Package: speedball
Version: $package_version
Section: games
Priority: optional
Architecture: $arch
Depends: $dependencies
Maintainer: Speedball contributors
Description: Speedball local multiplayer arcade game
 Local shared-screen arcade soccer for two or four players.
CONTROL
    dpkg-deb --root-owner-group -Zgzip -z3 --build "$stage_root" "$output/$name"
fi
