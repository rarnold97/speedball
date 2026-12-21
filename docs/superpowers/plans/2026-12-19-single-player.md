# Play vs CPU: Solo and Local Co-op Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task after authorization. Steps use checkbox (`- [ ]`) syntax for tracking. No subagents or commits without explicit authorization.

**Goal:** Play a full first-to-three exhibition from title through rematch with one human versus one rival or two local humans together versus two rivals.

**Architecture:** Keep Play vs CPU as an app session, not a third simulation mode. Pack humans and CPUs by side into the existing lineup. A game-owned team coordinator assigns pressure and cover from one visible snapshot; independent seat brains return ordinary actions inside the fixed-step loop.

**Tech Stack:** C++23, Hazel, SDL2, CMake 3.23+, GTest/CTest, optional `DlcPack`.

**Spec:** `docs/superpowers/plans/2026-12-19-single-player-design.md` in this worktree. The approved Full-app co-op extension and scoring playtest revision govern where they extend the original solo wording. Read both documents before execution.

## Global Constraints

- Plan review before implementation. Work only in `.worktrees/single-player`; preserve existing edits and untracked documents. No commits, pushes, integration or release without explicit authorization. No dependency installation, network, packaging changes or data migration.
- `Mode::OneVsOne` or `Mode::TwoVsTwo`, three segments, ordinary countdown, goals, dissolve, kickoff, pause and rematch. Never mix CPU and human teammates. No slider, unlocks, campaign, persistence, learning service, required randomness or stat changes.
- P1 starts Play vs CPU and picks every rival. Solo has one owner; co-op requires exactly two distinct human input IDs. Only humans vote in co-op. No hardware, ready signal, vacancy or vote for CPU seats. Mirrors and duplicates legal everywhere with usual team colors.
- Only visible bodies, ball, geometry, team orientation and public events. No input, hidden state, future simulation or writes to Match by AI. Same smog, collisions, platforms, openings, health, cooldowns and action effects. Direct dash/dive requests, not synthetic taps. Human powers unchanged; CPU powers optional and omitted here.
- Every rival tries to score, including before a finish is available. Tune judgment, commitment, cadence and geometry, not physics. Preserve local human 1v1/2v2, keyboard, controllers, both aspect ratios and portable desktop/Pi builds.

## Review Focus

1. A rejected pack must expose neither DLC characters nor rank gaps in any cursor (T1–4).
2. P2's lock or a repeated Confirm must not select an opponent; Back from rival two preserves both locks (T2–4).
3. Disconnect during reveal or settings, simultaneous vacancies and remapped Confirm must not steal P1 authority or leak an edge (T10).
4. Duplicate partners must not share combos, learned history or a permanent support assignment (T7–9).
5. Uncontested Kurt must advance the ball; either covering CPU can become the scorer, even on nonstandard goal layouts (T5–8, T11).

---

## Existing flow and interfaces

- `src/platform/input.cpp` emits `LocalInputEvent`: keyboard 0/1, global Escape/F1 at -1, controller instance and optional raw button. `src/app/game_layer.cpp` observes physical state before settings, menu, seat lookup, global pause, vacancy and game-over commands. Preserve observation; gate commands separately.
- `src/app/lobby.hpp`, `src/app/lobby.cpp`: title toggles local `Mode`; join/team/lock/Start lead to `vote_leaders` and `handle_menu` returning a team-packed `Lineup`. `GameLayer::on_input` queues `pending_` for a one-second reveal and drops it without `winner`; `OnUpdate` promotes it. `start_match()` calls `make_match`, resets clock/input and starts three seconds of countdown. `src/match/match.cpp` spawns the left half first, then right, outer then inner. Keep rule code unchanged.
- `src/app/benchmark.cpp` dispatches the **real non-timed app** to `TitleScreen::draw` or `ArenaView::draw_setup`; settings take precedence. `src/view/setup_view.cpp` builds four cards/page, status, markers and winner. `src/app/goal_banner.hpp` defines sprite-order `Character`, not ladder rank. Use the accepted `pack_` from `discover_dlc` (`src/app/dlc_pack.cpp`), never a staging flag or second probe.
- `src/match/match_clock.cpp` queues edges, clamps to eight 1/60 s ticks, snapshots interpolation, calls `step`, aggregates events and breaks on Kickoff. Pause resets the clock, so team state belongs to GameLayer. `src/match/arena.hpp` and `src/match/arena.cpp` define six layouts, including interior and floor/ceiling mouths.
- New files below are proposed, not existing APIs. `speedball_lobby` owns CPU setup, `speedball_game` owns AI and coordination, `speedball_match` remains independent of character and lobby types. No alternate executable or simulation.

