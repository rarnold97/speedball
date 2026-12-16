#pragma once

#include "app/goal_banner.hpp"
#include "platform/input.hpp"

namespace speedball {

struct DlcPack;
inline constexpr int lobby_seat_limit = 4;

enum class MenuAction { Left, Right, Up, Down, Confirm, Back, Start, Disconnected, RosterPage, BioPage };
struct LobbySeat {
    std::optional<InputId> input;
    std::optional<Side> team;
    Side cursor_team{};
    Character character{};
    bool locked{};
    std::string_view status;
    arena::MapId vote{};
    bool vote_locked{};
};
struct LobbyState { bool title{true}; Mode mode{}; std::array<LobbySeat, lobby_seat_limit> seats{}; bool voting{}; std::optional<arena::MapId> winner; int roster_page{}; std::size_t bio_page{}; };
struct LineupSeat { InputId input; int player{}; Side team{}; Character character{}; };
struct Lineup { Mode mode{}; std::array<LineupSeat, lobby_seat_limit> seats{}; arena::MapId map{}; };

std::vector<arena::MapId> vote_leaders(const LobbyState& lobby);
bool ready(const LobbyState& lobby);
std::optional<Lineup> handle_menu(LobbyState& lobby, InputId input, MenuAction action, const DlcPack* pack = nullptr);

}
