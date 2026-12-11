#pragma once
#include <stdint.h>
namespace assist::targetselection {
// This policy is a contract for the native acquisition adapter. It does not
// infer threat from cost, armament, or ThreatPosed, and does not call the game.
enum class Source:uint8_t { ManualObject,ManualGround,Guard,AreaGuard,Attack,NativeAttackMove,AdvancedAttackMove };
enum class Threat:uint8_t { Unknown,Rejected,Accepted };
enum class Ranking:uint8_t { ExplicitTarget,Native,Custom };
enum class Range:uint8_t { Explicit,Weapon,NativeArea,Search,Route };
struct Policy {Ranking ranking;Range range;bool threatRequired;bool mayPursue;};
constexpr Policy policy(Source source){
 switch(source){
 case Source::ManualObject:case Source::ManualGround:return {Ranking::ExplicitTarget,Range::Explicit,false,true};
 case Source::Guard:return {Ranking::Native,Range::Weapon,true,false};
 case Source::AreaGuard:return {Ranking::Native,Range::NativeArea,true,true};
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
constexpr bool canRank(Source source,bool nativeWinner,Threat threat){
 const auto p=policy(source);
 if(p.ranking==Ranking::ExplicitTarget)return true;
 if(threat!=Threat::Accepted)return false;
 return p.ranking==Ranking::Custom||nativeWinner;
}
}
