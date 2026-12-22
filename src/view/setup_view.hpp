#pragma once

#include "app/lobby.hpp"
#include "app/rivals.hpp"
#include "platform/window.hpp"

#include <string>
#include <vector>

namespace speedball {

inline constexpr int setup_render_scale = 4;
inline constexpr int bio_character_width = 3;
inline constexpr float bio_line_pitch = 5.5f;

struct SetupBadge { Rect bounds; std::string label; Side team{}; bool locked{}; };
struct SetupCard {
    Rect bounds, portrait, description_bounds;
    std::string_view name, description;
    std::vector<std::string_view> description_lines;
    std::array<SetupBadge, 4> badges;
    int badge_count{};
    int character{};
};
struct MapMarker { int player; arena::MapId map; Side team; bool locked; };
enum class ProfilePage { Picker, Create, Leaderboard };
enum class ProfileOrigin { Seat, TitleCreate, TitleSelect };
struct ProfilePanel {
    ProfileOrigin origin{ProfileOrigin::Seat};
    std::optional<InputId> owner;
    std::size_t first_saved() const { return origin == ProfileOrigin::Seat ? 2 : 1; }
    ProfilePage page{};
    int player{};
    std::vector<Profile> rows;
    std::size_t cursor{}, name_offset{};
    std::string draft, message;
    char glyph{'A'};
};
struct SetupFrame {
    std::optional<ProfilePanel> profiles;
    std::array<std::string, 4> player_labels;
    TitleChoice title_choice{TitleChoice::Local};
    std::string playing_as;
    std::optional<CpuSetup> cpu_setup;
    std::vector<Rival> rivals;
    int missing_player{};
    arena::MapId solo_map{};

    bool voting{};
    std::optional<arena::MapId> winner;
    std::vector<MapMarker> votes;
    bool title{}, ready{}, has_dlc{};
    int roster_page{};
    std::size_t bio_page{}, bio_pages{1};
    Mode mode{};
    std::array<SetupCard, 4> cards;
    std::array<std::string, 4> seat_status;
};
// Non-ASCII and unsupported ASCII scalars use <U-XXXX> (four or more uppercase hex digits).
// Offsets count original Unicode scalars; windows never split a fallback token.
struct ProfileNameWindow { std::string text; bool more{}; };
ProfileNameWindow profile_name_window(std::string_view name, std::size_t offset, std::size_t width);
std::size_t profile_name_width(const Profile& profile);
struct ProfileLine { float x, y, scale; std::string text; };
std::vector<ProfileLine> profile_lines(const ProfilePanel& panel);
SetupFrame make_setup_frame(const LobbyState& lobby, const DlcPack* pack = nullptr);

}
