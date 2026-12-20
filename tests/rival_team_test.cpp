#include "app/rival_team.hpp"
#include <gtest/gtest.h>
using namespace speedball;

TEST(RivalTeam, SwitchAndShoot)
{
 for (Side side : {Side::Left, Side::Right}) {
  auto m=make_match(Mode::TwoVsTwo, arena::MapId::Open);
  Lineup lineup{}; lineup.mode=Mode::TwoVsTwo;
  int a=-1,b=-1;
  for (int i=0;i<4;++i) {
   lineup.seats[i].player=i; lineup.seats[i].team=m.teams[i];
   lineup.seats[i].cpu=m.teams[i]==side; lineup.seats[i].character=Character::Layne;
   if (lineup.seats[i].cpu) { if (a<0) a=i; else b=i; }
   else m.players[i].position={side==Side::Left ? 300.f : 20.f,150.f};
  }
  const float dir=side==Side::Left ? 1.f : -1.f;
  m.ball.position={160.f,19.f}; m.ball.velocity={};
  m.players[a].position={160.f-dir*20.f,19.f};
  m.players[b].position={160.f-dir*90.f,19.f};
  RivalTeam team(lineup);
  auto actions=team.decide(visible_pitch(m));
  EXPECT_EQ(team.role(a),Role::Pressure); EXPECT_EQ(team.role(b),Role::Cover);
  for(int i=0;i<4;++i) if (!lineup.seats[i].cpu) { EXPECT_EQ(actions[i].horizontal,0); EXPECT_FALSE(actions[i].jump); }
  m.players[a].position={160.f-dir*90.f,19.f};
  m.players[b].position={160.f-dir*20.f,19.f};
  team.decide(visible_pitch(m));
  EXPECT_EQ(team.role(b),Role::Pressure); EXPECT_EQ(team.role(a),Role::Cover);
  m.players[a].position=m.players[b].position;
  for(int i=0;i<20;++i) { team.decide(visible_pitch(m)); EXPECT_EQ(team.role(b),Role::Pressure); }
  team.kickoff(); team.decide(visible_pitch(m)); EXPECT_EQ(team.role(a),Role::Pressure);
 }
}

TEST(RivalTeam, SoloPressure)
{
 auto m=make_match(Mode::OneVsOne,arena::MapId::Open);
 Lineup lineup{}; lineup.seats[1].player=1; lineup.seats[1].cpu=true;
 RivalTeam team(lineup); auto actions=team.decide(visible_pitch(m));
 EXPECT_EQ(team.role(1),Role::Pressure); EXPECT_EQ(actions[0].horizontal,0);
}

TEST(RivalTeam, EachSeatAttacksAfterCover)
{
 for (Side side : {Side::Left, Side::Right}) for (int attacker=0;attacker<2;++attacker) {
  auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
  Lineup lineup{}; lineup.mode=Mode::TwoVsTwo; int cpus[2], n=0;
  for (int i=0;i<4;++i) {
   lineup.seats[i].cpu=m.teams[i]==side; lineup.seats[i].character=Character::Layne;
   if (lineup.seats[i].cpu) cpus[n++]=i;
   else m.players[i].position={side==Side::Left ? 300.f : 20.f,150.f};
  }
  const float dir=side==Side::Left ? 1.f : -1.f;
  m.ball.position={160.f,19.f}; m.ball.velocity={};
  m.players[cpus[attacker]].position={160.f-dir*100.f,19.f};
  m.players[cpus[1-attacker]].position={160.f-dir*20.f,19.f};
  RivalTeam team(lineup); team.decide(visible_pitch(m));
  ASSERT_EQ(team.role(cpus[attacker]),Role::Cover);
  m.players[cpus[attacker]].position={160.f-dir*35.f,19.f};
  m.players[cpus[1-attacker]].position={160.f-dir*110.f,19.f};
  bool touched=false;
  for(int t=0;t<300 && m.phase==Phase::Playing && !touched;++t) {
   auto actions=team.decide(visible_pitch(m));
   auto events=step(m,actions);
   for(const auto& event:events) if(event.kind==EventKind::Impact && event.seat==cpus[attacker]) touched=true;
   team.observe(visible_pitch(m),events);
  }
  EXPECT_TRUE(touched) << "side " << static_cast<int>(side) << " seat " << attacker;
 }
}

