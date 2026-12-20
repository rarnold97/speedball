#include "app/rival_ai.hpp"
#include "match/match_clock.hpp"
#include <gtest/gtest.h>
#include <cmath>
using namespace speedball;

namespace {
bool open_lane(const Match& m, int seat, Vec2 target)
{
 const auto& ball=m.ball;
 bool selected=false; Vec2 contact=target;
 for (const auto& goal:arena::layout(m.map).goals) {
  const Vec2 center=arena::horizontal(goal.edge) ? Vec2{(goal.low+goal.high)/2,goal.plane} : Vec2{goal.plane,(goal.low+goal.high)/2};
  if (goal.defending_right == (m.teams[seat] == Side::Right)) continue;
  if (std::hypot(target.x-center.x,target.y-center.y)<.01f) { selected=true;
   const float dir=(goal.edge==arena::Edge::Left || goal.edge==arena::Edge::Floor) ? -1.f : 1.f;
   if (arena::horizontal(goal.edge)) contact.y-=dir*ball.half.y; else contact.x-=dir*ball.half.x;
  }
 }
 if (!selected) return false;
 for (int i=0;i<m.seat_count;++i) if (m.teams[i]!=m.teams[seat] && std::hypot(m.players[i].position.x-ball.position.x,m.players[i].position.y-ball.position.y)<24.f) return false;
 for (int n=1;n<100;++n) {
  const float f=n/100.f, x=ball.position.x+(contact.x-ball.position.x)*f, y=ball.position.y+(contact.y-ball.position.y)*f;
  for (const auto& b:arena::layout(m.map).solids)
   if (x+ball.half.x>b.left && x-ball.half.x<b.right && y+ball.half.y>b.bottom && y-ball.half.y<b.top) return false;
  for (const auto& c:arena::layout(m.map).corners) {
   float cx=x+c.sx*ball.half.x-c.cx, cy=y+c.sy*ball.half.y-c.cy;
   if (cx*c.sx>0 && cy*c.sy>0 && std::hypot(cx,cy)>c.radius) return false;
  }
 }
 return true;
}
}

TEST(RivalCore, ThreatAndMotor)
{
 for (int seat : {0, 1}) {
  SCOPED_TRACE(seat);
  auto m = make_match(Mode::OneVsOne, arena::MapId::Open);
  const float sign = seat == 0 ? -1.f : 1.f;
  m.ball.position = {seat == 0 ? 60.f : 259.f, 70.f};
  m.ball.velocity = {sign * 100.f, 60.f};
  RivalAI ai(Character::Kurt);
  ai.tick(visible_pitch(m), seat, Role::Pressure);
  EXPECT_EQ(ai.intent().play, Play::Defend);
  m.ball.velocity.x *= -1;
  ai.kickoff(); ai.tick(visible_pitch(m), seat, Role::Pressure);
  EXPECT_NE(ai.intent().play, Play::Defend);
 }
}

TEST(RivalScore, CreatesAndContinues)
{
 for (int c = 0; c < 8; ++c) for (int seat : {0, 1}) {
  SCOPED_TRACE(c);
  SCOPED_TRACE(seat);
  auto m = make_match(Mode::OneVsOne);
  m.players[1-seat].position = {seat == 0 ? 300.f : 20.f, 150.f};
  RivalAI ai(static_cast<Character>(c));
  bool impact = false, continued = false; float toward = 0; int impact_tick = -1;
  for (int t = 0; t < 600 && m.phase == Phase::Playing; ++t) {
   std::array<SeatAction,4> actions{};
   actions[seat] = ai.tick(visible_pitch(m), seat, Role::Pressure);
   if (impact && t > impact_tick && t <= impact_tick+20 && (ai.intent().play == Play::Attack || ai.intent().play == Play::Finish) && actions[seat].horizontal * (seat == 0 ? 1 : -1) > 0) continued = true;
   const auto events = step(m, actions);
   for (auto e : events) if (e.kind == EventKind::Impact && e.seat == seat && !impact) {
    impact = true; impact_tick = t;
    const float goal_x = seat == 0 ? 312.f : 7.f;
    toward = m.ball.velocity.x*(goal_x-m.ball.position.x) + m.ball.velocity.y*(71.f-m.ball.position.y);
   }
   ai.observe(visible_pitch(m), seat, events);
  }
  EXPECT_TRUE(impact); EXPECT_GT(toward, 0.f); EXPECT_TRUE(continued);
 }
}

TEST(RivalCore, GeometryRecoveryAndVisibility)
{
 for (int seat : {0, 1}) {
  SCOPED_TRACE(seat);
  auto m = make_match(Mode::OneVsOne, arena::MapId::Open);
  const float sign = seat == 0 ? -1.f : 1.f;
  m.ball.position = {seat == 0 ? 60.f : 259.f, 130.f};
  m.ball.velocity = {sign * 100.f, 60.f};
  RivalAI ai(Character::Layne);
  ai.tick(visible_pitch(m), seat, Role::Pressure);
  EXPECT_NE(ai.intent().play, Play::Defend);
  m.ball.position = {seat == 0 ? 275.f : 45.f, 70.f};
  m.ball.velocity = {};
  m.players[seat].position = {m.ball.position.x + sign*20.f, 70.f};
  ai.kickoff(); ai.tick(visible_pitch(m), seat, Role::Pressure);
  EXPECT_EQ(ai.intent().play, Play::Finish);
  m.players[seat].position = {seat == 0 ? 4.f : 315.f, 175.f};
  m.ball.position = {160.f, 19.f};
  ai.kickoff(); ai.tick(visible_pitch(m), seat, Role::Pressure);
  EXPECT_EQ(ai.intent().play, Play::Recover);
  auto other = m; other.heat_charges[1-seat] = HeatCharge::Spent;
  other.power_taps[1-seat] = true;
  RivalAI a(Character::Kurt), b(Character::Kurt);
  for (int i=0; i<60; ++i) {
   auto x=a.tick(visible_pitch(m),seat,Role::Pressure);
   auto y=b.tick(visible_pitch(other),seat,Role::Pressure);
   EXPECT_EQ(x.horizontal,y.horizontal); EXPECT_EQ(x.jump,y.jump);
   EXPECT_EQ(x.dash,y.dash); EXPECT_EQ(x.dive,y.dive);
   EXPECT_TRUE(x.power_edges.empty());
  }
 }
}

TEST(RivalCore, InteriorAndVerticalThreats)
{
 auto m = make_match(Mode::OneVsOne, arena::MapId::FivePlatforms);
 m.ball.position = {115.f, 35.f}; m.ball.velocity = {80.f, 0.f};
 RivalAI right(Character::Kurt);
 right.tick(visible_pitch(m),1,Role::Pressure);
 EXPECT_EQ(right.intent().play,Play::Defend);
 m.ball.position.y = 100.f;
 right.kickoff(); right.tick(visible_pitch(m),1,Role::Pressure);
 EXPECT_NE(right.intent().play,Play::Defend);
 auto v = make_match(Mode::OneVsOne,arena::MapId::Vertical);
 v.ball.position = {103.f, 140.f}; v.ball.velocity = {0.f, 160.f};
 right.kickoff(); right.tick(visible_pitch(v),1,Role::Pressure);
 EXPECT_EQ(right.intent().play,Play::Defend);
 v.ball.velocity.y = 80.f;
 right.kickoff(); right.tick(visible_pitch(v),1,Role::Pressure);
 EXPECT_NE(right.intent().play,Play::Defend);
}

TEST(RivalCore, NoAimlessJumpAndKickoffResets)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
 m.ball.position = {300.f,160.f}; m.players[0].position={20.f,19.f};
 RivalAI ai(Character::Scott);
 for (int i=0;i<90;++i) {
  auto a=ai.tick(visible_pitch(m),0,Role::Pressure);
  EXPECT_FALSE(a.jump); EXPECT_EQ(a.dash,0); EXPECT_FALSE(a.dive);
  EXPECT_TRUE(a.power_edges.empty());
 }
 ai.kickoff(); RivalAI fresh(Character::Scott);
 auto a=ai.tick(visible_pitch(m),0,Role::Pressure);
 auto b=fresh.tick(visible_pitch(m),0,Role::Pressure);
 EXPECT_EQ(a.horizontal,b.horizontal); EXPECT_EQ(a.jump,b.jump);
}

TEST(RivalScore, OpenFieldAndEmergencyInterrupt)
{
 for (int seat : {0,1}) for (int c=0;c<8;++c) {
  SCOPED_TRACE(seat);
  SCOPED_TRACE(c);
  auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  m.players[1-seat].position={seat==0 ? 300.f : 20.f,150.f};
  RivalAI ai(static_cast<Character>(c)); bool impact=false,follow=false, lane_at_impact=false; float outgoing=0; int impact_tick=-1;
  for (int t=0;t<480 && m.phase==Phase::Playing;++t) {
   std::array<SeatAction,4> actions{};
   actions[seat]=ai.tick(visible_pitch(m),seat,Role::Pressure);
   if (impact && t>impact_tick && t<=impact_tick+20 && open_lane(m,seat,assess(visible_pitch(m),seat).target) && (ai.intent().play==Play::Attack || ai.intent().play==Play::Finish) && actions[seat].horizontal*(seat==0 ? 1 : -1)>0) follow=true;
   auto events=step(m,actions);
   for (auto e:events) if (!impact && e.kind==EventKind::Impact && e.seat==seat) {
    impact=true; impact_tick=t; const auto target=assess(visible_pitch(m),seat).target;
    lane_at_impact=open_lane(m,seat,target);
    outgoing=m.ball.velocity.x*(target.x-m.ball.position.x)+m.ball.velocity.y*(target.y-m.ball.position.y);
   }
   ai.observe(visible_pitch(m),seat,events);
  }
  EXPECT_TRUE(impact); EXPECT_TRUE(lane_at_impact); EXPECT_GT(outgoing,0.f); EXPECT_TRUE(follow);
  m.ball.position={seat==0 ? 60.f : 259.f,70.f};
  m.ball.velocity={seat==0 ? -100.f : 100.f,60.f};
  ai.tick(visible_pitch(m),seat,Role::Pressure);
  EXPECT_EQ(ai.intent().play,Play::Defend);
 }
}

TEST(RivalScore, NonstandardMouths)
{
 for (auto map : {arena::MapId::FivePlatforms, arena::MapId::Vertical}) {
  for (int seat : {0,1}) {
   SCOPED_TRACE(static_cast<int>(map));
   SCOPED_TRACE(seat);
   auto m=make_match(Mode::OneVsOne,map);
   m.players[1-seat].position={seat==0 ? 300.f : 20.f,150.f};
   const Vec2 initial=m.ball.position;
   if (map==arena::MapId::FivePlatforms) EXPECT_FALSE(open_lane(m,seat,assess(visible_pitch(m),seat).target));
   RivalAI ai(Character::Kurt); bool impact=false,forward=false,progress=false;
   for (int t=0;t<900 && m.phase==Phase::Playing;++t) {
    std::array<SeatAction,4> actions{}; actions[seat]=ai.tick(visible_pitch(m),seat,Role::Pressure);
    const auto events=step(m,actions);
    if (std::hypot(m.ball.position.x-initial.x,m.ball.position.y-initial.y)>10.f) progress=true;
    for (const auto& e:events) if (e.kind==EventKind::Impact && e.seat==seat) {
     impact=true;
     const auto target=assess(visible_pitch(m),seat).target;
     if (open_lane(m,seat,target) && m.ball.velocity.x*(target.x-m.ball.position.x)+m.ball.velocity.y*(target.y-m.ball.position.y)>0) forward=true;
    }
    ai.observe(visible_pitch(m),seat,events);
   }
   EXPECT_TRUE(impact);
   if (map==arena::MapId::FivePlatforms) EXPECT_TRUE(progress);
   else EXPECT_TRUE(forward);
  }
 }
}

