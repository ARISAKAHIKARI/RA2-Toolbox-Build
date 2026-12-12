#include "retail_threat_facts.h"
#include "target_selection_engine.h"
#include "moving_acquisition_state.h"
// Optional Runtime-only selected-unit diagnostic; no new protocol field.
static void (*movingProbeTrace)(uint32_t,uint8_t,unsigned,uint32_t)=nullptr;
#include <cstring>
#include <limits>
#include <algorithm>
#include <cmath>
#include <cstdint>
// Raw observations are the default. Engine selectors/range calls require the
// explicit experimental option; both planners consume the resulting values.
struct CombatProbeTargetSample {
 uint32_t pointer,type,epoch;int kind,armor,x,y,z;uint32_t flags,target;
 planner::Weapon weapons[2]{};
 uint32_t controlEpoch=0,controlPointer=0,controlType=0,controllerHouse=0;
};
struct CombatProbeBatch {
 CombatProbeTargetSample*targets;uint32_t epoch=1,sourceEpoch=0,sourcePointer=0,sourceType=0;int sourceKind=-1;
 planner::Actor source{};uint32_t weaponPointers[18]{};float veterancy=0.f;
 void invalidate(){++epoch;sourceEpoch=0;}
};
static int sampledCombatWeaponQuery(CombatProbeBatch&batch,int targetIndex,uint32_t p,uint32_t q,uint32_t*weapon,int*selected,int*close,int*airborne){
 const int k=kind(p),tk=kind(q);const uint32_t type=typeOf(p,k),targetType=typeOf(q,tk);
 if(k<0||tk<0||!type||!targetType||get<bool>(p+0x1C8))return 0;
 // The raw collector calls no game routine and writes no game fields between
 // pairs. Reuse only this invocation's fresh selector samples. The published
 // Actor weapons use a 30-frame metadata cache and cannot replace these reads.
 if(batch.sourceEpoch!=batch.epoch||batch.sourcePointer!=p||batch.sourceType!=type||batch.sourceKind!=k){
  batch.source={};rawCombatInfo(p,type,k,batch.source,true);
  batch.source.x=get<int>(p+0x9C);batch.source.y=get<int>(p+0xA0);
  batch.sourcePointer=p;batch.sourceType=type;batch.sourceKind=k;batch.sourceEpoch=batch.epoch;
  std::fill_n(batch.weaponPointers,18,0u);batch.veterancy=get<float>(p+0x150);
 }
 auto&sample=batch.targets[targetIndex];
 if(sample.epoch!=batch.epoch||sample.pointer!=q||sample.type!=targetType||sample.kind!=tk){
  planner::Actor target{};rawCombatInfo(q,targetType,tk,target,true);
  sample.pointer=q;sample.type=targetType;sample.epoch=batch.epoch;sample.kind=target.kind;
  sample.armor=target.armor;sample.x=get<int>(q+0x9C);sample.y=get<int>(q+0xA0);sample.z=target.z;
  sample.flags=target.flags;sample.target=target.target;
  sample.weapons[0]=target.weapons[0];sample.weapons[1]=target.weapons[1];
 }
 // Cache the target's own raw weapon facts once per source publication; the
 // retail score needs the reverse weapon-vs-scorer term as well.
 planner::Actor target{};target.kind=sample.kind;target.armor=sample.armor;
 target.x=sample.x;target.y=sample.y;target.z=sample.z;target.flags=sample.flags;
 target.target=sample.target;target.weapons[0]=sample.weapons[0];target.weapons[1]=sample.weapons[1];
 const auto choice=combatquery::choose(batch.source,target);if(choice.index<0)return 0;
 if(choice.slot<0||choice.slot>=18)return 0;
 auto&ptr=batch.weaponPointers[choice.slot];
 if(ptr<0x10000)ptr=rawWeapon(type,batch.veterancy,choice.slot);
 if(ptr<0x10000)return 0;
 *weapon=ptr;*selected=choice.slot;*close=choice.close;*airborne=(target.flags&planner::Airborne)!=0;return 1;
}
// Retail sensor oracle: Cell::SensorCountForHouse (4870D0) reads signed
// WORD counters at Cell+7C, 24 houses. Only the actual local House is used.
// VERA20k procedural_drawing_oracle/shroud.md and techno_ai_cloak.rs.
static bool detectedNavalTarget(uint32_t q,uint32_t house){
 if(!sh||sampleReadDepth||!runtimeDirectActions||house!=get<uint32_t>(0xA83D4C)||kind(q)!=2||!live(q)||!get<int>(q+0x220))return false;
 const uint32_t type=typeOf(q,2);if(!type||!get<bool>(type+0xCCE))return false;
 const int idx=get<int>(house+0x30);if(idx<0||idx>=24)return false;
 const int x=get<int>(q+0x9C)/256,y=get<int>(q+0xA0)/256;if(x<=0||y<=0||x>=512||y>=512)return false;
 const uint32_t cell=readMapCell(x,y);int16_t count=0;
 return cell&&readLiveWorld(cell+0x7C+2*idx,&count,sizeof count)&&count>0;
}
// Sensor coverage is a general cloak-discovery gate, not an ASW-only
// exception. The signed per-house counter lives at Cell+0x7C (24 houses).
static bool detectedByHouseSensor(uint32_t q,uint32_t house){
 if(!q||!house)return false;
 uint32_t owner=0;if(!read(q+0x21C,&owner,4))return false;
 if(owner==house)return true;
 int idx=-1;if(!read(house+0x30,&idx,4)||idx<0||idx>=24)return false;
 const int x=get<int>(q+0x9C)/256,y=get<int>(q+0xA0)/256;
 if(x<=0||y<=0||x>=512||y>=512)return false;
 const uint32_t cell=readMapCell(x,y);int16_t count=0;
 return cell&&read(cell+0x7C+2*idx,&count,sizeof count)&&count>0;
}
enum RetailProbeSource {
 RetailProbeGuard=int(targetselection::Source::Guard),
 RetailProbeAreaGuard=int(targetselection::Source::AreaGuard),
 RetailProbeAttack=int(targetselection::Source::Attack),
 RetailProbeNativeMove=int(targetselection::Source::NativeAttackMove),
 RetailProbeAdvancedMove=int(targetselection::Source::AdvancedAttackMove),
 RetailProbeOpportunityMove=int(targetselection::Source::OpportunityMove)
};
struct RetailPoint {int32_t x=0,y=0,z=0;bool known=false;};
struct RetailScanRange {int32_t hardLeptons=0;int bound=0;bool hard=false,known=false;};

