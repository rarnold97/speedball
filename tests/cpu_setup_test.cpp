#include "app/lobby.hpp"
#include "app/dlc_pack.hpp"

#include <gtest/gtest.h>

namespace speedball {
namespace {
constexpr InputId keys{InputKind::Keyboard, 0};
constexpr InputId arrows{InputKind::Keyboard, 1};
constexpr InputId pad(int id) { return {InputKind::Controller, id}; }

TEST(CpuSetup, EntryAndLocks)
{
    for (const auto p1 : {keys, pad(7)}) {
        LobbyState lobby;
        auto send = [&](InputId input, MenuAction action) { return handle_menu(lobby, input, action); };
        send(p1, MenuAction::Down);
        EXPECT_EQ(lobby.title_choice, TitleChoice::Cpu);
        send(p1, MenuAction::Confirm);
        ASSERT_TRUE(lobby.cpu_setup);
        auto& state = *lobby.cpu_setup;
        EXPECT_EQ(state.stage, CpuStage::Format);
        EXPECT_EQ(lobby.seats[0].input, p1);
        send(pad(9), MenuAction::Right);
        EXPECT_EQ(state.mode, Mode::OneVsOne);
        send(p1, MenuAction::Right);
        send(p1, MenuAction::Confirm);
        EXPECT_EQ(state.stage, CpuStage::Humans);
        EXPECT_EQ(lobby.seats[0].team, Side::Left);
        send(p1, MenuAction::Confirm);
        EXPECT_TRUE(lobby.seats[0].locked);
        EXPECT_FALSE(lobby.seats[1].locked);
        EXPECT_EQ(state.stage, CpuStage::Humans);
        send(p1, MenuAction::Confirm);
        EXPECT_FALSE(lobby.seats[1].input);
        EXPECT_FALSE(state.vacant[1]);
        const auto p2 = p1 == keys ? arrows : keys;
        send(p2, MenuAction::Confirm);
        EXPECT_EQ(lobby.seats[1].input, p2);
        EXPECT_FALSE(lobby.seats[1].locked);
        EXPECT_EQ(lobby.seats[1].team, Side::Left);
        send(pad(9), MenuAction::Confirm);
        EXPECT_FALSE(lobby.seats[2].input);
        send(p2, MenuAction::Confirm);
        EXPECT_EQ(state.stage, CpuStage::Rivals);
    }
}

TEST(CpuSetup, CpuTitleRequiresConfirmButLocalStartStillWorks)
{
    for (const auto p1 : {keys, pad(7)}) {
        LobbyState lobby;
        handle_menu(lobby, p1, MenuAction::Down);
        EXPECT_FALSE(handle_menu(lobby, p1, MenuAction::Start));
        EXPECT_TRUE(lobby.title);
        EXPECT_FALSE(lobby.cpu_setup);
        EXPECT_FALSE(lobby.seats[0].input);
        handle_menu(lobby, p1, MenuAction::Confirm);
        ASSERT_TRUE(lobby.cpu_setup);
        EXPECT_EQ(lobby.seats[0].input, p1);
    }
    LobbyState local;
    handle_menu(local, keys, MenuAction::Start);
    EXPECT_FALSE(local.title);
    EXPECT_FALSE(local.cpu_setup);
    EXPECT_FALSE(local.seats[0].input);
}

TEST(CpuSetup, ReverseLocksAllowDuplicateHumanCharacters)
{
    LobbyState lobby;
    auto send = [&](InputId id, MenuAction action) { return handle_menu(lobby, id, action); };
    send(keys, MenuAction::Down);
    send(keys, MenuAction::Confirm);
    send(keys, MenuAction::Right);
    send(keys, MenuAction::Confirm);
    send(arrows, MenuAction::Confirm);
    send(arrows, MenuAction::Confirm);
    EXPECT_TRUE(lobby.seats[1].locked);
    EXPECT_FALSE(lobby.seats[0].locked);
    EXPECT_EQ(lobby.cpu_setup->stage, CpuStage::Humans);
    EXPECT_EQ(lobby.seats[0].character, Character::Layne);
    EXPECT_EQ(lobby.seats[1].character, Character::Layne);
    EXPECT_FALSE(send(keys, MenuAction::Confirm));
    EXPECT_TRUE(lobby.seats[0].locked);
    EXPECT_EQ(lobby.cpu_setup->stage, CpuStage::Rivals);
}

TEST(CpuSetup, LockedP1BackUnlocksBeforeReturningToFormat)
{
    LobbyState lobby;
    auto send = [&](InputId id, MenuAction action) { return handle_menu(lobby, id, action); };
    send(keys, MenuAction::Down);
    send(keys, MenuAction::Confirm);
    send(keys, MenuAction::Right);
    send(keys, MenuAction::Confirm);
    send(keys, MenuAction::Confirm);
    ASSERT_TRUE(lobby.seats[0].locked);
    send(keys, MenuAction::Back);
    EXPECT_FALSE(lobby.seats[0].locked);
    EXPECT_EQ(lobby.cpu_setup->stage, CpuStage::Humans);
    send(keys, MenuAction::Back);
    EXPECT_EQ(lobby.cpu_setup->stage, CpuStage::Format);
}

TEST(CpuSetup, SoloLockAdvancesWithoutSecondHumanOrLineup)
{
    LobbyState lobby;
    auto send = [&](MenuAction action) { return handle_menu(lobby, keys, action); };
    send(MenuAction::Down);
    send(MenuAction::Confirm);
    send(MenuAction::Confirm);
    ASSERT_EQ(lobby.cpu_setup->stage, CpuStage::Humans);
    EXPECT_FALSE(send(MenuAction::Confirm));
    EXPECT_TRUE(lobby.seats[0].locked);
    EXPECT_FALSE(lobby.seats[1].input);
    EXPECT_FALSE(lobby.cpu_setup->vacant[1]);
    EXPECT_EQ(lobby.cpu_setup->stage, CpuStage::Rivals);
}

TEST(CpuSetup, LeavingCpuSetupResetsLocalRosterAndBioPages)
{
    DlcPack pack{};
    LobbyState lobby;
    auto send = [&](MenuAction action) { return handle_menu(lobby, keys, action, &pack); };
    send(MenuAction::Down);
    send(MenuAction::Confirm);
    send(MenuAction::Confirm);
    send(MenuAction::Right);
    send(MenuAction::Right);
    send(MenuAction::BioPage);
    ASSERT_EQ(lobby.roster_page, 1);
    ASSERT_EQ(lobby.bio_page, 1u);
    ASSERT_EQ(lobby.seats[0].character, Character::Fred);
    send(MenuAction::Back);
    ASSERT_EQ(lobby.cpu_setup->stage, CpuStage::Format);
    send(MenuAction::Back);
    ASSERT_TRUE(lobby.title);
    EXPECT_EQ(lobby.roster_page, 0);
    EXPECT_EQ(lobby.bio_page, 0u);
    send(MenuAction::Up);
    send(MenuAction::Start);
    send(MenuAction::Confirm);
    send(MenuAction::Confirm);
    EXPECT_EQ(lobby.seats[0].character, Character::Layne);
    EXPECT_EQ(lobby.roster_page, 0);
    EXPECT_EQ(lobby.bio_page, 0u);
}

TEST(CpuSetup, ReverseLockOrderNavigationAndBack)
{
    DlcPack pack{};
    LobbyState lobby;
    auto send = [&](InputId id, MenuAction action) { handle_menu(lobby, id, action, &pack); };
    send(keys, MenuAction::Down);
    send(keys, MenuAction::Confirm);
    send(keys, MenuAction::Right);
    send(keys, MenuAction::Confirm);
    send(arrows, MenuAction::Confirm);
    send(arrows, MenuAction::Confirm);
    EXPECT_TRUE(lobby.seats[1].locked);
    EXPECT_EQ(lobby.cpu_setup->stage, CpuStage::Humans);
    send(keys, MenuAction::Right);
    send(keys, MenuAction::Right);
    EXPECT_EQ(lobby.seats[0].character, Character::Fred);
    EXPECT_EQ(lobby.seats[1].character, Character::Layne);
    send(arrows, MenuAction::Right);
    EXPECT_EQ(lobby.seats[1].character, Character::Layne);
    send(arrows, MenuAction::Back);
    EXPECT_FALSE(lobby.seats[1].locked);
    send(keys, MenuAction::Back);
    EXPECT_EQ(lobby.cpu_setup->stage, CpuStage::Format);
    send(keys, MenuAction::Left);
    EXPECT_EQ(lobby.cpu_setup->mode, Mode::OneVsOne);
    EXPECT_FALSE(lobby.seats[1].input);
    send(keys, MenuAction::Back);
    EXPECT_TRUE(lobby.title);
    EXPECT_FALSE(lobby.cpu_setup);
    send(keys, MenuAction::Up);
    send(keys, MenuAction::Start);
    EXPECT_FALSE(lobby.cpu_setup);
    EXPECT_FALSE(lobby.title);
}

void enter_rivals(LobbyState& lobby, bool coop, const DlcPack* pack = nullptr)
{
    auto send = [&](InputId id, MenuAction action) { return handle_menu(lobby, id, action, pack); };
    send(keys, MenuAction::Down);
    send(keys, MenuAction::Confirm);
    if (coop) send(keys, MenuAction::Right);
    send(keys, MenuAction::Confirm);
    if (coop) send(arrows, MenuAction::Confirm);
    send(keys, MenuAction::Confirm);
    if (coop) send(arrows, MenuAction::Confirm);
}

TEST(CpuPicks, P1Only)
{
    LobbyState lobby;
    enter_rivals(lobby, true);
    ASSERT_EQ(lobby.cpu_setup->stage, CpuStage::Rivals);
    for (int pick = 0; pick < 2; ++pick) {
        const auto rivals = lobby.cpu_setup->rivals;
        for (auto id : {arrows, pad(9)})
            for (auto action : {MenuAction::Left, MenuAction::Right, MenuAction::Up, MenuAction::Down,
                                MenuAction::Confirm, MenuAction::Start, MenuAction::Back}) {
                EXPECT_FALSE(handle_menu(lobby, id, action));
                EXPECT_EQ(lobby.cpu_setup->stage, CpuStage::Rivals);
                EXPECT_EQ(lobby.cpu_setup->pick, pick);
                EXPECT_EQ(lobby.cpu_setup->rivals, rivals);
                EXPECT_TRUE(lobby.seats[0].locked);
                EXPECT_TRUE(lobby.seats[1].locked);
            }
        handle_menu(lobby, keys, MenuAction::Confirm);
    }
    EXPECT_EQ(lobby.cpu_setup->stage, CpuStage::Maps);
}

TEST(CpuPicks, BackAndDuplicates)
{
    for (bool dlc : {false, true}) {
        DlcPack pack{};
        const DlcPack* available = dlc ? &pack : nullptr;
        LobbyState lobby;
        enter_rivals(lobby, true, available);
        const std::vector<Character> expected = dlc
            ? std::vector{Character::Layne, Character::Fred, Character::Kurt, Character::Trent, Character::Scott, Character::Chester, Character::Chris, Character::Maynard}
            : std::vector{Character::Layne, Character::Kurt, Character::Scott, Character::Chris};
        for (auto character : expected) {
            EXPECT_EQ(lobby.cpu_setup->rivals[0], character);
            handle_menu(lobby, keys, MenuAction::Right, available);
        }
        EXPECT_EQ(lobby.cpu_setup->rivals[0], Character::Layne);
        handle_menu(lobby, keys, MenuAction::Confirm, available);
        handle_menu(lobby, keys, MenuAction::Right, available);
        const auto second = lobby.cpu_setup->rivals[1];
        handle_menu(lobby, keys, MenuAction::Back, available);
        EXPECT_EQ(lobby.cpu_setup->pick, 0);
        EXPECT_TRUE(lobby.seats[0].locked);
        EXPECT_TRUE(lobby.seats[1].locked);
        EXPECT_EQ(lobby.cpu_setup->rivals[1], second);
        handle_menu(lobby, keys, MenuAction::Confirm, available);
        handle_menu(lobby, keys, MenuAction::Left, available);
        handle_menu(lobby, keys, MenuAction::Confirm, available);
        EXPECT_EQ(lobby.cpu_setup->rivals[0], Character::Layne);
        EXPECT_EQ(lobby.cpu_setup->rivals[1], Character::Layne);
        EXPECT_EQ(lobby.cpu_setup->stage, CpuStage::Maps);
    }
}

TEST(CpuMaps, HumansOnly)
{
    for (int map = 0; map < arena::map_count; ++map) {
        LobbyState lobby;
        enter_rivals(lobby, false);
        handle_menu(lobby, keys, MenuAction::Confirm);
        ASSERT_EQ(lobby.cpu_setup->stage, CpuStage::Maps);
        EXPECT_FALSE(lobby.voting);
        EXPECT_FALSE(lobby.winner);
        for (int i = 0; i < map; ++i) handle_menu(lobby, keys, MenuAction::Right);
        auto result = handle_menu(lobby, keys, MenuAction::Confirm);
        ASSERT_TRUE(result);
        EXPECT_EQ(result->map, static_cast<arena::MapId>(map));
        EXPECT_EQ(result->mode, Mode::OneVsOne);
        EXPECT_FALSE(result->seats[0].cpu);
        EXPECT_TRUE(result->seats[1].cpu);
    }
    for (bool split : {false, true}) {
        LobbyState lobby;
        enter_rivals(lobby, true);
        handle_menu(lobby, keys, MenuAction::Confirm);
        handle_menu(lobby, keys, MenuAction::Confirm);
        ASSERT_EQ(lobby.cpu_setup->stage, CpuStage::Maps);
        EXPECT_TRUE(lobby.voting);
        handle_menu(lobby, keys, MenuAction::Right);
        EXPECT_FALSE(handle_menu(lobby, keys, MenuAction::Confirm));
        EXPECT_FALSE(lobby.winner);
        handle_menu(lobby, keys, MenuAction::Back);
        EXPECT_FALSE(lobby.seats[0].vote_locked);
        EXPECT_FALSE(handle_menu(lobby, keys, MenuAction::Confirm));
        if (!split) handle_menu(lobby, arrows, MenuAction::Right);
        auto result = handle_menu(lobby, arrows, MenuAction::Confirm);
        ASSERT_TRUE(result);
        EXPECT_EQ(result->mode, Mode::TwoVsTwo);
        EXPECT_TRUE(result->map == static_cast<arena::MapId>(1) || (split && result->map == static_cast<arena::MapId>(0)));
        for (int i = 0; i < 4; ++i) {
            EXPECT_EQ(result->seats[i].cpu, i >= 2);
            EXPECT_EQ(result->seats[i].team, i < 2 ? Side::Left : Side::Right);
            EXPECT_EQ(result->seats[i].player, i + 1);
            EXPECT_EQ(result->seats[i].character, Character::Layne);
        }
        EXPECT_FALSE(handle_menu(lobby, keys, MenuAction::Back));
        EXPECT_EQ(lobby.cpu_setup->stage, CpuStage::Maps);
    }
}

TEST(CpuMaps, BackReturnsToPriorStage)
{
    LobbyState lobby;
    enter_rivals(lobby, true);
    handle_menu(lobby, keys, MenuAction::Back);
    EXPECT_EQ(lobby.cpu_setup->stage, CpuStage::Humans);
    EXPECT_TRUE(lobby.seats[0].locked);
    handle_menu(lobby, keys, MenuAction::Back);
    handle_menu(lobby, keys, MenuAction::Confirm);
    ASSERT_EQ(lobby.cpu_setup->stage, CpuStage::Rivals);
    handle_menu(lobby, keys, MenuAction::Confirm);
    handle_menu(lobby, keys, MenuAction::Confirm);
    handle_menu(lobby, arrows, MenuAction::Confirm);
    handle_menu(lobby, keys, MenuAction::Back);
    EXPECT_EQ(lobby.cpu_setup->stage, CpuStage::Rivals);
    EXPECT_EQ(lobby.cpu_setup->pick, 1);
    EXPECT_FALSE(lobby.seats[1].vote_locked);
}


TEST(CpuMaps, DisconnectDuringRevealRemovesHuman)
{
    LobbyState lobby;
    enter_rivals(lobby, true);
    handle_menu(lobby, keys, MenuAction::Confirm);
    handle_menu(lobby, keys, MenuAction::Confirm);
    handle_menu(lobby, keys, MenuAction::Confirm);
    ASSERT_TRUE(handle_menu(lobby, arrows, MenuAction::Confirm));
    ASSERT_TRUE(lobby.winner);
    handle_menu(lobby, arrows, MenuAction::Disconnected);
    EXPECT_FALSE(lobby.seats[1].input);
    EXPECT_FALSE(lobby.winner);
}

}
}