TEST(CpuClock, HeldRealRivalDecisionDashesOnceInBatch)
{
 auto match=make_match(Mode::OneVsOne,arena::MapId::Open);
 match.players[0].position={130.f,19.f}; match.players[0].grounded=true;
 match.ball.position={160.f,16.f}; match.ball.grounded=false;
 match.players[1].position={300.f,150.f};
 const auto held_pitch=visible_pitch(match);
 RivalAI ai(Character::Layne);
 MatchClock clock;
 std::vector<int> dash_requests;
 TickSource source{{true,false,false,false},
  [&](const Match&) {
   std::array<SeatAction,4> actions{};
   actions[0]=ai.tick(held_pitch,0,Role::Pressure);
   dash_requests.push_back(actions[0].dash);
   return actions;
  },
  [&](const Match& m,const TickEvents& events) { ai.observe(visible_pitch(m),0,events); }};
 clock.advance(match,8*tick_seconds,{},&source);
 ASSERT_EQ(dash_requests.size(),8u);
 EXPECT_EQ(dash_requests.front(),1);
 EXPECT_EQ(std::ranges::count_if(dash_requests,[](int dash) { return dash!=0; }),1);
}

TEST(RivalCore, StalledTargetIsAbandoned)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
 m.players[0].position={60.f,19.f}; m.ball.position={160.f,19.f};
 RivalAI ai(Character::Layne);
 for (int i=0;i<180;++i) ai.tick(visible_pitch(m),0,Role::Pressure);
 EXPECT_EQ(ai.intent().play,Play::Recover);
 EXPECT_NE(ai.intent().target.x,m.ball.position.x);
}

TEST(RivalCore, DeliberateActionEdges)
{
 for (int seat : {0,1}) {
  SCOPED_TRACE(seat);
  auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  const float dir=seat==0 ? 1.f : -1.f;
  m.players[seat].position={160.f-dir*30.f,19.f};
  m.ball.position={160.f,16.f}; m.ball.grounded=false;
  m.players[1-seat].position={seat==0 ? 300.f : 20.f,150.f};
  RivalAI ai(Character::Layne);
  int dash=0;
  for(int t=0;t<110;++t) { auto a=ai.tick(visible_pitch(m),seat,Role::Pressure); dash+=a.dash!=0; EXPECT_TRUE(a.power_edges.empty()); }
  EXPECT_EQ(dash,1);
  ai.kickoff(); EXPECT_EQ(ai.tick(visible_pitch(m),seat,Role::Pressure).dash,static_cast<int>(dir));
  m.players[seat].position={160.f,80.f}; m.players[seat].grounded=false; m.ball.position={160.f,25.f};
  ai.kickoff(); int dive=0;
  for(int t=0;t<110;++t) { auto a=ai.tick(visible_pitch(m),seat,Role::Pressure); dive+=a.dive; EXPECT_FALSE(a.jump); }
  EXPECT_EQ(dive,1);
 }
}

TEST(RivalCore, ThreatBlockedByPlatform)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::ThreePlatforms);
 m.ball.position={150.f,75.f}; m.ball.velocity={200.f,70.f};
 EXPECT_FALSE(assess(visible_pitch(m),1).own_threat);
}

TEST(RivalCore, RecoveryTargetAvoidsSolids)
{
 auto m=make_match(Mode::OneVsOne);
 m.players[0].position={120.f,70.f}; m.ball.position={160.f,123.f};
 RivalAI ai(Character::Layne);
 for(int i=0;i<180;++i) ai.tick(visible_pitch(m),0,Role::Pressure);
 ASSERT_EQ(ai.intent().play,Play::Recover);
 auto t=ai.intent().target; auto p=m.players[0];
 for (auto b:arena::layout(m.map).solids)
  EXPECT_FALSE(t.x+p.half.x>b.left && t.x-p.half.x<b.right && t.y+p.half.y>b.bottom && t.y-p.half.y<b.top);
}

TEST(RivalCore, VerticalAndBlockedFinish)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::Vertical);
 m.players[1].position={300,145};
 m.players[0].position={103,130}; m.players[0].grounded=false;
 m.ball.position={103,145};
 RivalAI ai(Character::Layne);
 auto a=ai.tick(visible_pitch(m),0,Role::Pressure);
 EXPECT_EQ(ai.intent().play,Play::Finish);
 EXPECT_GT(ai.intent().target.y,m.ball.position.y);
 EXPECT_TRUE(a.jump);
 ai.kickoff(); m.ball.position={103,35}; m.players[0].position={103,52};
 a=ai.tick(visible_pitch(m),0,Role::Pressure);
 EXPECT_EQ(ai.intent().play,Play::Finish);
 EXPECT_LT(ai.intent().target.y,m.ball.position.y);
 EXPECT_TRUE(a.dive);
 auto blocked=make_match(Mode::OneVsOne,arena::MapId::FivePlatforms);
 blocked.ball.position={160,58}; blocked.players[0].position={140,65};
 EXPECT_FALSE(assess(visible_pitch(blocked),0).reachable_finish);
}

TEST(RivalCore, CoverAndContestedCancelAttack)
{
 for(int seat : {0,1}) {
  SCOPED_TRACE(seat);
  const float dir=seat==0 ? 1.f : -1.f;
  auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  m.ball.position={160,16}; m.ball.grounded=false;
  m.players[seat].position={160-dir*30,19}; m.players[1-seat].position={300,150};
  RivalAI ai(Character::Kurt);
  ai.tick(visible_pitch(m),seat,Role::Pressure);
  auto a=ai.tick(visible_pitch(m),seat,Role::Cover);
  EXPECT_EQ(ai.intent().play,Play::Cover);
  EXPECT_EQ(a.horizontal,ai.intent().target.x > m.players[seat].position.x+3 ? 1.f : ai.intent().target.x < m.players[seat].position.x-3 ? -1.f : 0.f);
  EXPECT_EQ(a.dash,0);
  m.players[1-seat].position={160+dir*10,16};
  ai.kickoff(); a=ai.tick(visible_pitch(m),seat,Role::Pressure);
  EXPECT_EQ(ai.intent().play,Play::Cover); EXPECT_EQ(a.dash,0);
 }
}

TEST(RivalCore, JumpRequiresNewDecision)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
 m.players[0].position={100,19}; m.ball.position={150,100};
 RivalAI ai(Character::Scott); int jumps=0;
 for(int i=0;i<110;++i) jumps+=ai.tick(visible_pitch(m),0,Role::Pressure).jump;
 EXPECT_EQ(jumps,1);
 m.ball.position={300,100}; ai.tick(visible_pitch(m),0,Role::Pressure);
 m.ball.position={150,100}; EXPECT_TRUE(ai.tick(visible_pitch(m),0,Role::Pressure).jump);
}

TEST(RivalCore, EmergencyInterruptsCommittedAttack)
{
 for (int seat : {0,1}) {
  SCOPED_TRACE(seat);
  const float dir=seat==0 ? 1.f : -1.f;
  auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  m.ball.position={160,16}; m.ball.grounded=false;
  m.players[seat].position={160-dir*30,19};
  m.players[1-seat].position={300,150};
  RivalAI ai(Character::Kurt);
  auto before=ai.tick(visible_pitch(m),seat,Role::Pressure);
  EXPECT_EQ(before.dash,static_cast<int>(dir));
  m.ball.position={seat==0 ? 60.f : 259.f,70};
  m.ball.velocity={-dir*100,60};
  auto interrupted=ai.tick(visible_pitch(m),seat,Role::Pressure);
  EXPECT_EQ(ai.intent().play,Play::Defend);
  EXPECT_EQ(interrupted.dash,0);
 }
}

TEST(RivalCore, CoverNeverEmitsFinishEdges)
{
 for (float y : {35.f,145.f}) {
  auto m=make_match(Mode::OneVsOne,arena::MapId::Vertical);
  m.ball.position={103,y}; m.players[0].position={103,y+(y<90 ? 17.f : -15.f)}; m.players[0].grounded=false;
  m.players[1].position={300,140};
  RivalAI ai(Character::Kurt);
  auto a=ai.tick(visible_pitch(m),0,Role::Cover);
  EXPECT_EQ(ai.intent().play,Play::Cover);
  EXPECT_FALSE(a.jump); EXPECT_FALSE(a.dive); EXPECT_EQ(a.dash,0);
  ai.tick(visible_pitch(m),0,Role::Pressure);
  a=ai.tick(visible_pitch(m),0,Role::Cover);
  EXPECT_EQ(ai.intent().play,Play::Cover);
  EXPECT_FALSE(a.jump); EXPECT_FALSE(a.dive); EXPECT_EQ(a.dash,0);
 }
}

TEST(RivalCore, PursuitUsesDropAndWarp)
{
 auto m=make_match(Mode::OneVsOne);
 m.players[0].position={80,77}; m.players[0].grounded=true;
 m.ball.position={80,30}; m.players[1].position={300,150};
 RivalAI ai(Character::Layne);
 EXPECT_TRUE(ai.tick(visible_pitch(m),0,Role::Pressure).dive);
 ai.kickoff(); m.players[0].position={160,150}; m.players[0].grounded=false;
 m.ball.position={160,20};
 auto a=ai.tick(visible_pitch(m),0,Role::Pressure);
 EXPECT_TRUE(a.jump); EXPECT_FALSE(a.dive);
}

TEST(RivalCore, RecoveryAvoidsRoundedCorner)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
 m.players[0].position={20,19}; m.ball.position={160,80};
 RivalAI ai(Character::Layne);
 for(int i=0;i<180;++i) ai.tick(visible_pitch(m),0,Role::Pressure);
 ASSERT_EQ(ai.intent().play,Play::Recover);
 auto t=ai.intent().target; auto p=m.players[0];
 for (const auto& c:arena::layout(m.map).corners) {
  float x=t.x+c.sx*p.half.x-c.cx, y=t.y+c.sy*p.half.y-c.cy;
  EXPECT_FALSE(x*c.sx>0 && y*c.sy>0 && std::hypot(x,y)>c.radius);
 }
}

TEST(RivalScore, FivePlatformsClearFrontApproach)
{
 for(int seat:{0,1}) {
  SCOPED_TRACE(seat);
  auto m=make_match(Mode::OneVsOne,arena::MapId::FivePlatforms);
  const float dir=seat==0 ? 1.f : -1.f;
  m.ball.position={seat==0 ? 110.f : 210.f,16}; m.ball.velocity={}; m.ball.grounded=true;
  m.players[seat].position={m.ball.position.x-dir*22.f,19}; m.players[seat].velocity={}; m.players[seat].grounded=true;
  m.players[1-seat].position={seat==0 ? 300.f : 20.f,150};
  auto first=assess(visible_pitch(m),seat);
  ASSERT_TRUE(open_lane(m,seat,first.target));
  RivalAI ai(Character::Kurt); bool hit=false,forward=false;
  for(int t=0;t<240 && m.phase==Phase::Playing;++t) {
   std::array<SeatAction,4> actions{}; actions[seat]=ai.tick(visible_pitch(m),seat,Role::Pressure);
   auto events=step(m,actions);
   for(const auto& e:events) if(e.kind==EventKind::Impact && e.seat==seat) {
    hit=true; auto target=assess(visible_pitch(m),seat).target;
    if(open_lane(m,seat,target) && m.ball.velocity.x*(target.x-m.ball.position.x)+m.ball.velocity.y*(target.y-m.ball.position.y)>0) forward=true;
   }
   ai.observe(visible_pitch(m),seat,events);
  }
  EXPECT_TRUE(hit); EXPECT_TRUE(forward);
 }
}