// Object::GetHeight's marked-object path. Cell Level contributes 104 leptons;
// a bridge object is four levels above its underlying cell. Unknown slopes
// remain UNKNOWN rather than being flattened into a guessed ground height.
static bool retailObjectHeight(uint32_t q,int32_t&height,bool&marked,uint32_t&cellOut){
 uint8_t markedByte=0,onBridge=0;int32_t x=0,y=0,z=0;
 if(!read(q+0x74,&markedByte,1))return false;
 marked=markedByte!=0;cellOut=0;height=0;
 if(!marked)return true;
 if(!read(q+0x8C,&onBridge,1)||!read(q+0x9C,&x,4)||
    !read(q+0xA0,&y,4)||!read(q+0xA4,&z,4))return false;
 const uint32_t cell=readMapCell(x/256,y/256);if(!cell)return false;
 int8_t level=0;uint8_t slope=0;
 if(!read(cell+0x11B,&level,1)||!read(cell+0x11C,&slope,1)||slope!=0)return false;
 height=z-int32_t(level)*104-(onBridge?416:0);cellOut=cell;return true;
}
static targetselection::retail::Gate retailLandTargetGate(uint32_t q,int landTargeting){
 using targetselection::retail::Gate;
 if(landTargeting!=2)return Gate::Pass;
 int32_t height=0;bool marked=false;uint32_t cell=0;
 if(!retailObjectHeight(q,height,marked,cell))return Gate::Unknown;
 if(!marked||height>=208)return Gate::Pass;
 uint8_t land=0;if(!cell||!read(cell+0xEC,&land,1))return Gate::Unknown;
 return land==2?Gate::Pass:Gate::Fail;
}
// AreaGuard's ArchiveTarget (+0x218) is either a live techno or a Map.Cell.
// A null archive target falls back to the scanner's own coordinates.
static bool retailAreaGuardPoint(uint32_t p,RetailPoint&point){
 uint32_t archive=0;if(!read(p+0x218,&archive,4))return false;
 if(!archive){
  if(!read(p+0x9C,&point.x,4)||!read(p+0xA0,&point.y,4)||!read(p+0xA4,&point.z,4))return false;
  point.known=true;return true;
 }
 if(worldObjects.contains(archive)&&kind(archive)>=0){
  if(!read(archive+0x9C,&point.x,4)||!read(archive+0xA0,&point.y,4)||
     !read(archive+0xA4,&point.z,4))return false;
  point.known=true;return true;
 }
 int16_t cx=0,cy=0;
 if(!read(archive+0x24,&cx,2)||!read(archive+0x26,&cy,2))return false;
 const uint32_t cell=readMapCell(cx,cy);if(cell!=archive)return false;
 int8_t level=0;uint8_t slope=0;uint32_t flags=0;
 if(!read(cell+0x11B,&level,1)||!read(cell+0x11C,&slope,1)||
    !read(cell+0x140,&flags,4)||slope!=0)return false;
 point.x=int32_t(cx)*256+128;point.y=int32_t(cy)*256+128;
 point.z=int32_t(level)*104+((flags&0x100)?416:0);point.known=true;return true;
}
static RetailScanRange retailScanRange(uint32_t p,const planner::Actor&a,int source,int padding){
 RetailScanRange out{};uint32_t type=typeOf(p,kind(p));int32_t guard=0;
 if(!type||!read(type+0x5B8,&guard,4))return out;
 const int32_t weaponRange=std::max(a.weapons[0].range,a.weapons[1].range);
 const int32_t airBonus=a.airRangeBonus;int64_t bound=0;
 if(source==RetailProbeOpportunityMove){bound=int64_t(weaponRange/256)+std::max(0,airBonus)/256+1;}
 else if(source==RetailProbeAttack||source==RetailProbeGuard){
  if(guard!=0){out.hard=true;out.hardLeptons=guard;bound=guard/256;}
  else bound=int64_t(weaponRange/256)+airBonus/256+1;
 }else if(source==RetailProbeAreaGuard){
  int64_t range=int64_t(guard!=0?guard:weaponRange)*2;
  if(range<0)range=0;if(range>4096)range=4096;
  if(range>0){out.hard=true;out.hardLeptons=int32_t(range);bound=range/256;}
  else bound=int64_t(weaponRange/256)+airBonus/256+1;
 }else if(source==RetailProbeAdvancedMove||source==RetailProbeNativeMove){
  bound=(std::max<int64_t>(a.range,0)+std::max(padding,0)+256+255)/256;
 }else return out;
 if(bound<0)bound=0;if(bound>512)bound=512;
 out.bound=int(bound);out.known=true;return out;
}
static targetselection::retail::Gate retailScanRangeGate(uint32_t p,uint32_t q,
 const planner::Actor&victim,const planner::CombatProbe&probe,int source,
 const RetailScanRange&range,const RetailPoint&scanPoint){
 using targetselection::retail::Gate;
 if(!range.known)return Gate::Unknown;
 if(source==RetailProbeAdvancedMove||source==RetailProbeNativeMove)
  return targetselection::retail::booleanGate(true,(probe.flags&planner::InAcquisitionRange)!=0);
 if(!range.hard){
  if(source!=RetailProbeAttack)
   return targetselection::retail::booleanGate(true,(probe.flags&planner::InWeaponRange)!=0);
  if(probe.flags&planner::InWeaponRange)return Gate::Pass;
  int32_t s[2]{},t[2]{};
  if(!read(p+0x9C,s,sizeof s)||!read(q+0x9C,t,sizeof t))return Gate::Unknown;
  const auto ring=std::max(std::abs(int64_t(s[0])/256-int64_t(t[0])/256),
                           std::abs(int64_t(s[1])/256-int64_t(t[1])/256));
  return targetselection::retail::booleanGate(true,ring<range.bound);
 }
 if(range.hardLeptons<0)return Gate::Fail;
 int32_t s[3]{scanPoint.x,scanPoint.y,scanPoint.z},t[3]{};
 // AreaGuard scans and scores relative to ArchiveTarget, not the moving
 // unit. Use that same point in the hard radius gate, including live admission.
 if(source==RetailProbeAreaGuard){if(!scanPoint.known)return Gate::Unknown;}
 else if(!read(p+0x9C,s,sizeof s))return Gate::Unknown;
 if(!read(q+0x9C,t,sizeof t))return Gate::Unknown;
 bool high=false;
 if(victim.flags&planner::Airborne){
  int32_t height=0;bool marked=false;uint32_t cell=0;
  if(!retailObjectHeight(q,height,marked,cell))return Gate::Unknown;
  high=marked&&height>=208;
 }
 const int64_t dx=int64_t(s[0])-t[0],dy=int64_t(s[1])-t[1],dz=int64_t(s[2])-t[2];
 if(std::abs(dx)>1048576||std::abs(dy)>1048576||std::abs(dz)>1048576)return Gate::Unknown;
 const int64_t squared=dx*dx+dy*dy+(high?0:dz*dz);
 const double distance=std::sqrt(double(squared));
 if(!std::isfinite(distance)||distance>double(INT32_MAX))return Gate::Unknown;
 if(int32_t(distance)>range.hardLeptons)return Gate::Fail;
 if(source==RetailProbeGuard&&!(probe.flags&planner::InWeaponRange))return Gate::Fail;
 return Gate::Pass;
}
// Cache only target-side control evidence, not attacker-relative hostility or score.
static bool sampledControllerHouse(uint32_t q,uint32_t type,CombatProbeBatch*batch,int targetIndex,uint32_t&house){
 house=0;
 auto*sample=batch&&targetIndex>=0&&targetIndex<planner::MaxActors?&batch->targets[targetIndex]:nullptr;
 if(sample&&sample->controlEpoch==batch->epoch&&sample->controlPointer==q&&sample->controlType==type){
  house=sample->controllerHouse;return true;
 }
 uint8_t byUnit=0;
 if(!read(q+0x2C4,&byUnit,1)||byUnit>1)return false;
 if(byUnit){
  uint32_t controller=0;
  if(!read(q+0x2C0,&controller,4))return false;
  if(controller&&(controller<0x10000||!read(controller+0x21C,&house,4)||house<0x10000))return false;
 }
 if(sample){
  sample->controlPointer=q;sample->controlType=type;sample->controllerHouse=house;sample->controlEpoch=batch->epoch;
 }
 return true;
}
static bool retailThreatEvaluation(uint32_t p,uint32_t q,const planner::Actor& actor,
 const planner::Actor& victim,const planner::Actor& source,const planner::CombatProbe& probe,
 bool cloakDetected,targetselection::retail::Evaluation& evaluation,int sourceMode,
 const RetailScanRange&scanRange,const RetailPoint&scanPoint,int sourceZone,int movementZone,
 CombatProbeBatch*batch=nullptr,int targetIndex=-1){
 using namespace targetselection::retail;
 evaluation=Evaluation{};
 const int sk=kind(p),tk=kind(q);const uint32_t sourceType=typeOf(p,sk),targetType=typeOf(q,tk);
 if(sk<0||tk<0||!sourceType||!targetType||probe.slot<0)return false;
 const auto reader=[](uint32_t at,void*out,size_t size){return read(at,out,size);};
 Gates gates{}; // A known rejection dominates even if an unrelated fact is missing.
 const auto reject=[&](Check check,Gate gate){
  gates.set(check,gate);
  if(gate!=Gate::Fail)return false;
  evaluation={::assist::targetselection::retail::Threat::Rejected,0};
  return true;
 };
 gates.set(Check::WeaponSelected,Gate::Pass);
 gates.set(Check::FireLegalWithoutRange,Gate::Pass); // probe's selector and compatibility gate
 if(reject(Check::Enemy,booleanGate(true,(victim.flags&planner::Enemy)!=0))||
    reject(Check::PassiveVerses,passiveVerses(true,probe.effectiveness)))return true;
 // Use checked live object observations. A failed read is not a dead, hidden,
 // or newly idle target; this same gate also protects moving-target release.
 uint8_t life[0x25]{};
 int hp=0;
 const bool lifeKnown=read(q+0x6C,life,sizeof life);
 if(lifeKnown)std::memcpy(&hp,life,sizeof hp);
 if(reject(Check::Live,booleanGate(lifeKnown,hp>0&&life[8]&&!life[0x15]&&life[0x24])))return true;
 uint8_t onPlayfield=0;
 const bool playfieldKnown=read(q+0x3D5,&onPlayfield,1);
 if(reject(Check::Playfield,booleanGate(playfieldKnown,onPlayfield!=0)))return true;
 int mission=-1;
 const bool missionKnown=read(q+0xAC,&mission,4);
 if(reject(Check::NoThreatMission,booleanGate(missionKnown,mission!=13&&mission!=23)))return true;
 uint32_t carrier=0;
 const bool transported=(victim.flags&planner::Transported)!=0;
 const bool carrierKnown=transported||read(q+0x11C,&carrier,4);
 if(reject(Check::Transport,booleanGate(carrierKnown,!transported&&!carrier)))return true;
 int cloak=0;
 const bool capturedCloak=(victim.flags&planner::Cloaked)!=0;
 const bool cloakKnown=cloakDetected||capturedCloak||read(q+0x220,&cloak,4);
 if(reject(Check::CloakSensor,booleanGate(cloakKnown,cloakDetected||(!capturedCloak&&!cloak))))return true;
 const TypeFacts tf=readTypeFacts(reader,targetType,false,tk==3,tk==2&&sk==1,TypeFactPart::TargetAdmission);
 if(reject(Check::LegalTarget,booleanGate(tf.legalKnown,tf.legal))||
    reject(Check::VisibleBuilding,booleanGate(tk!=3||tf.invisibleKnown,tk!=3||!tf.invisibleInGame)))return true;
 const bool insignificantException=(victim.flags&planner::Controlled)||tk==3;
 if(reject(Check::Insignificant,booleanGate(insignificantException||tf.insignificantKnown,
     insignificantException||!tf.insignificant)))return true;
 const uint32_t options=sh?uint32_t(sh->advancedPriority):0;
 const bool includeDisguised=targetselection::targetDisguisedUnitsEnabled(options);
 const TypeFacts sf=readTypeFacts(reader,sourceType,sk==1&&(tk==2||tk==3),false,false,
  TypeFactPart::SourceAdmission,!includeDisguised);
 // The human scanner does not use the AI-only disguise blink/roll. This
 // independent preference applies to all admitted sessions, not just SP.
 const Gate detector=booleanGate(sf.detectDisguiseKnown,sf.detectDisguise);
 Gate disguised=Gate::Unknown;
 if(!includeDisguised&&detector!=Gate::Pass){
  uint8_t value=0;const bool known=read(q+0x513,&value,1)&&value<=1;
  disguised=booleanGate(known,value!=0);
 }
 if(reject(Check::Disguise,disguiseGate(disguised,detector,includeDisguised)))return true;
 Gate trainGate=Gate::Pass;
 if(tk==2&&sk==1){
  if((tf.isTrainKnown&&!tf.isTrain)||(sf.vehicleThiefKnown&&!sf.vehicleThief))trainGate=Gate::Pass;
  else if(tf.isTrainKnown&&sf.vehicleThiefKnown)trainGate=Gate::Fail;
  else trainGate=Gate::Unknown;
 }
 if(reject(Check::Train,trainGate))return true;
 Gate discovery=Gate::Pass;
 if(tk!=0){
  int gameMode=-1;
  if(!read(0xA8B238,&gameMode,4))discovery=Gate::Unknown;
  else if(gameMode==0){
   uint8_t owned=0,discovered=0;
   if(!read(q+0x41A,&owned,1)||!read(q+0x41B,&discovered,1))discovery=Gate::Unknown;
   else discovery=booleanGate(true,owned||discovered);
  }
 }
 if(reject(Check::Discovery,discovery))return true;
 if(reject(Check::LandTarget,sf.landTargetingKnown?retailLandTargetGate(q,sf.landTargeting):Gate::Unknown)||
    reject(Check::ScanRange,retailScanRangeGate(p,q,victim,probe,sourceMode,scanRange,scanPoint)))return true;
 gates.set(Check::Height,Gate::Pass); // no tunnel-height override is active in the retail rules path
 gates.set(Check::HarvesterTruce,Gate::Pass);
 gates.set(Check::ClassMask,Gate::Pass); // selected projectile class + armor mask were checked by compatibleTarget
 gates.set(Check::PassiveHouse,Gate::Pass); // captured Enemy already excludes allied and passive houses
 gates.set(Check::Mask,Gate::Pass);
 gates.set(Check::BridgeLayer,Gate::Pass);
 Gate movementZoneGate=Gate::Pass;
 if(sourceMode==RetailProbeAreaGuard){
  int32_t xy[2]{};
  if(sourceZone<0||movementZone<0||!read(q+0x9C,xy,sizeof xy))movementZoneGate=Gate::Unknown;
  else{
   struct CellCoord{int16_t x,y;} candidateCell{int16_t(xy[0]/256),int16_t(xy[1]/256)};
   const int candidateZone=call<int>(0x56D230,0x87F7E8,&candidateCell,movementZone,1);
   movementZoneGate=candidateZone<0?Gate::Unknown:booleanGate(true,candidateZone==sourceZone);
  }
 }
 if(reject(Check::MovementZone,movementZoneGate))return true; // AreaGuard zone uses MapClass::GetZoneID.
 // Reverse weapon facts are needed only for an armed-building gate or for
 // the score of a candidate that survived the independent admission gates.
 planner::Actor target=victim;
 bool targetLoaded=false;
 const auto loadTarget=[&](){
  if(targetLoaded)return;
  const bool sampled=batch&&targetIndex>=0&&batch->targets[targetIndex].epoch==batch->epoch&&
   batch->targets[targetIndex].pointer==q&&batch->targets[targetIndex].type==targetType;
  if(sampled){
   const auto&sample=batch->targets[targetIndex];target.flags=victim.flags|sample.flags;target.target=sample.target;
   target.kind=sample.kind;target.armor=sample.armor;target.x=sample.x;target.y=sample.y;target.z=sample.z;
   target.weapons[0]=sample.weapons[0];target.weapons[1]=sample.weapons[1];
  }else rawCombatInfo(q,targetType,tk,target,true);
  targetLoaded=true;
 };
 // G24 applies to the player-commanded scanner, not campaign alone.
 Gate buildingGate=Gate::Pass;
 if(tk==3&&(actor.flags&planner::Own)){
  if(sk==1&&!sf.engineerKnown)buildingGate=Gate::Unknown;
  else if(!(sk==1&&sf.engineer)){
   uint32_t team=0;
   if(sk!=3&&!read(p+0x5D4,&team,4))buildingGate=Gate::Unknown;
   else if(!team){
    int occupants=0;
    if(!read(q+0x110,&occupants,4)||occupants<0||occupants>0)buildingGate=Gate::Unknown;
    else{
     const Gate threat=booleanGate(tf.threatPosedKnown,tf.threatPosed!=0);
     if(threat==Gate::Fail)buildingGate=Gate::Fail;
     else{
      loadTarget();
      const bool armed=planner::validWeaponRange(target.weapons[0])||planner::validWeaponRange(target.weapons[1]);
      buildingGate=humanBuildingGate(true,true,false,booleanGate(true,armed),threat);
     }
    }
    // Native 1x1 undeployable exception; no foundation reads for normal buildings.
    if(buildingGate!=Gate::Pass){
     uint32_t undeploy=0;
     if(!read(targetType+0x408,&undeploy,4))buildingGate=Gate::Unknown;
     else if(undeploy){
      int foundation=-1,w=0,h=0;
      if(!read(targetType+0xEF0,&foundation,4)||foundation<0||foundation>=21||
         !read(0x8192B8+uint32_t(foundation)*4,&w,4)||!read(0x819310+uint32_t(foundation)*4,&h,4))buildingGate=Gate::Unknown;
      else if(w==1&&h==1)buildingGate=Gate::Pass;
     }
    }
   }
  }
 }
 if(reject(Check::HumanBuilding,buildingGate))return true;
 const auto eligible=eligibility(gates);
 if(eligible!=::assist::targetselection::retail::Threat::Accepted){evaluation={eligible,0};return true;}
 // No scoring reads can make a known inadmissible candidate incomplete.
 const TypeFacts sourceScore=readTypeFacts(reader,sourceType,false,false,false,TypeFactPart::SourceScore);
 const TypeFacts targetScore=readTypeFacts(reader,targetType,false,false,false,TypeFactPart::TargetScore);
 if(!sourceScore.coefficientsKnown||!sourceScore.guardRangeKnown||!sourceScore.vhpScanKnown||
    !targetScore.specialKnown||!targetScore.strengthKnown||targetScore.strength<=0)return false;
 loadTarget();
 ScoreFacts facts{};facts.complete=true;facts.standardCombatModifiers=true;
 facts.sourceWeapon=true;facts.sourceVerses=probe.effectiveness;
 const auto targetWeapon=combatquery::choose(target,source);
 if(targetWeapon.index>=0){
  const auto&weapon=target.weapons[targetWeapon.index];
  if(!(weapon.flags&planner::EffectivenessKnown))return false;
  facts.targetWeapon=true;facts.targetVerses=weapon.effectiveness[source.armor];
 }
 facts.targetAttackingSource=target.target==actor.id;
 facts.removeUnattackedTargetBPenalty=targetselection::removeUnattackedTargetBPenalty(options);
 facts.targetSpecialThreat=targetScore.specialThreat;
 uint32_t sourceHouse=0,targetHouse=0;
 if(!read(p+0x21C,&sourceHouse,4)||!read(q+0x21C,&targetHouse,4))return false;
 if(sourceHouse>=0x10000&&targetHouse>=0x10000){
  int enemyIndex=-1,targetIndexHouse=-1;
  if(!read(sourceHouse+0x5600,&enemyIndex,4)||!read(targetHouse+0x30,&targetIndexHouse,4))return false;
  facts.currentEnemyHouse=enemyIndex>=0&&enemyIndex==targetIndexHouse;
 }
 if(facts.currentEnemyHouse){
  uint32_t rules=0;if(!read(0x8871E0,&rules,4)||rules<0x10000||!read(rules+0x1090,&facts.enemyHouseBonus,8))return false;
 }
 facts.healthRatio=double(hp)/double(targetScore.strength);
 int32_t reference[3]{scanPoint.x,scanPoint.y,scanPoint.z},position[3]{};
 if((sourceMode!=RetailProbeAreaGuard&&!read(p+0x9C,reference,sizeof reference))||
    !read(q+0x9C,position,sizeof position))return false;
 const int64_t dx=int64_t(reference[0])-position[0],dy=int64_t(reference[1])-position[1],dz=int64_t(reference[2])-position[2];
 if(std::abs(dx)>1048576||std::abs(dy)>1048576||std::abs(dz)>1048576)return false;
 const double distance=std::sqrt(double(dx*dx+dy*dy+dz*dz));
 if(!std::isfinite(distance)||distance>double(INT32_MAX))return false;
 facts.distanceLeptons=int32_t(distance);
 facts.weaponRangeLeptons=source.weapons[0].range;
 facts.guardRangeLeptons=sourceScore.guardRange;
 facts.reference=sourceMode==RetailProbeAreaGuard?Reference::ExplicitCoordinate:Reference::Object;
 switch(sourceScore.vhpScan){
 case 0:facts.vhp=Vhp::None;break;
 case 1:facts.vhp=Vhp::Normal;break;
 case 2:facts.vhp=Vhp::Strong;break;
 default:return false;
 }
 if(facts.vhp!=Vhp::None&&!read(q+0x70,&facts.estimatedHealth,4))return false;
 facts.strength=targetScore.strength;
 evaluation=evaluate(gates,sourceScore.coefficients,facts);
 // MindControlledBy (+2C0), MindControlledByAUnit (+2C4): permanent
 // house-only control has no live unit controller. Preserve eligibility.
 if(evaluation.threat==::assist::targetselection::retail::Threat::Accepted&&targetselection::deprioritizeMindControlledEnabled(options)){
  uint32_t controllerHouse=0;
  if(!sampledControllerHouse(q,targetType,batch,targetIndex,controllerHouse))return false;
  if(controllerHouse){
   if(sourceHouse<0x10000||targetHouse<0x10000)return false;
   bool hostile=controllerHouse==targetHouse&&controllerHouse!=sourceHouse;
   if(controllerHouse!=sourceHouse&&controllerHouse!=targetHouse){
    int index=-1;uint32_t allies=0;
    if(!read(controllerHouse+0x30,&index,4)||index<0||index>=32||!read(sourceHouse+0x5788,&allies,4))return false;
    hostile=(allies&(uint32_t(1)<<index))==0;
   }
   evaluation=mindControlPriority(evaluation,true,hostile);
  }
 }
 return evaluation.threat!=::assist::targetselection::retail::Threat::Unknown;
}
static bool rawASWUnit(uint32_t p){
 if(kind(p)!=2)return false;const uint32_t t=typeOf(p,2);char id[24]{};
 return t&&read(t+0x24,id,23)&&!strcmp(id,"DEST");
}
static bool anyASWEnabled(){return sh&&sh->longRangeASW!=0;}
static bool explicitASWSource(uint32_t p,const planner::Actor&a){
 if(!anyASWEnabled()||!planner::spawnLauncher(a)||unitStanceMode(p)!=unitmodes::AttackStance||!rawASWUnit(p))return false;
 const int mode=unitASWOverrides.mode({p,get<uint32_t>(p+0x10)},lastHouse,match);
 return unitmodes::gatedSpecial(mode,sh->longRangeASW!=0,true)==1;
}
static planner::CombatProbe probeCombatPair(uint32_t p,uint32_t q,const planner::Actor& actor,const planner::Actor& victim,int padding,CombatProbeBatch*batch=nullptr,int targetIndex=-1,bool rawOnly=false,bool requireRetailThreat=false,int sourceMode=RetailProbeAttack,const RetailScanRange*scanRange=nullptr,const RetailPoint*scanPoint=nullptr,int sourceZone=-1,int movementZone=-1,bool inRangeOnly=false,bool magneticOnly=false){
 planner::CombatProbe result{};result.target=get<uint32_t>(q+0x10);
 uint32_t weapon=0;int slot=0,close=0,airborne=0;
 const bool spawnStance=planner::spawnLauncher(actor)&&unitStanceMode(p)==unitmodes::AttackStance;
 const bool cloaked=(victim.flags&planner::Cloaked)||get<int>(q+0x220)!=0;
 const bool sensorDetected=cloaked&&detectedByHouseSensor(q,lastHouse);
 const bool detectedASW=cloaked&&!rawOnly&&explicitASWSource(p,actor)&&detectedNavalTarget(q,lastHouse);
 const bool detected=sensorDetected||detectedASW;
 if(cloaked&&!detected)return result;
 // Native selector owns naval targeting (including DEST primary/secondary).
 // Never substitute the approximate raw selector for a launcher's stance.
 if(spawnStance&&(rawOnly||!runtimeDirectActions||sampleReadDepth))return result;
 int status;
 if(!spawnStance&&batch&&targetIndex>=0&&(rawOnly||!(sh&&sh->nativeCombatQueries)))status=sampledCombatWeaponQuery(*batch,targetIndex,p,q,&weapon,&slot,&close,&airborne);
 else {if(batch)batch->invalidate();status=combatWeaponQuery(p,q,&weapon,&slot,&close,&airborne,spawnStance);}
 if(status<0){result.flags=4;return result;}if(!status)return result;
 planner::Actor source=actor,target=victim;
 source.flags|=planner::FixedWeapon;source.weapons[0]=rawWeaponInfo(weapon,true);
 if(sourceMode==RetailProbeOpportunityMove){
  uint8_t mobile=0,fireParticles=0,sparkParticles=0;
  if(!read(weapon+0x141,&mobile,1)||!read(weapon+0x129,&fireParticles,1)||!read(weapon+0x12A,&sparkParticles,1)){result.flags=4;return result;}
  // The first ordinary-move implementation is for conventional vehicle
  // weapons. Do not acquire beams, spawned craft, temporal or particle fire.
  if(!mobile||fireParticles||sparkParticles||
    (source.weapons[0].flags&(planner::SpawnerWeapon|planner::TemporalWeapon|planner::MagneticWeapon|planner::LocomotorWeapon))){
   if(movingProbeTrace&&(actor.flags&planner::Selected)){
    const unsigned detail=(mobile?1u:0u)|(fireParticles?2u:0u)|(sparkParticles?4u:0u)|(source.weapons[0].flags<<8);
    movingProbeTrace(p,movingacquisition::WeaponBlocked,detail,result.target);
   }
   return result;
  }
 }
 if(detectedASW){char id[24]{};if(!readLiveWorld(weapon+0x24,id,23)||strcmp(id,"ASWLauncher")||!planner::unlimitedSpawnRange(source.weapons[0]))return result;}
 if(detected)target.flags&=~planner::Cloaked;
 if(airborne)target.flags|=planner::Airborne;else target.flags&=~planner::Airborne;
 if(!planner::compatibleTarget(source,target,magneticOnly))return result;
 result.slot=slot;result.effectiveness=source.weapons[0].effectiveness[target.armor];
 if(detected)result.flags|=planner::DetectedASWTarget;
 if(close||(spawnStance&&planner::unlimitedSpawnRange(source.weapons[0])))result.flags|=planner::InWeaponRange|planner::InAcquisitionRange;
 else{
  int64_t dx=int64_t(get<int>(p+0x9C))-get<int>(q+0x9C),dy=int64_t(get<int>(p+0xA0))-get<int>(q+0xA0);
  if(dx>=-1048576&&dx<=1048576&&dy>=-1048576&&dy<=1048576){
   const auto&selected=source.weapons[0];int64_t dz=(source.flags&planner::Airborne)?0:int64_t(source.z)-target.z;
   int64_t distance=dx*dx+dy*dy;
   if(std::abs(dz)<=1048576&&selected.minimum>0&&distance+dz*dz<int64_t(selected.minimum)*selected.minimum)
    result.flags|=planner::InAcquisitionRange|planner::NeedsReposition;
   else if(padding>0&&planner::canTarget(source,target,distance,magneticOnly,padding))result.flags|=planner::InAcquisitionRange;
  }
 }
 if(requireRetailThreat&&(!inRangeOnly||(result.flags&planner::InWeaponRange))){
  targetselection::retail::Evaluation evaluation{};
  if(!scanRange||!scanPoint||!retailThreatEvaluation(p,q,actor,victim,source,result,detected,evaluation,sourceMode,*scanRange,*scanPoint,sourceZone,movementZone,batch,targetIndex)){
   result.flags=4;return result;
  }
  if(evaluation.threat==::assist::targetselection::retail::Threat::Rejected)return {};
  if(evaluation.threat!=::assist::targetselection::retail::Threat::Accepted){result.flags=4;return result;}
  result.retailScore=evaluation.score;result.flags|=planner::RetailCandidate;
   if(evaluation.deprioritized)result.flags|=planner::MindControlDeprioritized;
  if(magneticOnly)result.flags|=planner::MagneticCandidate;
 }
 return result;
}
static int retailProbeSourceForIntent(bool global,int stance,bool explicitAdvanced=true){
 return int(targetselection::sourceForIntent(global,stance==unitmodes::GuardStance,
  stance==unitmodes::AreaGuardStance,explicitAdvanced));
}
static int retailAcquisitionPadding(int source){
 return (source==RetailProbeAdvancedMove||source==RetailProbeNativeMove)?int(std::min(uint32_t(sh->advancedRangeCells),30u))*256:0;
}
struct RetailAcquisitionContext {
 RetailScanRange range{};RetailPoint point{};
 int sourceZone=-1,movementZone=-1;bool complete=false;
};
static RetailAcquisitionContext retailAcquisitionContext(uint32_t p,const planner::Actor&a,int source,int padding){
 RetailAcquisitionContext c{};
 c.range=retailScanRange(p,a,source,padding);
 if(!c.range.known)return c;
 if(source==RetailProbeAreaGuard){
  const int index=orderIndex(p);
  if(index>=0&&nativeOrders[index].area.cell){const auto&anchor=nativeOrders[index].area;c.point={anchor.x,anchor.y,anchor.z,true};}
  else if(!retailAreaGuardPoint(p,c.point))return c;
 }
 else{
  if(!read(p+0x9C,&c.point.x,4)||!read(p+0xA0,&c.point.y,4)||!read(p+0xA4,&c.point.z,4))return c;
  c.point.known=true;
 }
 if(source==RetailProbeAreaGuard){
  // The ancillary map query is game-thread-only, not a threat-selection call.
  const uint32_t sourceType=typeOf(p,kind(p));int32_t sx=0,sy=0;
  if(sampleReadDepth||!runtimeDirectActions||!sourceType||
     !read(sourceType+0x5B4,&c.movementZone,4)||
     !read(p+0x9C,&sx,4)||!read(p+0xA0,&sy,4)||
     !nativeDependencyReady(0x56D230))return c;
  struct CellCoord{int16_t x,y;} sourceCell{int16_t(sx/256),int16_t(sy/256)};
  c.sourceZone=call<int>(0x56D230,0x87F7E8,&sourceCell,c.movementZone,1);
  if(c.sourceZone<0)return c;
 }
 c.complete=c.point.known;return c;
}
// Keep the source/range contract identical for captured and current targets.
static planner::CombatProbe restrictRetailAcquisition(int source,planner::CombatProbe probe){
 if((probe.flags&4)||!(probe.flags&planner::RetailCandidate))return probe;
 if(source==RetailProbeAttack)probe.flags|=planner::InAcquisitionRange;
 if(source==RetailProbeGuard||source==RetailProbeOpportunityMove){
  if(!(probe.flags&planner::InWeaponRange))return {};
  probe.flags|=planner::InNativeArea|planner::InAcquisitionRange;
 }
 if(source==RetailProbeAreaGuard)probe.flags|=planner::InNativeArea|planner::InAcquisitionRange;
 if((source==RetailProbeAdvancedMove||source==RetailProbeNativeMove)&&!(probe.flags&planner::InAcquisitionRange))return {};
 return probe;
}
// Live admission reconstructs the two Actors from the current objects, not
// the previous planner publication. This preserves the ID and hostility
// evidence needed by the same retail evaluator used during acquisition.
static planner::CombatProbe liveRetailAcquisitionProbe(uint32_t p,uint32_t q,uint32_t house,int source,
 bool inRangeOnly=false,bool magneticOnly=false){
 planner::CombatProbe unknown{};unknown.flags=4;
 if(!p||!q||!house)return {};
 const int sk=kind(p),tk=kind(q);const uint32_t st=typeOf(p,sk),tt=typeOf(q,tk);
 if(sk<0||tk<0||!st||!tt)return unknown;
 // Use checked facts on the final retarget/release path. nativeEnemy's
 // boolean is appropriate for discovery, but a failed alliance/owner read
 // must not be promoted to a complete negative and clear an active target.
 uint32_t owner=0,sourceOwner=0,country=0,allies=0;int index=-1;uint8_t passive=0;
 if(!read(p+0x21C,&sourceOwner,4)||!read(q+0x21C,&owner,4)||owner<0x10000)return unknown;
 if(sourceOwner!=house||owner==house)return {};
 if(!read(owner+0x34,&country,4)||country<0x10000||!read(country+0x1A6,&passive,1)||
    !read(owner+0x30,&index,4)||index<0||index>=32||!read(house+0x5788,&allies,4))return unknown;
 if(passive||(allies&(1u<<index)))return {};
 planner::Actor a{},t{};
 a.id=rawObjectID(p);t.id=rawObjectID(q);
 if(!a.id||!t.id||worldByID(a.id)!=p||worldByID(t.id)!=q)return unknown;
 a.sourcePointer=p;t.sourcePointer=q;a.type=st;t.type=tt;
 uint8_t sourceLife[0x25]{};
 if(!read(p+0x6C,sourceLife,sizeof sourceLife))return unknown;
 int sourceHP=0;std::memcpy(&sourceHP,sourceLife,4);
 if(sourceHP<=0||!sourceLife[8]||sourceLife[0x15]||!sourceLife[0x24])return {};
 int32_t positions[3]{};
 if(!read(p+0x9C,positions,sizeof positions))return unknown;
 a.x=positions[0];a.y=positions[1];a.z=positions[2];
 if(!read(q+0x9C,positions,sizeof positions))return unknown;
 t.x=positions[0];t.y=positions[1];t.z=positions[2];
 a.flags=planner::Own;t.flags=planner::Enemy;
 uint8_t limbo=0,alive=0,onMap=0;int32_t cloak=0,hp=0;uint32_t carrier=0;
 if(!read(q+0x81,&limbo,1)||!read(q+0x90,&alive,1)||!read(q+0x74,&onMap,1)||
    !read(q+0x11C,&carrier,4)||!read(q+0x220,&cloak,4)||!read(q+0x6C,&hp,4))return unknown;
 if(limbo||!alive||!onMap||carrier||hp<=0)return {};
 if(cloak)t.flags|=planner::Cloaked;
 rawCombatInfo(p,st,sk,a,true);rawCombatInfo(q,tt,tk,t,false);
 const int padding=retailAcquisitionPadding(source);
 const auto context=retailAcquisitionContext(p,a,source,padding);
 if(!context.complete)return unknown;
 return restrictRetailAcquisition(source,probeCombatPair(p,q,a,t,padding,nullptr,-1,false,true,
  source,&context.range,&context.point,context.sourceZone,context.movementZone,inRangeOnly,magneticOnly));
}
// Native roster identity lookup lets the ring scanner resolve a cell's
// first non-allied techno without rescanning the complete world array.
static uint32_t combatActorKeys[32768];static int combatActorValues[32768];
static void buildCombatActorMap(const planner::World&w){
 std::memset(combatActorKeys,0,sizeof combatActorKeys);
 for(int i=0;i<w.count;++i){const uint32_t id=w.actors[i].id;if(!id)continue;
  uint32_t slot=(id*2654435761u)>>17;slot&=32767u;
  for(int n=0;n<32768;++n){if(!combatActorKeys[slot]){combatActorKeys[slot]=id;combatActorValues[slot]=i;break;}
   if(combatActorKeys[slot]==id){combatActorValues[slot]=i;break;}slot=(slot+1)&32767u;}
 }
}
static int combatActorIndex(uint32_t id){
 if(!id)return -1;uint32_t slot=(id*2654435761u)>>17;slot&=32767u;
 for(int n=0;n<32768;++n){if(!combatActorKeys[slot])return -1;
  if(combatActorKeys[slot]==id)return combatActorValues[slot];slot=(slot+1)&32767u;}
 return -1;
}
static bool retailAlliedOwner(uint32_t object,uint32_t house,bool&known){
 known=false;if(!object||!house)return false;
 uint32_t owner=0;if(!read(object+0x21C,&owner,4)||owner<0x10000)return false;
 if(owner==house){known=true;return true;}
 int index=-1;uint32_t allies=0;
 if(!read(owner+0x30,&index,4)||index<0||index>=32||!read(house+0x5788,&allies,4))return false;
 known=true;return (allies&(uint32_t(1)<<index))!=0;
}
static targetselection::retail::Offer retailCellOffer(int x,int y,uint32_t house){
 if(x<0||y<0||x>=512||y>=512)return {true,0};
 uint32_t cell=0;if(!readMapCellChecked(x,y,cell))return {false,0};
 if(!cell)return {true,0};
 // The reference cell walk prefers a nonempty upper list, not the
 // presence of bridge terrain. A bridge with no upper occupants still
 // offers its ground-list candidate. A failed list read is not empty.
 uint32_t object=0;
 if(!read(cell+0xE8,&object,4))return {false,0};
 if(!object&&!read(cell+0xE4,&object,4))return {false,0};
 for(int step=0;object&&step<256;++step){
  if(object<0x10000)return {false,0};
  if(kind(object)>=0){
   if(!worldObjects.contains(object))return {false,0};
   bool known=false;const bool allied=retailAlliedOwner(object,house,known);
   if(!known)return {false,0};
   if(!allied){const uint32_t id=rawObjectID(object);return id?targetselection::retail::Offer{true,id}:targetselection::retail::Offer{false,0};}
  }
  if(!read(object+0x30,&object,4))return {false,0};
 }
 return object?targetselection::retail::Offer{false,0}:targetselection::retail::Offer{true,0};
}
static bool combatCandidate(const planner::Actor&a){return (a.flags&planner::Enemy)&&!(a.flags&(planner::Protected|planner::Cloaked|planner::Limbo|planner::OffMap|planner::Transported));}
// Only idle, completed-empty scans are throttled in this migration step.
 // Existing targets, movement, shot retries and acknowledgements still use
 // fresh live probes. This state is Runtime-only; no shared wire change.
 static bool idleOrdinaryAcquisition(const planner::Actor&a,const NativeOrder&o){
  const auto passive=[](int m){return m==-1||m==0||m==5||m==11||m==13||m==23;};
  return o.global&&!o.attacking&&!a.target&&!a.destination&&!a.destinationCell&&
   passive(a.mission)&&passive(a.queued);
 }
 static targetselection::CadenceConfig runtimeTargetingDelays(){
  targetselection::CadenceConfig c{};uint32_t rules=0;int32_t values[2]{};
  if(read(0x8871E0,&rules,4)&&rules>=0x10000&&rules<=UINT32_MAX-0xE0C&&
     read(rules+0xE04,values,sizeof values)){
   if(values[0]>=0&&values[0]<100000)c.retail.area=values[0];
   if(values[1]>=0&&values[1]<100000)c.retail.normal=values[1];
  }
  c.attackFrames=uint32_t(c.retail.normal); // local Attack default, not native Hunt
  return c;
 }
 static void collectCombatProbes(planner::World&w,bool rawOnly=false,
 bool (*movingDue)(const planner::Actor&)=nullptr,bool*movingScanned=nullptr,bool publicationCadence=false){
 if(movingScanned)std::fill_n(movingScanned,w.count,false);
 static uint32_t probeMatch=0;static int cursor=0;if(probeMatch!=w.match){probeMatch=w.match;cursor=0;}
 // Scratch storage avoids a large game-thread stack allocation. Validity is
 // reset for every publication; no object sample survives into a later batch.
 static CombatProbeTargetSample targetSamples[planner::MaxActors];
 // Only the air prepass needs a roster. Ground candidates are offered by
 // the native cell walk, not by a global enemy list. Defer their identity
 // and sensor reads to the actual offered candidate.
 static int airIndices[planner::MaxActors],acceptedOrder[planner::MaxActors];
 static planner::CombatProbe probeByActor[planner::MaxActors];
 static uint32_t probeStamp[planner::MaxActors],seenStamp[planner::MaxActors],probeGeneration=0;
 int airCount=0;
 buildCombatActorMap(w);
 for(int n=0;n<w.count;++n){
  targetSamples[n].epoch=0;targetSamples[n].controlEpoch=0;
  const auto&t=w.actors[n];
  if(!(t.flags&planner::Airborne))continue;
  if(combatCandidate(t)){airIndices[airCount++]=n;continue;}
  if(t.flags&planner::Cloaked){
   const uint32_t q=worldByID(t.id);
   if(q&&detectedByHouseSensor(q,lastHouse))airIndices[airCount++]=n;
  }
 }
 CombatProbeBatch batch{targetSamples};
 int visited=0,queries=0,sources=0;
 // A direct authoritative capture has one cadence regardless of whether
 // Runtime or Host consumes the publication. Never commit scan state from
 // a speculative sealed-graph read that might later fail transactionally.
 const bool localRuntime=runtimeDirectActions&&!sampleReadDepth&&
  (publicationCadence||(sh->computeApplied==compute::All&&!sh->plannerTracking));
 targetselection::CadenceConfig delays{};bool delaysRead=false;
 // Finish one native-ordered scan atomically per source. These stances use
 // the native air prepass and cell rings; AdvancedMove adds acquisition padding.
 for(;visited<w.count&&sources<128;++visited){int index=(cursor+visited)%w.count;auto&a=w.actors[index];
  if(a.combatFirst==planner::UnknownCommandObservation||!(a.flags&planner::Own)||a.flags&(planner::Disabled|planner::Transported|planner::Limbo|planner::OffMap|planner::Manipulated))continue;
  if(a.flags&planner::PointDefense){
    const int targetIndex=combatActorIndex(a.target);
    if(planner::defenseRetainsTarget(a,targetIndex>=0?&w.actors[targetIndex]:nullptr))continue;
   }
   uint32_t p=worldByID(a.id);int order=p&&p==a.sourcePointer?orderIndex(p):-1;
  const bool moving=!rawOnly&&movingDue&&movingDue(a);
  if((!moving&&(order<0||(nativeOrders[order].mode!=planner::OrdinaryMove&&nativeOrders[order].mode!=planner::MagnetronMove)||nativeOrders[order].panelSuspended))||burstOwns(a.id)||dodgeOwns(a.id))continue;
  if(rawOnly&&planner::spawnLauncher(a)&&unitStanceMode(p)==unitmodes::AttackStance)continue;
  NativeOrder movingTask{};auto& task=moving?movingTask:nativeOrders[order];
  const bool magnetic=!moving&&task.mode==planner::MagnetronMove;
  // A released/raised magnetic victim invalidates the same active scan
  // clock immediately. Mechanical receipt/height checks remain independent.
  const bool idleThrottle=localRuntime&&!moving&&!magnetic&&idleOrdinaryAcquisition(a,task);
  const bool activeThrottle=localRuntime&&!moving&&!idleThrottle;
  const uint32_t attachment=magnetic?a.liftTarget:0u;
  const bool raised=attachment&&a.liftHeight>0;
  const uint32_t period=1000u/uint32_t(std::clamp(int(sh->advancedScanHz),10,60));
  const int source=moving?RetailProbeOpportunityMove:retailProbeSourceForIntent(task.global,task.stance,!magnetic||task.enhancedAcquisition);
  const uint32_t selectionOptions=uint32_t(sh->advancedPriority);
  const auto priority=targetselection::priorityFor(static_cast<targetselection::Source>(source),selectionOptions);
  const uint32_t scanPriority=uint32_t(priority)|(selectionOptions&targetselection::CommonScanOptions);
  const uint32_t probePolicy=(rawOnly?1u:0u)|(sh->nativeCombatQueries?2u:0u)|(sh->longRangeASW?4u:0u);
  const targetselection::ScanIdentity key{w.match,a.id,p,task.token,uint8_t(source),scanPriority,moving?0u:task.area.cell,probePolicy};
  if(localRuntime&&!idleThrottle)task.emptyScan={};
  if(localRuntime&&!activeThrottle)task.activeScan={};
  if(activeThrottle&&!task.activeScan.due(key,uint32_t(w.frame),w.tick,period,a.target,a.mission,a.queued,attachment,raised))continue;
  if(idleThrottle&&!task.emptyScan.due(key,uint32_t(w.frame),targetselection::Ownership::Idle))continue;
  // Charge actual candidate probes, not the number of enemies on the map.
  // Every source still publishes atomically; an exhausted source gets the
  // first opportunity in the next publication instead of being skipped.
  if(queries>=planner::MaxCombatProbes||w.combatCount>=planner::MaxCombatProbes)break;
  ++sources;const int first=w.combatCount;bool faulted=false,budgetExhausted=false;int acceptedCount=0;
  const bool asw=!magnetic&&explicitASWSource(p,a);
  const int padding=retailAcquisitionPadding(source);
  const auto context=retailAcquisitionContext(p,a,source,padding);
  const auto&scanRange=context.range;const auto&scanPoint=context.point;
  const int sourceZone=context.sourceZone,movementZone=context.movementZone;
  if(!context.complete)faulted=true;
  ++probeGeneration;if(!probeGeneration){std::memset(probeStamp,0,sizeof probeStamp);std::memset(seenStamp,0,sizeof seenStamp);probeGeneration=1;}
  bool hasAA=false,hasGround=false,hasWeapon=false;
  for(const auto&weapon:a.weapons){
   if(magnetic&&!planner::magnetic(weapon))continue;
   hasAA|=(weapon.flags&planner::AirWeapon)!=0;hasGround|=(weapon.flags&planner::GroundWeapon)!=0;
   hasWeapon|=planner::validWeaponRange(weapon)||planner::unlimitedSpawnRange(weapon);
  }
  targetselection::retail::ScanSpec spec{};
  // All automatic sources, including magnetic AreaGuard, walk the native
  // rings. Mechanical release and bounded pursuit remain separate.
  spec.flat=false;
  spec.air=!magnetic&&hasAA;spec.airOnly=spec.air&&!hasGround;
  spec.disableEarlyStop=targetselection::disableEarlyStop(selectionOptions);
  spec.x=scanPoint.x/256;spec.y=scanPoint.y/256;spec.bound=scanRange.bound;
  spec.airCount=spec.air?unsigned(airCount):0u;spec.abortOnIncomplete=!sampleReadDepth;
  if(!hasWeapon){spec.airCount=0;spec.bound=0;}
  auto air=[&](unsigned i)->targetselection::retail::Offer{
   if(i>=unsigned(airCount))return {true,0};return {true,w.actors[airIndices[i]].id};
  };
  // The separate flat Hunt path is not connected to these stances.
  auto flat=[](unsigned)->targetselection::retail::Offer{return {true,0};};
  auto cell=[&](int x,int y){return retailCellOffer(x,y,lastHouse);};
  auto evidence=[&](uint32_t id)->targetselection::CandidateEvidence{
   using targetselection::CandidateEvidence;
   using targetselection::retail::Threat;
   const auto rejected=[](){CandidateEvidence c{};c.complete=true;c.threat={Threat::Rejected,0};return c;};
   const int n=combatActorIndex(id);if(n<0)return {};
   if(seenStamp[n]==probeGeneration)return rejected();
   seenStamp[n]=probeGeneration;
   const auto&t=w.actors[n];uint32_t q=worldByID(id);
   if(!q||q!=t.sourcePointer)return {};
   if(magnetic&&id==a.liftTarget)return rejected();
   const bool sensed=(t.flags&planner::Cloaked)&&detectedByHouseSensor(q,lastHouse);
   if((t.flags&planner::Cloaked)&&!sensed&&!asw)return rejected();
   if(queries>=planner::MaxCombatProbes){budgetExhausted=true;return {};}
   ++queries;
   const auto probe=restrictRetailAcquisition(source,
    probeCombatPair(p,q,a,t,padding,&batch,n,rawOnly,true,source,&scanRange,&scanPoint,sourceZone,movementZone,false,magnetic));
   if(probe.flags&4)return {};
   if(!(probe.flags&planner::RetailCandidate))return rejected();
   probeByActor[n]=probe;probeStamp[n]=probeGeneration;
   CandidateEvidence c{};c.complete=c.legal=true;
   c.inWeaponRange=(probe.flags&planner::InWeaponRange)!=0;
   c.inNativeArea=(probe.flags&planner::InNativeArea)!=0;
   c.inRoute=(probe.flags&planner::InAcquisitionRange)!=0;
   c.threat={Threat::Accepted,probe.retailScore,(probe.flags&planner::MindControlDeprioritized)!=0};
   c.rank.id=id;c.rank.inRange=c.inWeaponRange;c.rank.deprioritized=c.threat.deprioritized;
   c.rank.value=nativeorders::value(t.cost,t.veterancy,int(sh->veteranPercent),int(sh->elitePercent));
   c.rank.effectiveness=probe.effectiveness;
   if(magnetic&&targetselection::admitted(static_cast<targetselection::Source>(source),true,
      targetselection::Threat::Accepted,c.inWeaponRange,c.inNativeArea,c.inRoute))
    acceptedOrder[acceptedCount++]=n;
   return c;
  };
  targetselection::Selection scan{};
  if(!faulted)scan=targetselection::selectOrderedAutomatic(
   static_cast<targetselection::Source>(source),uint32_t(sh->advancedPriority),spec,air,flat,cell,evidence);
  if(!scan.complete)faulted=true;
  if(!faulted&&scan.winner){
   const int winner=combatActorIndex(scan.winner);
   if(winner<0||probeStamp[winner]!=probeGeneration)faulted=true;
   else if(magnetic){
    // Preserve native traversal order for mechanical stalled-shot fallback.
    // Every published candidate passed the same gate; no new roster scan.
    if(acceptedCount>planner::MaxCombatProbes-first)faulted=budgetExhausted=true;
    else for(int n=0;n<acceptedCount;++n)w.combat[w.combatCount++]=probeByActor[acceptedOrder[n]];
   }else w.combat[w.combatCount++]=probeByActor[winner];
  }
  if(faulted){
   w.combatCount=first;
   if(moving&&movingProbeTrace&&(a.flags&planner::Selected))movingProbeTrace(p,movingacquisition::ScanUnknown,1,0);
   if(idleThrottle)task.emptyScan.record(key,uint32_t(w.frame),false,delays);
   if(activeThrottle)task.activeScan.record(key,uint32_t(w.frame),w.tick,period,a.target,a.mission,a.queued,false,attachment,raised);
   if(budgetExhausted)break; // leave the round-robin cursor on this source
   continue;
  }
  a.combatFirst=first;a.combatCount=w.combatCount-first;
  if(moving&&movingScanned)movingScanned[index]=true;
  if(activeThrottle)task.activeScan.record(key,uint32_t(w.frame),w.tick,period,a.target,a.mission,a.queued,true,attachment,raised);
  if(idleThrottle){
   if(a.combatCount)task.emptyScan={};
   else{
    if(!delaysRead){delays=runtimeTargetingDelays();delaysRead=true;}
    task.emptyScan.record(key,uint32_t(w.frame),true,delays);
   }
  }
 }
 if(w.count)cursor=(cursor+visited)%w.count;
}
static bool advancedTargetInRange(uint32_t id,uint32_t house){
 struct Candidate {uint32_t pointer,id;};static Candidate candidates[16384];
 int count=0;
 uint32_t p=worldByID(id);if(!p||!own(p,house))return false;
 const int index=orderIndex(p);if(index<0||nativeOrders[index].mode!=planner::OrdinaryMove)return false;
 const auto&task=nativeOrders[index];const int source=retailProbeSourceForIntent(task.global,task.stance);
 // Native ranking never gives an unrelated in-range target precedence over
 // a proven higher-scored winner. The movement veto is the custom in-range
 // comparator's contract, not a second native selection strategy.
 if(!targetselection::customPriority(targetselection::priorityFor(
    static_cast<targetselection::Source>(source),uint32_t(sh->advancedPriority))))return false;
 // Runtime's synchronous command lane already owns the game callback.
 // Only the legacy observation lane needs a sealed graph to discover IDs.
 // Keep native selectors outside the observation scope in both cases.
 const auto collect=[&]()->bool{
 Vec all{};if(!sampleRoster(0xA8EC78,all))return false;
 const auto directory=nativeRosterView(all);
 for(int n=0;n<all.count&&count<16384;++n){
  const uint32_t q=rosterPointer(directory,all,n);if(!q||!nativeEnemy(q,house)||
     get<uint32_t>(q+0x11C))continue;
  const int k=rosterKind(directory,n,q);const uint32_t targetID=get<uint32_t>(q+0x10);
  if(k<0||!targetID)continue;
  candidates[count++]={q,targetID};
 }
 return true;
 };
 if(runtimeDirectActions&&!sampleReadDepth){
  if(!commandRosterReady()||!collect())return false;
 }else{
  SampleReadScope frameRead;if(!frameRead||!collect()||!frameRead.complete())return false;
 } // Native weapon selectors and range queries are game-thread-only.
 if(worldByID(id)!=p||orderIndex(p)!=index)return true;
 for(int n=0;n<count;++n){
  const uint32_t q=worldByID(candidates[n].id);
  if(q!=candidates[n].pointer)continue;
  const auto probe=liveRetailAcquisitionProbe(p,q,house,source,true);
  if((probe.flags&4)||((probe.flags&planner::RetailCandidate)&&(probe.flags&planner::InWeaponRange)))return true;
 }
 return false;
}
