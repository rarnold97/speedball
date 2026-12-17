# Contributing to DLC-1: A Nu Perspective

Use this guide when delivering art, character sheets, dialogue, or match music. **There are two folders for this pack.** `dlc/a-nu-perspective/` is the contributor workspace; [`assets/dlc/character-pack-01/`](../../assets/dlc/character-pack-01/) holds the game-facing character and title exports. `character-pack-01` is the pack ID. Keep it and the character IDs stable when changing names or art. Paths in the [pack manifest](../../assets/dlc/character-pack-01/manifest.json) are relative to the manifest, not the repo root.

## Where to put your work

| Contribution | Destination from repo root |
| --- | --- |
| Reference images, concept art, motion studies | `dlc/a-nu-perspective/image_refs/` (authoring only; group new studies by character ID) |
| Finished character sheets and metadata | `assets/dlc/character-pack-01/sprites/characters/<id>/sheets/` |
| Scoring quips and death phrases | The character’s `dialogue` file in the manifest, under `assets/dlc/character-pack-01/dialogue/` |
| Title art, frames, and animation metadata | `assets/dlc/character-pack-01/title-screen/` |
| Finished match music, one MP3 per track | `dlc/a-nu-perspective/audio/music/` |

**Status:** These are source/export locations, not player install directories. The published `v0.1.0-beta.2` does not discover this pack. Some pack assets and title support are in development in the workspace. Delivering files is not evidence of a working loader, installer, or in-game test. Keep DLC-only content out of the base sprite, title, and `soundtrack/music/` folders: base builds can otherwise ship it to everyone.

## Characters: concept → sheets → dialogue

1. Find the character in the manifest before editing: Fred (`05-backwards-cap`), Trent (`06-black-leather`), Chester (`07-flame-tattoos`), or Maynard (`08-stage-mic`). Keep editable art and references separate from runtime exports. Use the approved concept for silhouette, palette, and proportions; indicate in the handoff if a design still awaits approval.
2. Export **two transparent 768 × 512 PNG sheets**, one per facing, with matching JSON beside each PNG. Use a 6 × 4 grid of 128 × 128 cells with no margins. Read cells left to right: idle 0–3, walk 4–15, jump/landing 16–23. Keep feet anchored at (64, 116) from the cell’s top left; mirror the right-facing poses for the left sheet. Follow the [sprite import reference](../../assets/sprites/IMPORT-24-FRAME.txt) for pose order, timing, and filtering. Use the manifest’s exact filenames and case; verify the metadata’s image name and rectangles against the exported PNG. GIFs are review material, not sheets.
3. Edit the character’s dialogue JSON. `quips` are spoken by scoring players; `deathQuotes` belong to defenders. Each new character needs nonblank lines in both lists, including **at least one death phrase**. Keep existing approved lines when adding more. For additions to a base character, identify that character explicitly in the handoff; do not replace the base pool or invent an unimplemented manifest key. Preview long lines at both aspect ratios.

## Title artwork

Use the existing [animation metadata](../../assets/dlc/character-pack-01/title-screen/animation.json) as the template: export a 1280 × 720 static `title-screen.png` and the referenced frame PNGs under `frames/`. If changing frame count, timing, or the optional overlay sheet, update its metadata in the same change. Check that every referenced image exists and that frame durations sum to the loop duration. Leave room for the game’s **DLC installed** text and menu controls in both 4:3 and 16:9; do not bake installation status into the artwork. The base title must still work without the pack.

## Match music

Export finished `.mp3` files to `dlc/a-nu-perspective/audio/music/`. A file there is a candidate for the **combined base + DLC match shuffle**, not a replacement for the base playlist or title cue. Audition the beginning and end, check for clipping, and note any intentional alternate mix. Include track credit and redistribution permission in the handoff. Select only approved MP3 exports for distribution; `.webm`, partial downloads, and reference media are not playable pack assets. Leave other contributors’ source files intact.

## Handoff checklist

- List changed repo-relative paths, character IDs or track names, credits, permission to redistribute, and any pending approvals. Stage only the files for this contribution, not the entire downloads or references folder.
- Check changed JSON with `python3 -m json.tool <path>` and check its referenced files separately; valid JSON alone does not prove a sheet or track loads. For visual changes, include a preview of both facings or both title aspect ratios, as applicable.
- When a DLC-capable build is available, test with and without the pack. Installed: the original four characters remain on page one, the DLC four appear on page two, scoring and death lines belong to the correct characters, match music includes both libraries, and the title identifies the installed pack. Removed: the base roster, title, and soundtrack still work. Record the build and results; mark unrun checks **pending**.
- DLC-1 adds **no maps**. Four characters per selection page is a browsing rule, not an increase in the four-player match limit.