TEST(RivalCore, InteriorMouthRejectsBackSide)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::FivePlatforms);
 m.ball.position={160,31}; m.players[0].position={150,38};
 EXPECT_FALSE(assess(visible_pitch(m),0).reachable_finish);
 EXPECT_FALSE(open_lane(m,0,assess(visible_pitch(m),0).target));
}

TEST(RivalCore, RollingThreatUsesVisibleSupport)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::FivePlatforms);
 m.ball.position={115,16}; m.ball.velocity={80,0}; m.ball.grounded=true;
 auto pitch=visible_pitch(m);
 EXPECT_TRUE(assess(pitch,1).own_threat);
 RivalAI ai(Character::Kurt); ai.tick(pitch,1,Role::Pressure);
 EXPECT_EQ(ai.intent().play,Play::Defend);
 m.ball.grounded=false;
 EXPECT_FALSE(assess(visible_pitch(m),1).own_threat);
 m.ball.position={75,16}; m.ball.grounded=true;
 EXPECT_FALSE(assess(visible_pitch(m),1).own_threat);
}

TEST(RivalCore, DefenseHeadsToThreatenedInteriorMouth)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::FivePlatforms);
 m.ball.position={115,35}; m.ball.velocity={80,0}; m.ball.grounded=false;
 m.players[1].position={120,40};
 RivalAI ai(Character::Kurt);
 auto action=ai.tick(visible_pitch(m),1,Role::Pressure);
 ASSERT_EQ(ai.intent().play,Play::Defend);
 EXPECT_GT(ai.intent().target.x,m.ball.position.x);
 EXPECT_GT(action.horizontal,0);
}

TEST(RivalCore, DiveDoesNotConsumeSuppressedJump)
{
 auto m=make_match(Mode::OneVsOne);
 m.players[0].position={114,76.9f}; m.players[0].grounded=true;
 m.players[1].position={300,150}; m.ball.position={80,30};
 RivalAI ai(Character::Layne);
 auto first=ai.tick(visible_pitch(m),0,Role::Pressure);
 ASSERT_TRUE(first.dive); EXPECT_FALSE(first.jump);
 m.ball.position={80,110};
 auto second=ai.tick(visible_pitch(m),0,Role::Pressure);
 EXPECT_TRUE(second.jump); EXPECT_FALSE(second.dive);
}

TEST(RivalStyle, LooseBeforeCommit)
{
 for (int seat : {0,1}) {
  SCOPED_TRACE(seat);
  const float dir=seat==0 ? 1.f : -1.f;
  auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  m.ball.position={160,16}; m.ball.velocity={dir*20,0}; m.ball.grounded=true;
  m.players[seat].position={160-dir*30,19}; m.players[seat].grounded=true;
  m.players[1-seat].position={seat==0 ? 300.f : 20.f,150};
  RivalAI fred(Character::Fred), chris(Character::Chris);
  int fredDashes=0, chrisDashes=0;
  for (int t=0;t<60;++t) {
   fredDashes+=fred.tick(visible_pitch(m),seat,Role::Pressure).dash!=0;
   chrisDashes+=chris.tick(visible_pitch(m),seat,Role::Pressure).dash!=0;
  }
  EXPECT_EQ(fredDashes,1); EXPECT_EQ(chrisDashes,0);
 }
}

TEST(RivalStyle, HighMidfield)
{
 for(int seat:{0,1}) {
  SCOPED_TRACE(seat); auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  const float dir=seat==0 ? 1.f : -1.f;
  m.players[1-seat].position={seat==0 ? 300.f : 20.f,150};
  m.players[seat].position={160-dir*40,19}; m.ball.position={160,85}; m.ball.velocity={}; m.ball.grounded=false;
  RivalAI layne(Character::Layne),scott(Character::Scott); int lj=0,sj=0;
  for(int decision=0;decision<2;++decision) {
   for(int t=0;t<30;++t) { lj+=layne.tick(visible_pitch(m),seat,Role::Pressure).jump; sj+=scott.tick(visible_pitch(m),seat,Role::Pressure).jump; }
   m.players[seat].position.y+=10;
  }
  EXPECT_EQ(lj,0); EXPECT_GE(sj,2);
 }
}

TEST(RivalStyle, KurtChallengedVsFree)
{
 for(int seat:{0,1}) {
  SCOPED_TRACE(seat); auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  const float dir=seat==0 ? 1.f : -1.f;
  m.ball.position={160,16}; m.ball.velocity={}; m.ball.grounded=true;
  m.players[seat].position={160-dir*35,19}; m.players[1-seat].position={160+dir*12,19};
  RivalAI ai(Character::Kurt); ai.tick(visible_pitch(m),seat,Role::Pressure); EXPECT_EQ(ai.intent().play,Play::Cover);
  m.players[1-seat].position={160-dir*12,19}; ai.tick(visible_pitch(m),seat,Role::Pressure); EXPECT_EQ(ai.intent().play,Play::BreakOut);
  m.players[1-seat].position={seat==0 ? 300.f : 20.f,150}; ai.tick(visible_pitch(m),seat,Role::Pressure); EXPECT_NE(ai.intent().play,Play::Cover);
 }
}

TEST(RivalStyle, TrentRebound)
{
 for(int seat:{0,1}) {
  SCOPED_TRACE(seat); auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  const float dir=seat==0 ? 1.f : -1.f;
  m.players[seat].position={160,100}; m.players[1-seat].position={seat==0 ? 20.f : 300.f,150};
  m.ball.position={seat==0 ? 270.f : 49.f,130}; m.ball.velocity={dir*120,0}; m.ball.grounded=false;
  RivalAI ai(Character::Trent); auto a=ai.tick(visible_pitch(m),seat,Role::Pressure);
  const float impact=seat==0 ? arena::field.right-m.ball.half.x : arena::field.left+m.ball.half.x;
  EXPECT_NEAR(ai.intent().target.x,impact-dir*24.f,4.f);
  EXPECT_EQ(a.horizontal,ai.intent().target.x>m.players[seat].position.x+3 ? 1.f : ai.intent().target.x<m.players[seat].position.x-3 ? -1.f : 0.f);
 }
}

TEST(RivalStyle, ChrisVisibleCommitment)
{
 for(int seat:{0,2}) {
  SCOPED_TRACE(seat); auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
  const float dir=seat==0 ? 1.f : -1.f;
  m.players[seat].position={160-dir*30,19}; m.players[seat].grounded=true;
  m.ball.position={160,16}; m.ball.grounded=true; m.ball.velocity={dir*20,0};
  for(int i=0;i<m.seat_count;++i) if(i!=seat) m.players[i].position={seat==0 ? 300.f : 20.f,150};
  int opponent=-1; for(int i=0;i<m.seat_count;++i) if(m.teams[i]!=m.teams[seat]) opponent=i;
  ASSERT_GE(opponent,0); m.players[opponent].position={160+dir*15,19}; m.players[opponent].velocity={};
  RivalAI ai(Character::Chris); EXPECT_EQ(ai.tick(visible_pitch(m),seat,Role::Pressure).dash,0);
  m.players[opponent].velocity={-dir*90,0}; EXPECT_EQ(ai.tick(visible_pitch(m),seat,Role::Pressure).dash,static_cast<int>(dir));
 }
}

TEST(RivalStyle, ScottSkipsLowAndUnreachable)
{
 for(int seat:{0,1}) {
  const float dir=seat==0 ? 1.f : -1.f; auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  m.players[seat].position={160-dir*40,19}; m.players[1-seat].position={seat==0 ? 300.f : 20.f,150};
  m.ball.position={160,30}; m.ball.grounded=false; RivalAI ai(Character::Scott);
  EXPECT_FALSE(ai.tick(visible_pitch(m),seat,Role::Pressure).jump);
  m.ball.position.y=155; ai.kickoff(); EXPECT_FALSE(ai.tick(visible_pitch(m),seat,Role::Pressure).jump);
 }
}

TEST(RivalStyle, ChrisCutsOffNextTouch)
{
 for(int seat:{0,1}) {
  const float dir=seat==0 ? 1.f : -1.f; auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  m.players[seat].position={160-dir*40,19}; m.ball.position={160,16}; m.ball.grounded=true;
  m.players[1-seat].position={160+dir*15,19}; m.players[1-seat].velocity={-dir*40,0};
  RivalAI chris(Character::Chris),other(Character::Kurt);
  auto a=chris.tick(visible_pitch(m),seat,Role::Pressure); other.tick(visible_pitch(m),seat,Role::Pressure);
  EXPECT_NE(chris.intent().target.x,other.intent().target.x);
  EXPECT_EQ(a.horizontal, chris.intent().target.x>m.players[seat].position.x+3 ? 1.f : chris.intent().target.x<m.players[seat].position.x-3 ? -1.f : 0.f);
 }
}

TEST(RivalStyle, FredMovingBallProducesForwardTouch)
{
 for(int seat:{0,1}) {
  SCOPED_TRACE(seat); const float dir=seat==0 ? 1.f : -1.f;
  auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  m.players[seat].position={160-dir*30,19}; m.players[seat].velocity={}; m.players[seat].grounded=true;
  m.players[1-seat].position={seat==0 ? 300.f : 20.f,150};
  m.ball.position={160,16}; m.ball.velocity={dir*20,0}; m.ball.grounded=true;
  RivalAI ai(Character::Fred); bool hit=false,follow=false; float forward=0; int at=-1;
  for(int t=0;t<180 && m.phase==Phase::Playing;++t) {
   std::array<SeatAction,4> actions{}; actions[seat]=ai.tick(visible_pitch(m),seat,Role::Pressure);
   if(hit && t>at && t<=at+20 && actions[seat].horizontal*dir>0) follow=true;
   auto events=step(m,actions);
   for(const auto& e:events) if(!hit && e.kind==EventKind::Impact && e.seat==seat) {hit=true; at=t; forward=m.ball.velocity.x*dir;}
   ai.observe(visible_pitch(m),seat,events);
  }
  EXPECT_TRUE(hit); EXPECT_GT(forward,0.f); EXPECT_TRUE(follow);
 }
}

TEST(RivalStyle, FredRejectsUnsafeDash)
{
 for(int seat:{0,1}) {
  SCOPED_TRACE(seat); const float dir=seat==0 ? 1.f : -1.f;
  auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  m.players[seat].position={160-dir*30,19}; m.players[seat].grounded=true;
  m.players[1-seat].position={seat==0 ? 300.f : 20.f,150};
  m.ball.position={160,16}; m.ball.grounded=true; m.ball.velocity={};
  RivalAI ai(Character::Fred); EXPECT_EQ(ai.tick(visible_pitch(m),seat,Role::Pressure).dash,0);
  ai.kickoff(); m.ball.velocity={dir*20,0}; m.ball.position.y=80; EXPECT_EQ(ai.tick(visible_pitch(m),seat,Role::Pressure).dash,0);
  ai.kickoff(); m.ball.position.y=16; m.players[seat].velocity.x=dir*150; EXPECT_EQ(ai.tick(visible_pitch(m),seat,Role::Pressure).dash,0);
 }
}

