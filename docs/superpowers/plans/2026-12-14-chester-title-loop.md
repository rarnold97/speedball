# Chester title loop implementation plan

**Goal:** Triple Chester’s authored inhale, emit notes for 16 seconds, and immediately inhale again while the final notes drift out.

**Scope:** DLC title only. Preserve the shared 1,400 ms staircase loop, Trent’s 2,800 ms rotation, both aspect ratios and base fallback. Use the existing C++/SDL title renderer and GTest.

- [ ] Inspect the four title poses and transition artwork against their durations in `assets/dlc/character-pack-01/title-screen/animation.json`. Identify the inhale interval and isolate Chester and baked notes without covering adjacent actors.
- [ ] In `tests/title_screen_test.cpp`, pin the first inhale (no inherited notes), first emission, final emission before the 16-second cutoff, surviving notes across the seam, and identical timing on subsequent cycles. Verify the new cases fail before implementation.
- [ ] In `src/view/title_screen.cpp` and `.hpp`, sample Chester separately from elapsed title time. Composite his authored poses and animate notes from his mouth using emission age rather than render frame count. Use title-image coordinates to keep the origin attached at either aspect ratio.
- [ ] Build and run the title tests and full suite. Inspect two cycles at 16:9 and 4:3 for a clean seam, no duplicate notes, and unchanged surrounding animation. Check the title without the pack.
