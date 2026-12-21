#include "app/rival_ai.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace speedball {
RivalPitch visible_pitch(const Match& m) { return {m.players, m.teams, m.seat_count, m.ball, m.map}; }

Opportunity assess(const RivalPitch& pitch, int seat)
{
 Opportunity result{};
 const auto& p = pitch.players[seat];
 const auto& ball = pitch.ball;
 const auto& layout = arena::layout(pitch.map);
 const bool right = pitch.teams[seat] == Side::Right;
 float best = std::numeric_limits<float>::max();
 bool target_clear = false;
 float earliest_threat = std::numeric_limits<float>::max();
 float supported_until = 0.f;
 if (ball.grounded && ball.velocity.y <= 0.f) {
  const float feet=ball.position.y-ball.half.y;
  if (std::abs(feet-arena::field.bottom)<.1f) {
   supported_until=std::numeric_limits<float>::infinity();
   for (const auto& warp:layout.warps) if (warp.floor_ceiling) {
    const float entry=ball.velocity.x>0 ? warp.low+ball.half.x : warp.high-ball.half.x;
    if (ball.position.x>=warp.low+ball.half.x && ball.position.x<=warp.high-ball.half.x) supported_until=0.f;
    else if (ball.velocity.x!=0 && (entry-ball.position.x)/ball.velocity.x>0)
     supported_until=std::min(supported_until,(entry-ball.position.x)/ball.velocity.x);
   }
  }
  for (const auto& solid:layout.solids) if (std::abs(feet-solid.top)<.1f && ball.position.x+ball.half.x>solid.left && ball.position.x-ball.half.x<solid.right) {
   float until=std::numeric_limits<float>::infinity();
   if (ball.velocity.x>0) until=(solid.right+ball.half.x-ball.position.x)/ball.velocity.x;
   else if (ball.velocity.x<0) until=(solid.left-ball.half.x-ball.position.x)/ball.velocity.x;
   supported_until=std::max(supported_until,until);
  }
 }
 const auto projected_y = [&](float t) {
  if (t<=supported_until) return ball.position.y;
  const float airborne=t-supported_until;
  return ball.position.y+ball.velocity.y*airborne-112.f*airborne*airborne;
 };
 for (const auto& goal : layout.goals) {
  const bool own = goal.defending_right == right;
  const bool horizontal = arena::horizontal(goal.edge);
  const float along = horizontal ? ball.position.y : ball.position.x;
  const float speed = horizontal ? ball.velocity.y : ball.velocity.x;
  const float across = horizontal ? ball.position.x : ball.position.y;
  const float across_speed = horizontal ? ball.velocity.x : ball.velocity.y;
  const float direction = goal.edge == arena::Edge::Left || goal.edge == arena::Edge::Floor ? -1.f : 1.f;
  if (own && speed * direction > 10.f) {
   const float contact_plane = goal.plane - direction*(horizontal ? ball.half.y : ball.half.x);
   float t = (contact_plane - along) / speed;
   if (horizontal) {
    const float discriminant = speed*speed - 448.f*(contact_plane-along);
    t = discriminant < 0.f ? -1.f : (speed-std::sqrt(discriminant))/224.f;
   }
   const float crossing = horizontal ? across + across_speed*t : projected_y(t);
   const float half = horizontal ? ball.half.x : ball.half.y;
   bool blocked = false;
   if (t > 0 && t < 1.2f) for (int n=1;n<32 && !blocked;++n) {
    const float elapsed = t*n/32.f;
    const float x = ball.position.x+ball.velocity.x*elapsed;
    const float y = projected_y(elapsed);
    for (const auto& solid : layout.solids)
     if (x+ball.half.x>solid.left && x-ball.half.x<solid.right && y+ball.half.y>solid.bottom && y-ball.half.y<solid.top) { blocked = true; break; }
   }
   if (!blocked && t > 0 && t < 1.2f && crossing >= goal.low + half && crossing <= goal.high - half && t<earliest_threat) {
    earliest_threat=t; result.own_threat=true;
    result.threat_target=horizontal ? Vec2{crossing,contact_plane} : Vec2{contact_plane,crossing};
   }
  }
  if (!own) {
   Vec2 target = horizontal ? Vec2{(goal.low + goal.high)/2, goal.plane} : Vec2{goal.plane,(goal.low + goal.high)/2};
   const float d = std::hypot(target.x-ball.position.x,target.y-ball.position.y);
   Vec2 contact=target;
   if (horizontal) contact.y-=direction*ball.half.y; else contact.x-=direction*ball.half.x;
   bool clear = true;
   for (int n=1;n<32 && clear;++n) {
    const float f=n/32.f;
    const float x=ball.position.x+(contact.x-ball.position.x)*f;
    const float y=ball.position.y+(contact.y-ball.position.y)*f;
    for (const auto& solid : layout.solids)
     if (x+ball.half.x>solid.left && x-ball.half.x<solid.right && y+ball.half.y>solid.bottom && y-ball.half.y<solid.top) { clear=false; break; }
   }
   if ((clear && !target_clear) || (clear == target_clear && d < best)) { best = d; result.target = target; target_clear = clear; result.vertical_goal = horizontal; }
  }
 }
 const float dx = ball.position.x-p.position.x, dy = ball.position.y-p.position.y;
 result.intercept_time = std::hypot(dx,dy)/100.f;
 result.reachable_finish = target_clear && best < 65.f && std::hypot(dx,dy) < 35.f;
 result.safe_possession = true;
 for (int i=0; i<pitch.seat_count; ++i) if (pitch.teams[i] != pitch.teams[seat] && std::hypot(pitch.players[i].position.x-ball.position.x,pitch.players[i].position.y-ball.position.y) < 24.f) result.safe_possession = false;
 return result;
}
SeatAction RivalAI::tick(const RivalPitch& pitch, int seat, Role role, const Vec2* support_target, const Vec2* approach_target)
{
 SeatAction action{};
 if (seat < 0 || seat >= pitch.seat_count) return action;
 if (jump_cooldown_ > 0) --jump_cooldown_;
 if (follow_ticks_ > 0) --follow_ticks_;
 if (dash_cooldown_ > 0) --dash_cooldown_;
 if (dive_cooldown_ > 0) --dive_cooldown_;
 const auto opportunity = assess(pitch,seat);
 const auto& p = pitch.players[seat];
 const auto& ball = pitch.ball;
 if (chester_ticks_ > 0) --chester_ticks_;
 if (chester_dash_ticks_ > 0 && --chester_dash_ticks_ == 0 && !chester_impact_) chester_ticks_=0;
 chester_still_=ball.grounded && std::hypot(ball.velocity.x,ball.velocity.y)<1.f;
 if (character_ == Character::Chester && (role != Role::Pressure || opportunity.own_threat)) { chester_ticks_=0; chester_impact_=false; }
 if (!position_known_ || (role == Role::Cover && support_target && std::hypot(p.position.x-support_target->x,p.position.y-support_target->y) <= 3.f) || std::hypot(p.position.x-last_position_.x,p.position.y-last_position_.y) > 3.f) {
  last_position_ = p.position; stalled_ticks_ = 0; position_known_ = true;
 } else ++stalled_ticks_;
 const float goal_x=opportunity.target.x-ball.position.x, goal_y=opportunity.target.y-ball.position.y;
 const float direction = goal_x >= 0 ? 1.f : -1.f;
 const bool vertical_goal = opportunity.vertical_goal;
 const float dx = ball.position.x-p.position.x, dy = ball.position.y-p.position.y;
 if (role == Role::Cover && support_target) {
  attacking_ = false;
  intent_ = {Play::Cover, *support_target};
 } else if (opportunity.own_threat) {
  attacking_ = false;
  intent_ = {Play::Defend, opportunity.threat_target};
 } else if (stalled_ticks_ > 120) {
  attacking_ = false;
  intent_ = {Play::Recover, {std::clamp(p.position.x-direction*30.f,arena::field.left+8.f,arena::field.right-8.f),p.position.y}};
  for (const auto& solid : arena::layout(pitch.map).solids)
   if (intent_.target.x+p.half.x>solid.left && intent_.target.x-p.half.x<solid.right && intent_.target.y+p.half.y>solid.bottom && intent_.target.y-p.half.y<solid.top)
    intent_.target.x=std::clamp(p.position.x+direction*30.f,arena::field.left+p.half.x,arena::field.right-p.half.x);
 } else if (p.position.x < arena::field.left || p.position.x > arena::field.right || p.position.y > arena::field.top) {
  attacking_ = false;
  intent_ = {Play::Recover, {std::clamp(p.position.x, arena::field.left+16.f, arena::field.right-16.f), arena::field.top-20.f}};
 } else if (role == Role::Pressure && character_ == Character::Kurt && !opportunity.safe_possession && [&] {
  for (int i=0; i<pitch.seat_count; ++i) if (pitch.teams[i]!=pitch.teams[seat] && std::hypot(pitch.players[i].position.x-ball.position.x,pitch.players[i].position.y-ball.position.y)<24.f && (pitch.players[i].position.x-ball.position.x)*direction < -5.f) return true;
  return false;
 }()) {
  attacking_ = true;
  intent_ = {Play::BreakOut, {ball.position.x+direction*12.f, ball.position.y}};
 } else if (role == Role::Cover || !opportunity.safe_possession) {
  attacking_ = false;
  intent_ = {Play::Cover, {ball.position.x-direction*35.f, ball.position.y}};
 } else {
  const float clearance = (p.position.x - ball.position.x) * -direction;
  if (clearance < 7.f) attacking_ = false;
  if (!attacking_ && clearance > 14.f && p.grounded && p.position.y > ball.position.y-14.f) attacking_ = true;
  intent_ = {opportunity.reachable_finish ? Play::Finish : Play::Attack,
             {ball.position.x + (vertical_goal ? std::clamp(goal_x, -8.f, 8.f) : direction * (attacking_ ? 8.f : -18.f)), ball.position.y + (vertical_goal ? (goal_y > 0 ? 8.f : -8.f) : 0.f)}};
 }
 if (character_ == Character::Maynard && role == Role::Pressure && intent_.play == Play::Cover && aerial_losses_ >= 2) {
  const float time = std::clamp((ball.velocity.y + std::sqrt(std::max(0.f, ball.velocity.y*ball.velocity.y + 448.f*std::max(0.f,ball.position.y-arena::field.bottom-ball.half.y))))/224.f, 0.f, 1.f);
  intent_ = {Play::GuardLanding, {std::clamp(ball.position.x+ball.velocity.x*time, arena::field.left+p.half.x, arena::field.right-p.half.x), arena::field.bottom+p.half.y}};
 }
 if (character_ == Character::Layne) {
  if (ball.grounded || opportunity.reachable_finish || opportunity.own_threat || role != Role::Pressure) layne_waiting_=false;
  else if (ball.position.y > p.position.y+15.f) layne_waiting_=true;
  if (layne_waiting_ && intent_.play==Play::Attack) { attacking_=false; intent_.target.x=ball.position.x-direction*20.f; }
 }
 bool rebound_selected=false;
 if (character_ == Character::Trent && role == Role::Pressure && intent_.play == Play::Attack && std::abs(ball.velocity.x)>40.f) {
  const float wall_direction = ball.velocity.x>0 ? 1.f : -1.f;
  const float wall = wall_direction>0 ? arena::field.right-ball.half.x : arena::field.left+ball.half.x;
  const float time=(wall-ball.position.x)/ball.velocity.x;
  const float y=ball.position.y+ball.velocity.y*time-112.f*time*time;
  bool opening=false;
  for (const auto& goal:arena::layout(pitch.map).goals)
   if (!arena::horizontal(goal.edge) && ((goal.edge==arena::Edge::Right)==(wall_direction>0)) && y>=goal.low-ball.half.y && y<=goal.high+ball.half.y) opening=true;
  for (const auto& warp:arena::layout(pitch.map).warps)
   if (!warp.floor_ceiling && y>=warp.low-ball.half.y && y<=warp.high+ball.half.y) opening=true;
  bool blocked=false;
  if (time>0.f && time<.6f) {
   const float peak_t=std::clamp(ball.velocity.y/224.f,0.f,time);
   const float peak_y=ball.position.y+ball.velocity.y*peak_t-112.f*peak_t*peak_t;
   blocked=peak_y>=arena::field.top-ball.half.y || std::min(ball.position.y,y)<=arena::field.bottom+ball.half.y;
  }
  if (time>0.f && time<.6f) for (int n=1;n<=32 && !blocked;++n) {
   const float t=time*n/32.f;
   const float x=ball.position.x+ball.velocity.x*t;
   const float py=ball.position.y+ball.velocity.y*t-112.f*t*t;
   for (const auto& solid:arena::layout(pitch.map).solids)
    if (x+ball.half.x>solid.left && x-ball.half.x<solid.right && py+ball.half.y>solid.bottom && py-ball.half.y<solid.top) { blocked=true; break; }
  }
  if (!opening && !blocked && time>0.f && time<.6f && y>arena::field.bottom+ball.half.y && y<arena::field.top-ball.half.y) {
   rebound_selected=true;
   intent_.target={wall-wall_direction*std::abs(ball.velocity.x)*.2f,std::clamp(y+ball.velocity.y*.2f-112.f*.04f,arena::field.bottom+p.half.y,arena::field.top-p.half.y)};
  }
 }
 if (intent_.play == Play::Recover) for (const auto& corner : arena::layout(pitch.map).corners) {
  float x=intent_.target.x+corner.sx*p.half.x-corner.cx, y=intent_.target.y+corner.sy*p.half.y-corner.cy;
  const float distance=std::hypot(x,y);
  if (x*corner.sx>0 && y*corner.sy>0 && distance>corner.radius) {
   intent_.target.x=corner.cx-corner.sx*p.half.x+x*(corner.radius-.1f)/distance;
   intent_.target.y=corner.cy-corner.sy*p.half.y+y*(corner.radius-.1f)/distance;
  }
 }
 if (character_ == Character::Chris && role == Role::Pressure && intent_.play == Play::Cover) {
  float nearest=24.f;
  for (int i=0;i<pitch.seat_count;++i) if (pitch.teams[i]!=pitch.teams[seat]) {
   const auto& rival=pitch.players[i];
   const float distance=std::hypot(rival.position.x-ball.position.x,rival.position.y-ball.position.y);
   if (distance<nearest) {
    nearest=distance;
    intent_.target={ball.position.x-direction*12.f+std::clamp(rival.velocity.x*.05f,-6.f,6.f),ball.position.y};
   }
  }
 }
 action.horizontal = intent_.target.x > p.position.x+3.f ? 1.f : intent_.target.x < p.position.x-3.f ? -1.f : 0.f;
 const bool pursuing = (intent_.play == Play::Attack || intent_.play == Play::Finish || intent_.play == Play::BreakOut);
 const float clearance = (p.position.x - ball.position.x) * -direction;
 if (!rebound_selected && follow_ticks_==0 && (intent_.play == Play::Attack || intent_.play == Play::Finish) && !vertical_goal && !attacking_ && clearance < 18.f && std::abs(dx)<55.f && p.position.y<ball.position.y+26.f)
  action.horizontal = -direction;
 if (follow_ticks_>0 && role==Role::Pressure && !opportunity.own_threat && opportunity.safe_possession && (intent_.play==Play::Attack || intent_.play==Play::Finish)) action.horizontal=direction;
 if (approach_target && role==Role::Pressure && !opportunity.own_threat && (intent_.play==Play::Attack || intent_.play==Play::Finish))
  action.horizontal=approach_target->x>p.position.x+3.f ? 1.f : approach_target->x<p.position.x-3.f ? -1.f : 0.f;
 // Reach an elevated target from outside an intervening platform, not through its underside.
 bool under_platform = false, clear_platform_edge = false;
 if (pursuing && ball.position.y > p.position.y + 15.f) {
  const arena::Box* lower = nullptr;
  for (const auto& solid : arena::layout(pitch.map).solids) {
   if (!solid.droppable || p.position.y-p.half.y >= solid.top-1.f || ball.position.y-ball.half.y <= solid.top+8.f ||
       ball.position.x < solid.left || ball.position.x > solid.right ||
       p.position.x < solid.left-p.half.x-24.f || p.position.x > solid.right+p.half.x+24.f) continue;
   if (!lower || solid.top < lower->top) lower=&solid;
  }
  if (lower) {
   under_platform=true;
   const bool left=p.position.x < (lower->left+lower->right)*.5f;
   const float edge=left ? lower->left-p.half.x-10.f : lower->right+p.half.x+10.f;
   action.horizontal=edge > p.position.x+3.f ? 1.f : edge < p.position.x-3.f ? -1.f : 0.f;
   clear_platform_edge=left ? p.position.x+p.half.x < lower->left-2.f : p.position.x-p.half.x > lower->right+2.f;
  }
 }
 bool obstacle = false;
 for (const auto& solid : arena::layout(pitch.map).solids) {
  const float edge = action.horizontal > 0 ? solid.left : solid.right;
  if (action.horizontal != 0 && (edge-p.position.x)*action.horizontal >= 0 && (edge-p.position.x)*action.horizontal < p.half.x+5 && p.position.y-p.half.y < solid.top && p.position.y+p.half.y > solid.bottom) obstacle = true;
 }
 const bool need_height = (dy > 2.f || (!attacking_ && clearance < 18.f && p.position.y < ball.position.y+32.f)) && std::abs(dx)<95.f;
 bool warp_up=false;
 if (pursuing && p.position.y>arena::field.top-35.f && ball.position.y<arena::field.bottom+35.f)
  for (const auto& warp : arena::layout(pitch.map).warps)
   if (warp.floor_ceiling && p.position.x-p.half.x>=warp.low && p.position.x+p.half.x<=warp.high) warp_up=true;
 bool drop=false;
 if (pursuing && p.grounded && dy < -20.f)
  for (const auto& solid : arena::layout(pitch.map).solids)
   if (solid.droppable && std::abs(p.position.y-p.half.y-solid.top)<1.f && p.position.x+p.half.x>solid.left && p.position.x-p.half.x<solid.right) drop=true;
 const bool wait_for_landing = layne_waiting_ && !warp_up;
 const bool unreachable_aerial = character_ == Character::Scott && !opportunity.reachable_finish && !obstacle && !warp_up && (dy > 120.f || (dx*ball.velocity.x>0.f && std::abs(ball.velocity.x)>140.f) || (dy > 0.f && dy < 20.f));
 const bool chester_rise = character_ == Character::Chester && chester_ticks_>0 && chester_impact_ && ball.velocity.y>0.f && ball.position.y>chester_impact_y_+2.f && std::abs(dx)<70.f && dy>0.f && dy<100.f && opportunity.safe_possession;
 const bool want_jump = (!under_platform || clear_platform_edge) && (character_ != Character::Chester || chester_ticks_==0 || chester_rise) && !wait_for_landing && !unreachable_aerial && ((pursuing && need_height && p.position.y < ball.position.y-5.f) || obstacle || (pursuing && vertical_goal && goal_y > 0 && opportunity.reachable_finish) || warp_up);
 if (chester_rise) { jump_held_=false; jump_cooldown_=0; }
 if (jump_held_ && std::hypot(p.position.x-jump_position_.x,p.position.y-jump_position_.y) > 5.f) jump_held_=false;
 if (!want_jump) jump_held_=false;
 if (want_jump && !jump_held_ && jump_cooldown_ == 0) {
  jump_held_=true; jump_position_=p.position;
  action.jump = true; jump_cooldown_ = 25;
  for (const auto& cloud : arena::layout(pitch.map).clouds)
   if (p.position.x >= cloud.left && p.position.x <= cloud.right && p.position.y >= cloud.bottom && p.position.y <= cloud.top) jump_cooldown_ = 12;
 }
 const bool dash_viable = role == Role::Pressure && !opportunity.own_threat && p.grounded && std::abs(dy)<8.f && dx*direction>20.f && dx*direction<40.f && p.velocity.x*direction<120.f && (character_==Character::Chester || std::hypot(ball.velocity.x,ball.velocity.y)>5.f);
 bool human_commit = false;
 for (int i=0;i<pitch.seat_count;++i) if (pitch.teams[i]!=pitch.teams[seat]) {
  const auto& rival=pitch.players[i];
  const float rx=ball.position.x-rival.position.x, ry=ball.position.y-rival.position.y;
  if (std::hypot(rx,ry)<40.f && rival.velocity.x*rx+rival.velocity.y*ry>600.f) human_commit=true;
 }
 const bool signature_dash = dash_viable && ((character_ == Character::Chester && opportunity.safe_possession && chester_still_ && goal_y>0.f) || (character_ == Character::Fred && opportunity.safe_possession) || (character_ == Character::Chris && human_commit));
 const bool want_dash = !layne_waiting_ && (signature_dash || (!opportunity.own_threat && character_ != Character::Chris && (character_ != Character::Fred || opportunity.reachable_finish) && attacking_ && p.grounded && !ball.grounded && std::abs(dy)<8.f && dx*direction>20.f && dx*direction<40.f));
 if (want_dash && !dash_held_ && dash_cooldown_==0) { action.dash=static_cast<int>(direction); dash_cooldown_=90; if (character_==Character::Chester && ball.grounded) { chester_ticks_=45; chester_dash_ticks_=9; chester_impact_=false; } }
 dash_held_ = want_dash;
 const bool want_dive = pursuing && !warp_up && (drop || (!p.grounded && std::abs(dx)<12.f && (dy < -35.f || (vertical_goal && goal_y < 0 && opportunity.reachable_finish && dy < 0))));
 if (want_dive && !dive_held_ && dive_cooldown_==0) {
  action.dive=true;
  if (action.jump) { action.jump=false; jump_held_=false; jump_cooldown_=0; }
  dive_cooldown_=60;
 }
 dive_held_ = want_dive;
 if (chester_rise && action.jump) { chester_ticks_=0; chester_impact_=false; }
 return action;
}
void RivalAI::observe(const RivalPitch& pitch, int seat, const TickEvents& events) {
 if (seat<0 || seat>=pitch.seat_count) return;
 const auto& p=pitch.players[seat];
 const auto& ball=pitch.ball;
 if (character_==Character::Chester && chester_ticks_>0) {
  for (const auto& event:events) if (event.kind==EventKind::Impact) {
   if (event.seat==seat) {
    if (chester_dash_ticks_>0 && chester_still_ && !ball.grounded && ball.velocity.y>100.f && std::abs(ball.velocity.x)<1.f) { chester_impact_=true; chester_impact_y_=ball.position.y; }
    else { chester_ticks_=0; chester_impact_=false; }
    chester_dash_ticks_=0;
   }
   else if (event.seat>=0 && event.seat!=seat) { chester_ticks_=0; chester_impact_=false; break; }
  }
 }
 if (character_==Character::Maynard) {
  bool rival_near=false, ground_play=false;
  for (int i=0;i<pitch.seat_count;++i) if (pitch.teams[i]!=pitch.teams[seat]) {
   const auto& rival=pitch.players[i];
   const float distance=std::hypot(rival.position.x-ball.position.x,rival.position.y-ball.position.y);
   if (distance<24.f && !rival.grounded) rival_near=true;

  }
  for (const auto& event:events) if (event.kind==EventKind::Impact && event.seat>=0 && event.seat<pitch.seat_count && pitch.teams[event.seat]!=pitch.teams[seat]) {
   const auto& rival=pitch.players[event.seat];
   const float ground_ball_y=rival.position.y-rival.half.y+ball.half.y;
   if (rival.grounded && (ball.grounded || std::abs(event.position.y-ground_ball_y)<4.f)) ground_play=true;
  }
  const bool contest=!p.grounded && !ball.grounded && rival_near && std::hypot(p.position.x-ball.position.x,p.position.y-ball.position.y)<30.f;
  if (ground_play) { aerial_losses_=0; contest_active_=false; contest_lost_=false; contest_gap_=0; }
  else if (!contest) { if (contest_active_ && ++contest_gap_>=3) { contest_active_=false; contest_lost_=false; contest_gap_=0; } }
  else {
   contest_gap_=0;
   if (!contest_active_) { contest_active_=true; contest_lost_=false; }
   for (const auto& event:events) if (!contest_lost_ && event.kind==EventKind::Impact && event.seat>=0 && event.seat<pitch.seat_count && pitch.teams[event.seat]!=pitch.teams[seat] && !pitch.players[event.seat].grounded && std::hypot(pitch.players[event.seat].position.x-ball.position.x,pitch.players[event.seat].position.y-ball.position.y)<24.f) {
    aerial_losses_=std::min(2,aerial_losses_+1); contest_lost_=true;
   }
  }
 }
 if (character_ != Character::Scott) return;
 for (const auto& event:events) if (event.kind==EventKind::Impact && event.seat==seat) {
  const auto opportunity=assess(pitch,seat);
  const float toward=pitch.ball.velocity.x*(opportunity.target.x-pitch.ball.position.x)+pitch.ball.velocity.y*(opportunity.target.y-pitch.ball.position.y);
  if (toward>0.f && !opportunity.own_threat && opportunity.safe_possession) follow_ticks_=20;
 }
}
void RivalAI::kickoff() { chester_ticks_=0; chester_dash_ticks_=0; chester_still_=false; chester_impact_=false; contest_active_=false; contest_lost_=false; contest_gap_=0; intent_ = {}; jump_cooldown_ = 0; follow_ticks_ = 0; dash_cooldown_ = 0; dive_cooldown_ = 0; dash_held_ = false; dive_held_ = false; jump_held_ = false; attacking_ = false; layne_waiting_ = false; stalled_ticks_ = 0; position_known_ = false; }
}
