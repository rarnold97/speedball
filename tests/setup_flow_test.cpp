#include "app/game_layer.hpp"

#include <gtest/gtest.h>
#define SDL_MAIN_HANDLED
#include <SDL.h>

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

TEST(ProfileFlow, QuitRequestsShutdownOnlyOnTitleConfirm)
{
    for (const auto ratio : {AspectRatio::FourByThree, AspectRatio::SixteenByNine})
    for (const auto input : {keys, pad(42)}) {
        GameLayer game({}, ratio);
        const auto send = [&](LocalButton button) { game.on_input({input, button}); };
        send(LocalButton::Up);
        EXPECT_EQ(game.setup_frame()->title_choice, TitleChoice::Quit);
        EXPECT_FALSE(game.quit_requested());
        send(LocalButton::Power);
        ASSERT_TRUE(game.setup_frame()->profiles);
        send(LocalButton::Confirm);
        EXPECT_FALSE(game.quit_requested());
        send(LocalButton::Back);
        send(LocalButton::Down);
        EXPECT_EQ(game.setup_frame()->title_choice, TitleChoice::Local);
        send(LocalButton::Up); send(LocalButton::Confirm);
        EXPECT_TRUE(game.quit_requested());
        EXPECT_TRUE(game.setup_frame()->title);
    }
}

TEST(ProfileFlow, TitleLeaderboardChoiceWrapsAndBackPreservesFocus)
{
    for (const auto ratio : {AspectRatio::FourByThree, AspectRatio::SixteenByNine})
    for (const auto input : {keys, pad(42)}) {
        GameLayer game({}, ratio);
        int toggles = 0;
        const auto send = [&](LocalButton button) { game.on_input({input, button}, [&] { ++toggles; }); };
        send(LocalButton::Up); send(LocalButton::Up);
        EXPECT_EQ(game.setup_frame()->title_choice, TitleChoice::Leaderboard);
        send(LocalButton::Confirm);
        ASSERT_TRUE(game.setup_frame()->profiles);
        EXPECT_EQ(game.setup_frame()->profiles->page, ProfilePage::Leaderboard);
        send(LocalButton::Back);
        EXPECT_TRUE(game.setup_frame()->title);
        EXPECT_EQ(game.setup_frame()->title_choice, TitleChoice::Leaderboard);
        EXPECT_EQ(toggles, 0);
        send(LocalButton::Down); send(LocalButton::Down);
        EXPECT_EQ(game.setup_frame()->title_choice, TitleChoice::Local);
    }
}

TEST(ProfileFlow, TitleLeaderboardAndBack)
{
    for (auto input : {keys, pad(42)}) {
        GameLayer game;
        int toggles = 0;
        game.on_input({input, LocalButton::Power}, [&] { ++toggles; });
        ASSERT_TRUE(game.setup_frame()->profiles);
        EXPECT_FALSE(game.setup_frame()->title);
        EXPECT_EQ(game.setup_frame()->profiles->page, ProfilePage::Leaderboard);
        game.on_input({input, LocalButton::Back}, [&] { ++toggles; });
        EXPECT_TRUE(game.setup_frame()->title);
        EXPECT_EQ(toggles, 0);
    }
}