#include "app/game_layer.hpp"

TEST(CpuView, SoloTitleToCountdownAndBackRetention)
{
    using namespace speedball;
    const InputId p1{InputKind::Keyboard, 0};
    GameLayer game;
    auto press = [&](LocalButton button) { game.on_input({p1, button}); };
    press(LocalButton::Down);
    press(LocalButton::Confirm);
    press(LocalButton::Confirm);
    press(LocalButton::Right);
    press(LocalButton::Confirm);
    press(LocalButton::Down);
    press(LocalButton::Confirm);
    ASSERT_TRUE(game.setup_frame());
    EXPECT_FALSE(game.setup_frame()->voting);
    press(LocalButton::Right);
    press(LocalButton::Back);
    press(LocalButton::Confirm);
    ASSERT_TRUE(game.setup_frame());
    EXPECT_EQ(game.setup_frame()->solo_map, static_cast<arena::MapId>(1));
    press(LocalButton::Confirm);
    EXPECT_FALSE(game.setup_frame());
    EXPECT_TRUE(game.frame().kickoff_countdown);
    EXPECT_EQ(game.frame().seat_count, 2);
    EXPECT_EQ(game.frame().seats[0].character, static_cast<std::size_t>(Character::Scott));
    EXPECT_EQ(game.frame().seats[1].character, static_cast<std::size_t>(Character::Kurt));
    EXPECT_FALSE(game.frame().seats[0].right_team);
    EXPECT_TRUE(game.frame().seats[1].right_team);
}

TEST(CpuView, CoopDistinctLineupAndReveal)
{
    using namespace speedball;
    const InputId p1{InputKind::Keyboard, 0}, p2{InputKind::Keyboard, 1};
    GameLayer game;
    auto press = [&](InputId id, LocalButton b) { game.on_input({id, b}); };
    press(p1, LocalButton::Down); press(p1, LocalButton::Confirm);
    press(p1, LocalButton::Right); press(p1, LocalButton::Confirm);
    press(p1, LocalButton::Right); press(p1, LocalButton::Confirm);
    press(p2, LocalButton::Confirm); press(p2, LocalButton::Down); press(p2, LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->cpu_setup->stage, CpuStage::Rivals);
    press(p1, LocalButton::Down); press(p1, LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->cpu_setup->pick, 1);
    EXPECT_EQ(game.setup_frame()->cpu_setup->rivals[0], Character::Kurt);
    press(p1, LocalButton::Down); press(p1, LocalButton::Down); press(p1, LocalButton::Down); press(p1, LocalButton::Confirm);
    ASSERT_TRUE(game.setup_frame()->voting);
    ASSERT_EQ(game.setup_frame()->votes.size(), 2u);
    EXPECT_EQ(game.setup_frame()->votes[0].player, 1);
    EXPECT_EQ(game.setup_frame()->votes[1].player, 2);
    press(p1, LocalButton::Confirm); press(p2, LocalButton::Confirm);
    ASSERT_TRUE(game.setup_frame()->winner);
    game.OnUpdate(.5f); EXPECT_TRUE(game.setup_frame());
    game.OnUpdate(.5f); EXPECT_FALSE(game.setup_frame());
    const auto frame = game.frame();
    ASSERT_TRUE(frame.kickoff_countdown);
    ASSERT_EQ(frame.seat_count, 4);
    EXPECT_EQ(frame.seats[0].character, static_cast<std::size_t>(Character::Scott));
    EXPECT_EQ(frame.seats[1].character, static_cast<std::size_t>(Character::Kurt));
    EXPECT_EQ(frame.seats[2].character, static_cast<std::size_t>(Character::Kurt));
    EXPECT_EQ(frame.seats[3].character, static_cast<std::size_t>(Character::Chris));
    EXPECT_FALSE(frame.seats[0].right_team); EXPECT_FALSE(frame.seats[1].right_team);
    EXPECT_TRUE(frame.seats[2].right_team); EXPECT_TRUE(frame.seats[3].right_team);
}

