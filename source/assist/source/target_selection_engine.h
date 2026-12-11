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
template<class Air,class Flat,class Cell,class Custom,class Evidence>
Selection selectAutomatic(Source source,uint32_t requested,const retail::ScanSpec& spec,
 unsigned customCount,Air air,Flat flat,Cell cell,Custom custom,Evidence evidence){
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
 if(!customPriority(out.priority)){
  auto r=retail::scan(spec,air,flat,cell,[&](uint32_t id){return checked(id,evidence(id));});
  out.complete=r.complete;out.winner=retail::executableWinner(r);
  out.retailScore=r.score;out.earlyStop=r.earlyStop;out.evaluated=r.evaluated;
  return out;
 }
 if(customCount>16384)return out;
 out.complete=true;
 CandidateRank best{};
 for(unsigned n=0;n<customCount;++n){
  auto offer=custom(n);
  if(!offer.known){out.complete=false;continue;}
  if(!offer.id)continue;
  ++out.evaluated;
  auto c=evidence(offer.id);auto e=checked(offer.id,c);
  if(e.threat==retail::Threat::Rejected)continue;
  if(e.threat==retail::Threat::Unknown||!std::isfinite(c.rank.value)||!std::isfinite(c.rank.effectiveness)){
   out.complete=false;continue;
  }
  // In-range is derived from the common gate, not from strategy input.
  c.rank.inRange=c.inWeaponRange;
  if(!out.winner||preferCustom(out.priority,c.rank,best)){
   best=c.rank;out.winner=offer.id;out.retailScore=e.score;
  }
 }
 if(!out.complete)out.winner=0;
 return out;
}
constexpr bool canApplySelection(const Selection& s,Ownership owner,uint32_t current,
 bool liveLegal,Threat liveThreat,bool commitmentActive){
 return canRetarget(owner,s.complete,current,s.winner,liveThreat,liveLegal,commitmentActive);
}
}
