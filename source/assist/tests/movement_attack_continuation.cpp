#include "../source/external_planner.h"
#include <cassert>
#include <cstdio>
#include <memory>
using namespace assist;
using namespace assist::planner;
namespace {
struct Scenario {
 std::unique_ptr<World> storage=std::make_unique<World>();
 World&w=*storage;Planner planner;Actor&a=w.actors[0];Actor&enemy=w.actors[1];
 bool magnetic;
 explicit Scenario(bool mag):magnetic(mag){
  w.match=1;w.frame=100;w.tick=1000;w.count=2;w.intentCount=1;w.combatCount=1;
  a.id=10;a.flags=Own;a.kind=2;a.x=a.y=8192;a.mission=2;a.queued=-1;
  a.sourcePointer=0x10000;a.type=0x20000;a.destinationCell=40040;a.combatFirst=0;a.combatCount=1;
  a.weapons[0]={1024,0,uint32_t(GroundWeapon|(mag?MagneticWeapon|LocomotorWeapon:0)),0x7ff};
  enemy.id=20;enemy.flags=Enemy;enemy.kind=2;enemy.x=8704;enemy.y=8192;enemy.sourcePointer=0x12000;enemy.cost=100;
  w.intents[0]={10,40040,0,mag?MagnetronMove:OrdinaryMove,0};
  w.combat[0]={20,uint32_t(RetailCandidate|InAcquisitionRange|InWeaponRange|(mag?MagneticCandidate:0)),0,1.f,100};
 }
 std::vector<Order> step(int frame){
  w.tick+=100;w.frame=frame;
  return planner.step(w,magnetic?MagnetronInput:AdvancedInput,200,300,60,10,0,2);
 }
 void accept(const Order&o){planner.accepted(o,w.frame);}
 static void assertOrder(const std::vector<Order>&v,int mission,uint32_t target,uint32_t cell){
  assert(v.size()==1&&v[0].mission==mission&&v[0].target==target&&v[0].destination==cell);
 }
};
}
int main(){
 for(bool magnetic:{false,true}){
  Scenario s(magnetic);
  auto v=s.step(100);Scenario::assertOrder(v,1,20,0);s.accept(v[0]);
  // Original Move is still executing; duplicate Attack must not reset it.
  assert(s.step(101).empty());
  // A target may already be visible before the native Attack mission runs.
  s.a.queued=1;s.a.target=20;
  assert(s.step(102).empty());
  s.a.mission=1;s.a.queued=-1;s.a.destinationCell=0;
  assert(s.step(103).empty());
  // No published actors / incomplete scan must not cancel the explicit task.
  s.w.count=0;assert(s.step(104).empty()&&s.planner.hasJobs());
  s.w.count=2;s.a.combatFirst=UnknownCommandObservation;s.a.combatCount=0;s.a.target=0;s.a.mission=5;
  assert(s.step(105).empty()&&s.planner.hasJobs());
  s.a.combatFirst=-1;assert(s.step(106).empty()&&s.planner.hasJobs());
  // On the next complete scan the overwritten attack is repaired, not
  // delayed until the old 12-frame timeout. The winner is re-evaluated.
  s.a.combatFirst=0;s.a.combatCount=1;
  v=s.step(107);Scenario::assertOrder(v,1,20,0);s.accept(v[0]);
  for(int f=108;f<112;++f)assert(s.step(f).empty());
  // Player's new command invalidates the episode immediately.
  ++s.a.manualVersion;assert(s.step(112).empty()&&!s.planner.hasJobs());
 }
 for(bool magnetic:{false,true}){
  Scenario s(magnetic);s.a.combatCount=s.w.combatCount=0;
  assert(s.step(100).empty()); // native Move to same anchor, no duplicate
  // Original motion stops off-destination; restore the original anchor.
  s.a.x+=32;s.step(101);s.a.mission=5;s.a.destinationCell=0;
  auto v=s.step(114);Scenario::assertOrder(v,2,0,40040);s.accept(v[0]);
  s.a.queued=2;s.a.destinationCell=40040;assert(s.step(115).empty());
  s.a.mission=2;s.a.queued=-1;assert(s.step(116).empty());
  s.a.mission=5;s.a.destinationCell=0;
  v=s.step(118);Scenario::assertOrder(v,2,0,40040);s.accept(v[0]);
  assert(s.step(119).empty());
  // Actual arrival is never repaired as an interruption.
  s.a.x=s.a.y=40*256+128;s.a.mission=2;s.a.destinationCell=40040;
  s.step(120);s.a.mission=5;s.a.destinationCell=0;
  v=s.step(121);for(const auto&o:v)assert(o.mission!=2);
 }
 // A consistently interrupted unreachable route still exhausts the original
 // no-progress budget. Receipt renewal must not reset this timer forever.
 Scenario s(false);s.a.combatCount=s.w.combatCount=0;
 s.a.mission=5;s.a.destinationCell=0;
 auto v=s.step(100);Scenario::assertOrder(v,2,0,40040);s.accept(v[0]);
 for(int f=101;f<160;++f){
  v=s.step(f);for(auto&o:v){assert(o.mission==2);s.accept(o);}
 }
 v=s.step(161);Scenario::assertOrder(v,5,0,0);
 std::puts("PASS advanced and magnetic continuity: queued receipt, positive loss, incomplete coverage, manual cancellation, route restoration, arrival and bounded stall");
}