TEST(RivalTeam, FinishPrefersShootingSide)
{
 for (Side side : {Side::Left,Side::Right}) {
  auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
  m.teams={side,side==Side::Left ? Side::Right : Side::Left,side,side==Side::Left ? Side::Right : Side::Left};
  Lineup lineup{}; lineup.mode=Mode::TwoVsTwo; lineup.seats[0].cpu=lineup.seats[2].cpu=true;
  const float dir=side==Side::Left ? 1.f : -1.f;
  m.ball.position={side==Side::Left ? 275.f : 44.f,70.f}; m.ball.velocity={};
  m.players[0].position={m.ball.position.x+dir*5.f,70.f};
  m.players[2].position={m.ball.position.x-dir*20.f,70.f};
  m.players[1].position=m.players[3].position={160.f,150.f};
  RivalTeam team(lineup); team.decide(visible_pitch(m));
  EXPECT_EQ(team.role(2),Role::Pressure);
 }
}

TEST(RivalTeam, CoverMovesIntoCounterLane)
{
 for (Side side : {Side::Left,Side::Right}) {
  auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
  m.teams={side,side==Side::Left ? Side::Right : Side::Left,side,side==Side::Left ? Side::Right : Side::Left};
  Lineup lineup{}; lineup.mode=Mode::TwoVsTwo; lineup.seats[0].cpu=lineup.seats[2].cpu=true;
  const float dir=side==Side::Left ? 1.f : -1.f;
  m.ball.position={160.f,19.f}; m.ball.velocity={};
  m.players[0].position={160.f-dir*18.f,19.f};
  m.players[2].position={160.f-dir*28.f,19.f};
  m.players[1].position=m.players[3].position={side==Side::Left ? 300.f : 20.f,150.f};
  RivalTeam team(lineup); const auto actions=team.decide(visible_pitch(m));
  ASSERT_EQ(team.role(0),Role::Pressure); ASSERT_EQ(team.role(2),Role::Cover);
  EXPECT_GT(actions[0].horizontal*dir,0.f);
  EXPECT_LT(actions[2].horizontal*dir,0.f);
  auto events=step(m,actions); team.observe(visible_pitch(m),events);
 }
}

TEST(RivalTeam, IndependentTwins)
{
 auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
 Lineup lineup{}; lineup.mode=Mode::TwoVsTwo;
 lineup.seats[0].cpu=lineup.seats[1].cpu=true;
 lineup.seats[0].character=lineup.seats[1].character=Character::Maynard;
 RivalTeam team(lineup);
 for(int contest=0;contest<2;++contest) {
  m.ball.position={160,80}; m.ball.velocity={}; m.ball.grounded=false;
  m.players[0].position={145,75}; m.players[0].velocity={}; m.players[0].grounded=false;
  m.players[1].position={30,140}; m.players[1].velocity={}; m.players[1].grounded=false;
  m.players[2].position={170,80}; m.players[2].velocity={-100,0}; m.players[2].grounded=false;
  m.players[3].position={300,150}; m.players[3].velocity={}; m.players[3].grounded=false;
  m.ball_contacts={};
  auto actions=team.decide(visible_pitch(m)); auto events=step(m,actions);
  bool human_hit=false; for(const auto& e:events) if(e.kind==EventKind::Impact && e.seat==2) human_hit=true;
  ASSERT_TRUE(human_hit);
  team.observe(visible_pitch(m),events);
  m.players[2].position={300,150};
  for(int i=0;i<3;++i) { auto a=team.decide(visible_pitch(m)); auto e=step(m,a); team.observe(visible_pitch(m),e); }
 }
 team.kickoff();
 auto probe=[&](int seat) {
  m.ball.position={160,80}; m.ball.velocity={100,0}; m.ball.grounded=false;
  m.players[seat].position={145,75}; m.players[seat].velocity={}; m.players[seat].grounded=false;
  m.players[1-seat].position={30,140}; m.players[1-seat].velocity={}; m.players[1-seat].grounded=false;
  m.players[2].position={170,80}; m.players[2].velocity={}; m.players[2].grounded=false;
  m.players[3].position={300,150}; m.players[3].velocity={}; m.players[3].grounded=false;
  auto actions=team.decide(visible_pitch(m));
  EXPECT_EQ(team.role(seat),Role::Pressure);
  return actions[seat].horizontal;
 };
 EXPECT_GT(probe(0),0);
 EXPECT_LT(probe(1),0);
}

