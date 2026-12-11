#pragma once
// Ordinary-Move acquisition shares the native ordered scanner and normal
// EventClass gateway. Opt-in for any session supported by the normal event gateway.
// No unit memory writes, target-only hooks, or alternate event transport.
#include "moving_acquisition_state.h"
static std::unordered_map<uint32_t,movingacquisition::State> movingAcquisitionStates;
static uint32_t movingAcquisitionMatch=0;
static int movingPrunedFrame=-1;
static bool movingScannedActors[planner::MaxActors]{};
// Selected unit only, bounded telemetry shared with the existing receipt
// log. Each reason is reported on change, or after a short repeat interval.
static void movingTrace(uint32_t p,uint8_t stage,unsigned detail,uint32_t target){
 if(!p||!get<bool>(p+0x83))return;
 const uint32_t id=get<uint32_t>(p+0x10);const int frame=get<int>(0xA8ED84);
 if(!id||frame<0)return;
 struct Previous {uint32_t match=0,id=0,detail=0,target=0;int frame=-1;uint8_t stage=0;};
 static Previous prev[256]{};static uint32_t budgetMatch=0;static int budgetFrame=-1,budget=0;
 if(budgetMatch!=match||budgetFrame!=frame){budgetMatch=match;budgetFrame=frame;budget=4;}
 if(!budget)return;
 auto&old=prev[(id*2654435761u+stage)&255u];
 if(old.match==match&&old.id==id&&old.stage==stage&&old.detail==detail&&old.target==target&&frame>=old.frame&&frame-old.frame<90)return;
 old={match,id,detail,target,frame,stage};--budget;
 gateway::Receipt receipt{};receipt.serial=missionObserver.allocateSerial();receipt.match=match;
 receipt.unit=id;receipt.target=target;receipt.phase=gateway::Phase::Idle;
 receipt.queuedAt=uint32_t(frame);receipt.observedAt=detail;recordReceipt(receipt);
 auto&entry=snap.recentReceipts[(snap.receiptWrite-1)%RecentReceiptCapacity];entry.flags=stage;
 entry.phase=uint8_t(std::clamp(get<int>(p+0xAC),-1,254)+1);entry.owner=uint8_t(std::clamp(get<int>(p+0xB4),-1,254)+1);
}
static void resetMovingAcquisition(){
 movingAcquisitionStates.clear();movingAcquisitionMatch=0;movingPrunedFrame=-1;movingProbeTrace=nullptr;
}
static bool movingAcquisitionRequested(){
 return sh&&targetselection::movingAcquisitionEnabled(uint32_t(sh->advancedPriority));
}
static void maintainMovingAcquisition(int frame){
 movingProbeTrace=movingAcquisitionRequested()?movingTrace:nullptr;
 if(!movingAcquisitionRequested()||movingAcquisitionMatch!=match){
  movingAcquisitionStates.clear();movingAcquisitionMatch=match;movingPrunedFrame=-1;return;
 }
 // Do not interpret an incomplete roster as an empty world. Reclaim dead,
 // converted, replaced and long-inactive entries on a bounded cadence.
 if(!commandRosterReady()||(movingPrunedFrame>=0&&frame>=movingPrunedFrame&&frame-movingPrunedFrame<30))return;
 movingPrunedFrame=frame;
 for(auto it=movingAcquisitionStates.begin();it!=movingAcquisitionStates.end();){
  const auto&o=it->second.observed;
  if(it->second.expired(frame)||worldObjects.byId(it->first)!=o.pointer)it=movingAcquisitionStates.erase(it);
  else ++it;
 }
}
static bool movingAcquisitionActive(){
 return movingAcquisitionRequested()&&runtimeDirectActions&&!sampleReadDepth&&
  sh->computeApplied==compute::All&&!sh->plannerTracking&&commandRosterReady()&&!snap.chat&&
  eventdelivery::mayQueue(get<int>(0xA8B238))&&simulationReady();
}
static bool movingCellToken(uint32_t pointer,uint32_t&token){
 int16_t x=0,y=0;
 if(!pointer||!read(pointer+0x24,&x,2)||!read(pointer+0x26,&y,2)||
    x<=0||y<=0||x>=512||y>=512||readMapCell(x,y)!=pointer)return false;
 token=uint32_t(y)*1000u+uint32_t(x);return true;
}
static bool movingReadObservation(uint32_t p,uint32_t type,int k,uint32_t house,movingacquisition::Observation&out,bool observingReceipt=false,bool trace=false){
 const auto reject=[&](uint8_t stage,unsigned detail=0){if(trace)movingTrace(p,stage,detail,out.targetID);return false;};
 if(k!=2||!p||!type||!own(p,house))return reject(movingacquisition::ActorBlocked,1);
 uint8_t onMap=0,limbo=0,disabled=0;uint32_t carrier=0,controller=0,actualType=0;
 if(!read(p+0x74,&onMap,1)||!onMap||!read(p+0x81,&limbo,1)||limbo||
    !read(p+0x1C8,&disabled,1)||disabled||!read(p+0x11C,&carrier,4)||carrier||
    !read(p+0x2B0,&controller,4)||controller||!read(p+0x6C4,&actualType,4)||actualType!=type)return reject(movingacquisition::ActorBlocked,2);
 uint8_t mobile=0,opportunity=0,passiveAcquire=0,turret=0,balloon=0,miner=0,chronoMiner=0;
 if(!read(type+0x6AE,&mobile,1)||!read(type+0x6AF,&opportunity,1)||!read(type+0xD99,&passiveAcquire,1)||
    !read(type+0xCA1,&turret,1)||!read(type+0xD6A,&balloon,1)||
    !read(type+0xE0E,&miner,1)||!read(type+0xE0F,&chronoMiner,1))return reject(movingacquisition::TypeBlocked,0x80000000u);
 const uint32_t id=rawObjectID(p);
 if(!id||worldObjects.byId(id)!=p)return false;
 const int saved=unitStanceOverrides.mode({p,id},house,match);
 const uint32_t options=uint32_t(sh->advancedPriority);
 const targetselection::MovingAcquisitionOptions policy{targetselection::movingAcquisitionEnabled(options),
  targetselection::expandedMovingAcquisitionEnabled(options)};
 if(!mobile||!passiveAcquire||!turret||balloon||!policy.permits(opportunity!=0,saved==unitmodes::HarmlessStance)||miner||chronoMiner){
  const unsigned detail=(mobile?1u:0u)|(opportunity?2u:0u)|(passiveAcquire?4u:0u)|(turret?8u:0u)|
   (balloon?16u:0u)|(miner||chronoMiner?32u:0u)|(policy.effectiveExpansion()?64u:0u)|(saved==unitmodes::HarmlessStance?128u:0u);
  return reject(movingacquisition::TypeBlocked,detail);
 }
 int mission=-1,queued=-1,retained=-1,queueCount=-1,listCount=-1;
 uint32_t destination=0,aux=0,archive=0,suspended=0,suspendedNav=0,megaDest=0,megaTarget=0,team=0,slave=0;
 uint8_t passive=0,forced=0;
 if(!read(p+0xAC,&mission,4)||!read(p+0xB4,&queued,4)||mission!=2||
    (queued!=-1&&!(observingReceipt&&queued==2)))return reject(movingacquisition::RouteBlocked,1);
 if(!read(p+0x5C4,&retained,4)||retained==29||
    !read(p+0x5C8,&megaDest,4)||megaDest||!read(p+0x5CC,&megaTarget,4)||megaTarget)
  return reject(movingacquisition::RouteBlocked,2);
 if(!read(p+0x598,&queueCount,4)||queueCount||!read(p+0x5BC,&listCount,4)||listCount||nativePlannedPath(p))
  return reject(movingacquisition::RouteBlocked,3);
 if(!read(p+0x218,&archive,4)||archive||!read(p+0x2B8,&suspended,4)||suspended||
    !read(p+0x5A8,&suspendedNav,4)||suspendedNav||
    !read(p+0x5D4,&team,4)||team||!read(p+0x2DC,&slave,4)||slave||
    !read(p+0x1F8,&forced,1)||forced)return reject(movingacquisition::RouteBlocked,4);
 if(!read(p+0x5A4,&destination,4)||!read(p+0x5A0,&aux,4)||
    !read(p+0x2B4,&out.target,4)||!read(p+0x50C,&passive,1))return reject(movingacquisition::RouteBlocked,5);
 out.queued=queued;
 out.pointer=p;out.id=id;out.type=type;out.destination=destination;out.aux=aux;out.passive=passive==1;
 if(!out.id||!manualVersions.trackable(out.id)||worldByID(out.id)!=p||
    stickyOwns(p)||formationOwns(out.id)||burstOwns(out.id)||dodgeOwns(out.id)||
    minerDefenseOwns(out.id)||loadLedger.ownsTask(out.id,p,[](uint32_t id){return manualVersions.get(id);}))return reject(movingacquisition::OwnedBlocked,1);
 const int order=orderIndex(p);
 if(order>=0){const auto&o=nativeOrders[order];
  if(!o.global||!o.panelAttack||!o.panelSuspended||o.attacking)return reject(movingacquisition::OwnedBlocked,2);
 }
 out.revision=manualVersions.get(out.id);
 if(!movingCellToken(destination,out.cell)||(aux&&!movingCellToken(aux,out.auxCell)))return reject(movingacquisition::RouteBlocked,6);
 if(out.target){out.targetID=rawObjectID(out.target);if(!out.targetID||worldByID(out.targetID)!=out.target)return reject(movingacquisition::RouteBlocked,7);}
 return true;
}
static bool movingCaptureEligible(uint32_t p,uint32_t type,int k,uint32_t house){
 // This callback is supplied only by an admitted Runtime planning lane.
 // Revalidate the master switch here; the full session gate is repeated
 // again on every actual submission rather than once for every roster unit.
 if(!movingAcquisitionRequested()||k!=2)return false;
 const uint32_t id=rawObjectID(p);
 if(!id)return false;
 if(movingAcquisitionMatch!=match){movingAcquisitionMatch=match;movingAcquisitionStates.clear();}
 auto existing=movingAcquisitionStates.find(id);
 int mission=-1;
 if(!read(p+0xAC,&mission,4)){
  if(existing!=movingAcquisitionStates.end())existing->second.unavailable();
  return false;
 }
 if(mission!=2){
  if(existing!=movingAcquisitionStates.end()&&(existing->second.pending||existing->second.ownedTarget))
   movingTrace(p,movingacquisition::RouteBlocked,1,existing->second.observed.targetID);
  if(existing!=movingAcquisitionStates.end()){
   if(existing->second.observed.pointer!=p||existing->second.observed.type!=type||
      existing->second.observed.revision!=manualVersions.get(id))movingAcquisitionStates.erase(existing);
   else existing->second.unavailable();
  }
  return false;
 }
 movingacquisition::Observation o{};
 // The native receiver may briefly queue Move before committing it.
 // Observe that phase for an already tracked submission, but never issue
 // another command while the queue is nonempty.
 const bool observingReceipt=existing!=movingAcquisitionStates.end()&&
  (existing->second.pending||existing->second.ownedTarget||existing->second.observed.queued==2);
 if(!movingReadObservation(p,type,k,house,o,observingReceipt,true)){
  // Keep pending receipt and established ownership across temporary failed
  // evidence. A successfully observed new route or UID invalidates it.
  if(existing!=movingAcquisitionStates.end())existing->second.unavailable();
  return false;
 }
 int frame=-1;if(!read(0xA8ED84,&frame,4)||frame<0){if(existing!=movingAcquisitionStates.end())existing->second.unavailable();return false;}
 auto it=movingAcquisitionStates.find(o.id);
 if(it==movingAcquisitionStates.end()){
  if(movingAcquisitionStates.size()>=planner::MaxActors)return false;
  it=movingAcquisitionStates.emplace(o.id,movingacquisition::State{}).first;
 }
 auto&state=it->second;
 const bool due=state.observe(o,uint32_t(sh->advancedPriority),frame);
 switch(state.transition){
  case movingacquisition::Transition::RouteEstablished:movingTrace(p,movingacquisition::RouteEstablished,o.cell,o.targetID);break;
  case movingacquisition::Transition::TargetSeen:movingTrace(p,movingacquisition::TargetSeen,o.cell,o.targetID);break;
  case movingacquisition::Transition::TargetLost:movingTrace(p,movingacquisition::TargetLost,o.cell,o.targetID);break;
  case movingacquisition::Transition::Timeout:movingTrace(p,movingacquisition::Timeout,unsigned(frame-state.submittedFrame),state.submittedID);break;
  default:if(state.pending)movingTrace(p,movingacquisition::Awaiting,unsigned(frame-state.submittedFrame)/15,state.submittedID);break;
 }
 if(!state.pending&&o.target&&!o.passive&&!state.owned(o))movingTrace(p,movingacquisition::OwnedBlocked,3,o.targetID);
 return due;
}
static bool movingProbeDue(const planner::Actor&a){
 auto it=movingAcquisitionStates.find(a.id);
 if(it==movingAcquisitionStates.end())return false;
 const auto&s=it->second;const auto&o=s.observed;
 return s.due(get<int>(0xA8ED84),uint32_t(sh->advancedPriority))&&
  o.pointer==a.sourcePointer&&o.type==a.type&&o.revision==a.manualVersion&&a.mission==2&&a.queued==-1&&o.queued==-1&&
  o.cell==a.destinationCell&&o.targetID==a.target&&(!o.target||o.passive||s.owned(o))&&
  !(a.flags&(planner::Airborne|planner::BurstFiring|planner::SustainedFire|planner::OutOfAmmo))&&
  !planner::spawnLauncher(a);
}
static void movingAcquisitionTick(const planner::World&w,uint32_t house,int frame){
 if(!movingAcquisitionActive()||movingAcquisitionMatch!=match||w.match!=match||w.frame!=frame)return;
 const auto delays=runtimeTargetingDelays();
 const int hz=std::clamp(int(sh->advancedScanHz),10,60);
 const int period=std::max(1,std::min(int(delays.retail.normal/4),60/hz));
 static int cursor=0;static uint32_t cursorMatch=0;
 if(cursorMatch!=match){cursorMatch=match;cursor=0;}
 int budget=8,visited=0;
 for(;visited<w.count&&budget>0;++visited){
  const int n=(cursor+visited)%w.count;
  if(!movingScannedActors[n])continue;
  const auto&a=w.actors[n];auto it=movingAcquisitionStates.find(a.id);
  if(it==movingAcquisitionStates.end())continue;
  auto&s=it->second;
  if(!s.due(frame,uint32_t(sh->advancedPriority)))continue;
  if(a.combatFirst<0||a.combatCount<0||a.combatCount>1||a.combatFirst>w.combatCount||
     a.combatCount>w.combatCount-a.combatFirst||
     (a.combatCount&&(w.combat[a.combatFirst].flags&planner::ProbeUnknown))){
   s.unavailable();continue; // no completed-scan delay for incomplete evidence
  }
  s.scanned(frame,period);
  movingacquisition::Observation liveState{};
  if(!movingReadObservation(a.sourcePointer,a.type,a.kind,house,liveState)||!s.observed.same(liveState))continue;
  const uint32_t chosen=a.combatCount?w.combat[a.combatFirst].target:0;
  if(chosen==liveState.targetID){
   movingTrace(a.sourcePointer,chosen?movingacquisition::Held:movingacquisition::ScanEmpty,chosen?uint32_t(a.rearmDuration):uint32_t(a.range),chosen);
   continue;
  }
  if(chosen)movingTrace(a.sourcePointer,movingacquisition::Winner,liveState.cell,chosen);
  uint32_t target=chosen?worldByID(chosen):0;
  if(chosen){
   const int index=combatActorIndex(chosen);
   if(index<0||index>=w.count||w.actors[index].id!=chosen||w.actors[index].sourcePointer!=target||!target)continue;
   const auto p=liveRetailAcquisitionProbe(a.sourcePointer,target,house,RetailProbeOpportunityMove,true);
   if(!(p.flags&planner::RetailCandidate)||!(p.flags&planner::InWeaponRange)){movingTrace(a.sourcePointer,movingacquisition::ScanUnknown,p.flags,chosen);continue;}
  }else{
   // Only release a target that our own accepted event actually installed.
   // Incomplete acquisition or unknown live evidence never clears a target.
   if(!s.owned(liveState))continue;
   const auto p=liveRetailAcquisitionProbe(a.sourcePointer,liveState.target,house,RetailProbeOpportunityMove,true);
   if((p.flags&planner::ProbeUnknown)||(p.flags&planner::InWeaponRange))continue;
  }
  planner::Actor current{};rawCombatInfo(a.sourcePointer,a.type,a.kind,current,true);
  if(current.flags&(planner::BurstFiring|planner::SustainedFire))continue;
  // No movement/target change may slip between selection and submission.
  movingacquisition::Observation finalState{};
  if(!movingAcquisitionActive()||s.options!=uint32_t(sh->advancedPriority)||
    !movingReadObservation(a.sourcePointer,a.type,a.kind,house,finalState)||!liveState.same(finalState))continue;
  if(!planningRoom(0)||!outgoingRoom()){movingTrace(a.sourcePointer,movingacquisition::QueueRejected,0,chosen);break;}
  const executionproof::Ticket proof{w.match,house,w.tick,{a.id,a.sourcePointer,a.manualVersion},{chosen,target},{}};
  if(submitProvenMission(house,a.id,2,chosen,finalState.cell,11,taskarbiter::Owner::Combat,
      proof,nullptr,finalState.auxCell,finalState.auxCell?11:0)){
   // In SP the ordinary DoList queues exactly frame+1. A twelve-frame
   // observation window is ample without waiting two seconds. MP and the
   // private queue retain the conservative deadline: delayed events may
   // still be in transit and cannot be replayed just because target is null.
   const bool localQueue=eventdelivery::isSingleplayer(get<int>(0xA8B238))&&!privateOutActive();
   s.submitted(target,chosen,frame,localQueue?12:120,localQueue?6:30);
   movingTrace(a.sourcePointer,movingacquisition::Queued,finalState.cell,chosen);
   consumePlanning(0);--budget;
  }else movingTrace(a.sourcePointer,movingacquisition::QueueRejected,unsigned(snap.lastSubmitError),chosen);
 }
 if(w.count)cursor=(cursor+visited)%w.count;
}
