#include "view/setup_view.hpp"

#include "app/dlc_pack.hpp"

#include <algorithm>

namespace speedball {

SetupFrame make_setup_frame(const LobbyState& lobby, const DlcPack* pack)
{
    constexpr std::array<std::string_view, 4> descriptions{
        "The psychologists couldn't understand him with their books and degrees. His gift of self has been raped, and his privacy raked. He is here to make his opponents a pile of them bones. Again.",
        "He knows you want what is on his mind. After a harsh breakup with his art-school girlfriend, he is feeling very dead and bloated. He feels like a creep, so he left on a southern train to treat his wounded hand.",
        "Plagued by stomach pain, he drinks Pennyroyal tea. Mosquitos and his lobito heavy on his mind, Kurt questions whether he is dumb or just happy. He just hopes he can finally find his friends, in his head, even if he thinks he is ugly.",
        "Chris Laments about how the seasons just roll on by, as he waits in solitude, like a stone. After falling through black days, hopes that one more time around, he might get it, in order to defeat the legendary spoonman."};
    SetupFrame frame{};
    frame.cpu_highlight = lobby.cpu_highlight;
    frame.cpu_setup = lobby.cpu_setup;
    frame.rivals = available_rivals(pack);
    frame.solo_map = lobby.seats[0].vote;
    if (lobby.cpu_setup) {
        frame.mode = lobby.cpu_setup->mode;
        const int humans = lobby.cpu_setup->mode == Mode::OneVsOne ? 1 : 2;
        for (int i = 0; i < humans; ++i)
            if (lobby.cpu_setup->vacant[i]) { frame.missing_player = i + 1; break; }
    }
    frame.has_dlc = pack != nullptr;
    frame.roster_page = pack ? lobby.roster_page : 0;
    frame.title = lobby.title;
    frame.mode = lobby.cpu_setup ? lobby.cpu_setup->mode : lobby.mode;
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
        card.character = i + frame.roster_page * 4;
        if (frame.roster_page) {
            const auto& character = pack->characters[i];
            card.name = character.bio_name.empty() ? character.name : character.bio_name;
            card.description = character.bio;
        }
        const auto columns = static_cast<std::size_t>(card.description_bounds.width / bio_character_width);
        auto remaining = card.description;
        while (!remaining.empty()) {
            auto length = remaining.size() <= columns ? remaining.size() : remaining.rfind(' ', columns);
            if (length == std::string_view::npos || length == 0) length = columns;
            card.description_lines.push_back(remaining.substr(0, length));
            remaining.remove_prefix(length);
            if (remaining.starts_with(' ')) remaining.remove_prefix(1);
        }
    }
    constexpr std::size_t lines_per_page = 7;
    for (const auto& card : frame.cards)
        frame.bio_pages = std::max(frame.bio_pages, (card.description_lines.size() + lines_per_page - 1) / lines_per_page);
    frame.bio_page = lobby.bio_page % frame.bio_pages;
    for (auto& card : frame.cards) {
        auto& lines = card.description_lines;
        if (lines.empty()) continue;
        const auto start = std::min(frame.bio_page, (lines.size()-1) / lines_per_page) * lines_per_page;
        lines.erase(lines.begin(), lines.begin() + start);
        if (lines.size() > lines_per_page) lines.resize(lines_per_page);
    }
    for (int i = 0; i < lobby_seat_limit; ++i) {
        const auto& seat = lobby.seats[i];
        const std::string number = "P" + std::to_string(i+1);
        if (!seat.input) {
            const int limit = lobby.cpu_setup ? (frame.mode == Mode::OneVsOne ? 1 : 2) : (lobby.mode == Mode::OneVsOne ? 2 : 4);
            if (i < limit) frame.seat_status[i] = number + (lobby.cpu_setup && lobby.cpu_setup->vacant[i] ? " CONFIRM TO REJOIN" : " PRESS CONFIRM TO JOIN");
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
        const int pick = static_cast<int>(seat.character);
        if (lobby.cpu_setup || (pack && pick / 4 != frame.roster_page))
            frame.seat_status[i] += ": " + std::string(pick < 4 ? character_names[pick] : std::string_view(pack->characters[pick % 4].name));
        if (pick / 4 != frame.roster_page) continue;
        auto& card = frame.cards[pick % 4];
        const int index = card.badge_count++;
        card.badges[index] = {
            {card.bounds.x + 4 + index % 2 * 72, card.bounds.y + 53 + index / 2 * 9, 70, 8},
            "P" + std::to_string(i+1) + " · " + (*seat.team == Side::Left ? "PURPLE" : "GREEN"),
            *seat.team, seat.locked};
    }
    return frame;
}

}