TEST(RivalStyle, TrentCancelsReboundOnRedirect)
{
 for(int seat:{0,1}) {
  const float dir=seat==0 ? 1.f : -1.f; auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  m.players[seat].position={160,100}; m.players[1-seat].position={seat==0 ? 20.f : 300.f,150};
  m.ball.position={seat==0 ? 270.f : 49.f,130}; m.ball.velocity={dir*120,0}; m.ball.grounded=false;
  RivalAI ai(Character::Trent); ai.tick(visible_pitch(m),seat,Role::Pressure); auto rebound=ai.intent().target.x;
  m.ball.velocity.x=-dir*120; ai.tick(visible_pitch(m),seat,Role::Pressure);
  EXPECT_NE(ai.intent().target.x,rebound);
 }
}

TEST(RivalStyle, ChrisCutsOffRelevantSecondHuman)
{
 for (int seat : {0,2}) {
  SCOPED_TRACE(seat); const float dir=seat==0 ? 1.f : -1.f;
  auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
  for (int i=0;i<4;++i) { m.players[i].position={seat==0 ? 25.f : 295.f,150}; m.players[i].velocity={}; }
  m.players[seat].position={160-dir*30,19}; m.players[seat].grounded=true;
  m.ball.position={160,16}; m.ball.velocity={dir*20,0}; m.ball.grounded=true;
  const int first=seat==0 ? 2 : 0, second=first+1;
  m.players[second].position={160+dir*15,19};
  RivalAI ai(Character::Chris);
  auto stationary=ai.tick(visible_pitch(m),seat,Role::Pressure);
  EXPECT_EQ(stationary.dash,0); EXPECT_EQ(ai.intent().play,Play::Cover);
  const auto stationaryTarget=ai.intent().target;
  m.players[second].velocity={-dir*90,0};
  auto committed=ai.tick(visible_pitch(m),seat,Role::Pressure);
  EXPECT_EQ(committed.dash,static_cast<int>(dir));
  EXPECT_NE(ai.intent().target.x,stationaryTarget.x);
  EXPECT_EQ(committed.horizontal,ai.intent().target.x>m.players[seat].position.x+3 ? 1.f : ai.intent().target.x<m.players[seat].position.x-3 ? -1.f : 0.f);
  EXPECT_EQ(ai.tick(visible_pitch(m),seat,Role::Pressure).dash,0);
  m.players[second].velocity={}; m.players[first].velocity={dir*100,0};
  EXPECT_EQ(ai.tick(visible_pitch(m),seat,Role::Pressure).dash,0);
 }
}

TEST(RivalStyle, TrentReboundSteersAndCancelsAtOpenings)
{
 for (int seat : {0,1}) {
  SCOPED_TRACE(seat); const float dir=seat==0 ? 1.f : -1.f;
  auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  m.players[seat].position={160+dir*100,100}; m.players[1-seat].position={160-dir*140,150};
  m.ball.position={160+dir*110,130}; m.ball.velocity={dir*120,0}; m.ball.grounded=false;
  RivalAI trent(Character::Trent); auto rebound=trent.tick(visible_pitch(m),seat,Role::Pressure);
  EXPECT_EQ(rebound.horizontal,dir); EXPECT_EQ(rebound.dash,0); EXPECT_FALSE(rebound.dive);
  m.ball.velocity.x=-dir*120; auto redirect=trent.tick(visible_pitch(m),seat,Role::Pressure);
  RivalAI reference(Character::Kurt); auto ref=reference.tick(visible_pitch(m),seat,Role::Pressure);
  EXPECT_FLOAT_EQ(trent.intent().target.x,reference.intent().target.x); EXPECT_FLOAT_EQ(redirect.horizontal,ref.horizontal);
  for (auto map:{arena::MapId::Open,arena::MapId::ThreePlatforms}) {
   m=make_match(Mode::OneVsOne,map); m.players[seat].position={160,100}; m.players[1-seat].position={160-dir*140,150};
   m.ball.position={160+dir*110,map==arena::MapId::Open ? 80.f : 160.f}; m.ball.velocity={dir*120,map==arena::MapId::Open ? 0.f : 30.f}; m.ball.grounded=false;
   trent.kickoff(); reference.kickoff(); auto a=trent.tick(visible_pitch(m),seat,Role::Pressure); auto b=reference.tick(visible_pitch(m),seat,Role::Pressure);
   EXPECT_FLOAT_EQ(trent.intent().target.x,reference.intent().target.x); EXPECT_FLOAT_EQ(a.horizontal,b.horizontal); EXPECT_EQ(a.dash,b.dash);
  }
 }
}

TEST(RivalStyle, ScottLowBallHasNoAerialEdgeAtCloseRange)
{
 for (int seat:{0,1}) {
  SCOPED_TRACE(seat); const float dir=seat==0 ? 1.f : -1.f;
  auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  m.players[seat].position={160-dir*22,19}; m.players[seat].grounded=true;
  m.players[1-seat].position={160+dir*140,150}; m.ball.position={160,30}; m.ball.velocity={}; m.ball.grounded=false;
  RivalAI ai(Character::Scott); auto a=ai.tick(visible_pitch(m),seat,Role::Pressure);
  EXPECT_FALSE(a.jump); EXPECT_EQ(a.horizontal,dir); EXPECT_EQ(a.dash,0); EXPECT_FALSE(a.dive);
  ai.kickoff(); m.ball.velocity={dir*30,0}; a=ai.tick(visible_pitch(m),seat,Role::Pressure);
  EXPECT_FALSE(a.jump); EXPECT_EQ(a.horizontal,dir); EXPECT_FALSE(a.dive);
 }
}

TEST(RivalStyle, FredRejectsUnsafeAirborneAndSpeed)
{
 for (int seat:{0,1}) {
  SCOPED_TRACE(seat); auto m=make_match(Mode::OneVsOne,arena::MapId::Open); const float dir=seat==0 ? 1.f : -1.f;
  m.players[seat].position={160-dir*30,19}; m.players[seat].grounded=true; m.players[1-seat].position={160+dir*140,150};
  m.ball.position={160,16}; m.ball.grounded=false; m.ball.velocity={};
  RivalAI ai(Character::Fred); EXPECT_EQ(ai.tick(visible_pitch(m),seat,Role::Pressure).dash,0);
  ai.kickoff(); m.ball.velocity={dir*30,0}; m.players[seat].velocity.x=dir*150; EXPECT_EQ(ai.tick(visible_pitch(m),seat,Role::Pressure).dash,0);
  ai.kickoff(); m.players[seat].velocity.x=0; m.players[seat].position.x=160-dir*50; EXPECT_EQ(ai.tick(visible_pitch(m),seat,Role::Pressure).dash,0);
  ai.kickoff(); m.players[seat].position.x=160-dir*30; m.ball.position.y=55; EXPECT_EQ(ai.tick(visible_pitch(m),seat,Role::Pressure).dash,0);
 }
}

TEST(RivalStyle, ScottInterceptableVersusEscapingHighBall)
{
 for (int seat:{0,1}) {
  SCOPED_TRACE(seat); const float dir=seat==0 ? 1.f : -1.f;
  auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  m.players[seat].position={160-dir*40,19}; m.players[1-seat].position={160+dir*140,150};
  m.ball.position={160,85}; m.ball.velocity={}; m.ball.grounded=false;
  RivalAI reachable(Character::Scott), escaping(Character::Scott);
  auto a=reachable.tick(visible_pitch(m),seat,Role::Pressure); EXPECT_TRUE(a.jump); EXPECT_EQ(a.horizontal,dir);
  m.ball.velocity={dir*300,0}; auto b=escaping.tick(visible_pitch(m),seat,Role::Pressure);
  EXPECT_FALSE(b.jump); EXPECT_EQ(b.dash,0); EXPECT_FALSE(b.dive);
 }
}

TEST(RivalStyle, TrentCancelsActiveReboundForMouthWarpAndSolid)
{
 for (int seat:{0,1}) {
  SCOPED_TRACE(seat); const float dir=seat==0 ? 1.f : -1.f;
  auto m=make_match(Mode::OneVsOne,arena::MapId::Open); m.players[seat].position={160,100}; m.players[1-seat].position={160-dir*140,150};
  m.ball.position={160+dir*110,130}; m.ball.velocity={dir*120,0}; m.ball.grounded=false;
  RivalAI trent(Character::Trent); trent.tick(visible_pitch(m),seat,Role::Pressure); const float rebound=trent.intent().target.x;
  for (int scenario=0;scenario<3;++scenario) {
   SCOPED_TRACE(scenario);
   m.map=scenario==0 ? arena::MapId::Open : arena::MapId::ThreePlatforms;
   m.ball.position.y=scenario==0 ? 80.f : scenario==1 ? 160.f : 130.f;
   m.ball.velocity.y=scenario==1 ? 30.f : 0.f;
   RivalAI reference(Character::Kurt); auto ref=reference.tick(visible_pitch(m),seat,Role::Pressure);
   auto action=trent.tick(visible_pitch(m),seat,Role::Pressure);
   EXPECT_NE(trent.intent().target.x,rebound);
   EXPECT_LE(std::abs(trent.intent().target.x-m.ball.position.x),18.f);
   EXPECT_EQ(action.horizontal,trent.intent().target.x>m.players[seat].position.x+3 ? 1.f : trent.intent().target.x<m.players[seat].position.x-3 ? -1.f : 0.f); EXPECT_EQ(action.dash,ref.dash);
  }
 }
}

TEST(RivalStyle, LayneWaitsForLandingThenTouchesForward)
{
 for (int seat:{0,1}) {
  SCOPED_TRACE(seat); const float dir=seat==0 ? 1.f : -1.f;
  auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  m.players[seat].position={160-dir*30,19}; m.players[seat].grounded=true; m.players[1-seat].position={160+dir*140,150};
  m.ball.position={160,80}; m.ball.velocity={0,-30}; m.ball.grounded=false;
  RivalAI ai(Character::Layne); bool landed=false,hit=false; float forward=0; int premature=0;
  for(int t=0;t<900 && m.phase==Phase::Playing;++t) {
   std::array<SeatAction,4> actions{}; actions[seat]=ai.tick(visible_pitch(m),seat,Role::Pressure);
   if(!landed && !m.ball.grounded) premature+=actions[seat].dash!=0;
   if(m.ball.grounded) landed=true;
   auto events=step(m,actions);
   for(const auto& e:events) if(e.kind==EventKind::Impact && e.seat==seat && landed && !hit) {hit=true; forward=m.ball.velocity.x*dir;}
   ai.observe(visible_pitch(m),seat,events);
  }
  EXPECT_EQ(premature,0); EXPECT_TRUE(landed); EXPECT_TRUE(hit); EXPECT_GT(forward,0.f);
 }
}

TEST(RivalStyle, KurtIndependentFreeTouchAndPersistentChallenge)
{
 for(int seat:{0,1}) {
  SCOPED_TRACE(seat); const float dir=seat==0 ? 1.f : -1.f;
  auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  m.players[seat].position={160-dir*30,19}; m.players[seat].grounded=true; m.players[1-seat].position={160+dir*12,19};
  m.ball.position={160,16}; m.ball.velocity={}; m.ball.grounded=true;
  RivalAI challenged(Character::Kurt);
  for(int t=0;t<90;++t) { auto a=challenged.tick(visible_pitch(m),seat,Role::Pressure); EXPECT_EQ(challenged.intent().play,Play::Cover); EXPECT_EQ(a.dash,0); }
  m.players[1-seat].position={160+dir*140,150}; RivalAI free(Character::Kurt); bool hit=false,follow=false; int at=-1; float forward=0;
  for(int t=0;t<180 && m.phase==Phase::Playing;++t) {
   std::array<SeatAction,4> actions{}; actions[seat]=free.tick(visible_pitch(m),seat,Role::Pressure);
   if(hit && t>at && t<=at+20 && actions[seat].horizontal*dir>0) follow=true;
   auto events=step(m,actions);
   for(const auto& e:events) if(!hit && e.kind==EventKind::Impact && e.seat==seat) {hit=true;at=t;forward=m.ball.velocity.x*dir;}
   free.observe(visible_pitch(m),seat,events);
  }
  EXPECT_TRUE(hit); EXPECT_GT(forward,0.f); EXPECT_TRUE(follow);
 }
}

