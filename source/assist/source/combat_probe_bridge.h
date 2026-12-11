#include "retail_threat_facts.h"
#include "retail_threat_scan.h"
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
enum RetailProbeSource { RetailProbeGuard=2,RetailProbeAreaGuard=3,RetailProbeAttack=4,RetailProbeAdvancedMove=6 };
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
 if(!read(archive+0x08,&cx,2)||!read(archive+0x0A,&cy,2))return false;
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
 if(source==RetailProbeAttack||source==RetailProbeGuard){
  if(guard!=0){out.hard=true;out.hardLeptons=guard;bound=guard/256;}
  else bound=int64_t(weaponRange/256)+airBonus/256+1;
 }else if(source==RetailProbeAreaGuard){
  int64_t range=int64_t(guard!=0?guard:weaponRange)*2;
  if(range<0)range=0;if(range>4096)range=4096;
  if(range>0){out.hard=true;out.hardLeptons=int32_t(range);bound=range/256;}
  else bound=int64_t(weaponRange/256)+airBonus/256+1;
 }else if(source==RetailProbeAdvancedMove){
  bound=(std::max<int64_t>(a.range,0)+std::max(padding,0)+256+255)/256;
 }else return out;
 if(bound<0)bound=0;if(bound>512)bound=512;
 out.bound=int(bound);out.known=true;return out;
}
static targetselection::retail::Gate retailScanRangeGate(uint32_t p,uint32_t q,
 const planner::Actor&victim,const planner::CombatProbe&probe,int source,
 const RetailScanRange&range){
 using targetselection::retail::Gate;
 if(!range.known)return Gate::Unknown;
 if(source==RetailProbeAdvancedMove)
  return targetselection::retail::booleanGate(true,(probe.flags&planner::InAcquisitionRange)!=0);
 if(!range.hard)
  return targetselection::retail::booleanGate(true,(probe.flags&planner::InWeaponRange)!=0);
 if(range.hardLeptons<0)return Gate::Fail;
 int32_t sx=0,sy=0,sz=0,tx=0,ty=0,tz=0;
 if(!read(p+0x9C,&sx,4)||!read(p+0xA0,&sy,4)||!read(p+0xA4,&sz,4)||
    !read(q+0x9C,&tx,4)||!read(q+0xA0,&ty,4)||!read(q+0xA4,&tz,4))return Gate::Unknown;
 bool high=false;
 if(victim.flags&planner::Airborne){
  int32_t height=0;bool marked=false;uint32_t cell=0;
  if(!retailObjectHeight(q,height,marked,cell))return Gate::Unknown;
  high=marked&&height>=208;
 }
 const int64_t dx=int64_t(sx)-tx,dy=int64_t(sy)-ty,dz=int64_t(sz)-tz;
 if(std::abs(dx)>1048576||std::abs(dy)>1048576||std::abs(dz)>1048576)return Gate::Unknown;
 const int64_t squared=dx*dx+dy*dy+(high?0:dz*dz);
 const double distance=std::sqrt(double(squared));
 if(!std::isfinite(distance)||distance>double(INT32_MAX))return Gate::Unknown;
 if(int32_t(distance)>range.hardLeptons)return Gate::Fail;
 if(source==RetailProbeGuard&&!(probe.flags&planner::InWeaponRange))return Gate::Fail;
 return Gate::Pass;
}
static bool retailThreatEvaluation(uint32_t p,uint32_t q,const planner::Actor& actor,
 const planner::Actor& victim,const planner::Actor& source,const planner::CombatProbe& probe,
 bool cloakDetected,targetselection::retail::Evaluation& evaluation,int sourceMode,
 const RetailScanRange&scanRange,const RetailPoint&scanPoint,
 CombatProbeBatch*batch=nullptr,int targetIndex=-1){
 using namespace targetselection::retail;
 evaluation=Evaluation{};
 const int sk=kind(p),tk=kind(q);const uint32_t sourceType=typeOf(p,sk),targetType=typeOf(q,tk);
 if(sk<0||tk<0||!sourceType||!targetType||probe.slot<0)return false;
 const auto reader=[](uint32_t at,void*out,size_t size){return read(at,out,size);};
 const TypeFacts sf=readTypeFacts(reader,sourceType,sk==1,sk==3,sk==2);
 const TypeFacts tf=readTypeFacts(reader,targetType,tk==1,tk==3,tk==2);
 if(!sf.coefficientsKnown||!sf.guardRangeKnown||!sf.vhpScanKnown||!sf.landTargetingKnown||
    !tf.specialKnown||!tf.strengthKnown||!tf.legalKnown||!tf.insignificantKnown||
    !sf.detectDisguiseKnown||(sk==1&&(!sf.engineerKnown||!sf.vehicleThiefKnown))||
    (tk==3&&!tf.invisibleKnown)||(tk==2&&!tf.isTrainKnown))return false;
 planner::Actor target=victim;
 bool sampled=batch&&targetIndex>=0&&batch->targets[targetIndex].epoch==batch->epoch&&
  batch->targets[targetIndex].pointer==q&&batch->targets[targetIndex].type==targetType;
 if(sampled){
  const auto&sample=batch->targets[targetIndex];target.flags=victim.flags|sample.flags;target.target=sample.target;
  target.kind=sample.kind;target.armor=sample.armor;target.x=sample.x;target.y=sample.y;target.z=sample.z;
  target.weapons[0]=sample.weapons[0];target.weapons[1]=sample.weapons[1];
 }else rawCombatInfo(q,targetType,tk,target,true);
 Gates gates{}; // Unobserved native gates remain UNKNOWN; only proven/inapplicable gates are set below.
 applyTypeFacts(gates,tf);
 gates.set(Check::WeaponSelected,booleanGate(true,probe.slot>=0));
 gates.set(Check::FireLegalWithoutRange,Gate::Pass); // probe's raw selector and compatibility gate
 gates.set(Check::PassiveVerses,passiveVerses(true,probe.effectiveness));
 gates.set(Check::LandTarget,retailLandTargetGate(q,sf.landTargeting));
 const int hp=get<int>(q+0x6C);const bool alive=live(q)&&hp>0&&get<bool>(q+0x74);
 gates.set(Check::Live,booleanGate(true,alive));
 const bool cloaked=(victim.flags&planner::Cloaked)||get<int>(q+0x220)!=0;
 gates.set(Check::CloakSensor,booleanGate(true,!cloaked||cloakDetected));
 gates.set(Check::Playfield,booleanGate(true,get<bool>(q+0x3D5)));
 const int mission=get<int>(q+0xAC);
 gates.set(Check::NoThreatMission,booleanGate(true,mission!=13&&mission!=23));
 gates.set(Check::Height,Gate::Pass); // no tunnel-height override is active in the retail rules path
 gates.set(Check::Transport,booleanGate(true,!(victim.flags&planner::Transported)&&!get<uint32_t>(q+0x11C)));
 gates.set(Check::MovementZone,Gate::Pass); // ring topology is supplied by the ordered cell adapter
 gates.set(Check::Enemy,booleanGate(true,(victim.flags&planner::Enemy)!=0));
 gates.set(Check::HarvesterTruce,Gate::Pass);
 gates.set(Check::ScanRange,retailScanRangeGate(p,q,victim,probe,sourceMode,scanRange));
 const int gameMode=get<int>(0xA8B238);
 if(gameMode==0&&tk!=0){
  uint8_t owned=0,discovered=0;
  if(!read(q+0x41A,&owned,1)||!read(q+0x41B,&discovered,1))return false;
  gates.set(Check::Discovery,booleanGate(true,owned||discovered));
 }else gates.set(Check::Discovery,Gate::Pass);
 gates.set(Check::VisibleBuilding,booleanGate(tk!=3||tf.invisibleKnown,tk!=3||!tf.invisibleInGame));
 gates.set(Check::ClassMask,Gate::Pass); // selected projectile class + armor mask were checked by compatibleTarget
 gates.set(Check::PassiveHouse,Gate::Pass); // captured Enemy already excludes allied and passive houses
 const bool insignificantAllowed=!tf.insignificant||(victim.flags&planner::Controlled)||tk==3;
 gates.set(Check::Insignificant,booleanGate(tf.insignificantKnown,insignificantAllowed));
 const bool trainReject=tk==2&&tf.isTrain&&sk==1&&sf.vehicleThief;
 gates.set(Check::Train,booleanGate(tk!=2||tf.isTrainKnown, !trainReject));
 uint8_t disguisedByte=0;
 if(!read(q+0x513,&disguisedByte,1))return false;
 const bool disguised=disguisedByte!=0;
 const bool blink=get<int>(q+0x1EC)>0||get<int>(q+0x1F4)>0;
 gates.set(Check::Disguise,booleanGate(true,!disguised||sf.detectDisguise||blink));
 gates.set(Check::Mask,Gate::Pass);
 if(gameMode==0&&tk==3&&!(sk==1&&sf.engineer)){
  int occupants=0;if(!read(q+0x110,&occupants,4)||occupants<0)return false;
  if(occupants>0)gates.set(Check::HumanBuilding,Gate::Unknown);
  else{
   const bool armed=planner::validWeaponRange(target.weapons[0])||planner::validWeaponRange(target.weapons[1]);
   const Gate threatPosed=booleanGate(tf.threatPosedKnown,tf.threatPosed!=0);
   gates.set(Check::HumanBuilding,humanBuildingGate(true,true,false,booleanGate(true,armed),threatPosed));
  }
 }else gates.set(Check::HumanBuilding,Gate::Pass);
 gates.set(Check::BridgeLayer,Gate::Pass);
 const auto eligible=eligibility(gates);
 if(eligible!=::assist::targetselection::retail::Threat::Accepted){evaluation=Evaluation{eligible,0};return true;}
 if(tf.strength<=0)return false;
 ScoreFacts facts{};facts.complete=true;facts.standardCombatModifiers=true;
 facts.sourceWeapon=true;facts.sourceVerses=probe.effectiveness;
 const auto targetWeapon=combatquery::choose(target,source);
 if(targetWeapon.index>=0){
  const auto&weapon=target.weapons[targetWeapon.index];
  if(!(weapon.flags&planner::EffectivenessKnown))return false;
  facts.targetWeapon=true;facts.targetVerses=weapon.effectiveness[source.armor];
 }
 facts.targetAttackingSource=target.target==actor.id;
 facts.targetSpecialThreat=tf.specialThreat;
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
 facts.healthRatio=double(hp)/double(tf.strength);
 const int32_t referenceX=sourceMode==RetailProbeAreaGuard?scanPoint.x:get<int>(p+0x9C);
  const int32_t referenceY=sourceMode==RetailProbeAreaGuard?scanPoint.y:get<int>(p+0xA0);
  const int32_t referenceZ=sourceMode==RetailProbeAreaGuard?scanPoint.z:get<int>(p+0xA4);
  const int64_t dx=int64_t(referenceX)-get<int>(q+0x9C);
  const int64_t dy=int64_t(referenceY)-get<int>(q+0xA0);
  const int64_t dz=int64_t(referenceZ)-get<int>(q+0xA4);
 if(std::abs(dx)>1048576||std::abs(dy)>1048576||std::abs(dz)>1048576)return false;
 const double distance=std::sqrt(double(dx*dx+dy*dy+dz*dz));
 if(!std::isfinite(distance)||distance>double(INT32_MAX))return false;
 facts.distanceLeptons=int32_t(distance);
 facts.weaponRangeLeptons=source.weapons[0].range;
 facts.guardRangeLeptons=sf.guardRange;
 facts.reference=sourceMode==RetailProbeAreaGuard?Reference::ExplicitCoordinate:Reference::Object;
 facts.vhp=sf.vhpScan==0?Vhp::None:sf.vhpScan==1?Vhp::Normal:sf.vhpScan==2?Vhp::Strong:Vhp::None;
 if(sf.vhpScan<0||sf.vhpScan>2)return false;
 facts.estimatedHealth=get<int>(q+0x70);facts.strength=tf.strength;
 evaluation=evaluate(gates,sf.coefficients,facts);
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
static planner::CombatProbe probeCombatPair(uint32_t p,uint32_t q,const planner::Actor& actor,const planner::Actor& victim,int padding,CombatProbeBatch*batch=nullptr,int targetIndex=-1,bool rawOnly=false,bool requireRetailThreat=false,int sourceMode=RetailProbeAttack,const RetailScanRange*scanRange=nullptr,const RetailPoint*scanPoint=nullptr){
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
 if(detectedASW){char id[24]{};if(!readLiveWorld(weapon+0x24,id,23)||strcmp(id,"ASWLauncher")||!planner::unlimitedSpawnRange(source.weapons[0]))return result;}
 if(detected)target.flags&=~planner::Cloaked;
 if(airborne)target.flags|=planner::Airborne;else target.flags&=~planner::Airborne;
 if(!planner::compatibleTarget(source,target,false))return result;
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
   else if(padding>0&&planner::canTarget(source,target,distance,false,padding))result.flags|=planner::InAcquisitionRange;
  }
 }
 if(requireRetailThreat){
  targetselection::retail::Evaluation evaluation{};
  if(!scanRange||!scanPoint||!retailThreatEvaluation(p,q,actor,victim,source,result,detected,evaluation,sourceMode,*scanRange,*scanPoint,batch,targetIndex)){
   result.flags=4;return result;
  }
  if(evaluation.threat==::assist::targetselection::retail::Threat::Rejected)return {};
  if(evaluation.threat!=::assist::targetselection::retail::Threat::Accepted){result.flags=4;return result;}
  result.retailScore=evaluation.score;result.flags|=planner::RetailCandidate;
 }
 return result;
}
static int retailProbeSourceForIntent(bool global,int stance){
 if(!global)return RetailProbeAdvancedMove;
 if(stance==unitmodes::AreaGuardStance)return RetailProbeAreaGuard;
 if(stance==unitmodes::GuardStance)return RetailProbeGuard;
 return RetailProbeAttack;
}
static bool retailNativeArea(uint32_t p,uint32_t q,const planner::Actor&a,int source,bool&known){
 known=false;
 if(source==RetailProbeAttack){known=true;return true;}
 if(source!=RetailProbeGuard&&source!=RetailProbeAreaGuard){known=true;return false;}
 const uint32_t type=typeOf(p,kind(p));int32_t guard=0;
 if(!type||!read(type+0x5B8,&guard,4))return false;
 int64_t range=guard>0?guard:int64_t(a.range)+256;
 if(source==RetailProbeAreaGuard)range=std::min<int64_t>(range*2,4096);
 if(range<0||range>65536)return false;
 const int64_t dx=int64_t(get<int>(p+0x9C))-get<int>(q+0x9C);
 const int64_t dy=int64_t(get<int>(p+0xA0))-get<int>(q+0xA0);
 const int64_t dz=int64_t(get<int>(p+0xA4))-get<int>(q+0xA4);
 if(std::abs(dx)>1048576||std::abs(dy)>1048576||std::abs(dz)>1048576)return false;
 known=true;return dx*dx+dy*dy+dz*dz<=range*range;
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
 const uint32_t cell=readMapCell(x,y);if(!cell)return {true,0};
 const bool bridge=(get<uint32_t>(cell+0x140)&0x100)!=0;
 uint32_t object=get<uint32_t>(cell+(bridge?0xE8:0xE4));
 for(int step=0;object&&step<256;++step){
  if(object<0x10000)return {false,0};
  if(kind(object)>=0){
   if(!worldObjects.contains(object))return {false,0};
   bool known=false;const bool allied=retailAlliedOwner(object,house,known);
   if(!known)return {false,0};
   if(!allied){const uint32_t id=rawObjectID(object);return id?targetselection::retail::Offer{true,id}:targetselection::retail::Offer{false,0};}
  }
  object=get<uint32_t>(object+0x30);
 }
 return object?targetselection::retail::Offer{false,0}:targetselection::retail::Offer{true,0};
}
static int retailScanBound(uint32_t p,const planner::Actor&a,int source,int padding,bool&known){
 known=false;int64_t range=0;
 if(source==RetailProbeAttack||source==RetailProbeGuard||source==RetailProbeAreaGuard){
  const uint32_t type=typeOf(p,kind(p));int32_t guard=0;
  if(!type||!read(type+0x5B8,&guard,4))return 0;
  range=guard>0?guard:int64_t(a.range)+256;
  if(source==RetailProbeAreaGuard)range=std::min<int64_t>(range*2,4096);
 }else if(source==RetailProbeAdvancedMove)range=std::max<int64_t>(a.range,0)+padding+256;
 else {known=true;return 0;}
 if(range<0||range>65536)return 0;
 known=true;return std::max(1,std::min(512,int((range+255)/256)));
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
 static void collectCombatProbes(planner::World&w,bool rawOnly=false){
 static uint32_t probeMatch=0;static int cursor=0;if(probeMatch!=w.match){probeMatch=w.match;cursor=0;}
 // Scratch storage avoids a large game-thread stack allocation. Validity is
 // reset for every publication; no object sample survives into a later batch.
 static CombatProbeTargetSample targetSamples[planner::MaxActors];
 // Eligibility is derived from immutable actor flags for this publication.
 // Retain actor order and original indices, but never walk friendly actors
 // again for every source. A native selector can change live fields, so UID
 // lookup, selector calls and batch invalidation below remain per pair.
 static int enemyIndices[planner::MaxActors],airIndices[planner::MaxActors];
 static planner::CombatProbe probeByActor[planner::MaxActors];
 static uint32_t probeStamp[planner::MaxActors],seenStamp[planner::MaxActors],probeGeneration=0;
 int enemies=0,airCount=0;
 buildCombatActorMap(w);
 for(int n=0;n<w.count;++n){
  targetSamples[n].epoch=0;
  const auto&t=w.actors[n];uint32_t q=worldByID(t.id);
  const bool detected=(t.flags&planner::Cloaked)&&q&&detectedByHouseSensor(q,lastHouse);
  if(combatCandidate(t)||detected){enemyIndices[enemies++]=n;if(t.flags&planner::Airborne)airIndices[airCount++]=n;}
 }
 CombatProbeBatch batch{targetSamples};
 int visited=0,queries=0,sources=0;
 const bool localRuntime=runtimeDirectActions&&!sampleReadDepth&&sh->computeApplied==compute::All&&!sh->plannerTracking;
 targetselection::CadenceConfig delays{};bool delaysRead=false;
 // Finish one native-ordered scan atomically per source. Flat Attack keeps
 // global techno order; Guard/MoveAttack use air prepass then cell rings.
 for(;visited<w.count&&sources<128;++visited){int index=(cursor+visited)%w.count;auto&a=w.actors[index];
  if(!(a.flags&planner::Own)||a.flags&(planner::Disabled|planner::Transported|planner::Limbo|planner::OffMap|planner::Manipulated))continue;
  uint32_t p=worldByID(a.id);int order=p&&p==a.sourcePointer?orderIndex(p):-1;
  if(order<0||nativeOrders[order].mode!=planner::OrdinaryMove||nativeOrders[order].panelSuspended||burstOwns(a.id)||dodgeOwns(a.id))continue;
  if(rawOnly&&planner::spawnLauncher(a)&&unitStanceMode(p)==unitmodes::AttackStance)continue;
  auto& task=nativeOrders[order];
  const bool idleThrottle=localRuntime&&idleOrdinaryAcquisition(a,task);
  const int source=retailProbeSourceForIntent(task.global,task.stance);
  const targetselection::ScanIdentity key{w.match,a.id,p,task.token,uint8_t(source),uint32_t(sh->advancedPriority)};
  if(localRuntime&&!idleThrottle)task.emptyScan={};
  if(idleThrottle&&!task.emptyScan.due(key,uint32_t(w.frame),targetselection::Ownership::Idle))continue;
  if(queries+enemies>planner::MaxCombatProbes||w.combatCount>=planner::MaxCombatProbes)break;
  ++sources;const int first=w.combatCount;bool faulted=false;
  const bool asw=explicitASWSource(p,a);
  const int padding=source==RetailProbeAdvancedMove?int(std::min(uint32_t(sh->advancedRangeCells),30u))*256:0;
  bool boundKnown=false;const int bound=retailScanBound(p,a,source,padding,boundKnown);
  if(!boundKnown){faulted=true;}
  ++probeGeneration;if(!probeGeneration){std::memset(probeStamp,0,sizeof probeStamp);std::memset(seenStamp,0,sizeof seenStamp);probeGeneration=1;}
  bool hasAA=false,hasGround=false,hasWeapon=false;
  for(const auto&weapon:a.weapons){
   hasAA|=(weapon.flags&planner::AirWeapon)!=0;hasGround|=(weapon.flags&planner::GroundWeapon)!=0;
   hasWeapon|=planner::validWeaponRange(weapon)||planner::unlimitedSpawnRange(weapon);
  }
  targetselection::retail::ScanSpec spec{};
  spec.flat=false;
  spec.air=hasAA;spec.airOnly=spec.air&&!hasGround;
  spec.disableEarlyStop=false;
  spec.x=a.x/256;spec.y=a.y/256;spec.bound=bound;
  spec.flatCount=0;
  spec.airCount=spec.air?unsigned(airCount):0u;
  if(!hasWeapon){spec.flatCount=0;spec.airCount=0;spec.bound=0;}
  auto air=[&](unsigned i)->targetselection::retail::Offer{
   if(i>=unsigned(airCount))return {true,0};return {true,w.actors[airIndices[i]].id};
  };
  auto flat=[&](unsigned i)->targetselection::retail::Offer{
   if(source==RetailProbeAreaGuard)return {true,a.target};
   if(i>=unsigned(enemies))return {true,0};return {true,w.actors[enemyIndices[i]].id};
  };
  auto cell=[&](int x,int y){return retailCellOffer(x,y,lastHouse);};
  auto evaluate=[&](uint32_t id)->targetselection::retail::Evaluation{
   const int n=combatActorIndex(id);if(n<0)return {targetselection::retail::Threat::Unknown,0};
   if(seenStamp[n]==probeGeneration)return {targetselection::retail::Threat::Rejected,0};
   seenStamp[n]=probeGeneration;
   const auto&t=w.actors[n];uint32_t q=worldByID(id);
   if(!q||q!=t.sourcePointer)return {targetselection::retail::Threat::Unknown,0};
   const bool sensed=(t.flags&planner::Cloaked)&&detectedByHouseSensor(q,lastHouse);
   if((t.flags&planner::Cloaked)&&!sensed&&!asw)return {targetselection::retail::Threat::Rejected,0};
   if(++queries>planner::MaxCombatProbes)return {targetselection::retail::Threat::Unknown,0};
   auto probe=probeCombatPair(p,q,a,t,padding,&batch,n,rawOnly,true);
   if(probe.flags&4)return {targetselection::retail::Threat::Unknown,0};
   if(!(probe.flags&planner::RetailCandidate))return {targetselection::retail::Threat::Rejected,0};
   if(source==RetailProbeAttack)probe.flags|=planner::InAcquisitionRange;
   if(source==RetailProbeGuard){
    if(!(probe.flags&planner::InWeaponRange))return {targetselection::retail::Threat::Rejected,0};
    probe.flags|=planner::InNativeArea|planner::InAcquisitionRange;
   }
   if(source==RetailProbeAreaGuard){
    if(id!=a.target||!(probe.flags&planner::InWeaponRange))return {targetselection::retail::Threat::Rejected,0};
    bool areaKnown=false;const bool area=retailNativeArea(p,q,a,source,areaKnown);
    if(!areaKnown)return {targetselection::retail::Threat::Unknown,0};
    if(!area)return {targetselection::retail::Threat::Rejected,0};
    probe.flags|=planner::InNativeArea|planner::InAcquisitionRange;
   }
   if(source==RetailProbeAdvancedMove&&!(probe.flags&planner::InAcquisitionRange))
    return {targetselection::retail::Threat::Rejected,0};
   probeByActor[n]=probe;probeStamp[n]=probeGeneration;
   // Only AdvancedAttackMove may use the configured custom priority.
   // All persistent panel stances keep the original retail threat score.
   if(source==RetailProbeAdvancedMove&&sh->advancedPriority==0){
    const double value=nativeorders::value(t.cost,t.veterancy,int(sh->veteranPercent),int(sh->elitePercent));
    const double scaled=value*100.0;
    if(!std::isfinite(scaled)||scaled<0||scaled>double(INT32_MAX))
     return {targetselection::retail::Threat::Unknown,0};
    return {targetselection::retail::Threat::Accepted,int32_t(std::llround(scaled))};
   }
   if(source==RetailProbeAdvancedMove&&sh->advancedPriority==1){
    const double scaled=double(probe.effectiveness)*1000000.0;
    if(!std::isfinite(scaled)||scaled<0||scaled>double(INT32_MAX))
     return {targetselection::retail::Threat::Unknown,0};
    return {targetselection::retail::Threat::Accepted,int32_t(std::llround(scaled))};
   }
   return {targetselection::retail::Threat::Accepted,probe.retailScore};
  };
  targetselection::retail::ScanResult scan{};
  if(!faulted)scan=targetselection::retail::scan(spec,air,flat,cell,evaluate);
  if(!scan.complete)faulted=true;
  if(!faulted&&scan.winner){
   const int winner=combatActorIndex(scan.winner);
   if(winner<0||probeStamp[winner]!=probeGeneration)faulted=true;
   else w.combat[w.combatCount++]=probeByActor[winner];
  }
  if(faulted){w.combatCount=first;if(idleThrottle)task.emptyScan.record(key,uint32_t(w.frame),false,delays);continue;}
  a.combatFirst=first;a.combatCount=w.combatCount-first;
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
 // Runtime's synchronous command lane already owns the game callback.
 // Only the legacy observation lane needs a sealed graph to discover IDs.
 // Keep native selectors outside the observation scope in both cases.
 const auto collect=[&]()->bool{
 Vec all{};if(!sampleRoster(0xA8EC78,all))return false;
 const auto directory=nativeRosterView(all);
 for(int n=0;n<all.count&&count<16384;++n){
  const uint32_t q=rosterPointer(directory,all,n);if(!q||!nativeEnemy(q,house)||
     get<uint32_t>(q+0x11C)||get<int>(q+0x220))continue;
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
 uint32_t p=worldByID(id);if(!p||!own(p,house))return false;
 planner::Actor source{};rawCombatInfo(p,typeOf(p,kind(p)),kind(p),source,true);
 for(int n=0;n<count;++n){
  const uint32_t q=worldByID(candidates[n].id);
  if(q!=candidates[n].pointer||!nativeEnemy(q,house)||get<uint32_t>(q+0x11C)||get<int>(q+0x220))continue;
  const int k=kind(q);if(k<0)continue;
  planner::Actor target{};rawCombatInfo(q,typeOf(q,k),k,target,false);
  auto probe=probeCombatPair(p,q,source,target,0);if(probe.flags&(planner::InWeaponRange|4))return true;
 }
 return false;
}
