#pragma once
#include "retail_threat_scan.h"
#include "combat_retarget_policy.h"
namespace assist::targetselection {
// A common selection boundary for all automatic sources. Evidence must be
// captured from one world generation, including the ordered cell/air/flat
// offerings. No selector owns a weapon command or performs a game read.
struct CandidateEvidence {
 bool complete=false,legal=false,inWeaponRange=false,inNativeArea=false,inRoute=false;
 retail::Evaluation threat{};
 CandidateRank rank{};
};
struct Selection {
 bool complete=false;uint32_t winner=0;int32_t retailScore=0;
 PriorityId priority=PriorityId::Native;
 bool earlyStop=false;unsigned evaluated=0;
};
// Runtime uses this entry point: traversal and early returns are independent
// of the comparator. Native ranking retains retail integer score; custom
// ranking uses the existing full-precision value/effectiveness comparator.
template<class Air,class Flat,class Cell,class Evidence>
Selection selectOrderedAutomatic(Source source,uint32_t requested,const retail::ScanSpec& spec,
 Air air,Flat flat,Cell cell,Evidence evidence){
 Selection out;out.priority=priorityFor(source,requested);
 if(!policy(source).threatRequired)return out;
 auto checked=[&](uint32_t id,const CandidateEvidence& c)->retail::Evaluation{
  if(c.complete&&!c.legal)return {retail::Threat::Rejected,0};
  if(c.threat.threat==retail::Threat::Rejected)return c.threat;
  if(!c.complete||c.threat.threat==retail::Threat::Unknown||c.rank.id!=id)return {};
  if(!admitted(source,c.legal,Threat::Accepted,c.inWeaponRange,c.inNativeArea,c.inRoute))
   return {retail::Threat::Rejected,0};
  return c.threat;
 };
 CandidateRank best{};
 const bool custom=customPriority(out.priority);
 const auto r=retail::scanOrdered(spec,air,flat,cell,[&](uint32_t id){
  auto c=evidence(id);const auto e=checked(id,c);
  if(e.threat==retail::Threat::Rejected)return true;
  if(e.threat==retail::Threat::Unknown)return false;
  if(custom&&!std::isfinite(primaryScore(out.priority,c.rank)))return false;
  // In-range is derived from the common gate, not from strategy input.
  c.rank.inRange=c.inWeaponRange;
  if(custom?(!out.winner||preferCustom(out.priority,c.rank,best)):
     retail::retailReplaceWinner(e.score,out.retailScore)){
   best=c.rank;out.winner=id;out.retailScore=e.score;
  }
  return true;
 },[&]{return out.winner!=0;});
 out.complete=r.complete;out.earlyStop=r.earlyStop;out.evaluated=r.evaluated;
 if(!out.complete)out.winner=0;
 return out;
}
// Explicit roster adapter retained for callers/fixtures which already own
// a complete ordered custom roster. Production must not invent this roster.
template<class Air,class Flat,class Cell,class Custom,class Evidence>
Selection selectAutomatic(Source source,uint32_t requested,const retail::ScanSpec& spec,
 unsigned customCount,Air air,Flat flat,Cell cell,Custom custom,Evidence evidence){
 if(!customPriority(priorityFor(source,requested)))
  return selectOrderedAutomatic(source,requested,spec,air,flat,cell,evidence);
 retail::ScanSpec roster{};roster.flat=true;roster.flatCount=customCount;
 return selectOrderedAutomatic(source,requested,roster,air,custom,cell,evidence);
}
constexpr bool canApplySelection(const Selection& s,Ownership owner,uint32_t current,
 bool liveLegal,Threat liveThreat,bool commitmentActive){
 return canRetarget(owner,s.complete,current,s.winner,liveThreat,liveLegal,commitmentActive);
}
}
