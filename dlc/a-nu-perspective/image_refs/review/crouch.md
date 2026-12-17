# Speedball crouch and crouch dash

The first row of each companion sheet lowers the character into a crouch. Play cells 0–3 once, hold 3 while crouched, then use 2, 1, 0 to stand. The second row plays a low dash from push-off through extension and slide to braking. Use 4–7 once, then return to 3 or to the standing transition. The 150 ms dash uses nine 60 Hz ticks distributed 2, 2, 3, 2. The GIF slows the animation for inspection.

Each direction uses a 512 × 256 transparent sheet, four columns by two rows. The cells are 128 × 128 with the same foot pivot (64,116) as the normal sheets. Use nearest-neighbor sampling and drive world displacement from the game. The left sheets are already mirrored. Indices are local to the companion texture. Original sheets and frame numbers remain intact.

The art archive contains both rosters and individual PNGs. Keep the expansion separate when shipping. Base files go in assets/sprites/characters/<id>/sheets. DLC files are referenced by crouchSheets under each character in the pack manifest. Regenerate the CMake build to stage the added base files. The current game still needs input and rendering logic to select these animations.
