#!/bin/bash
set -eu
if ! command -v python3 >/dev/null; then
    echo 'This installer requires Python 3 (included on standard RetroPie 4.8).' >&2
    if [[ -t 0 ]]; then read -r -p 'Press Enter to return.' || true; fi
    exit 1
fi
root=$(cd -- "$(dirname -- "$0")" && pwd)
exec python3 -I -B "$root/install_dlc.py" "$@"