## Execution gates and native verification

Sequential tasks; dependencies are minimum prerequisites, not concurrent write permission. Shared CMake, tests, interfaces and build directory require serialization. From the **single-player worktree root**, reuse the existing `build/solo-base` Unix Makefiles cache, native arm64 Release and already generated Conan dependencies from the parent checkout. Do not regenerate dependencies, switch configuration or clean the cache. Stop on conflicting changes, missing tools, mismatched cache or baseline failure.

```sh
git --no-pager --no-optional-locks status --short
test -r /Users/rarnold/code/personal/speedball/build/deps/conan_toolchain.cmake
grep -E '^(CMAKE_HOME_DIRECTORY|CMAKE_BUILD_TYPE|CMAKE_TOOLCHAIN_FILE|CMAKE_OSX_ARCHITECTURES|BUILD_TESTING|SPEEDBALL_STAGE_NU_DLC):' build/solo-base/CMakeCache.txt
cmake --build build/solo-base --config Release --target speedball speedball_tests
ctest --test-dir build/solo-base -C Release --output-on-failure --no-tests=error
```

For T1–11, write the named GTests first. **Red** and **Green** each mean run the exact block in that task. Require the named new cases to be discovered, initially fail for the intended behavior (after minimal declarations if necessary), then pass with all selected regressions. For an already passing characterization, demonstrate sensitivity with a negative control. Assertions show fixture expectations, not implementation. Register new test files in `CMakeLists.txt` under `speedball_tests` at first use. At each green gate inspect `git --no-pager diff --check` and worktree status including untracked files, record evidence and obtain review before dependent work. No intermediate release or commits.

### T1 — Installed ladder (baseline)

**Create:** `src/app/rivals.hpp`, `tests/rivals_test.cpp`; **modify:** `CMakeLists.txt`. Produce `struct Rival { Character character; std::string_view style, habit; };` and inline `std::vector<Rival> available_rivals(const DlcPack*)` in `speedball`.

- [ ] `CpuRoster.OrderAndFallback`: discover real pack as in `tests/setup_flow_test.cpp` using `SPEEDBALL_TEST_DLC_PACK`; null and corrupted isolated copy without fallback as in `tests/dlc_pack_test.cpp`. Assert exact names below, unique keys, nonempty styles and one habit sentence each. `EXPECT_EQ(rejected, base); EXPECT_EQ(base.size(), 4u); EXPECT_EQ(full.size(), 8u);`.
- [ ] Red. Implement table in order, omitting starred rows without accepted pack. Never reorder sprite IDs. All available immediately; rank is filtered index + 1 only.
- [ ] Green.

```sh
cmake --build build/solo-base --config Release --target speedball_tests && ctest --test-dir build/solo-base -C Release -R 'CpuRoster|DlcDiscovery' --no-tests=error --output-on-failure
```

| Character | Style | Habit |
|---|---|---|
| Layne | patient striker | Waits for a high loose ball to land before lining up a grounded shot. |
| Fred* | dash chaser | Dashes early when a loose ball comes within horizontal reach. |
| Kurt | counterattacker | Guards the lane under pressure but breaks out when you overrun the ball or leave it free. |
| Trent* | rebound hunter | Covers the projected rebound instead of chasing the wall impact. |
| Scott | aerial challenger | Chains jumps to intercept high balls even in midfield. |
| Chester* | second-touch attacker | Pops the ball with a grounded dash and jumps only after it rises. |
| Chris | pressure player | Cuts off your next touch and saves the dash until you commit. |
| Maynard* | adaptive closer | After repeated aerial losses, guards the landing until you switch to ground play. |