TEST(RivalTeam, FormerCoverFinishesOpenShot)
{
 for (Side side : {Side::Left,Side::Right}) for (int shooter : {0,1}) {
  SCOPED_TRACE(static_cast<int>(side));
  SCOPED_TRACE(shooter);
  auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
  m.teams={side,side,side==Side::Left ? Side::Right : Side::Left,side==Side::Left ? Side::Right : Side::Left};
  Lineup lineup{}; lineup.mode=Mode::TwoVsTwo;
  lineup.seats[0].cpu=lineup.seats[1].cpu=true;
  const float dir=side==Side::Left ? 1.f : -1.f;
  m.ball.position={160,70}; m.ball.velocity={}; m.ball.grounded=false;
  m.players[shooter].position={160-dir*90,70};
  m.players[1-shooter].position={160-dir*20,70};
  m.players[2].position=m.players[3].position={160,150};
  RivalTeam team(lineup); team.decide(visible_pitch(m));
  ASSERT_EQ(team.role(shooter),Role::Cover);
  m.ball.position={160,16}; m.ball.velocity={}; m.ball.grounded=true;
  m.players[shooter].position={160-dir*25,19}; m.players[shooter].velocity={}; m.players[shooter].grounded=true;
  m.players[1-shooter].position={160-dir*100,19};
  auto approach=team.decide(visible_pitch(m));
  ASSERT_EQ(team.role(shooter),Role::Pressure);
  ASSERT_GT(approach[shooter].horizontal*dir,0);
  auto approach_events=step(m,approach); team.observe(visible_pitch(m),approach_events);
  m.ball.position={side==Side::Left ? 296.f : 23.f,70}; m.ball.velocity={}; m.ball.grounded=false;
  m.players[shooter].position={m.ball.position.x-dir*15,65}; m.players[shooter].velocity={dir*400,0}; m.players[shooter].grounded=false;
  m.players[1-shooter].position={160,140}; m.players[1-shooter].velocity={}; m.players[1-shooter].grounded=false;
  bool shot=false, goal=false;
  for(int t=0;t<160 && m.phase==Phase::Playing;++t) {
   auto actions=team.decide(visible_pitch(m));
   auto events=step(m,actions);
   for(const auto& e:events) {
    if(e.kind==EventKind::Impact && e.seat==shooter) {
     shot=true; EXPECT_GT(actions[shooter].horizontal*dir,0); EXPECT_GT(m.ball.velocity.x*dir,0);
    }
    if(e.kind==EventKind::GoalCrossing && e.side!=side && shot) goal=true;
   }
   team.observe(visible_pitch(m),events);
  }
  EXPECT_TRUE(shot); EXPECT_TRUE(goal) << "phase=" << static_cast<int>(m.phase) << " ball=" << m.ball.position.x << "," << m.ball.position.y << " velocity=" << m.ball.velocity.x << "," << m.ball.velocity.y << " last=" << m.last_ball_touch.value_or(-1);
 }
}