TEST(RivalStyle, ChrisCutoffDiffersFromCoverSteering)
{
 for(int seat:{0,1}) {
  SCOPED_TRACE(seat); const float dir=seat==0 ? 1.f : -1.f;
  auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  m.players[seat].position={160-dir*26,19}; m.players[seat].grounded=true;
  m.players[1-seat].position={160+dir*15,19}; m.players[1-seat].velocity={-dir*80,0};
  m.ball.position={160,16}; m.ball.grounded=true; m.ball.velocity={dir*20,0};
  RivalAI chris(Character::Chris),cover(Character::Chris);
  auto pressure=chris.tick(visible_pitch(m),seat,Role::Pressure); auto fallback=cover.tick(visible_pitch(m),seat,Role::Cover);
  EXPECT_EQ(pressure.horizontal,dir); EXPECT_EQ(fallback.horizontal,-dir); EXPECT_EQ(pressure.dash,static_cast<int>(dir)); EXPECT_EQ(fallback.dash,0);
 }
}

TEST(RivalStyle, LayneInterruptsWaitingForImmediateFinish)
{
 for(int seat:{0,1}) {
  SCOPED_TRACE(seat); const float dir=seat==0 ? 1.f : -1.f;
  auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  const float x=seat==0 ? 275.f : 45.f;
  m.players[seat].position={x-dir*30,70}; m.players[seat].grounded=true; m.players[1-seat].position={160,150};
  m.ball.position={x,100}; m.ball.velocity={0,-20}; m.ball.grounded=false;
  RivalAI ai(Character::Layne); auto waiting=ai.tick(visible_pitch(m),seat,Role::Pressure); EXPECT_FALSE(waiting.jump); EXPECT_EQ(waiting.dash,0);
  m.ball.position.y=70; auto finish=ai.tick(visible_pitch(m),seat,Role::Pressure);
  EXPECT_EQ(ai.intent().play,Play::Finish); EXPECT_EQ(finish.dash,static_cast<int>(dir)); EXPECT_EQ(finish.horizontal,dir);
 }
}

TEST(RivalStyle, TrentCancelsWallReboundForEarlierCeilingWarp)
{
 for(int seat:{0,1}) {
  SCOPED_TRACE(seat); const float dir=seat==0 ? 1.f : -1.f;
  auto m=make_match(Mode::OneVsOne,arena::MapId::Default);
  m.players[seat].position={160-dir*90,80}; m.players[1-seat].position={160+dir*140,145};
  m.ball.position={160+dir*110,130}; m.ball.velocity={dir*120,0}; m.ball.grounded=false;
  RivalAI trent(Character::Trent); trent.tick(visible_pitch(m),seat,Role::Pressure);
  const auto wall=trent.intent().target;
  m.ball.position={160,165}; m.ball.velocity={dir*270,55};
  auto a=trent.tick(visible_pitch(m),seat,Role::Pressure);
  EXPECT_NE(trent.intent().target.x,wall.x);
  EXPECT_LE(std::abs(trent.intent().target.x-m.ball.position.x),18.f);
  EXPECT_EQ(a.horizontal,dir);
  bool wrapped=false;
  for(int t=0;t<8 && !wrapped;++t) {
   std::array<SeatAction,4> actions{}; auto events=step(m,actions);
   for(const auto& e:events) if(e.kind==EventKind::Wrap && e.seat<0) wrapped=true;
   trent.observe(visible_pitch(m),seat,events);
  }
  EXPECT_TRUE(wrapped);
 }
}

TEST(RivalStyle, ScottElevatedLowBallIsNotAnAerialChallenge)
{
 for(int seat:{0,1}) {
  SCOPED_TRACE(seat); const float dir=seat==0 ? 1.f : -1.f;
  auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  m.players[seat].position={160-dir*22,80}; m.players[seat].grounded=false;
  m.players[1-seat].position={160+dir*140,150};
  m.ball.position={160,92}; m.ball.velocity={}; m.ball.grounded=false;
  RivalAI ai(Character::Scott); auto action=ai.tick(visible_pitch(m),seat,Role::Pressure);
  EXPECT_FALSE(action.jump); EXPECT_EQ(action.horizontal,dir); EXPECT_FALSE(action.dive);
 }
}

TEST(RivalSequence, ChesterNeedsOwnRise)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
 m.ball.position={160,16}; m.ball.velocity={}; m.ball.grounded=true;
 m.players[0].position={130,19}; m.players[0].grounded=true;
 m.players[1].position={300,150};
 RivalAI ai(Character::Chester);
 ASSERT_NE(ai.tick(visible_pitch(m),0,Role::Pressure).dash,0);
 ai.observe(visible_pitch(m),0,{});
 EXPECT_FALSE(ai.tick(visible_pitch(m),0,Role::Pressure).jump);
 m.ball.velocity={0,130}; m.ball.grounded=false;
 ai.observe(visible_pitch(m),0,{{EventKind::Impact,0}});
 m.ball.position.y=32;
 EXPECT_TRUE(ai.tick(visible_pitch(m),0,Role::Pressure).jump);
}

TEST(RivalSequence, MaynardDistinctContests)
{
 auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
 m.teams={Side::Left,Side::Right,Side::Left,Side::Right};
 m.ball.position={160,80}; m.ball.grounded=false;
 m.players[0].position={145,75}; m.players[0].grounded=false;
 m.players[1].position={170,80}; m.players[1].grounded=false;
 m.players[2].position={20,150}; m.players[3].position={300,150};
 RivalAI ai(Character::Maynard);
 ai.tick(visible_pitch(m),0,Role::Pressure); auto initial=ai.intent().play;
 ai.observe(visible_pitch(m),0,{{EventKind::Impact,1}});
 for(int i=0;i<5;++i) ai.observe(visible_pitch(m),0,{{EventKind::Impact,1}});
 ai.tick(visible_pitch(m),0,Role::Pressure); auto oneLoss=ai.intent().play;
 m.players[1].position={300,150}; for(int i=0;i<3;++i) ai.observe(visible_pitch(m),0,{});
 m.players[3].position={170,80}; m.players[3].grounded=false;
 ai.tick(visible_pitch(m),0,Role::Pressure);
 ai.observe(visible_pitch(m),0,{{EventKind::Impact,3}});
 ai.tick(visible_pitch(m),0,Role::Pressure); auto repeatedLosses=ai.intent().play;
 ai.kickoff(); ai.tick(visible_pitch(m),0,Role::Pressure); auto afterKickoff=ai.intent().play;
 m.ball.position.y=16; m.ball.grounded=true; m.players[3].position={170,19}; m.players[3].grounded=true;
 ai.observe(visible_pitch(m),0,{{EventKind::Impact,3,{},m.ball.position}});
 m.ball.position.y=80; m.ball.grounded=false; m.players[3].position={170,80}; m.players[3].grounded=false;
 ai.tick(visible_pitch(m),0,Role::Pressure); auto afterGroundSwitch=ai.intent().play;
 RivalAI fresh(Character::Maynard); fresh.tick(visible_pitch(m),0,Role::Pressure); auto freshMatch=fresh.intent().play;
 EXPECT_EQ(initial,Play::Cover); EXPECT_NE(oneLoss,Play::GuardLanding);
 EXPECT_EQ(repeatedLosses,Play::GuardLanding); EXPECT_EQ(afterKickoff,Play::GuardLanding);
 EXPECT_NE(afterGroundSwitch,Play::GuardLanding); EXPECT_EQ(freshMatch,Play::Cover);
}

TEST(RivalSequence, MaynardIgnoresUnrelatedAndPartnerImpacts)
{
 auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
 m.teams={Side::Left,Side::Right,Side::Left,Side::Right};
 m.ball.position={160,80}; m.ball.grounded=false;
 m.players[0].position={145,75}; m.players[0].grounded=false;
 m.players[1].position={170,80}; m.players[1].grounded=false;
 m.players[2].position={20,150}; m.players[3].position={300,150}; m.players[3].grounded=false;
 RivalAI ai(Character::Maynard);
 for(int n=0;n<2;++n) {
  ai.tick(visible_pitch(m),0,Role::Pressure);
  ai.observe(visible_pitch(m),0,{{EventKind::Impact,2},{EventKind::Impact,3}});
  m.players[1].position={300,150}; for(int i=0;i<3;++i) ai.observe(visible_pitch(m),0,{});
  m.players[1].position={170,80};
 }
 ai.tick(visible_pitch(m),0,Role::Pressure);
 EXPECT_NE(ai.intent().play,Play::GuardLanding);
}

TEST(RivalSequence, ChesterInterceptionCannotBeRearmedByLaterImpact)
{
 auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
 m.teams={Side::Left,Side::Right,Side::Left,Side::Right};
 m.ball.position={160,16}; m.ball.velocity={}; m.ball.grounded=true;
 m.players[0].position={130,19}; m.players[0].grounded=true;
 m.players[1].position={300,150}; m.players[2].position={20,150}; m.players[3].position={300,150};
 RivalAI ai(Character::Chester);
 ASSERT_NE(ai.tick(visible_pitch(m),0,Role::Pressure).dash,0);
 ai.observe(visible_pitch(m),0,{{EventKind::Impact,1}});
 ai.observe(visible_pitch(m),0,{{EventKind::Impact,0}});
 m.ball.position.y=32; m.ball.velocity.y=100; m.ball.grounded=false;
 EXPECT_TRUE(ai.tick(visible_pitch(m),0,Role::Pressure).jump);
 ai.observe(visible_pitch(m),0,{{EventKind::Impact,0}});
 m.ball.position.y=40;
 EXPECT_FALSE(ai.tick(visible_pitch(m),0,Role::Pressure).jump);
}

TEST(RivalSequence, ChesterCanPopStationaryGroundBall)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
 m.ball.position={160,16}; m.ball.velocity={}; m.ball.grounded=true;
 m.players[0].position={130,19}; m.players[0].grounded=true;
 m.players[1].position={300,150};
 RivalAI ai(Character::Chester);
 EXPECT_NE(ai.tick(visible_pitch(m),0,Role::Pressure).dash,0);
}

TEST(RivalSequence, ChesterInterceptionRestoresOrdinaryJumpWithoutRevivingCombo)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
 m.ball.position={160,16}; m.ball.velocity={}; m.ball.grounded=true;
 m.players[0].position={130,19}; m.players[0].grounded=true;
 m.players[1].position={300,150};
 RivalAI ai(Character::Chester);
 ASSERT_NE(ai.tick(visible_pitch(m),0,Role::Pressure).dash,0);
 m.ball.velocity={0,130}; m.ball.grounded=false;
 ai.observe(visible_pitch(m),0,{{EventKind::Impact,0}});
 ai.observe(visible_pitch(m),0,{{EventKind::Impact,1}});
 m.ball.position.y=40; m.ball.velocity.y=100; m.ball.grounded=false;
 EXPECT_TRUE(ai.tick(visible_pitch(m),0,Role::Pressure).jump);
 ai.observe(visible_pitch(m),0,{{EventKind::Impact,0}});
 m.ball.position.y=48;
 EXPECT_FALSE(ai.tick(visible_pitch(m),0,Role::Pressure).jump);
}