### T2 — Entry and human locks (T1)

**Create:** `src/app/cpu_setup.hpp`, `src/app/cpu_setup.cpp`, `tests/cpu_setup_test.cpp`; **modify:** `CMakeLists.txt` (`speedball_lobby`), `src/app/lobby.hpp`, `src/app/lobby.cpp`. Keep `std::optional<Lineup> handle_menu(LobbyState&, InputId, MenuAction, const DlcPack*)`; declare same signature `handle_cpu_menu` in lobby.hpp. Add trailing `bool cpu_highlight{}` and `std::optional<CpuSetup> cpu_setup` to LobbyState. Define `CpuStage { Format, Humans, Rivals, Maps }`, `CpuSetup { CpuStage stage; Mode mode; std::array<Character,2> rivals; int pick; std::array<bool,2> vacant; }` initialized to Format, OneVsOne, Layne picks, zero index and no vacancies. Reuse `LobbyState::seats[0..n)` for human IDs, characters, locks and votes; `n` is 1 or 2 by CPU format, never local title mode. Slot 0 input is P1 authority. Unjoined P2 is empty **not vacant**.

- [ ] `CpuSetup.EntryAndLocks`: test keyboard groups and pads; `EXPECT_FALSE(lobby.seats[1].locked); EXPECT_EQ(state.stage, CpuStage::Humans);` after P1 locks alone in co-op. Repeated P1 input cannot join P2. Verify either lock order, no third join, own-only movement/unlock, page changes preserve the other pick, duplicate humans, Back and local title shortcuts.
- [ ] Red. Keep local Left/Right toggle, default and Start/Confirm entry. Up/Down highlights Play vs CPU or returns to locals. Confirm binds P1, opens Solo/Co-op format choice; only P1 navigates it. Back returns to title. In Humans, solo goes straight to P1 pick; co-op permits a distinct valid Confirm to join P2, consuming that press. Assign both humans left. Use existing character page navigation and accepted pack. Back unlocks own pick first; unlocked P1 can return to format, clearing unused P2 state on switching to solo. Advance once when all required humans lock; consume the final press.
- [ ] Green.

```sh
cmake --build build/solo-base --config Release --target speedball_tests && ctest --test-dir build/solo-base -C Release -R 'CpuSetup|Lobby|SetupFlow' --no-tests=error --output-on-failure
```

### T3 — P1 rival sequence, maps and packing (T2)

**Modify:** `src/app/cpu_setup.cpp`, `src/app/lobby.hpp`, `src/app/lobby.cpp`, `tests/cpu_setup_test.cpp`. Add trailing `bool cpu{}` to `LineupSeat`; CPU `input` is unused, never a sentinel for matching. Consume T1 and T2 via `handle_menu` before generic local joining/ready logic.

- [ ] `CpuPicks.P1Only` inject P2 and outsider movement, Confirm, Start and Back on **both** picks; assert index, identities, locks and stage unchanged. `CpuPicks.BackAndDuplicates`: second → first keeps humans locked and prior choices. Exercise all available rows including mirrors and identical partners. `CpuMaps.HumansOnly`: solo direct selection, co-op agreement and split votes, unlock, no result after one lock, all six maps.

```cpp
ASSERT_TRUE(result);
EXPECT_EQ(result->mode, Mode::TwoVsTwo);
for (int i = 0; i < 4; ++i) {
    EXPECT_EQ(result->seats[i].cpu, i >= 2);
    EXPECT_EQ(result->seats[i].team, i < 2 ? Side::Left : Side::Right);
    EXPECT_EQ(result->seats[i].player, i + 1);
}
```

- [ ] Red. Use one P1 cursor over filtered ladder, store identities not ranks. Confirm advances exactly one rival, then Maps. Back from first returns to Humans with picks retained and own locks editable. Solo selects directly with no `voting` or `winner`; Back returns to sole rival. Co-op initializes only two human votes, own Back unlocks; unlocked P1 Back returns to second rival, clearing vote locks/winner. Reuse `vote_leaders` and existing tie policy after both lock (assert membership, not random outcome). No local `ready()` gate. Pack n humans then n CPU opponents, 1-based player numbers, chosen map, no synthetic lobby inputs. Ignore changes during winner reveal except removal.
- [ ] Green.

