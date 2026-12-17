#include "view/setup_view.hpp"

#include "app/dlc_pack.hpp"

#include <gtest/gtest.h>

namespace speedball {
namespace {
TEST(SetupView, FullBiosFitInTheirCards)
{
    const auto frame = make_setup_frame(LobbyState{false, Mode::TwoVsTwo});
    constexpr std::array<std::string_view, 4> endings{
        "a pile of them bones. Again.", "his wounded hand.", "he thinks he is ugly.", "the legendary spoonman."};
    for (std::size_t i = 0; i < frame.cards.size(); ++i) {
        const auto& card = frame.cards[i];
        EXPECT_TRUE(card.description.ends_with(endings[i]));
        ASSERT_FALSE(card.description_lines.empty());
        EXPECT_LE((card.description_lines.size() - 1) * bio_line_pitch + 5, card.description_bounds.height);
        std::string joined;
        for (const auto line : card.description_lines) {
            if (!joined.empty()) joined += ' ';
            joined += line;
            EXPECT_LE(static_cast<int>(line.size()) * bio_character_width, card.description_bounds.width);
        }
        EXPECT_EQ(joined, card.description);
        EXPECT_LE(card.portrait.x + card.portrait.width, card.description_bounds.x);
    }
}

TEST(SetupView, FourDuplicatePicksFitWithoutCoveringCardContent)
{
    LobbyState lobby{false, Mode::TwoVsTwo};
    for (int i = 0; i < 4; ++i) {
        auto& seat = lobby.seats[i];
        seat.input = InputId{InputKind::Controller, i};
        seat.team = i < 2 ? Side::Left : Side::Right;
        seat.locked = true;
    }
    const auto frame = make_setup_frame(lobby);
    EXPECT_TRUE(frame.ready);
    EXPECT_EQ(frame.cards[0].name, "Layne");
    EXPECT_EQ(frame.cards[2].name, "Kurt");
    EXPECT_EQ(frame.cards[3].name, "Chris");
    const auto& card = frame.cards[0];
    ASSERT_EQ(card.badge_count, 4);
    EXPECT_EQ(card.badges[0].label, "P1 · PURPLE");
    EXPECT_EQ(card.badges[3].label, "P4 · GREEN");
    for (const auto& badge : card.badges) {
        EXPECT_GE(badge.bounds.x, card.bounds.x);
        EXPECT_LE(badge.bounds.x + badge.bounds.width, card.bounds.x + card.bounds.width);
        EXPECT_GE(badge.bounds.y, card.portrait.y + card.portrait.height);
        EXPECT_GE(badge.bounds.y, card.description_bounds.y + card.description_bounds.height);
        EXPECT_LE(badge.bounds.y + badge.bounds.height, card.bounds.y + card.bounds.height);
    }
    EXPECT_LE(card.badges[0].bounds.x + card.badges[0].bounds.width, card.badges[1].bounds.x);
    EXPECT_LE(card.badges[0].bounds.y + card.badges[0].bounds.height, card.badges[2].bounds.y);
    lobby.seats[0].locked = false;
    const auto browsing = make_setup_frame(lobby);
    EXPECT_FALSE(browsing.ready);
    EXPECT_FALSE(browsing.cards[0].badges[0].locked);
}

TEST(SetupView, DlcBioPagesFitAndCycleWithoutLosingText)
{
    LobbyState lobby{false};
    lobby.roster_page = 1;
    DlcPack pack{};
    auto& character = pack.characters[3];
    character.bio_name = "Long Bio";
    for (int i = 0; i < 140; ++i) character.bio += std::to_string(i) + " ";
    character.bio += "end";
    auto frame = make_setup_frame(lobby, &pack);
    ASSERT_GT(frame.bio_pages, 1u);
    std::string joined;
    for (; lobby.bio_page < frame.bio_pages; ++lobby.bio_page) {
        frame = make_setup_frame(lobby, &pack);
        const auto& card = frame.cards[3];
        EXPECT_EQ(card.character, 7);
        EXPECT_EQ(card.name, "Long Bio");
        ASSERT_FALSE(card.description_lines.empty());
        EXPECT_LE((card.description_lines.size()-1)*bio_line_pitch + 5, card.description_bounds.height);
        for (auto line : card.description_lines) {
            if (!joined.empty()) joined += ' ';
            joined += line;
        }
    }
    EXPECT_EQ(joined, character.bio);
    EXPECT_EQ(make_setup_frame(lobby, &pack).bio_page, 0u);
}
}
}
