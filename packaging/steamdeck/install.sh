#!/usr/bin/env bash
# Run from the extracted download in Desktop Mode. SteamOS stays read-only.
set -euo pipefail
fail() { echo "Speedball: $*" >&2; exit 1; }
[[ $EUID != 0 ]] || fail 'Run as your normal user without sudo.'
[[ $(uname -sm) == 'Linux x86_64' ]] || fail 'Requires x86-64 Linux.'
[[ $# == 0 || ( $# == 1 && $1 == --uninstall ) ]] || fail 'Usage: bash install.sh [--uninstall]'
# Desktop Entry Exec has its own quoting and field-code rules.
[[ $HOME == /* && $HOME != / && $HOME != *['\"$`%']* && $HOME != *[[:cntrl:]]* ]] ||
    fail 'Unsupported home directory for a Steam shortcut.'

source_dir=$(cd -- "$(dirname -- "$0")" && pwd -P)
base="$HOME/.local/opt"
game="$base/speedball-steamdeck"
apps="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
entry="$apps/speedball-steamdeck.desktop"
marker=X-Speedball-SteamDeck=true
# Record relative paths and types. Allow missing files to be repaired, but
# refuse to replace or delete a tree containing files we did not install.
inventory() {
    find "$1" -mindepth 1 -printf '%y %P\0' | LC_ALL=C sort -z
}
if [[ -e $game || -L $game ]]; then
    [[ -d $game && ! -L $game && -f $game/.speedball-steamdeck && ! -L $game/.speedball-steamdeck ]] ||
        fail "Unrecognized installation at $game. Leaving it untouched."
    extra=$(inventory "$game" | LC_ALL=C comm -z -23 - "$game/.speedball-steamdeck" | wc -c)
    (( extra == 0 )) || fail "Move any added files out of $game before updating or removing."
fi
if [[ -e $entry || -L $entry ]]; then
    if [[ ! -f $entry || -L $entry ]] || ! grep -qxF "$marker" "$entry"; then
        fail "Unrecognized shortcut at $entry. Leaving it untouched."
    fi
fi
if [[ ${1:-} == --uninstall ]]; then
    rm -f -- "$entry"
    rm -rf -- "$game"
    echo 'Removed Speedball. Preferences and user DLC are preserved. Remove the shortcut in Steam separately.'
    exit
fi

mkdir -p "$base" "$apps"
stage=$(mktemp -d "$base/.speedball.XXXXXXXX")
shortcut=
cleanup() {
    if [[ -d $stage/previous ]]; then
        if [[ -e $game ]]; then mv -T "$game" "$stage/failed"; fi
        mv -T "$stage/previous" "$game"
    fi
    rm -rf -- "$stage"
    if [[ -n $shortcut ]]; then rm -f -- "$shortcut"; fi
}
trap cleanup EXIT
cp -R "$source_dir/game" "$stage/new"
chmod +x "$stage/new/speedball"
"$stage/new/speedball" --check-assets
inventory "$stage/new" > "$stage/new/.speedball-steamdeck"
shortcut=$(mktemp "$apps/.speedball.XXXXXXXX")
cat > "$shortcut" <<DESKTOP
[Desktop Entry]
Type=Application
Name=Speedball
Exec="$game/speedball"
Icon=$game/icon.png
Terminal=false
Categories=Game;ArcadeGame;
StartupWMClass=speedball
$marker
DESKTOP
chmod 644 "$shortcut"
if [[ -d $game ]]; then mv -T "$game" "$stage/previous"; fi
mv -T "$stage/new" "$game"
mv -T "$shortcut" "$entry"
trap - EXIT
rm -rf -- "$stage"
echo "Installed $game/speedball"
echo 'In Steam, choose Add a Game > Add a Non-Steam Game and select Speedball.'