```sh
cmake --build build/solo-base --config Release --target speedball_tests && ctest --test-dir build/solo-base -C Release -R 'CpuPicks|CpuMaps|CpuSetup|Lobby' --no-tests=error --output-on-failure
```

### T4 — Full app setup and countdown (T3)

**Modify:** `src/view/setup_view.hpp`, `src/view/setup_view.cpp`, `src/view/title_screen.hpp`, `src/view/title_screen.cpp`, `src/view/arena_view.cpp`, `src/app/benchmark.cpp`, `src/app/game_layer.cpp`, `tests/cpu_setup_test.cpp`. `make_setup_frame` adds to `SetupFrame`: `bool cpu_highlight`, `std::optional<CpuSetup> cpu_setup`, `std::vector<Rival> rivals`, `int missing_player` (0 if none), `arena::MapId solo_map` from P1 cursor. Extend `void TitleScreen::draw(Rect, double, Mode, bool, bool cpu_highlight = false)`; pass highlight in non-timed dispatch.

- [ ] `CpuView.TitleToCountdown`: drive public `GameLayer::on_input`, `setup_frame`, `OnUpdate`, `frame` in both formats, valid/base/rejected packs. Assert Kurt rank 3/2/2, both human selections visible across pages, P1 pick number and first rival retained, solo no vote, co-op `ASSERT_EQ(frame.votes.size(), 2u);` and only P1/P2 identifiers. Check reveal timing, `EXPECT_TRUE(game.frame().kickoff_countdown);` and 2/4 seats with correct sprites and colors.
- [ ] Red. Render visible Play vs CPU and format controls, own join/lock badges (no CPU prompt), ordered names/ranks/styles and readable wrapped selected habit, P1-only instructions, selected rivals, Back and reclaim. In `ArenaView::draw_setup` distinguish solo highlight from existing two-marker voting grid. Preserve title fallback, settings, animation, display shortcut and local prompts. Install solo directly via `lineup_` and `start_match()` before pending cancellation. Co-op uses `winner` and normal one-second `pending_` reveal, then the same three-second countdown. No second start or leaked Confirm.
- [ ] Green including actual app.

```sh
cmake --build build/solo-base --config Release --target speedball speedball_tests && ctest --test-dir build/solo-base -C Release -R 'CpuView|Setup|Title|MapView' --no-tests=error --output-on-failure
```

### T5 — Visible perception, scoring and recovery (T1)

**Create:** `src/app/rival_ai.hpp`, `src/app/rival_ai.cpp`, `tests/rival_ai_test.cpp`; **modify:** `CMakeLists.txt` (`speedball_game`). Produce `RivalPitch visible_pitch(const Match&)` copying only `std::array<Body,4> players`, `std::array<Side,4> teams`, `int seat_count`, `Body ball`, `arena::MapId map`. Define `Role { Pressure, Cover }`, `Opportunity assess(const RivalPitch&, int seat)` with own threat, reachable finish, safe possession, intercept time and playable target; `RivalAI(Character)`, `SeatAction tick(const RivalPitch&, int seat, Role)`, `void observe(const RivalPitch&, int seat, const TickEvents&)`, `void kickoff()`, `Intent intent() const` with `Play play; Vec2 target;`. Use active team membership, not a fixed opponent or side.