TEST(CpuView, HumanIdentitiesRemainVisibleAcrossPagesAndRivalSelection)
{
    using namespace speedball;
    const auto pack = discover_dlc(std::filesystem::path(SPEEDBALL_TEST_DLC_PACK).parent_path().parent_path(), {});
    ASSERT_TRUE(pack);
    GameLayer game({}, AspectRatio::FourByThree, {}, &*pack);
    const InputId p1{InputKind::Keyboard, 0}, p2{InputKind::Keyboard, 1};
    auto press = [&](InputId id, LocalButton b) { game.on_input({id, b}); };
    press(p1, LocalButton::Down); press(p1, LocalButton::Confirm);
    press(p1, LocalButton::Right); press(p1, LocalButton::Confirm);
    press(p1, LocalButton::Right); press(p1, LocalButton::Confirm); // Scott
    press(p2, LocalButton::Confirm); press(p2, LocalButton::Right); press(p2, LocalButton::Right); // Fred
    auto frame = game.setup_frame();
    ASSERT_TRUE(frame);
    ASSERT_EQ(frame->roster_page, 1);
    EXPECT_NE(frame->seat_status[0].find("Scott"), std::string::npos);
    EXPECT_NE(frame->seat_status[1].find("Fred"), std::string::npos);
    press(p2, LocalButton::Left); // Scott, return to base page
    frame = game.setup_frame();
    ASSERT_EQ(frame->roster_page, 0);
    EXPECT_NE(frame->seat_status[0].find("Scott"), std::string::npos);
    EXPECT_NE(frame->seat_status[1].find("Scott"), std::string::npos);
    press(p2, LocalButton::Right); // Fred again
    press(p2, LocalButton::Confirm);
    frame = game.setup_frame();
    ASSERT_EQ(frame->cpu_setup->stage, CpuStage::Rivals);
    EXPECT_NE(frame->seat_status[0].find("Scott"), std::string::npos);
    EXPECT_NE(frame->seat_status[1].find("Fred"), std::string::npos);
}

#include <fstream>
#include <random>

TEST(CpuView, TitleToCountdownWithAcceptedNullAndRejectedPacks)
{
    using namespace speedball;
    namespace fs = std::filesystem;
    const fs::path source{SPEEDBALL_TEST_DLC_PACK};
    const auto accepted = discover_dlc(source.parent_path().parent_path(), {});
    ASSERT_TRUE(accepted);
    const auto temp = fs::temp_directory_path() / ("speedball-cpu-view-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(fs::create_directory(temp));
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ec; fs::remove_all(path, ec); } } cleanup{temp};
    ASSERT_TRUE(fs::create_directory(temp / "dlc"));
    fs::copy(source, temp / "dlc/character-pack-01", fs::copy_options::recursive);
    ASSERT_TRUE(discover_dlc(temp, std::nullopt));
    std::ofstream(temp / "dlc/character-pack-01/dialogue/fred.json") << R"({"quips":[],"deathQuotes":["ok"]})";
    const auto rejected = discover_dlc(temp, std::nullopt);
    ASSERT_FALSE(rejected);
    const std::array<const DlcPack*, 3> packs{&*accepted, nullptr, rejected ? &*rejected : nullptr};
    for (int variant = 0; variant < 3; ++variant) {
        for (bool coop : {false, true}) for (int map = 0; map < (coop ? 1 : arena::map_count); ++map) {
            SCOPED_TRACE(::testing::Message() << "pack=" << variant << " coop=" << coop << " map=" << map);
            GameLayer game({}, AspectRatio::FourByThree, {}, packs[variant]);
            const InputId p1{InputKind::Keyboard, 0}, p2{InputKind::Keyboard, 1};
            auto press = [&](InputId id, LocalButton b) { game.on_input({id, b}); };
            ASSERT_TRUE(game.setup_frame()->title);
            press(p1, LocalButton::Down);
            EXPECT_EQ(game.setup_frame()->title_choice, TitleChoice::Cpu);
            press(p1, LocalButton::Confirm);
            ASSERT_EQ(game.setup_frame()->cpu_setup->stage, CpuStage::Format);
            if (coop) press(p1, LocalButton::Right);
            press(p1, LocalButton::Confirm);
            press(p1, LocalButton::Right); press(p1, LocalButton::Confirm); // Scott
            if (coop) {
                press(p2, LocalButton::Confirm);
                press(p2, LocalButton::Right); press(p2, LocalButton::Down); press(p2, LocalButton::Confirm); // Chris
            }
            auto frame = game.setup_frame();
            ASSERT_EQ(frame->cpu_setup->stage, CpuStage::Rivals);
            ASSERT_EQ(frame->rivals.size(), variant == 0 ? 8u : 4u);
            const auto kurt_rank = variant == 0 ? 2u : 1u;
            EXPECT_EQ(frame->rivals[kurt_rank].character, Character::Kurt);
            if (variant != 0) {
                EXPECT_EQ(frame->rivals[0].character, Character::Layne);
                EXPECT_EQ(frame->rivals[2].character, Character::Scott);
                EXPECT_EQ(frame->rivals[3].character, Character::Chris);
            }
            const auto chosen_rank = variant == 0 && !coop ? 1u : kurt_rank;
            for (unsigned i = 0; i < chosen_rank; ++i) press(p1, LocalButton::Down);
            EXPECT_EQ(game.setup_frame()->cpu_setup->rivals[0], variant == 0 && !coop ? Character::Fred : Character::Kurt);
            press(p1, LocalButton::Confirm);
            if (coop) {
                ASSERT_EQ(game.setup_frame()->cpu_setup->pick, 1);
                EXPECT_EQ(game.setup_frame()->cpu_setup->rivals[0], Character::Kurt);
                for (int i = 0; i < (variant == 0 ? 1 : 3); ++i) press(p1, LocalButton::Down);
                press(p1, LocalButton::Confirm);
                frame = game.setup_frame();
                ASSERT_TRUE(frame->voting);
                ASSERT_EQ(frame->votes.size(), 2u);
                EXPECT_EQ(frame->votes[0].player, 1);
                EXPECT_EQ(frame->votes[1].player, 2);
                if (variant==0) { press(p1, LocalButton::Right); press(p2, LocalButton::Right); }
                press(p1, LocalButton::Confirm); press(p2, LocalButton::Confirm);
                ASSERT_TRUE(game.setup_frame()->winner);
                game.OnUpdate(.5f);
                ASSERT_TRUE(game.setup_frame());
                game.OnUpdate(.5f);
            } else {
                EXPECT_FALSE(game.setup_frame()->voting);
                EXPECT_TRUE(game.setup_frame()->votes.empty());
                EXPECT_FALSE(game.setup_frame()->winner);
                for (int i = 0; i < map; ++i) press(p1, LocalButton::Right);
                press(p1, LocalButton::Confirm);
            }
            EXPECT_FALSE(game.setup_frame());
            const auto arena = game.frame();
            ASSERT_TRUE(arena.kickoff_countdown);
            EXPECT_EQ(arena.map, static_cast<arena::MapId>(coop && variant==0 ? 1 : map));
            ASSERT_EQ(arena.seat_count, coop ? 4 : 2);
            EXPECT_EQ(arena.seats[0].character, static_cast<std::size_t>(Character::Scott));
            EXPECT_FALSE(arena.seats[0].right_team);
            if (coop) {
                EXPECT_EQ(arena.seats[1].character, static_cast<std::size_t>(Character::Chris));
                EXPECT_FALSE(arena.seats[1].right_team);
                EXPECT_EQ(arena.seats[3].character, static_cast<std::size_t>(variant == 0 ? Character::Fred : Character::Chris));
                EXPECT_TRUE(arena.seats[3].right_team);
            }
            const int rival = coop ? 2 : 1;
            EXPECT_EQ(arena.seats[rival].character, static_cast<std::size_t>(variant == 0 && !coop ? Character::Fred : Character::Kurt));
            EXPECT_TRUE(arena.seats[rival].right_team);
            if (coop && variant==0) {
                ASSERT_EQ(arena.map,arena::MapId::Open);
                ASSERT_EQ(arena.seats[2].character,static_cast<std::size_t>(Character::Kurt));
                ASSERT_EQ(arena.seats[3].character,static_cast<std::size_t>(Character::Fred));
                game.OnUpdate(3.f);
                ASSERT_FALSE(game.frame().kickoff_countdown);
                bool moved_kurt=false, moved_fred=false, over=false;
                for (int round=0;round<5 && !over;++round) {
                    SCOPED_TRACE(round);
                    const auto before=game.frame().meters;
                    press(p1,LocalButton::Right);
                    for (int tick=0;tick<10000 && game.frame().meters==before;++tick) {
                        if (tick==67) { press(p1,LocalButton::Up); game.on_input({p1,LocalButton::Up,false}); }
                        if (tick==170) game.on_input({p1,LocalButton::Right,false});
                        const auto previous=game.frame();
                        game.OnUpdate(1.f/60.f);
                        const auto current=game.frame();
                        moved_kurt |= std::abs(current.seats[2].x-previous.seats[2].x)>.001f;
                        moved_fred |= std::abs(current.seats[3].x-previous.seats[3].x)>.001f;
                        if (current.meters!=before) {
                            const int left=before[0]-current.meters[0], right=before[1]-current.meters[1];
                            EXPECT_TRUE((left==1 && right==0) || (left==0 && right==1));
                            EXPECT_EQ(current.defending_right,right==1);
                            EXPECT_GT(current.dissolve,0.f);
                        }
                    }
                    game.on_input({p1,LocalButton::Right,false});
                    ASSERT_NE(game.frame().meters,before) << "no goal within budget";
                    for (int tick=0;tick<1200;++tick) {
                        if (game.frame().banner.find("CONFIRM REMATCH")!=std::string::npos) { over=true; break; }
                        if (game.frame().kickoff_countdown) break;
                        game.OnUpdate(1.f/60.f);
                    }
                    if (!over) { ASSERT_TRUE(game.frame().kickoff_countdown); game.OnUpdate(3.f); }
                }
                ASSERT_TRUE(over);
                EXPECT_TRUE(moved_kurt);
                EXPECT_TRUE(moved_fred);
                EXPECT_EQ(std::min(game.frame().meters[0],game.frame().meters[1]),0);
                press(p1,LocalButton::Confirm);
                ASSERT_TRUE(game.frame().kickoff_countdown);
                EXPECT_EQ(game.frame().meters,(std::array{3,3}));
                EXPECT_EQ(game.frame().map,arena.map);
                ASSERT_EQ(game.frame().seat_count,4);
                for (int seat=0;seat<4;++seat) {
                    EXPECT_EQ(game.frame().seats[seat].character,arena.seats[seat].character);
                    EXPECT_EQ(game.frame().seats[seat].right_team,arena.seats[seat].right_team);
                    EXPECT_EQ(game.frame().seats[seat].player_number,arena.seats[seat].player_number);
                }
                game.OnUpdate(3.f);
                ASSERT_FALSE(game.frame().kickoff_countdown);
                const auto rematch=game.frame();
                for (int tick=0;tick<120;++tick) game.OnUpdate(1.f/60.f);
                EXPECT_NE(game.frame().seats[2].x,rematch.seats[2].x);
                EXPECT_NE(game.frame().seats[3].x,rematch.seats[3].x);
            }
            if (!coop && map==1) {
                game.OnUpdate(0.f); game.OnUpdate(3.f);
                ASSERT_FALSE(game.frame().kickoff_countdown);
                bool over=false;
                for (int round=0;round<5 && !over;++round) {
                    const auto before=game.frame().meters;
                    press(p1,LocalButton::Right);
                    for (int tick=0;tick<10000 && game.frame().meters==before;++tick) {
                        if (tick==67) { press(p1,LocalButton::Up); game.on_input({p1,LocalButton::Up,false}); }
                        if (tick==170) game.on_input({p1,LocalButton::Right,false});
                        game.OnUpdate(1.f/60.f);
                    }
                    game.on_input({p1,LocalButton::Right,false});
                    ASSERT_NE(game.frame().meters,before) << "pack=" << variant << " round=" << round;
                    for (int tick=0;tick<1200;++tick) {
                        if (game.frame().banner.find("CONFIRM REMATCH")!=std::string::npos) { over=true; break; }
                        if (game.frame().kickoff_countdown) break;
                        game.OnUpdate(1.f/60.f);
                    }
                    if (!over) { ASSERT_TRUE(game.frame().kickoff_countdown); game.OnUpdate(3.f); }
                }
                ASSERT_TRUE(over) << "pack=" << variant;
                press(p1,LocalButton::Confirm);
                ASSERT_TRUE(game.frame().kickoff_countdown);
                EXPECT_EQ(game.frame().meters,(std::array{3,3}));
                EXPECT_EQ(game.frame().map,arena.map);
                EXPECT_EQ(game.frame().seats[0].character,arena.seats[0].character);
                EXPECT_EQ(game.frame().seats[1].character,arena.seats[1].character);
                game.OnUpdate(3.f);
                EXPECT_FALSE(game.frame().kickoff_countdown);
                const float cpu_x=game.frame().seats[1].x;
                for (int tick=0;tick<120;++tick) game.OnUpdate(1.f/60.f);
                EXPECT_NE(game.frame().seats[1].x,cpu_x);
            }
        }
    }
}

