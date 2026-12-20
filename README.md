# Speedball

A local shared-screen 2D arcade game in development. Choose 1v1 or 2v2 on the animated title screen, then press Start or Enter to open the shared lobby and choose a team and character.

## Installation

### Installer packages

On a fresh Windows clone, follow the [Windows x64 installer handoff](docs/windows-installer-handoff.md) to build the game, create the installer, and test installation, gameplay, and uninstall on a clean machine.

Local macOS and Linux `beta.1` test snapshots, when present, are in `release/beta.1/` with installation notes and `SHA256SUMS`. That directory is Git-ignored, so a fresh clone does not include the installers. These snapshots are not a tagged release. A [Windows x64 packaging and smoke-test prototype](packaging/windows-prototype/README.md) is available for compatible build and test hosts but has not produced a verified Windows installer. See the [installer design](docs/superpowers/specs/2026-11-28-installers-design.md) for the planned tagged releases.

Choose the artifact that matches your platform:

| Platform | Package | How to install |
| --- | --- | --- |
| Windows 10 or later, x64 | `.exe` | Run the installer, then launch Speedball from the Start menu. |
| macOS 15+, Apple Silicon | `.dmg` or `.pkg` | Drag `Speedball.app` from the disk image into Applications, or open the `.pkg` in Installer. Launch from Applications or pin it to the Dock. |
| Debian-based Linux, amd64 or arm64 | `.deb` | Run `sudo apt install ./<package>.deb` (use arm64 for 64-bit Raspberry Pi OS). |
| RHEL-based Linux, x86_64 | `.rpm` | Run `sudo dnf install ./<package>.rpm`. |

**Upcoming: RetroPie 4.8 on Raspberry Pi 4** (32-bit Raspbian Buster). The planned `Speedball-<tag>-retropie-rpi4-armhf.zip` is for offline installation, not the 64-bit Debian package. Hardware validation is pending. See the [RetroPie installation guide](docs/retropie.md).

### Install a local build