- [ ] `RivalCore.ThreatAndMotor`: mirrored approaching/receding, near miss, near finish, stranded and idle fixtures; `EXPECT_EQ(urgent, Play::Defend); EXPECT_NE(receding, Play::Defend); EXPECT_EQ(finish, Play::Finish); EXPECT_EQ(stranded, Play::Recover);`. Check hidden input/charge changes leave traces identical, held intent produces one edge per decision for dash, dive and jump, no power edges or aimless jumps.
- [ ] `RivalScore.CreatesAndContinues`: all eight × both sides, stationary opponents, safe loose ball **outside** immediate finishing range, including Default kickoff at `kickoff_x` on `support_y`. Run bounded `tick → step → observe` fixtures. Require own `Impact`, positive projection of outgoing velocity toward a reachable enemy mouth and subsequent attack while lane stays open. `ASSERT_TRUE(ownImpact); EXPECT_GT(towardMouth, 0.f); EXPECT_TRUE(continuedAttack);` Reject merely approaching, opponent touches or passive drift. Redirect into imminent danger mid-commitment and require defense.
- [ ] Red. Assess imminent plausible crossing by mouth plane, span, body clearance, motion and `defending_right`, not half-field or x alone. Defense precedes finish. Pressure creates shots on safe possession: route to shooting side, drive toward enemy mouth and follow through; use profile tactics for approach/contest, recover goal-side when opportunity is lost. Account for multiple goals, solids, droppable support, corners, smog and valid warp lanes. Abandon stalled/unreachable targets for playable space. Estimate only; no simulation lookahead. Hold horizontal, emit deliberate discrete edges on tick cadence, emergency interruption without repeated impulses. Clear intent, timers and edges at kickoff.
- [ ] Green.

```sh
cmake --build build/solo-base --config Release --target speedball_tests && ctest --test-dir build/solo-base -C Release -R 'RivalCore|RivalScore' --no-tests=error --output-on-failure
```

### T6 — Six signature choices without scoring vetoes (T5)

**Modify:** `src/app/rival_ai.hpp`, `src/app/rival_ai.cpp`, `tests/rival_ai_test.cpp`. Consume T5 `tick` and `intent` under Pressure. Use identical non-emergency, non-finishing snapshots for paired comparisons.

- [ ] `RivalStyle.HighMidfield`: `EXPECT_EQ(layneJumps, 0); EXPECT_GE(scottJumps, 2);` across separate reachable decisions. `LooseBeforeCommit`: `EXPECT_EQ(fredDashes, 1); EXPECT_EQ(chrisDashes, 0);`. `KurtChallengedVsFree`: `EXPECT_EQ(challenged, Play::Cover); EXPECT_EQ(overrun, Play::BreakOut); EXPECT_NE(uncontested, Play::Cover);` require T5 actual forward touch without overrun. `TrentRebound`: `EXPECT_NE(target.x, sideWallImpact.x);` and verify steering toward projected rebound.
- [ ] Red. Layne waits for landing then grounds shot, advances low; Scott chains only reachable high jumps, not low/unreachable. Fred dashes early in horizontal reach, not overhead/outside. Chris cuts off next touch, dashes on visible commitment, not stationary input guesses. Kurt guards challenged lane until overrun but **takes free possession now**. Trent anticipates wall rebound, cancels on redirect, mouth or opening. Assert action traces for every negative and positive condition, including relevant second human rather than always P1. Keep all T5 scoring cases green.
- [ ] Green.

```sh
cmake --build build/solo-base --config Release --target speedball_tests && ctest --test-dir build/solo-base -C Release -R 'RivalStyle|RivalScore|RivalCore' --no-tests=error --output-on-failure
```

### T7 — Per-seat sequences and learning (T6)

**Modify:** `src/app/rival_ai.hpp`, `src/app/rival_ai.cpp`, `tests/rival_ai_test.cpp`. Use T5 `observe`, `kickoff` and seat-tagged public events.

- [ ] `RivalSequence.ChesterNeedsOwnRise`: `EXPECT_NE(pop.dash, 0); EXPECT_FALSE(flat.jump); EXPECT_TRUE(ownRise.jump); EXPECT_FALSE(interrupted.jump);`. `MaynardDistinctContests`: on comparable challenged snapshots `EXPECT_EQ(initial, Play::Cover); EXPECT_NE(oneLoss, Play::GuardLanding); EXPECT_EQ(repeatedLosses, Play::GuardLanding); EXPECT_EQ(afterKickoff, Play::GuardLanding); EXPECT_NE(afterGroundSwitch, Play::GuardLanding); EXPECT_EQ(freshMatch, Play::Cover);`.
- [ ] Red. Chester grounded dash-pop requires own Impact and observed reachable rise, never just a request or partner touch. Cancel on interception, failed/expired setup, role loss, emergency or kickoff. Maynard starts goal-side under challenge; count distinct personally contested aerial losses to either human once each, not repeated frames, partner impacts or unrelated touches. Saturate bounded match history, guard landing after repeated losses, reset tactic on human ground play. Keep only completed bounded history across kickoff. Test fresh instances, emergency interrupts and free-ball scoring for both.
- [ ] Green.

