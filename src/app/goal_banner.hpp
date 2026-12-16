#pragma once

#include "app/dlc_pack.hpp"
#include "match/match.hpp"

#include <algorithm>
#include <random>
#include <string_view>

namespace speedball {

// Keep this order aligned with the sprite pack.
enum class Character { Layne, Scott, Kurt, Chris, Fred, Trent, Chester, Maynard };
using Roster = std::array<Character, 4>;
inline constexpr std::array<std::string_view, 8> character_names{"Layne", "Scott", "Kurt", "Chris", "Fred", "Trent", "Chester", "Maynard"};


struct GoalQuote {
    std::string text;
    bool rose{};
};

inline std::optional<GoalQuote> pick_goal_quote(const Match& match, const Roster& roster, Side defending, std::mt19937& rng, const DlcPack* pack = nullptr)
{
    static const std::array<GoalQuote, 4> quotes{{
        {"Why did it have\nto be this way?"},
        {"I am smellin like the\nrose that somebody gave\nme cause Im dead and\nbloated", true},
        {"I will never follow you\nI will never bother you\nNever speak a word again"},
        {"The day I tried to win,\nI wallowed in blood\nand mud"},
    }};
    std::array<Character, 2> defenders{};
    int count = 0;
    for (int i = 0; i < match.seat_count && count < 2; ++i)
        if (match.teams[i] == defending) defenders[count++] = roster[i];
    if (count == 0) return std::nullopt;
    const int selection = count == 1 ? 0 : std::binomial_distribution<int>(1, .5)(rng);
    const auto index = static_cast<std::size_t>(defenders[selection]);
    if (index < quotes.size()) return quotes[index];
    if (!pack || index >= character_names.size()) return std::nullopt;
    const auto& pool = pack->characters[index - quotes.size()].death_quotes;
    if (pool.empty()) return std::nullopt;
    const auto& line = pool[std::uniform_int_distribution<std::size_t>(0, pool.size() - 1)(rng)];
    // The banner uses a wider font for one or two rows.
    auto wrap = [&](std::size_t width) {
        std::string result;
        std::string_view rest(line);
        while (rest.size() > width) {
            auto cut = rest.rfind(' ', width);
            if (cut == rest.npos || cut == 0) cut = width;
            result.append(rest.substr(0, cut)).push_back('\n');
            rest.remove_prefix(cut + (rest[cut] == ' '));
        }
        return result.append(rest);
    };
    auto wrapped = wrap(38);
    if (std::count(wrapped.begin(), wrapped.end(), '\n') < 2) wrapped = wrap(31);
    return GoalQuote{std::move(wrapped)};
}

}
