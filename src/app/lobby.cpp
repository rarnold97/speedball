#include "app/lobby.hpp"

#include <algorithm>

namespace speedball {

std::vector<arena::MapId> vote_leaders(const LobbyState& lobby)
{
    std::array<int, arena::map_count> counts{};
    for (const auto& seat : lobby.seats)
        if (seat.input && seat.vote_locked) ++counts[static_cast<int>(seat.vote)];
    const int best = std::ranges::max(counts);
    std::vector<arena::MapId> leaders;
    for (int i = 0; best && i < arena::map_count; ++i)
        if (counts[i] == best) leaders.push_back(static_cast<arena::MapId>(i));
    return leaders;
}

bool ready(const LobbyState& lobby)
{
    const int capacity = lobby.mode == Mode::OneVsOne ? 1 : 2;
    std::array<int, 2> locked{};
    for (const auto& seat : lobby.seats)
        if (seat.input && seat.team && seat.locked) ++locked[*seat.team == Side::Right];
    return !lobby.title && locked[0] == capacity && locked[1] == capacity;
}

std::optional<Lineup> handle_menu(LobbyState& lobby, InputId input, MenuAction action, const DlcPack* pack)
{
    if (input.kind == InputKind::Keyboard && (input.instance < 0 || input.instance > 1)) return {};
    if (lobby.title) {
        if (action == MenuAction::Up || action == MenuAction::Down) {
            const int delta = action == MenuAction::Down ? 1 : -1;
            lobby.title_choice = static_cast<TitleChoice>((static_cast<int>(lobby.title_choice) + delta + 6) % 6);
        }
        if (lobby.title_choice == TitleChoice::Local && (action == MenuAction::Left || action == MenuAction::Right))
            lobby.mode = lobby.mode == Mode::OneVsOne ? Mode::TwoVsTwo : Mode::OneVsOne;
        if ((action == MenuAction::Confirm && (lobby.title_choice == TitleChoice::Local || lobby.title_choice == TitleChoice::Cpu)) ||
            (action == MenuAction::Start && lobby.title_choice == TitleChoice::Local)) {
            lobby.title = false;
            if (lobby.title_choice == TitleChoice::Cpu) {
                lobby.cpu_setup.emplace();
                lobby.seats[0].input = input;
            }
        }
        return {};
    }
    if (lobby.cpu_setup) return handle_cpu_menu(lobby, input, action, pack);
    auto seat = std::ranges::find(lobby.seats, std::optional{input}, &LobbySeat::input);
    if (seat == lobby.seats.end()) {
        const int joined = std::ranges::count_if(lobby.seats, [](const LobbySeat& s) { return s.input.has_value(); });
        if (action == MenuAction::Back && joined == 0) lobby.title = true;
        if (action == MenuAction::Confirm && joined < (lobby.mode == Mode::OneVsOne ? 2 : 4))
            std::ranges::find(lobby.seats, std::optional<InputId>{}, &LobbySeat::input)->input = input;
        return {};
    }
    if (action == MenuAction::Disconnected) {
        *seat = {};
        lobby.voting = false;
        lobby.winner.reset();
    } else if (lobby.voting) {
        if (lobby.winner) return {};
        if (action == MenuAction::Back) seat->vote_locked = false;
        if (!seat->vote_locked) {
            const int delta = (action == MenuAction::Right) - (action == MenuAction::Left);
            seat->vote = static_cast<arena::MapId>((static_cast<int>(seat->vote) + delta + arena::map_count) % arena::map_count);
            if (action == MenuAction::Confirm) seat->vote_locked = true;
        }
        if (std::ranges::any_of(lobby.seats, [](const LobbySeat& s){ return s.input && !s.vote_locked; })) return {};
        const auto leaders = vote_leaders(lobby);
        static std::mt19937 rng{std::random_device{}()};
        lobby.winner = leaders[std::uniform_int_distribution<std::size_t>(0, leaders.size()-1)(rng)];
        Lineup lineup{lobby.mode};
        int i = 0;
        for (Side team : {Side::Left, Side::Right})
            for (std::size_t j = 0; j < lobby.seats.size(); ++j) {
                const auto& selected = lobby.seats[j];
                if (selected.input && selected.team == team && selected.locked)
                    lineup.seats[i++] = {*selected.input, static_cast<int>(j + 1), team, selected.character, selected.profile};
            }
        lineup.map = *lobby.winner;
        return lineup;
    } else if (action == MenuAction::Back) {
        seat->status = {};
        if (seat->locked) seat->locked = false;
        else if (seat->team) seat->team.reset();
        else *seat = {};
    } else if (action == MenuAction::Start && ready(lobby)) {
        lobby.voting = true;
        lobby.winner.reset();
        for (auto& voter : lobby.seats) { voter.vote = {}; voter.vote_locked = false; }
    } else if (pack && action == MenuAction::BioPage) {
        ++lobby.bio_page;
    } else if (!seat->team) {
        if (action == MenuAction::Left || action == MenuAction::Right) {
            seat->cursor_team = action == MenuAction::Left ? Side::Left : Side::Right;
            seat->status = {};
        }
        if (action == MenuAction::Confirm) {
            const int capacity = lobby.mode == Mode::OneVsOne ? 1 : 2;
            if (std::ranges::count(lobby.seats, std::optional{seat->cursor_team}, &LobbySeat::team) < capacity) {
                seat->team = seat->cursor_team;
                seat->character = static_cast<Character>((pack ? lobby.roster_page * 4 : 0) + static_cast<int>(seat->character) % 4);
            }
            else seat->status = "TEAM FULL";
        }
    } else if (!seat->locked) {
        if (action == MenuAction::Confirm) { seat->locked = true; return {}; }
        if (action != MenuAction::Left && action != MenuAction::Right && action != MenuAction::Up && action != MenuAction::Down) return {};
        const int selected = static_cast<int>(seat->character);
        int index = selected % 4;
        int page = pack ? selected / 4 : 0;
        if (action == MenuAction::Left || action == MenuAction::Right) {
            const int direction = action == MenuAction::Left ? -1 : 1;
            const int columns = pack ? 4 : 2;
            const int column = page * 2 + index % 2;
            const int next = pack ? (column + direction + columns) % columns
                                  : std::clamp(column + direction, 0, columns - 1);
            page = next / 2;
            index = (index & 2) + next % 2;
        }
        if (action == MenuAction::Up) index &= 1;
        if (action == MenuAction::Down) index |= 2;
        seat->character = static_cast<Character>(index + page * 4);
        if (lobby.roster_page != page) {
            lobby.roster_page = page;
            lobby.bio_page = 0;
        }
    }
    return {};
}

}