```sh
cmake --build build/solo-base --config Release --target speedball_tests && ctest --test-dir build/solo-base -C Release -R 'RivalSequence|RivalStyle|RivalScore' --no-tests=error --output-on-failure
```

### T8 — Switchable pair coordination (T7)

**Create:** `src/app/rival_team.hpp`, `src/app/rival_team.cpp`, `tests/rival_team_test.cpp`; **modify:** `CMakeLists.txt` (`speedball_game`). `RivalTeam(const Lineup&)` owns `std::array<std::optional<RivalAI>,4>` indexed by active CPU seat, plus optional pressure seat. Produce `std::array<SeatAction,4> decide(const RivalPitch&)`, `void observe(const RivalPitch&, const TickEvents&)`, `void kickoff()`, `Role role(int seat) const` for active CPU seats.

- [ ] `RivalTeam.SwitchAndShoot`: same-character pair, mirrored sides, swap intercept advantage without changing IDs. `EXPECT_NE(team.role(a), team.role(b)); EXPECT_EQ(team.role(b), Role::Pressure);` after b gains the lane. Require distinct cover target/steering, stable tie, no oscillation, both seats initiating attacks and each former cover taking an open finish in separate real-step fixtures. Neither should wait for a teammate to touch first. `IndependentTwins`: one Chester pop or Maynard learning history must not trigger its partner's second touch or adaptation. Test solo pressure and human slots untouched.
- [ ] Red. Assess both seats from one immutable pitch **before** ticking either. Prioritize immediate goal defense, then best reachable shot, then viable shooting-side possession/intercept. Keep incumbent on near ties, stable seat tie-break initially, switch on better opportunity without blocking an open shot. Other seat covers a playable rebound or counter lane rather than double-chasing; reassess after redirects. Tick each brain once, observe each with its own ID. Reset assignments and both transient plays on kickoff; no shared profile state. Never infer CPUs from mode alone.
- [ ] Green.

```sh
cmake --build build/solo-base --config Release --target speedball_tests && ctest --test-dir build/solo-base -C Release -R 'RivalTeam|RivalScore|RivalSequence' --no-tests=error --output-on-failure
```

### T9 — Compose one or two actions per fixed tick (T4, T8)

**Modify:** `src/match/match_clock.hpp`, `src/match/match_clock.cpp`, `src/app/game_layer.hpp`, `src/app/game_layer.cpp`, `tests/match_flow_test.cpp`, `tests/cpu_setup_test.cpp`. Append `const TickSource* source = nullptr` to existing `MatchClock::advance` keeping `TickEvents` return. `TickSource` holds `std::array<bool,4> cpu`, `std::function<std::array<SeatAction,4>(const Match&)> decide`, `std::function<void(const Match&, const TickEvents&)> observed`. Only GameLayer adapter receives Match and projects `visible_pitch` for `std::optional<RivalTeam>`.

- [ ] `CpuClock.BatchedAndSplit`: fractional, eight-tick clamp, split vs batched, pause, dissolve through Kickoff, GameOver and null source. `EXPECT_EQ(zeroTickCalls, 0); EXPECT_EQ(clampedTeamCalls, 8); EXPECT_EQ(nonPlayingCalls, 0); EXPECT_EQ(clock.remainder, 0.0);` at kickoff. Compare both human queues including ordered power edges and both CPU bodies/events to manual `step` trace; one held decision gives one dash. Verify observations affect the next tick within the same frame.
- [ ] Red. After human pending edges drain, immediately before each Playing `step`, call team once and replace only masked active CPU actions, neutral on non-play. Observe immediately post-step only for continuing play, not aggregated frame events. Keep interpolation, clamp, kickoff break and null-source path. In `start_match` construct fresh team and mask from lineup flags on every CPU match/rematch; clear on leaving. In `OnUpdate` skip countdown and freeze decisions, learning, timers and roles on pause/vacancy/non-play. Reset team on Kickoff alongside input clearing before next countdown, not on ordinary pause. Preserve audio, quips, powers, scoreboard and both winner names.
- [ ] Green.

