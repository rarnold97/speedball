#include "view/setup_view.hpp"

namespace speedball {

SetupFrame make_setup_frame(const LobbyState& lobby)
{
    constexpr std::array<std::string_view, 4> descriptions{
        "The psychologists couldn't understand him with their books and degrees. His gift of self has been raped, and his privacy raked. He is here to make his opponents a pile of them bones. Again.",
        "He knows you want what is on his mind. After a harsh breakup with his art-school girlfriend, he is feeling very dead and bloated. He feels like a creep, so he left on a southern train to treat his wounded hand.",
        "Plagued by stomach pain, he drinks Pennyroyal tea. Mosquitos and his lobito heavy on his mind, Kurt questions whether he is dumb or just happy. He just hopes he can finally find his friends, in his head, even if he thinks he is ugly.",
        "Chris Laments about how the seasons just roll on by, as he waits in solitude, like a stone. After falling through black days, hopes that one more time around, he might get it, in order to defeat the legendary spoonman."};
    SetupFrame frame{};
    frame.title = lobby.title;
    frame.mode = lobby.mode;
    frame.ready = ready(lobby);
    frame.voting = lobby.voting;
    frame.winner = lobby.winner;
    if (frame.voting) {
        for (int i = 0; i < 4; ++i) {
            const auto& seat = lobby.seats[i];
            if (seat.input && seat.team) frame.votes.push_back({i+1,seat.vote,*seat.team,seat.vote_locked});
        }
        return frame;
    }
    for (int i = 0; i < 4; ++i) {
        const int x = 5 + i % 2 * 157, y = 17 + i / 2 * 73;
        auto& card = frame.cards[i];
        card = {{x,y,153,71}, {x+2,y+9,30,30}, {x+33,y+13,117,39}, character_names[i], descriptions[i]};
        const auto columns = static_cast<std::size_t>(card.description_bounds.width / bio_character_width);
        auto remaining = card.description;
        while (!remaining.empty()) {
            auto length = remaining.size() <= columns ? remaining.size() : remaining.rfind(' ', columns);
            if (length == std::string_view::npos || length == 0) length = columns;
            card.description_lines.push_back(remaining.substr(0, length));
            remaining.remove_prefix(length);
            if (remaining.starts_with(' ')) remaining.remove_prefix(1);
        }
        const auto& seat = lobby.seats[i];
        const std::string number = "P" + std::to_string(i+1);
        if (!seat.input) {
            if (i < (lobby.mode == Mode::OneVsOne ? 2 : 4)) frame.seat_status[i] = number + " PRESS CONFIRM TO JOIN";
            continue;
        }
        const Side team = seat.team.value_or(seat.cursor_team);
        const char* team_name = team == Side::Left ? "PURPLE" : "GREEN";
        if (!seat.status.empty()) frame.seat_status[i] = number + " " + std::string(seat.status);
        else if (!seat.team) frame.seat_status[i] = number + " CHOOSE: " + team_name;
        else frame.seat_status[i] = number + (seat.locked ? " LOCKED" : " PICK A CHARACTER");
    }
    for (int i = 0; i < 4; ++i) {
        const auto& seat = lobby.seats[i];
        if (!seat.input || !seat.team) continue;
        auto& card = frame.cards[static_cast<int>(seat.character)];
        const int index = card.badge_count++;
        card.badges[index] = {
            {card.bounds.x + 4 + index % 2 * 72, card.bounds.y + 53 + index / 2 * 9, 70, 8},
            "P" + std::to_string(i+1) + " · " + (*seat.team == Side::Left ? "PURPLE" : "GREEN"),
            *seat.team, seat.locked};
    }
    return frame;
}

}
