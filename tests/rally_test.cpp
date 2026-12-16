#include "app/goal_quips.hpp"
#include "match/match.hpp"

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>

namespace speedball {
namespace {
int count(const TickEvents& events, EventKind kind)
{
    return std::ranges::count(events, kind, &MatchEvent::kind);
}

TEST(Rally, KickoffBallRestsOnTopPlatform)
{
    auto match = make_match(Mode::OneVsOne);
    EXPECT_EQ(match.seat_count, 2);
    EXPECT_EQ(make_match(Mode::TwoVsTwo).seat_count, 4);
    EXPECT_FLOAT_EQ(match.ball.position.x, 160);
    const float resting_y = arena::platforms.front().top + match.ball.half.y;
    EXPECT_FLOAT_EQ(match.ball.position.y, resting_y);
    for (int tick = 0; tick < 60; ++tick) step(match, {});
    EXPECT_FLOAT_EQ(match.ball.position.x, 160);
    EXPECT_NEAR(match.ball.position.y, resting_y, .002f);
    EXPECT_FLOAT_EQ(match.ball.velocity.y, 0);
}

TEST(Rally, NeutralJumpCreatesAnIndependentOrb)
{
    auto match = make_match(Mode::OneVsOne);
    const Vec2 start = match.players[0].position;
    std::array<SeatAction, 4> actions{{{0, true}}};
    step(match, actions);
    ASSERT_EQ(match.jump_orbs.size(), 1u);
    EXPECT_FLOAT_EQ(match.jump_orbs.front().position.x, start.x);
    EXPECT_FLOAT_EQ(match.jump_orbs.front().position.y, start.y);
    EXPECT_EQ(match.jump_orbs.front().side, Side::Left);
    EXPECT_EQ(match.jump_orbs.front().age_ticks, 0);
    actions[0].horizontal = 1;
    step(match, actions);
    ASSERT_EQ(match.jump_orbs.size(), 2u);
    EXPECT_GT(match.jump_orbs.back().position.y, start.y);
    EXPECT_EQ(match.jump_orbs.front().age_ticks, 1);
    reset_match(match);
    EXPECT_TRUE(match.jump_orbs.empty());
}

TEST(Rally, OrbExpiryFreezesWhilePaused)
{
    auto match = make_match(Mode::OneVsOne);
    match.jump_orbs.push_back({{32, 70}, Side::Left, 104});
    set_paused(match, true);
    step(match, {});
    ASSERT_EQ(match.jump_orbs.size(), 1u);
    EXPECT_EQ(match.jump_orbs.front().age_ticks, 104);
    set_paused(match, false);
    step(match, {});
    EXPECT_TRUE(match.jump_orbs.empty());
}

TEST(Rally, OrbReflectsFastBallOnceForEitherColor)
{
    for (Side side : {Side::Left, Side::Right}) {
        auto match = make_match(Mode::OneVsOne);
        match.ball = {{140, 90}, {720, 0}, {4, 4}};
        match.straight_power_shot = true;
        match.jump_orbs.push_back({{160, 90}, side});
        match.last_ball_touch = 1;
        match.ball_momentum = {2, true};
        const auto events = step(match, {});
        EXPECT_EQ(count(events, EventKind::OrbDeflection), 1);
        EXPECT_EQ(count(events, EventKind::Impact), 0);
        EXPECT_TRUE(match.jump_orbs.empty());
        EXPECT_NEAR(match.ball.velocity.x, -720, .01f);
        EXPECT_LT(match.ball.position.x, 145);
        EXPECT_EQ(match.last_ball_touch, 1);
        EXPECT_EQ(match.ball_momentum.hits, 2);
        EXPECT_TRUE(match.ball_momentum.wall_bonus_spent);
    }
}

TEST(Rally, GrazingSweepDeflectsEvenWhenBothEndpointsMissTheOrb)
{
    auto match = make_match(Mode::OneVsOne);
    match.ball = {{154,104.5f},{720,0},{4,4}};
    match.straight_power_shot = true;
    match.jump_orbs.push_back({{160,90},Side::Right});
    EXPECT_EQ(count(step(match, {}), EventKind::OrbDeflection), 1);
    EXPECT_GT(match.ball.velocity.y, 300);
}

TEST(Rally, ReboundingBallCanHitAPlayerOnItsReturnLeg)
{
    auto match = make_match(Mode::OneVsOne);
    match.players[0] = {{128,85},{},{5,7}};
    match.ball = {{140,90},{720,0},{4,4}};
    match.straight_power_shot = true;
    match.jump_orbs.push_back({{160,90},Side::Right});
    const auto events = step(match, {});
    ASSERT_EQ(events.size(), 2u);
    EXPECT_EQ(events[0].kind, EventKind::OrbDeflection);
    EXPECT_EQ(events[1].kind, EventKind::Impact);
    EXPECT_EQ(match.last_ball_touch, 0);
    EXPECT_TRUE(match.jump_orbs.empty());
}

TEST(Rally, OrbUsesRoundNormalAndLetsAnOverlappingBallExit)
{
    auto match = make_match(Mode::OneVsOne);
    match.ball = {{160, 96}, {-720, 0}, {4, 4}};
    match.straight_power_shot = true;
    match.jump_orbs.push_back({{160, 90}, Side::Left});
    EXPECT_EQ(count(step(match, {}), EventKind::OrbDeflection), 0);
    EXPECT_EQ(count(step(match, {}), EventKind::OrbDeflection), 0);
    ASSERT_EQ(match.jump_orbs.size(), 1u);
    match.ball.velocity = {720, 0};
    EXPECT_EQ(count(step(match, {}), EventKind::OrbDeflection), 1);
    EXPECT_GT(match.ball.velocity.y, 300);
    EXPECT_LT(match.ball.velocity.x, 0);
}

TEST(Rally, DropThroughLandsOnTheNextPlatform)
{
    auto match = make_match(Mode::OneVsOne, arena::MapId::FourPlatforms);
    match.players[0] = {{200,99},{},{5,7},true};
    match.players[1] = {{201,99},{},{5,7},true};
    match.ball = {{221,96},{},{4,4},true};
    std::array<SeatAction, 4> actions{};
    actions[0].dive = true;
    step(match, actions);
    EXPECT_LT(match.players[0].position.y, 99);
    EXPECT_FALSE(match.players[0].grounded);
    EXPECT_TRUE(match.jump_orbs.empty());
    for (int i = 0; i < 48; ++i) step(match, {});
    EXPECT_TRUE(match.players[0].grounded);
    EXPECT_NEAR(match.players[0].position.y, 59, .01);
    EXPECT_NEAR(match.players[1].position.y, 99, .01);
    EXPECT_NEAR(match.ball.position.y, 96, .01);
}

TEST(Rally, DropDoesNotPassThroughFloorOrGoalLedge)
{
    for (auto id : {arena::MapId::Default, arena::MapId::ThreePlatforms}) {
        auto match = make_match(Mode::OneVsOne, id);
        const bool floor = id == arena::MapId::Default;
        const float y = floor ? 19.f : 59.f;
        match.players[0] = {{floor ? 75.f : 17.f,y},{},{5,7},true};
        std::array<SeatAction, 4> actions{};
        actions[0].dive = true;
        step(match, actions);
        EXPECT_TRUE(match.players[0].grounded);
        EXPECT_NEAR(match.players[0].position.y, y, .01);
        EXPECT_TRUE(match.jump_orbs.empty());
    }
}

TEST(Rally, JumpTakesPriorityOverDropOnPlatform)
{
    auto match = make_match(Mode::OneVsOne);
    match.players[0] = {{75,77},{},{5,7},true};
    std::array<SeatAction, 4> actions{};
    actions[0].jump = actions[0].dive = true;
    step(match, actions);
    EXPECT_GT(match.players[0].position.y, 77);
    EXPECT_EQ(match.jump_orbs.size(), 1u);
}

TEST(Rally, RepeatedAirborneJumpsCarryMomentum)
{
    auto match = make_match(Mode::OneVsOne);
    match.players[0].position = {110, 70};
    std::array<SeatAction, 4> actions{{{1, true}}};
    EXPECT_EQ(count(step(match, actions), EventKind::Jump), 1);
    const Vec2 first = match.players[0].velocity;
    EXPECT_EQ(count(step(match, actions), EventKind::Jump), 1);
    EXPECT_GT(match.players[0].velocity.y, first.y);
    EXPECT_GT(match.players[0].velocity.x, first.x);
}

TEST(Rally, FasterStrikeLaunchesBallFasterAndReportsOneContact)
{
    const auto strike = [](float speed) {
        auto match = make_match(Mode::OneVsOne);
        match.players[0].position = {130, 80};
        match.players[0].velocity = {speed, 0};
        match.ball.position = {139, 80};
        EXPECT_EQ(count(step(match, {{{1, false}}}), EventKind::Impact), 1);
        const float launch = match.ball.velocity.x;
        EXPECT_EQ(count(step(match, {{{1, false}}}), EventKind::Impact), 0);
        return launch;
    };
    EXPECT_GT(strike(190), strike(65));
}

TEST(Rally, DistinctAirborneHitsBuildSpeedAndChargeOnlyFirstWall)
{
    auto match = make_match(Mode::OneVsOne);
    const auto strike = [](Match& rally) {
        for (auto& player : rally.players) player.position = {85, 40};
        step(rally, {}); // Separate before the next contact.
        rally.players[0] = {{130, 82}, {70, 0}, {5, 7}};
        rally.ball.position = {139, 82};
        rally.ball.velocity = {};
        EXPECT_EQ(count(step(rally, {{{1,false}}}), EventKind::Impact), 1);
        return std::hypot(rally.ball.velocity.x, rally.ball.velocity.y);
    };
    const float first = strike(match);
    const auto one_hit = match;
    const float second = strike(match);
    const float third = strike(match);
    EXPECT_GT(second, first);
    EXPECT_GT(third, second);
    auto at_plateau = match;
    EXPECT_FLOAT_EQ(strike(match), third);
    EXPECT_FLOAT_EQ(strike(match), third);

    const auto rebound = [](Match& rally) {
        rally.ball.position = {12, 145};
        rally.ball.velocity = {-180, 0};
        rally.ball.grounded = false;
        step(rally, {});
        return rally.ball.velocity.x;
    };
    auto fresh = make_match(Mode::OneVsOne);
    const float normal_wall = rebound(fresh);
    auto single = one_hit;
    const float single_wall = rebound(single);
    EXPECT_GT(single_wall, normal_wall);
    const float plateau_wall = rebound(at_plateau);
    EXPECT_GT(plateau_wall, single_wall);
    EXPECT_FLOAT_EQ(rebound(match), plateau_wall);
    EXPECT_FLOAT_EQ(rebound(match), normal_wall);
}

TEST(Rally, ThreeConsecutiveHitsDoNotShowSpeechBubbles)
{
    auto match = make_match(Mode::OneVsOne);
    const auto hit = [&](int seat) {
        for (auto& p : match.players) p.position = {80, 40};
        // Let the ball land and the previous contact end between hits.
        match.ball = {{125, 17}, {0, -160}, {4, 4}};
        step(match, {});
        match.players[seat] = {{130, 82}, {70, 0}, {5, 7}};
        match.ball = {{139, 82}, {}, {4, 4}};
        EXPECT_EQ(count(step(match, {}), EventKind::Impact), 1);
    };
    for (int i = 0; i < 3; ++i) {
        hit(0);
        EXPECT_EQ(GoalQuips{}.visible(match), (std::array<std::string_view, 4>{}));
    }
}

TEST(Rally, LandingOnFloorOrPlatformClearsTheHitChain)
{
    for (const Vec2 landing : {Vec2{125, 17}, Vec2{160, 124}}) {
        auto match = make_match(Mode::OneVsOne);
        match.players[0] = {{130,82}, {70,0}, {5,7}};
        match.ball.position = {139,82};
        ASSERT_EQ(count(step(match, {{{1,false}}}), EventKind::Impact), 1);
        match.players[0].position = {95,40};
        match.ball.position = landing;
        match.ball.velocity = {0,-160};
        step(match, {});
        EXPECT_GT(match.ball.velocity.y, 0); // Even a hard bounce counts as landing.
        match.ball.position = {12,145};
        match.ball.velocity = {-180,0};
        step(match, {});
        EXPECT_NEAR(match.ball.velocity.x, 180 * .78f, .001f);
    }
}

TEST(Rally, BallFloatsAndShoulderHitsHaveUpwardLift)
{
    auto match = make_match(Mode::OneVsOne);
    match.ball.position = {160, 90};
    step(match, {});
    EXPECT_LT(match.ball.velocity.y, 0);
    EXPECT_GT(match.ball.velocity.y, -4.f);
    match.players[0].position = {130, 80};
    match.players[0].velocity = {65, 0};
    match.ball.position = {139, 91};
    match.ball.velocity = {};
    ASSERT_EQ(count(step(match, {{{1, false}}}), EventKind::Impact), 1);
    EXPECT_GT(match.ball.velocity.y, 10);
    EXPECT_GT(match.ball.velocity.x, 0);
}

TEST(Rally, LowerBodySideHitAnglesDownward)
{
    auto match = make_match(Mode::OneVsOne);
    match.players[0].position = {130,80};
    match.players[0].velocity = {65,0};
    match.ball.position = {139,79};
    ASSERT_EQ(count(step(match, {{{1,false}}}), EventKind::Impact), 1);
    EXPECT_GT(match.ball.velocity.x, 0);
    EXPECT_LT(match.ball.velocity.y, -10);
}

TEST(Rally, ExpandedHeadAndWaistContactsLaunchInDifferentDirections)
{
    for (const float facing : {-1.f, 1.f}) {
        auto waist = make_match(Mode::OneVsOne);
        waist.players[0] = {{120,85}, {facing*120,0}, {5,7}};
        waist.ball = {{120 + facing*12,90}, {}, {4,4}};
        ASSERT_EQ(count(step(waist, {}), EventKind::Impact), 1);
        EXPECT_GT(waist.ball.velocity.x * facing, 0);
        EXPECT_NEAR(waist.ball.velocity.y, 0, .01f);

        auto head = make_match(Mode::OneVsOne);
        head.players[0] = {{120,85}, {facing*120,0}, {5,7}};
        head.ball = {{120 + facing*12,103}, {}, {4,4}};
        ASSERT_EQ(count(step(head, {}), EventKind::Impact), 1);
        EXPECT_GT(head.ball.velocity.y, std::abs(head.ball.velocity.x));
    }
    auto top = make_match(Mode::OneVsOne);
    top.players[0].position = {120,85};
    top.ball = {{120,107}, {0,-120}, {4,4}};
    EXPECT_EQ(count(step(top, {}), EventKind::Impact), 1);
    EXPECT_GT(top.ball.velocity.y, 0);
    EXPECT_FLOAT_EQ(top.ball.velocity.x, 0);
}

TEST(Rally, DiveReversesAscentAndPreservesHorizontalMomentum)
{
    auto match = make_match(Mode::OneVsOne);
    auto& player = match.players[0];
    player.position = {130,80};
    player.velocity = {130,85};
    player.grounded = false;
    EXPECT_EQ(count(step(match, {{{0,false,true}}}), EventKind::Jump), 1);
    EXPECT_LT(player.velocity.y, -120);
    EXPECT_FLOAT_EQ(player.velocity.x, 130);
}

TEST(Rally, DirectionalDashBoostsBothWaysWithoutChangingVerticalMovement)
{
    for (const bool airborne : {false, true}) {
        for (const int direction : {-1, 1}) {
            auto normal = make_match(Mode::OneVsOne);
            if (airborne) {
                normal.players[0].position = {130, 80};
                normal.players[0].grounded = false;
                normal.players[0].velocity.y = 24;
            }
            auto dashed = normal;
            step(normal, {});
            step(dashed, {{{0,false,false,direction}}});
            EXPECT_GT(dashed.players[0].velocity.x * direction, 120);
            EXPECT_FLOAT_EQ(dashed.players[0].velocity.y, normal.players[0].velocity.y);
        }
    }
}

TEST(Rally, GroundDashKeepsItsBurstAndSlidesAboutTwiceAsFar)
{
    for (int direction : {-1, 1}) {
        auto match = make_match(Mode::OneVsOne, arena::MapId::Open);
        auto& player = match.players[0];
        player.position = {95, arena::field.bottom + player.half.y};
        const float start = player.position.x;
        step(match, {{{0,false,false,direction}}});
        EXPECT_FLOAT_EQ(player.velocity.x * direction, 170.f);
        for (int tick = 0; tick < 65; ++tick) {
            const float speed = player.velocity.x * direction;
            step(match, {});
            EXPECT_LE(player.velocity.x * direction, speed);
            EXPECT_GE(player.velocity.x * direction, 0.f);
        }
        EXPECT_FLOAT_EQ(player.velocity.x, 0.f);
        EXPECT_NEAR((player.position.x - start) * direction, 51.f, 2.f); // Previously 25.5 units.
    }
}

TEST(Rally, SlideDustStaysAtTheGroundContactAndExpiresWithoutAirbornePuffs)
{
    for (bool grounded : {true, false}) {
        auto match = make_match(Mode::OneVsOne, arena::MapId::Open);
        auto& player = match.players[0];
        player.position = {95, grounded ? arena::field.bottom + player.half.y : 85.f};
        player.grounded = grounded;
        step(match, {{{0,false,false,1}}});
        if (!grounded) {
            for (int tick = 0; tick < 12; ++tick) {
                EXPECT_FALSE(player.grounded);
                EXPECT_TRUE(match.slide_dust.empty());
                step(match, {});
            }
            continue;
        }
        ASSERT_EQ(match.slide_dust.size(), 1u);
        EXPECT_LT(match.slide_dust.front().position.x, player.position.x);
        EXPECT_NEAR(match.slide_dust.front().position.y, arena::field.bottom, .01f);
        const float first_x = match.slide_dust.front().position.x;
        for (int tick = 0; tick < 4; ++tick) step(match, {});
        ASSERT_GE(match.slide_dust.size(), 2u);
        EXPECT_FLOAT_EQ(match.slide_dust.front().position.x, first_x);
        EXPECT_GT(match.slide_dust.front().age_ticks, 0);
        for (int tick = 0; tick < 60; ++tick) step(match, {});
        EXPECT_TRUE(match.slide_dust.empty());
    }
}

TEST(Rally, SideDashPopsASettledBallStraightUpByOneAndAHalfCharacterHeights)
{
    for (const bool platform : {false, true}) {
        for (const int direction : {-1, 1}) {
            auto match = make_match(Mode::OneVsOne);
            const float x = platform ? 160.f : 130.f;
            const float ground = platform ? arena::platforms.front().top : arena::field.bottom;
            match.ball = {{x, ground+4}, {}, {4,4}, true};
            match.players[0] = {{x-16*direction, ground+7}, {}, {5,7}, true};
            std::array<SeatAction, 4> actions{{{static_cast<float>(direction), false, false, direction}}};
            EXPECT_EQ(count(step(match, actions), EventKind::Impact), 0);
            actions[0].dash = 0;
            bool hit = false;
            for (int i = 0; i < 8 && !hit; ++i) hit = count(step(match, actions), EventKind::Impact) == 1;
            ASSERT_TRUE(hit);
            EXPECT_FLOAT_EQ(match.ball.velocity.x, 0);
            EXPECT_GT(match.ball.velocity.y, 0);
            const float start_y = match.ball.position.y;
            float apex = start_y;
            for (int i = 0; i < 50 && match.ball.velocity.y > 0; ++i) {
                step(match, {});
                apex = std::max(apex, match.ball.position.y);
                EXPECT_FLOAT_EQ(match.ball.position.x, x);
            }
            EXPECT_NEAR(apex - start_y, 1.5f * 25.f, .1f);
        }
    }
}

TEST(Rally, WalkingIntoRestingBallAndDashingIntoMovingBallStillHitNormally)
{
    for (const bool dash : {false, true}) {
        auto match = make_match(Mode::OneVsOne);
        match.players[0] = {{120,19}, {75,0}, {5,7}, true};
        match.ball = {{129,16}, {dash ? 26.f : 0.f, 0}, {4,4}, true};
        const auto events = step(match, {{{1,false,false,dash ? 1 : 0}}});
        ASSERT_EQ(count(events, EventKind::Impact), 1);
        EXPECT_GT(match.ball.velocity.x, 10);
    }
}

TEST(Rally, SmogDoesNotCompoundAndDoesNotSlowBall)
{
    auto open = make_match(Mode::OneVsOne);
    auto smog = open;
    open.players[0].position = {115, 65};
    smog.players[0].position = {15, 65};
    open.ball.position = {115, 56};
    smog.ball.position = {15, 56};
    open.ball.velocity.x = smog.ball.velocity.x = 40;
    const std::array<SeatAction, 4> actions{{{1, false}}};
    for (int i = 0; i < 10; ++i) {
        step(open, actions);
        step(smog, actions);
    }
    EXPECT_NEAR(smog.players[0].position.x - 15, (open.players[0].position.x - 115) * .25f, .001f);
    EXPECT_NEAR(smog.ball.position.x - 15, open.ball.position.x - 115, .001f);
    smog.players[0].position.x = open.players[0].position.x;
    step(open, actions);
    step(smog, actions);
    EXPECT_NEAR(smog.players[0].position.x, open.players[0].position.x, .001f);
}

TEST(Rally, PlayersPassThroughTeammatesAndOpponents)
{
    auto match = make_match(Mode::TwoVsTwo);
    for (auto& player : match.players) player.position = {100, 70};
    std::array<SeatAction, 4> actions{{{1, false}, {-1, false}, {-1, false}, {1, false}}};
    step(match, actions);
    EXPECT_GT(match.players[0].position.x, 100);
    EXPECT_LT(match.players[1].position.x, 100);
    EXPECT_LT(match.players[2].position.x, 100);
    EXPECT_FLOAT_EQ(match.players[1].position.x, match.players[2].position.x);
}

TEST(Rally, PlatformsSupportPlayersAndWallsBounceBall)
{
    for (const auto& platform : arena::platforms) {
        auto match = make_match(Mode::OneVsOne);
        match.players[0].position = {(platform.left + platform.right) / 2, platform.top + 12};
        for (int tick = 0; tick < 40; ++tick) step(match, {});
        EXPECT_NEAR(match.players[0].position.y, platform.top + match.players[0].half.y, .001f);
    }
    auto match = make_match(Mode::OneVsOne);
    match.ball.position = {20, 145};
    match.ball.velocity = {-1400, 0};
    EXPECT_EQ(count(step(match, {}), EventKind::GoalCrossing), 0);
    EXPECT_GT(match.ball.velocity.x, 0);
}

TEST(Rally, SweptPortalWorksInBothDirectionsForBothBodies)
{
    for (bool player : {false, true}) {
        for (float direction : {-1.f, 1.f}) {
            auto match = make_match(Mode::OneVsOne);
            Body& body = player ? match.players[0] : match.ball;
            body.position = {159, direction > 0 ? 166.f : 14.f};
            body.velocity = {0, 900 * direction};
            EXPECT_EQ(count(step(match, {}), EventKind::Wrap), 1);
            EXPECT_FLOAT_EQ(body.position.x, 159);
            EXPECT_GT(body.velocity.y * direction, 0);
            EXPECT_LT(body.position.y * direction, 90 * direction);
        }
    }
}

TEST(Rally, HighSpeedGoalRequiresClearanceFromPosts)
{
    for (bool inside : {true, false}) {
        auto match = make_match(Mode::OneVsOne);
        match.ball.position = {40, inside ? 71.f : 93.f};
        match.ball.velocity = {-2400, 50};
        const auto events = step(match, {});
        EXPECT_EQ(count(events, EventKind::GoalCrossing), inside ? 1 : 0);
        if (inside) EXPECT_EQ(match.defending, Side::Left);
        else EXPECT_GT(match.ball.velocity.x, 0);
    }
}
}
}