TEST(CpuSetup, SwitchingToSoloClearsUnusedVacancy)
{
    using namespace speedball;
    const InputId p1{InputKind::Keyboard, 0};
    LobbyState lobby;
    auto send = [&](InputId id, MenuAction action) { handle_menu(lobby, id, action); };
    send(p1, MenuAction::Down); send(p1, MenuAction::Confirm);
    send(p1, MenuAction::Right);
    ASSERT_EQ(lobby.cpu_setup->stage, CpuStage::Format);
    EXPECT_FALSE(lobby.cpu_setup->vacant[1]);
    send(p1, MenuAction::Left);
    EXPECT_EQ(lobby.cpu_setup->mode, Mode::OneVsOne);
    EXPECT_FALSE(lobby.cpu_setup->vacant[1]);
    EXPECT_EQ(make_setup_frame(lobby).missing_player, 0);
    lobby.cpu_setup->vacant[1] = true; // A stale inactive slot must never generate a prompt.
    EXPECT_EQ(make_setup_frame(lobby).missing_player, 0);
    lobby.cpu_setup->vacant[0] = true;
    EXPECT_EQ(make_setup_frame(lobby).missing_player, 1);
}

TEST(CpuView, SoloCountdownIgnoresFrameDeltaBeforeMapConfirm)
{
    using namespace speedball;
    GameLayer game;
    const InputId p1{InputKind::Keyboard, 0};
    auto press = [&](LocalButton button) { game.on_input({p1, button}); };
    press(LocalButton::Down); press(LocalButton::Confirm); press(LocalButton::Confirm);
    press(LocalButton::Confirm); press(LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->cpu_setup->stage, CpuStage::Maps);
    press(LocalButton::Confirm);
    ASSERT_FALSE(game.setup_frame());
    game.OnUpdate(10.f); // Frame interval includes time before map confirmation.
    EXPECT_TRUE(game.frame().kickoff_countdown);
    EXPECT_EQ(game.frame().banner, "3");
    game.OnUpdate(1.f);
    EXPECT_EQ(game.frame().banner, "2");
    game.OnUpdate(2.f);
    EXPECT_FALSE(game.frame().kickoff_countdown);
}

TEST(CpuClock, GameLayerRivalMovesAfterCountdown)
{
    using namespace speedball;
    GameLayer game;
    const InputId p1{InputKind::Keyboard, 0};
    auto press = [&](LocalButton b) { game.on_input({p1, b}); };
    press(LocalButton::Down); press(LocalButton::Confirm); press(LocalButton::Confirm);
    press(LocalButton::Confirm); press(LocalButton::Confirm); press(LocalButton::Confirm);
    ASSERT_FALSE(game.setup_frame());
    const auto initial = game.frame().seats[1];
    game.OnUpdate(0.f); game.OnUpdate(2.f);
    EXPECT_FLOAT_EQ(game.frame().seats[1].x, initial.x);
    EXPECT_FLOAT_EQ(game.frame().seats[1].y, initial.y);
    game.OnUpdate(1.f); game.OnUpdate(0.f);
    EXPECT_FLOAT_EQ(game.frame().seats[1].x, initial.x);
    EXPECT_FLOAT_EQ(game.frame().seats[1].y, initial.y);
    const float start = game.frame().seats[1].x;
    for (int i = 0; i < 120; ++i) game.OnUpdate(1.f / 60.f);
    EXPECT_NE(game.frame().seats[1].x, start);
}

TEST(CpuOwner, ReclaimDuringRivalPickDoesNotAdvance)
{
    using namespace speedball;
    GameLayer game;
    const InputId p1{InputKind::Keyboard, 0}, replacement{InputKind::Controller, 17};
    auto send = [&](InputId id, LocalButton button) { game.on_input({id, button}); };
    send(p1, LocalButton::Down); send(p1, LocalButton::Confirm);
    send(p1, LocalButton::Confirm); send(p1, LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->cpu_setup->stage, CpuStage::Rivals);
    const auto before = *game.setup_frame()->cpu_setup;
    send(p1, LocalButton::Disconnected);
    ASSERT_EQ(game.setup_frame()->missing_player, 1);
    send(replacement, LocalButton::ControllerConnected);
    send(replacement, LocalButton::Confirm);
    const auto reclaimed = *game.setup_frame()->cpu_setup;
    EXPECT_EQ(game.setup_frame()->missing_player, 0);
    EXPECT_EQ(reclaimed.stage, before.stage);
    EXPECT_EQ(reclaimed.pick, before.pick);
    send(p1, LocalButton::Confirm);
    EXPECT_EQ(game.setup_frame()->cpu_setup->stage, before.stage);
    game.on_input({replacement, LocalButton::Confirm, false});
    send(replacement, LocalButton::Confirm);
    EXPECT_EQ(game.setup_frame()->cpu_setup->stage, CpuStage::Maps);
}

TEST(CpuOwner, TwoVacanciesFreezeRevealAndReclaimInOrder)
{
    using namespace speedball;
    GameLayer game;
    const InputId p1{InputKind::Keyboard, 0}, p2{InputKind::Keyboard, 1};
    const InputId a{InputKind::Controller, 7}, b{InputKind::Controller, 8};
    auto send = [&](InputId id, LocalButton button, bool down = true) { game.on_input({id, button, down}); };
    send(p1, LocalButton::Down); send(p1, LocalButton::Confirm); send(p1, LocalButton::Right);
    send(p1, LocalButton::Confirm); send(p1, LocalButton::Confirm);
    send(p2, LocalButton::Confirm); send(p2, LocalButton::Confirm);
    send(p1, LocalButton::Confirm); send(p1, LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->cpu_setup->stage, CpuStage::Maps);
    send(p1, LocalButton::Confirm); send(p2, LocalButton::Confirm);
    ASSERT_TRUE(game.setup_frame()->winner);
    send(p2, LocalButton::Disconnected); send(p1, LocalButton::Disconnected);
    ASSERT_EQ(game.setup_frame()->missing_player, 1);
    EXPECT_FALSE(game.setup_frame()->winner);
    game.OnUpdate(2.f);
    ASSERT_TRUE(game.setup_frame());
    send(a, LocalButton::ControllerConnected); send(b, LocalButton::ControllerConnected);
    send(a, LocalButton::Confirm);
    EXPECT_EQ(game.setup_frame()->missing_player, 2);
    send(a, LocalButton::Confirm, false);
    send(a, LocalButton::Confirm); // seated P1 cannot claim P2
    EXPECT_EQ(game.setup_frame()->missing_player, 2);
    send(b, LocalButton::Confirm);
    EXPECT_EQ(game.setup_frame()->missing_player, 0);
    send(b, LocalButton::Confirm, false);
    send(a, LocalButton::Confirm);
    EXPECT_FALSE(game.setup_frame()->winner);
    send(b, LocalButton::Confirm);
    EXPECT_TRUE(game.setup_frame()->winner);
}

TEST(CpuOwner, OutsidersCannotPauseOrOpenSettings)
{
    using namespace speedball;
    GameLayer game;
    const InputId p1{InputKind::Keyboard, 0}, outsider{InputKind::Controller, 9};
    const InputId global{InputKind::Keyboard, -1};
    auto send = [&](InputId id, LocalButton b) { game.on_input({id,b}); };
    send(p1, LocalButton::Down); send(p1, LocalButton::Confirm); send(p1, LocalButton::Confirm);
    send(p1, LocalButton::Confirm); send(p1, LocalButton::Confirm); send(p1, LocalButton::Confirm);
    ASSERT_FALSE(game.setup_frame());
    game.OnUpdate(0.f); game.OnUpdate(3.f);
    send(outsider, LocalButton::Pause);
    EXPECT_FALSE(game.frame().banner.starts_with("PAUSED"));
    send(global, LocalButton::Pause);
    ASSERT_TRUE(game.frame().banner.starts_with("PAUSED"));
    send(outsider, LocalButton::ControllerSettings);
    EXPECT_FALSE(game.controller_settings_frame());
    send(global, LocalButton::ControllerSettings);
    ASSERT_TRUE(game.controller_settings_frame());
    send(p1, LocalButton::Disconnected);
    EXPECT_FALSE(game.controller_settings_frame());
    EXPECT_TRUE(game.frame().banner.starts_with("P1 DISCONNECTED"));
}

