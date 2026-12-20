# RetroPie 4.8 on Raspberry Pi 4

## Install from USB

Use the `Speedball-<tag>-retropie-rpi4-armhf.zip` release on RetroPie 4.8 with **32-bit Raspbian 10 (Buster)** on a Pi 4, not the Debian arm64 download. On your computer, compare the ZIP's SHA-256 with the matching entry in `SHA256SUMS`. Extract the ZIP to USB; leave `speedball.tar.gz` intact and beside `install.sh`. No network or executable permission on the drive is required.

1. In EmulationStation open **Start → Other Settings**, turn **Parse Gamelists Only** off, and restart EmulationStation. Otherwise neither the installer nor the installed game need appear, even after a terminal install.
2. In **RetroPie → File Manager**, locate the mounted USB. Copy `install.sh` and `speedball.tar.gz` into `~/RetroPie/retropiemenu/` and rename the **copied** script `Install Speedball.sh`. Do not overwrite unrelated files. Choose **Start → Quit → Restart EmulationStation**, then **RetroPie → Install Speedball**.
3. Alternatively press **F4**, change directory to the extracted folder on your mounted drive (quote paths containing spaces), then run `bash install.sh` as your normal player. No `sudo` or `chmod`.
4. In the menu dialog, use Up/Down and Enter to choose **Install or reinstall**, **Update** (use a new matching script and payload), or **Uninstall**. Use Left/Right to select **Yes** (default: **No**) and Enter to confirm; press Enter to dismiss the result. Cancel or No changes nothing. Ordinary `bash install.sh` at F4, piped input, or a missing `dialog` uses text prompts: enter `1` (install/reinstall), `2` (update), or `3` (uninstall), then `y`. An explicit action such as `bash install.sh update` asks only for `y`. At the F4 shell run `emulationstation`; from the menu restart EmulationStation. After success remove the USB and launch **Ports → Speedball**. The copied staging files may now be removed.

Hold **Start + Select** (SDL Back) on one controller for one second to return to the frontend, or press **F10**. If launch fails, check `~/speedball.log`.

## Optional A Nu Perspective DLC

Install the base game first. If your release offers the standalone DLC ZIP, extract it to a flash drive. Run `bash install-dlc.sh` from the extracted folder or use **RetroPie → File Manager** to copy `install-dlc.sh`, `install_dlc.py`, `pack-files.json` and the entire `character-pack-01` folder into `~/RetroPie/retropiemenu/`. Rename the copied launcher to `Install A Nu Perspective.sh`, restart EmulationStation and select it from the RetroPie menu.

Choose **Install**, then relaunch Speedball. Look for **DLC INSTALLED** and browse past the original four characters in the lobby. To uninstall, run the same installer again and choose **Remove**. The base game, controls and other settings are unchanged. The standalone ZIP does not contain the contributor soundtrack.

## Removal and recovery

Rerun the installer from either location, choose **Uninstall** (`3` at the text prompt), confirm, then restart EmulationStation. Removal needs only the script. It removes owned files from `~/RetroPie/ports/speedball/` and the owned `~/RetroPie/roms/ports/Speedball.sh`; preferences and other games remain. Shared or modified Ports entries are retained.

Failed updates normally roll back. If interrupted by power loss, preserve both copies and inspect `old-game/` and `old-launcher` under `~/RetroPie/ports/.speedball-*/` before restoring missing files. XML backups named `es_systems.cfg.speedball-*.bak` are beside the resolved active system list; compare with the current list and merge only necessary corrections. Never restore a stale list wholesale. Delete backups manually only after verifying recovery. For invalid XML, conflicting Ports definitions or denied permissions, resolve the reported issue with the administrator rather than running the installer as root.

## Physical Pi 4 checklist — pending

- Start without Ports. Try both menu and F4 installs, restart and confirm menu visibility. Remove USB, disconnect networking and launch **Ports → Speedball**. Verify accelerated fullscreen output and audible music/effects. Exit and relaunch from the frontend, then test update and removal without losing preferences or other ports.
- Play 1v1 and a live four-controller 2v2 with audio, including a physical DualShock 4. Check effects and sustained slowdown in both 16:9 and 4:3. Verify the exit chord from title and gameplay and the F10 fallback.
- At the configured display mode, run `~/RetroPie/ports/speedball/speedball --retropie --benchmark-goalmouth --aspect=16:9` and repeat with `--aspect=4:3`. For each complete run record Pi model, OS, display mode, actual drawable size, renderer, frames, p95 and worst frame interval. Compare each p95 to **≤33.3 ms**. Keep live-match observations separate from the [scripted benchmark](pi-performance.md); emulation cannot qualify hardware.