```sh
cmake --build build/solo-base --config Release --target speedball speedball_tests && ctest --test-dir build/solo-base -C Release -R 'CpuClock|CpuView|Match|Power|Rival' --no-tests=error --output-on-failure
```

### T10 — Human ownership, reclaim and menu lifecycle (T9)

**Modify:** `src/app/game_layer.hpp`, `src/app/game_layer.cpp`, `src/app/cpu_setup.cpp`, `src/app/controller_settings.hpp`, `src/app/controller_settings.cpp`, `tests/cpu_setup_test.cpp`, `tests/virtual_controller_test.cpp`. Add private `bool GameLayer::consume_cpu_input(const LocalInputEvent&, bool fresh_press)` (true stops dispatch); `void ControllerSettings::close()` dismisses overlay and capture without rebinding.

- [ ] `CpuOwner.ReclaimAndAuthority`: remove P1, P2 or both in setup, either pick, vote/reveal, countdown, play, pause/settings, exit, dissolve and game over. Test competing pad, both keyboard groups, -1 shortcuts, virtual removal, remapped South held/released. `EXPECT_EQ(reclaimed.pick, before.pick); EXPECT_EQ(reclaimed.stage, before.stage); EXPECT_EQ(nextMissing, 2);` after first of two claims. Assert old owner rejected, P1 replacement alone owns both picks, P2 replacement owns only P2 actions, no advance/jump/power/resume/rematch on claim. `CpuOwner.MenuIsolation`: solo owner only; co-op retain normal seated human pause/post-game controls, not outsider commands.
- [ ] Red. Gate after `observe` but before settings and global shortcuts. Allow lifecycle events, valid initial P2 join and stage-specific T2–3 commands. Keyboard-wide Escape/F1 only with a seated keyboard, never a claimant. Skip CPU in `controller_slots`, hardware matching, missing banners, vacancy, Back reconstruction and settings assignment. Preserve focus-loss pause. On removal mark only previously joined human vacant, clear their lobby input, clear queued/held/tap state, dismiss overlays, freeze setup or pause live match except GameOver. During reveal cancel `pending_` and winner, return to human voting with locks released and choices retained. Show lowest missing player first; process additional removals while suspended.
- [ ] Accept only fresh Confirm by an unassigned available ID for an actual vacancy; synchronize corresponding lobby and active lineup input and vacancy flags. Consume through physical release, keep suspended until all filled, require explicit resume for paused play. Game-over Confirm starts fresh countdown with same picks, map and devices; Back returns to CPU Maps with votes unlocked and picks retained, not local lobby reconstruction. Confirmed title exit clears session and team. Preserve local vacancy ordering and cancellation behavior.
- [ ] Green.

```sh
cmake --build build/solo-base --config Release --target speedball speedball_tests && ctest --test-dir build/solo-base -C Release -R 'CpuOwner|CpuPicks|CpuMaps|SetupFlow|Controller|LocalInput' --no-tests=error --output-on-failure
```

### T11 — Real simulation and full exhibition regression (T10)

**Modify:** `tests/rival_ai_test.cpp`, `tests/rival_team_test.cpp`, `tests/cpu_setup_test.cpp`. Use T8–9 and public GameLayer APIs; no test-only public mutation seam.