TEST(RivalSequence, ChesterEmergencyInterruptsArmedCombo)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
 m.ball.position={160,16}; m.ball.velocity={}; m.ball.grounded=true;
 m.players[0].position={130,19}; m.players[0].grounded=true;
 m.players[1].position={300,150};
 RivalAI ai(Character::Chester);
 ASSERT_NE(ai.tick(visible_pitch(m),0,Role::Pressure).dash,0);
 m.ball.velocity={0,130}; m.ball.grounded=false;
 ai.observe(visible_pitch(m),0,{{EventKind::Impact,0}});
 m.ball.position={60,70}; m.ball.velocity={-100,60}; m.ball.grounded=false;
 auto emergency=ai.tick(visible_pitch(m),0,Role::Pressure);
 EXPECT_EQ(ai.intent().play,Play::Defend); EXPECT_EQ(emergency.dash,0);
 m.ball.position={160,40}; m.ball.velocity={20,100};
 EXPECT_TRUE(ai.tick(visible_pitch(m),0,Role::Pressure).jump);
 ai.observe(visible_pitch(m),0,{{EventKind::Impact,0}});
 m.ball.position.y=48;
 EXPECT_FALSE(ai.tick(visible_pitch(m),0,Role::Pressure).jump);
}

TEST(RivalSequence, MaynardOneFrameGapDoesNotSplitContest)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
 m.ball.position={160,80}; m.ball.grounded=false;
 m.players[0].position={145,75}; m.players[0].grounded=false;
 m.players[1].position={170,80}; m.players[1].grounded=false;
 RivalAI ai(Character::Maynard);
 ai.tick(visible_pitch(m),0,Role::Pressure);
 ai.observe(visible_pitch(m),0,{{EventKind::Impact,1}});
 m.players[1].position={185,80}; ai.observe(visible_pitch(m),0,{});
 m.players[1].position={170,80}; ai.observe(visible_pitch(m),0,{{EventKind::Impact,1}});
 ai.tick(visible_pitch(m),0,Role::Pressure);
 EXPECT_NE(ai.intent().play,Play::GuardLanding);
}

TEST(RivalSequence, MaynardGroundProximityIsNotGroundPlay)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
 m.ball.position={160,80}; m.ball.grounded=false;
 m.players[0].position={145,75}; m.players[0].grounded=false;
 m.players[1].position={170,80}; m.players[1].grounded=false;
 RivalAI ai(Character::Maynard);
 ai.observe(visible_pitch(m),0,{{EventKind::Impact,1}});
 ai.kickoff();
 ai.observe(visible_pitch(m),0,{{EventKind::Impact,1}});
 ai.tick(visible_pitch(m),0,Role::Pressure);
 ASSERT_EQ(ai.intent().play,Play::GuardLanding);
 m.ball.position={160,16}; m.ball.grounded=true;
 m.players[1].position={170,19}; m.players[1].grounded=true;
 ai.observe(visible_pitch(m),0,{});
 m.ball.position={160,80}; m.ball.grounded=false;
 m.players[1].position={170,80}; m.players[1].grounded=false;
 ai.tick(visible_pitch(m),0,Role::Pressure);
 EXPECT_EQ(ai.intent().play,Play::GuardLanding);
 m.ball.position={160,16}; m.ball.grounded=true;
 m.players[1].position={170,19}; m.players[1].grounded=true;
 ai.observe(visible_pitch(m),0,{{EventKind::Impact,1,{},m.ball.position}});
 m.ball.position={160,80}; m.ball.grounded=false;
 m.players[1].position={170,80}; m.players[1].grounded=false;
 ai.tick(visible_pitch(m),0,Role::Pressure);
 EXPECT_NE(ai.intent().play,Play::GuardLanding);
}

TEST(RivalSequence, ChesterOnlySetsUpStationaryGroundBall)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
 m.ball.position={160,16}; m.ball.grounded=true;
 m.players[0].position={130,19}; m.players[0].grounded=true;
 m.players[1].position={300,150};
 for (float speed : {1.f,20.f}) {
  m.ball.velocity={speed,0}; RivalAI ai(Character::Chester);
  EXPECT_EQ(ai.tick(visible_pitch(m),0,Role::Pressure).dash,0);
 }
 m.ball.velocity={.5f,0}; RivalAI ai(Character::Chester);
 EXPECT_NE(ai.tick(visible_pitch(m),0,Role::Pressure).dash,0);
}

TEST(RivalSequence, ChesterRealDashPopAndMovingImpact)
{
 for (bool moving : {false,true}) {
  SCOPED_TRACE(moving);
  auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  m.players[1].position={300,150};
  RivalAI ai(Character::Chester);
  m.players[0].position={130,19}; m.players[0].grounded=true;
  m.ball.position={160,60}; m.ball.grounded=false;
  ASSERT_TRUE(ai.tick(visible_pitch(m),0,Role::Pressure).jump);
  m.ball.position={160,16}; m.ball.velocity={}; m.ball.grounded=true;
  m.players[0].position={130,19}; m.players[0].velocity={}; m.players[0].grounded=true;
  bool hit=false, dash=false;
  for (int i=0;i<12 && !hit;++i) {
   if (moving && i==1) m.ball.velocity={20,0};
   auto action=ai.tick(visible_pitch(m),0,Role::Pressure);
   if (i==0) { ASSERT_NE(action.dash,0); dash=true; }
   std::array<SeatAction,4> actions{}; actions[0]=action;
   auto events=step(m,actions);
   for (auto e:events) if (e.kind==EventKind::Impact && e.seat==0) hit=true;
   ai.observe(visible_pitch(m),0,events);
  }
  ASSERT_TRUE(dash); ASSERT_TRUE(hit);
  if (!moving) { EXPECT_GT(m.ball.velocity.y,100.f); EXPECT_NEAR(m.ball.velocity.x,0.f,.01f); }
  else EXPECT_GT(std::abs(m.ball.velocity.x),1.f);
  m.ball.position={160,48}; m.ball.velocity={0,100}; m.ball.grounded=false;
  m.players[0].position={130,19}; m.players[0].grounded=true;
  EXPECT_EQ(ai.tick(visible_pitch(m),0,Role::Pressure).jump,!moving);
 }
}

TEST(RivalSequence, MaynardLearningNeverOverridesRecovery)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
 m.ball.position={160,80}; m.ball.grounded=false;
 m.players[0].position={145,75}; m.players[0].grounded=false;
 m.players[1].position={170,80}; m.players[1].grounded=false;
 RivalAI ai(Character::Maynard);
 ai.observe(visible_pitch(m),0,{{EventKind::Impact,1}});
 ai.kickoff(); ai.observe(visible_pitch(m),0,{{EventKind::Impact,1}});
 ai.tick(visible_pitch(m),0,Role::Pressure);
 ASSERT_EQ(ai.intent().play,Play::GuardLanding);
 m.players[0].position={-10,75};
 ai.tick(visible_pitch(m),0,Role::Pressure);
 EXPECT_EQ(ai.intent().play,Play::Recover);
}

TEST(RivalSequence, ChesterArmedPopCancellationDoesNotBypassJumpCooldown)
{
 for (int interruption : {0,1,2}) {
  SCOPED_TRACE(interruption);
  auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
  m.players[1].position={300,150}; m.players[0].position={130,19}; m.players[0].grounded=true;
  m.ball.position={160,60}; m.ball.grounded=false;
  RivalAI ai(Character::Chester);
  ASSERT_TRUE(ai.tick(visible_pitch(m),0,Role::Pressure).jump);
  m.ball.position={160,16}; m.ball.velocity={}; m.ball.grounded=true;
  m.players[0].position={130,19}; m.players[0].velocity={}; m.players[0].grounded=true;
  bool hit=false;
  for (int i=0;i<9 && !hit;++i) {
   std::array<SeatAction,4> actions{}; actions[0]=ai.tick(visible_pitch(m),0,Role::Pressure);
   if (i==0) ASSERT_NE(actions[0].dash,0);
   auto events=step(m,actions);
   for (auto e:events) if (e.kind==EventKind::Impact && e.seat==0) hit=true;
   ai.observe(visible_pitch(m),0,events);
  }
  ASSERT_TRUE(hit); ASSERT_GT(m.ball.velocity.y,100.f);
  if (interruption==1) ai.observe(visible_pitch(m),0,{{EventKind::Impact,1}});
  if (interruption==2) {
   m.ball.position={60,70}; m.ball.velocity={-100,60}; m.ball.grounded=false;
   ai.tick(visible_pitch(m),0,Role::Pressure);
   ASSERT_EQ(ai.intent().play,Play::Defend);
  }
  m.ball.position={160,48}; m.ball.velocity={0,100}; m.ball.grounded=false;
  m.players[0].position={130,19}; m.players[0].grounded=true;
  EXPECT_EQ(ai.tick(visible_pitch(m),0,Role::Pressure).jump,interruption==0);
 }
}

TEST(RivalSequence, ChesterExpiredDashDoesNotCreditLaterStationaryHit)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
 m.players[1].position={300,150}; m.players[0].position={130,19}; m.players[0].grounded=true;
 m.ball.position={160,60}; m.ball.grounded=false;
 RivalAI ai(Character::Chester);
 ASSERT_TRUE(ai.tick(visible_pitch(m),0,Role::Pressure).jump);
 m.ball.position={160,16}; m.ball.velocity={}; m.ball.grounded=true;
 m.players[0].position={130,19}; m.players[0].velocity={}; m.players[0].grounded=true;
 std::array<SeatAction,4> actions{}; actions[0]=ai.tick(visible_pitch(m),0,Role::Pressure);
 ASSERT_NE(actions[0].dash,0);
 auto events=step(m,actions); ai.observe(visible_pitch(m),0,events);
 for (int i=0;i<9;++i) {
  m.ball.position={260,16}; m.ball.velocity={}; m.ball.grounded=true;
  actions={}; actions[0]=ai.tick(visible_pitch(m),0,Role::Pressure);
  events=step(m,actions); ai.observe(visible_pitch(m),0,events);
 }
 ASSERT_EQ(m.side_dashes[0].remaining_ticks,0);
 m.ball.position={160,16}; m.ball.velocity={}; m.ball.grounded=true;
 m.players[0].position={145,19}; m.players[0].velocity={100,0}; m.players[0].grounded=true;
 bool hit=false;
 for (int i=0;i<6 && !hit;++i) {
  actions={}; actions[0]=ai.tick(visible_pitch(m),0,Role::Pressure);
  actions[0].horizontal=1.f;
  events=step(m,actions);
  for (auto e:events) if (e.kind==EventKind::Impact && e.seat==0) hit=true;
  ai.observe(visible_pitch(m),0,events);
 }
 ASSERT_TRUE(hit); EXPECT_GT(std::abs(m.ball.velocity.x),1.f);
 m.ball.position={160,48}; m.ball.velocity={0,100}; m.ball.grounded=false;
 m.players[0].position={130,19}; m.players[0].grounded=true;
 EXPECT_FALSE(ai.tick(visible_pitch(m),0,Role::Pressure).jump);
}

