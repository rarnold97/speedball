#include "app/goal_quips.hpp"
#include "view/arena_view.hpp"

#include <algorithm>
#include <set>
#include <utility>
#include <gtest/gtest.h>

namespace speedball {
namespace {
TEST(GoalBanner, UsesEveryCharactersLineAndOnlyScottGetsARose)
{
    const auto check = [](Character character, std::string_view expected, bool rose) {
        std::mt19937 rng(42);
        auto match = make_match(Mode::OneVsOne);
        const std::array roster{Character::Layne, character, Character::Kurt, Character::Chris};
        const auto quote = pick_goal_quote(match, roster, Side::Right, rng);
        ASSERT_TRUE(quote);
        std::string text(quote->text);
        std::ranges::replace(text, '\n', ' ');
        EXPECT_EQ(text, expected);
        EXPECT_EQ(quote->rose, rose);
    };
    check(Character::Layne, "Why did it have to be this way?", false);
    check(Character::Scott, "I am smellin like the rose that somebody gave me cause Im dead and bloated", true);
    check(Character::Chris, "The day I tried to win, I wallowed in blood and mud", false);
    check(Character::Kurt, "I will never follow you I will never bother you Never speak a word again", false);
}

TEST(GoalBanner, EachScoringPlayerUsesTheWholeCharacterPoolBeforeRepeating)
{
    auto match = make_match(Mode::TwoVsTwo);
    match.phase = Phase::Dissolving;
    match.defending = Side::Right;
    match.dissolve_remaining = goal_sequence_ticks(false);
    GoalQuips quips;
    std::mt19937 rng(42);
    for (const auto [character, count] : {std::pair{Character::Layne, 12}, {Character::Scott, 12},
                                         {Character::Kurt, 13}, {Character::Chris, 11}}) {
        ASSERT_EQ(quip_pool(character).size(), count);
        const Roster roster{character, character, character, character};
        std::array<std::string_view, 2> previous{};
        std::array<std::set<std::string_view>, 2> first_cycle;
        bool different_orders = false;
        for (int cycle = 0; cycle < 2; ++cycle) {
            std::array<std::set<std::string_view>, 2> seen;
            for (int i = 0; i < count; ++i) {
                quips.on_goal(match, roster, rng);
                const auto lines = quips.visible(match);
                different_orders |= lines[0] != lines[1];
                for (int seat : {0, 1}) {
                    ASSERT_FALSE(lines[seat].empty());
                    EXPECT_NE(lines[seat], previous[seat]);
                    ASSERT_TRUE(seen[seat].insert(lines[seat]).second);
                    previous[seat] = lines[seat];
                }
                EXPECT_TRUE(lines[2].empty());
                EXPECT_TRUE(lines[3].empty());
            }
            EXPECT_EQ(seen[0], seen[1]);
            if (cycle == 0) first_cycle = seen;
            else EXPECT_EQ(seen, first_cycle);
        }
        EXPECT_TRUE(different_orders) << "Duplicate character picks should not share one draw";
    }
}

TEST(GoalBanner, OnlyScoringSeatsSpeakThroughoutTheDeathAnimation)
{
    const Roster roster{Character::Chris, Character::Kurt, Character::Scott, Character::Layne};
    GoalQuips quips;
    std::mt19937 rng(42);
    const std::array<std::string_view, 4> silent{};
    for (const auto mode : {Mode::OneVsOne, Mode::TwoVsTwo}) {
        for (const bool defending_left : {false, true}) {
            auto match = make_match(mode);

            for (int goal = 1; goal <= 3; ++goal) {
                match.ball.position = {defending_left ? 16.f : 303.f, 71};
                match.ball.velocity = {defending_left ? -700.f : 700.f, 0};
                step(match, {});
                ASSERT_EQ(match.phase, Phase::Dissolving);
                quips.on_goal(match, roster, rng);
                const auto scoring = quips.visible(match);
                for (int seat = 0; seat < 4; ++seat) {
                    if (seat < match.seat_count && ((seat >= match.seat_count / 2) == defending_left)) {
                        const auto pool = quip_pool(roster[seat]);
                        EXPECT_NE(std::ranges::find(pool, scoring[seat]), pool.end());
                    } else EXPECT_TRUE(scoring[seat].empty());
                }
                for (int tick = 0; tick < goal_sequence_ticks(goal == 3); ++tick) {
                    ASSERT_EQ(quips.visible(match), tick * tick_seconds < 3.1 ? scoring : silent)
                        << "goal " << goal << ", tick " << tick;
                    step(match, {});
                }
                EXPECT_EQ(quips.visible(match), silent);
            }
        }
    }
}

TEST(GoalBanner, NearbyScorersHaveSeparateOnscreenBubblesEvenAtCorners)
{
    ArenaFrame frame{};
    constexpr std::string_view longest = "Arms held out in your Jesus Christ pose. "
                                         "Thorns and shroud like it's the coming of the lord.";
    frame.quips[2] = frame.quips[3] = longest;
    for (float x : {5.f, 160.f, 315.f}) for (float y : {7.f, 90.f, 173.f}) {
        for (int seat : {2, 3}) {
            frame.seats[seat].x = x;
            frame.seats[seat].y = y;
            frame.seats[seat].left = x < 160;
        }
        const auto bubbles = layout_quips(frame);
        ASSERT_EQ(bubbles.size(), 2u);
        for (const auto& bubble : bubbles) {
            ASSERT_GT(bubble.lines.size(), 2u);
            std::string spoken;
            for (const auto line : bubble.lines) {
                EXPECT_FALSE(line.empty());
                EXPECT_LE(line.size(), 22u);
                EXPECT_LE(4 + static_cast<int>(line.size()) * 4, bubble.width);
                if (!spoken.empty()) spoken += ' ';
                spoken += line;
            }
            EXPECT_EQ(spoken, longest);
            EXPECT_LE(4 + (static_cast<int>(bubble.lines.size()) - 1) * 7 + 5, bubble.height);
            EXPECT_GE(bubble.x, 0);
            EXPECT_GE(bubble.y, 0);
            EXPECT_LE(bubble.x + bubble.width, arena::width);
            EXPECT_LE(bubble.y + bubble.height, arena::height);
        }
        const auto& a = bubbles[0];
        const auto& b = bubbles[1];
        EXPECT_TRUE(a.x + a.width <= b.x || b.x + b.width <= a.x ||
                    a.y + a.height <= b.y || b.y + b.height <= a.y);
    }
}

TEST(GoalBanner, TwoDefendersEachHaveAnEqualChance)
{
    const auto match = make_match(Mode::TwoVsTwo);
    const std::array roster{Character::Layne, Character::Scott, Character::Kurt, Character::Chris};
    std::mt19937 rng(42);
    int roses = 0;
    for (int i = 0; i < 512; ++i) {
        const auto quote = pick_goal_quote(match, roster, Side::Left, rng);
        ASSERT_TRUE(quote);
        EXPECT_TRUE(quote->rose || quote->text.starts_with("Why did"));
        roses += quote->rose;
    }
    EXPECT_NEAR(roses, 256, 45);
}
}
}

namespace speedball {
TEST(GoalBanner, DlcLinesSurvivePackDestructionAndDeathTextWraps) {
    auto match = make_match(Mode::OneVsOne);
    match.phase = Phase::Dissolving;
    match.defending = Side::Right;
    match.dissolve_remaining = goal_sequence_ticks(false);
    const Roster roster{Character::Fred, Character::Maynard};
    std::mt19937 rng(0);
    GoalQuips quips;
    std::optional<GoalQuote> quote;
    {
        DlcPack pack{};
        pack.characters[0].quips = {"a scoring line long enough to allocate"};
        pack.characters[3].death_quotes = {"a death quote long enough to need more than one line"};
        quips.on_goal(match, roster, rng, &pack);
        quote = pick_goal_quote(match, roster, Side::Right, rng, &pack);
    }
    ASSERT_TRUE(quote);
    EXPECT_NE(quote->text.find('\n'), std::string::npos);
    EXPECT_FALSE(quote->rose);
    EXPECT_EQ(quips.visible(match)[0], "a scoring line long enough to allocate");
    quips.on_goal(match, roster, rng);
    EXPECT_TRUE(quips.visible(match)[0].empty());
    EXPECT_FALSE(pick_goal_quote(match, roster, Side::Right, rng));
}
}
