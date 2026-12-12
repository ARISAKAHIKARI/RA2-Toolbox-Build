#pragma once
#include <stdint.h>
namespace assist::targetselection {
// Packed in Shared.advancedPriority bits 31..26; lower bits remain the stable ranking ID.
constexpr uint32_t RemoveUnattackedTargetBPenaltyFlag=0x80000000u;
constexpr uint32_t DisableEarlyStopFlag=0x40000000u;
constexpr uint32_t TargetDisguisedUnitsFlag=0x08000000u;
constexpr uint32_t DeprioritizeMindControlledFlag=0x04000000u;
constexpr uint32_t CommonScanOptions=RemoveUnattackedTargetBPenaltyFlag|DisableEarlyStopFlag|TargetDisguisedUnitsFlag|DeprioritizeMindControlledFlag;
constexpr uint32_t MovingAcquisitionFlag=0x20000000u,ExpandMovingAcquisitionFlag=0x10000000u;
constexpr uint32_t AcquisitionOptions=CommonScanOptions|MovingAcquisitionFlag|ExpandMovingAcquisitionFlag;
constexpr bool movingAcquisitionEnabled(uint32_t options){return (options&MovingAcquisitionFlag)!=0;}
constexpr bool expandedMovingAcquisitionEnabled(uint32_t options){
 return movingAcquisitionEnabled(options)&&(options&ExpandMovingAcquisitionFlag)!=0;
}
constexpr bool disableEarlyStop(uint32_t options){return (options&DisableEarlyStopFlag)!=0;}
// This preference changes only the toolbox's automatic disguise gate.
// Session admission and native command delivery have their own checks.
constexpr bool targetDisguisedUnitsEnabled(uint32_t options){
 return (options&TargetDisguisedUnitsFlag)!=0;
}
constexpr bool deprioritizeMindControlledEnabled(uint32_t options){return (options&DeprioritizeMindControlledFlag)!=0;}
constexpr uint32_t packScanOptions(uint32_t priority,bool removeB,bool fullScan,bool moving=false,bool expand=false,bool includeDisguised=false,bool deprioritizeMindControlled=false){
 return (priority&~AcquisitionOptions)|(removeB?RemoveUnattackedTargetBPenaltyFlag:0u)|(fullScan?DisableEarlyStopFlag:0u)|
  (moving?MovingAcquisitionFlag:0u)|(moving&&expand?ExpandMovingAcquisitionFlag:0u)|(includeDisguised?TargetDisguisedUnitsFlag:0u)|(deprioritizeMindControlled?DeprioritizeMindControlledFlag:0u);
}
// Saved child preference is not effective unless its independent master is on.
struct MovingAcquisitionOptions {
 bool enabled=false,expandUnits=false;
 constexpr bool effectiveExpansion()const{return enabled&&expandUnits;}
 constexpr bool permits(bool nativeOpportunityFire,bool harmless)const{
  return enabled&&!harmless&&(nativeOpportunityFire||effectiveExpansion());
 }
};
// This option changes only the negative B term; it never grants custom ranking to native stances.
constexpr bool removeUnattackedTargetBPenalty(uint32_t options){
 return (options&RemoveUnattackedTargetBPenaltyFlag)!=0;
}
// This policy is a contract for the native acquisition adapter. It does not
// infer threat from cost, armament, or ThreatPosed, and does not call the game.
enum class Source:uint8_t { ManualObject,ManualGround,Guard,AreaGuard,Attack,NativeAttackMove,AdvancedAttackMove,OpportunityMove };
// Runtime intent provenance is the authority for ranking mode. A direct
// enhanced Move/Attack task is AdvancedAttackMove; only persistent panel
// stances may resolve to Attack/Guard/AreaGuard. Never infer this from the
// current native mission, which may be stale while an order is in flight.
constexpr Source sourceForIntent(bool global,bool guard,bool areaGuard,bool explicitAdvanced=true){
 if(!global)return explicitAdvanced?Source::AdvancedAttackMove:Source::NativeAttackMove;
 if(areaGuard)return Source::AreaGuard;
 if(guard)return Source::Guard;
 return Source::Attack;
}
enum class Threat:uint8_t { Unknown,Rejected,Accepted };
enum class Ranking:uint8_t { ExplicitTarget,Native,Custom };
// Stable IDs, independent of enum ordering and task-source permissions.
// 0/1 retain the existing advanced targetPriority configuration values.
// Native is a separate explicit selection, not a custom numeric score.
enum class PriorityId:uint32_t { Value=0,Effectiveness=1,Native=2 };
constexpr PriorityId priorityFor(Source source,uint32_t requested){
 requested&=~AcquisitionOptions;
 const auto ranking=source==Source::AdvancedAttackMove;
 if(!ranking)return PriorityId::Native;
 switch(requested){
 case uint32_t(PriorityId::Value):return PriorityId::Value;
 case uint32_t(PriorityId::Effectiveness):return PriorityId::Effectiveness;
 case uint32_t(PriorityId::Native):return PriorityId::Native;
 default:return PriorityId::Native; // unknown persisted ID must not grant custom selection
 }
}
constexpr bool customPriority(PriorityId id){return id==PriorityId::Value||id==PriorityId::Effectiveness;}
enum class Range:uint8_t { Explicit,Weapon,NativeArea,Search,Route };
struct Policy {Ranking ranking;Range range;bool threatRequired;bool mayPursue;};
constexpr Policy policy(Source source){
 switch(source){
 case Source::ManualObject:case Source::ManualGround:return {Ranking::ExplicitTarget,Range::Explicit,false,true};
 case Source::OpportunityMove:case Source::Guard:return {Ranking::Native,Range::Weapon,true,false};
 case Source::AreaGuard:return {Ranking::Native,Range::NativeArea,true,false};
 case Source::Attack:return {Ranking::Native,Range::Search,true,true};
 case Source::NativeAttackMove:return {Ranking::Native,Range::Route,true,true};
 case Source::AdvancedAttackMove:return {Ranking::Custom,Range::Route,true,true};
 }
 return {Ranking::Native,Range::Weapon,true,false};
}
constexpr bool admitted(Source source,bool legal,Threat threat,bool inWeaponRange,bool inNativeArea,bool inRoute){
 if(!legal)return false;
 const auto p=policy(source);
 if(p.threatRequired&&threat!=Threat::Accepted)return false;
 switch(p.range){
 case Range::Weapon:return inWeaponRange;
 case Range::NativeArea:return inNativeArea;
 case Range::Route:return inRoute;
 default:return true;
 }
}
// A verified native winner is stronger than a replicated numeric score:
// ties, ring order and early termination are part of native selection.
constexpr bool canRank(Source source,bool nativeWinner,Threat threat,PriorityId requested=PriorityId::Value){
 const auto p=policy(source);
 if(p.ranking==Ranking::ExplicitTarget)return true;
 if(threat!=Threat::Accepted)return false;
 return (p.ranking==Ranking::Custom&&customPriority(priorityFor(source,uint32_t(requested))))||nativeWinner;
}
// A pure comparison contract for existing custom priorities. This is not a
// native threat score and must only consume already-admitted candidates.
struct CandidateRank {
 bool inRange; double value,effectiveness; bool current; int64_t distance; uint32_t id; bool deprioritized=false;
};
constexpr double primaryScore(PriorityId id,const CandidateRank& c){
 return id==PriorityId::Effectiveness?c.effectiveness:c.value;
}
constexpr bool preferCustom(PriorityId id,const CandidateRank& candidate,const CandidateRank& incumbent){
 if(!customPriority(id))return false;
 if(candidate.inRange!=incumbent.inRange)return candidate.inRange;
 if(candidate.deprioritized!=incumbent.deprioritized)return !candidate.deprioritized;
 if(candidate.deprioritized)return false; // equal lowest priority in the same range class
 // Native Greatest_Threat replaces only on a strictly greater score.
 // The ordered scan therefore owns ties; do not add cost/current/distance/ID
 // tie-breakers that reorder equal candidates.
 return primaryScore(id,candidate)>primaryScore(id,incumbent);
}
// Retail ring semantics for deterministic fixtures/reference adapters.
// Native engine selection remains authoritative in native ranking mode.
template<class Visit> constexpr void visitRetailRing(int cx,int cy,int ring,Visit visit){
 if(ring<0)return;
 for(int d=-ring;d<=ring;++d){visit(cx+d,cy-ring);visit(cx+d,cy+ring);}
 for(int e=1-ring;e<ring;++e){visit(cx-ring,cy+e);visit(cx+ring,cy+e);}
}
constexpr bool retailEarlyStop(int ring,int scanBound,bool hasWinner,bool disabledByRules=false){
 return !disabledByRules&&hasWinner&&scanBound>0&&(ring==scanBound/4||ring==scanBound/2);
}
constexpr bool retailReplaceWinner(int candidate,int incumbent){
 return candidate>0&&candidate>incumbent;
}
}
