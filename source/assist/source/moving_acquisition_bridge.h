#pragma once
// Ordinary-Move acquisition shares the native ordered scanner and normal
// EventClass gateway. Opt-in for any session supported by the normal event gateway.
// No unit memory writes, target-only hooks, or alternate event transport.
namespace movingacquisition {
struct Observation {
 uint32_t pointer=0,id=0,revision=0,destination=0,cell=0,aux=0,auxCell=0,target=0,targetID=0;
 bool passive=false;
 bool sameRoute(const Observation&o)const{
  return pointer==o.pointer&&id==o.id&&revision==o.revision&&destination==o.destination&&
   cell==o.cell&&aux==o.aux&&auxCell==o.auxCell;
 }
 bool same(const Observation&o)const{return sameRoute(o)&&target==o.target&&targetID==o.targetID&&passive==o.passive;}
};
struct State {
 Observation observed{};uint32_t options=0,ownedTarget=0,ownedID=0,submittedTarget=0,submittedID=0;
 int frame=-1,nextScan=0,submittedFrame=-1;bool pending=false,ready=false;
 bool owned(const Observation&o)const{return o.target&&o.target==ownedTarget&&o.targetID==ownedID;}
 bool observe(const Observation&o,uint32_t flags,int now){
  ready=false;
  if(frame<0||now<frame||!observed.sameRoute(o)){
   *this={};observed=o;options=flags;frame=now;return false; // establish the route before the next decision
  }
  if(options!=flags){options=flags;nextScan=now;}
  if(pending){
   if(o.target==submittedTarget&&o.targetID==submittedID){
    ownedTarget=o.target;ownedID=o.targetID;pending=false;
   }else if(now-submittedFrame<120){observed=o;frame=now;return false;}
   else{pending=false;ownedTarget=ownedID=0;nextScan=now+30;}
  }
  if(!owned(o)){ownedTarget=ownedID=0;}
  observed=o;frame=now;
  ready=(!o.target||o.passive||owned(o))&&now>=nextScan;
  return ready;
 }
 void submitted(uint32_t pointer,uint32_t id,int now){
  submittedTarget=pointer;submittedID=id;submittedFrame=now;pending=true;
 }
};
}
static std::unordered_map<uint32_t,movingacquisition::State> movingAcquisitionStates;
static uint32_t movingAcquisitionMatch=0;
static bool movingScannedActors[planner::MaxActors]{};
static bool movingAcquisitionRequested(){
 return sh&&targetselection::movingAcquisitionEnabled(uint32_t(sh->advancedPriority));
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
static bool movingReadObservation(uint32_t p,uint32_t type,int k,uint32_t house,movingacquisition::Observation&out){
 if(k!=2||!p||!type||!own(p,house)||!live(p)||!get<bool>(p+0x74)||get<bool>(p+0x81)||
    get<bool>(p+0x1C8)||get<uint32_t>(p+0x11C)||get<uint32_t>(p+0x2B0))return false;
 uint8_t mobile=0,opportunity=0,passiveAcquire=0,turret=0,balloon=0;
 if(!read(type+0x6AE,&mobile,1)||!read(type+0x6AF,&opportunity,1)||!read(type+0xD99,&passiveAcquire,1)||
    !read(type+0xCA1,&turret,1)||!read(type+0xD6A,&balloon,1))return false;
 const uint32_t options=uint32_t(sh->advancedPriority);
 const targetselection::MovingAcquisitionOptions policy{targetselection::movingAcquisitionEnabled(options),
  targetselection::expandedMovingAcquisitionEnabled(options)};
 if(!mobile||!passiveAcquire||!turret||balloon||!policy.permits(opportunity!=0,unitStanceMode(p)==unitmodes::HarmlessStance)||
    get<bool>(type+0xE0E)||get<bool>(type+0xE0F))return false;
 int mission=-1,queued=-1,retained=-1,queueCount=-1,listCount=-1;
 uint32_t destination=0,aux=0,archive=0,suspended=0,suspendedNav=0,megaDest=0,megaTarget=0,team=0,slave=0;
 uint8_t passive=0,forced=0;
 if(!read(p+0xAC,&mission,4)||!read(p+0xB4,&queued,4)||mission!=2||queued!=-1||
    !read(p+0x5C4,&retained,4)||retained==29||
    !read(p+0x598,&queueCount,4)||queueCount||
    !read(p+0x5BC,&listCount,4)||listCount||
    !read(p+0x218,&archive,4)||archive||!read(p+0x2B8,&suspended,4)||suspended||
    !read(p+0x5A8,&suspendedNav,4)||suspendedNav||
    !read(p+0x5C8,&megaDest,4)||megaDest||!read(p+0x5CC,&megaTarget,4)||megaTarget||
    !read(p+0x5D4,&team,4)||team||!read(p+0x2DC,&slave,4)||slave||
    !read(p+0x1F8,&forced,1)||forced||
    !read(p+0x5A4,&destination,4)||!read(p+0x5A0,&aux,4)||
    !read(p+0x2B4,&out.target,4)||!read(p+0x50C,&passive,1)||nativePlannedPath(p))return false;
 out.pointer=p;out.id=rawObjectID(p);out.destination=destination;out.aux=aux;out.passive=passive==1;
 if(!out.id||!manualVersions.trackable(out.id)||worldByID(out.id)!=p||
    stickyOwns(p)||formationOwns(out.id)||burstOwns(out.id)||dodgeOwns(out.id)||
    minerDefenseOwns(out.id)||loadLedger.ownsTask(out.id,p,[](uint32_t id){return manualVersions.get(id);}))return false;
 const int order=orderIndex(p);
 if(order>=0){const auto&o=nativeOrders[order];
  if(!o.global||!o.panelAttack||!o.panelSuspended||o.attacking)return false;
 }
 out.revision=manualVersions.get(out.id);
 if(!movingCellToken(destination,out.cell)||(aux&&!movingCellToken(aux,out.auxCell)))return false;
 if(out.target){out.targetID=rawObjectID(out.target);if(!out.targetID||worldByID(out.targetID)!=out.target)return false;}
 return true;
}
static bool movingCaptureEligible(uint32_t p,uint32_t type,int k,uint32_t house){
 if(!movingAcquisitionActive()||k!=2)return false;
 const uint32_t id=rawObjectID(p);
 if(auto existing=movingAcquisitionStates.find(id);existing!=movingAcquisitionStates.end())existing->second.ready=false;
 if(get<int>(p+0xAC)!=2){movingAcquisitionStates.erase(id);return false;}
 if(movingAcquisitionMatch!=match){movingAcquisitionMatch=match;movingAcquisitionStates.clear();}
 movingacquisition::Observation o{};
 if(!movingReadObservation(p,type,k,house,o)){movingAcquisitionStates.erase(id);return false;}
 const int frame=get<int>(0xA8ED84);
 auto it=movingAcquisitionStates.find(o.id);
 if(it==movingAcquisitionStates.end()){
  if(movingAcquisitionStates.size()>=planner::MaxActors)return false;
  it=movingAcquisitionStates.emplace(o.id,movingacquisition::State{}).first;
 }
 return it->second.observe(o,uint32_t(sh->advancedPriority),frame);
}
static bool movingProbeDue(const planner::Actor&a){
 auto it=movingAcquisitionStates.find(a.id);
 if(it==movingAcquisitionStates.end())return false;
 const auto&s=it->second;const auto&o=s.observed;
 return s.ready&&s.frame==get<int>(0xA8ED84)&&s.frame>=s.nextScan&&!s.pending&&
  o.pointer==a.sourcePointer&&o.revision==a.manualVersion&&a.mission==2&&
  o.cell==a.destinationCell&&o.targetID==a.target&&(!o.target||o.passive||s.owned(o))&&
  !(a.flags&(planner::Airborne|planner::BurstFiring|planner::SustainedFire|planner::OutOfAmmo))&&
  !planner::spawnLauncher(a);
}
static void movingAcquisitionTick(const planner::World&w,uint32_t house,int frame){
 if(!movingAcquisitionActive()||movingAcquisitionMatch!=match||w.match!=match||w.frame!=frame)return;
 const auto delays=runtimeTargetingDelays();
 const int hz=std::clamp(int(sh->advancedScanHz),10,60);
 const int period=std::max(1,std::min(int(delays.retail.normal/4),60/hz));
 int budget=8;
 for(int n=0;n<w.count&&budget>0;++n){
  if(!movingScannedActors[n])continue;
  const auto&a=w.actors[n];auto it=movingAcquisitionStates.find(a.id);
  if(it==movingAcquisitionStates.end())continue;
  auto&s=it->second;
  if(s.options!=uint32_t(sh->advancedPriority)||s.pending||s.frame!=frame)continue;
  s.ready=false;s.nextScan=frame+period;
  movingacquisition::Observation liveState{};
  if(!movingReadObservation(a.sourcePointer,a.type,a.kind,house,liveState)||!s.observed.same(liveState))continue;
  if(a.combatFirst<0||a.combatCount<0||a.combatCount>1||a.combatFirst+a.combatCount>w.combatCount)continue;
  const uint32_t chosen=a.combatCount?w.combat[a.combatFirst].target:0;
  if(chosen==liveState.targetID)continue;
  uint32_t target=chosen?worldByID(chosen):0;
  if(chosen){
   const int index=combatActorIndex(chosen);
   if(index<0||index>=w.count||w.actors[index].id!=chosen||w.actors[index].sourcePointer!=target||!target)continue;
   const auto p=liveRetailAcquisitionProbe(a.sourcePointer,target,house,RetailProbeOpportunityMove,true);
   if(!(p.flags&planner::RetailCandidate)||!(p.flags&planner::InWeaponRange))continue;
  }else{
   // Only release a target that our own accepted event actually installed.
   // Incomplete acquisition or unknown live evidence never clears a target.
   if(!s.owned(liveState))continue;
   const auto p=liveRetailAcquisitionProbe(a.sourcePointer,liveState.target,house,RetailProbeOpportunityMove,true);
   if((p.flags&4)||(p.flags&planner::InWeaponRange))continue;
  }
  planner::Actor current{};rawCombatInfo(a.sourcePointer,a.type,a.kind,current,true);
  if(current.flags&(planner::BurstFiring|planner::SustainedFire))continue;
  // No movement/target change may slip between selection and submission.
  movingacquisition::Observation finalState{};
  if(!movingAcquisitionActive()||s.options!=uint32_t(sh->advancedPriority)||
    !movingReadObservation(a.sourcePointer,a.type,a.kind,house,finalState)||!liveState.same(finalState))continue;
  if(!planningRoom(0)||!outgoingRoom())break;
  const executionproof::Ticket proof{w.match,house,w.tick,{a.id,a.sourcePointer,a.manualVersion},{chosen,target},{}};
  if(submitProvenMission(house,a.id,2,chosen,finalState.cell,11,taskarbiter::Owner::Combat,
      proof,nullptr,finalState.auxCell,finalState.auxCell?11:0)){
   s.submitted(target,chosen,frame);consumePlanning(0);--budget;
  }
 }
}
