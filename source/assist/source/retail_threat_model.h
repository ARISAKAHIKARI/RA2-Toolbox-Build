#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
namespace assist::targetselection::retail {
enum class Threat:uint8_t { Unknown,Rejected,Accepted };
// Pure reference model for hostile combat acquisition, not a native call.
// Capture adapters must supply facts from the same world generation.
// Unknown evidence never becomes an accepted candidate.
enum class Gate:uint8_t { Unknown,Fail,Pass };
enum class Check:uint8_t {
 WeaponSelected,FireLegalWithoutRange,PassiveVerses,LandTarget,Live,
 CloakSensor,Playfield,NoThreatMission,Height,Transport,MovementZone,
 Enemy,HarvesterTruce,ScanRange,Discovery,VisibleBuilding,ClassMask,
 LegalTarget,PassiveHouse,Insignificant,Train,Disguise,Mask,HumanBuilding,
 BridgeLayer,Count
};
struct Gates {
 std::array<Gate,static_cast<unsigned>(Check::Count)> facts{};
 constexpr void set(Check c,Gate g){facts[static_cast<unsigned>(c)]=g;}
 constexpr Gate get(Check c)const{return facts[static_cast<unsigned>(c)];}
};
// Callers explicitly mark an inapplicable native conditional gate Pass.
// A known rejection dominates an unknown observation. No fabricated defaults.
constexpr Threat eligibility(const Gates& gates){
 bool missing=false;
 for(auto g:gates.facts){
  if(g==Gate::Fail)return Threat::Rejected;
  if(g==Gate::Unknown)missing=true;
 }
 return missing?Threat::Unknown:Threat::Accepted;
}
constexpr Gate booleanGate(bool observed,bool pass){
 return !observed?Gate::Unknown:(pass?Gate::Pass:Gate::Fail);
}
// Disguise is an acquisition fact, separate from weapon compatibility and
// numeric threat ranking. It does not change explicit player orders.
constexpr Gate disguiseGate(Gate disguised,Gate nativeDetector,bool includeDisguised){
 // A confirmed detector, an undisguised candidate or the explicit option
 // makes the other disguise facts irrelevant. Otherwise missing is unknown.
 if(includeDisguised||nativeDetector==Gate::Pass||disguised==Gate::Fail)return Gate::Pass;
 if(disguised==Gate::Pass&&nativeDetector==Gate::Fail)return Gate::Fail;
 return Gate::Unknown;
}
constexpr Gate disguiseGate(bool disguised,bool nativeDetector,bool includeDisguised){
 return disguiseGate(booleanGate(true,disguised),booleanGate(true,nativeDetector),includeDisguised);
}
constexpr Gate passiveVerses(bool observed,double verses){
 return booleanGate(observed,verses>0.02);
}
// Human combat scanner, no team/engineer exception. Vehicle-like buildings
// (1x1 undeployable) bypass this particular gate. Other candidates do not
// need an armed flag or ThreatPosed to pass it.
constexpr Gate humanBuildingGate(bool applicable,bool building,bool vehicleLike,
 Gate armed,Gate nonzeroThreatPosed){
 if(!applicable||!building||vehicleLike)return Gate::Pass;
 if(armed==Gate::Fail||nonzeroThreatPosed==Gate::Fail)return Gate::Fail;
 if(armed==Gate::Unknown||nonzeroThreatPosed==Gate::Unknown)return Gate::Unknown;
 return Gate::Pass;
}
enum class Vhp:uint8_t { None,Normal,Strong };
enum class Reference:uint8_t { Object,ExplicitCoordinate };
struct Coefficients {
 double myEffectiveness=0,targetEffectiveness=0,specialThreat=0,strength=0,distance=0;
};
struct ScoreFacts {
 bool complete=false; // coefficient source and every applicable term observed
 bool targetWeapon=false,targetAttackingSource=false,sourceWeapon=false,currentEnemyHouse=false;
 bool removeUnattackedTargetBPenalty=false;
 double targetVerses=0,sourceVerses=0,targetSpecialThreat=0,enemyHouseBonus=0,healthRatio=0;
 int32_t distanceLeptons=0,weaponRangeLeptons=0,guardRangeLeptons=0;
 Reference reference=Reference::Object;
 Vhp vhp=Vhp::None;int32_t estimatedHealth=0,strength=0;
 // Nonstandard quarry, all-to-hunt and suppression modifiers are not
 // implemented here. The adapter must establish that they are inapplicable.
 bool standardCombatModifiers=false;
};
struct Evaluation {Threat threat=Threat::Unknown;int32_t score=0;bool deprioritized=false;};
constexpr int32_t MinimumAcceptedScore=1;
constexpr Evaluation mindControlPriority(Evaluation e,bool enabled,bool temporaryEnemyControl){
 if(enabled&&temporaryEnemyControl&&e.threat==Threat::Accepted&&e.score>0){e.score=MinimumAcceptedScore;e.deprioritized=true;}
 return e;
}
inline Evaluation evaluate(const Gates& gates,const Coefficients& c,const ScoreFacts& f){
 const auto e=eligibility(gates);
 if(e!=Threat::Accepted)return {e,0};
 if(!f.complete||!f.standardCombatModifiers||f.distanceLeptons<0)return {};
 if(f.vhp==Vhp::Strong&&f.estimatedHealth<=0)return {Threat::Rejected,0};
 const double terms[]={c.myEffectiveness,c.targetEffectiveness,c.specialThreat,c.strength,c.distance,
  f.targetVerses,f.sourceVerses,f.targetSpecialThreat,f.enemyHouseBonus,f.healthRatio};
 for(double n:terms)if(!std::isfinite(n))return {};
 // Mirror the observed term order and ordinary double arithmetic. Exact
 // x87 exceptional/overflow behavior is explicitly outside this first model.
 double score=f.targetWeapon?c.targetEffectiveness*f.targetVerses:0.0;
 if(f.targetWeapon&&f.targetAttackingSource)score=-score;
 else if(f.targetWeapon&&f.removeUnattackedTargetBPenalty&&score<0.0)score=0.0;
 score+=c.specialThreat*f.targetSpecialThreat;
 if(f.currentEnemyHouse)score+=f.enemyHouseBonus;
 if(f.sourceWeapon)score+=c.myEffectiveness*f.sourceVerses;
 score+=c.strength*f.healthRatio;
 const int64_t distance=f.reference==Reference::Object?f.distanceLeptons/256:f.distanceLeptons;
 const int64_t range=(f.sourceWeapon?f.weaponRangeLeptons:f.guardRangeLeptons)/256;
 const int64_t beyond=distance>range?distance-range:0;
 score+=c.distance*double(beyond);score+=100000.0;
 if(!std::isfinite(score)||score<double(INT32_MIN)||score>double(INT32_MAX))return {};
 int64_t n=static_cast<int32_t>(score);
 if(f.vhp==Vhp::Normal){
  if(f.estimatedHealth<=0)n/=2;
  else if(f.estimatedHealth<=f.strength/2)n*=2;
 }
 if(n<INT32_MIN||n>INT32_MAX)return {};
 if(n==0)return {Threat::Rejected,0};
 return {Threat::Accepted,n<0?1:static_cast<int32_t>(n)};
}
}
