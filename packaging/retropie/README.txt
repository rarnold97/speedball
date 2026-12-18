Speedball | RetroPie 4.8, Raspberry Pi 4, 32-bit Raspbian 10 (Buster)
Physical Pi validation pending. No network, compiler or sudo install needed.

On your computer compare the ZIP's SHA-256 with its GitHub Release SHA256SUMS.
Extract the ZIP onto USB. Keep install.sh and speedball.tar.gz together; do
not unpack the tar. Connect the drive to the Pi. Use your normal player login.

1. In EmulationStation turn OFF Start > Other Settings > Parse Gamelists Only
   and restart EmulationStation so new scripts and games can appear.
2. Open RetroPie > File Manager. Copy install.sh and speedball.tar.gz from
   the mounted drive to ~/RetroPie/retropiemenu/ (the ~ means your home).
   Rename the copied install.sh to Install Speedball.sh. Do not overwrite
   unrelated files. Restart via Start > Quit > Restart EmulationStation.
3. Open RetroPie > Install Speedball. Use Up/Down and Enter to select Install
   or reinstall, Update (use the new matching file pair), or Uninstall. Use
   Left/Right to select Yes (default: No), then Enter. Dismiss the result with
   Enter. Cancel or No leaves your installation unchanged.
   Alternatively press F4, cd to the extracted folder on your mounted USB
   (quote paths with spaces), and run: bash install.sh
   No chmod required. At the terminal, or if dialog is unavailable, enter 1
   (install/reinstall), 2 (update), or 3 (uninstall), then y to confirm. An
   explicit action such as bash install.sh update needs only y. At the shell
   run emulationstation to return.
4. After success restart EmulationStation, remove the USB, and play via
   Ports > Speedball. You can delete the two copied menu files. Hold Start +
   Select on one controller for one second to exit, or press F10. For launch
   errors see ~/speedball.log. If Ports is hidden, recheck directory scanning.

Removal: choose Uninstall (3 at the text prompt) and confirm; no payload needed.
Restart EmulationStation. Preferences, unrelated games and shared Ports stay.
Failed updates normally roll back. If power was lost, inspect old-game/ and
old-launcher in ~/RetroPie/ports/.speedball-*/ before moving anything. Keep
copies of both versions. Compare es_systems.cfg.speedball-*.bak beside the
active config with the current XML; merge needed changes, never overwrite a
newer system list wholesale. Delete backups only after verifying recovery.
If permissions block registration, ask an administrator; do not install as root.
