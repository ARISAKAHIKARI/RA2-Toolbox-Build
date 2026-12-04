#pragma once
#include "dolphin_pierce_policy.h"
#include "dolphin_wave_policy.h"
#include "dolphin_event_policy.h"
extern "C" int GuardedSonicMuzzle(unsigned,int*);

// Candidate proof only. There is deliberately no FireAt hook, target rewrite,
// extra attack event or wave pointer mutation here. A future owner must supply
// the actual launch coordinate and original target from the native fire call.
// VERA20k: Wave::update_geometry_and_cells compares owner TarCom with its own
// target_ref; changing only FireAt's argument prematurely ends tracking.
extern "C" int GuardedSonicCellCoords(unsigned,int*);
extern "C" int GuardedSonicCellFireError(unsigned,unsigned,int,int*);
namespace dolphinruntime {
struct Shot {
 uint32_t source=0,sourceID=0,target=0,targetID=0,weapon=0,house=0,epoch=0;
 int frame=-1,slot=-1,rearm=0;
 uint32_t retainedCell=0;
 dolphinpierce::Coord muzzle{};
};
struct Prepared {
 Shot shot{};
 dolphinpierce::Result candidate{};
 uint32_t cell=0;
 dolphinwave::Proof waveProof()const{
  return {{shot.source,shot.sourceID},{shot.target,shot.targetID},shot.epoch,shot.house,cell,shot.frame,shot.slot,candidate.cell,candidate.endpoint};
 }
};
}
static bool rawDolphinUnit(uint32_t p){
 if(kind(p)!=2)return false;const auto type=typeOf(p,2);char id[24]{};
 if(!type||!read(type+0x24,id,23)||strcmp(id,"DLPH"))return false;
 const auto weapon=rawWeapon(type,get<float>(p+0x150),0);uint8_t sonic=0;
 return weapon>=0x10000&&read(weapon+0x130,&sonic,1)&&sonic!=0;
}
static bool dolphinShotCurrent(const dolphinruntime::Shot&s){
 if(!featureavailability::DolphinPierce||!sh||!sh->dolphinPierce||sampleReadDepth||
    !runtimeDirectActions||s.epoch!=match||s.frame!=get<int>(0xA8ED84)||
    s.house!=lastHouse||s.house!=get<uint32_t>(0xA83D4C)||s.slot!=0)return false;
 if(!s.sourceID||!s.targetID||worldByID(s.sourceID)!=s.source||worldByID(s.targetID)!=s.target||
    !own(s.source,s.house)||!nativeEnemy(s.target,s.house)||!rawDolphinUnit(s.source))return false;
 if(unitDolphinOverrides.mode({s.source,s.sourceID},s.house,s.epoch)!=unitmodes::Infinite)return false;
 // Original object target must remain the same; never reinterpret a manually
 // chosen ground target or a hidden/unavailable object as a target.
 uint32_t nativeTarget=0;
 if(!readLiveWorld(s.source+0x2B4,&nativeTarget,4)||
    (nativeTarget!=s.target&&(!s.retainedCell||nativeTarget!=s.retainedCell))||get<uint32_t>(s.source+0x11C)||
    get<uint32_t>(s.target+0x11C)||get<int>(s.target+0x220)!=0||
    get<bool>(s.source+0x1C8)||get<bool>(s.target+0x1C8))return false;
 const auto type=typeOf(s.source,2);
 return type&&rawWeapon(type,get<float>(s.source+0x150),s.slot)==s.weapon;
}
static bool sameDolphinCoord(dolphinpierce::Coord a,dolphinpierce::Coord b){return a.x==b.x&&a.y==b.y&&a.z==b.z;}
static bool dolphinLocation(uint32_t p,dolphinpierce::Coord&out){
 int xyz[3]{};if(!readLiveWorld(p+0x9C,xyz,sizeof xyz))return false;
 out={xyz[0],xyz[1],xyz[2]};return dolphinpierce::validXY(out);
}
// Called only from a verified same-frame game-thread firing owner. Unused
// until that owner is implemented; no periodic roster scan or scheduler.
[[maybe_unused]] static bool prepareDolphinShot(const dolphinruntime::Shot&s,dolphinruntime::Prepared&out){
 out={};
 if(!dolphinShotCurrent(s)||!dolphinpierce::validXY(s.muzzle))return false;
 dolphinpierce::Input input{};
 if(!dolphinLocation(s.source,input.origin)||!dolphinLocation(s.target,input.target))return false;
 input.muzzle=s.muzzle;
 int ranges[2]{};if(!readLiveWorld(s.weapon+0xB4,ranges,sizeof ranges))return false;
 input.range=ranges[0];input.minimum=ranges[1];
 uint32_t probedCell=0,chosenCell=0;
 const auto coords=[&](dolphinpierce::Cell c,dolphinpierce::Coord&endpoint){
  probedCell=readMapCell(c.x,c.y);
  if(!probedCell)return false;
  int xyz[3]{};if(!GuardedSonicCellCoords(probedCell,xyz))return false;
  endpoint={xyz[0],xyz[1],xyz[2]};return true;
 };
 const auto canFire=[&](dolphinpierce::Cell c,dolphinpierce::Coord){
  if(!probedCell||readMapCell(c.x,c.y)!=probedCell||!dolphinShotCurrent(s))return false;
  int error=-1;
  // REARM permits staging a future native shot after the previous wave
  // retires. Range, movement and other native failures are not bypassed.
  if(!GuardedSonicCellFireError(s.source,probedCell,s.slot,&error)||!dolphinevent::cellFireAdmitted(error,s.rearm))return false;
  chosenCell=probedCell;return true;
 };
 const auto result=dolphinpierce::choose(input,coords,canFire);
 dolphinpierce::Coord sourceNow{},targetNow{};
 if(!result.found||!chosenCell||!dolphinShotCurrent(s)||
    !dolphinLocation(s.source,sourceNow)||!dolphinLocation(s.target,targetNow)||
    !sameDolphinCoord(sourceNow,input.origin)||!sameDolphinCoord(targetNow,input.target)||
    readMapCell(result.cell.x,result.cell.y)!=chosenCell)return false;
 out={s,result,chosenCell};return true;
}
