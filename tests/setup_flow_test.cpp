#include "app/game_layer.hpp"

#include <gtest/gtest.h>

#include <fstream>

namespace speedball {
namespace {
constexpr InputId keys{InputKind::Keyboard, 0};
constexpr InputId pad(int id) { return {InputKind::Controller, id}; }

void lock_votes(GameLayer& game, std::initializer_list<InputId> inputs)
{
    ASSERT_TRUE(game.setup_frame());
    ASSERT_TRUE(game.setup_frame()->voting);
    for (auto input : inputs) game.on_input({input, LocalButton::Confirm});
    ASSERT_TRUE(game.setup_frame()->winner);
    game.OnUpdate(1.f);
}

void start_play(GameLayer& game, std::initializer_list<InputId> inputs)
{
    ASSERT_NO_FATAL_FAILURE(lock_votes(game, inputs));
    game.OnUpdate(3.f);
}

void start_crouch_test_match(GameLayer& game, InputId other)
{
    const auto press = [&](InputId input, LocalButton button) { game.on_input({input, button}); };
    for (int i = 0; i < 4; ++i) press(keys, LocalButton::Confirm);
    press(other, LocalButton::Confirm);
    press(other, LocalButton::Right);
    press(other, LocalButton::Confirm);
    press(other, LocalButton::Confirm);
    press(keys, LocalButton::Start);
    ASSERT_NO_FATAL_FAILURE(start_play(game, {keys, other}));
}

TEST(DlcSetup, RealPackSupportsMixedRosterThroughKickoff)
{
    const auto pack = discover_dlc(std::filesystem::path(SPEEDBALL_TEST_DLC_PACK).parent_path().parent_path(), {});
    ASSERT_TRUE(pack);
    GameLayer game({}, AspectRatio::FourByThree, {}, &*pack);
    const auto other = pad(42);
    const auto press = [&](InputId id, LocalButton button) { game.on_input({id, button}); };
    press(keys, LocalButton::Start);
    ASSERT_EQ(game.setup_frame()->roster_page, 0);
    press(keys, LocalButton::Confirm);
    press(keys, LocalButton::Confirm);
    press(keys, LocalButton::Confirm); // Purple Layne.
    press(other, LocalButton::Confirm);
    press(other, LocalButton::Right);
    press(other, LocalButton::Confirm);
    press(other, LocalButton::Right);
    press(other, LocalButton::Right);
    const auto dlc_page = game.setup_frame();
    ASSERT_TRUE(dlc_page);
    ASSERT_EQ(dlc_page->roster_page, 1);
    EXPECT_EQ(dlc_page->cards[0].character, static_cast<int>(Character::Fred));
    ASSERT_GT(dlc_page->bio_pages, 1u);
    press(other, LocalButton::BioPage);
    EXPECT_EQ(game.setup_frame()->bio_page, 1u);
    press(other, LocalButton::Down);
    press(other, LocalButton::Confirm); // Green Chester.
    press(keys, LocalButton::Start);
    ASSERT_NO_FATAL_FAILURE(start_play(game, {keys, other}));
    ASSERT_FALSE(game.setup_frame());
    EXPECT_EQ(game.frame().seat_count, 2);
    EXPECT_EQ(game.frame().seats[0].character, static_cast<std::size_t>(Character::Layne));
    EXPECT_EQ(game.frame().seats[1].character, static_cast<std::size_t>(Character::Chester));
}

TEST(CrouchSlide, DownChangesOnlyTheGroundedPoseAndPauseClearsIt)
{
    GameLayer game;
    ASSERT_NO_FATAL_FAILURE(start_crouch_test_match(game, pad(42)));
    GameLayer control;
    ASSERT_NO_FATAL_FAILURE(start_crouch_test_match(control, pad(42)));
    control.OnUpdate(.125f);
    const auto standing = control.frame().seats[0];
    game.on_input({keys, LocalButton::Down});
    game.OnUpdate(.125f);
    const auto crouching = game.frame().seats[0];
    EXPECT_TRUE(crouching.crouching);
    EXPECT_FLOAT_EQ(crouching.x, standing.x);
    EXPECT_FLOAT_EQ(crouching.y, standing.y);
    game.on_input({keys, LocalButton::Down, false});
    EXPECT_FALSE(game.frame().seats[0].crouching);
    game.on_input({keys, LocalButton::Start});
    game.on_input({keys, LocalButton::Start});
    game.on_input({keys, LocalButton::Down});
    ASSERT_TRUE(game.frame().seats[0].crouching);
    game.on_input({keys, LocalButton::Start});
    game.on_input({keys, LocalButton::Start});
    EXPECT_FALSE(game.frame().seats[0].crouching);
}

TEST(CrouchSlide, GroundSlideUsesFacingAndSurvivesReleaseBeforeTheFirstTick)
{
    GameLayer game;
    ASSERT_NO_FATAL_FAILURE(start_crouch_test_match(game, pad(42)));
    const auto before = game.frame().seats[0];
    game.on_input({keys, LocalButton::Down});
    game.on_input({keys, LocalButton::Up});
    EXPECT_EQ(game.frame().seats[0].companion_frame, 4);
    game.OnUpdate(0.f);
    game.on_input({keys, LocalButton::Down, false});
    game.OnUpdate(.05f);
    const auto after = game.frame();
    EXPECT_GT((after.seats[0].x - before.x) * (before.left ? -1 : 1), 3.f);
    EXPECT_FALSE(after.seats[0].airborne);
    EXPECT_TRUE(after.jump_circles.empty());
}

TEST(CrouchSlide, DoubleDownStillDivesInMidair)
{
    GameLayer game;
    ASSERT_NO_FATAL_FAILURE(start_crouch_test_match(game, pad(42)));
    game.on_input({keys, LocalButton::Up});
    game.OnUpdate(.05f);
    const auto before = game.frame();
    ASSERT_TRUE(before.seats[0].airborne);
    ASSERT_EQ(before.jump_circles.size(), 1u);
    game.on_input({keys, LocalButton::Down});
    game.on_input({keys, LocalButton::Down, false});
    game.on_input({keys, LocalButton::Down});
    game.OnUpdate(.05f);
    const auto after = game.frame();
    EXPECT_GT(after.seats[0].y, before.seats[0].y);
    EXPECT_EQ(after.jump_circles.size(), 2u);
}

TEST(CrouchSlide, RemappedControllerJumpSlidesInHeldDirectionInMidair)
{
    const auto dir = std::filesystem::temp_directory_path() / ("speedball-slide-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(std::filesystem::create_directory(dir));
    struct Cleanup { std::filesystem::path dir; ~Cleanup() { std::filesystem::remove_all(dir); } } cleanup{dir};
    std::ofstream(dir / "controller-bindings.json") << R"({"version":1,"slots":[{"jump":"south","power":"west"},{"jump":"north","power":"west"}]})";
    GameLayer game({}, AspectRatio::FourByThree, dir);
    const auto other = pad(42);
    game.on_input({other, LocalButton::ControllerConnected});
    ASSERT_NO_FATAL_FAILURE(start_crouch_test_match(game, other));
    const auto jump = [&] {
        game.on_input({other, LocalButton::ControllerSettings, true, PadButton::North});
        game.on_input({other, LocalButton::ControllerSettings, false, PadButton::North});
    };
    jump();
    game.OnUpdate(.05f);
    const auto before = game.frame().seats[1];
    ASSERT_TRUE(before.airborne);
    ASSERT_EQ(game.frame().jump_circles.size(), 1u);
    game.on_input({other, LocalButton::Down, true, PadButton::DpadDown});
    game.on_input({other, LocalButton::Right});
    jump();
    game.on_input({other, LocalButton::Right, false});
    game.OnUpdate(.05f);
    const auto after = game.frame();
    EXPECT_GT(after.seats[1].x - before.x, 3.f);
    EXPECT_TRUE(after.seats[1].airborne);
    EXPECT_FALSE(after.seats[1].crouching);
    EXPECT_EQ(after.jump_circles.size(), 1u);
}

TEST(SetupFlow, TitleDisplayShortcutWorksForPadAndKeyboardWithoutChangingGameMode)
{
    GameLayer game;
    int toggles = 0;
    const auto toggle = [&] { ++toggles; };
    game.on_input({pad(3), LocalButton::Right});
    for (auto input : {pad(3), keys}) {
        game.on_input({input, LocalButton::Back}, toggle);
        game.on_input({input, LocalButton::Back, false}, toggle);
        ASSERT_TRUE(game.setup_frame()->title);
        EXPECT_EQ(game.setup_frame()->mode, Mode::TwoVsTwo);
    }
    EXPECT_EQ(toggles, 2);
    game.on_input({keys, LocalButton::Start}, toggle);
    ASSERT_FALSE(game.setup_frame()->title);
    game.on_input({keys, LocalButton::Back}, toggle);
    EXPECT_TRUE(game.setup_frame()->title);
    EXPECT_EQ(toggles, 2);
}

TEST(SetupFlow, StartOpensLobbyWithoutJoiningAndBackRestartsTitleClock)
{
    GameLayer game;
    game.OnUpdate(Hazel::Timestep(.4f));
    EXPECT_NEAR(game.title_elapsed_ms(), 400, .001);
    game.on_input({pad(3), LocalButton::Right});
    game.on_input({pad(3), LocalButton::Start});
    ASSERT_TRUE(game.setup_frame());
    EXPECT_FALSE(game.setup_frame()->title);
    EXPECT_EQ(game.setup_frame()->mode, Mode::TwoVsTwo);
    EXPECT_EQ(game.setup_frame()->seat_status[0], "P1 PRESS CONFIRM TO JOIN");
    game.on_input({pad(3), LocalButton::Back});
    EXPECT_TRUE(game.setup_frame()->title);
    EXPECT_DOUBLE_EQ(game.title_elapsed_ms(), 0);
}

TEST(SetupFlow, ExplicitStartPacksSelectedTeamCharacterAndInput)
{
    GameLayer game;
    const auto press = [&](InputId input, LocalButton button) { game.on_input({input, button}); };
    ASSERT_TRUE(game.setup_frame()->title);
    press(keys, LocalButton::Confirm);
    ASSERT_TRUE(game.setup_frame());
    EXPECT_TRUE(game.setup_frame()->cards[0].badge_count == 0);
    press(keys, LocalButton::Confirm);
    press(keys, LocalButton::Right);
    press(keys, LocalButton::Confirm);
    press(keys, LocalButton::Down);
    press(keys, LocalButton::Confirm); // P1 Green Kurt
    press(pad(42), LocalButton::Confirm);
    press(pad(42), LocalButton::Confirm);
    press(pad(42), LocalButton::Right);
    press(pad(42), LocalButton::Confirm); // P2 Purple Scott
    ASSERT_TRUE(game.setup_frame());
    EXPECT_TRUE(game.setup_frame()->ready);
    press(keys, LocalButton::Start);
    press(keys, LocalButton::Left);
    press(pad(42), LocalButton::Left);
    lock_votes(game, {keys,pad(42)});
    EXPECT_FALSE(game.setup_frame());
    const auto frame = game.frame();
    EXPECT_EQ(frame.map, arena::MapId::Vertical);
    EXPECT_EQ(frame.seat_count, 2);
    EXPECT_EQ(frame.seats[0].player_number, 2);
    EXPECT_EQ(frame.seats[0].character, 1);
    EXPECT_FALSE(frame.seats[0].right_team);
    EXPECT_EQ(frame.seats[1].player_number, 1);
    EXPECT_EQ(frame.seats[1].character, 2);
    EXPECT_TRUE(frame.seats[1].right_team);
}

TEST(SetupFlow, FirstMatchCountsDownAfterMapReveal)
{
    GameLayer game;
    const auto other = pad(42);
    const auto press = [&](InputId input, LocalButton button) { game.on_input({input, button}); };
    for (int i = 0; i < 4; ++i) press(keys, LocalButton::Confirm);
    press(other, LocalButton::Confirm);
    press(other, LocalButton::Right);
    press(other, LocalButton::Confirm);
    press(other, LocalButton::Confirm);
    press(keys, LocalButton::Start);
    lock_votes(game, {keys, other});
    ASSERT_FALSE(game.setup_frame());

    EXPECT_EQ(game.frame().banner, "3");
    press(keys, LocalButton::Up);
    game.OnUpdate(1.f);
    EXPECT_EQ(game.frame().banner, "2");
    game.OnUpdate(1.f);
    EXPECT_EQ(game.frame().banner, "1");
    game.OnUpdate(1.f);
    EXPECT_TRUE(game.frame().banner.empty());
    game.OnUpdate(.125f);
    EXPECT_TRUE(game.frame().jump_circles.empty());
    game.on_input({keys, LocalButton::Up, false});
    press(keys, LocalButton::Up);
    game.OnUpdate(.125f);
    EXPECT_EQ(game.frame().jump_circles.size(), 1u);
}

TEST(SetupFlow, DisconnectDuringRevealCancelsKickoffAndRestartsVoting)
{
    GameLayer game;
    const auto input = [&](InputId id, LocalButton b) {game.on_input({id,b});};
    for (int i=0;i<4;++i) input(keys,LocalButton::Confirm);
    input(pad(1),LocalButton::Confirm);
    input(pad(1),LocalButton::Right);
    input(pad(1),LocalButton::Confirm);
    input(pad(1),LocalButton::Confirm);
    input(keys,LocalButton::Start);
    input(keys,LocalButton::Left);
    input(keys,LocalButton::Confirm);
    input(keys,LocalButton::Back);
    input(pad(1),LocalButton::Confirm);
    EXPECT_FALSE(game.setup_frame()->winner);
    input(keys,LocalButton::Confirm);
    ASSERT_TRUE(game.setup_frame()->winner);
    input(pad(1),LocalButton::Disconnected);
    game.OnUpdate(1.5f);
    ASSERT_TRUE(game.setup_frame());
    EXPECT_FALSE(game.setup_frame()->voting);
    input(pad(2),LocalButton::Confirm);
    input(pad(2),LocalButton::Right);
    input(pad(2),LocalButton::Confirm);
    input(pad(2),LocalButton::Confirm);
    input(keys,LocalButton::Start);
    const auto frame = game.setup_frame();
    ASSERT_TRUE(frame->voting);
    ASSERT_EQ(frame->votes.size(),2u);
    for (const auto& marker : frame->votes) {
        EXPECT_EQ(marker.map,arena::MapId::Default);
        EXPECT_FALSE(marker.locked);
    }
}

TEST(JumpCircles, EachJumpLeavesAnIndependentStationaryEffect)
{
    GameLayer game;
    const auto other = pad(42);
    const auto press = [&](InputId input, LocalButton button) { game.on_input({input, button}); };
    for (int i = 0; i < 4; ++i) press(keys, LocalButton::Confirm);
    press(other, LocalButton::Confirm);
    press(other, LocalButton::Right);
    press(other, LocalButton::Confirm);
    press(other, LocalButton::Confirm);
    press(keys, LocalButton::Start);
    start_play(game, {keys,other});
    ASSERT_FALSE(game.setup_frame());

    const Hazel::Timestep frame_time(.125f);
    press(keys, LocalButton::Up);
    game.OnUpdate(frame_time);
    ASSERT_EQ(game.frame().jump_circles.size(), 1u);
    const auto first = game.frame().jump_circles.front();
    game.on_input({keys, LocalButton::Up, false});
    press(keys, LocalButton::Up);
    game.OnUpdate(frame_time);
    const auto second_frame = game.frame();
    ASSERT_EQ(second_frame.jump_circles.size(), 2u);
    EXPECT_FLOAT_EQ(second_frame.jump_circles[0].x, first.x);
    EXPECT_FLOAT_EQ(second_frame.jump_circles[0].y, first.y);
    EXPECT_LT(second_frame.jump_circles[1].y, first.y);
    EXPECT_GT(second_frame.jump_circles[0].age, second_frame.jump_circles[1].age);

    for (int i = 0; i < 12; ++i) game.OnUpdate(frame_time);
    EXPECT_EQ(game.frame().jump_circles.size(), 2u);
    game.OnUpdate(frame_time);
    EXPECT_EQ(game.frame().jump_circles.size(), 1u);
    game.OnUpdate(frame_time);
    EXPECT_TRUE(game.frame().jump_circles.empty());
}

TEST(SetupFlow, PauseAdjustsFullscreenWidthOnePercentAtATimeAndRestoresItOnLaunch)
{
    const auto dir = std::filesystem::temp_directory_path() / ("speedball-pause-width-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(std::filesystem::create_directory(dir));
    struct Cleanup { std::filesystem::path dir; ~Cleanup() { std::filesystem::remove_all(dir); } } cleanup{dir};
    GameLayer game({}, AspectRatio::FourByThree, dir);
    const auto other = pad(42);
    const auto press = [&](InputId id, LocalButton b) { game.on_input({id,b}); };
    for (int i = 0; i < 4; ++i) press(keys, LocalButton::Confirm);
    press(other, LocalButton::Confirm);
    press(other, LocalButton::Right);
    press(other, LocalButton::Confirm);
    press(other, LocalButton::Confirm);
    press(keys, LocalButton::Start);
    start_play(game, {keys,other});
    press(other, LocalButton::Down);
    press(keys, LocalButton::Start);
    EXPECT_NE(game.frame().banner.find("100%"), std::string::npos);
    press(other, LocalButton::Down);
    game.on_input({other,LocalButton::Down,false});
    EXPECT_EQ(game.fullscreen_width_percent(), 99);
    EXPECT_EQ(game.aspect_ratio(), AspectRatio::FourByThree);
    for (int i = 0; i < 40; ++i) press(other, LocalButton::Down);
    EXPECT_EQ(game.fullscreen_width_percent(), 70);
    for (int i = 0; i < 40; ++i) press(keys, LocalButton::Up);
    EXPECT_EQ(game.fullscreen_width_percent(), 100);
    press(keys, LocalButton::Down);
    press(keys, LocalButton::Start);
    EXPECT_TRUE(game.frame().banner.empty());
    GameLayer relaunched({}, AspectRatio::FourByThree, dir);
    EXPECT_EQ(relaunched.fullscreen_width_percent(), 99);
}

TEST(SetupFlow, PauseCyclesAspectWithoutResumingOrMovingPlayers)
{
    GameLayer game;
    const auto other = pad(42);
    const auto press = [&](InputId input, LocalButton button) { game.on_input({input, button}); };
    for (int i = 0; i < 4; ++i) press(keys, LocalButton::Confirm);
    press(other, LocalButton::Confirm);
    press(other, LocalButton::Right);
    press(other, LocalButton::Confirm);
    press(other, LocalButton::Confirm);
    press(keys, LocalButton::Start);
    start_play(game, {keys,other});
    ASSERT_FALSE(game.setup_frame());
    EXPECT_EQ(game.aspect_ratio(), AspectRatio::FourByThree);
    press(keys, LocalButton::Start);
    const auto paused = game.frame();
    EXPECT_NE(paused.banner.find("4:3"), std::string::npos);
    press(other, LocalButton::Right);
    EXPECT_EQ(game.aspect_ratio(), AspectRatio::SixteenByNine);
    game.OnUpdate(.1f);
    const auto wider = game.frame();
    EXPECT_NE(wider.banner.find("16:9"), std::string::npos);
    EXPECT_TRUE(wider.banner.starts_with("PAUSED"));
    EXPECT_EQ(wider.meters, paused.meters);
    EXPECT_FLOAT_EQ(wider.ball_y, paused.ball_y);
    EXPECT_FLOAT_EQ(wider.seats[1].x, paused.seats[1].x);
    game.on_input({other, LocalButton::Right, false});
    EXPECT_EQ(game.aspect_ratio(), AspectRatio::SixteenByNine);
    press(keys, LocalButton::Left);
    EXPECT_EQ(game.aspect_ratio(), AspectRatio::FourByThree);
    press(keys, LocalButton::Start);
    EXPECT_TRUE(game.frame().banner.empty());
    press(keys, LocalButton::Right);
    EXPECT_EQ(game.aspect_ratio(), AspectRatio::FourByThree);
}

TEST(SetupFlow, ConfirmingRematchCountsDownBeforePlayResumes)
{
    GameLayer game;
    const auto other = pad(42);
    const auto press = [&](InputId input, LocalButton button) { game.on_input({input, button}); };
    const auto ticks = [&](int count) {
        for (int i = 0; i < count; ++i) game.OnUpdate(1.f / 60);
    };
    for (int i = 0; i < 4; ++i) press(keys, LocalButton::Confirm);
    press(other, LocalButton::Confirm);
    press(other, LocalButton::Right);
    press(other, LocalButton::Confirm);
    press(other, LocalButton::Confirm);
    press(keys, LocalButton::Start);
    press(keys, LocalButton::Right);
    press(other, LocalButton::Right);
    start_play(game, {keys, other});
    ASSERT_FALSE(game.setup_frame());
    const auto kickoff = game.frame();
    ASSERT_EQ(kickoff.map, arena::MapId::Open);
    ASSERT_TRUE(kickoff.banner.empty());

    // Run and jump into the ball on Open to score against the idle right team.
    for (int goal = 1; goal <= 3; ++goal) {
        press(keys, LocalButton::Right);
        ticks(67);
        press(keys, LocalButton::Up);
        game.on_input({keys, LocalButton::Up, false});
        ticks(103);
        game.on_input({keys, LocalButton::Right, false});
        ticks(130);
        ASSERT_EQ(game.frame().meters, (std::array{3, 3 - goal}));
        if (goal == 3) {
            ticks(goal_sequence_ticks(true));
        } else {
            for (int i = 0; i <= dissolve_ticks && !game.frame().kickoff_countdown; ++i) ticks(1);
            for (const char* digit : {"3", "2", "1"}) {
                ASSERT_EQ(game.frame().banner, digit);
                EXPECT_FLOAT_EQ(game.frame().ball_y, kickoff.ball_y);
                game.OnUpdate(1.f);
            }
            ASSERT_TRUE(game.frame().banner.empty());
        }
    }
    ASSERT_NE(game.frame().banner.find("CONFIRM REMATCH"), std::string::npos);
    ticks(60);
    ASSERT_NE(game.frame().banner.find("CONFIRM REMATCH"), std::string::npos);

    press(keys, LocalButton::Confirm);
    const auto rematch = game.frame();
    EXPECT_EQ(rematch.banner, "3");
    EXPECT_EQ(rematch.meters, kickoff.meters);
    EXPECT_EQ(rematch.map, kickoff.map);
    EXPECT_EQ(rematch.seats[0].character, kickoff.seats[0].character);
    EXPECT_EQ(rematch.seats[1].character, kickoff.seats[1].character);
    press(keys, LocalButton::Right);
    press(keys, LocalButton::Up);
    game.OnUpdate(.875f);
    EXPECT_EQ(game.frame().banner, "3");
    game.OnUpdate(.125f);
    EXPECT_EQ(game.frame().banner, "2");
    press(keys, LocalButton::Start);
    game.OnUpdate(1.f);
    EXPECT_TRUE(game.frame().banner.starts_with("PAUSED"));
    press(keys, LocalButton::Start);
    EXPECT_EQ(game.frame().banner, "2");
    game.OnUpdate(1.f);
    EXPECT_EQ(game.frame().banner, "1");
    press(keys, LocalButton::Right);
    press(keys, LocalButton::Up);
    game.OnUpdate(.875f);
    const auto last_second = game.frame();
    EXPECT_EQ(last_second.banner, "1");
    EXPECT_FLOAT_EQ(last_second.ball_x, kickoff.ball_x);
    EXPECT_FLOAT_EQ(last_second.ball_y, kickoff.ball_y);
    EXPECT_FLOAT_EQ(last_second.seats[0].x, kickoff.seats[0].x);
    EXPECT_FLOAT_EQ(last_second.seats[0].y, kickoff.seats[0].y);
    EXPECT_TRUE(last_second.jump_circles.empty());
    game.OnUpdate(.125f);
    EXPECT_TRUE(game.frame().banner.empty());
    game.OnUpdate(.125f);
    EXPECT_FLOAT_EQ(game.frame().seats[0].x, kickoff.seats[0].x);
    EXPECT_TRUE(game.frame().jump_circles.empty());
    game.on_input({keys, LocalButton::Up, false});
    press(keys, LocalButton::Up);
    game.OnUpdate(.125f);
    EXPECT_EQ(game.frame().jump_circles.size(), 1u);
}

TEST(SetupFlow, ReturnToMainMenuCanBeCancelledAndRequiresConfirmation)
{
    GameLayer game;
    const auto other = pad(42);
    const auto press = [&](InputId input, LocalButton button) { game.on_input({input, button}); };
    for (int i = 0; i < 4; ++i) press(keys, LocalButton::Confirm);
    press(other, LocalButton::Confirm);
    press(other, LocalButton::Right);
    press(other, LocalButton::Confirm);
    press(other, LocalButton::Confirm);
    press(keys, LocalButton::Start);
    lock_votes(game, {keys, other});
    ASSERT_FALSE(game.setup_frame());

    press(other, LocalButton::Start);
    ASSERT_NE(game.frame().banner.find("RETURN TO MAIN MENU"), std::string::npos);
    press(other, LocalButton::Right);
    const auto paused = game.frame();
    press(other, LocalButton::Back);
    ASSERT_NE(game.frame().banner.find("LEAVE THIS MATCH?"), std::string::npos);
    press(other, LocalButton::Back);
    EXPECT_EQ(game.frame().banner, paused.banner);
    press(keys, LocalButton::Back);
    game.on_input({keys, LocalButton::Confirm, false});
    press(pad(99), LocalButton::Confirm);
    ASSERT_FALSE(game.setup_frame());
    press(keys, LocalButton::Confirm);
    ASSERT_TRUE(game.setup_frame());
    EXPECT_TRUE(game.setup_frame()->title);
    EXPECT_DOUBLE_EQ(game.title_elapsed_ms(), 0);
    EXPECT_EQ(game.aspect_ratio(), AspectRatio::SixteenByNine);
    press(keys, LocalButton::Start);
    ASSERT_TRUE(game.setup_frame());
    EXPECT_FALSE(game.setup_frame()->voting);
    EXPECT_FALSE(game.setup_frame()->ready);
    EXPECT_EQ(game.setup_frame()->seat_status[0], "P1 PRESS CONFIRM TO JOIN");
}

TEST(SetupFlow, OnlyTwoDistinctSameDirectionPressesDash)
{
    const auto distance = [](bool release, LocalButton first) {
        GameLayer game;
        const auto press = [&](InputId input, LocalButton button) { game.on_input({input, button}); };
        const auto other = pad(42);
        for (int i = 0; i < 4; ++i) press(keys, LocalButton::Confirm);
        press(other, LocalButton::Confirm);
        press(other, LocalButton::Right);
        press(other, LocalButton::Confirm);
        press(other, LocalButton::Confirm);
        press(keys, LocalButton::Start);
        start_play(game, {keys,other});
        const float before = game.frame().seats[0].x;
        press(keys, first);
        if (release) game.on_input({keys, first, false});
        press(keys, LocalButton::Right);
        game.OnUpdate(Hazel::Timestep(.04f));
        return game.frame().seats[0].x - before;
    };
    EXPECT_GT(distance(true, LocalButton::Right), 3.f);
    EXPECT_LT(distance(false, LocalButton::Right), 1.f);
    EXPECT_LT(distance(true, LocalButton::Left), 1.f);
}

TEST(SetupFlow, DisconnectWaitsForExplicitUnassignedReplacementAndResume)
{
    GameLayer game;
    const auto press = [&](InputId input, LocalButton button) { game.on_input({input, button}); };
    const auto p = pad(8), q = pad(9), spare = pad(12);
    press(p, LocalButton::Confirm);
    for (int i = 0; i < 3; ++i) press(p, LocalButton::Confirm);
    press(q, LocalButton::Confirm);
    press(q, LocalButton::Right);
    press(q, LocalButton::Confirm);
    press(q, LocalButton::Confirm);
    press(p, LocalButton::Start);
    start_play(game, {p,q});
    ASSERT_FALSE(game.setup_frame());
    press(p, LocalButton::Right);
    press(p, LocalButton::Disconnected);
    EXPECT_NE(game.frame().banner.find("P1"), std::string::npos);
    press(q, LocalButton::Confirm);
    press(spare, LocalButton::Start);
    EXPECT_NE(game.frame().banner.find("P1"), std::string::npos);
    press(spare, LocalButton::Confirm);
    EXPECT_NE(game.frame().banner.find("PAUSED"), std::string::npos);
    press(spare, LocalButton::Start);
    EXPECT_TRUE(game.frame().banner.empty());
    const float x = game.frame().seats[0].x;
    press(p, LocalButton::Right);
    game.OnUpdate(Hazel::Timestep(.1f));
    EXPECT_FLOAT_EQ(game.frame().seats[0].x, x);
    EXPECT_EQ(game.frame().seats[0].player_number, 1);
}
TEST(SetupFlow, TwoVersusTwoVacanciesAreRefilledByPlayerNumber)
{
    GameLayer game;
    const auto press = [&](InputId input, LocalButton button) { game.on_input({input, button}); };
    press(pad(1), LocalButton::Right);
    press(pad(1), LocalButton::Confirm);
    for (int i = 1; i <= 4; ++i) {
        press(pad(i), LocalButton::Confirm);
        if (i % 2 == 1) press(pad(i), LocalButton::Right);
        press(pad(i), LocalButton::Confirm);
        press(pad(i), LocalButton::Confirm);
    }
    press(pad(1), LocalButton::Start);
    start_play(game, {pad(1),pad(2),pad(3),pad(4)});
    ASSERT_FALSE(game.setup_frame());
    EXPECT_EQ(game.frame().seat_count, 4);
    EXPECT_EQ(game.frame().seats[0].player_number, 2);
    EXPECT_EQ(game.frame().seats[2].player_number, 1);
    press(pad(2), LocalButton::Disconnected);
    press(pad(1), LocalButton::Disconnected);
    EXPECT_TRUE(game.frame().banner.starts_with("P1"));
    press(pad(5), LocalButton::Confirm);
    EXPECT_TRUE(game.frame().banner.starts_with("P2"));
    press(pad(6), LocalButton::Confirm);
    EXPECT_TRUE(game.frame().banner.starts_with("PAUSED"));
    press(pad(5), LocalButton::Start);
    EXPECT_TRUE(game.frame().banner.empty());
    const float before = game.frame().seats[2].x;
    press(pad(5), LocalButton::Left);
    game.OnUpdate(Hazel::Timestep(.1f));
    EXPECT_LT(game.frame().seats[2].x, before);
}

}
}