TEST(CpuOwner, UnknownControllerCannotClaim)
{
    using namespace speedball;
    GameLayer game;
    const InputId p1{InputKind::Keyboard, 0}, unknown{InputKind::Controller, 99};
    auto send = [&](InputId id, LocalButton b) { game.on_input({id,b}); };
    send(p1, LocalButton::Down); send(p1, LocalButton::Confirm);
    send(p1, LocalButton::Disconnected);
    send(unknown, LocalButton::Confirm);
    EXPECT_EQ(game.setup_frame()->missing_player, 1);
    send(unknown, LocalButton::ControllerConnected);
    send(unknown, LocalButton::Confirm);
    EXPECT_EQ(game.setup_frame()->missing_player, 0);
}

TEST(CpuOwner, ReclaimPreservesEachSetupPhaseAndP1Authority)
{
    using namespace speedball;
    const InputId p1{InputKind::Keyboard, 0}, p2{InputKind::Keyboard, 1};
    const InputId replacement{InputKind::Controller, 41};
    for (int phase = 0; phase < 4; ++phase) {
        for (int removed = 0; removed < 2; ++removed) {
            if (phase == 0 && removed == 1) continue;
            SCOPED_TRACE(phase);
            SCOPED_TRACE(removed);
            GameLayer game;
            auto send = [&](InputId id, LocalButton b, bool pressed = true) { game.on_input({id,b,pressed}); };
            send(replacement, LocalButton::ControllerConnected);
            send(p1, LocalButton::Down); send(p1, LocalButton::Confirm); send(p1, LocalButton::Right);
            if (phase >= 1) {
                send(p1, LocalButton::Confirm);
                send(p2, LocalButton::Confirm);
            }
            if (phase >= 2) {
                send(p1, LocalButton::Confirm); send(p2, LocalButton::Confirm);
            }
            if (phase >= 3) send(p1, LocalButton::Confirm);
            const auto before = *game.setup_frame()->cpu_setup;
            send(removed == 0 ? p1 : p2, LocalButton::Disconnected);
            ASSERT_EQ(game.setup_frame()->missing_player, removed + 1);
            send(replacement, LocalButton::Confirm);
            ASSERT_EQ(game.setup_frame()->missing_player, 0);
            EXPECT_EQ(game.setup_frame()->cpu_setup->stage, before.stage);
            EXPECT_EQ(game.setup_frame()->cpu_setup->pick, before.pick);
            send(replacement, LocalButton::Confirm, false);
            if (phase >= 2) {
                const InputId not_p1 = removed == 0 ? p2 : replacement;
                send(not_p1, LocalButton::Confirm);
                EXPECT_EQ(game.setup_frame()->cpu_setup->stage, before.stage);
                EXPECT_EQ(game.setup_frame()->cpu_setup->pick, before.pick);
                const InputId owner = removed == 0 ? replacement : p1;
                send(owner, LocalButton::Confirm);
                if (phase == 2) EXPECT_EQ(game.setup_frame()->cpu_setup->pick, 1);
                else EXPECT_EQ(game.setup_frame()->cpu_setup->stage, CpuStage::Maps);
            }
        }
    }
}

TEST(CpuOwner, CountdownClaimRequiresExplicitResume)
{
    using namespace speedball;
    const InputId p1{InputKind::Keyboard,0}, p2{InputKind::Keyboard,1};
    GameLayer game;
    auto send = [&](InputId id, LocalButton b, bool pressed = true) { game.on_input({id,b,pressed}); };
    send(p1, LocalButton::Down); send(p1, LocalButton::Confirm); send(p1, LocalButton::Confirm);
    send(p1, LocalButton::Confirm); send(p1, LocalButton::Confirm); send(p1, LocalButton::Confirm);
    ASSERT_TRUE(game.frame().kickoff_countdown);
    game.OnUpdate(0.f); game.OnUpdate(1.f);
    ASSERT_EQ(game.frame().banner, "2");
    send(p1, LocalButton::Disconnected);
    game.OnUpdate(5.f);
    send(p2, LocalButton::Confirm);
    ASSERT_TRUE(game.frame().banner.starts_with("PAUSED"));
    game.OnUpdate(5.f);
    send(p2, LocalButton::Confirm, false);
    send(p2, LocalButton::Start);
    EXPECT_EQ(game.frame().banner, "2");
    game.OnUpdate(1.f);
    EXPECT_EQ(game.frame().banner, "1");
}

TEST(CpuOwner, SimultaneousClaimButtonsRemainConsumedUntilBothReleased)
{
    using namespace speedball;
    GameLayer game;
    const InputId p1{InputKind::Keyboard,0}, p2{InputKind::Keyboard,1};
    const InputId a{InputKind::Controller,30}, b{InputKind::Controller,31};
    auto send = [&](InputId id, LocalButton button) { game.on_input({id,button}); };
    send(a, LocalButton::ControllerConnected); send(b, LocalButton::ControllerConnected);
    send(p1, LocalButton::Down); send(p1, LocalButton::Confirm); send(p1, LocalButton::Right);
    send(p1, LocalButton::Confirm); send(p2, LocalButton::Confirm);
    send(p1, LocalButton::Confirm); send(p2, LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->cpu_setup->stage, CpuStage::Rivals);
    send(p1, LocalButton::Disconnected); send(p2, LocalButton::Disconnected);
    game.on_input({a,LocalButton::Confirm,true,PadButton::South});
    game.on_input({b,LocalButton::Confirm,true,PadButton::South});
    ASSERT_EQ(game.setup_frame()->missing_player, 0);
    game.on_input({a,LocalButton::Confirm,true,PadButton::South});
    EXPECT_EQ(game.setup_frame()->cpu_setup->pick, 0);
    game.on_input({a,LocalButton::Confirm,false,PadButton::South});
    game.on_input({b,LocalButton::Confirm,false,PadButton::South});
    game.on_input({a,LocalButton::Confirm,true,PadButton::South});
    EXPECT_EQ(game.setup_frame()->cpu_setup->pick, 1);
}


TEST(CpuOwner, LeavingSetupClearsOldClaimGuard)
{
    using namespace speedball;
    const InputId keys{InputKind::Keyboard,0}, replacement{InputKind::Keyboard,1};
    GameLayer game;
    auto send = [&](InputId id, LocalButton b) { game.on_input({id,b}); };
    send(keys, LocalButton::Down); send(keys, LocalButton::Confirm);
    send(keys, LocalButton::Disconnected); send(replacement, LocalButton::Confirm);
    send(replacement, LocalButton::Back);
    ASSERT_TRUE(game.setup_frame()->title);
    game.on_input({replacement, LocalButton::Confirm, false});
    send(replacement, LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->cpu_setup->stage, CpuStage::Format);
    send(replacement, LocalButton::Confirm);
    EXPECT_EQ(game.setup_frame()->cpu_setup->stage, CpuStage::Humans);
}

TEST(CpuOwner, DisconnectDuringScoredGoalPausesDissolve)
{
    using namespace speedball;
    GameLayer game;
    const InputId keys{InputKind::Keyboard, 0}, replacement{InputKind::Keyboard, 1};
    auto send = [&](InputId id, LocalButton b, bool down = true) { game.on_input({id,b,down}); };
    auto ticks = [&](int n) { for (int i = 0; i < n; ++i) game.OnUpdate(1.f/60.f); };
    send(keys, LocalButton::Down); send(keys, LocalButton::Confirm); send(keys, LocalButton::Confirm);
    send(keys, LocalButton::Confirm); send(keys, LocalButton::Confirm);
    send(keys, LocalButton::Right); send(keys, LocalButton::Confirm); // Open arena.
    game.OnUpdate(0.f); game.OnUpdate(3.f);
    send(keys, LocalButton::Right); ticks(45);
    send(keys, LocalButton::Up); send(keys, LocalButton::Up, false); ticks(85);
    send(keys, LocalButton::Right, false);
    bool scored = false;
    for (int i = 0; i < 600; ++i) {
        ticks(1);
        if (game.frame().meters != std::array{3,3}) { scored = true; break; }
    }
    ASSERT_TRUE(scored) << "script did not score in Open arena";
    send(keys, LocalButton::Disconnected);
    ASSERT_TRUE(game.frame().banner.starts_with("P1 DISCONNECTED"));
    const auto before = game.frame();
    ticks(120);
    EXPECT_FLOAT_EQ(game.frame().dissolve, before.dissolve);
    EXPECT_EQ(game.frame().meters, before.meters);
    send(replacement, LocalButton::Confirm); send(replacement, LocalButton::Confirm, false);
    ASSERT_TRUE(game.frame().banner.starts_with("PAUSED"));
    send(replacement, LocalButton::Start);
    ticks(10);
    EXPECT_GT(game.frame().dissolve, before.dissolve);
}

