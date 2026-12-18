# RetroPie 4.8 on Raspberry Pi 4 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Ship a verified 32-bit Pi 4 ZIP with one offline installer accessible from RetroPie or Bash, including systems that have no Ports menu.

**Architecture:** Cross-build in Linux Docker and execute in an independent Buster armhf environment. Package the installed game behind one launcher, use a transactional per-user installer, and validate the delivered ZIP before permitting release.

**Tech Stack:** C++23, Hazel, SDL2, GTest, CMake, Docker, QEMU, Bash and Buster-compatible Python 3.7 on the Pi, Python 3.12 for publishing, GitHub Actions.

**Spec:** [RetroPie design](../specs/2026-12-16-retropie-pi4-design.md)

## Global Constraints

- Raspberry Pi 4, RetroPie 4.8, Raspbian 10 Buster, ARMv7 hard float, glibc 2.28. No desktop or network requirement on target.
- Preserve all other installers and desktop defaults. Package base assets and dependency licenses only. Do not change system libraries or RetroArch bindings.
- Use `Speedball-<tag>-retropie-rpi4-armhf.zip`. Publication stays explicit, default-branch only. No pushes, releases or tags during implementation.
- Full build requires a complete checkout with Hazel and media. Use the sparse checkout only for source edits and lightweight tests. Run the container proof on a Docker host with adequate storage before enabling the required release stage.

## Review Focus

- A new toolchain can leak post-2.28 dependencies even when the executable is correctly tagged ARM (1).
- Separate controllers or stale input after disconnect must never combine into an exit (2).
- User-specific XML, custom Ports entries and unrelated software must survive install, upgrade and removal (3).
- USB staging loses executable bits and can include spaces, a renamed script, or truncated data (3–4).
- A successful build with an omitted or modified Pi ZIP must not publish (5).

---

### Task 1: Prove Buster compatibility before release integration

**Files:** create `packaging/retropie/Dockerfile`, `packaging/retropie/build-and-test.sh`, `packaging/retropie/verify-runtime.sh`, `packaging/retropie/armhf.cmake`; adapt `CMakeLists.txt` only where cross builds require it.

- [ ] Define the runtime verifier `verify-runtime.sh GAME_DIR` first. Assert `readelf -h -l -A` reports ELF32 ARM EABI hard float, `/lib/ld-linux-armhf.so.3` and VFP arguments. Reject missing imports or GLIBC versions above 2.28 on the binary and all private shared objects. Verify rejection of a host binary and an incomplete stage.
- [ ] Use a pinned C++23-capable cross compiler with a Buster sysroot and matching target C++ runtime, not a modern distro's armhf system libraries. Use the existing dependency versions, build SDL with KMSDRM, EGL/GLES, ALSA, udev and joystick support. Check the pinned Hazel revision. Keep build tools native; set CMake's cross-compiling emulator for GTest discovery.
- [ ] Build a `cmake --install` tree and collect dependency notices. Run `--check-assets` from outside the installed directory and the ARM test binary with QEMU in a clean Buster userland. Assert compiled SDL backend availability, not just presence of headers. Reject build-directory library dependencies. Record the image/toolchain versions and exact commands in `docs/retropie.md`.
- [ ] Proceed to release wiring only after these checks pass. If a compatible runtime cannot be demonstrated, report the failure rather than weakening version checks or substituting Debian 12.

### Task 2: Fullscreen launch and exit to EmulationStation

**Files:** `src/app/main.cpp`, `src/app/benchmark.{hpp,cpp}`, `src/platform/window.{hpp,cpp}`, `tests/window_test.cpp`, `tests/virtual_controller_test.cpp`.

- [ ] Add tests for the SDL virtual-pad Start and Back events with a controllable monotonic clock: `EXPECT_FALSE(exit_requested(999)); EXPECT_TRUE(exit_requested(1000));` after simultaneous down at 0 ms. Repeat with staggered down events measuring from the second press. Assert false after release, focus loss, disconnect, split pads, or desktop mode. Verify single-button input still reaches gameplay.
- [ ] Run `ctest --test-dir build/dev -R 'Window|VirtualController|RetroPie' --output-on-failure` and confirm the missing behavior fails. Pass `--retropie` from `main` via `run_benchmark` to `run_game`, defaulting to false. Request fullscreen desktop at creation, track chord state per SDL instance before game/menu dispatch, check each frame, and leave via the existing teardown path. Provide F10 exit in this mode only.
- [ ] Rerun the focused tests and full suite, including four-controller join/selection. Check flags with and without `--benchmark-goalmouth`.