TEST(RivalTeam, ThreatSelectsClosestDefender)
{
 for (Side side : {Side::Left,Side::Right}) {
  auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
  m.teams={side,side,side==Side::Left ? Side::Right : Side::Left,side==Side::Left ? Side::Right : Side::Left};
  Lineup lineup{}; lineup.mode=Mode::TwoVsTwo; lineup.seats[0].cpu=lineup.seats[1].cpu=true;
  const float sign=side==Side::Left ? 1.f : -1.f;
  m.ball.position={side==Side::Left ? 60.f : 259.f,70}; m.ball.velocity={-sign*100.f,60}; m.ball.grounded=false;
  m.players[0].position={side==Side::Left ? 100.f : 219.f,70};
  m.players[1].position={side==Side::Left ? 25.f : 294.f,70};
  m.players[2].position=m.players[3].position={160,150};
  ASSERT_TRUE(assess(visible_pitch(m),0).own_threat);
  RivalTeam team(lineup); auto actions=team.decide(visible_pitch(m));
  EXPECT_EQ(team.role(1),Role::Pressure);
  auto events=step(m,actions); team.observe(visible_pitch(m),events);
 }
}

TEST(RivalTeam, CoverDoesNotDuplicateOpenFinish)
{
 for (Side side : {Side::Left,Side::Right}) {
  auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
  m.teams={side,side,side==Side::Left ? Side::Right : Side::Left,side==Side::Left ? Side::Right : Side::Left};
  Lineup lineup{}; lineup.mode=Mode::TwoVsTwo; lineup.seats[0].cpu=lineup.seats[1].cpu=true;
  const float dir=side==Side::Left ? 1.f : -1.f;
  m.ball.position={side==Side::Left ? 280.f : 39.f,16}; m.ball.grounded=true;
  m.players[0].position={m.ball.position.x-dir*22,19};
  m.players[1].position={m.ball.position.x-dir*22,19};
  m.players[2].position=m.players[3].position={160,150};
  RivalTeam team(lineup);
  const auto actions=team.decide(visible_pitch(m));
  ASSERT_EQ(team.role(1),Role::Cover);
  EXPECT_LT(actions[1].horizontal*dir,0);
  auto events=step(m,actions); team.observe(visible_pitch(m),events);
 }
}

TEST(RivalTeam, TwoFinishersDoNotBothAttack)
{
 for (Side side : {Side::Left,Side::Right}) {
  auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
  m.teams={side,side,side==Side::Left ? Side::Right : Side::Left,side==Side::Left ? Side::Right : Side::Left};
  Lineup lineup{}; lineup.mode=Mode::TwoVsTwo; lineup.seats[0].cpu=lineup.seats[1].cpu=true;
  float dir=side==Side::Left ? 1.f : -1.f;
  m.ball.position={side==Side::Left ? 280.f : 39.f,16}; m.ball.velocity={}; m.ball.grounded=true;
  m.players[0].position={m.ball.position.x-dir*22,19}; m.players[1].position=m.players[0].position;
  m.players[2].position=m.players[3].position={160,150};
  ASSERT_TRUE(assess(visible_pitch(m),0).reachable_finish); ASSERT_TRUE(assess(visible_pitch(m),1).reachable_finish);
  RivalTeam team(lineup); auto actions=team.decide(visible_pitch(m));
  ASSERT_EQ(team.role(0),Role::Pressure); ASSERT_EQ(team.role(1),Role::Cover);
  EXPECT_GT(actions[0].horizontal*dir,0); EXPECT_LT(actions[1].horizontal*dir,0);
 }
}

