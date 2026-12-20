#pragma once
#include "app/lobby.hpp"
#include "app/rival_ai.hpp"

namespace speedball {
class RivalTeam {
public:
 explicit RivalTeam(const Lineup&);
 std::array<SeatAction,4> decide(const RivalPitch&);
 void observe(const RivalPitch&, const TickEvents&);
 void kickoff();
 Role role(int seat) const;
private:
 std::array<std::optional<RivalAI>,4> brains_{};
 std::optional<int> pressure_;
};
}
