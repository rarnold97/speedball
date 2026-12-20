#include "match/match.hpp"
#include "match/match_clock.hpp"
#include "app/double_tap.hpp"

#include <algorithm>
#include <gtest/gtest.h>

namespace speedball {
namespace {
TEST(ArenaMaps, KickoffsStayAtRestOnEveryMap)
{
    for (int i = 0; i < arena::map_count; ++i) {
        auto m = make_match(Mode::TwoVsTwo, static_cast<arena::MapId>(i));
        const auto p = m.ball.position;
        for (int tick = 0; tick < 120; ++tick) step(m, {});
        EXPECT_NEAR(p.x, m.ball.position.x, .01f);
        EXPECT_NEAR(p.y, m.ball.position.y, .01f);
        reset_match(m);
        EXPECT_EQ(static_cast<int>(m.map), i);
    }
}

TEST(ArenaMaps, EveryGoalChargesOnlyItsDefendingTeam)
{
    for (int i=0;i<arena::map_count;++i) {
        const auto id = static_cast<arena::MapId>(i);
        for (const auto& mouth : arena::layout(id).goals) {
            SCOPED_TRACE(i);
            auto m = make_match(Mode::OneVsOne,id);
            m.players[0].position = {55,105}; m.players[1].position = {265,105};
            const bool horizontal = arena::horizontal(mouth.edge);
            const float sign = mouth.edge == arena::Edge::Left || mouth.edge == arena::Edge::Floor ? 1.f : -1.f;
            const float at = mouth.plane+sign*8, middle = (mouth.low+mouth.high)/2;
            m.ball.position = horizontal ? Vec2{middle,at} : Vec2{at,middle};
            m.ball.velocity = horizontal ? Vec2{0,-sign*600} : Vec2{-sign*600,0};
            const auto events = step(m,{});
            EXPECT_EQ(std::ranges::count(events,EventKind::GoalCrossing,&MatchEvent::kind),1);
            EXPECT_EQ(m.segments[mouth.defending_right],2);
            EXPECT_EQ(m.segments[!mouth.defending_right],3);
        }
    }
}

TEST(ArenaMaps, PlayerRedirectCannotPushTheBallInsideTheFivePlatformsGoalDivider)
{
    auto m = make_match(Mode::OneVsOne, arena::MapId::FivePlatforms);
    m.ball.position = {137.93f, 42.1733f};
    m.ball.velocity = {-279.f, 78.5324f};
    m.ball.grounded = false;
    m.players[0] = {{126.051f, 43.642f}, {254.525f, 68.2144f}, m.players[0].half, false};

    const auto events = step(m, {});
    ASSERT_EQ(std::ranges::count(events, EventKind::Impact, &MatchEvent::kind), 1);
    EXPECT_LE(m.ball.position.x + m.ball.half.x, 142.f);
    for (int i = 0; i < 120 && m.phase == Phase::Playing; ++i) {
        step(m, {});
        if (m.phase == Phase::Playing && m.ball.position.y - m.ball.half.y < 51.f)
            ASSERT_LE(m.ball.position.x + m.ball.half.x, 142.f);
    }
}

TEST(ArenaMaps, EveryLaneTransportsBallAndPlayerBothWays)
{
    for (int i=0;i<arena::map_count;++i) {
        const auto id = static_cast<arena::MapId>(i);
        for (const auto lane : arena::layout(id).warps) for (bool forward : {false,true}) for (bool player : {false,true}) {
            auto m = make_match(Mode::OneVsOne,id);
            auto& body = player ? m.players[0] : m.ball;
            const bool h = lane.floor_ceiling;
            const float low = h ? arena::field.bottom : arena::field.left, high = h ? arena::field.top : arena::field.right;
            const float extent = h ? body.half.y : body.half.x;
            const float at = forward ? high-extent-.1f : low+extent+.1f;
            const float offset = (lane.low+lane.high)/2, speed = forward ? 180 : -180;
            body.position = h ? Vec2{offset,at} : Vec2{at,offset};
            body.velocity = h ? Vec2{0,speed} : Vec2{speed,0};
            const auto events = step(m,{});
            EXPECT_EQ(std::ranges::count(events,EventKind::Wrap,&MatchEvent::kind),1);
            EXPECT_LT(std::abs((h ? body.position.y : body.position.x) - (forward ? low : high)),extent+4);
            EXPECT_NEAR(h ? body.position.x : body.position.y,offset,.2f);
        }
    }
}

TEST(ArenaMaps, OpenCornerBanksTheBallInsteadOfHittingASquareWall)
{
    auto m = make_match(Mode::OneVsOne,arena::MapId::Open);
    m.ball.position = {22,21};
    m.ball.velocity = {-380,0};
    step(m,{});
    EXPECT_GT(m.ball.velocity.y,20.f);
}

TEST(ArenaMaps, SpecialGoalsBelongToTheirOwnColorAndRejectClippedShots)
{
    using enum arena::MapId;
    EXPECT_TRUE(arena::layout(Open).solids.empty());
    EXPECT_TRUE(arena::layout(Open).warps.empty());
    EXPECT_EQ(arena::layout(FivePlatforms).warps.size(),2u);
    EXPECT_EQ(arena::layout(Vertical).goals.size(),4u);
    for (auto id : {Vertical,FivePlatforms}) for (const auto& goal : arena::layout(id).goals) {
        EXPECT_EQ(goal.green,goal.defending_right);
        for (float edge : {goal.low,goal.high}) {
            auto m = make_match(Mode::OneVsOne,id);
            const bool h = arena::horizontal(goal.edge);
            const float sign = goal.edge == arena::Edge::Floor || goal.edge == arena::Edge::Left ? 1.f : -1.f;
            const float pos = goal.plane + 6*sign;
            m.ball.position = h ? Vec2{edge,pos} : Vec2{pos,edge};
            m.ball.velocity = h ? Vec2{0,-sign*240} : Vec2{-sign*240,0};
            step(m,{});
            EXPECT_EQ(m.phase,Phase::Playing);
        }
    }
}

void shoot(Match& match, Side defending)
{
    const bool left = defending == Side::Left;
    match.ball.position = {left ? 16.f : 303.f, 71};
    match.ball.velocity = {left ? -700.f : 700.f, 0};
}

TEST(MatchFlow, ThreeGoalsEndMatchAfterFinalDissolve)
{
    for (Mode mode : {Mode::OneVsOne, Mode::TwoVsTwo}) {
        auto match = make_match(mode);
        for (int goal = 1; goal <= 3; ++goal) {
            shoot(match, Side::Left);
            const auto events = step(match, {});
            EXPECT_EQ(std::ranges::count(events, EventKind::GoalCrossing, &MatchEvent::kind), 1);
            EXPECT_EQ(std::ranges::count(events, EventKind::Death, &MatchEvent::kind), match.seat_count / 2);
            EXPECT_EQ(match.segments[0], 3-goal);
            EXPECT_EQ(match.segments[1], 3);
            ASSERT_EQ(match.phase, Phase::Dissolving);
            for (int i = 0; i < goal_sequence_ticks(goal == 3); ++i)
                EXPECT_EQ(std::ranges::count(step(match, {}), EventKind::GoalCrossing, &MatchEvent::kind), 0);
            EXPECT_EQ(match.phase, goal == 3 ? Phase::GameOver : Phase::Playing);
            if (goal < 3) {
                EXPECT_FLOAT_EQ(match.ball.position.x, 160);
                EXPECT_FLOAT_EQ(match.ball.position.y, arena::platforms.front().top + match.ball.half.y);
                EXPECT_FLOAT_EQ(match.ball.velocity.y, 0);
                EXPECT_FLOAT_EQ(match.ball.velocity.x, 0);
                EXPECT_FLOAT_EQ(match.players[0].velocity.y, 0);
            }
        }
        EXPECT_EQ(match.winner, Side::Right);
        reset_match(match);
        EXPECT_EQ(match.phase, Phase::Playing);
        EXPECT_EQ(match.segments, (std::array{3,3}));
        EXPECT_FALSE(match.winner.has_value());
    }
}

TEST(MatchFlow, HoldsFrozenArenaAfterDefendersDisappear)
{
    auto match = make_match(Mode::OneVsOne);
    shoot(match, Side::Right);
    step(match, {});
    const Vec2 frozen_ball = match.ball.position;
    const Vec2 frozen_player = match.players[0].position;
    EXPECT_DOUBLE_EQ((dissolve_ticks - quip_display_ticks) * tick_seconds, 5.0);
    for (int i = 0; i < dissolve_ticks - 1; ++i) {
        EXPECT_TRUE(step(match, {{{1,true}}}).empty());
        ASSERT_EQ(match.phase, Phase::Dissolving);
        EXPECT_FLOAT_EQ(match.ball.position.x, frozen_ball.x);
        EXPECT_FLOAT_EQ(match.players[0].position.y, frozen_player.y);
    }
    step(match, {});
    EXPECT_EQ(match.phase, Phase::Playing);
}

TEST(MatchFlow, PausePreservesScoreAndDissolveTime)
{
    auto match = make_match(Mode::TwoVsTwo);
    shoot(match, Side::Right);
    step(match, {});
    step(match, {});
    set_paused(match, true);
    const int remaining = match.dissolve_remaining;
    for (int i = 0; i < dissolve_ticks; ++i) EXPECT_TRUE(step(match, {}).empty());
    EXPECT_EQ(match.dissolve_remaining, remaining);
    EXPECT_EQ(match.segments, (std::array{3,2}));
    set_paused(match, false);
    EXPECT_TRUE(step(match, {}).empty());
    EXPECT_EQ(match.dissolve_remaining, remaining - 1);
    while (match.phase == Phase::Dissolving) step(match, {});
    shoot(match, Side::Left);
    step(match, {});
    EXPECT_EQ(match.segments, (std::array{2,2}));
}

TEST(MatchFlow, RetainsEdgesAcrossZeroTicksAndConsumesThemOnlyOnce)
{
    auto match = make_match(Mode::OneVsOne);
    MatchClock clock;
    EXPECT_TRUE(clock.advance(match, 0, {{{1,true}}}).empty());
    const auto events = clock.advance(match, 2.0 / 60, {{{1,false}}});
    EXPECT_EQ(std::ranges::count(events, EventKind::Jump, &MatchEvent::kind), 1);
    clock.advance(match, 0, {{{1,true}}});
    clock.pause(match, true);
    clock.pause(match, false);
    EXPECT_TRUE(clock.advance(match, 1.0 / 60, {}).empty());
}

TEST(CpuClock, BatchedAndSplit)
{
    auto batch = make_match(Mode::TwoVsTwo);
    auto split = batch;
    auto manual = batch;
    MatchClock clock, other;
    int decisions = 0, observations = 0;
    TickSource source{{false, false, true, true},
        [&](const Match&) {
            ++decisions;
            std::array<SeatAction, 4> a{};
            a[2].horizontal = observations == 0 ? -1.f : 1.f;
            a[2].dash = observations == 0 ? -1 : 0;
            a[3].horizontal = -1.f;
            return a;
        },
        [&](const Match&, const TickEvents&) { ++observations; }};
    std::array<SeatAction, 4> human{};
    human[0].jump = true;
    human[1].power_edges = {PowerEdge::Press, PowerEdge::Release};
    clock.advance(batch, tick_seconds / 2, human, &source);
    EXPECT_EQ(decisions, 0);
    clock.advance(batch, 20 * tick_seconds, {}, &source);
    EXPECT_EQ(decisions, 8);
    EXPECT_EQ(observations, 8);
    for (int i = 0; i < 8; ++i) {
        std::array<SeatAction, 4> a{};
        if (i == 0) a = human;
        a[2].horizontal = i == 0 ? -1.f : 1.f;
        a[2].dash = i == 0 ? -1 : 0;
        a[3].horizontal = -1.f;
        step(manual, a);
    }
    for (int i = 0; i < 4; ++i) {
        EXPECT_FLOAT_EQ(batch.players[i].position.x, manual.players[i].position.x);
        EXPECT_FLOAT_EQ(batch.players[i].velocity.x, manual.players[i].velocity.x);
    }
    int split_observations = 0;
    TickSource split_source{source.cpu,
        [&](const Match&) { std::array<SeatAction, 4> a{}; a[2].horizontal = split_observations ? 1.f : -1.f; a[2].dash = split_observations ? 0 : -1; a[3].horizontal = -1.f; return a; },
        [&](const Match&, const TickEvents&) { ++split_observations; }};
    for (int i = 0; i < 8; ++i) other.advance(split, tick_seconds, i == 0 ? human : std::array<SeatAction, 4>{}, &split_source);
    for (int i = 0; i < 4; ++i) EXPECT_FLOAT_EQ(batch.players[i].position.x, split.players[i].position.x);
    clock.pause(batch, true);
    clock.advance(batch, tick_seconds, {}, &source);
    EXPECT_EQ(decisions, 8);
    clock.pause(batch, false);
    batch.phase = Phase::Dissolving;
    batch.dissolve_remaining = 1;
    clock.advance(batch, 8 * tick_seconds, {}, &source);
    EXPECT_EQ(decisions, 8);
    EXPECT_EQ(observations, 8);
    EXPECT_DOUBLE_EQ(clock.remainder, 0.0);
    batch.phase = Phase::GameOver;
    clock.advance(batch, tick_seconds, {}, &source);
    EXPECT_EQ(decisions, 8);
    auto plain = make_match(Mode::OneVsOne);
    MatchClock null_clock;
    null_clock.advance(plain, tick_seconds, {});
}

void expect_events_equal(const TickEvents& actual, const TickEvents& expected)
{
    ASSERT_EQ(actual.size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(actual[i].kind, expected[i].kind);
        EXPECT_EQ(actual[i].seat, expected[i].seat);
        EXPECT_EQ(actual[i].side, expected[i].side);
        EXPECT_FLOAT_EQ(actual[i].position.x, expected[i].position.x);
        EXPECT_FLOAT_EQ(actual[i].position.y, expected[i].position.y);
    }
}

void expect_clock_match(const Match& actual, const Match& expected)
{
    EXPECT_EQ(actual.phase, expected.phase);
    EXPECT_EQ(actual.heat_charges, expected.heat_charges);
    EXPECT_EQ(actual.power_taps, expected.power_taps);
    EXPECT_EQ(actual.burn_ticks, expected.burn_ticks);
    for (int i = 0; i < expected.seat_count; ++i) {
        EXPECT_FLOAT_EQ(actual.players[i].position.x, expected.players[i].position.x);
        EXPECT_FLOAT_EQ(actual.players[i].position.y, expected.players[i].position.y);
        EXPECT_FLOAT_EQ(actual.players[i].velocity.x, expected.players[i].velocity.x);
        EXPECT_FLOAT_EQ(actual.players[i].velocity.y, expected.players[i].velocity.y);
        EXPECT_EQ(actual.players[i].grounded, expected.players[i].grounded);
        EXPECT_EQ(actual.side_dashes[i].direction, expected.side_dashes[i].direction);
        EXPECT_EQ(actual.side_dashes[i].remaining_ticks, expected.side_dashes[i].remaining_ticks);
    }
    EXPECT_FLOAT_EQ(actual.ball.position.x, expected.ball.position.x);
    EXPECT_FLOAT_EQ(actual.ball.position.y, expected.ball.position.y);
    EXPECT_FLOAT_EQ(actual.ball.velocity.x, expected.ball.velocity.x);
    EXPECT_FLOAT_EQ(actual.ball.velocity.y, expected.ball.velocity.y);
}

TEST(CpuClock, DissolveSkipsCpuCallbacksAndIgnoresMaskedInputs)
{
    auto match = make_match(Mode::TwoVsTwo);
    match.phase = Phase::Dissolving;
    match.dissolve_remaining = 10;
    match.heat_charges[2] = match.heat_charges[3] = HeatCharge::Ready;
    const auto before = match;
    int decisions = 0, observations = 0;
    TickSource source{{false, false, true, true},
        [&](const Match&) { ++decisions; return std::array<SeatAction, 4>{}; },
        [&](const Match&, const TickEvents&) { ++observations; }};
    std::array<SeatAction, 4> actions{};
    for (int i : {2, 3}) {
        actions[i].horizontal = 1;
        actions[i].jump = actions[i].dive = true;
        actions[i].dash = 1;
        actions[i].power_edges = {PowerEdge::Press, PowerEdge::Release};
    }
    MatchClock clock;
    EXPECT_TRUE(clock.advance(match, 4 * tick_seconds, actions, &source).empty());
    EXPECT_EQ(match.dissolve_remaining, 6);
    EXPECT_EQ(decisions, 0);
    EXPECT_EQ(observations, 0);
    expect_clock_match(match, before);
    EXPECT_TRUE(clock.pending_power[2].empty());
    EXPECT_TRUE(clock.pending_power[3].empty());
}

TEST(CpuClock, ManualTracePreservesBothHumanQueuesAndTickFeedback)
{
    auto initial = make_match(Mode::TwoVsTwo);
    initial.heat_charges[0] = initial.heat_charges[1] = HeatCharge::Ready;
    auto reference = initial;
    std::vector<Match> snapshots;
    std::vector<TickEvents> tick_events;
    TickEvents expected_events;
    bool feedback = false;
    for (int tick = 0; tick < 4; ++tick) {
        std::array<SeatAction, 4> actions{};
        if (tick == 0) {
            actions[0].jump = actions[1].jump = true;
            actions[0].power_edges = {PowerEdge::Press, PowerEdge::Release, PowerEdge::Press};
            actions[1].power_edges = {PowerEdge::Release, PowerEdge::Press, PowerEdge::Release};
        }
        actions[2].horizontal = feedback ? 1.f : -1.f;
        actions[2].dash = tick == 0 ? -1 : 0;
        actions[3].horizontal = feedback ? -1.f : 1.f;
        actions[3].jump = tick == 0;
        auto events = step(reference, actions);
        feedback = std::ranges::any_of(events, [](const auto& e) { return e.kind == EventKind::Jump; });
        expected_events.insert(expected_events.end(), events.begin(), events.end());
        tick_events.push_back(events);
        snapshots.push_back(reference);
    }
    ASSERT_GE(std::ranges::count(tick_events[0], EventKind::Jump, &MatchEvent::kind), 2);
    ASSERT_EQ(reference.heat_charges[0], HeatCharge::Spent);
    ASSERT_EQ(reference.heat_charges[1], HeatCharge::Spent);

    for (bool split : {false, true}) {
        SCOPED_TRACE(split ? "split" : "batched");
        auto match = initial;
        MatchClock clock;
        int decided = 0, observed = 0;
        bool saw_jump = false;
        TickSource source{{false, false, true, true},
            [&](const Match& before) {
                EXPECT_EQ(decided, observed);
                if (decided > 0 && static_cast<std::size_t>(decided) <= snapshots.size())
                    expect_clock_match(before, snapshots[decided - 1]);
                else if (decided > 0) ADD_FAILURE() << "unexpected CPU decision " << decided;
                std::array<SeatAction, 4> actions{};
                actions[0].power_edges = {PowerEdge::Release}; // CPU source must not replace humans.
                actions[1].power_edges = {PowerEdge::Press};
                actions[2].horizontal = saw_jump ? 1.f : -1.f;
                actions[2].dash = decided == 0 ? -1 : 0;
                actions[3].horizontal = saw_jump ? -1.f : 1.f;
                actions[3].jump = decided == 0;
                ++decided;
                return actions;
            },
            [&](const Match& after, const TickEvents& events) {
                ASSERT_LT(observed, 4);
                expect_events_equal(events, tick_events[observed]);
                expect_clock_match(after, snapshots[observed]);
                saw_jump = std::ranges::any_of(events, [](const auto& e) { return e.kind == EventKind::Jump; });
                ++observed;
            }};
        std::array<SeatAction, 4> first{}, second{};
        first[0].jump = first[1].jump = true;
        first[0].power_edges = {PowerEdge::Press};
        first[1].power_edges = {PowerEdge::Release, PowerEdge::Press};
        second[0].power_edges = {PowerEdge::Release, PowerEdge::Press};
        second[1].power_edges = {PowerEdge::Release};
        EXPECT_TRUE(clock.advance(match, 0, first, &source).empty());
        EXPECT_TRUE(clock.advance(match, 0, second, &source).empty());
        EXPECT_EQ(decided, 0);
        EXPECT_EQ(clock.pending_power[0], (std::vector{PowerEdge::Press, PowerEdge::Release, PowerEdge::Press}));
        EXPECT_EQ(clock.pending_power[1], (std::vector{PowerEdge::Release, PowerEdge::Press, PowerEdge::Release}));
        TickEvents events;
        const int frames = split ? 4 : 1;
        for (int frame = 0; frame < frames; ++frame) {
            auto part = clock.advance(match, (split ? 1 : 4) * tick_seconds, {}, &source);
            events.insert(events.end(), part.begin(), part.end());
        }
        EXPECT_EQ(decided, 4);
        EXPECT_EQ(observed, 4);
        EXPECT_TRUE(clock.pending_power[0].empty());
        EXPECT_TRUE(clock.pending_power[1].empty());
        expect_events_equal(events, expected_events);
        expect_clock_match(match, reference);
    }
}

TEST(CpuClock, PauseAndKickoffDiscardQueuedHumanEdges)
{
    auto match = make_match(Mode::TwoVsTwo);
    match.heat_charges[0] = match.heat_charges[1] = HeatCharge::Ready;
    MatchClock clock;
    int decisions = 0, observations = 0;
    TickSource source{{false, false, true, true},
        [&](const Match&) { ++decisions; return std::array<SeatAction, 4>{}; },
        [&](const Match&, const TickEvents&) { ++observations; }};
    std::array<SeatAction, 4> edges{};
    for (int i = 0; i < 2; ++i) {
        edges[i].jump = true;
        edges[i].power_edges = {PowerEdge::Press, PowerEdge::Release};
    }
    clock.advance(match, 0, edges, &source);
    clock.pause(match, true);
    clock.advance(match, tick_seconds, edges, &source);
    clock.pause(match, false);
    const auto after_pause = clock.advance(match, tick_seconds, {}, &source);
    EXPECT_EQ(std::ranges::count(after_pause, EventKind::Jump, &MatchEvent::kind), 0);
    EXPECT_EQ(match.heat_charges[0], HeatCharge::Ready);
    EXPECT_EQ(match.heat_charges[1], HeatCharge::Ready);
    EXPECT_FALSE(match.power_taps[0]); EXPECT_FALSE(match.power_taps[1]);
    EXPECT_EQ(decisions, 1); EXPECT_EQ(observations, 1);

    clock.advance(match, 0, edges, &source);
    match.phase = Phase::Dissolving;
    match.dissolve_remaining = 1;
    const auto kickoff = clock.advance(match, 8 * tick_seconds, edges, &source);
    EXPECT_EQ(std::ranges::count(kickoff, EventKind::Kickoff, &MatchEvent::kind), 1);
    EXPECT_EQ(decisions, 1); EXPECT_EQ(observations, 1);
    EXPECT_DOUBLE_EQ(clock.remainder, 0.0);
    const auto after_kickoff = clock.advance(match, tick_seconds, {}, &source);
    EXPECT_EQ(std::ranges::count(after_kickoff, EventKind::Jump, &MatchEvent::kind), 0);
    EXPECT_EQ(match.heat_charges[0], HeatCharge::Ready);
    EXPECT_EQ(match.heat_charges[1], HeatCharge::Ready);
    EXPECT_FALSE(match.power_taps[0]); EXPECT_FALSE(match.power_taps[1]);
    EXPECT_EQ(decisions, 2); EXPECT_EQ(observations, 2);
}

TEST(MatchFlow, DoubleDownRequiresTwoQuickDistinctPressesPerSeat)
{
    using namespace std::chrono_literals;
    DoubleTap purple, green;
    const DoubleTap::Clock::time_point start{};
    EXPECT_FALSE(purple.press(start));
    EXPECT_FALSE(green.press(start + 100ms));
    EXPECT_TRUE(purple.press(start + 180ms));
    EXPECT_FALSE(purple.press(start + 230ms));
    EXPECT_FALSE(green.press(start + 500ms));
    EXPECT_TRUE(green.press(start + 700ms));
}

TEST(MatchFlow, DiveEdgeSurvivesZeroTicksAndDoesNotRepeat)
{
    auto match = make_match(Mode::OneVsOne);
    match.players[0].position = {130, 90};
    match.players[0].grounded = false;
    MatchClock clock;
    EXPECT_TRUE(clock.advance(match, 0, {{{0,false,true}}}).empty());
    const auto events = clock.advance(match, 2 * tick_seconds, {});
    EXPECT_EQ(std::ranges::count(events, EventKind::Jump, &MatchEvent::kind), 1);
}

TEST(MatchFlow, DashSurvivesZeroTicksWithoutRepeatingAndPauseClearsIt)
{
    auto match = make_match(Mode::OneVsOne);
    match.players[0].position = {130, 90};
    match.players[0].grounded = false;
    MatchClock clock;
    clock.advance(match, 0, {{{0,false,false,1}}});
    clock.advance(match, 2 * tick_seconds, {});
    auto single_dash = make_match(Mode::OneVsOne);
    single_dash.players[0].position = {130, 90};
    single_dash.players[0].grounded = false;
    step(single_dash, {{{0,false,false,1}}});
    EXPECT_GT(single_dash.players[0].velocity.x, 120);
    EXPECT_FLOAT_EQ(match.players[0].velocity.x, single_dash.players[0].velocity.x);
    clock.advance(match, 0, {{{0,false,false,-1}}});
    clock.pause(match, true);
    clock.pause(match, false);
    clock.advance(match, tick_seconds, {});
    EXPECT_GT(match.players[0].velocity.x, 0);
}

TEST(MatchFlow, EquivalentTickInputsAtThirtyAndSixtyFrames)
{
    const auto replay = [](int frames) {
        auto match = make_match(Mode::TwoVsTwo);
        MatchClock clock;
        shoot(match, Side::Right);
        for (int i = 0; i < frames * 8; ++i)
            clock.advance(match, 1.0 / frames, {{{1, i == frames * 7}}});
        return match;
    };
    const auto slow = replay(30), fast = replay(60);
    EXPECT_EQ(slow.segments, fast.segments);
    EXPECT_EQ(slow.phase, fast.phase);
    EXPECT_FLOAT_EQ(slow.ball.position.y, fast.ball.position.y);
    EXPECT_FLOAT_EQ(slow.players[0].position.x, fast.players[0].position.x);
    EXPECT_FLOAT_EQ(slow.players[0].position.y, fast.players[0].position.y);
}
}
}
