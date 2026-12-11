#include "../source/external_planner.h"
#include <cassert>
#include <cstdio>
#include <memory>
using namespace assist;
using namespace assist::planner;
int main(){
 auto data=std::make_unique<World>();auto&w=*data;
 w.match=1;w.frame=100;w.tick=1000;w.count=3;w.intentCount=1;w.combatCount=2;
 auto&a=w.actors[0];a.id=10;a.flags=Own;a.kind=2;a.x=a.y=8192;a.range=2048;
 a.mission=5;a.queued=-1;a.combatFirst=0;a.combatCount=2;
 a.weapons[0]={2048,0,GroundWeapon|MagneticWeapon|LocomotorWeapon,0x7ff};
 for(int i=1;i<3;++i){auto&v=w.actors[i];v.id=20+i;v.flags=Enemy;v.kind=2;v.x=a.x+i*256;v.y=a.y;v.cost=i==1?10:10000;}
 const uint32_t proof=RetailCandidate|MagneticCandidate|InAcquisitionRange|InWeaponRange|InNativeArea;
 w.combat[0]={21,proof,0,0.1f,1000};
 w.combat[1]={22,proof,0,1.f,10};
 w.intents[0]={10,32032,0,MagnetronMove};
 Planner p;auto step=[&](int priority=0){
  ++w.frame;w.tick+=100;return p.step(w,MagnetronInput,200,300,90,0,priority,2);
 };
 auto chosen=[&](uint32_t id,int priority=0){auto o=step(priority);assert(o.size()==1&&o[0].mission==1&&o[0].target==id);};
 chosen(21); // A magnetic-only route is native-ranked, not an advanced gesture.
 p.reset();chosen(21,1);
 p.reset();w.intents[0].global=IntentGlobal|intentStanceFlags(unitmodes::AttackStance);chosen(21);
 // Native comparison must not silently apply the custom in-range preference.
 p.reset();w.combat[0].flags=proof&~uint32_t(InWeaponRange);chosen(21);
 // Guard never fires or pursues beyond its weapon range even with a stale proof.
 p.reset();w.intents[0].global=IntentGlobal|intentStanceFlags(unitmodes::GuardStance);chosen(22);
 p.reset();w.combat[0].flags=proof;w.combat[1].retailScore=1000;
 chosen(21); // exact native tie retains first offered candidate, not price/ID/current
 p.reset();w.combat[1].retailScore=10;w.intents[0].global=IntentEnhancedAcquisition;
 chosen(22);p.reset();chosen(22,1);
 // Unknown or absent magnetic admission must not become raw compatibility.
 p.reset();a.combatFirst=-1;assert(step().empty());
 p.reset();a.combatFirst=0;w.combat[0].flags=RetailCandidate|InWeaponRange;w.combat[1].flags=InAcquisitionRange|InWeaponRange;
 for(const auto&o:step())assert(!o.target);
 p.reset();w.combat[0].flags=proof|4;w.combat[1].flags=proof&~uint32_t(MagneticCandidate);
 for(const auto&o:step())assert(!o.target); // unknown flag dominates stale positive proof
 // An explicitly unknown candidate invalidates the entire claimed slice,
 // including any other positive proof. Once complete, stationary AreaGuard
 // may replace a positively automatic target with another admitted winner.
 p.reset();w.intents[0].global=IntentGlobal|intentStanceFlags(unitmodes::AreaGuardStance);
 a.mission=11;a.target=21;w.combat[1].flags=proof;
 assert(step().empty());w.combat[0].flags=proof;chosen(21);
 p.reset();w.combat[0].flags=0;chosen(22);
 p.reset();a.mission=2;a.destinationCell=33033;
 assert(step().empty()); // do not disrupt native pursuit
 a.mission=11;a.destinationCell=0;
 // Independent positive-height beam release survives a missing scan.
 p.reset();w.intents[0].global=IntentGlobal|intentStanceFlags(unitmodes::AttackStance);
 a.combatFirst=-1;a.target=a.liftTarget=21;a.mission=1;a.liftHeight=0;
 assert(step().empty());a.liftHeight=1;
 auto release=step();assert(release.size()==1&&release[0].mission==5&&!release[0].target);
 std::puts("PASS magnetic common threat proof, source-specific ranking, native ties, area ownership, unknown retention and independent beam release");
}
