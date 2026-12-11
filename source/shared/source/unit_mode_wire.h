#pragma once
#include <cstdint>
#include "feature_availability.h"
namespace unitmodes {
// Same bounded selection contract on both peers. The full membership is
// checked, not a hash or the selected type/count alone.
constexpr int SelectionCapacity=64;
struct Identity {uint32_t pointer=0,id=0;};
inline bool equal(Identity a,Identity b){return a.pointer==b.pointer&&a.id==b.id;}
struct Cohort {
 int32_t count=0;Identity members[SelectionCapacity]{};
 bool add(Identity x){
  if(count<0)return false;
  if(!x.pointer||!x.id||count>=SelectionCapacity){count=-1;return false;}
  for(int i=0;i<count;++i)if(members[i].id==x.id||members[i].pointer==x.pointer){count=-1;return false;}
  members[count++]=x;return true;
 }
 bool same(const Cohort& other)const{
  if(count<0||count>SelectionCapacity||count!=other.count)return false;
  for(int i=0;i<count;++i){bool found=false;for(int j=0;j<count;++j)if(equal(members[i],other.members[j])){found=true;break;}if(!found)return false;}
  return true;
 }
};
enum Mode : int32_t { Hidden=-2,Mixed=-1,Normal=0,Infinite=1,Drop=2,Combined=3 };
inline bool validMode(int mode){return mode>=Normal&&mode<=Combined;}
// Master switches are mandatory at both panel hit-testing and Runtime admission.
inline bool magnetronAllowed(int mode,bool infinite,bool drop){return mode==Normal||(mode==Infinite&&infinite)||(mode==Drop&&drop)||(mode==Combined&&infinite&&drop);}
inline int gatedMagnetron(int mode,bool infinite,bool drop){return mode==Mixed?Mixed:magnetronAllowed(mode,infinite,drop)?mode:Normal;}
inline bool specialAllowed(int mode,bool enabled){return mode==0||(mode==1&&enabled);}
inline int gatedSpecial(int mode,bool enabled,bool defaultEnabled=false){return !enabled?0:mode==Mixed?int(defaultEnabled):mode==1?1:0;}
// Separate mode namespace: ASW remains binary; magnetron meanings unchanged.
enum DolphinMode : int32_t { DolphinNormal=0,DolphinAuto=1,DolphinAhead=2 };
inline bool dolphinAllowed(int mode,bool enabled){
 return mode==DolphinNormal||(enabled&&((mode==DolphinAuto&&featureavailability::DolphinPierce)||(mode==DolphinAhead&&featureavailability::DolphinForward)));
}
inline int gatedDolphin(int mode,bool enabled){return dolphinAllowed(mode,enabled)?mode:DolphinNormal;}
enum Stance : int32_t { AttackStance=0,GuardStance=1,AreaGuardStance=2,HarmlessStance=3 };
inline bool validStance(int stance){return stance>=AttackStance&&stance<=HarmlessStance;}
inline bool stanceAllowed(int stance,bool attack){return validStance(stance)&&(stance!=AttackStance||attack);}
inline int stanceMission(int stance){return stance==AreaGuardStance?11:stance==HarmlessStance?23:5;}
inline int nativeStance(int mission,int queued){
 // Preserve a native Guard/Area Guard while its own target transitions into
 // Attack. Manual commands are separately protected by the pause/token gate.
 if(queued==5)return int(GuardStance);
 if(queued==11)return int(AreaGuardStance);
 if(queued==23)return int(HarmlessStance);
 if(queued==0||queued==2||queued==6||queued==13||queued==29)return int(Mixed);
 if(mission==5)return int(GuardStance);
 if(mission==11)return int(AreaGuardStance);
 if(mission==23)return int(HarmlessStance);
 return int(Mixed);
}
// Type defaults are a display/profile fallback, never proof of an active
// automatic task. CanPassiveAquire and OpportunityFire are independent of
// stance; a non-passive weapon does not make a unit Harmless.
struct NativeStanceDefaults {
 bool known=false,defaultToGuardArea=false,canPassiveAcquire=false,opportunityFire=false,mobileFire=false;
};
constexpr bool nativeDefaultFallbackMission(int mission){
 return mission==-1||mission==0||mission==1||mission==2||mission==13||mission==29;
}
inline int displayNativeStance(int mission,int queued,const NativeStanceDefaults& type){
 const int observed=nativeStance(mission,queued);
 if(observed!=Mixed)return observed;
 // A queued ordinary movement/attack is a transition, not a new stance.
 // Keep a positively observed current stance for the display only.
 if(!nativeDefaultFallbackMission(queued))return Mixed;
 const int current=nativeStance(mission,-1);
 if(current!=Mixed)return current;
 if(!type.known||!nativeDefaultFallbackMission(mission))return Mixed;
 return type.defaultToGuardArea?AreaGuardStance:GuardStance;
}
 // One acquisition contract for every automatic target selector. Attack is
 // the only unrestricted search mode; Guard is weapon-range bound. Area
 // Guard may fire only at its native area-selected target while in range;
 // the native Area Guard mission, not the toolbox planner, owns pursuit.
 inline bool automaticAcquisitionStance(int stance){
  return stance==AttackStance||stance==GuardStance||stance==AreaGuardStance;
 }
 inline bool automaticTargetAllowed(int stance,bool inWeaponRange,bool nativeAreaTarget){
  if(stance==AttackStance)return true;
  if(stance==GuardStance)return inWeaponRange;
  // Area Guard fires only at its native area-selected target while in range.
  // Its native mission, not the toolbox planner, owns pursuit.
  if(stance==AreaGuardStance)return inWeaponRange&&nativeAreaTarget;
  return false;
 }
 inline bool automaticPursuitAllowed(int stance,bool nativeAreaTarget){
  (void)nativeAreaTarget;return stance==AttackStance;
 }
 inline int releaseMission(int stance){return stance==AreaGuardStance?11:5;}

inline int mergeMode(int current,int next,int count){return !count?next:current==next?current:Mixed;}
struct PanelState {
 uint32_t match=0,tick=0,receipt=0;
 int32_t magnetCount=0,commonMagnet=Hidden,stanceCount=0,commonStance=Mixed;
 Cohort selection{};
 int32_t aswCount=0,commonASW=Hidden;
 int32_t dolphinCount=0,commonDolphin=Hidden;
};
// A retained state can paint the same selection briefly. Callers still need
// a fresh shared publication to use its receipt for input.
inline bool panelCohortCurrent(const PanelState& state,uint32_t match,const Cohort& selection,uint32_t now,uint32_t limit){
 return match&&state.match==match&&state.receipt&&state.tick&&now-state.tick<=limit&&state.selection.same(selection);
}
}
