#include "match/match_clock.hpp"

#include <algorithm>
#include <utility>

namespace speedball {

TickEvents MatchClock::advance(Match& match, double seconds, std::array<SeatAction, 4> actions, const TickSource* source)
{
    TickEvents all;
    if (match.paused || match.phase == Phase::GameOver) return all;
    for (std::size_t i = 0; i < actions.size(); ++i) {
        pending_jump[i] |= actions[i].jump && match.phase == Phase::Playing;
        pending_dive[i] |= actions[i].dive && match.phase == Phase::Playing;
        if (match.phase == Phase::Playing) {
            if (actions[i].dash != 0) pending_dash[i] = actions[i].dash;
            auto& queued = pending_power[i];
            queued.insert(queued.end(), actions[i].power_edges.begin(), actions[i].power_edges.end());
        }
    }
    remainder += std::clamp(seconds, 0.0, 8 * tick_seconds);
    while (remainder >= tick_seconds && match.phase != Phase::GameOver) {
        previous = match;
        for (std::size_t i = 0; i < actions.size(); ++i) {
            actions[i].jump = pending_jump[i];
            actions[i].dive = pending_dive[i];
            actions[i].dash = pending_dash[i];
            actions[i].power_edges = std::exchange(pending_power[i], {});
        }
        pending_jump = {};
        pending_dive = {};
        pending_dash = {};
        auto tick_actions = actions;
        if (source) {
            const auto cpu_actions = match.phase == Phase::Playing
                ? source->decide(match) : std::array<SeatAction, 4>{};
            for (int i = 0; i < match.seat_count; ++i)
                if (source->cpu[i]) tick_actions[i] = cpu_actions[i];
        }
        auto events = step(match, tick_actions);
        if (source && match.phase == Phase::Playing &&
            !std::ranges::any_of(events, [](const auto& e) { return e.kind == EventKind::Kickoff; }))
            source->observed(match, events);
        for (const auto& event : events) {
            if (event.kind == EventKind::Kickoff || event.kind == EventKind::GoalCrossing) previous = match;
            if (event.kind == EventKind::PowerCatch || event.kind == EventKind::PowerLaunch) {
                previous->ball = match.ball;
                previous->players[event.seat] = match.players[event.seat];
            }
            if (event.kind == EventKind::Wrap) {
                if (event.seat < 0) previous->ball = match.ball;
                else previous->players[event.seat] = match.players[event.seat];
            }
        }
        all.insert(all.end(), events.begin(), events.end());
        remainder -= tick_seconds;
        if (std::ranges::any_of(events, [](const auto& e) { return e.kind == EventKind::Kickoff; })) {
            // Hand control to the kickoff countdown before simulating the new rally.
            remainder = 0;
            break;
        }
    }
    return all;
}

void MatchClock::pause(Match& match, bool paused)
{
    if (match.paused == paused) return;
    set_paused(match, paused);
    *this = {};
}

}
