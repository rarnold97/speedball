#pragma once

#include "app/goal_banner.hpp"

#include <string_view>
#include <vector>

namespace speedball {
struct DlcPack;
struct Rival {
    Character character;
    std::string_view style, habit;
    bool operator==(const Rival&) const = default;
};

inline std::vector<Rival> available_rivals(const DlcPack* pack)
{
    std::vector<Rival> result;
    result.push_back({Character::Layne, "patient striker", "Waits for a high loose ball to land before lining up a grounded shot."});
    if (pack) result.push_back({Character::Fred, "dash chaser", "Dashes early when a loose ball comes within horizontal reach."});
    result.push_back({Character::Kurt, "counterattacker", "Guards the lane under pressure but breaks out when you overrun the ball or leave it free."});
    if (pack) result.push_back({Character::Trent, "rebound hunter", "Covers the projected rebound instead of chasing the wall impact."});
    result.push_back({Character::Scott, "aerial challenger", "Chains jumps to intercept high balls even in midfield."});
    if (pack) result.push_back({Character::Chester, "second-touch attacker", "Pops the ball with a grounded dash and jumps only after it rises."});
    result.push_back({Character::Chris, "pressure player", "Cuts off your next touch and saves the dash until you commit."});
    if (pack) result.push_back({Character::Maynard, "adaptive closer", "After repeated aerial losses, guards the landing until you switch to ground play."});
    return result;
}
}
