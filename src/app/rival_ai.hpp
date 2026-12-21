#pragma once
#include "app/goal_banner.hpp"
namespace speedball {
struct RivalPitch { std::array<Body,4> players; std::array<Side,4> teams; int seat_count; Body ball; arena::MapId map; };
enum class Role { Pressure, Cover };
enum class Play { Defend, Finish, Recover, Cover, BreakOut, Attack, GuardLanding };
struct Opportunity { bool own_threat{}, reachable_finish{}, safe_possession{}, vertical_goal{}; float intercept_time{}; Vec2 target{}, threat_target{}; };
struct Intent { Play play{Play::Recover}; Vec2 target{}; };
RivalPitch visible_pitch(const Match&);
Opportunity assess(const RivalPitch&, int);
class RivalAI {
public:
 explicit RivalAI(Character character) : character_(character) {}
 SeatAction tick(const RivalPitch&, int, Role, const Vec2* support_target = nullptr, const Vec2* approach_target = nullptr);
 void observe(const RivalPitch&, int, const TickEvents&);
 void kickoff();
 Intent intent() const { return intent_; }
private:
 Character character_;
 Intent intent_{};
 int jump_cooldown_{}, follow_ticks_{};
 int dash_cooldown_{}, dive_cooldown_{};
 bool attacking_{}, dash_held_{}, dive_held_{}, jump_held_{}, layne_waiting_{};
 Vec2 jump_position_{};
 Vec2 last_position_{};
 int stalled_ticks_{};
 int chester_ticks_{}, chester_dash_ticks_{}, aerial_losses_{}, contest_gap_{};
 bool chester_impact_{}, chester_still_{}, contest_active_{}, contest_lost_{};
 float chester_impact_y_{};
 bool position_known_{};
};
}
