#include "app/lobby.hpp"

#include "app/dlc_pack.hpp"

#include <gtest/gtest.h>

namespace speedball {
namespace {
constexpr InputId keys{InputKind::Keyboard, 0}, arrows{InputKind::Keyboard, 1};
constexpr InputId pad(int id) { return {InputKind::Controller, id}; }

TEST(ProfileLobby, PacksIdsWithOriginalPlayers)
{
    LobbyState lobby;
    handle_menu(lobby, keys, MenuAction::Start);
    handle_menu(lobby, keys, MenuAction::Confirm);
    lobby.seats[0].profile = 11;
    handle_menu(lobby, keys, MenuAction::Right);
    handle_menu(lobby, keys, MenuAction::Confirm);
    handle_menu(lobby, keys, MenuAction::Confirm);
    handle_menu(lobby, pad(42), MenuAction::Confirm);
    lobby.seats[1].profile = 22;
    handle_menu(lobby, pad(42), MenuAction::Confirm);
    handle_menu(lobby, pad(42), MenuAction::Confirm);
    handle_menu(lobby, keys, MenuAction::Start);
    handle_menu(lobby, keys, MenuAction::Confirm);
    const auto lineup = handle_menu(lobby, pad(42), MenuAction::Confirm);
    ASSERT_TRUE(lineup);
    EXPECT_EQ(lineup->seats[0].player, 2);
    EXPECT_EQ(lineup->seats[1].player, 1);
    for (int i = 0; i < 2; ++i)
        EXPECT_EQ(lineup->seats[i].profile, lobby.seats[lineup->seats[i].player - 1].profile);
}

TEST(Lobby, TiesIncludeOnlyLeadersAndPluralityNeedsNoRunoff)
{
    using enum arena::MapId;
    LobbyState lobby;
    for (int i=0;i<4;++i) {
        auto& seat = lobby.seats[i]; seat.input = pad(i); seat.vote_locked = true;
        seat.vote = static_cast<arena::MapId>(i+1);
    }
    EXPECT_EQ(vote_leaders(lobby),(std::vector{Open,ThreePlatforms,FourPlatforms,FivePlatforms}));
    lobby.seats[3].vote = Open;
    EXPECT_EQ(vote_leaders(lobby),std::vector{Open});
    lobby.seats[2].vote = ThreePlatforms;
    EXPECT_EQ(vote_leaders(lobby),(std::vector{Open,ThreePlatforms}));
    lobby.seats[2].input.reset(); lobby.seats[3].vote_locked = false;
    EXPECT_EQ(vote_leaders(lobby),(std::vector{Open,ThreePlatforms}));
}

TEST(Lobby, TitleModeCyclesInEitherDirection)
{
    LobbyState lobby;
    for (const MenuAction direction : {MenuAction::Left, MenuAction::Right}) {
        handle_menu(lobby, keys, direction);
        EXPECT_EQ(lobby.mode, Mode::TwoVsTwo);
        handle_menu(lobby, keys, direction);
        EXPECT_EQ(lobby.mode, Mode::OneVsOne);
    }
}

TEST(Lobby, RequiresExplicitBalancedAndLockedLineup)
{
    LobbyState lobby;
    EXPECT_FALSE(handle_menu(lobby, keys, MenuAction::Confirm));
    EXPECT_FALSE(lobby.title);
    EXPECT_FALSE(lobby.seats[0].input);
    handle_menu(lobby, keys, MenuAction::Confirm);
    EXPECT_FALSE(lobby.seats[0].team);
    handle_menu(lobby, keys, MenuAction::Confirm);
    handle_menu(lobby, keys, MenuAction::Confirm);
    handle_menu(lobby, arrows, MenuAction::Confirm);
    handle_menu(lobby, arrows, MenuAction::Confirm);
    EXPECT_EQ(lobby.seats[1].status, "TEAM FULL");
    EXPECT_FALSE(lobby.seats[1].team);
    handle_menu(lobby, arrows, MenuAction::Right);
    handle_menu(lobby, arrows, MenuAction::Confirm);
    EXPECT_FALSE(ready(lobby));
    EXPECT_FALSE(handle_menu(lobby, arrows, MenuAction::Confirm));
    EXPECT_TRUE(ready(lobby));
    EXPECT_FALSE(handle_menu(lobby, pad(1), MenuAction::Start));
    ASSERT_FALSE(handle_menu(lobby, arrows, MenuAction::Start));
    handle_menu(lobby, keys, MenuAction::Right);
    handle_menu(lobby, arrows, MenuAction::Right);
    EXPECT_FALSE(handle_menu(lobby, keys, MenuAction::Confirm));
    const auto lineup = handle_menu(lobby, arrows, MenuAction::Confirm);
    ASSERT_TRUE(lineup);
    EXPECT_EQ(lineup->map, arena::MapId::Open);
    EXPECT_EQ(lineup->seats[0].character, lineup->seats[1].character);
    EXPECT_EQ(lineup->seats[1].team, Side::Right);
}

TEST(Lobby, SupportsMixedTwoVersusTwoAndKeepsSeatNumbers)
{
    for (int keyboards : {0,1,2}) {
        LobbyState lobby;
        handle_menu(lobby, keys, MenuAction::Right);
        handle_menu(lobby, keys, MenuAction::Confirm);
        std::array<InputId, 4> inputs{pad(0), pad(1), pad(2), pad(3)};
        if (keyboards > 0) inputs[0] = keys;
        if (keyboards > 1) inputs[1] = arrows;
        for (int i = 0; i < 4; ++i) {
            const auto input = inputs[i];
            handle_menu(lobby, input, MenuAction::Confirm);
            if (i % 2 == 0) handle_menu(lobby, input, MenuAction::Right);
            handle_menu(lobby, input, MenuAction::Confirm);
            handle_menu(lobby, input, MenuAction::Confirm);
        }
        ASSERT_TRUE(ready(lobby));
        EXPECT_FALSE(handle_menu(lobby, inputs[0], MenuAction::Start));
        std::optional<Lineup> lineup;
        for (auto input : inputs) lineup = handle_menu(lobby, input, MenuAction::Confirm);
        ASSERT_TRUE(lineup);
        EXPECT_EQ(lineup->seats[0].player, 2);
        EXPECT_EQ(lineup->seats[2].player, 1);
        handle_menu(lobby, inputs[0], MenuAction::Disconnected);
        EXPECT_FALSE(ready(lobby));
        EXPECT_FALSE(lobby.seats[0].input);
        EXPECT_EQ(lobby.seats[1].input, inputs[1]);
        EXPECT_TRUE(lobby.seats[1].locked);
    }
}

TEST(Lobby, BackUnwindsOneStepAndEmptyLobbyReturnsToTitle)
{
    LobbyState lobby;
    for (int i = 0; i < 4; ++i) handle_menu(lobby, keys, MenuAction::Confirm);
    ASSERT_TRUE(lobby.seats[0].locked);
    handle_menu(lobby, keys, MenuAction::Back);
    EXPECT_FALSE(lobby.seats[0].locked);
    EXPECT_TRUE(lobby.seats[0].team);
    handle_menu(lobby, keys, MenuAction::Back);
    EXPECT_FALSE(lobby.seats[0].team);
    handle_menu(lobby, keys, MenuAction::Back);
    EXPECT_FALSE(lobby.seats[0].input);
    handle_menu(lobby, keys, MenuAction::Back);
    EXPECT_TRUE(lobby.title);
}

TEST(Lobby, HorizontalNavigationCrossesPagesWithoutChangingOtherPicks)
{
    DlcPack pack{};
    LobbyState lobby{false, Mode::OneVsOne};
    auto send = [&](InputId id, MenuAction action) { handle_menu(lobby, id, action, &pack); };
    send(keys, MenuAction::Confirm);
    send(keys, MenuAction::Confirm);
    send(pad(7), MenuAction::Confirm);
    send(pad(7), MenuAction::Right);
    send(pad(7), MenuAction::Confirm);
    send(keys, MenuAction::Right);
    EXPECT_EQ(lobby.seats[0].character, Character::Scott);
    EXPECT_EQ(lobby.roster_page, 0);
    send(keys, MenuAction::Right);
    EXPECT_EQ(lobby.seats[0].character, Character::Fred);
    EXPECT_EQ(lobby.roster_page, 1);
    send(keys, MenuAction::Left);
    EXPECT_EQ(lobby.seats[0].character, Character::Scott);
    EXPECT_EQ(lobby.roster_page, 0);
    send(keys, MenuAction::Down);
    send(keys, MenuAction::Right);
    EXPECT_EQ(lobby.seats[0].character, Character::Chester);
    EXPECT_EQ(lobby.roster_page, 1);
    send(pad(7), MenuAction::Confirm);
    send(keys, MenuAction::Confirm);
    EXPECT_TRUE(ready(lobby));
    EXPECT_EQ(lobby.seats[1].character, Character::Layne);
    send(pad(7), MenuAction::Left);
    EXPECT_EQ(lobby.roster_page, 1);
}

TEST(Lobby, NewControlsAreInertWithoutPack)
{
    LobbyState lobby{false};
    for (int i = 0; i < 2; ++i) handle_menu(lobby, keys, MenuAction::Confirm);
    handle_menu(lobby, keys, MenuAction::BioPage);
    EXPECT_EQ(lobby.roster_page, 0);
    EXPECT_EQ(lobby.bio_page, 0u);
    EXPECT_FALSE(lobby.seats[0].locked);
}
}
}
