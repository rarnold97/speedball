#!/usr/bin/env bash
set -euo pipefail
repo=$(cd "$(dirname "$0")/../.." && pwd -P)
if [[ $# == 1 && $1 == --verify-only ]]; then
    name=verification.zip
    output=
elif [[ $# == 2 && $1 != --verify-only ]]; then
    name=$(python3 "$repo/packaging/release_assets.py" names --stage retropie-rpi4-armhf --version "$1")
    mkdir -p "$2"
    output=$(cd "$2" && pwd -P)
else
    echo 'Usage: build-and-test.sh --verify-only | VERSION OUTPUT_DIRECTORY' >&2
    exit 2
fi
cd "$repo"
[[ -e extern/Hazel/.git && $(git -C extern/Hazel rev-parse HEAD) == 1feb70572fa87fa1c4ba784a2cfeada5b4a500db ]] || {
    echo 'Initialize the pinned extern/Hazel submodule first' >&2; exit 1;
}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
builder=speedball-retropie-builder
runtime=speedball-retropie-buster
docker build --platform linux/arm/v7 --target runtime -t "$runtime" packaging/retropie
docker build --platform linux/amd64 --target builder -t "$builder" packaging/retropie

run=(docker run --rm --network none --user "$(id -u):$(id -g)" -e HOME=/tmp)
# A linked checkout can point outside /src. Expose only Hazel's Git metadata
# and override its host-relative core.worktree for HazelRuntime.cmake.
hazel_git=$(git -C extern/Hazel rev-parse --absolute-git-dir)
hazel_common=$(git -C extern/Hazel rev-parse --path-format=absolute --git-common-dir)
"${run[@]}" --platform linux/amd64 -i -v "$repo:/src:ro" -v "$work:/work" \
    -v "$hazel_git:/hazel.git:ro" -v "$hazel_common:/hazel.common:ro" "$builder" bash -seu <<'BUILD'
git config --global --add safe.directory /src/extern/Hazel
arm-linux-gnueabihf-g++ --version
GIT_DIR=/hazel.git GIT_COMMON_DIR=/hazel.common GIT_WORK_TREE=/src/extern/Hazel \
cmake -S /src -B /work/build -G Ninja --toolchain /opt/armhf.cmake \
    -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DSPEEDBALL_STAGE_NU_DLC=OFF -DSPEEDBALL_STAGE_NU_MUSIC=OFF
cmake --build /work/build --parallel 3
cmake --install /work/build --prefix /work/install
cp /opt/kmsdrm-symbols.txt /work/install/bin/
cp -r /opt/notices /work/install/bin/licenses
cp /src/extern/Hazel/LICENSE /work/install/bin/licenses/Hazel-LICENSE
BUILD

game=$work/install/bin
# package.py compares the bytes of included tracks, but cannot detect omissions.
python3 - "$game/audio/music" <<'PY'
import os, subprocess, sys
from pathlib import Path
source = Path('soundtrack/music')
tracked = subprocess.check_output(['git', '--no-pager', 'ls-files', '-z', '--', source])
expected = {Path(os.fsdecode(p)).relative_to(source) for p in tracked.split(b'\0') if p.lower().endswith(b'.mp3')}
staged = Path(sys.argv[1])
actual = {p.relative_to(staged) for p in staged.rglob('*') if p.is_file()}
if not expected or actual != expected:
    raise SystemExit(f'Soundtrack mismatch: missing {sorted(expected - actual)}, extra {sorted(actual - expected)}')
print(f'Checked {len(expected)} base soundtrack paths')
PY

# Keep the compiler, sysroot and build directory out of the runtime. Only
# GTest needs the original asset paths embedded by target_compile_definitions.
arm=("${run[@]}" --platform linux/arm/v7 -w /tmp)
"${arm[@]}" -v "$repo/assets:/src/assets:ro" -v "$work/build/audio:/work/build/audio:ro" \
    -v "$work/build/speedball_tests:/tests:ro" -e SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0x0000/0x0000 \
    "$runtime" /tests --gtest_color=no | tee "$work/tests.log"
grep -Fq '[       OK ] VirtualController.FourPadsStartTwoVsTwo' "$work/tests.log"

verify() {
    "${arm[@]}" -v "$repo/packaging/retropie/verify-runtime.sh:/verify-runtime.sh:ro" \
        -v "$1:/game:ro" "$runtime" bash /verify-runtime.sh /game
}
reject() {
    if verify "$work/negative" >"$work/rejection" 2>&1 || ! grep -Fq "$1" "$work/rejection"; then
        cat "$work/rejection" >&2
        echo "Expected verifier failure: $1" >&2
        exit 1
    fi
}
mkdir "$work/negative"
cp /bin/true "$work/negative/speedball"
reject 'not ELF32 ARM'
cp "$work/install/bin/speedball" "$work/negative/speedball"
reject 'missing icon.png'

verify "$game"
python3 packaging/retropie/package.py "$game" "$work/$name"

# Only the generated installer gets to unpack the inner tar. Mount neither the
# original game nor the source tree in the disposable Buster installation.
fixture=$work/pi
python3 - "$work/$name" "$fixture/USB drive" <<'PY'
import sys, zipfile
with zipfile.ZipFile(sys.argv[1]) as archive:
    if sorted(archive.namelist()) != ['README.txt', 'install.sh', 'speedball.tar.gz']:
        raise SystemExit('Unexpected RetroPie ZIP contents')
    archive.extractall(sys.argv[2])
PY
player=("${arm[@]}" -i -v "$fixture:/fixture" -e HOME=/fixture/home "$runtime" bash -seu -o pipefail)
"${player[@]}" <<'INSTALL'
root=/fixture
usb="$root/USB drive"
menu=$HOME/RetroPie/retropiemenu
mkdir -p "$menu" "$root/etc/emulationstation" "$root/proc/device-tree" "$root/usr/bin" "$root/sbin"
printf '<systemList></systemList>\n' >"$root/etc/emulationstation/es_systems.cfg"
printf 'Raspberry Pi 4 Model B Rev 1.2\n' >"$root/proc/device-tree/model"
printf 'ID=raspbian\nVERSION_ID="10"\n' >"$root/etc/os-release"
ln -s /usr/bin/dpkg /usr/bin/ldd "$root/usr/bin/"
ln -s /sbin/ldconfig "$root/sbin/ldconfig"
test -x "$root/sbin/ldconfig"
chmod 644 "$usb/install.sh" "$usb/speedball.tar.gz"
printf 'y\n' | bash "$usb/install.sh" --sandbox "$root" install
test -x "$HOME/RetroPie/ports/speedball/speedball"
mv "$usb/install.sh" "$menu/Install Speedball.sh"
mv "$usb/speedball.tar.gz" "$menu/"
printf '2\ny\n' | bash "$menu/Install Speedball.sh" --sandbox "$root" | tee /tmp/update.log
grep -Fq 'Speedball update complete' /tmp/update.log
rm "$menu/speedball.tar.gz"
test -x "$HOME/RetroPie/roms/ports/Speedball.sh"
grep -Fq '<name>ports</name>' "$root/etc/emulationstation/es_systems.cfg"
INSTALL
installed=$fixture/home/RetroPie/ports/speedball
diff -qr -x .speedball-install.json "$game" "$installed"
verify "$installed"
"${player[@]}" <<'REMOVE'
printf 'y\n' | bash "$HOME/RetroPie/retropiemenu/Install Speedball.sh" --sandbox /fixture uninstall
[[ ! -e $HOME/RetroPie/ports/speedball && ! -e $HOME/RetroPie/roms/ports/Speedball.sh ]]
grep -Fxq '<systemList></systemList>' /fixture/etc/emulationstation/es_systems.cfg
REMOVE
if [[ -n $output ]]; then mv "$work/$name" "$output/$name"; fi
