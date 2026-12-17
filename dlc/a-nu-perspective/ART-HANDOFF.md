# A Nu Perspective · art handoff · 1.7.0

The game-facing pack lives at `assets/dlc/character-pack-01/`. Its [manifest](../../assets/dlc/character-pack-01/manifest.json) lists the exact relative paths for every character, including the additional crouch sheets. The ZIP contains only the 48 runtime files. It excludes studies, previews, music and the reference video.

| ID | Character | Scoring quips | Death phrases | Art and both facings |
| --- | --- | ---: | ---: | --- |
| 05-backwards-cap | Fred | 22 | 1 | [Studies](image_refs/05-backwards-cap/) |
| 06-black-leather | Trent | 29 | 1 | [Studies](image_refs/06-black-leather/) |
| 07-flame-tattoos | Chester | 36 | 1 | [Studies](image_refs/07-flame-tattoos/) |
| 08-stage-mic | Maynard | 25 | 1 | [Studies](image_refs/08-stage-mic/) |

## Files and playback

- `assets/dlc/character-pack-01/manifest.json` contains the four bios, names and sheet references. The four files in `dialogue/` keep the original wording. The [bio mockup](image_refs/review/character-bios.html) paginates the three longer descriptions. It is separate from the game UI.
- `assets/dlc/character-pack-01/sprites/characters/<id>/sheets/` holds the two original 24-cell sheets per character and two 8-cell companion sheets, each with matching JSON. The primary sheets retain their original order, timing and (64,116) pivot. For crouching, see the [timing notes](image_refs/review/crouch.md) and [slowed preview](image_refs/review/crouch-roster.gif).
- Only the base characters' own crouch companions were added at `assets/sprites/characters/<id>/sheets/` for Layne, Scott, Kurt and Chris. No base dialogue, title images, maps or music changed.
- `assets/dlc/character-pack-01/title-screen/` contains the 1280 × 720 fallback, four staircase frames, four transitions, animation JSON and a transparent 12-cell spin atlas. Maynard's head bobs every 1.4 seconds. Trent turns every 2.8 seconds. Fred is about 20% smaller than the first title pass. The [16:9 loop](image_refs/review/title-preview.gif) and [4:3 loop](image_refs/review/title-preview-4x3.gif) include live text from the SDL renderer.
- `src/view/title_screen.cpp` looks for `dlc/character-pack-01/title-screen/` beside the runtime title directory, then under the existing SDL preferences directory. It draws the installed label and pack name separately. Restart after installing or removing. The original title stays available if the DLC is absent or incomplete. Published beta.2 lacks this change.
- `src/view/pixel_text.cpp` adds the semicolon used by Trent. Regression checks are in `tests/title_screen_test.cpp` and `tests/pixel_text_test.cpp`.
- `dlc/a-nu-perspective/image_refs/<id>/` contains the supplied references, generated source artwork and facing comparisons. Shared sources, prompts and review material are in `image_refs/review/`. Trent's existing MP4 remains at its original path.

## Title motion and sprite detail

Fred (05) unfolds his arms and reaches forward. Chester (07) stands for the inhale, bends his knees and sings from his original crouch. The wind contracts toward his face. The notes travel up and left. The original poses remain in the last two beats. Each optional `transition` in `title-screen/animation.json` occupies the last part of its 350 ms beat. The four transitions last 175, 115, 175 and 115 ms. Older four-frame players can skip them without changing the 1.4-second loop. Trent completes his turn in two loops.

The 128 × 128 gameplay cells and pivots are unchanged. The renderer in `src/app/benchmark.cpp`, `src/view/arena_view.{cpp,hpp}` and `src/view/setup_view.hpp` uses native cells at 1280 pixels of playfield width. Smaller windows downsample the scene. At 1920 and 2560 pixels wide, Scale2x refines the edges using existing colors and renders 192 and 256 pixels per cell respectively. [Compare all eight characters at 1080p](image_refs/review/sprite-comparison.png). The rendering changes require a rebuilt game. Installing the art ZIP alone updates the main title poses.

Regression coverage in `tests/title_screen_test.cpp` checks the wind, poses, notes and planted feet. `tests/sprite_resolution_test.cpp` checks detail, framing and pose changes. The DLC integration checkout also checks all 512 movement and companion cells across both facings against the source sheets at native scale. Review of the new poses and display scaling is pending. The earlier credits and rights notes apply.

## Verification

On December 14, 2026, both clean macOS builds in the DLC integration checkout (713f5d1 with local changes) passed 144 of 144 CTest cases. The build in `build/check` includes the DLC. The build in `build/check-base` omits it. SDL captures covered 640, 960, 1280, 1920 and 2560 pixels of gameplay width and both title aspect ratios. The logo, center and footer matched the earlier frames pixel for pixel. Hardware performance and a manual playthrough remain unverified.

### Earlier export checks

Local macOS arm64 development sources based on 173823c with working-tree edits, SDL2 software renderer, C++23 and GTest. Four title tests and one font test passed. The title tests covered the original title, installed animation, independent rotation, head movement, the loop boundary and a simulated missing spin sheet. The isolated preview harness used the actual renderer with a temporary pack layout. The label and controls are visible in both formats.

| Preview | 16:9 | 4:3 |
| --- | --- | --- |
| Installed title | [View](image_refs/review/title-installed-16x9.png) | [View](image_refs/review/title-installed-4x3.png) |
| Base title | [View](image_refs/review/title-base-16x9.png) | [View](image_refs/review/title-base-4x3.png) |
| Longest quips and death lines | [View](image_refs/review/long-lines-16x9.png) | [View](image_refs/review/long-lines-4x3.png) |

Dialogue previews use injected data with the four DLC sheets in temporary slots, in the table order above. Death lines were wrapped to 38 columns for the preview. The runtime dialogue strings remain intact. JSON syntax, manifest references, atlas rectangles, anchors, mirrored cells, transparency, glyph coverage, animation durations and ZIP contents passed independent checks.

**Pending** — End-to-end installation, character page switching, live scoring and death line assignment, input and rendering for crouch moves, in-game bio pagination, combined music shuffle, and roster and audio behavior after removal. No music was supplied for export in this contribution. Existing downloads and source files were left untouched.

## Credits and approvals

The project owner supplied the poses, likeness references, video, bios and dialogue. Artwork was generated with built-in image_gen and prepared with ImageMagick using the Speedball designs. The existing title scene and logo were reused. The owner requested the last Fred size adjustment. Review of the resized title, revised Chester art and new crouch sets remains pending. No permission to redistribute likenesses, photographs, source video, quoted lyrics or recordings was documented. Confirm rights before publishing.
