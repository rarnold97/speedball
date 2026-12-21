#include "app/game_layer.hpp"

#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <optional>
#include <vector>

namespace speedball {
namespace {
class VirtualController : public ::testing::Test {
protected:
    struct Pad {
        int index{-1};
        SDL_Joystick* joystick{};
        SDL_JoystickID id{-1};
    };
    std::array<Pad, 4> pads;
    std::optional<LocalInput> input;
    std::vector<LocalInputEvent> events;
    InputSink sink = [this](LocalInputEvent e) { events.push_back(e); };

    void SetUp() override
    {
        SDL_SetMainReady();
        ASSERT_EQ(SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER), 0) << SDL_GetError();
        input.emplace();
        for (auto& pad : pads) {
            pad.index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,
                SDL_CONTROLLER_AXIS_MAX, SDL_CONTROLLER_BUTTON_MAX, 0);
            ASSERT_GE(pad.index, 0) << SDL_GetError();
            pad.joystick = SDL_JoystickOpen(pad.index);
            ASSERT_NE(pad.joystick, nullptr) << SDL_GetError();
            pad.id = SDL_JoystickInstanceID(pad.joystick);
            ASSERT_GE(pad.id, 0) << SDL_GetError();
        }
        pump(); // Discover all four through SDL's real device-added events.
    }

    void TearDown() override
    {
        input.reset();
        // Detaching a joystick renumbers the device indices above it.
        for (auto p = pads.rbegin(); p != pads.rend(); ++p) {
            if (p->joystick) SDL_JoystickClose(p->joystick);
            if (p->index >= 0) EXPECT_EQ(SDL_JoystickDetachVirtual(p->index), 0) << SDL_GetError();
        }
        SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
    }

    RetroPieExit shortcut{true};
    Uint64 now{};

    void pump()
    {
        SDL_JoystickUpdate();
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            shortcut.observe(event, now);
            input->dispatch(event, sink);
        }
    }

    void button(int pad, SDL_GameControllerButton button, bool down)
    {
        ASSERT_EQ(SDL_JoystickSetVirtualButton(pads[pad].joystick, button, down), 0) << SDL_GetError();
        pump();
    }

    void axis(int pad, SDL_GameControllerAxis axis, Sint16 value)
    {
        ASSERT_EQ(SDL_JoystickSetVirtualAxis(pads[pad].joystick, axis, value), 0) << SDL_GetError();
        pump();
    }

    void tap(int pad, SDL_GameControllerButton b)
    {
        button(pad, b, true);
        button(pad, b, false);
    }

    void expect_edge(int pad, LocalButton button, bool pressed)
    {
        ASSERT_EQ(events.size(), 1u);
        EXPECT_EQ(events[0].input, (InputId{InputKind::Controller, pads[pad].id}));
        EXPECT_EQ(events[0].button, button);
        EXPECT_EQ(events[0].pressed, pressed);
        events.clear();
    }
};

TEST_F(VirtualController, RetroPieSelectAloneReachesGameplayOnPressAndRelease)
{
    events.clear();
    for (bool pressed : {true, false}) {
        button(2, SDL_CONTROLLER_BUTTON_BACK, pressed);
        ASSERT_EQ(events.size(), 1u);
        EXPECT_EQ(events.front().input, (InputId{InputKind::Controller, pads[2].id}));
        EXPECT_EQ(events.front().pad_button, PadButton::Back);
        EXPECT_EQ(events.front().pressed, pressed);
        now = 1000;
        EXPECT_FALSE(shortcut.exit_requested(now));
        events.clear();
    }
}

