#include "app/rival_team.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace speedball {
RivalTeam::RivalTeam(const Lineup& lineup)
{
 const int count = lineup.mode == Mode::OneVsOne ? 2 : 4;
 for (int i=0; i<count; ++i)
  if (lineup.seats[i].cpu) brains_[i].emplace(lineup.seats[i].character);
}

std::array<SeatAction,4> RivalTeam::decide(const RivalPitch& pitch)
{
 std::array<Opportunity,4> opportunities{};
 std::array<float,4> scores{};
 std::array<Vec2,4> approaches{};
 int best=-1;
 for (int i=0; i<pitch.seat_count && i<4; ++i) if (brains_[i]) {
  const auto o=assess(pitch,i);
  opportunities[i]=o;
  const auto& p=pitch.players[i];
  float score;
  if (o.own_threat) score=std::hypot(p.position.x-o.threat_target.x,p.position.y-o.threat_target.y)/100.f-100.f;
  else {
   constexpr float horizon=.35f;
   Vec2 intercept{std::clamp(pitch.ball.position.x+pitch.ball.velocity.x*horizon,arena::field.left+pitch.ball.half.x,arena::field.right-pitch.ball.half.x),
                  std::clamp(pitch.ball.position.y+pitch.ball.velocity.y*horizon-(pitch.ball.grounded ? 0.f : 112.f*horizon*horizon),arena::field.bottom+pitch.ball.half.y,arena::field.top-pitch.ball.half.y)};
   const float gx=o.target.x-intercept.x, gy=o.target.y-intercept.y;
   const float length=std::max(1.f,std::hypot(gx,gy));
   const float clearance=p.half.x+pitch.ball.half.x+5.f;
   Vec2 approach{intercept.x-gx/length*clearance,intercept.y-gy/length*clearance};
   approaches[i]=approach;
   bool blocked=false;
   const float side=(p.position.x-intercept.x)*gx+(p.position.y-intercept.y)*gy;
   score=std::hypot(p.position.x-approach.x,p.position.y-approach.y)/100.f;
   if (side>0.f && !o.vertical_goal) {
    const float offset=p.half.y+pitch.ball.half.y+4.f;
    const float upper=std::hypot(p.position.x-intercept.x,p.position.y-(intercept.y+offset))+std::hypot(approach.x-intercept.x,approach.y-(intercept.y+offset));
    const float lower=std::hypot(p.position.x-intercept.x,p.position.y-(intercept.y-offset))+std::hypot(approach.x-intercept.x,approach.y-(intercept.y-offset));
    score=std::max(score,std::min(upper,lower)/100.f);
    if ((gx>0.f && intercept.x+clearance>arena::field.right) || (gx<0.f && intercept.x-clearance<arena::field.left)) score+=10.f;
   }
   for (const auto& solid:arena::layout(pitch.map).solids) {
    for (int n=1;n<10;++n) {
     const float t=n/10.f, x=p.position.x+(approach.x-p.position.x)*t, y=p.position.y+(approach.y-p.position.y)*t;
     if (x+p.half.x>solid.left && x-p.half.x<solid.right && y+p.half.y>solid.bottom && y-p.half.y<solid.top) { score+=.75f; blocked=true; break; }
    }
   }
   if (o.reachable_finish && o.safe_possession && !blocked && side<=0.f) score-=10.f;
  }
  scores[i]=score;
  if (best<0 || score<scores[best]) best=i;
 }
 if (best>=0) {
  if (!pressure_ || *pressure_>=pitch.seat_count || !brains_[*pressure_] || scores[best]+.15f<scores[*pressure_]) pressure_=best;
 } else pressure_.reset();
 std::array<SeatAction,4> actions{};
 for (int i=0; i<pitch.seat_count && i<4; ++i) if (brains_[i]) {
  const auto o=opportunities[i];
  if (role(i)==Role::Pressure) {
   const bool moving=!o.own_threat && std::abs(pitch.ball.velocity.x)>30.f;
   actions[i]=brains_[i]->tick(pitch,i,Role::Pressure,nullptr,moving ? &approaches[i] : nullptr);
  }
  else {
   const auto& p=pitch.players[i];
   const float direction=o.target.x>=pitch.ball.position.x ? 1.f : -1.f;
   const float offset=o.own_threat ? 35.f : -35.f;
   const float projected_x=pitch.ball.position.x+pitch.ball.velocity.x*.35f;
   Vec2 target{std::clamp(projected_x+direction*offset,arena::field.left+p.half.x,arena::field.right-p.half.x),p.position.y};
   for (const auto& solid:arena::layout(pitch.map).solids) {
    if (p.position.y+p.half.y<=solid.bottom || p.position.y-p.half.y>=solid.top) continue;
    if (p.position.x+p.half.x<=solid.left && target.x+p.half.x>solid.left)
     target.x=std::max(p.position.x,solid.left-p.half.x-1.f);
    else if (p.position.x-p.half.x>=solid.right && target.x-p.half.x<solid.right)
     target.x=std::min(p.position.x,solid.right+p.half.x+1.f);
   }
   actions[i]=brains_[i]->tick(pitch,i,Role::Cover,&target);
  }
 }
 return actions;
}
void RivalTeam::observe(const RivalPitch& pitch, const TickEvents& events)
{
 for (int i=0;i<pitch.seat_count && i<4;++i) if (brains_[i]) brains_[i]->observe(pitch,i,events);
}
void RivalTeam::kickoff()
{
 pressure_.reset();
 for (auto& brain:brains_) if (brain) brain->kickoff();
}
Role RivalTeam::role(int seat) const { return pressure_ && *pressure_==seat ? Role::Pressure : Role::Cover; }
}
