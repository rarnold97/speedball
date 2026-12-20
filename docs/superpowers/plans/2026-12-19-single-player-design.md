# Single player: pick your rival

Design for approval, 2026-12-19. One local human plays one CPU in a normal first-to-three exhibition. Picking the rival picks the challenge: no difficulty slider, unlocks, campaign, CPU teammates or changes to multiplayer balance.

## Starting a match

Proposed flow: select Single Player, choose your character, choose your rival, pick an existing arena, then enter the normal countdown. One keyboard or controller operates every step; no second join, ready signal or CPU map vote. Back returns one step without discarding earlier picks. Keep duplicate characters legal, with the usual opposing team colors. In the rival picker, list available opponents in ladder order with a style label and one sentence describing the habit to watch. Use the same loaded roster as multiplayer: if the DLC is absent or rejected, neither picker offers a DLC character. Display ranks within the available list; identify profiles by character, never by displayed rank. Existing local multiplayer entry and selection stay intact. The human alone controls pause and post-game menus.

## Full-app co-op extension (for approval)

Play vs CPU offers the solo flow above or local co-op: exactly two humans on one team against two CPU rivals. Each human selects and locks their own character. Player 1 (the input that starts Play vs CPU) then selects both rivals sequentially from the same installed ladder. In solo P1 selects the sole rival. Only P1 can change, confirm or back out of a rival pick. Back on the second rival returns to the first without clearing the human lineup. Mirror and duplicate picks remain legal. Compared with each human picking one rival, the P1-only approach keeps a single cursor and confirm owner throughout opponent selection.

Proposed co-op defaults: both humans vote on the existing maps; CPU seats neither vote nor wait for a device. The usual countdown, first-to-three, pause and rematch run in the full game. A disconnected human leaves a reclaimable human seat, never a vacant CPU seat. On the CPU team, one rival contests while the other covers a rebound or counter; switch roles as the better opportunity changes. Either rival takes an open shot. Same-character AI partners have separate decision state. Human-vs-human modes are unchanged.

Acceptance: drive both modes from title to rematch. In co-op verify P2 can lock their own character but cannot advance or alter either rival pick, that starting requires two humans but not four devices, and that both CPU seats can initiate an attack. Check base and DLC rosters and regression-test the existing local lobby.

## Opponent ladder

Read top to bottom, skipping unavailable rows. All available rivals can be selected immediately. These are priorities, not compulsory moves; an immediate scoring threat can interrupt any signature play.

| Rival | Decision in open play | Counterplay |
|---|---|---|
| Layne — patient striker | Wait for a high loose ball to land; line up a grounded shot. | Win the first touch. |
| Fred (DLC) — dash chaser | Dash early when a loose ball enters horizontal reach. | Pop it over his committed dash. |
| Kurt — counterattacker | Stay goal-side of the ball until the attacker overruns it; then break out. | Use the space he concedes. |
| Trent (DLC) — rebound hunter | On a wall-bound ball, cover the projected rebound rather than chase the impact point. | Redirect before the bounce. |
| Scott — aerial challenger | Chain jumps for a reachable high interception, including in midfield. | Attack low while he recovers. |
| Chester (DLC) — second-touch attacker | Set up a grounded dash-pop; jump for the finish only after the ball actually rises. | Disrupt the setup or intercept the second touch. |
| Chris — pressure player | Cut off the next touch; save the dash until the human's visible movement commits them. | Draw him forward and play behind him. |
| Maynard (DLC) — adaptive closer | Start goal-side. After repeatedly losing aerial contests, guard the landing rather than jumping again. Return to ordinary coverage when the human switches to ground play. | Vary the height and timing of attacks. |

## Approaches

Chosen: a shared decision tree with character-specific branches. Common goal defense, positioning and recovery are fixed once; each profile changes an observable choice or sequence. Eight independent trees offer more freedom but duplicate essential match sense and could drift on fixes. A speed-only difficulty scale would not deliver the requested personalities.

## Match contract

Use the existing 1v1 simulation. On each fixed gameplay tick, combine human input with one CPU `SeatAction` before `step` (`src/match/match.hpp`). The CPU observes bodies, ball, arena geometry, team orientation and public play events, not controller input, future simulation states or private human intentions. Estimate intercepts from visible motion; never write position, momentum, health or cooldowns. Same physics, smog, platforms, wrap openings and action rules on every rung.

Proposed priority order: imminent threat to own goal → reachable scoring opportunity → profile's preferred contest or setup → recover goal-side. A threat means the ball is approaching the defending goal with a plausible crossing soon, not merely that it is on that half. Keep an intent between decisions; emit discrete action edges intentionally rather than pressing jump or dash every tick. Use reaction cadence, commitment time and interception judgment for secondary tuning, not boosted stats. Movement must respect actual map geometry. A shared fallback abandons an unreachable target and returns to playable space. V1 bots need movement, jump, dive and dash; using optional power shots is not required. A human's power shots remain available under normal rules.

Playtest revision — every rival, base or DLC, plays to score. A reachable finish is not a prerequisite to attacking: when the ball is safely winnable, get onto its shooting side and advance it toward the opposing mouth. Continue the attack while the lane stays open; yield to an imminent threat. Kurt protects the goal-side lane when challenged but takes uncontested possession without waiting for the human to overrun the ball. Personality changes which risks a rival takes, not whether it attempts a goal.

Freeze AI decisions, timers and learning during pause and non-playing phases. At kickoff clear stale movement edges and active plays. Maynard retains only a bounded history of observed contests within the match; clear it on a new match or rematch. No persistence, randomness requirement or learning service. Numeric thresholds, exact reaction windows, aiming geometry and tuning values belong to the builder and playtesters.

## Input policy (proposed defaults)

Fairness is measured at the match-action boundary. The CPU requests dash and dive directly, without synthesizing double-taps or controller events. It still commits to its choice, observes its profile's reaction interval and uses only the effects the simulation grants that seat. Test that one decision produces one discrete edge, not a fresh dash on every held tick.

The device that confirms Single Player owns setup, gameplay and menus. Other devices cannot move either seat or pause the match. If the owner disconnects, suspend play and prompt for explicit Confirm from an available device to reclaim the human seat; never assign the CPU seat to hardware. Test that unrelated input cannot take over before a vacancy and that reclaim does not leak Confirm into play.

## Acceptance

- One device can start and finish a solo match on each existing map. Base-only and loaded-DLC builds show four and eight selectable rivals respectively, in the order above. An invalid pack behaves like base-only. Verify keyboard and controller navigation, Back, mirror picks, countdown, pause, kickoff and game over; recheck local multiplayer.
- GTest scenarios drive the tree from fixed snapshots: each signature choice and a situation where it should not apply. Compare Fred vs Chris on a loose ball before the attacker commits; compare Layne vs Scott on a high ball. Verify Chester cancels an interrupted combo and Maynard changes tactics after repeated losses but starts fresh in the next match.
- Exercise the AI through real match steps, on both team orientations. Check for pursuit through solid walls, repeated jumps with no target, stale actions after kickoff, and stalls around platforms or wrap openings.
- Playtest ladder ordering separately from correctness. Record perceived difficulty and recognizable counterplay for each adjacent pair with and without DLC; tune if testers consistently find a later opponent easier. Win rate alone is not proof of a distinct personality.