After [building from source](#build-from-source), stage an install without administrator privileges:

```sh
cmake --install build/dev --prefix "$PWD/build/local-install"
```

On macOS, open `build/local-install/Speedball.app`. On Linux, run `build/local-install/bin/speedball`. This stages files; it does not register a system-wide desktop entry or produce a release package.

## Build from source

Install a C++23 toolchain, CMake 3.23+, Conan 2, Git, and Make. The checked-in `dev` preset uses Unix Makefiles. From the repository root, initialize the pinned Hazel submodule; its nested submodules are not needed for the runtime subset:

```sh
git submodule update --init extern/Hazel
```

Run `conan profile detect` once if you do not already have a Conan profile, then configure and build:

```sh
conan install . -of build/deps -s build_type=Release -s compiler.cppstd=23 --build=missing
cmake --preset dev
cmake --build --preset dev
```

### Run a development build

After configuring, run `./build_and_run.sh` to rebuild and launch. It opens a separate process when Python 3 is available and runs in the foreground otherwise. On macOS, you can also open `build/dev/Speedball.app` directly. Use a graphical session with an accelerated SDL renderer.

Speedball starts windowed in 4:3. On the title screen, press the controller’s east button (B on Xbox), **Q**, or **Backspace** to toggle borderless desktop fullscreen without changing the player count. The footer shows the active display mode. Run `./build_and_run.sh --aspect=16:9` to start in widescreen, or press Left/Right in the pause menu to switch aspect ratios without restarting the match. For a CRT that stretches the picture horizontally, pause in borderless fullscreen and press **Down** to narrow the picture or **Up** to widen it. Each press changes **Fullscreen width** by 1% (70–100%). The preview is live and centered, with no cropping or change in height. Your setting is remembered on this machine; windowed mode is unaffected.

### Build and release installers

See [GitHub Actions build and release](docs/github-actions.md) for CI checks, local installer builds, and how to build or publish a tagged installer set. The release workflow is manual and defaults to a dry run; it does not tag or publish without an explicit opt-in.

## Testing

### Automated tests

Build with `BUILD_TESTING` enabled (the default), then run CTest:

```sh
ctest --preset dev --output-on-failure
ctest --preset dev --output-on-failure -R 'ArenaMaps|Lobby|SetupFlow'
ctest --preset dev --output-on-failure -R '^Assets\.InstalledFromOtherCwd$'
```

The first command runs the full GoogleTest and CTest suite; the others select the arena/lobby tests and the installed-assets smoke test. The smoke test stages an install and runs `--check-assets` from outside the installed application directory. The virtual-controller tests check input handling without physical controllers; they do not replace testing Bluetooth hardware.

### Manual and installer testing

Use the demo to play 1v1 and 2v2, test keyboard and controller inputs, vote for a map, and switch between 4:3 and 16:9 from the pause menu. For performance on real Raspberry Pi hardware, follow the [Pi benchmark and live-match checklist](docs/pi-performance.md).

The [Windows installer smoke prototype](packaging/windows-prototype/README.md#test-on-a-clean-windows-guest) uses `dockurr/windows` on an x86_64 Linux host with KVM to check install, assets, and uninstall. It cannot run on Docker Desktop for macOS and is not wired into GitHub Actions yet.

When release installers are available, test them on a clean target system. Install through the platform’s normal installer, launch from the app menu, verify sprites and audio, and check that uninstall removes the installed files on Windows and Linux. A build or a package inspection alone does not prove the game launches on the target OS.

## DLC 1: A Nu Perspective

If your [GitHub Release](https://github.com/rarnold97/speedball/releases) offers a standalone A Nu Perspective ZIP, extract it fully. On Windows, double-click `install.bat`; for RetroPie, follow the [USB and menu instructions](docs/retropie.md#optional-a-nu-perspective-dlc). Run the installer again and choose **Remove** to uninstall. The DLC installer does not install Speedball itself.

The base game works without the add-on. To install a local copy, copy `assets/dlc/character-pack-01` into a `dlc` folder under the game's per-user SDL preferences directory and restart. Use the directory that contains `controller-bindings.json` (if you have saved a binding). Typical locations are `~/Library/Application Support/Speedball/Speedball` on macOS, `%APPDATA%\Speedball\Speedball` on Windows, and `${XDG_DATA_HOME:-$HOME/.local/share}/Speedball/Speedball` on Linux. Keep `manifest.json` directly inside `character-pack-01`. Remove that pack folder and restart to return to the base roster and music. If an application already includes a bundled pack, remove that copy too or use a fresh base build.

For a bundled **development** build, configure a fresh CMake build directory with `-DSPEEDBALL_STAGE_NU_DLC=ON`; the option is off by default. Bundled packs are checked first. If DLC character assets are incomplete, the game uses the base roster; missing or incomplete DLC title art falls back to the base title without disabling the characters.

After joining the lobby, move **Left / Right** with the D-pad, stick, or keyboard movement keys to cross between character pages and **RB / T / ]** to advance biographies. The first page is the original roster and the second is Fred, Trent, Chester, and Maynard. DLC characters use their own scoring quips and death quotes. Crouch and slide use the supplied companion sheets when available, without changing collisions.

Only add approved MP3s to the installed pack's `audio/music/` (see the [contribution guide](dlc/a-nu-perspective/CONTRIBUTING.md)). Those tracks join the existing gameplay shuffle; title and lobby music are unchanged. For local auditioning, `-DSPEEDBALL_STAGE_NU_MUSIC=ON` additionally stages the contributor MP3s when `SPEEDBALL_STAGE_NU_DLC` is on. Keep the music option off for distribution unless rights have been confirmed; neither option includes the source video. Confirm rights before distributing the pack.

## Audio

The supplied title track loops on the title screen. The game-over track plays once when the final banner appears. Jumps, player–ball impacts and deaths use the approved WAVs. The supplied *Meteora* 8-bit edit loops through character selection and map voting. At kickoff, gameplay switches to a shuffle of every MP3 in `soundtrack/music`. Each track gets one turn per cycle; the next cycle uses a different order. Pausing suspends the current track, and your place in the shuffle carries through rematches until you quit the app. Gameplay tracks use fixed, per-track gains based on measured integrated loudness (−24 LUFS target, −4 dBTP music peak ceiling). This evens out perceived volume without modifying the MP3s, compressing their dynamics, or changing the system volume. If there is no audio device, the game can still run silently.

After adding or replacing soundtrack MP3s, regenerate the shipped measurements with `python3 soundtrack/measure_loudness.py` (requires FFmpeg only for this step).

## Play

| Input | Browse | Confirm / Join | Back | Start |
| --- | --- | --- | --- | --- |
| Keyboard layout 1 | WASD | Space | Q | E |
| Keyboard layout 2 | Arrow keys | Enter | Backspace | Right Shift |
| Controller | D-pad / left stick | South button (A on Xbox) | East button (B on Xbox) | Start |

### Connect multiple controllers

1. Connect each controller to the **same computer**. Plug in a USB data cable or put the controller in pairing mode and add it in your operating system’s Bluetooth settings (macOS: **System Settings → Bluetooth**; Windows: **Settings → Bluetooth & devices** or **Devices** on Windows 10; Linux: your desktop’s Bluetooth settings). Pair one controller at a time and make sure each shows as connected. Leave all controllers connected while you play.
2. On the Speedball title screen, select **1v1** for two players or **2v2** for four, then press **Start** or **Confirm** to open the lobby. Opening the lobby does not join a player. During a match, each scoring player draws a character-specific quip while the defending team dissolves. Each player cycles through a shuffled pool without repeats, even across rematches with the same lineup. The death quote or Game Over banner follows.
3. In the lobby, press **Confirm once on each controller** to claim a separate player slot. Confirm is the bottom face button: **A** on Xbox or **Cross (×)** on PlayStation. Check that each press adds a different player number (`P1`–`P4`). You can mix controllers with the two keyboard layouts; for example, 2v2 works with four controllers or two controllers plus both keyboard layouts.

If a controller doesn’t join, check that it’s connected to the computer and that Speedball has focus. Try a USB data cable if Bluetooth pairing is unreliable. If a controller drops during a match, reconnect it (or connect a spare), press **Confirm** on that unassigned controller to reclaim the missing slot, then press **Start** to resume once all slots are filled.

### Controller Settings

From the title screen or while paused, press **F1** or the controller's **top face button** (Y on Xbox, Triangle on PlayStation). The connection list shows every controller Speedball detects; press a button to identify its row, even if it has not joined a match.

Use Left/Right to choose `P1`–`P4` and Up/Down to select **Jump**, **Heating Up**, or **Reset to defaults**. Press Confirm to edit, then press a face button, bumper, or stick click on the selected player's controller. On the title screen, press a button first to identify the controller you're using to edit. Press Escape or Start to cancel a capture.

Changes are saved by **player slot**, not by physical controller: a replacement controller for `P2` uses `P2`'s bindings. Keyboard and menu controls do not change. Closing settings from pause leaves the match paused.

### Start a match

Each player chooses Purple or Green, then locks a character. Duplicate picks are allowed. Once both teams are full and locked, press **Start** to open the map vote. Each player starts on Default. Browse the six arena previews with Left/Right, Confirm to lock a vote, or Back to unlock it before everyone confirms. The map with the most votes wins; ties are drawn randomly among the tied leaders. After the map is revealed, a **3–2–1** countdown appears before play begins.

In a match, move with A / D, Left / Right, or the controller D-pad / left stick. Jump with W, Up, or the controller's bottom face button by default. Every jump leaves a short-lived orb, even when you jump straight up. The ball can bounce off either team’s orbs without gaining speed or changing its last touch, and the orb disappears on contact. Hold S, Down, or controller Down (D-pad or left stick) to crouch on the ground without changing your hitbox. While holding Down, press Jump (using your configured controller binding) to slide on the ground or in midair instead of jumping. A slide uses the same dash as a horizontal double-tap and goes in the held horizontal direction, or the direction you face if horizontal input is neutral. Double-tap S, Down, or controller down to drop through a floating platform or dive in midair. Double-tap either horizontal direction to dash on the ground or in midair. Dash sideways into a resting ball to pop it straight up by about one and a half character heights. Escape or your Start binding toggles pause. From pause, press **Back** (Circle on PlayStation, B on Xbox, Q or Backspace on keyboard) for **Return to Main Menu**. Confirm to abandon the match and return to the title screen, or press Back again to stay paused. After three goals, Confirm starts a rematch with the same lineup, map, and **3–2–1** countdown. Back returns to the lobby.

See the [design](docs/superpowers/specs/2026-11-27-speedball-design.md) and [implementation plan](docs/superpowers/plans/2026-11-27-speedball.md).

## Heating Up

Score two goals in a row with the same player to light that player's flame. Tap `F` (WASD layout), `/` or keypad `0` (arrow layout), or the controller's left face button (default) to spend the charge and ignite. Catch the ball within **5 seconds**, then tap again within **10 seconds** to fire along the sweeping arrow on release. Each player can activate this once per match.