TEST(CpuOwner, PausedSettingsNeverSelectOrResetCpuBindings)
{
    using namespace speedball;
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / ("speedball-cpu-settings-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(fs::create_directory(dir));
    ControllerBindings bindings{};
    bindings[2].jump = PadButton::LeftShoulder;
    bindings[3].power = PadButton::RightShoulder;
    const auto file = dir / "controller-bindings.json";
    ASSERT_TRUE(save_controller_bindings(file, bindings));
    for (bool coop : {false, true}) {
        GameLayer game({}, AspectRatio::FourByThree, dir);
        const InputId p1{InputKind::Keyboard,0}, p2{InputKind::Keyboard,1}, global{InputKind::Keyboard,-1};
        auto send = [&](InputId id, LocalButton b) { game.on_input({id,b}); };
        send(global, LocalButton::ControllerSettings);
        send(p1, LocalButton::Right); send(p1, LocalButton::Right);
        ASSERT_EQ(game.controller_settings_frame()->player, 3);
        send(p1, LocalButton::Back);
        send(p1, LocalButton::Down); send(p1, LocalButton::Confirm);
        if (coop) send(p1, LocalButton::Right);
        send(p1, LocalButton::Confirm); send(p1, LocalButton::Confirm);
        if (coop) { send(p2, LocalButton::Confirm); send(p2, LocalButton::Confirm); }
        send(p1, LocalButton::Confirm);
        if (coop) send(p1, LocalButton::Confirm);
        send(p1, LocalButton::Confirm);
        if (coop) { send(p2, LocalButton::Confirm); game.OnUpdate(1.f); }
        ASSERT_FALSE(game.setup_frame());
        game.OnUpdate(0.f); game.OnUpdate(3.f);
        send(p1, LocalButton::Start); send(global, LocalButton::ControllerSettings);
        ASSERT_TRUE(game.controller_settings_frame());
        EXPECT_EQ(game.controller_settings_frame()->player, 1);
        send(p1, LocalButton::Up);
        send(p1, LocalButton::Confirm); // Reset cannot alter the formerly selected CPU slot.
        EXPECT_EQ(load_controller_bindings(file)[2].jump, PadButton::LeftShoulder);
        send(p1, LocalButton::Down);
        send(p1, LocalButton::Confirm); // Edit remains on a human keyboard, not P3.
        EXPECT_FALSE(game.controller_settings_frame()->capturing);
        EXPECT_EQ(load_controller_bindings(file)[2].jump, PadButton::LeftShoulder);
        send(p1, LocalButton::Left);
        EXPECT_EQ(game.controller_settings_frame()->player, coop ? 2 : 1);
        send(p1, LocalButton::Right);
        EXPECT_EQ(game.controller_settings_frame()->player, 1);
        send(p1, LocalButton::Right);
        EXPECT_EQ(game.controller_settings_frame()->player, coop ? 2 : 1);
        send(p1, LocalButton::Right);
        EXPECT_EQ(game.controller_settings_frame()->player, 1);
        send(p1, LocalButton::Up); // Reset selected human slot, never P3/P4.
        send(p1, LocalButton::Confirm);
        const auto saved = load_controller_bindings(file);
        EXPECT_EQ(saved[2].jump, PadButton::LeftShoulder);
        EXPECT_EQ(saved[3].power, PadButton::RightShoulder);
    }
    fs::remove_all(dir);
}

TEST(CpuOwner, LiveCoopTwoVacanciesRejectStaleInputsAndRequireResume)
{
    using namespace speedball;
    GameLayer game;
    const InputId p1{InputKind::Keyboard,0}, p2{InputKind::Keyboard,1};
    const InputId a{InputKind::Controller,61}, b{InputKind::Controller,62}, outsider{InputKind::Controller,63};
    auto send = [&](InputId id, LocalButton button, bool down = true) { game.on_input({id,button,down}); };
    for (auto id : {a,b,outsider}) send(id, LocalButton::ControllerConnected);
    send(p1, LocalButton::Down); send(p1, LocalButton::Confirm); send(p1, LocalButton::Right);
    send(p1, LocalButton::Confirm); send(p1, LocalButton::Confirm);
    send(p2, LocalButton::Confirm); send(p2, LocalButton::Confirm);
    send(p1, LocalButton::Confirm); send(p1, LocalButton::Confirm);
    send(p1, LocalButton::Confirm); send(p2, LocalButton::Confirm);
    game.OnUpdate(1.f); game.OnUpdate(3.f);
    ASSERT_FALSE(game.setup_frame());
    send(p2, LocalButton::Disconnected);
    ASSERT_TRUE(game.frame().banner.starts_with("P2 DISCONNECTED"));
    send(p1, LocalButton::Disconnected);
    ASSERT_TRUE(game.frame().banner.starts_with("P1 DISCONNECTED"));
    send(outsider, LocalButton::Start);
    send(p2, LocalButton::Right);
    ASSERT_TRUE(game.frame().banner.starts_with("P1 DISCONNECTED"));
    const auto before = game.frame();
    game.OnUpdate(1.f);
    EXPECT_FLOAT_EQ(game.frame().ball_x, before.ball_x);
    send(a, LocalButton::Confirm);
    ASSERT_TRUE(game.frame().banner.starts_with("P2 DISCONNECTED"));
    send(a, LocalButton::Confirm, false);
    send(a, LocalButton::Start);
    ASSERT_TRUE(game.frame().banner.starts_with("P2 DISCONNECTED"));
    send(b, LocalButton::Confirm);
    ASSERT_TRUE(game.frame().banner.starts_with("PAUSED"));
    send(b, LocalButton::Confirm, false);
    send(p1, LocalButton::Start); send(p2, LocalButton::Confirm);
    send(outsider, LocalButton::Start); send(outsider, LocalButton::Confirm);
    ASSERT_TRUE(game.frame().banner.starts_with("PAUSED"));
    send(a, LocalButton::Start);
    EXPECT_FALSE(game.frame().banner.starts_with("PAUSED"));
}

TEST(CpuOwner, DisconnectDismissesExitConfirmationAndLocalSetupIsClean)
{
    using namespace speedball;
    GameLayer game;
    const InputId p1{InputKind::Keyboard,0}, replacement{InputKind::Keyboard,1};
    auto send = [&](InputId id, LocalButton button, bool down = true) { game.on_input({id,button,down}); };
    send(p1, LocalButton::Down); send(p1, LocalButton::Confirm); send(p1, LocalButton::Confirm);
    send(p1, LocalButton::Confirm); send(p1, LocalButton::Confirm); send(p1, LocalButton::Confirm);
    game.OnUpdate(0.f); game.OnUpdate(3.f);
    send(p1, LocalButton::Start); send(p1, LocalButton::Back);
    ASSERT_NE(game.frame().banner.find("LEAVE THIS MATCH?"), std::string::npos);
    send(p1, LocalButton::Disconnected);
    ASSERT_TRUE(game.frame().banner.starts_with("P1 DISCONNECTED"));
    send(replacement, LocalButton::Confirm);
    ASSERT_TRUE(game.frame().banner.starts_with("PAUSED"));
    send(replacement, LocalButton::Confirm, false);
    send(replacement, LocalButton::Confirm);
    EXPECT_TRUE(game.frame().banner.starts_with("PAUSED"));
    send(replacement, LocalButton::Back);
    ASSERT_NE(game.frame().banner.find("LEAVE THIS MATCH?"), std::string::npos);
    send(replacement, LocalButton::Confirm);
    ASSERT_TRUE(game.setup_frame()->title);
    ASSERT_EQ(game.setup_frame()->title_choice, TitleChoice::Local);
    send(replacement, LocalButton::Start);
    ASSERT_TRUE(game.setup_frame());
    EXPECT_FALSE(game.setup_frame()->title);
    EXPECT_FALSE(game.setup_frame()->cpu_setup);
    EXPECT_EQ(game.setup_frame()->missing_player, 0);
}

TEST(CpuSetup, DirectMenuFreezesAllStagesDuringHumanVacancy)
{
    using namespace speedball;
    const InputId p1{InputKind::Keyboard,0}, p2{InputKind::Keyboard,1};
    for (const auto stage : {CpuStage::Format, CpuStage::Humans, CpuStage::Rivals, CpuStage::Maps}) {
        SCOPED_TRACE(static_cast<int>(stage));
        LobbyState lobby;
        lobby.title = false;
        lobby.cpu_setup.emplace();
        lobby.cpu_setup->mode = Mode::TwoVsTwo;
        lobby.cpu_setup->stage = stage;
        lobby.cpu_setup->vacant[1] = true;
        lobby.seats[0].input = p1;
        lobby.seats[0].locked = true;
        lobby.seats[0].vote_locked = true;
        const auto before = *lobby.cpu_setup;
        for (const auto action : {MenuAction::Back, MenuAction::Confirm, MenuAction::Right, MenuAction::Start}) {
            EXPECT_FALSE(handle_cpu_menu(lobby, p1, action));
            ASSERT_TRUE(lobby.cpu_setup);
            EXPECT_EQ(lobby.cpu_setup->stage, before.stage);
            EXPECT_EQ(lobby.cpu_setup->pick, before.pick);
            EXPECT_EQ(lobby.cpu_setup->mode, before.mode);
            EXPECT_TRUE(lobby.seats[0].locked);
            EXPECT_TRUE(lobby.seats[0].vote_locked);
            EXPECT_FALSE(handle_cpu_menu(lobby, p2, action));
            EXPECT_FALSE(lobby.seats[1].input);
        }
        handle_cpu_menu(lobby, p1, MenuAction::Disconnected);
        EXPECT_TRUE(lobby.cpu_setup->vacant[0]);
        EXPECT_TRUE(lobby.cpu_setup->vacant[1]);
    }
}


TEST(CpuExhibition, TitleThroughRematch)
{
    using namespace speedball;
    GameLayer game;
    const InputId owner{InputKind::Keyboard, 0};
    const InputId outsider{InputKind::Keyboard, 1};
    auto send = [&](InputId id, LocalButton button, bool pressed = true) {
        game.on_input({id, button, pressed});
    };
    auto ticks = [&](int count) {
        for (int i = 0; i < count; ++i) game.OnUpdate(1.f / 60.f);
    };
    send(owner, LocalButton::Down); send(owner, LocalButton::Confirm);
    send(owner, LocalButton::Confirm); send(owner, LocalButton::Confirm);
    send(owner, LocalButton::Confirm); send(owner, LocalButton::Right);
    send(owner, LocalButton::Confirm);
    ASSERT_FALSE(game.setup_frame());
    ASSERT_EQ(game.frame().map, arena::MapId::Open);
    const auto lineup = game.frame();
    game.OnUpdate(0.f); game.OnUpdate(3.f);
    ASSERT_FALSE(game.frame().kickoff_countdown);

    send(outsider, LocalButton::Start);
    EXPECT_FALSE(game.frame().banner.starts_with("PAUSED"));
    send(owner, LocalButton::Start);
    ASSERT_TRUE(game.frame().banner.starts_with("PAUSED"));
    send(owner, LocalButton::Start);

    bool reachedGameOverWithinBudget = false;
    for (int round = 0; round < 5; ++round) {
        SCOPED_TRACE(round);
        const auto before = game.frame().meters;
        send(owner, LocalButton::Right); ticks(45);
        send(owner, LocalButton::Up); send(owner, LocalButton::Up, false);
        ticks(85); send(owner, LocalButton::Right, false);
        for (int i = 0; i < 3000 && game.frame().meters == before; ++i) ticks(1);
        ASSERT_NE(game.frame().meters, before) << "no goal within budget, ball "
            << game.frame().ball_x << "," << game.frame().ball_y;
        for (int i = 0; i < 1200; ++i) {
            if (game.frame().banner.find("CONFIRM REMATCH") != std::string::npos) {
                reachedGameOverWithinBudget = true;
                break;
            }
            if (game.frame().kickoff_countdown) break;
            ticks(1);
        }
        if (reachedGameOverWithinBudget) break;
        ASSERT_TRUE(game.frame().kickoff_countdown);
        game.OnUpdate(3.f);
    }
    ASSERT_TRUE(reachedGameOverWithinBudget);
    const auto final_meters = game.frame().meters;
    const int goalsByWinningSide = 3 - std::min(final_meters[0], final_meters[1]);
    EXPECT_EQ(goalsByWinningSide, 3);
    send(outsider, LocalButton::Confirm);
    EXPECT_NE(game.frame().banner.find("CONFIRM REMATCH"), std::string::npos);
    send(owner, LocalButton::Confirm);
    const auto rematch = game.frame();
    EXPECT_TRUE(rematch.kickoff_countdown);
    EXPECT_EQ(rematch.meters, (std::array{3, 3}));
    EXPECT_EQ(rematch.map, lineup.map);
    EXPECT_EQ(rematch.seat_count, lineup.seat_count);
    for (int i = 0; i < lineup.seat_count; ++i) {
        EXPECT_EQ(rematch.seats[i].character, lineup.seats[i].character);
        EXPECT_EQ(rematch.seats[i].right_team, lineup.seats[i].right_team);
    }
    game.OnUpdate(3.f);
    ASSERT_FALSE(game.frame().kickoff_countdown);
    const float cpu_x = game.frame().seats[1].x;
    ticks(120);
    EXPECT_NE(game.frame().seats[1].x, cpu_x);
    bool over_again = false;
    for (int round = 0; round < 5; ++round) {
        SCOPED_TRACE(round);
        const auto before = game.frame().meters;
        send(owner, LocalButton::Right); ticks(45);
        send(owner, LocalButton::Up); send(owner, LocalButton::Up, false);
        ticks(85); send(owner, LocalButton::Right, false);
        for (int i = 0; i < 10000 && game.frame().meters == before; ++i) ticks(1);
        ASSERT_NE(game.frame().meters, before);
        for (int i = 0; i < 1200; ++i) {
            if (game.frame().banner.find("CONFIRM REMATCH") != std::string::npos) { over_again = true; break; }
            if (game.frame().kickoff_countdown) break;
            ticks(1);
        }
        if (over_again) break;
        ASSERT_TRUE(game.frame().kickoff_countdown);
        game.OnUpdate(3.f);
    }
    ASSERT_TRUE(over_again);
    send(outsider, LocalButton::Back);
    EXPECT_NE(game.frame().banner.find("CONFIRM REMATCH"), std::string::npos);
    send(owner, LocalButton::Back);
    ASSERT_TRUE(game.setup_frame());
    ASSERT_EQ(game.setup_frame()->cpu_setup->stage, CpuStage::Maps);
    EXPECT_FALSE(game.setup_frame()->voting);
    EXPECT_FALSE(game.setup_frame()->winner);
    EXPECT_EQ(game.setup_frame()->solo_map, arena::MapId::Open);
    EXPECT_EQ(game.setup_frame()->cpu_setup->rivals[0], static_cast<Character>(lineup.seats[1].character));
    send(owner, LocalButton::Back); // Maps -> rivals
    send(owner, LocalButton::Back); // Rivals -> humans
    send(owner, LocalButton::Back); // Unlock human
    send(owner, LocalButton::Back); // Humans -> format
    send(owner, LocalButton::Back); // Format -> title
    ASSERT_TRUE(game.setup_frame()->title);
    send(owner, LocalButton::Up);
    send(owner, LocalButton::Start);
    ASSERT_TRUE(game.setup_frame());
    EXPECT_FALSE(game.setup_frame()->title);
    EXPECT_FALSE(game.setup_frame()->cpu_setup);
    for (int i = 0; i < 3; ++i) send(owner, LocalButton::Confirm);
    send(outsider, LocalButton::Confirm); send(outsider, LocalButton::Right);
    send(outsider, LocalButton::Confirm); send(outsider, LocalButton::Confirm);
    ASSERT_TRUE(game.setup_frame()->ready);
    send(owner, LocalButton::Start);
    send(owner, LocalButton::Confirm); send(outsider, LocalButton::Confirm);
    ASSERT_TRUE(game.setup_frame()->winner);
    game.OnUpdate(1.f);
    ASSERT_FALSE(game.setup_frame());
    ASSERT_EQ(game.frame().seat_count, 2);
    game.OnUpdate(3.f);
    const auto local = game.frame();
    send(owner, LocalButton::Right); send(outsider, LocalButton::Left); ticks(30);
    EXPECT_NE(game.frame().seats[0].x, local.seats[0].x);
    EXPECT_NE(game.frame().seats[1].x, local.seats[1].x);
}

TEST(CpuExhibition, CoopGameOverReclaimRematchAndBack)
{
    using namespace speedball;
    GameLayer game;
    const InputId p1{InputKind::Keyboard, 0}, p2{InputKind::Keyboard, 1};
    const InputId replacement{InputKind::Controller, 17}, outsider{InputKind::Controller, 18};
    auto send = [&](InputId id, LocalButton button, bool down = true) { game.on_input({id, button, down}); };
    auto ticks = [&](int n) {
        for (int i = 0; i < n; ++i) {
            const auto before=game.frame();
            game.OnUpdate(1.f / 60.f);
            const auto after=game.frame();
            if (before.meters!=after.meters) {
                const int left=before.meters[0]-after.meters[0], right=before.meters[1]-after.meters[1];
                EXPECT_TRUE((left==1 && right==0) || (left==0 && right==1));
                EXPECT_EQ(after.defending_right,right==1);
                EXPECT_GT(after.dissolve,0.f);
            }
        }
    };
    send(p1, LocalButton::Down); send(p1, LocalButton::Confirm);
    send(p1, LocalButton::Right); send(p1, LocalButton::Confirm);
    send(p1, LocalButton::Right); send(p1, LocalButton::Confirm); // Scott
    send(p2, LocalButton::Confirm); send(p2, LocalButton::Down); send(p2, LocalButton::Confirm); // Kurt
    ASSERT_EQ(game.setup_frame()->cpu_setup->stage, CpuStage::Rivals);
    for (int pick = 0; pick < 2; ++pick) {
        const auto before = *game.setup_frame()->cpu_setup;
        for (auto button : {LocalButton::Down, LocalButton::Confirm, LocalButton::Back}) {
            send(p2, button); send(outsider, button);
            ASSERT_EQ(game.setup_frame()->cpu_setup->stage, CpuStage::Rivals);
            EXPECT_EQ(game.setup_frame()->cpu_setup->pick, before.pick);
            EXPECT_EQ(game.setup_frame()->cpu_setup->rivals, before.rivals);
        }
        send(p1, LocalButton::Confirm); // duplicate Layne rivals
    }
    ASSERT_TRUE(game.setup_frame()->voting);
    send(p1, LocalButton::Right); send(p2, LocalButton::Right);
    send(p1, LocalButton::Confirm); send(p2, LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->winner, arena::MapId::Open);
    game.OnUpdate(1.f);
    ASSERT_FALSE(game.setup_frame());
    const auto lineup = game.frame();
    ASSERT_EQ(lineup.seat_count, 4);
    game.OnUpdate(3.f);
    ASSERT_FALSE(game.frame().kickoff_countdown);

    auto play_until_over = [&]() {
        bool moved_first_cpu = false, moved_second_cpu = false;
        for (int round = 0; round < 5; ++round) {
            SCOPED_TRACE(round);
            const auto before_frame = game.frame();
            const auto before = before_frame.meters;
            send(p1, LocalButton::Right); ticks(67);
            moved_first_cpu |= game.frame().seats[2].x != before_frame.seats[2].x;
            moved_second_cpu |= game.frame().seats[3].x != before_frame.seats[3].x;
            send(p1, LocalButton::Up); send(p1, LocalButton::Up, false);
            ticks(103); send(p1, LocalButton::Right, false);
            for (int i = 0; i < 10000 && game.frame().meters == before; ++i) ticks(1);
            if (game.frame().meters == before) return false;
            for (int i = 0; i < 1200; ++i) {
                if (game.frame().banner.find("CONFIRM REMATCH") != std::string::npos) {
                    EXPECT_TRUE(moved_first_cpu);
                    EXPECT_TRUE(moved_second_cpu);
                    return true;
                }
                if (game.frame().kickoff_countdown) break;
                ticks(1);
            }
            if (!game.frame().kickoff_countdown) return false;
            game.OnUpdate(3.f);
        }
        return false;
    };
    ASSERT_TRUE(play_until_over()) << "co-op match did not reach game over within budget; meters "
        << game.frame().meters[0] << "," << game.frame().meters[1];
    EXPECT_EQ(std::min(game.frame().meters[0], game.frame().meters[1]), 0);
    EXPECT_NE(game.frame().banner.find("GAME OVER"), std::string::npos);
    const auto final = game.frame();
    const bool winning_right=final.meters[0]==0;
    for (int i=0;i<lineup.seat_count;++i) if (lineup.seats[i].right_team==winning_right)
        EXPECT_NE(final.banner.find(character_names[lineup.seats[i].character]),std::string::npos);
    send(p2, LocalButton::Disconnected);
    ASSERT_NE(game.frame().banner.find("P2 DISCONNECTED"), std::string::npos);
    send(p1, LocalButton::Confirm);
    EXPECT_NE(game.frame().banner.find("P2 DISCONNECTED"), std::string::npos);
    send(replacement, LocalButton::ControllerConnected);
    send(replacement, LocalButton::Confirm);
    EXPECT_EQ(game.frame().meters, final.meters);
    EXPECT_NE(game.frame().banner.find("CONFIRM REMATCH"), std::string::npos);
    send(replacement, LocalButton::Confirm, false);
    send(outsider, LocalButton::Confirm);
    EXPECT_NE(game.frame().banner.find("CONFIRM REMATCH"), std::string::npos);
    send(replacement, LocalButton::Confirm);
    ASSERT_TRUE(game.frame().kickoff_countdown);
    EXPECT_EQ(game.frame().meters, (std::array{3, 3}));
    EXPECT_EQ(game.frame().map, lineup.map);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(game.frame().seats[i].character, lineup.seats[i].character);
        EXPECT_EQ(game.frame().seats[i].right_team, lineup.seats[i].right_team);
    }
    game.OnUpdate(3.f);
    ASSERT_FALSE(game.frame().kickoff_countdown);
    ASSERT_TRUE(play_until_over()) << "rematch did not reach game over within budget";
    send(outsider, LocalButton::Back);
    EXPECT_NE(game.frame().banner.find("CONFIRM REMATCH"), std::string::npos);
    send(replacement, LocalButton::Back);
    ASSERT_TRUE(game.setup_frame());
    ASSERT_EQ(game.setup_frame()->cpu_setup->stage, CpuStage::Maps);
    EXPECT_TRUE(game.setup_frame()->voting);
    EXPECT_FALSE(game.setup_frame()->winner);
    const auto maps_frame = game.setup_frame();
    ASSERT_TRUE(maps_frame);
    ASSERT_EQ(maps_frame->votes.size(), 2u);
    for (const auto& vote : maps_frame->votes) EXPECT_FALSE(vote.locked);
    EXPECT_EQ(maps_frame->cpu_setup->rivals[0], Character::Layne);
    EXPECT_EQ(maps_frame->cpu_setup->rivals[1], Character::Layne);
    for (const auto& vote : maps_frame->votes) EXPECT_EQ(vote.map, arena::MapId::Open);
    send(p1, LocalButton::Confirm); send(replacement, LocalButton::Confirm);
    ASSERT_EQ(game.setup_frame()->winner, arena::MapId::Open);
    game.OnUpdate(1.f);
    ASSERT_FALSE(game.setup_frame());
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(game.frame().seats[i].character, lineup.seats[i].character);
        EXPECT_EQ(game.frame().seats[i].right_team, lineup.seats[i].right_team);
    }
    send(p1, LocalButton::Start); send(p1, LocalButton::Back);
    ASSERT_NE(game.frame().banner.find("LEAVE THIS MATCH?"), std::string::npos);
    send(p1, LocalButton::Confirm);
    ASSERT_TRUE(game.setup_frame()->title);
    send(p1, LocalButton::Start);
    ASSERT_TRUE(game.setup_frame());
    EXPECT_FALSE(game.setup_frame()->title);
    EXPECT_FALSE(game.setup_frame()->cpu_setup);
    EXPECT_EQ(game.setup_frame()->missing_player, 0);
    for (int i = 0; i < 3; ++i) send(p1, LocalButton::Confirm);
    send(replacement, LocalButton::Confirm); send(replacement, LocalButton::Right);
    send(replacement, LocalButton::Confirm); send(replacement, LocalButton::Confirm);
    ASSERT_TRUE(game.setup_frame()->ready);
    send(p1, LocalButton::Start);
    send(p1, LocalButton::Confirm); send(replacement, LocalButton::Confirm);
    ASSERT_TRUE(game.setup_frame()->winner);
    game.OnUpdate(1.f);
    ASSERT_FALSE(game.setup_frame());
    ASSERT_EQ(game.frame().seat_count, 2);
    game.OnUpdate(3.f);
    const auto local = game.frame();
    send(p1, LocalButton::Right); send(replacement, LocalButton::Left); ticks(30);
    EXPECT_NE(game.frame().seats[0].x, local.seats[0].x);
    EXPECT_NE(game.frame().seats[1].x, local.seats[1].x);
}