TEST_F(VirtualController, RetroPieHoldStartsAtSecondPressOnSamePad)
{
    events.clear();
    button(0, SDL_CONTROLLER_BUTTON_START, true);
    expect_edge(0, LocalButton::Start, true);
    button(1, SDL_CONTROLLER_BUTTON_BACK, true);
    EXPECT_FALSE(shortcut.exit_requested(1000));
    now = 1200;
    button(0, SDL_CONTROLLER_BUTTON_BACK, true);
    EXPECT_FALSE(shortcut.exit_requested(2199));
    EXPECT_TRUE(shortcut.exit_requested(2200));
    button(0, SDL_CONTROLLER_BUTTON_START, false);
    EXPECT_FALSE(shortcut.exit_requested(2201));
}

TEST_F(VirtualController, RetroPieHoldCancelsOnReleaseFocusLossAndRemoval)
{
    button(3, SDL_CONTROLLER_BUTTON_START, true);
    button(3, SDL_CONTROLLER_BUTTON_BACK, true);
    EXPECT_FALSE(shortcut.exit_requested(999));
    EXPECT_TRUE(shortcut.exit_requested(1000));
    now = 1000;
    button(3, SDL_CONTROLLER_BUTTON_BACK, false);
    EXPECT_FALSE(shortcut.exit_requested(now));
    button(3, SDL_CONTROLLER_BUTTON_BACK, true);
    SDL_Event lost{};
    lost.type = SDL_WINDOWEVENT;
    lost.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
    ASSERT_EQ(SDL_PushEvent(&lost), 1);
    pump();
    EXPECT_FALSE(shortcut.exit_requested(2000));
    now = 2000;
    for (auto b : {SDL_CONTROLLER_BUTTON_START, SDL_CONTROLLER_BUTTON_BACK}) {
        button(3, b, false);
        button(3, b, true);
    }
    EXPECT_TRUE(shortcut.exit_requested(3000));
    ASSERT_EQ(SDL_JoystickDetachVirtual(pads.back().index), 0);
    pads.back().index = -1;
    pump();
    EXPECT_FALSE(shortcut.exit_requested(3001));
}

TEST_F(VirtualController, DesktopIgnoresHold)
{
    shortcut = RetroPieExit{false};
    button(0, SDL_CONTROLLER_BUTTON_START, true);
    button(0, SDL_CONTROLLER_BUTTON_BACK, true);
    EXPECT_FALSE(shortcut.exit_requested(1000));
}


