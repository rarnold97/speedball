#pragma once

#include "match/match.hpp"

namespace speedball {

enum class Sound { Jump, BallHit, Death, FredGoal };
enum class Music { None, Title, Lobby, GameOver, Match, MatchPaused };

inline std::optional<Sound> sound_for(EventKind event)
{
    switch (event) {
    case EventKind::Jump: return Sound::Jump;
    case EventKind::Impact: return Sound::BallHit;
    case EventKind::Death: return Sound::Death;
    default: return {};
    }
}

inline Music music_for(bool title, const Match* match)
{
    if (title) return Music::Title;
    if (!match) return Music::Lobby;
    if (match->phase == Phase::GameOver ||
        (match->phase == Phase::Dissolving && match->winner && match->dissolve_remaining <= final_message_ticks))
        return Music::GameOver;
    return match->paused ? Music::MatchPaused : Music::Match;
}

}
