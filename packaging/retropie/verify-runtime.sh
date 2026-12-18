#!/usr/bin/env bash
# Run in the clean armhf runtime, not in the cross compiler image.
set -euo pipefail
export LC_ALL=C
unset LD_LIBRARY_PATH LD_PRELOAD LD_AUDIT
fail() { echo "RetroPie: $*" >&2; exit 1; }
[[ $# == 1 ]] || { echo 'Usage: verify-runtime.sh GAME_DIR' >&2; exit 2; }
game=$(cd "$1" && pwd -P)
exe=$game/speedball
[[ -f $exe && -x $exe ]] || fail "missing executable: $exe"

check_elf() {
    local file=$1 headers dynamic versions imports version
    [[ $(od -An -t x1 -N 5 "$file" | tr -d '[:space:]') == 7f454c4601 ]] || fail "not ELF32 ARM: $file"
    headers=$(readelf -W -h -l -A "$file")
    if ! grep -Eq 'Class: +ELF32$' <<<"$headers" || ! grep -Eq 'Machine: +ARM$' <<<"$headers"; then
        fail "not ELF32 ARM: $file"
    fi
    if ! grep -Eq 'Flags: .*Version5 EABI, hard-float ABI' <<<"$headers" ||
       ! grep -Fq 'Tag_ABI_VFP_args: VFP registers' <<<"$headers"; then
        fail "not EABI5 hard float: $file"
    fi
    if [[ $file == "$exe" ]]; then
        grep -Fq '[Requesting program interpreter: /lib/ld-linux-armhf.so.3]' <<<"$headers" ||
            fail "wrong interpreter: $file"
    fi
    dynamic=$(readelf -W -d "$file")
    if grep -Eq '\((RUNPATH|RPATH)\)|\(NEEDED\).*\[([^]]*/|libstdc\+\+|libSDL|libspdlog|libfmt|libpng|libz\.so)' <<<"$dynamic"; then
        fail "unexpected search path or dependency: $file: $dynamic"
    fi
    versions=$(readelf -W -V "$file")
    while read -r version; do
        [[ $version =~ ^GLIBC_2\.([0-9]+)(\.[0-9]+)*$ ]] || fail "unexpected $version: $file"
        (( BASH_REMATCH[1] < 28 )) || [[ $version == GLIBC_2.28 ]] || fail "$version exceeds 2.28: $file"
    done < <(grep -oE 'GLIBC_[[:alnum:]_.]+' <<<"$versions")

    # ldd may exit successfully even with an unresolved symbol or missing DSO.
    imports=$(ldd -r "$file" 2>&1) || fail "$file: $imports"
    echo "$imports"
    if grep -Eq 'not found|undefined symbol|symbol lookup error|cannot open|=> /[^ ]*build/' <<<"$imports"; then
        fail "unresolved or build-only imports: $file"
    fi
}

check_elf "$exe"
shopt -s nullglob globstar dotglob
for lib in "$game"/**/*.so "$game"/**/*.so.*; do check_elf "$lib"; done
for asset in icon.png sprites title-screen audio/music audio/match_loudness.json licenses/Hazel-LICENSE; do
    [[ -s $game/$asset ]] || fail "missing $asset"
done
tracks=("$game"/audio/music/**/*.[mM][pP]3)
(( ${#tracks[@]} )) || fail 'missing match music'
[[ ! -e $game/dlc ]] || fail 'unexpected DLC'

# Check the linked game, not just headers or configure-time options.
symbols=$(nm --defined-only "$exe")
for backend in KMSDRM_bootstrap SDL_EGL_LoadLibrary GLES2_RenderDriver ALSA_bootstrap SDL_UDEV_Init SDL_LINUX_JoystickDriver; do
    grep -q " $backend\$" <<<"$symbols" || fail "missing SDL backend: $backend"
done
[[ $(getconf GNU_LIBC_VERSION) == 'glibc 2.28' && $(dpkg --print-architecture) == armhf ]] ||
    fail 'expected Buster armhf runtime'

# SDL loads these outside DT_NEEDED. Resolve real entry points without opening
# a display, sound card or input device on the emulated runner.
python3 -I -B - "$exe" <<'PY'
import os, runpy, sys
from pathlib import Path

exe = Path(sys.argv[1])
probe = runpy.run_path('/opt/installer.py')['check_sdl_runtime']
libraries = probe(exe.parent, Path('/sbin/ldconfig'), os.environ)
image = exe.read_bytes()
for soname, symbols in libraries.items():
    if soname.encode() + b'\0' not in image:
        raise SystemExit('Missing SDL library reference: ' + soname)
    if soname in ('libdrm.so.2', 'libgbm.so.1'):
        for symbol in symbols:
            if symbol.encode() + b'\0' not in image:
                raise SystemExit('Missing SDL KMSDRM lookup: ' + symbol)
    print('Loaded', soname, *symbols)
PY
cd /tmp
LD_BIND_NOW=1 "$exe" --check-assets