TEST(ProfileFlow, SeededBoardNavigationAndModalIsolationAcrossInputsAndRatios)
{
    const auto dir = std::filesystem::temp_directory_path() / ("speedball-board-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(std::filesystem::create_directory(dir));
    struct Cleanup { std::filesystem::path dir; ~Cleanup() { std::filesystem::remove_all(dir); } } cleanup{dir};
    ASSERT_TRUE(std::filesystem::create_directory(dir / "empty"));
    for (const auto ratio : {AspectRatio::FourByThree, AspectRatio::SixteenByNine}) {
        for (const auto input : {keys, pad(42)}) {
            GameLayer game({}, ratio, dir / "empty");
            game.on_input({input, LocalButton::Power});
            ASSERT_TRUE(game.setup_frame()->profiles);
            EXPECT_TRUE(game.setup_frame()->profiles->rows.empty());
            EXPECT_TRUE(game.setup_frame()->profiles->message.empty());
            game.on_input({input, LocalButton::ControllerSettings});
            EXPECT_FALSE(game.controller_settings_frame());
            game.on_input({input == keys ? pad(42) : keys, LocalButton::Back});
            EXPECT_TRUE(game.setup_frame()->title);
        }
    }
    ProfileBook book(dir / "profiles.json");
    const std::string long_name = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZUNIQUEEND";
    const auto first = book.create(long_name).value();
    ASSERT_TRUE(book.create("Alex"));
    ASSERT_TRUE(book.create("Alex"));
    ASSERT_TRUE(book.create("Zoe"));
    ASSERT_TRUE(book.record(Side::Left, std::array{Participation{first, Side::Left, Character::Kurt}}));
    for (const auto ratio : {AspectRatio::FourByThree, AspectRatio::SixteenByNine}) {
        for (const auto input : {keys, pad(42)}) {
            GameLayer game({}, ratio, dir);
            int toggles = 0;
            const auto press = [&](LocalButton button) { game.on_input({input, button}, [&] { ++toggles; }); };
            press(LocalButton::Right);
            const auto mode = game.setup_frame()->mode;
            press(LocalButton::Power);
            ASSERT_TRUE(game.setup_frame()->profiles);
            EXPECT_FALSE(game.setup_frame()->title);
            EXPECT_EQ(game.setup_frame()->profiles->rows.front().id, first);
            press(LocalButton::ControllerSettings);
            EXPECT_FALSE(game.controller_settings_frame());
            std::vector<bool> seen(long_name.size());
            for (std::size_t i = 0; i < long_name.size(); ++i) {
                const auto visible = *game.setup_frame()->profiles;
                const auto row_lines = profile_lines(visible);
                const auto row = std::ranges::find_if(row_lines, [](const auto& line) { return line.text.starts_with("> ") && line.text.find("ID:1 W:1 L:0") != std::string::npos; });
                ASSERT_NE(row, row_lines.end());
                const auto end = row->text.find(" ID:");
                ASSERT_NE(end, std::string::npos);
                EXPECT_EQ(row->text.substr(2, end - 2), long_name.substr(visible.name_offset, end - 2));
                for (std::size_t j = 0; j < end - 2; ++j) seen[visible.name_offset + j] = true;
                press(LocalButton::Right);
            }
            EXPECT_TRUE(std::ranges::all_of(seen, [](bool value) { return value; }));
            for (int i = 0; i < 200; ++i) press(LocalButton::Right);
            auto panel = *game.setup_frame()->profiles;
            auto lines = profile_lines(panel);
            EXPECT_TRUE(std::ranges::any_of(lines, [](const auto& line) { return line.text.find("UNIQUEEND") != std::string::npos; }));
            for (int i = 0; i < 200; ++i) press(LocalButton::Left);
            EXPECT_EQ(game.setup_frame()->profiles->name_offset, 0u);
            for (int i = 0; i < 20; ++i) press(LocalButton::Down);
            panel = *game.setup_frame()->profiles;
            EXPECT_EQ(panel.cursor, 3u);
            EXPECT_EQ(panel.rows[panel.cursor].name, "Zoe");
            press(LocalButton::Up);
            EXPECT_EQ(game.setup_frame()->profiles->cursor, 2u);
            press(LocalButton::Back);
            EXPECT_TRUE(game.setup_frame()->title);
            EXPECT_EQ(game.setup_frame()->mode, mode);
            EXPECT_EQ(toggles, 0);
            press(LocalButton::Back);
            EXPECT_EQ(toggles, 1);
        }
    }
}

TEST(ProfileFlow, FourGuestSeatsShowLabelsAndProfileHints)
{
    GameLayer game;
    game.on_input({keys, LocalButton::Right});
    game.on_input({keys, LocalButton::Start});
    for (const auto input : {keys, pad(42), pad(43), pad(44)}) game.on_input({input, LocalButton::Confirm});
    const auto frame = *game.setup_frame();
    for (int i = 0; i < 4; ++i) {
        const auto label = "Player " + std::to_string(i + 1);
        EXPECT_EQ(frame.player_labels[i], label);
        EXPECT_NE(frame.seat_status[i].find(label), std::string::npos);
        EXPECT_NE(frame.seat_status[i].find("UP/DOWN: PROFILE"), std::string::npos);
        EXPECT_LE(frame.seat_status[i].size() * 4, 157u);
    }
}

TEST(ProfileFlow, ReadyFourPlayerLobbyKeepsLongFourthPlayerStatus)
{
    const auto dir = std::filesystem::temp_directory_path() / ("speedball-ready-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(std::filesystem::create_directory(dir));
    struct Cleanup { std::filesystem::path dir; ~Cleanup() { std::filesystem::remove_all(dir); } } cleanup{dir};
    ProfileBook book(dir / "profiles.json");
    ASSERT_TRUE(book.create("AReallyLongNameForTheFourthPlayer"));
    for (const auto ratio : {AspectRatio::FourByThree, AspectRatio::SixteenByNine}) {
        GameLayer game({}, ratio, dir);
        const auto press = [&](InputId input, LocalButton button) { game.on_input({input, button}); };
        press(keys, LocalButton::Right); press(keys, LocalButton::Start);
        for (auto input : {keys, pad(42)}) {
            press(input, LocalButton::Confirm); press(input, LocalButton::Confirm); press(input, LocalButton::Confirm);
        }
        press(pad(43), LocalButton::Confirm); press(pad(43), LocalButton::Right);
        press(pad(43), LocalButton::Confirm); press(pad(43), LocalButton::Confirm);
        press(pad(44), LocalButton::Confirm); press(pad(44), LocalButton::Down);
        press(pad(44), LocalButton::Down); press(pad(44), LocalButton::Down); press(pad(44), LocalButton::Confirm);
        press(pad(44), LocalButton::Right); press(pad(44), LocalButton::Confirm); press(pad(44), LocalButton::Confirm);
        const auto frame = *game.setup_frame();
        ASSERT_TRUE(frame.ready);
        EXPECT_EQ(frame.player_labels[3], "AReallyLongNameForTheFourthPlayer");
        EXPECT_NE(frame.seat_status[3].find("P4 LOCKED"), std::string::npos);
        EXPECT_LE(frame.seat_status[3].size() * 4, 157u);
    }
}

TEST(ProfileFlow, TeamFullKeepsPickerHintAndPickerUsable)
{
    for (const auto ratio : {AspectRatio::FourByThree, AspectRatio::SixteenByNine}) {
        GameLayer game({}, ratio);
        game.on_input({keys, LocalButton::Start});
        game.on_input({keys, LocalButton::Confirm});
        game.on_input({keys, LocalButton::Confirm});
        game.on_input({pad(42), LocalButton::Confirm});
        game.on_input({pad(42), LocalButton::Confirm});
        const auto status = game.setup_frame()->seat_status[1];
        EXPECT_NE(status.find("TEAM FULL"), std::string::npos);
        EXPECT_NE(status.find("UP/DOWN: PROFILE"), std::string::npos);
        EXPECT_LE(status.size() * 4, 157u);
        game.on_input({pad(42), LocalButton::Down});
        ASSERT_TRUE(game.setup_frame()->profiles);
        EXPECT_EQ(game.setup_frame()->profiles->player, 2);
    }
}

TEST(ProfileFlow, PersistedUnicodeNamesHaveReadableFallbackWithoutChangingStorage)
{
    const auto dir = std::filesystem::temp_directory_path() / ("speedball-unicode-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(std::filesystem::create_directory(dir));
    struct Cleanup { std::filesystem::path dir; ~Cleanup() { std::filesystem::remove_all(dir); } } cleanup{dir};
    const std::string name = "Zo\xc3\xab #\xf0\x9f\x98\x80";
    const std::string shown = "Zo<U-00EB> <U-0023><U-1F600>";
    ProfileBook book(dir / "profiles.json");
    ASSERT_TRUE(book.create(name));
    std::ifstream before_file(dir / "profiles.json", std::ios::binary);
    const std::string before{std::istreambuf_iterator<char>(before_file), {}};
    GameLayer game({}, AspectRatio::FourByThree, dir);
    const auto press = [&](LocalButton button) { game.on_input({keys, button}); };
    press(LocalButton::Power);
    ASSERT_TRUE(game.setup_frame()->profiles);
    auto lines = profile_lines(*game.setup_frame()->profiles);
    EXPECT_TRUE(std::ranges::any_of(lines, [&](const auto& line) { return line.text.find(shown) != std::string::npos; }));
    press(LocalButton::Back); press(LocalButton::Start); press(LocalButton::Confirm); press(LocalButton::Down);
    ASSERT_TRUE(game.setup_frame()->profiles);
    lines = profile_lines(*game.setup_frame()->profiles);
    EXPECT_TRUE(std::ranges::any_of(lines, [&](const auto& line) { return line.text.find(shown) != std::string::npos; }));
    press(LocalButton::Down); press(LocalButton::Down); press(LocalButton::Confirm);
    ASSERT_FALSE(game.setup_frame()->profiles);
    EXPECT_EQ(game.setup_frame()->player_labels[0], shown);
    EXPECT_NE(game.setup_frame()->seat_status[0].find("<U-00EB>"), std::string::npos);
    EXPECT_EQ(ProfileBook(dir / "profiles.json").ranked()[0].name, name);
    std::ifstream after_file(dir / "profiles.json", std::ios::binary);
    EXPECT_EQ((std::string{std::istreambuf_iterator<char>(after_file), {}}), before);
}

TEST(ProfileFlow, UnicodeFallbackScrollsWholeTokensInPickerAndBoard)
{
    const auto dir = std::filesystem::temp_directory_path() / ("speedball-unicode-scroll-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(std::filesystem::create_directory(dir));
    struct Cleanup { std::filesystem::path dir; ~Cleanup() { std::filesystem::remove_all(dir); } } cleanup{dir};
    const std::string name = std::string(48, 'A') + "\xc3\xab\xf0\x9f\x98\x80#" + std::string(60, 'B');
    ProfileBook book(dir / "profiles.json");
    ASSERT_TRUE(book.create(name));
    GameLayer game({}, AspectRatio::FourByThree, dir);
    const auto press = [&](LocalButton button) { game.on_input({keys, button}); };
    const auto scroll = [&] {
        std::array<bool, 3> seen{};
        for (int i = 0; i < 150; ++i) {
            const auto panel = *game.setup_frame()->profiles;
            const auto lines = profile_lines(panel);
            const auto row = std::ranges::find_if(lines, [](const auto& line) { return line.text.starts_with("> ") && line.text.find(" ID:1") != std::string::npos; });
            ASSERT_NE(row, lines.end());
            const auto text = row->text.substr(2, row->text.find(" ID:1") - 2);
            EXPECT_EQ(std::ranges::count(text, '<'), std::ranges::count(text, '>'));
            seen[0] = seen[0] || text.find("<U-00EB>") != std::string::npos;
            seen[1] = seen[1] || text.find("<U-1F600>") != std::string::npos;
            seen[2] = seen[2] || text.find("<U-0023>") != std::string::npos;
            EXPECT_LE(row->x + row->text.size() * 4 * row->scale, 320.f);
            press(LocalButton::Right);
        }
        EXPECT_TRUE(std::ranges::all_of(seen, [](bool value) { return value; }));
        for (int i = 0; i < 150; ++i) press(LocalButton::Left);
        EXPECT_EQ(game.setup_frame()->profiles->name_offset, 0u);
    };
    press(LocalButton::Power);
    ASSERT_NO_FATAL_FAILURE(scroll());
    press(LocalButton::Back); press(LocalButton::Start); press(LocalButton::Confirm);
    press(LocalButton::Down); press(LocalButton::Down); press(LocalButton::Down);
    ASSERT_NO_FATAL_FAILURE(scroll());
    EXPECT_EQ(ProfileBook(dir / "profiles.json").ranked()[0].name, name);
}

TEST(ProfileFlow, PickerLongNameAndEditorDraftAreReachable)
{
    const auto dir = std::filesystem::temp_directory_path() / ("speedball-picker-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(std::filesystem::create_directory(dir));
    struct Cleanup { std::filesystem::path dir; ~Cleanup() { std::filesystem::remove_all(dir); } } cleanup{dir};
    ProfileBook book(dir / "profiles.json");
    const std::string name = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZUNIQUEEND";
    ASSERT_TRUE(book.create(name));
    GameLayer game({}, AspectRatio::FourByThree, dir);
    const auto press = [&](LocalButton button) { game.on_input({keys, button}); };
    press(LocalButton::Start); press(LocalButton::Confirm);
    EXPECT_NE(game.setup_frame()->seat_status[0].find("Player 1"), std::string::npos);
    EXPECT_NE(game.setup_frame()->seat_status[0].find("PROFILE"), std::string::npos);
    press(LocalButton::Down); press(LocalButton::Down); press(LocalButton::Down);
    std::vector<bool> seen(name.size());
    for (std::size_t i = 0; i < name.size(); ++i) {
        const auto visible = *game.setup_frame()->profiles;
        const auto row_lines = profile_lines(visible);
        const auto row = std::ranges::find_if(row_lines, [](const auto& line) { return line.text.starts_with("> ") && line.text.find("ID:1") != std::string::npos; });
        ASSERT_NE(row, row_lines.end());
        const auto end = row->text.find(" ID:");
        ASSERT_NE(end, std::string::npos);
        EXPECT_EQ(row->text.substr(2, end - 2), name.substr(visible.name_offset, end - 2));
        for (std::size_t j = 0; j < end - 2; ++j) seen[visible.name_offset + j] = true;
        press(LocalButton::Right);
    }
    EXPECT_TRUE(std::ranges::all_of(seen, [](bool value) { return value; }));
    for (int i = 0; i < 200; ++i) press(LocalButton::Right);
    auto panel = *game.setup_frame()->profiles;
    auto lines = profile_lines(panel);
    EXPECT_TRUE(std::ranges::any_of(lines, [](const auto& line) { return line.text.find("UNIQUEEND") != std::string::npos; }));
    for (int i = 0; i < 200; ++i) press(LocalButton::Left);
    EXPECT_EQ(game.setup_frame()->profiles->name_offset, 0u);
    press(LocalButton::Up); press(LocalButton::Confirm);
    for (int i = 0; i < 90; ++i) press(LocalButton::Confirm);
    press(LocalButton::Right); press(LocalButton::Confirm);
    panel = *game.setup_frame()->profiles;
    ASSERT_EQ(panel.page, ProfilePage::Create);
    lines = profile_lines(panel);
    EXPECT_TRUE(std::ranges::any_of(lines, [](const auto& line) { return line.text.find('B') != std::string::npos && line.text.find("NAME:") != std::string::npos; }));
}

class ProfileResults : public ::testing::Test {
protected:
    std::filesystem::path dir = std::filesystem::temp_directory_path() / ("speedball-results-" + std::to_string(std::random_device{}()));
    void SetUp() override { ASSERT_TRUE(std::filesystem::create_directory(dir)); }
    void TearDown() override { std::filesystem::remove_all(dir); }
};

TEST_F(ProfileResults, TitleCreateDirectAndLocalOwnerJoinsSecond) {
    GameLayer game({}, AspectRatio::FourByThree, dir);
    const auto send = [&](LocalButton b) { game.on_input({keys, b}); };
    send(LocalButton::Down); send(LocalButton::Down); send(LocalButton::Confirm);
    ASSERT_TRUE(game.setup_frame()->profiles);
    ASSERT_EQ(game.setup_frame()->profiles->page, ProfilePage::Create);
    game.on_input({pad(42), LocalButton::Confirm});
    EXPECT_TRUE(game.setup_frame()->profiles->draft.empty());
    send(LocalButton::Confirm); send(LocalButton::Start);
    ASSERT_TRUE(game.setup_frame()->title);
    EXPECT_FALSE(game.setup_frame()->profiles);
    EXPECT_EQ(game.setup_frame()->playing_as, "Playing as: A");
    const auto rows = ProfileBook(dir / "profiles.json").ranked();
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows.front().name, "A"); EXPECT_EQ(rows.front().wins, 0u);
    send(LocalButton::Up); send(LocalButton::Up); send(LocalButton::Confirm);
    game.on_input({pad(42), LocalButton::Confirm}); send(LocalButton::Confirm);
    EXPECT_EQ(game.setup_frame()->player_labels[0], "Player 1");
    EXPECT_EQ(game.setup_frame()->player_labels[1], "A");
}

TEST_F(ProfileResults, TitlePickerOrderAndReuse) {
    GameLayer game({}, AspectRatio::FourByThree, dir);
    const auto send = [&](LocalButton b) { game.on_input({keys, b}); };
    send(LocalButton::Up); send(LocalButton::Up); send(LocalButton::Up); send(LocalButton::Confirm);
    ASSERT_TRUE(game.setup_frame()->profiles);
    EXPECT_EQ(profile_lines(*game.setup_frame()->profiles).at(1).text, "> Create new profile");
    send(LocalButton::Confirm); send(LocalButton::Back); send(LocalButton::Confirm);
    send(LocalButton::Confirm); send(LocalButton::Start);
    ASSERT_EQ(game.setup_frame()->playing_as, "Playing as: A");
    send(LocalButton::Confirm); send(LocalButton::Down); send(LocalButton::Confirm);
    EXPECT_EQ(game.setup_frame()->playing_as, "Playing as: A");
    EXPECT_EQ(ProfileBook(dir / "profiles.json").ranked().size(), 1u);
}

TEST_F(ProfileResults, TitleSelectionScrollAndDisconnect) {
    ProfileBook book(dir / "profiles.json");
    for (int i = 0; i < 13; ++i) ASSERT_TRUE(book.create("Name" + std::to_string(i)));
    const auto id = book.create(std::string(60, 'Z'));
    ASSERT_TRUE(id);
    GameLayer game({}, AspectRatio::FourByThree, dir);
    const auto send = [&](LocalButton b) { game.on_input({keys, b}); };
    send(LocalButton::Up); send(LocalButton::Up); send(LocalButton::Up); send(LocalButton::Confirm);
    for (int i = 0; i < 14; ++i) send(LocalButton::Down);
    ASSERT_TRUE(game.setup_frame()->profiles);
    EXPECT_EQ(game.setup_frame()->profiles->rows.back().id, *id);
    send(LocalButton::Right);
    EXPECT_EQ(game.setup_frame()->profiles->name_offset, 1u);
    send(LocalButton::Confirm);
    EXPECT_EQ(game.setup_frame()->playing_as, "Playing as: " + std::string(60, 'Z'));
    game.on_input({keys, LocalButton::Disconnected});
    EXPECT_TRUE(game.setup_frame()->playing_as.empty());
}

TEST_F(ProfileResults, TitleProfileAppliedToCpuHuman) {
    ProfileBook book(dir / "profiles.json");
    ASSERT_TRUE(book.create("Human"));
    GameLayer game({}, AspectRatio::FourByThree, dir);
    const auto send = [&](LocalButton b) { game.on_input({keys, b}); };
    send(LocalButton::Up); send(LocalButton::Up); send(LocalButton::Up); send(LocalButton::Confirm); send(LocalButton::Down); send(LocalButton::Confirm);
    send(LocalButton::Up); send(LocalButton::Up); send(LocalButton::Confirm); send(LocalButton::Confirm);
    EXPECT_EQ(game.setup_frame()->player_labels[0], "Human");
}

TEST_F(ProfileResults, TitleSaveFailureAndCancelPreserveSelection)
{
    const auto file = dir / "profiles.json";
    ProfileBook book(file); ASSERT_TRUE(book.create("Saved"));
    GameLayer game({}, AspectRatio::FourByThree, dir);
    const auto send = [&](LocalButton b) { game.on_input({keys, b}); };
    send(LocalButton::Up); send(LocalButton::Up); send(LocalButton::Up); send(LocalButton::Confirm); send(LocalButton::Down); send(LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->playing_as, "Playing as: Saved");
    send(LocalButton::Up); send(LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->profiles->page, ProfilePage::Create);
    send(LocalButton::Start);
    ASSERT_EQ(game.setup_frame()->profiles->message, "NAME REQUIRED");
    send(LocalButton::Confirm);
    { std::ofstream changed(file, std::ios::binary | std::ios::app); changed << ' '; }
    send(LocalButton::Start);
    ASSERT_TRUE(game.setup_frame()->profiles);
    EXPECT_EQ(game.setup_frame()->profiles->message, "COULD NOT SAVE PROFILE");
    send(LocalButton::Back);
    EXPECT_TRUE(game.setup_frame()->title);
    EXPECT_EQ(game.setup_frame()->playing_as, "Playing as: Saved");
    EXPECT_EQ(game.setup_frame()->title_choice, TitleChoice::CreateProfile);
}

TEST_F(ProfileResults, TitleProfileNotDuplicatedWhenGuestClaimsItFirst)
{
    ProfileBook book(dir / "profiles.json"); ASSERT_TRUE(book.create("Saved"));
    GameLayer game({}, AspectRatio::FourByThree, dir);
    const InputId guest{InputKind::Keyboard, 1};
    const auto send = [&](InputId id, LocalButton b) { game.on_input({id, b}); };
    send(keys, LocalButton::Up); send(keys, LocalButton::Up); send(keys, LocalButton::Up); send(keys, LocalButton::Confirm); send(keys, LocalButton::Down); send(keys, LocalButton::Confirm);
    send(keys, LocalButton::Down); send(keys, LocalButton::Down); send(keys, LocalButton::Down); send(keys, LocalButton::Confirm);
    send(guest, LocalButton::Confirm);
    send(guest, LocalButton::Down); send(guest, LocalButton::Down); send(guest, LocalButton::Down); send(guest, LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->player_labels[0], "Saved");
    send(keys, LocalButton::Confirm);
    EXPECT_EQ(game.setup_frame()->player_labels[1], "Player 2");
}

TEST_F(ProfileResults, TitleProfileCpuSecondHumanGuestOverrideSurvivesReclaim)
{
    ProfileBook book(dir / "profiles.json"); ASSERT_TRUE(book.create("Human"));
    GameLayer game({}, AspectRatio::FourByThree, dir);
    const InputId other{InputKind::Keyboard, 1}, replacement{InputKind::Controller, 42};
    const auto send = [&](InputId id, LocalButton b) { game.on_input({id, b}); };
    send(keys, LocalButton::Up); send(keys, LocalButton::Up); send(keys, LocalButton::Up); send(keys, LocalButton::Confirm); send(keys, LocalButton::Down); send(keys, LocalButton::Confirm);
    send(other, LocalButton::Up); send(other, LocalButton::Up); send(other, LocalButton::Confirm);
    send(other, LocalButton::Right); send(other, LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->cpu_setup->stage, CpuStage::Humans);
    send(keys, LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->player_labels[1], "Human");
    send(keys, LocalButton::Power); ASSERT_TRUE(game.setup_frame()->profiles);
    send(keys, LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->player_labels[1], "Player 2");
    send(keys, LocalButton::Confirm);
    send(keys, LocalButton::Disconnected);
    ASSERT_EQ(game.setup_frame()->missing_player, 2);
    send(replacement, LocalButton::ControllerConnected); send(replacement, LocalButton::Confirm);
    EXPECT_EQ(game.setup_frame()->missing_player, 0);
    EXPECT_EQ(game.setup_frame()->player_labels[1], "Player 2");
}

TEST_F(ProfileResults, TitleFirstRankedLongNameUsesDisplayedIdAtBothRatios)
{
    ProfileBook book(dir / "profiles.json");
    const std::string name = std::string(60, 'L') + "END";
    const auto id = book.create(name); ASSERT_TRUE(id);
    ASSERT_TRUE(book.create("Another"));
    ASSERT_TRUE(book.record(Side::Left, std::array{Participation{*id, Side::Left, Character::Kurt}}));
    for (auto ratio : {AspectRatio::FourByThree, AspectRatio::SixteenByNine}) {
        GameLayer game({}, ratio, dir);
        const auto send = [&](LocalButton b) { game.on_input({keys, b}); };
        send(LocalButton::Up); send(LocalButton::Up); send(LocalButton::Up); send(LocalButton::Confirm);
        auto panel = *game.setup_frame()->profiles;
        ASSERT_EQ(panel.cursor, 0u);
        EXPECT_EQ(profile_lines(panel).at(1).text, "> Create new profile");
        send(LocalButton::Down); panel = *game.setup_frame()->profiles;
        ASSERT_EQ(panel.rows.front().id, *id);
        EXPECT_NE(profile_lines(panel).at(2).text.find("ID:" + std::to_string(*id)), std::string::npos);
        send(LocalButton::Right);
        EXPECT_EQ(game.setup_frame()->profiles->name_offset, 1u);
        send(LocalButton::Confirm);
        EXPECT_EQ(game.setup_frame()->playing_as, "Playing as: " + name);
        send(LocalButton::Down); send(LocalButton::Down); send(LocalButton::Down); send(LocalButton::Confirm); send(LocalButton::Confirm);
        EXPECT_EQ(game.setup_frame()->player_labels[0], name);
    }
    EXPECT_EQ(ProfileBook(dir / "profiles.json").ranked().size(), 2u);
}

TEST_F(ProfileResults, TitleEditorKeyboardHintsMatchRealKeys)
{
    struct Keys { SDL_Keycode down, right, up, add, save, cancel; };
    for (const auto keys_for_owner : {Keys{SDLK_s, SDLK_d, SDLK_w, SDLK_SPACE, SDLK_e, SDLK_q},
                                      Keys{SDLK_DOWN, SDLK_RIGHT, SDLK_UP, SDLK_RETURN, SDLK_RSHIFT, SDLK_BACKSPACE}}) {
        GameLayer game({}, AspectRatio::FourByThree, dir);
        LocalInput input;
        const auto press = [&](SDL_Keycode key) {
            SDL_Event event{}; event.type = SDL_KEYDOWN; event.key.keysym.sym = key;
            input.dispatch(event, [&](LocalInputEvent e) { game.on_input(e); });
        };
        press(keys_for_owner.down); press(keys_for_owner.down); press(keys_for_owner.add);
        ASSERT_TRUE(game.setup_frame()->profiles);
        press(keys_for_owner.right); press(keys_for_owner.add);
        EXPECT_EQ(game.setup_frame()->profiles->draft, "B");
        press(keys_for_owner.up); EXPECT_TRUE(game.setup_frame()->profiles->draft.empty());
        press(keys_for_owner.add); press(keys_for_owner.save);
        EXPECT_EQ(game.setup_frame()->playing_as, "Playing as: B");
        press(keys_for_owner.add); ASSERT_TRUE(game.setup_frame()->profiles);
        press(keys_for_owner.cancel);
        EXPECT_TRUE(game.setup_frame()->title);
        EXPECT_EQ(game.setup_frame()->playing_as, "Playing as: B");
    }
}

void check_solo_policy(const std::filesystem::path& file, std::optional<Side> ai, Side winner, unsigned wins, unsigned losses)
{
    ProfileBook book(file);
    const auto alex = book.create("Alex").value();
    const std::array seed{Participation{alex, Side::Left, Character::Kurt}};
    ASSERT_TRUE(book.record(Side::Left, seed));
    Lineup lineup{};
    lineup.seats[0].profile = alex;
    lineup.seats[0].character = Character::Kurt;
    auto match = make_match(Mode::OneVsOne);
    match.teams[0] = Side::Left; match.teams[1] = Side::Right;
    match.winner = winner;
    ASSERT_TRUE(record_winner(book, lineup, match, ai));
    const auto rows = ProfileBook(file).ranked();
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].id, alex);
    EXPECT_EQ(rows[0].wins, wins);
    EXPECT_EQ(rows[0].losses, losses);
    EXPECT_EQ(rows[0].by_character.at(static_cast<size_t>(Character::Kurt)), wins);
}

TEST_F(ProfileResults, SoloAiWinExcluded) { check_solo_policy(dir / "profiles.json", Side::Right, Side::Left, 1, 0); }
TEST_F(ProfileResults, HumanGuestWinCredited) { check_solo_policy(dir / "profiles.json", std::nullopt, Side::Left, 2, 0); }
TEST_F(ProfileResults, SoloAiLossStillCounts) { check_solo_policy(dir / "profiles.json", Side::Right, Side::Right, 1, 1); }

TEST_F(ProfileResults, EmptyParticipantsSucceedWithUnavailableBook)
{
    const auto file = dir / "profiles.json";
    const std::string original = "invalid profile data";
    { std::ofstream output(file, std::ios::binary); output << original; }
    ProfileBook book(file);
    ASSERT_FALSE(book.available());
    Lineup lineup{};
    auto match = make_match(Mode::OneVsOne);
    match.teams[0] = Side::Left; match.teams[1] = Side::Right;
    match.winner = Side::Left;
    EXPECT_TRUE(record_winner(book, lineup, match, std::nullopt));
    lineup.seats[0].profile = 123;
    EXPECT_TRUE(record_winner(book, lineup, match, Side::Right));
    std::ifstream input(file, std::ios::binary);
    EXPECT_EQ((std::string{std::istreambuf_iterator<char>(input), {}}), original);
    ProfileBook disabled(std::nullopt);
    lineup.seats[0].profile.reset();
    EXPECT_TRUE(record_winner(disabled, lineup, match, std::nullopt));
}

TEST_F(ProfileResults, MixedTeamsAndSeatSwitch)
{
    const auto file = dir / "profiles.json";
    ProfileBook book(file);
    const auto alex = book.create("Alex").value(), jo = book.create("Jo").value(), sam = book.create("Sam").value();
    Lineup lineup{};
    lineup.seats[0].profile = alex; lineup.seats[0].character = Character::Kurt;
    lineup.seats[2].profile = jo; lineup.seats[3].profile = sam;
    auto match = make_match(Mode::TwoVsTwo, arena::MapId::Open);
    match.teams = {Side::Left, Side::Left, Side::Right, Side::Right};
    match.winner = Side::Left;
    lineup.seats[0].input = pad(99);
    ASSERT_TRUE(record_winner(book, lineup, match, std::nullopt));
    auto rows = ProfileBook(file).ranked();
    ASSERT_EQ(rows.size(), 3u);
    auto a = std::ranges::find(rows, alex, &Profile::id);
    auto j = std::ranges::find(rows, jo, &Profile::id);
    auto s = std::ranges::find(rows, sam, &Profile::id);
    ASSERT_NE(a, rows.end()); ASSERT_NE(j, rows.end()); ASSERT_NE(s, rows.end());
    EXPECT_EQ(a->wins, 1u); EXPECT_EQ(a->losses, 0u);
    EXPECT_EQ(j->losses, 1u); EXPECT_EQ(s->losses, 1u);
    lineup.seats[0].profile.reset(); lineup.seats[2].profile.reset(); lineup.seats[3].profile.reset();
    lineup.seats[2].profile = alex; lineup.seats[2].character = Character::Layne;
    match.winner = Side::Right;
    ASSERT_TRUE(record_winner(book, lineup, match, std::nullopt));
    rows = ProfileBook(file).ranked();
    a = std::ranges::find(rows, alex, &Profile::id);
    j = std::ranges::find(rows, jo, &Profile::id);
    s = std::ranges::find(rows, sam, &Profile::id);
    ASSERT_NE(a, rows.end()); ASSERT_NE(j, rows.end()); ASSERT_NE(s, rows.end());
    EXPECT_EQ(a->wins, 2u); EXPECT_EQ(a->losses, 0u);
    EXPECT_EQ(j->losses, 1u); EXPECT_EQ(s->losses, 1u);
    for (size_t i = 0; i < a->by_character.size(); ++i)
        EXPECT_EQ(a->by_character[i], i == static_cast<size_t>(Character::Kurt) || i == static_cast<size_t>(Character::Layne) ? 1u : 0u);
    std::ifstream before_file(file); const std::string before{std::istreambuf_iterator<char>(before_file), {}};
    lineup.seats[2].profile.reset(); lineup.seats[3].profile = alex;
    match = make_match(Mode::OneVsOne); match.winner = Side::Left;
    ASSERT_TRUE(record_winner(book, lineup, match, std::nullopt));
    match.winner.reset(); lineup.seats[0].profile = alex;
    ASSERT_TRUE(record_winner(book, lineup, match, std::nullopt));
    std::ifstream after_file(file); const std::string after{std::istreambuf_iterator<char>(after_file), {}};
    EXPECT_EQ(before, after);
}

TEST_F(ProfileResults, WinnerEdgeAndRematch)
{
    const auto file = dir / "profiles.json";
    ProfileBook book(file);
    const auto alex = book.create("Alex").value(), jo = book.create("Jo").value();
    GameLayer game({}, AspectRatio::FourByThree, dir);
    const auto other = pad(42);
    const auto press = [&](InputId input, LocalButton button) { game.on_input({input, button}); };
    const auto ticks = [&](int count) { for (int i = 0; i < count; ++i) game.OnUpdate(1.f / 60); };
    const auto check = [&](unsigned wins, unsigned losses) {
        const auto rows = ProfileBook(file).ranked();
        const auto a = std::ranges::find(rows, alex, &Profile::id);
        const auto j = std::ranges::find(rows, jo, &Profile::id);
        ASSERT_NE(a, rows.end()); ASSERT_NE(j, rows.end());
        EXPECT_EQ(a->wins, wins); EXPECT_EQ(a->losses, 0u);
        EXPECT_EQ(j->wins, 0u); EXPECT_EQ(j->losses, losses);
    };
    press(keys, LocalButton::Start); press(keys, LocalButton::Confirm);
    press(keys, LocalButton::Down); press(keys, LocalButton::Down); press(keys, LocalButton::Down); press(keys, LocalButton::Confirm);
    press(keys, LocalButton::Confirm); press(keys, LocalButton::Confirm);
    press(other, LocalButton::Confirm);
    press(other, LocalButton::Down); press(other, LocalButton::Down); press(other, LocalButton::Down); press(other, LocalButton::Down); press(other, LocalButton::Confirm);
    press(other, LocalButton::Right); press(other, LocalButton::Confirm); press(other, LocalButton::Confirm);
    press(keys, LocalButton::Start); press(keys, LocalButton::Right); press(other, LocalButton::Right);
    ASSERT_NO_FATAL_FAILURE(start_play(game, {keys, other}));
    for (int round = 1; round <= 2; ++round) {
        for (int goal = 1; goal <= 3; ++goal) {
            press(keys, LocalButton::Right); ticks(67); press(keys, LocalButton::Up);
            game.on_input({keys, LocalButton::Up, false}); ticks(103);
            game.on_input({keys, LocalButton::Right, false}); ticks(130);
            ASSERT_EQ(game.frame().meters, (std::array{3, 3 - goal}));
            check(goal == 3 ? round : round - 1, goal == 3 ? round : round - 1);
            if (goal != 3) {
                for (int i = 0; i <= dissolve_ticks && !game.frame().kickoff_countdown; ++i) ticks(1);
                for (int i = 0; i < 3; ++i) game.OnUpdate(1.f);
            } else {
                ticks(goal_sequence_ticks(true)); ticks(60);
                game.frame(); game.frame(); check(round, round);
            }
        }
        if (round == 1) { press(keys, LocalButton::Confirm); game.OnUpdate(3.f); }
    }
}

void start_named_open_match(GameLayer& game)
{
    const auto other = pad(42);
    const auto press = [&](InputId input, LocalButton button) { game.on_input({input, button}); };
    press(keys, LocalButton::Start); press(keys, LocalButton::Confirm);
    press(keys, LocalButton::Down); press(keys, LocalButton::Down); press(keys, LocalButton::Down); press(keys, LocalButton::Confirm);
    press(keys, LocalButton::Confirm); press(keys, LocalButton::Confirm);
    press(other, LocalButton::Confirm); press(other, LocalButton::Right);
    press(other, LocalButton::Confirm); press(other, LocalButton::Confirm);
    press(keys, LocalButton::Start); press(keys, LocalButton::Right); press(other, LocalButton::Right);
    ASSERT_NO_FATAL_FAILURE(start_play(game, {keys, other}));
    ASSERT_EQ(game.frame().map, arena::MapId::Open);
}

void score_open_goal(GameLayer& game, int goal)
{
    const auto ticks = [&](int n) { for (int i = 0; i < n; ++i) game.OnUpdate(1.f / 60); };
    game.on_input({keys, LocalButton::Right}); ticks(67);
    game.on_input({keys, LocalButton::Up}); game.on_input({keys, LocalButton::Up, false}); ticks(103);
    game.on_input({keys, LocalButton::Right, false}); ticks(130);
    ASSERT_EQ(game.frame().meters, (std::array{3, 3 - goal}));
    if (goal < 3) {
        for (int i = 0; i <= dissolve_ticks && !game.frame().kickoff_countdown; ++i) ticks(1);
        ASSERT_TRUE(game.frame().kickoff_countdown);
        for (int i = 0; i < 3; ++i) game.OnUpdate(1.f);
    }
}

TEST_F(ProfileResults, TitleSelectedProfileGuestJoinsFirstAndWinsAreRecorded)
{
    const auto file = dir / "profiles.json";
    ProfileBook book(file);
    const auto id = book.create("Winner"); ASSERT_TRUE(id);
    const auto other_id = book.create("Other"); ASSERT_TRUE(other_id);
    GameLayer game({}, AspectRatio::FourByThree, dir);
    const InputId guest{InputKind::Keyboard, 1};
    const auto press = [&](InputId input, LocalButton button) { game.on_input({input, button}); };
    press(keys, LocalButton::Up); press(keys, LocalButton::Up); press(keys, LocalButton::Up); press(keys, LocalButton::Confirm);
    press(keys, LocalButton::Down); press(keys, LocalButton::Down); press(keys, LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->playing_as, "Playing as: Winner");
    press(keys, LocalButton::Down); press(keys, LocalButton::Down); press(keys, LocalButton::Down); press(keys, LocalButton::Confirm);
    press(guest, LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->player_labels[0], "Player 1");
    press(guest, LocalButton::Right); press(guest, LocalButton::Confirm); press(guest, LocalButton::Confirm);
    press(keys, LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->player_labels[1], "Winner");
    press(keys, LocalButton::Confirm); press(keys, LocalButton::Confirm);
    press(keys, LocalButton::Start); press(keys, LocalButton::Right); press(guest, LocalButton::Right);
    ASSERT_NO_FATAL_FAILURE(start_play(game, {keys, guest}));
    ASSERT_EQ(game.frame().map, arena::MapId::Open);
    for (int goal = 1; goal <= 3; ++goal) ASSERT_NO_FATAL_FAILURE(score_open_goal(game, goal));
    const auto rows = ProfileBook(file).ranked();
    ASSERT_EQ(rows.size(), 2u);
    const auto winner = std::ranges::find(rows, *id, &Profile::id);
    const auto other = std::ranges::find(rows, *other_id, &Profile::id);
    ASSERT_NE(winner, rows.end()); ASSERT_NE(other, rows.end());
    EXPECT_EQ(winner->wins, 1u); EXPECT_EQ(winner->losses, 0u);
    for (std::size_t i = 0; i < winner->by_character.size(); ++i)
        EXPECT_EQ(winner->by_character[i], i == static_cast<std::size_t>(Character::Layne) ? 1u : 0u);
    EXPECT_EQ(other->wins, 0u); EXPECT_EQ(other->losses, 0u);
}

TEST_F(ProfileResults, AbandonedMatchDoesNotCount)
{
    const auto file = dir / "profiles.json";
    ProfileBook book(file); ASSERT_TRUE(book.create("Alex"));
    {
        GameLayer game({}, AspectRatio::FourByThree, dir);
        ASSERT_NO_FATAL_FAILURE(start_named_open_match(game));
        ASSERT_NO_FATAL_FAILURE(score_open_goal(game, 1));
        game.on_input({keys, LocalButton::Start});
        game.on_input({keys, LocalButton::Back});
        game.on_input({keys, LocalButton::Confirm});
        ASSERT_TRUE(game.setup_frame());
        ASSERT_TRUE(game.setup_frame()->title);
    }
    const auto rows = ProfileBook(file).ranked();
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].wins, 0u); EXPECT_EQ(rows[0].losses, 0u);
}