TEST(RivalTeam, DangerSupportDoesNotChaseRescue)
{
 for (Side side : {Side::Left,Side::Right}) {
  auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
  m.teams={side,side,side==Side::Left ? Side::Right : Side::Left,side==Side::Left ? Side::Right : Side::Left};
  Lineup lineup{}; lineup.mode=Mode::TwoVsTwo; lineup.seats[0].cpu=lineup.seats[1].cpu=true;
  float dir=side==Side::Left ? 1.f : -1.f;
  m.ball.position={side==Side::Left ? 60.f : 259.f,70}; m.ball.velocity={-dir*100,60}; m.ball.grounded=false;
  m.players[0].position={side==Side::Left ? 25.f : 294.f,70};
  m.players[1].position={side==Side::Left ? 45.f : 274.f,70};
  m.players[2].position=m.players[3].position={160,150};
  ASSERT_TRUE(assess(visible_pitch(m),0).own_threat);
  RivalTeam team(lineup); auto actions=team.decide(visible_pitch(m));
  ASSERT_EQ(team.role(0),Role::Pressure); ASSERT_EQ(team.role(1),Role::Cover);
  EXPECT_LT(actions[0].horizontal*dir,0); EXPECT_GT(actions[1].horizontal*dir,0);
  auto events=step(m,actions); team.observe(visible_pitch(m),events);
 }
}

TEST(RivalTeam, MovingBallChangesBestLane)
{
 auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
 Lineup lineup{}; lineup.mode=Mode::TwoVsTwo; lineup.seats[0].cpu=lineup.seats[1].cpu=true;
 m.ball.position={160,70}; m.ball.velocity={}; m.ball.grounded=false;
 m.players[0].position={140,70}; m.players[1].position={190,70};
 m.players[2].position=m.players[3].position={300,150};
 RivalTeam team(lineup); team.decide(visible_pitch(m)); ASSERT_EQ(team.role(0),Role::Pressure);
 m.ball.velocity={120,0}; team.decide(visible_pitch(m));
 EXPECT_EQ(team.role(1),Role::Pressure);
 for(int i=0;i<10;++i) { team.decide(visible_pitch(m)); EXPECT_EQ(team.role(1),Role::Pressure); }
}

TEST(RivalTeam, DoesNotAwardBlockedShootingSide)
{
 for (Side side : {Side::Left,Side::Right}) {
  auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
  m.teams={side,side,side==Side::Left ? Side::Right : Side::Left,side==Side::Left ? Side::Right : Side::Left};
  Lineup lineup{}; lineup.mode=Mode::TwoVsTwo; lineup.seats[0].cpu=lineup.seats[1].cpu=true;
  float dir=side==Side::Left ? 1.f : -1.f;
  m.ball.position={side==Side::Left ? 300.f : 19.f,70}; m.ball.velocity={}; m.ball.grounded=false;
  m.players[0].position={m.ball.position.x+dir*7,70};
  m.players[1].position={m.ball.position.x-dir*40,70};
  m.players[1].grounded=true;
  m.players[2].position=m.players[3].position={160,150};
  RivalTeam team(lineup); auto actions=team.decide(visible_pitch(m));
  EXPECT_EQ(team.role(1),Role::Pressure);
  EXPECT_GT(actions[1].horizontal*dir,0);
 }
}

TEST(RivalTeam, CoverWaitingDoesNotRecoverAfterPromotion)
{
 for (Side side : {Side::Left,Side::Right}) {
  auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
  m.teams={side,side,side==Side::Left ? Side::Right : Side::Left,side==Side::Left ? Side::Right : Side::Left};
  Lineup lineup{}; lineup.mode=Mode::TwoVsTwo; lineup.seats[0].cpu=lineup.seats[1].cpu=true;
  float dir=side==Side::Left ? 1.f : -1.f;
  m.ball.position={side==Side::Left ? 275.f : 44.f,16}; m.ball.velocity={}; m.ball.grounded=true;
  m.players[0].position={m.ball.position.x-dir*20,19}; m.players[1].position={m.ball.position.x-dir*35,19};
  m.players[2].position=m.players[3].position={160,150};
  RivalTeam team(lineup);
  for(int i=0;i<140;++i) { auto actions=team.decide(visible_pitch(m)); ASSERT_EQ(team.role(1),Role::Cover); EXPECT_EQ(actions[1].horizontal,0); }
  m.ball.position.x-=dir*5; m.ball.position.y=24; m.ball.grounded=false;
  m.players[0].position={160,150};
  ASSERT_TRUE(assess(visible_pitch(m),1).reachable_finish);
  auto actions=team.decide(visible_pitch(m));
  ASSERT_EQ(team.role(1),Role::Pressure);
  EXPECT_GT(actions[1].horizontal*dir,0);
  const float before=m.players[1].position.x;
  auto events=step(m,actions); team.observe(visible_pitch(m),events);
  EXPECT_GT((m.players[1].position.x-before)*dir,0);
 }
}

