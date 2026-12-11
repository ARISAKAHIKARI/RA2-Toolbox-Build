#include "../source/planner_types.h"
#include "../source/native_magnetron_policy.h"
#include <cassert>
#include <initializer_list>
int main(){
 using namespace unitmodes;
 assert(automaticAcquisitionStance(AttackStance));
 assert(automaticAcquisitionStance(GuardStance));
 assert(automaticAcquisitionStance(AreaGuardStance));
 assert(!automaticAcquisitionStance(HarmlessStance));
 assert(!automaticAcquisitionStance(Mixed));
 assert(automaticTargetAllowed(AttackStance,false,false));
 assert(automaticTargetAllowed(AttackStance,true,false));
 assert(automaticTargetAllowed(GuardStance,true,false));
 assert(!automaticTargetAllowed(GuardStance,false,false));
 assert(!automaticTargetAllowed(AreaGuardStance,false,true));
 assert(automaticTargetAllowed(AreaGuardStance,true,true));
 assert(!automaticTargetAllowed(AreaGuardStance,true,false));
 assert(!automaticTargetAllowed(HarmlessStance,true,true));
 assert(automaticPursuitAllowed(AttackStance,false));
 assert(!automaticPursuitAllowed(GuardStance,false));
 assert(!automaticPursuitAllowed(AreaGuardStance,true));
 assert(!automaticPursuitAllowed(AreaGuardStance,false));
 assert(releaseMission(GuardStance)==5&&releaseMission(AreaGuardStance)==11);
 using namespace assist::planner;
 for(int stance:{AttackStance,GuardStance,AreaGuardStance,HarmlessStance}){
  const uint32_t flags=IntentGlobal|intentStanceFlags(stance);
  assert((flags&IntentGlobal)!=0&&intentStance(flags)==stance);
 }
 assert(intentStance(IntentGlobal)==Mixed);
 assert(passiveMagnetronMission(5)&&passiveMagnetronMission(11));
 assert(!passiveMagnetronMission(-1)&&!passiveMagnetronMission(0));
 assert(!passiveMagnetronMission(6)&&!passiveMagnetronMission(13));
 assert(idleMagnetronMissions(5,-1)&&idleMagnetronMissions(11,11)&&idleMagnetronMissions(5,1));
 assert(!idleMagnetronMissions(0,0)&&!idleMagnetronMissions(6,6));
 assert(nativeStance(5,1)==GuardStance&&nativeStance(11,1)==AreaGuardStance);
 assert(nativeStance(5,2)==Mixed&&nativeStance(0,-1)==Mixed);
 // Native mission wins when observed, then use type defaults only during
 // ordinary transient combat/movement. Never equate no passive acquisition
 // with Harmless; this is display policy, not execution authority.
 const NativeStanceDefaults dog{true,true,true,false,true};
 const NativeStanceDefaults magnet{true,false,false,true,true};
 const NativeStanceDefaults rhino{true,false,true,true,true};
 const NativeStanceDefaults ifv{true,false,true,false,true};
 for(int mission:{0,1,2,13,29}){
  assert(displayNativeStance(mission,-1,dog)==AreaGuardStance);
  assert(displayNativeStance(mission,-1,magnet)==GuardStance);
  assert(displayNativeStance(mission,-1,rhino)==GuardStance);
  assert(displayNativeStance(mission,-1,ifv)==GuardStance);
  assert(displayNativeStance(mission,-1,{})==Mixed);
 }
 assert(displayNativeStance(5,-1,dog)==GuardStance);
 assert(displayNativeStance(5,2,dog)==GuardStance);
 assert(displayNativeStance(11,2,rhino)==AreaGuardStance);
 assert(displayNativeStance(23,2,rhino)==HarmlessStance);
 assert(displayNativeStance(5,6,dog)==Mixed);
 assert(displayNativeStance(11,-1,rhino)==AreaGuardStance);
 assert(displayNativeStance(23,-1,rhino)==HarmlessStance);
 assert(displayNativeStance(2,11,rhino)==AreaGuardStance);
 assert(displayNativeStance(7,-1,dog)==Mixed);
 assert(displayNativeStance(2,6,dog)==Mixed);
 assert(displayNativeStance(2,7,dog)==Mixed);
 assert(magneticStanceAcquisition(5,-1,false,false));
 assert(magneticStanceAcquisition(5,1,false,false));
 assert(magneticStanceAcquisition(1,5,false,false));
 assert(magneticStanceAcquisition(2,11,false,false));
 assert(magneticStanceAcquisition(11,11,false,false));
 assert(!magneticStanceAcquisition(1,-1,false,false));
 assert(magneticStanceAcquisition(1,-1,true,false));
 assert(!magneticStanceAcquisition(5,-1,false,true));
}
