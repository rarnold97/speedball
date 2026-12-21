#include "app/cpu_setup.hpp"
#include "app/rivals.hpp"

#include <algorithm>
#include <random>

namespace speedball {

std::optional<Lineup> handle_cpu_menu(LobbyState& lobby, InputId input, MenuAction action, const DlcPack* pack)
{
    auto& setup = *lobby.cpu_setup;
    const int humans = setup.mode == Mode::OneVsOne ? 1 : 2;
    if (action == MenuAction::Disconnected) {
        for (int i = 0; i < humans; ++i) {
            if (lobby.seats[i].input == input) {
                lobby.seats[i].input.reset();
                setup.vacant[i] = true;
                lobby.winner.reset();
                for (auto& seat : lobby.seats) seat.vote_locked = false;
                break;
            }
        }
        return {};
    }
    if (std::any_of(setup.vacant.begin(), setup.vacant.begin() + humans, [](bool vacant) { return vacant; }))
        return {};
    if (setup.stage == CpuStage::Format) {
        if (lobby.seats[0].input != input) return {};
        if (action == MenuAction::Back) {
            lobby.cpu_setup.reset();
            lobby.seats = {};
            lobby.roster_page = 0;
            lobby.bio_page = 0;
            lobby.title = true;
        } else if (action == MenuAction::Left || action == MenuAction::Right ||
                   action == MenuAction::Up || action == MenuAction::Down) {
            setup.mode = setup.mode == Mode::OneVsOne ? Mode::TwoVsTwo : Mode::OneVsOne;
            if (setup.mode == Mode::OneVsOne) {
                lobby.seats[1] = {};
                setup.vacant[1] = false;
            }
        } else if (action == MenuAction::Confirm || action == MenuAction::Start) {
            lobby.seats[0].team = Side::Left;
            setup.stage = CpuStage::Humans;
        }
        return {};
    }
    if (setup.stage == CpuStage::Rivals) {
        if (lobby.seats[0].input != input) return {};
        if (action == MenuAction::Back) {
            if (setup.pick > 0) --setup.pick;
            else setup.stage = CpuStage::Humans;
        } else if (action == MenuAction::Left || action == MenuAction::Right ||
                   action == MenuAction::Up || action == MenuAction::Down) {
            const auto rivals = available_rivals(pack);
            auto current = std::ranges::find(rivals, setup.rivals[setup.pick], &Rival::character);
            int index = current == rivals.end() ? 0 : static_cast<int>(current - rivals.begin());
            const int delta = (action == MenuAction::Right || action == MenuAction::Down) ? 1 : -1;
            index = (index + delta + static_cast<int>(rivals.size())) % static_cast<int>(rivals.size());
            setup.rivals[setup.pick] = rivals[index].character;
        } else if (action == MenuAction::Confirm) {
            if (++setup.pick == humans) {
                setup.pick = humans - 1;
                setup.stage = CpuStage::Maps;
                lobby.voting = humans == 2;
                lobby.winner.reset();
                for (auto& seat : lobby.seats) { if (humans == 2) seat.vote = {}; seat.vote_locked = false; }
            }
        }
        return {};
    }
    if (setup.stage == CpuStage::Maps) {
        auto end = lobby.seats.begin() + humans;
        auto seat = std::find_if(lobby.seats.begin(), end, [&](const LobbySeat& s) { return s.input == input; });
        if (seat == end || lobby.winner) return {};
        if (action == MenuAction::Back) {
            if (seat->vote_locked) seat->vote_locked = false;
            else if (seat == lobby.seats.begin()) {
                setup.stage = CpuStage::Rivals;
                setup.pick = humans - 1;
                lobby.voting = false;
                lobby.winner.reset();
                for (auto& voter : lobby.seats) voter.vote_locked = false;
            }
            return {};
        }
        if (seat->vote_locked) return {};
        const int delta = (action == MenuAction::Right) - (action == MenuAction::Left);
        seat->vote = static_cast<arena::MapId>((static_cast<int>(seat->vote) + delta + arena::map_count) % arena::map_count);
        if (action != MenuAction::Confirm) return {};
        arena::MapId map = seat->vote;
        if (humans == 2) {
            seat->vote_locked = true;
            if (std::any_of(lobby.seats.begin(), end, [](const LobbySeat& s) { return !s.input || !s.vote_locked; })) return {};
            const auto leaders = vote_leaders(lobby);
            static std::mt19937 rng{std::random_device{}()};
            map = leaders[std::uniform_int_distribution<std::size_t>(0, leaders.size() - 1)(rng)];
            lobby.winner = map;
        }
        Lineup lineup{setup.mode};
        for (int i = 0; i < humans; ++i) {
            lineup.seats[i] = {*lobby.seats[i].input, i + 1, Side::Left, lobby.seats[i].character, lobby.seats[i].profile, false};
            lineup.seats[humans + i] = {{}, humans + i + 1, Side::Right, setup.rivals[i], std::nullopt, true};
        }
        lineup.map = map;
        return lineup;
    }
    if (setup.stage != CpuStage::Humans) return {};
    const int count = setup.mode == Mode::OneVsOne ? 1 : 2;
    auto end = lobby.seats.begin() + count;
    auto seat = std::find_if(lobby.seats.begin(), end, [&](const LobbySeat& s) { return s.input == input; });
    if (seat == end) {
        if (count == 2 && !lobby.seats[1].input && action == MenuAction::Confirm) {
            lobby.seats[1].input = input;
            lobby.seats[1].team = Side::Left;
        }
        return {};
    }
    if (action == MenuAction::Back) {
        if (seat->locked) seat->locked = false;
        else if (seat == lobby.seats.begin()) setup.stage = CpuStage::Format;
        return {};
    }
    if (seat->locked) return {};
    if (action == MenuAction::Confirm) {
        seat->locked = true;
        if (std::all_of(lobby.seats.begin(), end, [](const LobbySeat& s) { return s.input && s.locked; }))
            setup.stage = CpuStage::Rivals;
        return {};
    }
    LobbyState navigation = lobby;
    navigation.cpu_setup.reset();
    handle_menu(navigation, input, action, pack);
    const auto index = seat - lobby.seats.begin();
    lobby.seats[index] = navigation.seats[index];
    lobby.roster_page = navigation.roster_page;
    lobby.bio_page = navigation.bio_page;
    return {};
}

}