- [ ] `CpuSimulation.GeometryAndScoring`: deterministic profiles × both orientations across six layouts. Seed legal positions at actual walls, supports, smog, warp ends and near goals including FivePlatforms interior mouths and Vertical Floor/Ceiling. Assert bounded progress to touch/intercept or playable recovery, no repeated blocked pursuit, targetless jumps or kickoff edges. Repeat traces ignoring cosmetic RNG. Rerun T5 forward touches and T8 attacks by each seat; include open shooting lanes resulting in actual enemy `GoalCrossing`, not just a role label. Record map, seat, side, profile, tick and public trace on failure.
- [ ] `CpuExhibition.TitleThroughRematch`: drive keyboard and controller sequences as in `tests/setup_flow_test.cpp` from title, solo on every map and co-op with exactly two humans; cover base, rejected and accepted packs, duplicates and mixed rosters. Use matching votes for deterministic paths. Script bounded real updates through countdown, movement by both CPUs, pause/reclaim, goals/dissolve/kickoff, three goals, winner, rematch countdown and resumed play. `ASSERT_TRUE(reachedGameOverWithinBudget); EXPECT_EQ(goalsByWinningSide, 3); EXPECT_TRUE(rematch.kickoff_countdown);` Check restored meters, same seats and fresh role/history via T7–9 fixtures. Back out and start local play without CPU residue. A seeded Match test cannot substitute for a missing app path.
- [ ] Red then green using first line. Fix only demonstrated defects in owning tasks. Run both full suites unchanged including local 1v1/2v2 title, join, team lock, Start, voting/ties/reveal, disconnect, controller settings, powers, rematch and installed assets. Use a separate staged build with the same native dependency setup. Verify named tests actually ran, no hidden skips. OFF does not exclude preferences DLC; keep test discovery isolated.

```sh
cmake --build build/solo-base --config Release --target speedball speedball_tests && ctest --test-dir build/solo-base -C Release -R 'CpuSimulation|CpuExhibition|RivalScore|RivalTeam' --no-tests=error --output-on-failure
ctest --test-dir build/solo-base -C Release --no-tests=error --output-on-failure
cmake -S . -B build/solo-dlc -G 'Unix Makefiles' -DCMAKE_TOOLCHAIN_FILE=/Users/rarnold/code/personal/speedball/build/deps/conan_toolchain.cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 -DBUILD_TESTING=ON -DSPEEDBALL_STAGE_NU_DLC=ON -DSPEEDBALL_STAGE_NU_MUSIC=OFF
cmake --build build/solo-dlc --config Release --target speedball speedball_tests
ctest --test-dir build/solo-dlc -C Release --no-tests=error --output-on-failure
git --no-pager diff --check
```

### T12 — Human acceptance and tuning (T11; separate evidence)

- [ ] In isolated test accounts with absent, rejected without fallback, then accepted pack, launch `open build/solo-base/Speedball.app` or `open build/solo-dlc/Speedball.app`. Record actual 4/4/8 ranks, readable controls and habits at 4:3 and 16:9. Complete solo by keyboard alone and pad alone on Default, Open, ThreePlatforms, FourPlatforms, FivePlatforms and Vertical. Complete co-op through rematch with two pads and mixed devices. Verify own locks, P1-only two picks and Back, duplicate partners, both votes, reveal, powers, unplug/reclaim, pause, kickoff, game over, rematch and exit. Observe both rivals initiate, switch and finish rather than camp. Recheck local modes. Record environment, steps and outcomes separately from GTest.
- [ ] Compare adjacent rivals in both orders under similar conditions. Base: Layne–Kurt, Kurt–Scott, Scott–Chris. Full: Layne–Fred, Fred–Kurt, Kurt–Trent, Trent–Scott, Scott–Chester, Chester–Chris, Chris–Maynard. Record tester, pack, map, pair, perceived harder rival, scoring pressure, recognizable habit and counterplay. In ladder order probe first touch, popping over dash, conceded space, pre-bounce redirect, low recovery attack, disrupting second touch, drawing pressure then playing behind, varying attack height/timing.
- [ ] If later rivals consistently feel easier or styles blur, tune T5–8 judgment/cadence/commitment, rerun T11 and affected comparisons. Win rate alone proves neither identity nor order. Report missing hardware or testers as outstanding, never passed.

## Self-review and rollback

Roster and navigation T1–4; ownership and two-human voting T2–4/T10; all eight positive/negative behaviors, active scoring and independent switchable roles T5–8/T11; fixed-tick fairness, phase freezes and rematch reset T7–11; full app and local regression T4/T10–12; subjective order T12 only. Check diff for unchanged simulation balance, no CPU hardware route and no mutable character-keyed brain. Hold integration on any failed gate; roll back only authorized feature changes in reverse dependency order, preserving unrelated work. No migration.
