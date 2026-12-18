#!/bin/bash
set -eu
if (( EUID == 0 )); then
    echo 'Run Speedball as the player, not root.' >&2
    exit 1
fi
umask 077
log="$HOME/speedball.log"
if [[ -L "$log" || ( -e "$log" && ! -f "$log" ) ]]; then
    echo "Unsafe log path: $log" >&2
    exit 1
fi
exec >>"$log" 2>&1
cd "$HOME/RetroPie/ports/speedball"
export SDL_VIDEODRIVER=kmsdrm
exec ./speedball --retropie
