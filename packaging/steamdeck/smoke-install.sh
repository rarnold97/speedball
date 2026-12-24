#!/usr/bin/env bash
# Exercise the shipped archive as an ordinary user in a fresh runtime container.
set -euo pipefail
[[ $EUID != 0 && $(uname -m) == x86_64 ]]
export HOME="/tmp/Deck User"
mkdir -p "$HOME/Downloads"
cd "$HOME/Downloads"
tar -xzf "$1"
cd /tmp
installer="$HOME/Downloads/Speedball/install.sh"
game="$HOME/.local/opt/speedball-steamdeck"
entry="$HOME/.local/share/applications/speedball-steamdeck.desktop"
prefs="$HOME/.local/share/Speedball/Speedball"
mkdir -p "$prefs" "$game"
echo keep > "$prefs/save"
touch "$game/unrelated"
if bash "$installer"; then echo 'Overwrote an unrelated directory' >&2; exit 1; fi
rm "$game/unrelated"
rmdir "$game"
bash "$installer"
# Leave a user's additions alone, even in a previously managed installation.
touch "$game/unrelated"
if bash "$installer" --uninstall; then echo 'Removed an unrelated file' >&2; exit 1; fi
rm "$game/unrelated"
desktop-file-validate "$entry"
grep -Fx "Exec=\"$game/speedball\"" "$entry"
grep -Fx "Icon=$game/icon.png" "$entry"
test -s "$game/licenses/Hazel-LICENSE"
test ! -e "$game/dlc"
imports=$(ldd -r "$game/speedball" 2>&1)
echo "$imports"
if grep -Eq 'not found|undefined symbol|lib(SDL|png|spdlog|fmt|stdc\+\+)' <<< "$imports"; then exit 1; fi
"$game/speedball" --check-assets
# Failed updates must leave the installed game usable.
mv "$HOME/Downloads/Speedball/game/icon.png" /tmp/icon.png
if bash "$installer"; then echo 'Accepted a damaged update' >&2; exit 1; fi
"$game/speedball" --check-assets
mv /tmp/icon.png "$HOME/Downloads/Speedball/game/"
bash "$installer"
cp "$installer" /tmp/remove.sh
rm -r "$HOME/Downloads/Speedball"
"$game/speedball" --check-assets
test "$(cat "$prefs/save")" = keep
# A window manager must handle SDL's fullscreen request on the virtual X server.
export DISPLAY=:99 SDL_AUDIODRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1
Xvfb "$DISPLAY" -screen 0 1280x800x24 -noreset -nolisten tcp > /tmp/display.log 2>&1 &
server=$!
for _ in {1..100}; do
    if xdotool getdisplaygeometry 2>/dev/null | grep -qx '1280 800'; then break; fi
    sleep 0.1
done
xdotool getdisplaygeometry | grep -qx '1280 800'
openbox --sm-disable > /tmp/openbox.log 2>&1 &
wm=$!
for _ in {1..100}; do
    kill -0 "$wm" || { cat /tmp/openbox.log; exit 1; }
    if xprop -root _NET_SUPPORTED | grep -qw _NET_WM_STATE_FULLSCREEN; then break; fi
    sleep 0.1
done
xprop -root _NET_SUPPORTED | grep -qw _NET_WM_STATE_FULLSCREEN
sleep 2
"$game/speedball" &
pid=$!
for _ in {1..300}; do
    kill -0 "$pid"
    # SDL may replace the initial window when it creates the OpenGL context.
    if xprop -name Speedball _NET_WM_STATE 2>/dev/null | grep -qw _NET_WM_STATE_FULLSCREEN; then break; fi
    sleep 0.2
done
sleep 2
window=$(xdotool search --onlyvisible --name '^Speedball$')
xprop -id "$window" _NET_WM_STATE | grep -w _NET_WM_STATE_FULLSCREEN
geometry=$(xdotool getwindowgeometry --shell "$window")
echo "$geometry"
grep -qx WIDTH=1280 <<< "$geometry"
grep -qx HEIGHT=800 <<< "$geometry"
kill "$pid"
wait "$pid"
kill "$wm" "$server"
bash /tmp/remove.sh --uninstall
test ! -e "$game"
test ! -e "$entry"
test "$(cat "$prefs/save")" = keep