## Build and compatibility gate

**Pending:** GitHub Actions must pass the complete build and archive checks before publication. Hardware validation is separate: QEMU does not exercise the Pi's display, GPU, speakers, Bluetooth devices or frame pacing.

Use a full checkout (including media) on an x86-64 `ubuntu-24.04` runner with Python 3.12, Docker BuildKit and `docker/setup-qemu-action` configured with `platforms: arm`. Allow 120 minutes for a cold build of GCC, dependencies and the game. Network access is needed to build the images, not to run the tests. From the repository root:

```sh
git submodule update --init -- extern/Hazel
bash packaging/retropie/build-and-test.sh v1.2.3 dist/retropie-rpi4-armhf
```

Replace `v1.2.3` with the release tag (including `v` and any `-beta.N`). Only a verified `Speedball-<tag>-retropie-rpi4-armhf.zip` is moved to the output directory. The host calls `packaging/release_assets.py names --stage retropie-rpi4-armhf --version <tag>` and `python3 packaging/retropie/package.py GAME_DIR OUTPUT_ZIP`. The package input is the `bin` directory from `cmake --install`, with dependency notices under `licenses/`. DLC and contributor music are disabled.

For a pre-release check without a tag or exported ZIP, run `bash packaging/retropie/build-and-test.sh --verify-only` as a non-root runner with the same prerequisites. This builds and tests a throwaway package through the same Buster installer gate; it is not a player installer option.

### Build inputs

- `packaging/retropie/Dockerfile` pins the amd64 Ubuntu 24.04 builder and arm/v7 Debian 10 Buster slim runtime by image digest, plus the archived Buster 10.13 main and Buster security indexes by SHA-256. The sysroot extends the runtime with development files; **no Ubuntu armhf libraries** are used. Debian armhf is a compatibility test environment, not an image to install on the Pi.
- Native build tools compile checksum-pinned GCC 14.2.0, libgcc and libstdc++ for `arm-linux-gnueabihf`, ARMv7-A, NEON/VFPv4, hard float. `packaging/retropie/armhf.cmake` confines target lookup to `/opt/buster` and runs GTest discovery with `qemu-arm -L /opt/buster`. The game uses C++23 and the pinned Hazel subset (`1feb70572fa87fa1c4ba784a2cfeada5b4a500db`).
- Upstream commits match `conanfile.txt`: SDL 2.32.10, SDL_mixer 2.8.1 (minimp3), libpng 1.6.50, GLM 1.0.1, spdlog 1.15.3, nlohmann/json 3.12.0 and GTest 1.17.0. Static linking keeps the C++ runtime and game dependencies private. The loader, glibc 2.28, DRM/GBM, EGL/GLES, ALSA and udev stay on the system. No X11 or Wayland session is required.

### What the gate checks

The script runs the complete ARM `speedball_tests` executable in a separate, offline Buster container and requires an explicit pass for `VirtualController.FourPadsStartTwoVsTwo`. Only the test executable and its asset fixtures are mounted. It then rejects a host executable and an incomplete ARM install, verifies the installed game, builds the ZIP, runs the generated installer in a Buster fixture, compares the installed game to the build's install tree and verifies the installed binary in the runtime container.

`packaging/retropie/verify-runtime.sh GAME_DIR` checks ELF headers, VFP arguments, the loader, symbol versions, search paths and `ldd -r` relocations. It checks linked SDL backend symbols and the names and availability of dynamically loaded libraries. Keep the binary unstripped for this check. Finally it runs `--check-assets` from `/tmp`, without the source or build tree. To repeat the runtime gate on an already extracted game directory, from the repository root:

```sh
docker build --platform linux/arm/v7 --target runtime -t speedball-retropie-buster packaging/retropie
docker run --rm --platform linux/arm/v7 --network none --user "$(id -u):$(id -g)" -e HOME=/tmp -w /tmp \
  -v "$PWD/packaging/retropie/verify-runtime.sh:/verify-runtime.sh:ro" \
  -v "$GAME_DIR:/game:ro" speedball-retropie-buster bash /verify-runtime.sh /game
```

Set `GAME_DIR` to the absolute directory containing `speedball`, not its parent. A missing dependency or newer glibc requirement blocks the artifact; do not substitute a modern runtime for this test.
