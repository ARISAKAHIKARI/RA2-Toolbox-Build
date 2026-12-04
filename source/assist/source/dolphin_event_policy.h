#pragma once
#include "dolphin_pierce_policy.h"

// Scheme 1: native cell-target event and explicit task handoff. No executable
// patches, no Wave target/geometry writes, no speculative direct FireAt.
// Observations are supplied by the game-thread owner and are never inferred
// from elapsed time alone. In particular, a queued order is not an applied one.
namespace dolphinevent {
struct Identity{uint32_t pointer=0,id=0;};
inline bool same(Identity a,Identity b){return a.pointer==b.pointer&&a.id==b.id;}
inline bool valid(Identity a){return a.pointer>=0x10000&&a.id!=0;}
enum class Resume { Attack, Guard, AreaGuard, AttackMove };
struct Plan{
 Identity actor{},target{};
 uint32_t house=0,epoch=0,manual=0,cellPointer=0,cellID=0,previousCell=0;
 int submittedFrame=-1;
 Resume resume=Resume::Attack;
 uint32_t resumeTarget=0,resumeDestination=0;
 uint8_t resumeTargetTag=0,resumeDestinationTag=0;
 bool plannedPath=false;
};
inline bool validPlan(const Plan&p){
 return valid(p.actor)&&valid(p.target)&&!same(p.actor,p.target)&&p.house>=0x10000&&p.epoch&&
   p.cellPointer>=0x10000&&p.cellID&&p.cellID%1000<512&&p.cellID/1000<512&&p.submittedFrame>=0&&
   !p.plannedPath;
}
// Retail Techno +2EC CDTimer, duration +2F4. A paused timer cannot
// authorize early delivery. Negative/invalid values are not ready.
inline int rearmRemaining(int frame,int start,int duration){
 if(frame<0||start<0||start>frame||duration<0)return -1;
 const int64_t remaining=int64_t(duration)-(int64_t(frame)-start);
 return remaining>0?int(remaining):0;
}
constexpr int LeadFrames=3;
inline bool prepareWindow(int remaining,bool waveAbsent){
 return waveAbsent&&remaining>=0;
}
inline bool cellFireAdmitted(int error,int remaining){
 // Caller has verified absence of an active wave; REARM is not a
 // geometry rejection. Native execution still controls actual firing.
 return error==0||(error==3&&remaining>0);
}
enum class Receipt { Pending, Applied, Rejected, Unknown };
enum class Wave { Unknown, None, Matching, Foreign };
enum class Phase { Empty, CellQueued, AwaitWave, WaveActive, RestoreReady, RestoreQueued };
enum class Action { Wait, Reevaluate, RestoreIntent, StopCellAttack, Finish, Cancel };
struct Observation{
 Identity actor{};
 uint32_t house=0,epoch=0,manual=0,targetPointer=0;
 int frame=-1,rearm=-1;
 bool readable=false,sourceValid=false,targetValid=false,enabled=false,stillCellAttack=false;
 bool originalResumed=false,otherIntent=false;
 Receipt cellReceipt=Receipt::Unknown,restoreReceipt=Receipt::Unknown;
 Wave wave=Wave::Unknown;
};
class Task{
 Plan plan_{};
 Phase phase_=Phase::Empty;
 int appliedFrame_=-1,lastFrame_=-1,readySince_=-1;
 // A failed/blocked shot can be released only after observing an applied
 // cell attack and a readable null Wave link. Never use a timeout as proof
 // that a queued native event disappeared.
 static constexpr int NoWaveFrames=90;
public:
 const Plan&plan()const{return plan_;}
 Phase phase()const{return phase_;}
 bool active()const{return phase_!=Phase::Empty;}
 void clear(){plan_={};phase_=Phase::Empty;appliedFrame_=lastFrame_=readySince_=-1;}
 bool queued(const Plan&p){
  if(active()||!validPlan(p))return false;
  plan_=p;phase_=Phase::CellQueued;lastFrame_=p.submittedFrame;return true;
 }
 bool retarget(uint32_t cell,uint32_t cellID,int frame){
  if(!active()||!cell||!cellID||cell==plan_.cellPointer||frame<lastFrame_)return false;
  plan_.previousCell=plan_.cellPointer;plan_.cellPointer=cell;plan_.cellID=cellID;plan_.submittedFrame=frame;
  phase_=Phase::CellQueued;appliedFrame_=readySince_=-1;lastFrame_=frame;return true;
 }
 void release(){if(active())phase_=Phase::RestoreReady;}
 void restoreQueued(){if(phase_==Phase::RestoreReady)phase_=Phase::RestoreQueued;}
 Action observe(const Observation&o){
  if(!active())return Action::Finish;
  if(o.epoch!=plan_.epoch||o.house!=plan_.house||o.manual!=plan_.manual){
   clear();return Action::Cancel;
  }
  if(!o.readable)return Action::Wait;
  if(!o.sourceValid||!same(o.actor,plan_.actor)||o.frame<lastFrame_||o.otherIntent){
   clear();return Action::Cancel;
  }
  lastFrame_=o.frame;
  if(phase_==Phase::RestoreQueued){
   if(o.originalResumed||o.restoreReceipt==Receipt::Applied){clear();return Action::Finish;}
   if(o.restoreReceipt==Receipt::Rejected){
    if(o.stillCellAttack&&o.wave==Wave::None)phase_=Phase::RestoreReady;
    else{clear();return Action::Cancel;}
   }else return Action::Wait;
  }
  if(phase_==Phase::CellQueued){
   if(o.cellReceipt==Receipt::Rejected){clear();return Action::Finish;}
   if(!o.stillCellAttack||o.targetPointer!=plan_.cellPointer)return Action::Wait;
   // Live exact target identity proves actual cell ownership. A receipt alone
   // cannot prove it; no new order while delivery is still pending.
   if(o.cellReceipt!=Receipt::Applied)return Action::Wait;
   phase_=Phase::AwaitWave;appliedFrame_=o.frame;plan_.previousCell=0;
  }
  if(!o.stillCellAttack||o.targetPointer!=plan_.cellPointer){
   clear();return o.originalResumed?Action::Finish:Action::Cancel;
  }
  if(o.wave==Wave::Unknown)return Action::Wait;
  if(o.wave==Wave::Foreign){clear();return Action::Cancel;}
  if(o.wave==Wave::Matching){phase_=Phase::WaveActive;readySince_=-1;return Action::Wait;}
  if(!o.enabled||!o.targetValid)phase_=Phase::RestoreReady;
  if(phase_!=Phase::RestoreReady){
   if(phase_==Phase::WaveActive){phase_=Phase::AwaitWave;readySince_=-1;}
   if(o.rearm==0){if(readySince_<0)readySince_=o.frame;}
   else readySince_=-1;
   // Only count time actually ready to fire, not a long weapon cooldown.
   if(readySince_>=0&&o.frame-readySince_>=NoWaveFrames)phase_=Phase::RestoreReady;
   else return Action::Reevaluate;
  }
  // Dead original object: stop our own retained cell attack; never acquire a
  // replacement target here. Original autonomous AI owns subsequent search.
  return o.targetValid?Action::RestoreIntent:Action::StopCellAttack;
 }
};
}
