# Standalone DLC Installer Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Add the optional A Nu Perspective pack to an existing `v0.1.0-beta.3` installation from an offline ZIP, without downloading the source.

**Architecture:** One builder exports the exact tagged runtime pack and two per-user installer entry points. Platform smoke tests install and remove the extracted ZIP in isolated preference directories before the ZIP can be published.

**Tech Stack:** Python standard library for building the ZIP and the Buster installer, Bash, Windows PowerShell 5.1, a batch launcher, and GitHub Actions.

**Spec:** [Standalone DLC design](../specs/2026-12-19-standalone-dlc-design.md)

## Global Constraints

- Base compatibility: `v0.1.0-beta.3`; build pack from `assets/dlc/character-pack-01` in that tag. No base installer or tag changes. No contributor soundtrack or reference material.
- Windows: `%APPDATA%\Speedball\Speedball\dlc\character-pack-01`. RetroPie: `${XDG_DATA_HOME:-$HOME/.local/share}/Speedball/Speedball/dlc/character-pack-01`. No administrator access, source tree, or network on the player machine.
- Test Windows and Buster before publication. Monitor PR checks and verify GitHub Release assets through GitHub MCP. Confirm release-media approval before upload.

## Review Focus

1. Extracted folders and preference paths with spaces must work from a different current directory (tasks 1–2).
2. A missing or modified payload must not create a partial install or overwrite a working pack (tasks 1–2).
3. A repeat install must not silently replace a pack; removal must leave settings, other DLC and manually installed packs intact (tasks 1–2).
4. The source tag must not pull contributor recordings or source files into the artifact (task 1).
5. A successful base-game build must not be mistaken for successful DLC installer verification (task 3).

### Task 1: Package and install on RetroPie

**Files:** `packaging/dlc/package.py`, `packaging/dlc/install-dlc.sh`, `packaging/dlc/install_dlc.py`, `tests/test_dlc_installer.py`.

- [ ] Add a failing package test for the exact `character-pack-01` file inventory from the source tag and exclusion of everything outside the runtime pack. Assert staged installation from paths with spaces, damaged-file rejection, repeat refusal, and removal that preserves settings and other packs.
- [ ] Implement `python3 packaging/dlc/package.py RELEASE_TAG OUTPUT_ZIP`. Read the tagged runtime files with Git, limit them to the manifest, dialogue, sprites, title assets and tagged SFX, and generate a sorted SHA-256 file manifest. The archive contains the pack, manifest, scripts and player guide. Build `Speedball-v0.1.0-beta.3-a-nu-perspective.zip` without modifying release assets.
- [ ] Implement `bash install-dlc.sh [install|uninstall]` using the existing RetroPie dialog/text pattern and Buster Python 3.7. Resolve sibling files from the script, validate the file manifest, refuse an existing destination, and move the validated staging directory into place. Record ownership and refuse removal of packs without a matching ownership marker and intact inventory. Test both terminal and renamed menu entry points.

### Task 2: Add the Windows installer

**Files:** `packaging/dlc/install.bat`, `packaging/dlc/install-dlc.ps1`, `tests/retropie_dlc_windows.ps1`.

- [ ] Add a Windows smoke test for `install.bat install` and `install.bat uninstall`, using disposable `%APPDATA%` and an extracted ZIP path containing spaces. Assert exact pack placement, status propagation, corrupt payload refusal, repeat refusal, and untouched neighboring settings.
- [ ] Add a double-click batch entry using the standard Windows PowerShell executable, `-NoProfile` and a quoted `%~dp0` path. With no action, offer install/remove and keep the result visible. Implement the same checksum, staging, no-overwrite and ownership checks in PowerShell 5.1. No system-wide execution-policy changes.

### Task 3: Verify and document the downloadable artifact

**Files:** `.github/workflows/dlc.yml`, `packaging/dlc/README.txt`, `README.md`, `docs/retropie.md`.

- [ ] Build the ZIP once, smoke-test those exact extracted bytes on Windows and in offline Buster armhf with a disposable home, and expose the final ZIP and separate checksum as workflow artifacts only after both checks pass. Use fixtures rather than modifying a player's system or preferences.
- [ ] Explain Install from USB, Windows double-click, DLC roster verification, compatibility and uninstall. Verify the PR's platform checks using GitHub MCP. Once distribution is cleared, attach the tested ZIP and separate checksum to `v0.1.0-beta.3`; verify the published asset with GitHub MCP. Do not replace the existing `SHA256SUMS` or republish the base game.
