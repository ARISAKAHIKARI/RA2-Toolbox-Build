#include "../source/external_planner.h"
#include <cassert>
#include <cstdio>
#include <memory>
using namespace assist;
using namespace assist::planner;
int main(){
 auto mem=std::make_unique<World>();auto&w=*mem;Planner p;
 w.match=1;w.frame=100;w.tick=1000;w.count=3;w.intentCount=1;w.combatCount=1;
 auto&a=w.actors[0];a.id=10;a.flags=Own;a.kind=2;a.x=a.y=8192;
 a.sourcePointer=0x10000;a.combatFirst=0;a.combatCount=1;
 a.target=20;a.mission=5;a.queued=1;
 for(int i=1;i<3;++i){
  auto&v=w.actors[i];v.id=19+i;v.flags=Enemy;v.kind=2;v.x=a.x+i*128;v.y=a.y;
  v.sourcePointer=0x10000+i*0x2000;v.cost=i==1?20000:1;
 }
 w.intents[0]={10,32032,0,OrdinaryMove,IntentGlobal|intentStanceFlags(unitmodes::AttackStance)};
 w.combat[0]={21,RetailCandidate|InAcquisitionRange|InWeaponRange,0,1.f,100};
 auto step=[&](int priority=0){
  ++w.frame;w.tick+=150;return p.step(w,AdvancedInput,200,300,90,10,priority,4);
 };
 // The winner is different from the still-pending native target, which
 // need not occur in a single-winner publication at all.
 assert(step().empty());
 a.queued=-1;a.mission=1;a.flags|=BurstFiring;
 assert(step().empty());a.flags&=~uint32_t(BurstFiring);a.flags|=SustainedFire;
 assert(step().empty());a.flags&=~uint32_t(SustainedFire);
 auto orders=step();assert(orders.size()==1&&orders[0].target==21&&orders[0].mission==1);
 p.accepted(orders[0],w.frame);
 ++a.manualVersion;assert(step().empty()&&!p.hasJobs());
 // A missing/partial capture must not be interpreted as completed-empty.
 p.reset();a.manualVersion=0;a.target=0;a.mission=5;a.combatFirst=-1;
 assert(step().empty());
 // The panel's ordinary Attack remains native-ranked even if the persisted
 // custom Value ID is selected. Advanced move gets the custom comparator.
 p.reset();a.combatFirst=0;a.combatCount=w.combatCount=2;
 w.combat[0]={20,RetailCandidate|InAcquisitionRange|InWeaponRange,0,1.f,10};
 w.combat[1]={21,RetailCandidate|InAcquisitionRange|InWeaponRange,0,1.f,100};
 orders=step();assert(orders.size()==1&&orders[0].target==21);
 p.reset();w.intents[0].global=0;orders=step();
 assert(orders.size()==1&&orders[0].target==20);
 p.reset();w.combat[0].flags=RetailCandidate|InAcquisitionRange;
 orders=step();assert(orders.size()==1&&orders[0].target==21);
 // The production single-winner scanner may replace an automatic target
 // even while the old one is still alive, on the configured cadence.
 p.reset();w.intents[0].global=IntentGlobal|intentStanceFlags(unitmodes::AttackStance);
 a.target=0;a.mission=5;a.queued=-1;a.combatCount=w.combatCount=1;
 w.combat[0]={20,RetailCandidate|InAcquisitionRange|InWeaponRange,0,1.f,100};
 orders=step();assert(orders.size()==1&&orders[0].target==20);p.accepted(orders[0],w.frame);
 a.target=20;a.mission=1;
 ++w.frame;w.tick+=10;assert(p.step(w,AdvancedInput,200,300,90,10,0,4).empty());
 w.combat[0]={21,RetailCandidate|InAcquisitionRange|InWeaponRange,0,1.f,200};
 ++w.frame;w.tick+=10;assert(p.step(w,AdvancedInput,200,300,90,10,0,4).empty());
 orders=step();assert(orders.size()==1&&orders[0].target==21);p.accepted(orders[0],w.frame);
 ++a.manualVersion;assert(step().empty()&&!p.hasJobs());
 // Stationary native-ranked stances share the same winner replacement.
 for(int stance:{unitmodes::GuardStance,unitmodes::AreaGuardStance}){
  p.reset();a.manualVersion=0;a.target=20;a.mission=unitmodes::releaseMission(stance);a.queued=-1;
  a.combatFirst=0;a.combatCount=w.combatCount=1;
  w.intents[0].global=IntentGlobal|intentStanceFlags(stance);
  const uint32_t flags=RetailCandidate|InAcquisitionRange|InNativeArea|InWeaponRange;
  w.combat[0]={20,flags,0,1.f,100};
  assert(step().empty()); // no duplicate event for native winner
  w.combat[0]={21,flags,0,1.f,200};
  orders=step();assert(orders.size()==1&&orders[0].mission==1&&orders[0].target==21);p.accepted(orders[0],w.frame);
  a.target=21;a.mission=1;assert(step().empty());
  a.combatFirst=-1;assert(step().empty()); // incomplete scan
  a.combatFirst=0;w.combat[0].flags=flags&~uint32_t(InWeaponRange);
  orders=step();assert(orders.size()==1&&orders[0].mission==unitmodes::releaseMission(stance));
 }
 std::puts("PASS planner: single-winner native commitment, manual revision, incomplete capture, native ranking and custom in-range priority");
}
