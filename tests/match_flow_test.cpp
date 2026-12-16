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
