#pragma once

#include "match/arena.hpp"

#include <array>
#include <vector>
#include <optional>

namespace speedball {

struct Vec2 { float x{}, y{}; };
struct Body { Vec2 position, velocity, half; bool grounded{}; };
enum class PowerEdge { Press, Release };
struct SeatAction {
    float horizontal{};
    bool jump{};
    bool dive{};
    int dash{};
    std::vector<PowerEdge> power_edges;
};
enum class Mode { OneVsOne, TwoVsTwo };
enum class Side { Left, Right };
enum class Phase { Playing, Dissolving, GameOver };
enum class EventKind { Jump, Impact, OrbDeflection, Wrap, GoalCrossing, Death, Kickoff, PowerCatch, PowerLaunch };
enum class HeatCharge { Locked, Ready, Spent };
struct PowerAim { int seat; bool left; int elapsed_ticks{}; };
struct MatchEvent {
    EventKind kind;
    int seat{-1}; // Ball-only events have no seat.
    Side side{}; // Defending side for a goal crossing.
    Vec2 position{};
};
using TickEvents = std::vector<MatchEvent>;

struct BallMomentum {
    int hits{};
    bool wall_bonus_spent{};
};


struct JumpOrb { Vec2 position; Side side; int age_ticks{}; };

struct SideDash { int direction{}; int remaining_ticks{}; };
struct GroundSlide { int direction{}, ticks{}; };
struct SlideDust { Vec2 position; int direction{}, age_ticks{}; };

struct Match {
    arena::MapId map{};
    Mode mode{};
    Phase phase{};
    bool paused{};
    std::array<int, 2> segments{3, 3};
    std::optional<Side> winner;
    Side defending{};
    int dissolve_remaining{};
    int seat_count{};
    std::array<Body, 4> players{};
    std::array<std::optional<std::size_t>, 4> dropping_through{};
    std::array<Side, 4> teams{};
    Body ball{};
    BallMomentum ball_momentum{};
    std::vector<JumpOrb> jump_orbs;

    std::array<bool, 4> ball_contacts{};
    std::array<SideDash, 4> side_dashes{};
    std::array<GroundSlide, 4> ground_slides{};
    std::vector<SlideDust> slide_dust;
    std::optional<int> last_ball_touch, last_scorer;
    int consecutive_goals{};
    std::array<HeatCharge, 4> heat_charges{};
    std::array<int, 4> burn_ticks{};
    std::array<bool, 4> facing_left{}, power_taps{};
    std::optional<PowerAim> power_aim;
    bool straight_power_shot{};
    std::optional<int> exempt_shooter;
};

inline constexpr double tick_seconds = 1.0 / 60;
inline constexpr int jump_orb_diameter = 22;
inline constexpr int jump_orb_lifetime_ticks = 105;
inline constexpr int slide_dust_lifetime_ticks = 16;
inline constexpr int power_burn_ticks = 300;
inline constexpr int power_aim_ticks = 600;
inline constexpr float ball_speed_limit = 720.f;

inline constexpr int death_animation_ticks = 96;
inline constexpr int quip_display_ticks = death_animation_ticks + 90;
inline constexpr int death_message_ticks = 300;
inline constexpr int final_message_ticks = 78;
inline constexpr int dissolve_ticks = quip_display_ticks + death_message_ticks;
constexpr int goal_sequence_ticks(bool final_goal)
{
    return quip_display_ticks + (final_goal ? final_message_ticks : death_message_ticks);
}
Match make_match(Mode mode, arena::MapId map = arena::MapId::Default);
void reset_match(Match& match);
void set_paused(Match& match, bool paused);
void clear_power_taps(Match& match);
Vec2 power_aim_direction(const PowerAim& aim);
TickEvents step(Match& match, const std::array<SeatAction, 4>& actions);

}