TEST(RivalTeam, PredictedLaneDrivesMotor)
{
 auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
 Lineup lineup{}; lineup.mode=Mode::TwoVsTwo; lineup.seats[0].cpu=lineup.seats[1].cpu=true;
 m.ball.position={160,70}; m.ball.velocity={}; m.ball.grounded=false;
 m.players[0].position={140,70}; m.players[1].position={175,70};
 m.players[2].position=m.players[3].position={300,150};
 RivalTeam team(lineup); team.decide(visible_pitch(m)); ASSERT_EQ(team.role(0),Role::Pressure);
 m.ball.velocity={120,0}; auto actions=team.decide(visible_pitch(m));
 ASSERT_EQ(team.role(1),Role::Pressure);
 EXPECT_GT(actions[1].horizontal,0);
}

TEST(RivalTeam, EachSeatUninterruptedOpenScoringFromRest)
{
 for (Side side : {Side::Left,Side::Right}) for (int shooter : {0,1}) {
  SCOPED_TRACE(::testing::Message() << "side=" << static_cast<int>(side) << " shooter=" << shooter);
  auto m=make_match(Mode::TwoVsTwo,arena::MapId::Open);
  const auto enemy=side==Side::Left ? Side::Right : Side::Left;
  m.teams={side,side,enemy,enemy};
  Lineup lineup{}; lineup.mode=Mode::TwoVsTwo;
  lineup.seats[0].cpu=lineup.seats[1].cpu=true;
  lineup.seats[0].character=lineup.seats[1].character=Character::Layne;
  const float dir=side==Side::Left ? 1.f : -1.f;
  m.ball.position={side==Side::Left ? 250.f : 69.f,60}; m.ball.velocity={}; m.ball.grounded=false;
  m.players[shooter].position={m.ball.position.x-dir*18,55}; m.players[shooter].velocity={}; m.players[shooter].grounded=false;
  m.players[1-shooter].position={side==Side::Left ? 30.f : 290.f,100}; m.players[1-shooter].velocity={}; m.players[1-shooter].grounded=false;
  m.players[2].position={side==Side::Left ? 20.f : 300.f,150};
  m.players[3].position={side==Side::Left ? 40.f : 280.f,150};
  ASSERT_TRUE(assess(visible_pitch(m),shooter).reachable_finish);
  RivalTeam team(lineup);
  bool forward=false, goal=false, credited=false; int tick=0;
  for (;tick<3000 && m.phase==Phase::Playing;++tick) {
   const auto actions=team.decide(visible_pitch(m));
   const auto events=step(m,actions);
   for (const auto& e:events) {
    if (e.kind==EventKind::Impact && e.seat==shooter && m.ball.velocity.x*dir>0) forward=true;
    if (e.kind==EventKind::GoalCrossing && e.side==enemy && forward) {
     goal=true;
     credited=m.last_scorer==shooter;
    }
   }
   team.observe(visible_pitch(m),events);
  }
  EXPECT_TRUE(forward) << "shooter did not make a forward impact by tick=" << tick;
  EXPECT_TRUE(goal) << "no opposing crossing after shooter impact by tick=" << tick
                    << " ball=" << m.ball.position.x << "," << m.ball.position.y;
  EXPECT_TRUE(credited) << "designated shooter not credited at crossing; last_scorer="
                        << m.last_scorer.value_or(-1) << " tick=" << tick;
 }
}