TEST_F(ProfileResults, DestroyDuringFinalDissolveKeepsResult)
{
    const auto file = dir / "profiles.json";
    ProfileBook book(file); ASSERT_TRUE(book.create("Alex"));
    {
        GameLayer game({}, AspectRatio::FourByThree, dir);
        ASSERT_NO_FATAL_FAILURE(start_named_open_match(game));
        for (int goal = 1; goal <= 3; ++goal) ASSERT_NO_FATAL_FAILURE(score_open_goal(game, goal));
        EXPECT_EQ(game.frame().meters[1], 0);
        EXPECT_EQ(ProfileBook(file).ranked().at(0).wins, 1u);
    }
    const auto rows = ProfileBook(file).ranked();
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].wins, 1u); EXPECT_EQ(rows[0].losses, 0u);
}

TEST_F(ProfileResults, FailedWriteShowsNoticeWithoutRetry)
{
    const auto file = dir / "profiles.json";
    ProfileBook book(file); ASSERT_TRUE(book.create("Alex"));
    GameLayer game({}, AspectRatio::FourByThree, dir);
    ASSERT_NO_FATAL_FAILURE(start_named_open_match(game));
    for (int goal = 1; goal <= 2; ++goal) ASSERT_NO_FATAL_FAILURE(score_open_goal(game, goal));
    std::ifstream input(file, std::ios::binary);
    const std::string original{std::istreambuf_iterator<char>(input), {}};
    input.close();
    { std::ofstream changed(file, std::ios::binary | std::ios::app); changed << ' '; }
    ASSERT_NO_FATAL_FAILURE(score_open_goal(game, 3));
    { std::ofstream restore(file, std::ios::binary | std::ios::trunc); restore << original; }
    for (int i = 0; i < goal_sequence_ticks(true) + 60; ++i) { game.OnUpdate(1.f / 60); game.frame(); }
    EXPECT_EQ(ProfileBook(file).ranked().at(0).wins, 0u);
    game.on_input({keys, LocalButton::Back});
    ASSERT_TRUE(game.setup_frame());
    game.on_input({keys, LocalButton::Back});
    game.on_input({keys, LocalButton::Down});
    ASSERT_TRUE(game.setup_frame()->profiles);
    EXPECT_EQ(game.setup_frame()->profiles->message, "COULD NOT SAVE RESULT");
    const auto lines = profile_lines(*game.setup_frame()->profiles);
    EXPECT_TRUE(std::ranges::any_of(lines, [](const auto& line) { return line.text.find("COULD NOT SAVE RESULT") != std::string::npos; }));
}