### Task 3: One offline installer for two entry points

**Files:** create `packaging/retropie/install.sh.in`, `packaging/retropie/installer.py`, `packaging/retropie/Speedball.sh`, `tests/test_retropie_installer.py`.

- [ ] Write temporary-home integration tests against a disposable filesystem. Assert `len(ports_entries) == 1` after two installs; an absent Ports entry is registered with `.sh .SH` and `bash %ROM%`. Exercise global and local configs, standard symlinks, custom systems, already configured Ports, conflicting locations, missing permissions, malformed XML, and unrelated existing files. Assert rollback leaves the old game playable and backups intact. Confirm removal preserves user settings and another installed port.
- [ ] Run `python3 -B -m unittest discover -s tests -p test_retropie_installer.py` to establish red. Implement the installer as a self-contained Bash entry with embedded Python 3.7-compatible logic. Resolve sibling `speedball.tar.gz` from the script path. Support menu prompts and terminal install, update and uninstall without requiring a payload for removal. Validate platform, space, digest, archive members, system dependencies and staged game before activation. Reject path traversal or links. Never source USB content as root.
- [ ] Supply a launcher at `~/RetroPie/roms/ports/Speedball.sh` running `~/RetroPie/ports/speedball/speedball --retropie` in the foreground. Log errors under the player's home. Restrict elevation to validated, backed-up, protected XML changes; if unavailable, fail cleanly. Track owned paths and created entry across upgrades. Test interruption, corruption, insufficient space and uninstall after third-party edits. Rerun the installer suite to green.

### Task 4: Exercise the package users receive

**Files:** create `packaging/retropie/package.py`, `packaging/retropie/README.txt`, `tests/test_retropie_package.py`; extend `packaging/retropie/build-and-test.sh` and `docs/retropie.md`.

- [ ] Test the exact ZIP members `install.sh`, `speedball.tar.gz`, `README.txt`, with no absolute paths, links or contributor media. Verify a damaged payload is refused without touching the installed game. Run `python3 -B -m unittest discover -s tests -p 'test_retropie*.py'` before and after implementation.
- [ ] Generate the installer with a SHA-256 for the payload. Test both `bash install.sh` and `bash 'Install Speedball.sh'` from a different working directory using paths containing spaces and no executable permissions on USB files. Run the real installed binary in Buster, test upgrades and removal in isolation, and verify launcher arguments and exit propagation.
- [ ] Document extraction, File Manager copy/rename, F4 fallback, Parse Gamelists Only, restarting EmulationStation, rollback, logs, uninstall, and the Pi hardware checklist. Require actual offline launch after USB removal, audio and accelerated output, exit/relaunch, both aspect ratios and live 2v2. Record display size and compare p95 to 33.3 ms; label untested hardware pending.

### Task 5: Make the Pi ZIP required for stable and beta releases

**Files:** `packaging/release_assets.py`, `tests/test_release_assets.py`, `.github/workflows/platform-build.yml`, `.github/workflows/release.yml`, `docs/github-actions.md`, `README.md`.

- [ ] Assert `assets.asset_names('v1.2.3', 'retropie-rpi4-armhf') == ('Speedball-v1.2.3-retropie-rpi4-armhf.zip',)` and the equivalent beta name. Assert seven packages from six stages, including Pi checksum, and failure for missing, altered or wrong-SHA Pi artifacts. Run `python3 -B -m unittest discover -s tests -p test_release_assets.py` to see failures first.
- [ ] Add the stage to the matrix with QEMU ARM support and an appropriate timeout. Run `bash packaging/retropie/build-and-test.sh v0.0.0-beta.0 dist/retropie-rpi4-armhf` on a full checkout. Include the stage in both download filters, manifest and checksum verification. Retain the existing protected dry-run and publish distinction. Update download and release docs without claiming an unpublished ZIP is live.
- [ ] Run all packaging tests, workflow lint and `git diff --check`. Verify a six-stage dry run on the approved source when available. Never publish a tag as a test. Record anything not exercised locally or on Pi hardware separately.
