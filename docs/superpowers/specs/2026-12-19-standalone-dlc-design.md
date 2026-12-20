# Standalone A Nu Perspective installer

**Goal:** Players with Speedball `v0.1.0-beta.3` can add A Nu Perspective without downloading or building the source. The base installer and its checksums stay unchanged.

**Approach:** Ship a separate, optional DLC ZIP with one shared `character-pack-01` payload, a double-click `install.bat` for Windows, an `install-dlc.sh` for RetroPie, and a short guide. One ZIP avoids duplicated media; separate platform archives would reduce the number of visible scripts but duplicate the same payload. Support RetroPie both from the configuration menu and from Bash. Use the tagged runtime pack only; exclude contributor music and reference material.

**Install:** Resolve the payload relative to the script, even if the extracted folder contains spaces. On Windows, use `%APPDATA%\Speedball\Speedball\dlc\character-pack-01`; on RetroPie, use `${XDG_DATA_HOME:-$HOME/.local/share}/Speedball/Speedball/dlc/character-pack-01`. Install as the current user, offline, without elevation. Validate the payload, stage it before activation, and don't silently overwrite an existing pack. Offer removal of the installed pack without deleting settings or other add-ons. Explain how to relaunch Speedball and find the second character page.

**Verification and delivery:** Test the extracted artifact on a Windows runner and in an isolated Buster environment, including paths with spaces, repeat install, invalid payload and removal without touching user settings. Use GitHub MCP to monitor PR checks and verify release assets. Update the README and RetroPie guide. Verify release-media approval before adding the new ZIP and its separately named checksum to the published prerelease; don't replace existing assets or move the tag.