TEST(RivalSequence, ChesterMissExpiresAtEndOfDashWindow)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
 m.players[1].position={300,150}; m.players[0].position={130,19}; m.players[0].grounded=true;
 m.ball.position={160,16}; m.ball.velocity={}; m.ball.grounded=true;
 RivalAI ai(Character::Chester);
 std::array<SeatAction,4> actions{}; actions[0]=ai.tick(visible_pitch(m),0,Role::Pressure);
 ASSERT_NE(actions[0].dash,0);
 auto events=step(m,actions); ai.observe(visible_pitch(m),0,events);
 for (int i=0;i<8;++i) {
  m.ball.position={260,16}; m.ball.velocity={}; m.ball.grounded=true;
  actions={}; actions[0]=ai.tick(visible_pitch(m),0,Role::Pressure);
  events=step(m,actions); ai.observe(visible_pitch(m),0,events);
  for (auto event:events) ASSERT_NE(event.kind,EventKind::Impact);
 }
 ASSERT_EQ(m.side_dashes[0].remaining_ticks,1);
 m.ball.position={160,48}; m.ball.velocity={0,100}; m.ball.grounded=false;
 m.players[0].position={130,19}; m.players[0].grounded=true;
 EXPECT_TRUE(ai.tick(visible_pitch(m),0,Role::Pressure).jump);
}

TEST(RivalSequence, ChesterEarnedPopSurvivesDashWindowExpiry)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
 m.players[1].position={300,150}; m.players[0].position={130,19}; m.players[0].grounded=true;
 m.ball.position={160,60}; m.ball.grounded=false;
 RivalAI ai(Character::Chester);
 ASSERT_TRUE(ai.tick(visible_pitch(m),0,Role::Pressure).jump);
 m.ball.position={160,16}; m.ball.velocity={}; m.ball.grounded=true;
 m.players[0].position={130,19}; m.players[0].velocity={}; m.players[0].grounded=true;
 bool hit=false;
 for (int i=0;i<9 && !hit;++i) {
  std::array<SeatAction,4> actions{}; actions[0]=ai.tick(visible_pitch(m),0,Role::Pressure);
  if (i==0) ASSERT_NE(actions[0].dash,0);
  auto events=step(m,actions);
  for (auto event:events) if (event.kind==EventKind::Impact && event.seat==0) hit=true;
  ai.observe(visible_pitch(m),0,events);
 }
 ASSERT_TRUE(hit); ASSERT_GT(m.ball.velocity.y,100.f);
 for (int i=0;i<10;++i) {
  m.ball.position={260,16}; m.ball.velocity={}; m.ball.grounded=true;
  EXPECT_FALSE(ai.tick(visible_pitch(m),0,Role::Pressure).jump);
  ai.observe(visible_pitch(m),0,{});
 }
 m.ball.position={160,48}; m.ball.velocity={0,100}; m.ball.grounded=false;
 m.players[0].position={130,19}; m.players[0].grounded=true;
 EXPECT_TRUE(ai.tick(visible_pitch(m),0,Role::Pressure).jump);
}

namespace {
struct SimulationSample {
 float px, py, bx, by, vx, vy, horizontal;
 int play, dash;
 bool jump, dive, impact, goal, grounded;
 bool operator==(const SimulationSample&) const = default;
};

bool legal_simulation_position(const arena::Layout& layout, const Body& body, Vec2 p)
{
 if (p.x-body.half.x<arena::field.left || p.x+body.half.x>arena::field.right ||
     p.y-body.half.y<arena::field.bottom || p.y+body.half.y>arena::field.top) return false;
 for (const auto& solid:layout.solids)
  if (p.x+body.half.x>solid.left && p.x-body.half.x<solid.right &&
      p.y+body.half.y>solid.bottom && p.y-body.half.y<solid.top) return false;
 for (const auto& c:layout.corners) {
  const float x=p.x+c.sx*body.half.x-c.cx, y=p.y+c.sy*body.half.y-c.cy;
  if (x*c.sx>0 && y*c.sy>0 && std::hypot(x,y)>c.radius) return false;
 }
 return true;
}

struct SimulationRun {
 std::vector<SimulationSample> trace;
 bool touched{}, scored{};
 int stalled{};
};

std::string simulation_tail(const SimulationRun& run)
{
 ::testing::Message out;
 const auto begin=run.trace.size()>8 ? run.trace.size()-8 : 0;
 for (std::size_t t=begin;t<run.trace.size();++t) {
  const auto& s=run.trace[t];
  out << " [t=" << t << " p=" << s.px << "," << s.py << " b=" << s.bx << "," << s.by
      << " v=" << s.vx << "," << s.vy << " move=" << s.horizontal << " play=" << s.play
      << " jump=" << s.jump << " dive=" << s.dive << " dash=" << s.dash << "]";
 }
 return out.GetString();
}

SimulationRun simulate_rival(Match match, int seat, Character character, int budget)
{
 RivalAI ai(character);
 ai.kickoff();
 SimulationRun result;
 int stalled=0;
 for (int tick=0; tick<budget && match.phase==Phase::Playing; ++tick) {
  std::array<SeatAction,4> actions{};
  actions[seat]=ai.tick(visible_pitch(match),seat,Role::Pressure);
  const auto before=match.players[seat].position;
  const auto events=step(match,actions);
  bool impact=false, goal=false;
  for (const auto& e:events) {
   impact |= e.kind==EventKind::Impact && e.seat==seat;
   goal |= e.kind==EventKind::GoalCrossing && e.side!=match.teams[seat];
  }
  result.touched |= impact;
  result.scored |= goal && result.touched;
  const auto& p=match.players[seat];
  const float motion=std::hypot(p.position.x-before.x,p.position.y-before.y);
  stalled=(std::abs(actions[seat].horizontal)>.5f && motion<.01f) ? stalled+1 : 0;
  result.stalled=std::max(result.stalled,stalled);
  result.trace.push_back({p.position.x,p.position.y,match.ball.position.x,match.ball.position.y,
                          match.ball.velocity.x,match.ball.velocity.y,actions[seat].horizontal,
                          static_cast<int>(ai.intent().play),actions[seat].dash,
                          actions[seat].jump,actions[seat].dive,impact,goal,p.grounded});
  ai.observe(visible_pitch(match),seat,events);
 }
 return result;
}
}

TEST(CpuSimulation, GeometryAndScoring)
{
 for (int map=0; map<arena::map_count; ++map) for (int seat : {0,1}) for (int profile=0; profile<8; ++profile) {
  const auto id=static_cast<arena::MapId>(map);
  SCOPED_TRACE(::testing::Message() << "map=" << arena::layout(id).name << " seat=" << seat << " profile=" << profile);
  auto match=make_match(Mode::OneVsOne,id);
  match.players[1-seat].position={seat==0 ? 290.f : 30.f,150.f};
  RivalAI dirty(static_cast<Character>(profile));
  for (int i=0;i<150;++i) dirty.tick(visible_pitch(match),seat,Role::Pressure);
  dirty.kickoff();
  RivalAI fresh(static_cast<Character>(profile));
  const auto a=dirty.tick(visible_pitch(match),seat,Role::Pressure);
  const auto b=fresh.tick(visible_pitch(match),seat,Role::Pressure);
  EXPECT_EQ(a.horizontal,b.horizontal); EXPECT_EQ(a.jump,b.jump);
  EXPECT_EQ(a.dash,b.dash); EXPECT_EQ(a.dive,b.dive);
  const auto first=simulate_rival(match,seat,static_cast<Character>(profile),900);
  const auto second=simulate_rival(match,seat,static_cast<Character>(profile),900);
  ASSERT_EQ(first.trace.size(),second.trace.size());
  for (std::size_t tick=0;tick<first.trace.size();++tick)
   ASSERT_TRUE(first.trace[tick]==second.trace[tick]) << "nondeterministic tick=" << tick;
  ASSERT_FALSE(first.trace.empty());
  const auto& last=first.trace.back();
  EXPECT_TRUE(first.touched) << "no ball touch within tick=" << first.trace.size()
   << " player=" << last.px << "," << last.py << " ball=" << last.bx << "," << last.by << " play=" << last.play << simulation_tail(first);
  EXPECT_LT(first.stalled,180) << "repeated blocked pursuit; max stalled ticks=" << first.stalled;
 }
 for (int map=0;map<arena::map_count;++map) for (int seat : {0,1}) for (int profile=0;profile<8;++profile) {
  const auto id=static_cast<arena::MapId>(map);
  const auto& layout=arena::layout(id);
  for (int kind=0;kind<4;++kind) {
   // Open has no supports or warps; several other layouts have no warp lanes.
   if (kind==2 && std::none_of(layout.solids.begin(),layout.solids.end(),[](const auto& b){ return b.droppable; })) continue;
   if (kind==3 && layout.warps.empty()) continue;
   SCOPED_TRACE(::testing::Message() << "map=" << layout.name << " seat=" << seat << " profile=" << profile << " fixture=" << kind);
   auto match=make_match(Mode::OneVsOne,id);
   auto& player=match.players[seat];
   std::optional<Vec2> start;
   for (int y=19;y<=163 && !start;++y) for (int x=12;x<=307 && !start;++x) {
    const Vec2 p{static_cast<float>(x),static_cast<float>(y)};
    if (!legal_simulation_position(layout,player,p)) continue;
    bool selected=false;
    if (kind==0) selected=(seat==0 ? x<=17 : x>=302);
    if (kind==1) for (const auto& cloud:layout.clouds)
     selected |= p.x>cloud.left+player.half.x && p.x<cloud.right-player.half.x &&
                 p.y>cloud.bottom+player.half.y && p.y<cloud.top-player.half.y;
    if (kind==2) for (const auto& platform:layout.solids)
     selected |= platform.droppable && x>platform.left+player.half.x && x<platform.right-player.half.x &&
                 std::abs(p.y-player.half.y-platform.top)<.01f;
    if (kind==3) for (const auto& warp:layout.warps) {
     const float offset=warp.floor_ceiling ? p.x : p.y;
     const float half=warp.floor_ceiling ? player.half.x : player.half.y;
     const bool inside=offset-half>=warp.low && offset+half<=warp.high;
     selected |= inside && (warp.floor_ceiling ? (seat==0 ? y==19 : y==163) : (seat==0 ? x==12 : x==307));
    }
    if (selected) start=p;
   }
   ASSERT_TRUE(start) << "no legal fixture placement";
   player.position=*start;
   player.grounded=kind==2 || (kind!=3 && start->y==19);
   match.players[1-seat].position={seat==0 ? 290.f : 30.f,150.f};
   const auto first=simulate_rival(match,seat,static_cast<Character>(profile),600);
   const auto second=simulate_rival(match,seat,static_cast<Character>(profile),600);
   ASSERT_EQ(first.trace.size(),second.trace.size());
   for (std::size_t tick=0;tick<first.trace.size();++tick)
    ASSERT_TRUE(first.trace[tick]==second.trace[tick]) << "nondeterministic tick=" << tick;
   ASSERT_FALSE(first.trace.empty());
   const auto& last=first.trace.back();
   const Vec2 end{last.px,last.py};
   bool in_cloud=false;
   for (const auto& cloud:layout.clouds)
    in_cloud |= end.x>cloud.left && end.x<cloud.right && end.y>cloud.bottom && end.y<cloud.top;
   const bool playable=last.grounded && legal_simulation_position(layout,player,end) && !in_cloud &&
       std::hypot(end.x-start->x,end.y-start->y)>10.f;
   EXPECT_TRUE(first.touched || playable)
    << "no touch or verified grounded, legal, cloud-free recovery tick=" << first.trace.size()
    << " player=" << last.px << "," << last.py << " ball=" << last.bx << "," << last.by << " play=" << last.play << simulation_tail(first);
   EXPECT_LT(first.stalled,180) << "repeated blocked pursuit ticks=" << first.stalled;
   int blocked_windows=0;
   for (std::size_t tick=120;tick<first.trace.size();tick+=120) {
    const auto& old=first.trace[tick-120];
    const auto& now=first.trace[tick];
    int pursuing=0;
    for (std::size_t n=tick-120;n<tick;++n) pursuing += std::abs(first.trace[n].horizontal)>.5f;
    const bool blocked=pursuing>=100 && std::hypot(now.px-old.px,now.py-old.py)<4.f;
    if (blocked) ++blocked_windows;
    EXPECT_LT(blocked_windows,3) << "recurring pursuit without progress at tick=" << tick << simulation_tail(first);
   }
  }
 }
 for (int seat : {0,1}) for (int profile=0;profile<8;++profile) {
  SCOPED_TRACE(::testing::Message() << "map=OPEN targetless seat=" << seat << " profile=" << profile);
  auto match=make_match(Mode::OneVsOne,arena::MapId::Open);
  match.players[seat].position={seat==0 ? 20.f : 300.f,19.f};
  match.ball.position={seat==0 ? 300.f : 20.f,160.f};
  RivalAI ai(static_cast<Character>(profile));
  ai.kickoff();
  for (int tick=0;tick<90;++tick) {
   const auto action=ai.tick(visible_pitch(match),seat,Role::Pressure);
   EXPECT_FALSE(action.jump) << "targetless jump tick=" << tick;
   EXPECT_FALSE(action.dive) << "targetless dive tick=" << tick;
   EXPECT_EQ(action.dash,0) << "targetless dash tick=" << tick;
   std::array<SeatAction,4> actions{}; actions[seat]=action;
   const auto events=step(match,actions);
   ai.observe(visible_pitch(match),seat,events);
   if (std::abs(match.ball.position.x-match.players[seat].position.x)<150.f ||
       match.ball.position.y-match.players[seat].position.y<100.f) break;
  }
 }
 for (auto map : {arena::MapId::Default,arena::MapId::Open,arena::MapId::ThreePlatforms,arena::MapId::FourPlatforms,arena::MapId::FivePlatforms,arena::MapId::Vertical})
  for (int seat : {0,1}) for (int profile=0;profile<8;++profile)
   for (int mouth=0;mouth<(map==arena::MapId::Vertical ? 2 : 1);++mouth) {
    SCOPED_TRACE(::testing::Message() << "map=" << arena::layout(map).name << " seat=" << seat << " profile=" << profile << " mouth=" << mouth);
    auto match=make_match(Mode::OneVsOne,map);
    const float dir=seat==0 ? 1.f : -1.f;
    match.players[1-seat].position={seat==0 ? 290.f : 30.f,150.f};
    if (map!=arena::MapId::FivePlatforms && map!=arena::MapId::Vertical) {
     match.ball.position={seat==0 ? 296.f : 23.f,70.f};
     match.players[seat].position={match.ball.position.x-dir*15.f,65.f};
     match.players[seat].velocity={dir*400.f,0};
    } else if (map==arena::MapId::FivePlatforms) {
     match.ball.position={seat==0 ? 128.f : 192.f,35.f};
     match.players[seat].position={match.ball.position.x-dir*15.f,30.f};
     match.players[seat].velocity={dir*400.f,0};
    } else {
     const float vertical=mouth==0 ? -1.f : 1.f;
     match.ball.position={seat==0 ? 103.f : 216.f,mouth==0 ? 35.f : 152.f};
     match.players[seat].position={match.ball.position.x,match.ball.position.y-vertical*22.f-5.f};
     match.players[seat].velocity={0,vertical*400.f};
    }
    match.ball.velocity={}; match.ball.grounded=false;
    match.players[seat].grounded=false;
    ASSERT_TRUE(legal_simulation_position(arena::layout(map),match.ball,match.ball.position));
    ASSERT_TRUE(legal_simulation_position(arena::layout(map),match.players[seat],match.players[seat].position));
    const auto run=simulate_rival(match,seat,static_cast<Character>(profile),300);
    const auto repeated=simulate_rival(match,seat,static_cast<Character>(profile),300);
    ASSERT_EQ(run.trace.size(),repeated.trace.size());
    for (std::size_t tick=0;tick<run.trace.size();++tick)
     ASSERT_TRUE(run.trace[tick]==repeated.trace[tick]) << "nondeterministic scoring tick=" << tick;
    ASSERT_FALSE(run.trace.empty());
    const auto& last=run.trace.back();
    EXPECT_TRUE(run.touched) << "no CPU impact tick=" << run.trace.size() << " ball=" << last.bx << "," << last.by;
    EXPECT_TRUE(run.scored) << "no opponent GoalCrossing after impact tick=" << run.trace.size()
     << " player=" << last.px << "," << last.py << " ball=" << last.bx << "," << last.by
     << " velocity=" << last.vx << "," << last.vy << " play=" << last.play << simulation_tail(run);
   }
}

