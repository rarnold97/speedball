# Speedball on Steam Deck

## Install from a GitHub Release

1. Choose **Steam → Power → Switch to Desktop**. Download `Speedball-<tag>-steamdeck-x86_64.tar.gz` and `SHA256SUMS` from the same release. Only releases listing the Deck archive include it. In a terminal in the download folder, run `sha256sum --check --ignore-missing SHA256SUMS` and check that the Deck filename says **OK**.
2. In Dolphin, extract the whole archive into a fresh folder. Open the extracted **Speedball** folder containing `install.sh` and `game`. Right-click empty space and choose **Open Terminal Here**.
3. Run `bash install.sh` as your usual user. The installer works offline. Leave SteamOS read-only. No administrator password, Proton or system packages are required.
4. In desktop Steam choose **Add a Game → Add a Non-Steam Game**, select **Speedball**, then **Add Selected Programs**. If it is missing, browse to `~/.local/opt/speedball-steamdeck/speedball`. Press **Ctrl+H** to show hidden folders. Select the installed executable, leaving the installer in Downloads.
5. Return to Gaming Mode and launch **Library → Non-Steam → Speedball**. Leave forced compatibility tools off. If controls act like a mouse, select a **Gamepad** layout in Steam Input. The game uses the existing SDL controller support.

The game starts fullscreen with a 16:9 picture. On a 1280×800 screen it uses 1280×720 with a 40-pixel bar above and below. You can still select 4:3 in the game.

## Update or remove

Quit the game before updating. Extract the next release into a fresh directory and repeat the install step. The executable path stays the same, so keep the Steam shortcut. [Valve explains how non-Steam shortcuts work](https://help.steampowered.com/en/faqs/view/4B8B-9697-2338-40EC). Download updates from GitHub.

Keep a copy of `install.sh`. Run `bash install.sh --uninstall` to remove the managed directory and desktop entry, then remove the non-Steam shortcut in Steam. The installer replaces the entire `~/.local/opt/speedball-steamdeck` directory on update. Store user DLC and preferences separately in the game's normal SDL data folder, typically `~/.local/share/Speedball/Speedball`.

## Build and verify

Initialize Hazel and run the Linux driver with Docker and Python 3.11+ from the repository root.

```sh
git submodule update --init -- extern/Hazel
bash packaging/linux/build-and-test.sh steamdeck-x86_64 v0.1.1-beta.1 dist/steamdeck-x86_64
```

The GitHub release stage uses the project's Debian 12 x86-64 builder for a standalone Linux download. It links the game libraries and C++ runtime statically and uses system X11/XWayland, graphics and ALSA support. It includes the base game, soundtrack and dependency notices. Optional DLC is separate. The build checks the ELF architecture and SDL backends and runs CTest. A second Debian container runs offline as a regular user. It checks the exact archive, desktop entry, runtime libraries, assets, update failure, reinstall, fullscreen launch under Xvfb and removal.

### Physical Deck checklist

Container tests do not exercise SteamOS or the Steam client. Before claiming hardware support, test a fresh install and update on a Deck.

- Launch through Gaming Mode with default settings. Check audio, title, menu text, prompts and framing at 1280×800. Check the smallest text is at least 9 pixels high.
- Use only the built-in controls to navigate, play, pause, resume and exit. Check any text entry and controller prompts. Pair additional controllers for local 1v1 and 2v2.
- Suspend and resume during a match. Check audio and input again, including reconnecting a controller. Test a docked display, then return to handheld mode.
- Upgrade and remove the game. Check that preferences persist and the Steam shortcut still works after upgrade.

## Publishing through Steam

This download follows [Valve's Desktop Mode guidance](https://help.steampowered.com/en/faqs/view/671A-4453-E8D2-323C/). A Steam Store release is a separate distribution path.

For a native Steamworks release, [Valve currently recommends the Steam Linux Runtime 4.0 SDK](https://github.com/ValveSoftware/steam-runtime#building-in-the-runtime). Build in that SDK and select the matching runtime in Steamworks. Configure a Linux launch option for the executable, upload the game directory as Linux content through [SteamPipe](https://partner.steamgames.com/doc/sdk/uploading), and test a private branch on hardware. Steam handles installation and updates. Skip the Desktop Mode installer for that depot.

Review [Valve's compatibility criteria](https://partner.steamgames.com/doc/steamhardware/compat) for controller access, prompts, text entry, display, readability and default performance. Only Valve can assign a Deck compatibility rating.
