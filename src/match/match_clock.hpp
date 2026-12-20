#pragma once

#include "match/match.hpp"
#include <functional>

namespace speedball {

struct TickSource {
    std::array<bool, 4> cpu{};
    std::function<std::array<SeatAction, 4>(const Match&)> decide;
    std::function<void(const Match&, const TickEvents&)> observed;
};

struct MatchClock {
    double remainder{};
    std::array<bool, 4> pending_jump{};
    std::array<bool, 4> pending_dive{};
    std::array<int, 4> pending_dash{};
    std::array<std::vector<PowerEdge>, 4> pending_power;
    std::optional<Match> previous;
    TickEvents advance(Match& match, double seconds, std::array<SeatAction, 4> actions, const TickSource* source = nullptr);
    void pause(Match& match, bool paused);
};

}