TEST(CpuSimulation, UninterruptedOpenScoringFromRest)
{
 for (int seat : {0,1}) for (int profile=0;profile<8;++profile) {
  SCOPED_TRACE(::testing::Message() << "map=OPEN seat=" << seat << " profile=" << profile);
  auto match=make_match(Mode::OneVsOne,arena::MapId::Open);
  const float direction=seat==0 ? 1.f : -1.f;
  match.ball.position={seat==0 ? 270.f : 49.f,80.f}; match.ball.velocity={}; match.ball.grounded=false;
  match.players[seat].position={match.ball.position.x-direction*20.f,75.f};
  match.players[seat].velocity={}; match.players[seat].grounded=false;
  match.players[1-seat].position={seat==0 ? 20.f : 300.f,150.f};
  ASSERT_TRUE(legal_simulation_position(arena::layout(match.map),match.ball,match.ball.position));
  ASSERT_TRUE(legal_simulation_position(arena::layout(match.map),match.players[seat],match.players[seat].position));
  const auto initial=assess(visible_pitch(match),seat);
  ASSERT_TRUE(initial.reachable_finish);
  ASSERT_TRUE(open_lane(match,seat,initial.target));
  RivalAI ai(static_cast<Character>(profile));
  bool forward=false, goal=false; int tick=0;
  for (;tick<3000 && match.phase==Phase::Playing;++tick) {
   std::array<SeatAction,4> actions{}; actions[seat]=ai.tick(visible_pitch(match),seat,Role::Pressure);
   const auto events=step(match,actions);
   for (const auto& e:events) {
    if (e.kind==EventKind::Impact && e.seat==seat && match.ball.velocity.x*direction>0) forward=true;
    if (e.kind==EventKind::GoalCrossing && e.side!=match.teams[seat] && forward) goal=true;
   }
   ai.observe(visible_pitch(match),seat,events);
  }
  EXPECT_TRUE(forward) << "no forward CPU impact by tick=" << tick;
  EXPECT_TRUE(goal) << "no opposing GoalCrossing after forward impact by tick=" << tick
                    << " player=" << match.players[seat].position.x << "," << match.players[seat].position.y
                    << " ball=" << match.ball.position.x << "," << match.ball.position.y;
 }
}

TEST(CpuSimulation, EventuallyContactsSupportedBallAboveGroundedRival)
{
 for (int seat : {0,1}) for (int profile=0;profile<8;++profile) {
  SCOPED_TRACE(::testing::Message() << "seat=" << seat << " profile=" << profile);
  auto m=make_match(Mode::OneVsOne,arena::MapId::FourPlatforms);
  m.ball.position={seat==0 ? 101.f : 219.f,56.f}; m.ball.velocity={}; m.ball.grounded=true;
  m.players[seat].position={m.ball.position.x,19.f}; m.players[seat].velocity={}; m.players[seat].grounded=true;
  m.players[1-seat].position={seat==0 ? 290.f : 30.f,150.f};
  ASSERT_TRUE(legal_simulation_position(arena::layout(m.map),m.ball,m.ball.position));
  ASSERT_TRUE(legal_simulation_position(arena::layout(m.map),m.players[seat],m.players[seat].position));
  const auto run=simulate_rival(m,seat,static_cast<Character>(profile),900);
  EXPECT_TRUE(run.touched) << "no supported-ball contact within " << run.trace.size() << " ticks" << simulation_tail(run);
 }
}

TEST(CpuSimulation, NonstandardGoalsRequireActiveRival)
{
 for (auto map : {arena::MapId::FivePlatforms,arena::MapId::Vertical}) for (int seat : {0,1})
  for (int mouth=0;mouth<(map==arena::MapId::Vertical ? 2 : 1);++mouth) {
   SCOPED_TRACE(::testing::Message() << "map=" << arena::layout(map).name << " seat=" << seat << " mouth=" << mouth);
   auto initial=make_match(Mode::OneVsOne,map);
   const float dir=seat==0 ? 1.f : -1.f;
   initial.players[1-seat].position={seat==0 ? 290.f : 30.f,150.f};
   if (map==arena::MapId::FivePlatforms) {
    initial.ball.position={seat==0 ? 128.f : 192.f,35.f};
    initial.players[seat].position={initial.ball.position.x-dir*15.f,30.f};
   } else {
    initial.ball.position={seat==0 ? 103.f : 216.f,mouth==0 ? 40.f : 105.f};
    initial.players[seat].position={initial.ball.position.x+(mouth==0 && seat==0 ? -10.f : 0.f), mouth==0 ? 58.f : 70.f};
   }
   initial.ball.velocity={}; initial.ball.grounded=false;
   initial.players[seat].velocity={0.f, map==arena::MapId::Vertical ? (mouth==0 ? -100.f : -300.f) : 0.f};
   initial.players[seat].grounded=false;
   ASSERT_TRUE(legal_simulation_position(arena::layout(map),initial.ball,initial.ball.position));
   ASSERT_TRUE(legal_simulation_position(arena::layout(map),initial.players[seat],initial.players[seat].position));
   auto active=initial;
   RivalAI ai(Character::Kurt);
   bool impact=false, scored=false, commanded=false, commanded_before_impact=false; int tick=0;
   for (;tick<1800 && active.phase==Phase::Playing;++tick) {
    std::array<SeatAction,4> actions{}; actions[seat]=ai.tick(visible_pitch(active),seat,Role::Pressure);
    commanded |= actions[seat].horizontal!=0 || actions[seat].jump || actions[seat].dive || actions[seat].dash!=0;
    const auto events=step(active,actions);
    for (const auto& e:events) {
     if (e.kind==EventKind::Impact && e.seat==seat) { impact=true; commanded_before_impact |= commanded; }
     if (e.kind==EventKind::GoalCrossing && e.side!=active.teams[seat] && impact && active.last_scorer==seat &&
         (map!=arena::MapId::Vertical || (mouth==0 ? e.position.y<30.f : e.position.y>150.f))) scored=true;
    }
    ai.observe(visible_pitch(active),seat,events);
   }
   auto idle=initial;
   bool idle_impact=false, idle_crossing=false;
   for (int n=0;n<tick && idle.phase==Phase::Playing;++n) {
    const auto events=step(idle,{});
    for (const auto& e:events) {
     if (e.kind==EventKind::Impact && e.seat==seat) idle_impact=true;
     if (e.kind==EventKind::GoalCrossing && e.side!=idle.teams[seat]) idle_crossing=true;
    }
   }
   EXPECT_FALSE(idle_impact) << "neutral player contacted ball within " << tick << " ticks";
   EXPECT_FALSE(idle_crossing) << "neutral run crossed within " << tick << " ticks";
   EXPECT_TRUE(commanded_before_impact) << "no active command before CPU impact";
   EXPECT_TRUE(impact) << "no CPU impact tick=" << tick;
   EXPECT_TRUE(scored) << "no CPU-credited opposing crossing tick=" << tick << " ball=" << active.ball.position.x << "," << active.ball.position.y;
  }
}