class CpuSoloPublicMaps : public ::testing::TestWithParam<std::pair<int, bool>> {};

TEST_P(CpuSoloPublicMaps, TitleRealGoalsGameOverAndRematch)
{
    using namespace speedball;
    const auto [map, controller]=GetParam();
    SCOPED_TRACE(::testing::Message() << "map=" << map << " controller=" << controller);
    const auto dir = std::filesystem::temp_directory_path() / ("speedball-cpu-results-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(std::filesystem::create_directory(dir));
    struct Cleanup { std::filesystem::path path; ~Cleanup() { std::filesystem::remove_all(path); } } cleanup{dir};
    ProfileBook book(dir / "profiles.json");
    ASSERT_TRUE(book.create("Human"));
    GameLayer game({}, AspectRatio::FourByThree, dir);
    const InputId owner{controller ? InputKind::Controller : InputKind::Keyboard, controller ? 23 : 0};
    auto send=[&](LocalButton button, bool down=true) { game.on_input({owner,button,down}); };
    if (controller) send(LocalButton::ControllerConnected);
    send(LocalButton::Down); send(LocalButton::Confirm); send(LocalButton::Confirm);
    send(LocalButton::Power);
    ASSERT_TRUE(game.setup_frame()->profiles);
    send(LocalButton::Down); send(LocalButton::Down); send(LocalButton::Confirm);
    ASSERT_FALSE(game.setup_frame()->profiles);
    EXPECT_EQ(game.setup_frame()->player_labels[0], "Human");
    send(LocalButton::Right); send(LocalButton::Confirm); // Scott
    send(LocalButton::Confirm); // Layne
    ASSERT_EQ(game.setup_frame()->cpu_setup->stage,CpuStage::Maps);
    for (int i=0;i<map;++i) send(LocalButton::Right);
    send(LocalButton::Confirm);
    ASSERT_FALSE(game.setup_frame());
    const auto lineup=game.frame();
    ASSERT_EQ(lineup.map,static_cast<arena::MapId>(map));
    ASSERT_EQ(lineup.seat_count,2);
    game.OnUpdate(0.f); game.OnUpdate(3.f);
    ASSERT_FALSE(game.frame().kickoff_countdown);
    bool cpu_horizontal=false, over=false;
    for (int round=0;round<5 && !over;++round) {
        SCOPED_TRACE(round);
        const auto initial=game.frame();
        auto previous=initial.meters;
        bool scored=false;
        send(LocalButton::Right);
        int direction=1;
        for (int tick=0;tick<10000;++tick) {
            if (map==3) {
                const auto f=game.frame();
                const bool under_left_platform=f.seats[0].x<120.f && f.seats[0].y>128.f && f.ball_x<150.f && f.ball_y<115.f;
                const float target=under_left_platform ? 55.f : f.ball_x-12.f;
                const int next=target>f.seats[0].x+3.f ? 1 : target<f.seats[0].x-3.f ? -1 : 0;
                if (next!=direction) {
                    if (direction!=0) send(direction>0 ? LocalButton::Right : LocalButton::Left,false);
                    if (next!=0) send(next>0 ? LocalButton::Right : LocalButton::Left);
                    direction=next;
                }
            }
            const auto f=game.frame();
            const bool clear_to_jump=map!=3 || f.seats[0].x<65.f || f.seats[0].y<=128.f || f.ball_x>=150.f || f.ball_y>=115.f;
            if (map==3 ? (tick%25==0 && clear_to_jump && f.seats[0].y>f.ball_y+8.f) : map==0 ? (tick<300 && tick%25==0) : (map==1 && !controller ? tick==45 : tick==67)) {
                send(LocalButton::Up); send(LocalButton::Up,false);
            }
            if (map!=3 && tick==(map==0 ? 300 : map==1 && !controller ? 130 : 170)) send(LocalButton::Right,false);
            const auto before=game.frame();
            game.OnUpdate(1.f/60.f);
            const auto after=game.frame();
            if (!after.kickoff_countdown && std::abs(after.seats[1].x-before.seats[1].x)>.001f) cpu_horizontal=true;
            if (after.meters!=previous) {
                const int left=previous[0]-after.meters[0], right=previous[1]-after.meters[1];
                EXPECT_TRUE((left==1 && right==0) || (left==0 && right==1)) << "tick=" << tick;
                EXPECT_EQ(after.defending_right,right==1) << "tick=" << tick;
                EXPECT_GT(after.dissolve,0.f) << "defending side did not dissolve at tick=" << tick;
                scored=true;
                break;
            }
        }
        send(LocalButton::Right,false); send(LocalButton::Left,false);
        ASSERT_TRUE(scored) << "no real goal within budget; meters=" << game.frame().meters[0] << "," << game.frame().meters[1]
            << " ball=" << game.frame().ball_x << "," << game.frame().ball_y
            << " human=" << game.frame().seats[0].x << "," << game.frame().seats[0].y
            << " CPU=" << game.frame().seats[1].x << "," << game.frame().seats[1].y;
        for (int tick=0;tick<1200;++tick) {
            const auto frame=game.frame();
            if (frame.banner.find("CONFIRM REMATCH")!=std::string::npos) { over=true; break; }
            if (frame.kickoff_countdown) break;
            game.OnUpdate(1.f/60.f);
        }
        if (!over) { ASSERT_TRUE(game.frame().kickoff_countdown); game.OnUpdate(3.f); }
    }
    ASSERT_TRUE(over) << "did not reach game over within five real goals";
    EXPECT_TRUE(cpu_horizontal) << "CPU never moved horizontally during live play";
    const auto final=game.frame();
    ASSERT_TRUE((final.meters[0]==0) != (final.meters[1]==0));
    const bool winning_right=final.meters[0]==0;
    const auto profiles = ProfileBook(dir / "profiles.json").ranked();
    ASSERT_EQ(profiles.size(), 1u);
    EXPECT_EQ(profiles[0].wins, 0u);
    EXPECT_EQ(profiles[0].losses, winning_right ? 1u : 0u);
    for (int seat=0;seat<lineup.seat_count;++seat) if (lineup.seats[seat].right_team==winning_right) {
        const auto name=character_names[lineup.seats[seat].character];
        EXPECT_NE(final.banner.find(name),std::string::npos) << final.banner;
    }
    EXPECT_EQ(3-std::min(final.meters[0],final.meters[1]),3);
    send(LocalButton::Confirm);
    const auto rematch=game.frame();
    EXPECT_TRUE(rematch.kickoff_countdown);
    EXPECT_EQ(rematch.meters,(std::array{3,3}));
    EXPECT_EQ(rematch.map,lineup.map);
    for (int seat=0;seat<2;++seat) {
        EXPECT_EQ(rematch.seats[seat].character,lineup.seats[seat].character);
        EXPECT_EQ(rematch.seats[seat].right_team,lineup.seats[seat].right_team);
    }
    game.OnUpdate(3.f);
    EXPECT_FALSE(game.frame().kickoff_countdown);
}

INSTANTIATE_TEST_SUITE_P(AllMapsAndController, CpuSoloPublicMaps,
    ::testing::Values(std::pair{0,false},std::pair{1,false},std::pair{2,false},
                      std::pair{3,false},std::pair{4,false},std::pair{5,false},std::pair{1,true}));

TEST(CpuProfileIntegration, SetupCarriesOnlyHumanProfileIntoLineup)
{
    using namespace speedball;
    LobbyState lobby;
    constexpr InputId player{InputKind::Keyboard, 0};
    auto send = [&](MenuAction action) { return handle_menu(lobby, player, action); };
    send(MenuAction::Down); send(MenuAction::Confirm); send(MenuAction::Confirm);
    lobby.seats[0].profile = 37;
    send(MenuAction::Confirm); send(MenuAction::Confirm);
    auto lineup = send(MenuAction::Confirm);
    ASSERT_TRUE(lineup);
    EXPECT_EQ(lineup->seats[0].profile, 37);
    EXPECT_FALSE(lineup->seats[0].cpu);
    EXPECT_FALSE(lineup->seats[1].profile);
    EXPECT_TRUE(lineup->seats[1].cpu);
}
