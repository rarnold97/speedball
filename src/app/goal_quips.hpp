#pragma once

#include "app/goal_banner.hpp"

#include <algorithm>
#include <span>
#include <vector>

namespace speedball {

inline std::span<const std::string_view> quip_pool(Character character)
{
    static constexpr std::string_view layne[]{
        "Scary's on the wall",
        "Why did you hit me in the face ? Oww.",
        "You can't understand a user's mind.",
        "Why'd you slap me in the face ... Oww",
        "Have I gone too far to get home ?",
        "Im the man in the box",
        "Yeah, here come the rooster",
        "Next week, I turn 28",
        "Feed my eyes. Jesus Christ",
        "Hey your weak will won't help heal her heart",
        "As of now, I bet you've got me wrong",
        "I'm a riddle so strong, can you ccan't break me",
    };
    static constexpr std::string_view scott[]{
        "Friends don't mean a thing ...",
        "She was a happy girl the day that she left me",
        "All I got is time. Got no meaning, just a rhyme.",
        "Smoke a cigarette, and lie some more",
        "With all I've said and all that's dead for you, you lied, goodbye.",
        "I feel that time's a wasted go",
        "yeah, here comes the water",
        "Time to take her home, her dizzy head is conscience laden",
        "Time to wait too long, conversations kill",
        "Too much trippin and my soul's worn thin",
        "And I think I think too much ...",
        "Moderation is masturbation",
    };
    static constexpr std::string_view kurt[]{
        "Everyone is gay !",
        "Shouldve been a son",
        "Come as you are, as you were, as I want you to be",
        "A Mosquito, My Lobito!",
        "Polly wants a cracker. I think I should get off her first",
        "Rape me my friend, I'm not the only one",
        "I need an easy friend ...",
        "When I swear that I don't have a gun",
        "I like warm milk and laxatives.",
        "Grandma take me home, Grandma take me home ?",
        "Tell me, where did you sleep last night?",
        "It is now my duty to completely drain you.",
        "I'm on a plane, I can't complain",
    };
    static constexpr std::string_view chris[]{
        "Looking California, Feeling Minnesota.",
        "Call my name through the cream and I'll hear you scream again",
        "Come together with your hands, save me.",
        "Seize the day, pull the trigger. Drop the blade and watch the rolling heads.",
        "Show me the power child, I'd like to say: That I'm down on my knees today.",
        "Crack a smile and cut your mouth and drown in alcohol",
        "Arms held out in your Jesus Christ pose. Thorns and shroud like it's the coming of the lord.",
        "Nothing seems to kill me, no matter how hard I try. Nothing is closing my eyes.",
        "I don't mind stealing bread, but I'm going hungry...",
        "About as low as I can get; I'd leave but I can't forget",
        "I don't like what you've got me hangin from",
    };
    switch (character) {
    case Character::Layne: return layne;
    case Character::Scott: return scott;
    case Character::Kurt: return kurt;
    case Character::Chris: return chris;
    }
    return {};
}

class GoalQuips {
public:
    using Lines = std::array<std::string_view, 4>;

    void on_goal(const Match& match, const Roster& roster, std::mt19937& rng)
    {
        selected_ = {};
        for (int seat = 0; seat < match.seat_count; ++seat) {
            if (match.teams[seat] == match.defending) continue;
            auto& deck = decks_[seat];
            if (deck.character != roster[seat]) deck = Deck{roster[seat]};
            if (deck.remaining.empty()) {
                const auto pool = quip_pool(roster[seat]);
                deck.remaining.assign(pool.begin(), pool.end());
                std::ranges::shuffle(deck.remaining, rng);
                if (deck.remaining.size() > 1 && deck.remaining.back() == deck.last)
                    std::swap(deck.remaining.front(), deck.remaining.back());
            }
            selected_[seat] = deck.last = deck.remaining.back();
            deck.remaining.pop_back();
        }
    }

    Lines visible(const Match& match) const
    {
        const int elapsed = goal_sequence_ticks(match.winner.has_value()) - match.dissolve_remaining;
        return match.phase == Phase::Dissolving && elapsed < quip_display_ticks ? selected_ : Lines{};
    }

private:
    struct Deck {
        Character character{};
        std::vector<std::string_view> remaining{};
        std::string_view last{};
    };
    std::array<Deck, 4> decks_{};
    Lines selected_{};
};

}
