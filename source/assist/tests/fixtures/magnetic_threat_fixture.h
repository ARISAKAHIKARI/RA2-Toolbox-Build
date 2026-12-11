#pragma once
#include <cassert>
#include "../../source/external_planner.h"

// These older tests exercise the rotation/receipt machinery, not native
// threat scoring. Supply explicit, synthetic accepted probes to the planner;
// production never falls back to this compatibility-only test adapter.
namespace magneticfixture {
using namespace assist;
using namespace assist::planner;
inline void publish(World&w,int rangeCells){
 w.combatCount=0;for(int i=0;i<w.count;++i){w.actors[i].combatFirst=-1;w.actors[i].combatCount=0;}
 for(int i=0;i<w.intentCount;++i){
  const auto&intent=w.intents[i];if(intent.mode!=MagnetronMove)continue;
  Actor* source=nullptr;for(int n=0;n<w.count;++n)if(w.actors[n].id==intent.id){source=&w.actors[n];break;}
  if(!source)continue;
  const bool global=(intent.global&IntentGlobal)!=0;
  const int stance=global?intentStance(intent.global):int(unitmodes::Mixed);
  const int first=w.combatCount;
  for(int n=0;n<w.count;++n){
   const auto&target=w.actors[n];if(!(target.flags&Enemy))continue;
   const int64_t dx=int64_t(source->x)-target.x,dy=int64_t(source->y)-target.y,distance=dx*dx+dy*dy;
   if(!magneticAcquisition(*source,target,distance,rangeCells*256))continue;
   const bool ready=canTarget(*source,target,distance,true);
   if(global&&stance==unitmodes::GuardStance&&!ready)continue;
   // Synthetic area coverage: range-limited fixtures only. Production
   // separately proves the original anchor and movement zone.
   assert(w.combatCount<MaxCombatProbes);
   const auto&weapon=source->weapons[weaponIndex(*source,target)];
   const int64_t dz=int64_t(source->z)-target.z;
   uint32_t flags=RetailCandidate|MagneticCandidate|InAcquisitionRange;
   if(ready)flags|=InWeaponRange;
   if(global&&(stance==unitmodes::GuardStance||stance==unitmodes::AreaGuardStance))flags|=InNativeArea;
   if(weapon.minimum>0&&distance+dz*dz<int64_t(weapon.minimum)*weapon.minimum)flags|=NeedsReposition;
   const auto effect=(weapon.flags&EffectivenessKnown)?weapon.effectiveness[target.armor]:1.f;
   // A synthetic native score preserving the older state-machine fixtures'
   // preferred candidate. New policy tests deliberately vary score vs cost.
   const int score=(ready?1000000:100000)+std::clamp(target.cost,0,1000000);
   w.combat[w.combatCount++]={target.id,flags,weapon.slot,effect,score};
  }
  source->combatFirst=first;source->combatCount=w.combatCount-first;
 }
}
inline std::vector<Order> step(Planner&p,World&w,uint32_t flags,int veteran,int elite,int pathTimeout,
 int scanHz=0,int priority=0,int rangeCells=2,bool autoDrop=false,uint32_t modes=3,bool observeDrop=false){
 publish(w,rangeCells);
 return p.step(w,flags,veteran,elite,pathTimeout,scanHz,priority,rangeCells,autoDrop,modes,observeDrop);
}
}