TEST_F(VirtualController, SouthConfirmsTheHighlightedTitleChoice)
{
    for (const auto ratio : {AspectRatio::FourByThree, AspectRatio::SixteenByNine})
    for (int choice = 0; choice < 6; ++choice) {
        GameLayer game({}, ratio);
        for (auto e : events) game.on_input(e);
        sink = [&](LocalInputEvent e) { game.on_input(e); };
        for (int i = 0; i < choice; ++i) tap(0, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        ASSERT_EQ(game.setup_frame()->title_choice, static_cast<TitleChoice>(choice));
        tap(0, SDL_CONTROLLER_BUTTON_A);
        ASSERT_TRUE(game.setup_frame());
        EXPECT_EQ(game.setup_frame()->title, choice == 5);
        if (choice == 5) {
            EXPECT_TRUE(game.quit_requested());
        } else if (choice >= 2) {
            ASSERT_TRUE(game.setup_frame()->profiles);
            EXPECT_EQ(game.setup_frame()->profiles->page, choice == 2 ? ProfilePage::Create : choice == 3 ? ProfilePage::Picker : ProfilePage::Leaderboard);
            if (choice == 4) {
                tap(0, SDL_CONTROLLER_BUTTON_B);
                EXPECT_TRUE(game.setup_frame()->title);
                EXPECT_EQ(game.setup_frame()->title_choice, TitleChoice::Leaderboard);
            }
        } else {
            EXPECT_EQ(game.setup_frame()->cpu_setup.has_value(), choice == 1);
            if (choice == 1) EXPECT_EQ(game.setup_frame()->cpu_setup->stage, CpuStage::Format);
        }
    }
}

TEST_F(VirtualController, TitleEditorControllerHintsMatchRealButtons)
{
    const auto dir = std::filesystem::temp_directory_path() / ("speedball-editor-" + std::to_string(pads[0].id));
    ASSERT_TRUE(std::filesystem::create_directory(dir));
    struct Cleanup { std::filesystem::path path; ~Cleanup() { std::filesystem::remove_all(path); } } cleanup{dir};
    GameLayer game({}, AspectRatio::FourByThree, dir);
    for (auto event : events) game.on_input(event);
    sink = [&](LocalInputEvent event) { game.on_input(event); };
    tap(0, SDL_CONTROLLER_BUTTON_DPAD_DOWN); tap(0, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    tap(0, SDL_CONTROLLER_BUTTON_A);
    ASSERT_TRUE(game.setup_frame()->profiles);
    tap(0, SDL_CONTROLLER_BUTTON_DPAD_RIGHT); tap(0, SDL_CONTROLLER_BUTTON_A);
    EXPECT_EQ(game.setup_frame()->profiles->draft, "B");
    tap(0, SDL_CONTROLLER_BUTTON_DPAD_UP); EXPECT_TRUE(game.setup_frame()->profiles->draft.empty());
    tap(0, SDL_CONTROLLER_BUTTON_A); tap(0, SDL_CONTROLLER_BUTTON_START);
    EXPECT_EQ(game.setup_frame()->playing_as, "Playing as: B");
    tap(0, SDL_CONTROLLER_BUTTON_A); ASSERT_TRUE(game.setup_frame()->profiles);
    tap(0, SDL_CONTROLLER_BUTTON_B);
    EXPECT_TRUE(game.setup_frame()->title);
    EXPECT_EQ(game.setup_frame()->playing_as, "Playing as: B");
}

TEST_F(VirtualController, IdenticalPadsReportDistinctIdsAndRawActivity)
{
    ASSERT_EQ(events.size(), 4u);
    EXPECT_EQ(events[0].button, LocalButton::ControllerConnected);
    EXPECT_EQ(events[1].button, LocalButton::ControllerConnected);
    EXPECT_FALSE(events[0].device_name.empty());
    EXPECT_EQ(events[0].device_name, events[1].device_name);
    EXPECT_NE(events[0].input, events[1].input);
    events.clear();
    tap(2, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
    ASSERT_EQ(events.size(), 2u);
    for (auto e : events) {
        EXPECT_EQ(e.input.instance, pads[2].id);
        EXPECT_EQ(e.pad_button, PadButton::LeftShoulder);
    }
    EXPECT_TRUE(events[0].pressed);
    EXPECT_FALSE(events[1].pressed);
    events.clear();
    ASSERT_EQ(SDL_JoystickDetachVirtual(pads.back().index), 0);
    pads.back().index = -1;
    pump();
    expect_edge(3, LocalButton::Disconnected, true);
}

TEST_F(VirtualController, MappingAndIsolation)
{
    events.clear();
    struct Binding { SDL_GameControllerButton raw; LocalButton action; };
    constexpr Binding buttons[]{
        {SDL_CONTROLLER_BUTTON_A, LocalButton::Confirm}, {SDL_CONTROLLER_BUTTON_B, LocalButton::Back},
        {SDL_CONTROLLER_BUTTON_START, LocalButton::Start},
        {SDL_CONTROLLER_BUTTON_DPAD_LEFT, LocalButton::Left}, {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, LocalButton::Right},
        {SDL_CONTROLLER_BUTTON_DPAD_UP, LocalButton::Up}, {SDL_CONTROLLER_BUTTON_DPAD_DOWN, LocalButton::Down},
    };
    struct Direction { SDL_GameControllerAxis axis; Sint16 value; LocalButton action; };
    constexpr Direction directions[]{
        {SDL_CONTROLLER_AXIS_LEFTX, -24000, LocalButton::Left}, {SDL_CONTROLLER_AXIS_LEFTX, 24000, LocalButton::Right},
        {SDL_CONTROLLER_AXIS_LEFTY, -24000, LocalButton::Up}, {SDL_CONTROLLER_AXIS_LEFTY, 24000, LocalButton::Down},
    };
    for (int p = 0; p < 4; ++p) {
        SCOPED_TRACE(p);
        for (auto [raw, action] : buttons) {
            SCOPED_TRACE(SDL_GameControllerGetStringForButton(raw));
            for (bool down : {true, false}) {
                button(p, raw, down);
                ASSERT_NO_FATAL_FAILURE(expect_edge(p, action, down));
            }
        }
        for (auto [raw, value, action] : directions) {
            SCOPED_TRACE(SDL_GameControllerGetStringForAxis(raw));
            axis(p, raw, value);
            ASSERT_NO_FATAL_FAILURE(expect_edge(p, action, true));
            axis(p, raw, 0);
            ASSERT_NO_FATAL_FAILURE(expect_edge(p, action, false));
        }
    }
    for (bool down : {true, false}) {
        for (int p : {0, 3}) {
            button(p, SDL_CONTROLLER_BUTTON_DPAD_LEFT, down);
            ASSERT_NO_FATAL_FAILURE(expect_edge(p, LocalButton::Left, down));
        }
    }
}

TEST_F(VirtualController, SettingsIdentifyUnjoinedPadsAndCaptureFromOnePadOnly)
{
    GameLayer game;
    for (auto e : events) game.on_input(e);
    sink = [&](LocalInputEvent e) { game.on_input(e); };
    tap(0, SDL_CONTROLLER_BUTTON_Y);
    ASSERT_TRUE(game.controller_settings_frame());
    EXPECT_EQ(game.controller_settings_frame()->devices.size(), 4u);
    tap(0, SDL_CONTROLLER_BUTTON_DPAD_RIGHT); // P2
    tap(0, SDL_CONTROLLER_BUTTON_A); // Edit jump.
    tap(2, SDL_CONTROLLER_BUTTON_A); // Identify pad 2.
    tap(1, SDL_CONTROLLER_BUTTON_LEFTSHOULDER); // Not the selected controller.
    tap(2, SDL_CONTROLLER_BUTTON_X); // Conflicts with the default power button.
    EXPECT_EQ(game.controller_settings_frame()->binding_labels[0], "BOTTOM FACE");
    tap(2, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
    EXPECT_EQ(game.controller_settings_frame()->binding_labels[0], "LEFT BUMPER");
    tap(2, SDL_CONTROLLER_BUTTON_B);
    EXPECT_FALSE(game.controller_settings_frame());
    EXPECT_TRUE(game.setup_frame()->title);
}

TEST_F(VirtualController, RemappedJumpFollowsPlayerNumberAfterTeamOrderingAndReplacement)
{
    GameLayer game;
    for (auto e : events) game.on_input(e);
    sink = [&](LocalInputEvent e) { game.on_input(e); };
    tap(0, SDL_CONTROLLER_BUTTON_Y);
    tap(0, SDL_CONTROLLER_BUTTON_A); // P1 Jump.
    tap(0, SDL_CONTROLLER_BUTTON_A); // Identify P1's editing pad.
    tap(0, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    tap(0, SDL_CONTROLLER_BUTTON_B);
    tap(0, SDL_CONTROLLER_BUTTON_START);
    tap(0, SDL_CONTROLLER_BUTTON_A); // P1 joins Green (simulation index 1).
    tap(0, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    tap(0, SDL_CONTROLLER_BUTTON_A);
    tap(0, SDL_CONTROLLER_BUTTON_A);
    for (int i = 0; i < 3; ++i) tap(1, SDL_CONTROLLER_BUTTON_A); // P2 joins Purple.
    tap(0, SDL_CONTROLLER_BUTTON_START);
    tap(0, SDL_CONTROLLER_BUTTON_A);
    tap(1, SDL_CONTROLLER_BUTTON_A);
    game.OnUpdate(1.f);
    ASSERT_FALSE(game.setup_frame());
    game.OnUpdate(3.f);
    ASSERT_EQ(game.frame().seats[1].player_number, 1);
    tap(0, SDL_CONTROLLER_BUTTON_A);
    game.OnUpdate(.05f);
    EXPECT_TRUE(game.frame().jump_circles.empty());
    tap(0, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    game.OnUpdate(.05f);
    ASSERT_EQ(game.frame().jump_circles.size(), 1u);
    EXPECT_TRUE(game.frame().jump_circles.back().right_team);

    game.on_input({{InputKind::Controller, pads[0].id}, LocalButton::Disconnected});
    tap(3, SDL_CONTROLLER_BUTTON_A);
    tap(3, SDL_CONTROLLER_BUTTON_START);
    tap(3, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    game.OnUpdate(.05f);
    ASSERT_EQ(game.frame().jump_circles.size(), 2u);
    EXPECT_TRUE(game.frame().jump_circles.back().right_team);
}

TEST_F(VirtualController, PauseSettingsCancelAndHeldButtonDoNotLeakIntoPlay)
{
    GameLayer game;
    for (auto e : events) game.on_input(e);
    sink = [&](LocalInputEvent e) { game.on_input(e); };
    const InputId keys{InputKind::Keyboard, 0};
    const auto key = [&](LocalButton b) { game.on_input({keys,b}); };
    tap(0, SDL_CONTROLLER_BUTTON_START);
    for (int i = 0; i < 3; ++i) tap(0, SDL_CONTROLLER_BUTTON_A);
    key(LocalButton::Confirm);
    key(LocalButton::Right);
    key(LocalButton::Confirm);
    key(LocalButton::Confirm);
    tap(0, SDL_CONTROLLER_BUTTON_START);
    tap(0, SDL_CONTROLLER_BUTTON_A);
    key(LocalButton::Confirm);
    game.OnUpdate(1.f);
    game.OnUpdate(3.f);
    tap(0, SDL_CONTROLLER_BUTTON_START);
    tap(0, SDL_CONTROLLER_BUTTON_Y);
    ASSERT_TRUE(game.controller_settings_frame());
    tap(0, SDL_CONTROLLER_BUTTON_DPAD_RIGHT); // P2 uses a keyboard.
    tap(0, SDL_CONTROLLER_BUTTON_A);
    EXPECT_FALSE(game.controller_settings_frame()->capturing);
    tap(0, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
    tap(0, SDL_CONTROLLER_BUTTON_A);
    ASSERT_TRUE(game.controller_settings_frame()->capturing);
    tap(0, SDL_CONTROLLER_BUTTON_START);
    ASSERT_TRUE(game.controller_settings_frame());
    EXPECT_FALSE(game.controller_settings_frame()->capturing);
    EXPECT_TRUE(game.frame().banner.starts_with("PAUSED"));

    tap(0, SDL_CONTROLLER_BUTTON_A);
    button(0, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, true);
    ASSERT_EQ(game.controller_settings_frame()->binding_labels[0], "LEFT BUMPER");
    tap(0, SDL_CONTROLLER_BUTTON_B);
    EXPECT_FALSE(game.controller_settings_frame());
    EXPECT_TRUE(game.frame().banner.starts_with("PAUSED"));
    tap(0, SDL_CONTROLLER_BUTTON_START);
    button(0, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, false);
    game.OnUpdate(.05f);
    EXPECT_TRUE(game.frame().jump_circles.empty());
    tap(0, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
    game.OnUpdate(.05f);
    EXPECT_EQ(game.frame().jump_circles.size(), 1u);

    tap(0, SDL_CONTROLLER_BUTTON_START);
    tap(0, SDL_CONTROLLER_BUTTON_Y);
    tap(0, SDL_CONTROLLER_BUTTON_A);
    ASSERT_TRUE(game.controller_settings_frame()->capturing);
    game.on_input({{InputKind::Controller, pads[0].id}, LocalButton::Disconnected});
    ASSERT_TRUE(game.controller_settings_frame());
    EXPECT_FALSE(game.controller_settings_frame()->capturing);
    EXPECT_EQ(game.controller_settings_frame()->devices.size(), 3u);
    EXPECT_TRUE(game.frame().banner.starts_with("P1 DISCONNECTED"));
}

TEST_F(VirtualController, FourPadsStartTwoVsTwo)
{
    GameLayer game;
    sink = [&](LocalInputEvent e) { game.on_input(e); };
    constexpr int host = 3;
    ASSERT_TRUE(game.setup_frame()->title);
    tap(host, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    tap(host, SDL_CONTROLLER_BUTTON_START);
    auto setup = game.setup_frame();
    ASSERT_TRUE(setup);
    ASSERT_FALSE(setup->title);
    ASSERT_EQ(setup->mode, Mode::TwoVsTwo);
    EXPECT_EQ(setup->seat_status[0], "P1 PRESS CONFIRM TO JOIN");

    // Join order differs from device order; kickoff also groups seats by team.
    constexpr std::array pad_for_player{2, 0, 3, 1};
    for (int p = 0; p < 4; ++p) {
        const int pad = pad_for_player[p];
        tap(pad, SDL_CONTROLLER_BUTTON_A);
        tap(pad, p % 2 == 0 ? SDL_CONTROLLER_BUTTON_DPAD_RIGHT : SDL_CONTROLLER_BUTTON_DPAD_LEFT);
        tap(pad, SDL_CONTROLLER_BUTTON_A);
        if (p == 1 || p == 3) tap(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        if (p == 2 || p == 3) tap(pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        if (p == 3) {
            tap(host, SDL_CONTROLLER_BUTTON_START);
            setup = game.setup_frame();
            ASSERT_TRUE(setup);
            EXPECT_FALSE(setup->ready);
        }
        tap(pad, SDL_CONTROLLER_BUTTON_A);
    }
    setup = game.setup_frame();
    ASSERT_TRUE(setup);
    ASSERT_TRUE(setup->ready);
    tap(host, SDL_CONTROLLER_BUTTON_START);
    for (int pad : pad_for_player) tap(pad, SDL_CONTROLLER_BUTTON_A);
    game.OnUpdate(1.f);
    ASSERT_FALSE(game.setup_frame());
    game.OnUpdate(3.f);

    const auto lineup = game.frame();
    ASSERT_EQ(lineup.seat_count, 4);
    constexpr std::array players{2, 4, 1, 3};
    constexpr std::array characters{Character::Scott, Character::Chris, Character::Layne, Character::Kurt};
    for (int seat = 0; seat < 4; ++seat) {
        SCOPED_TRACE(seat);
        EXPECT_EQ(lineup.seats[seat].player_number, players[seat]);
        EXPECT_EQ(lineup.seats[seat].character, static_cast<int>(characters[seat]));
        EXPECT_EQ(lineup.seats[seat].right_team, seat >= 2);

        const int pad = pad_for_player[players[seat] - 1];
        const auto before = game.frame();
        button(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT, true);
        game.OnUpdate(Hazel::Timestep(.04f));
        const auto after = game.frame();
        for (int other = 0; other < 4; ++other) {
            if (other == seat) EXPECT_GT(after.seats[other].x, before.seats[other].x);
            else EXPECT_FLOAT_EQ(after.seats[other].x, before.seats[other].x);
        }
        button(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT, false);
        game.OnUpdate(Hazel::Timestep(.06f)); // Let this player brake before testing the next pad.
    }
}
}
}

namespace speedball {
namespace {
TEST_F(VirtualController, CpuClaimConsumesSouthUntilPhysicalRelease)
{
    GameLayer game;
    for (auto e : events) game.on_input(e);
    sink = [&](LocalInputEvent e) { game.on_input(e); };
    tap(3, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    for (int i = 0; i < 5; ++i) tap(3, SDL_CONTROLLER_BUTTON_A);
    ASSERT_FALSE(game.setup_frame());
    game.OnUpdate(0.f); game.OnUpdate(3.f);
    ASSERT_EQ(SDL_JoystickDetachVirtual(pads[3].index), 0);
    pads[3].index = -1;
    pump();
    ASSERT_TRUE(game.frame().banner.starts_with("P1 DISCONNECTED"));
    button(0, SDL_CONTROLLER_BUTTON_A, true);
    ASSERT_TRUE(game.frame().banner.starts_with("PAUSED"));
    tap(0, SDL_CONTROLLER_BUTTON_START);
    game.OnUpdate(.1f);
    EXPECT_EQ(std::ranges::count(game.frame().jump_circles, false, &JumpCircle::right_team), 0);
    button(0, SDL_CONTROLLER_BUTTON_A, false);
    game.OnUpdate(.1f);
    EXPECT_EQ(std::ranges::count(game.frame().jump_circles, false, &JumpCircle::right_team), 0);
    tap(0, SDL_CONTROLLER_BUTTON_A);
    game.OnUpdate(.1f);
    EXPECT_EQ(std::ranges::count(game.frame().jump_circles, false, &JumpCircle::right_team), 1);
}
}
}

namespace speedball {
namespace {
TEST_F(VirtualController, CpuReclaimConsumesRemappedSouthPowerThroughRelease)
{
    GameLayer game;
    for (auto e : events) game.on_input(e);
    sink = [&](LocalInputEvent e) { game.on_input(e); };
    tap(3, SDL_CONTROLLER_BUTTON_Y);
    tap(3, SDL_CONTROLLER_BUTTON_A); // Edit P1 jump.
    tap(3, SDL_CONTROLLER_BUTTON_A); // Identify controller.
    tap(3, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
    tap(3, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    tap(3, SDL_CONTROLLER_BUTTON_A); // Edit P1 power.
    tap(3, SDL_CONTROLLER_BUTTON_A); // Identify controller.
    tap(3, SDL_CONTROLLER_BUTTON_A); // Assign South to power.
    ASSERT_EQ(game.controller_settings_frame()->binding_labels[0], "LEFT BUMPER");
    ASSERT_EQ(game.controller_settings_frame()->binding_labels[1], "BOTTOM FACE");
    tap(3, SDL_CONTROLLER_BUTTON_B);
    tap(3, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    for (int i = 0; i < 4; ++i) tap(3, SDL_CONTROLLER_BUTTON_A);
    tap(3, SDL_CONTROLLER_BUTTON_DPAD_RIGHT); // Open arena.
    tap(3, SDL_CONTROLLER_BUTTON_A);
    ASSERT_FALSE(game.setup_frame());
    game.OnUpdate(0.f); game.OnUpdate(3.f);
    const auto ticks = [&](int n) { for (int i = 0; i < n; ++i) game.OnUpdate(1.f / 60.f); };
    for (int goal = 1; goal <= 2; ++goal) {
        button(3, SDL_CONTROLLER_BUTTON_DPAD_RIGHT, true);
        ticks(45);
        tap(3, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
        ticks(105);
        button(3, SDL_CONTROLLER_BUTTON_DPAD_RIGHT, false);
        for (int i = 0; i < 1000 && game.frame().meters[1] == 4 - goal; ++i) ticks(1);
        ASSERT_EQ(game.frame().meters[1], 3 - goal) << "goal " << goal << " other meter " << game.frame().meters[0] << " ball " << game.frame().ball_x << "," << game.frame().ball_y << " p1 " << game.frame().seats[0].x << "," << game.frame().seats[0].y;
        for (int i = 0; i < 1200 && !game.frame().kickoff_countdown; ++i) ticks(1);
        ASSERT_TRUE(game.frame().kickoff_countdown);
        game.OnUpdate(3.f);
    }
    ASSERT_TRUE(game.frame().heat_ready[0]);
    tap(3, SDL_CONTROLLER_BUTTON_START);
    tap(3, SDL_CONTROLLER_BUTTON_Y);
    ASSERT_TRUE(game.controller_settings_frame());
    tap(3, SDL_CONTROLLER_BUTTON_A);
    ASSERT_TRUE(game.controller_settings_frame()->capturing);
    ASSERT_EQ(SDL_JoystickDetachVirtual(pads[3].index), 0);
    pads[3].index = -1;
    pump();
    EXPECT_FALSE(game.controller_settings_frame());
    ASSERT_TRUE(game.frame().banner.starts_with("P1 DISCONNECTED"));
    button(0, SDL_CONTROLLER_BUTTON_A, true);
    ASSERT_TRUE(game.frame().banner.starts_with("PAUSED"));
    EXPECT_TRUE(game.frame().heat_ready[0]);
    tap(0, SDL_CONTROLLER_BUTTON_START);
    game.OnUpdate(.05f);
    EXPECT_FALSE(game.frame().power_aim); // South remains physically held.
    EXPECT_TRUE(game.frame().heat_ready[0]);
    button(0, SDL_CONTROLLER_BUTTON_A, false);
    game.OnUpdate(.05f);
    EXPECT_EQ(std::ranges::count(game.frame().jump_circles, false, &JumpCircle::right_team), 0);
    EXPECT_FALSE(game.frame().power_aim);
    EXPECT_TRUE(game.frame().heat_ready[0]);
    tap(0, SDL_CONTROLLER_BUTTON_A);
    game.OnUpdate(.05f);
    EXPECT_FALSE(game.frame().heat_ready[0]);
    EXPECT_EQ(std::ranges::count(game.frame().jump_circles, false, &JumpCircle::right_team), 0);
    tap(0, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
    game.OnUpdate(.05f);
    EXPECT_EQ(std::ranges::count(game.frame().jump_circles, false, &JumpCircle::right_team), 1);
}
}
}

namespace speedball {
namespace {
TEST_F(VirtualController, RemappedSouthProducesPhysicalPowerEdges)
{
    ControllerSettings settings({});
    ControllerSlots slots{};
    for (const auto& event : events) settings.observe(event);
    settings.open();
    sink = [&](LocalInputEvent event) {
        const bool fresh = settings.observe(event);
        settings.on_input(event, slots, false, fresh);
    };
    tap(0, SDL_CONTROLLER_BUTTON_A);
    tap(0, SDL_CONTROLLER_BUTTON_A);
    tap(0, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
    tap(0, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    tap(0, SDL_CONTROLLER_BUTTON_A);
    tap(0, SDL_CONTROLLER_BUTTON_A);
    tap(0, SDL_CONTROLLER_BUTTON_A);
    EXPECT_EQ(settings.frame(slots, false).binding_labels[1], "BOTTOM FACE");
    settings.close();
    std::vector<ControllerActionEdge> edges;
    sink = [&](LocalInputEvent event) {
        const bool fresh = settings.observe(event);
        if (const auto edge = settings.gameplay_edge(1, event, fresh)) edges.push_back(*edge);
    };
    button(0, SDL_CONTROLLER_BUTTON_A, true);
    button(0, SDL_CONTROLLER_BUTTON_A, false);
    ASSERT_EQ(edges.size(), 2u);
    EXPECT_EQ(edges[0].action, ControllerAction::Power);
    EXPECT_TRUE(edges[0].pressed);
    EXPECT_EQ(edges[1].action, ControllerAction::Power);
    EXPECT_FALSE(edges[1].pressed);
    edges.clear();
    button(0, SDL_CONTROLLER_BUTTON_A, true);
    settings.clear_gameplay_edges();
    edges.clear();
    button(0, SDL_CONTROLLER_BUTTON_A, false);
    EXPECT_TRUE(edges.empty());
}
}
}