TEST(ProfileFlow, GuestFastPathAndOwnerOnlyPicker)
{
    const auto dir = std::filesystem::temp_directory_path() / ("speedball-profiles-flow-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(std::filesystem::create_directory(dir));
    struct Cleanup { std::filesystem::path dir; ~Cleanup() { std::filesystem::remove_all(dir); } } cleanup{dir};
    GameLayer game({}, AspectRatio::FourByThree, dir);
    const auto press = [&](InputId input, LocalButton button) { game.on_input({input, button}); };
    press(keys, LocalButton::Start);
    press(keys, LocalButton::Confirm);
    EXPECT_EQ(game.setup_frame()->player_labels[0], "Player 1");
    press(keys, LocalButton::Down);
    ASSERT_TRUE(game.setup_frame()->profiles);
    press(pad(42), LocalButton::Confirm);
    EXPECT_EQ(game.setup_frame()->profiles->cursor, 0u);
    press(keys, LocalButton::Down);
    press(keys, LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->profiles->page, ProfilePage::Create);
    press(keys, LocalButton::Confirm);
    press(keys, LocalButton::Start);
    EXPECT_EQ(game.setup_frame()->player_labels[0], "A");
    EXPECT_FALSE(game.setup_frame()->profiles);
}

TEST(ProfileFlow, ReuseCancelDisconnectAndConflict)
{
    const auto dir = std::filesystem::temp_directory_path() / ("speedball-profile-reuse-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(std::filesystem::create_directory(dir));
    struct Cleanup { std::filesystem::path dir; ~Cleanup() { std::filesystem::remove_all(dir); } } cleanup{dir};
    GameLayer game({}, AspectRatio::FourByThree, dir);
    const auto press = [&](InputId id, LocalButton button) { game.on_input({id, button}); };
    press(keys, LocalButton::Start); press(keys, LocalButton::Confirm);
    press(keys, LocalButton::Down); press(keys, LocalButton::Down); press(keys, LocalButton::Confirm);
    press(keys, LocalButton::Start);
    EXPECT_FALSE(game.setup_frame()->profiles->message.empty());
    press(keys, LocalButton::Confirm); press(keys, LocalButton::Start);
    ASSERT_EQ(game.setup_frame()->player_labels[0], "A");
    press(pad(42), LocalButton::Confirm); press(pad(42), LocalButton::Down);
    press(pad(42), LocalButton::Down); press(pad(42), LocalButton::Down); press(pad(42), LocalButton::Confirm);
    ASSERT_TRUE(game.setup_frame()->profiles);
    EXPECT_FALSE(game.setup_frame()->profiles->message.empty());
    EXPECT_EQ(game.setup_frame()->player_labels[1], "Player 2");
    press(pad(42), LocalButton::Back);
    press(keys, LocalButton::Back);
    press(pad(42), LocalButton::Down); press(pad(42), LocalButton::Down); press(pad(42), LocalButton::Down); press(pad(42), LocalButton::Confirm);
    EXPECT_EQ(game.setup_frame()->player_labels[1], "A");
    press(pad(42), LocalButton::Down); press(pad(42), LocalButton::Confirm);
    EXPECT_EQ(game.setup_frame()->player_labels[1], "Player 2");
    press(pad(42), LocalButton::Down); press(pad(42), LocalButton::Down); press(pad(42), LocalButton::Confirm);
    press(pad(42), LocalButton::Back);
    EXPECT_EQ(game.setup_frame()->profiles->page, ProfilePage::Picker);
    press(pad(42), LocalButton::Confirm); press(pad(42), LocalButton::Confirm);
    press(pad(42), LocalButton::Disconnected);
    EXPECT_FALSE(game.setup_frame()->profiles);
    press(pad(42), LocalButton::Confirm);
    EXPECT_EQ(game.setup_frame()->player_labels[0], "Player 1");
    press(pad(42), LocalButton::Down);
    ASSERT_TRUE(game.setup_frame()->profiles);
    EXPECT_EQ(game.setup_frame()->profiles->rows.size(), 1u);
}

TEST(ProfileFlow, UnavailableBookStillAllowsGuest)
{
    const auto dir = std::filesystem::temp_directory_path() / ("speedball-profile-unavailable-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(std::filesystem::create_directory(dir));
    struct Cleanup { std::filesystem::path dir; ~Cleanup() { std::filesystem::remove_all(dir); } } cleanup{dir};
    std::ofstream(dir / "profiles.json") << "invalid";
    GameLayer game({}, AspectRatio::FourByThree, dir);
    const auto press = [&](LocalButton button) { game.on_input({keys, button}); };
    press(LocalButton::Power);
    ASSERT_TRUE(game.setup_frame()->profiles);
    EXPECT_EQ(game.setup_frame()->profiles->message, "PROFILE STORAGE UNAVAILABLE");
    auto lines = profile_lines(*game.setup_frame()->profiles);
    EXPECT_TRUE(std::ranges::any_of(lines, [](const auto& line) { return line.text.find("PROFILE STORAGE UNAVAILABLE") != std::string::npos; }));
    press(LocalButton::Back);
    press(LocalButton::Start); press(LocalButton::Confirm); press(LocalButton::Down);
    ASSERT_TRUE(game.setup_frame()->profiles);
    EXPECT_EQ(game.setup_frame()->profiles->message, "PROFILE STORAGE UNAVAILABLE");
    press(LocalButton::Down); press(LocalButton::Confirm); press(LocalButton::Confirm); press(LocalButton::Start);
    ASSERT_TRUE(game.setup_frame()->profiles);
    EXPECT_FALSE(game.setup_frame()->profiles->message.empty());
    press(LocalButton::Back); press(LocalButton::Up); press(LocalButton::Confirm);
    EXPECT_FALSE(game.setup_frame()->profiles);
    EXPECT_EQ(game.setup_frame()->player_labels[0], "Player 1");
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
