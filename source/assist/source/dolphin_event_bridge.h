#pragma once
// Game-thread native-event adapter. Preserve original enemy identity across
// successive native cell attacks; no changes to Wave or executable code.
namespace dolphinorders {
struct Entry {dolphinevent::Task task;uint32_t cellTicket=0,restoreTicket=0;};
static std::vector<Entry> active;
// Only explicitly configured units are visited; no additional world scan.
struct ForwardTrack {
 uint32_t pointer=0,manual=0,cell=0,ticket=0;
 int observed=-1;dolphinpierce::Coord origin{};
 bool applied=false,stopping=false;
};
static std::unordered_map<uint32_t,ForwardTrack> forward;
static unsigned cursor=0;
static int lastFrame=-1;
static uint32_t lastEpoch=0;
static constexpr unsigned Budget=8,Capacity=128;
static bool enabled(){return featureavailability::DolphinPierce&&sh&&sh->dolphinPierce;}
static bool forwardEnabled(){return featureavailability::DolphinForward&&sh&&sh->dolphinPierce;}
static bool pending(){return !active.empty()||!forward.empty()||(enabled()&&unitDolphinOverrides.hasMode(unitmodes::Infinite))||(forwardEnabled()&&unitDolphinOverrides.hasMode(unitmodes::DolphinAhead));}
static void clear(){active.clear();forward.clear();cursor=0;lastFrame=-1;lastEpoch=0;}
static int rearm(uint32_t p,int frame){
 int timer[3]{};
 if(!readLiveWorld(p+0x2EC,timer,sizeof timer))return -1;
 return dolphinevent::rearmRemaining(frame,timer[0],timer[2]);
}
static dolphinevent::Wave wave(uint32_t source,uint32_t cell){
 using W=dolphinevent::Wave;
 uint32_t p=0;
 if(!readLiveWorld(source+0x324,&p,4))return W::Unknown;
 if(!p)return W::None;
 uint32_t targetType[2]{},owner=0;
 if(p<0x10000||!readLiveWorld(p+0xAC,targetType,sizeof targetType)||!readLiveWorld(p+0x1D4,&owner,4))return W::Unknown;
 // Keep the target until the linked wave has actually retired, including
 // its decaying phase. An unrelated wave must never authorize restoration.
 return owner==source&&targetType[0]==cell&&targetType[1]==0?W::Matching:W::Foreign;
}
static bool actorValid(uint32_t p,uint32_t id,uint32_t house){
 return p&&id&&worldByID(id)==p&&own(p,house)&&live(p);
}
static bool targetValid(uint32_t p,uint32_t id,uint32_t house){
 return p&&id&&worldByID(id)==p&&live(p)&&nativeEnemy(p,house)&&get<int>(p+0x220)==0;
}
static dolphinevent::Receipt receipt(uint32_t ticket,uint32_t actor){
 using R=dolphinevent::Receipt;
 if(!ticket)return R::Unknown;
 const unsigned count=std::min(unsigned(snap.receiptCount),unsigned(RecentReceiptCapacity));
 for(unsigned i=0;i<count;++i){
  const auto&r=snap.recentReceipts[(snap.receiptWrite-1-i)%RecentReceiptCapacity];
  if(r.serial!=ticket||r.match!=match||r.unit!=actor)continue;
  const auto phase=gateway::Phase(r.phase);
  if(phase==gateway::Phase::Observed||phase==gateway::Phase::Completed)return R::Applied;
  // Local observer expiry/cancellation is NOT proof an event never executed.
  return R::Pending;
 }
 return R::Unknown;
}
static bool prepare(uint32_t p,uint32_t id,uint32_t target,uint32_t tid,uint32_t house,int frame,int remaining,uint32_t retainedCell,dolphinruntime::Prepared&prepared){
 if(!targetValid(target,tid,house)||!dolphinevent::prepareWindow(remaining,wave(p,0)==dolphinevent::Wave::None))return false;
 const auto type=typeOf(p,2),weapon=rawWeapon(type,get<float>(p+0x150),0);
 int xyz[3]{};if(!weapon||!GuardedSonicMuzzle(p,xyz))return false;
 dolphinruntime::Shot s{};s.source=p;s.sourceID=id;s.target=target;s.targetID=tid;s.weapon=weapon;
 s.house=house;s.epoch=match;s.frame=frame;s.slot=0;s.rearm=remaining;s.retainedCell=retainedCell;s.muzzle={xyz[0],xyz[1],xyz[2]};
 return prepareDolphinShot(s,prepared);
}
static void service(uint32_t house,int frame){
 using namespace dolphinevent;
 for(unsigned i=0;i<active.size();){
  auto&e=active[i];const auto p=e.task.plan();Observation o{};
  o.actor=p.actor;o.house=house;o.epoch=match;o.frame=frame;o.manual=manualVersions.get(p.actor.id);
  o.sourceValid=actorValid(p.actor.pointer,p.actor.id,house);
  o.readable=true;
  o.enabled=enabled()&&unitDolphinOverrides.mode({p.actor.pointer,p.actor.id},house,match)==unitmodes::Infinite;
  if(o.sourceValid){
   int missions[3]{};uint32_t target=0,dest=0;
   o.readable=readLiveWorld(p.actor.pointer+0xAC,missions,sizeof missions)&&readLiveWorld(p.actor.pointer+0x2B4,&target,4)&&readLiveWorld(p.actor.pointer+0x5A4,&dest,4);
   o.rearm=rearm(p.actor.pointer,frame);
   if(o.readable){
    o.targetPointer=target;o.stillCellAttack=(missions[0]==1||missions[2]==1)&&target==p.cellPointer;
    o.originalResumed=target==p.target.pointer&&(missions[0]==1||missions[2]==1);
    o.otherIntent=!dolphinpierce::forwardStationary(missions[0],missions[2],dest)||stickyOwns(p.actor.pointer)||formationOwns(p.actor.id)||nativePlannedPath(p.actor.pointer)||nativeRetainedAttackMove(p.actor.pointer)||(!o.stillCellAttack&&!o.originalResumed&&target!=0&&target!=p.previousCell);
    o.targetValid=targetValid(p.target.pointer,p.target.id,house);
    o.wave=wave(p.actor.pointer,p.cellPointer);
    o.cellReceipt=receipt(e.cellTicket,p.actor.id);
    // Exact live cell target in a later frame proves this native delivery
    // even when the generic mission receipt cannot distinguish Attack->Attack.
    if(o.stillCellAttack&&frame>p.submittedFrame)o.cellReceipt=Receipt::Applied;
    o.restoreReceipt=receipt(e.restoreTicket,p.actor.id);
    // Generic mission receipt alone is insufficient for same-mission restore.
    if(o.restoreReceipt==Receipt::Applied&&!o.originalResumed&&o.stillCellAttack)o.restoreReceipt=Receipt::Pending;
   }
  }
  auto action=e.task.observe(o);
  if(action==Action::Reevaluate&&o.rearm>=0){
   dolphinruntime::Prepared candidate{};
   if(prepare(p.actor.pointer,p.actor.id,p.target.pointer,p.target.id,house,frame,o.rearm,p.cellPointer,candidate)){
    const auto c=candidate.candidate.cell;
    const uint32_t cellID=uint32_t(c.y*1000+c.x);
    // Same retained cell: native Attack fires again without another event.
    if(candidate.cell!=p.cellPointer&&outgoingRoom()&&nativeMission(house,p.actor.id,1,cellID,0,0,0,0,taskarbiter::Owner::Generic,&e.cellTicket,11))
     e.task.retarget(candidate.cell,cellID,frame);
   }else{
    // Distinguish geometric invalidation from a failed read or temporary
    // fire error. Do not retire a valid task solely on an incomplete sample.
    dolphinpierce::Coord from{},to{};int range[2]{};
    const auto type=typeOf(p.actor.pointer,2),weapon=rawWeapon(type,get<float>(p.actor.pointer+0x150),0);
    if(weapon&&readLiveWorld(weapon+0xB4,range,sizeof range)&&range[0]>0&&
       dolphinLocation(p.actor.pointer,from)&&dolphinLocation(p.target.pointer,to)&&
       (dolphinpierce::distanceSquared(from,to)>dolphinpierce::square(std::min(range[0],dolphinpierce::RetailTrackingLimit))||
        !dolphinpierce::activePathHits(from,{int(p.cellID%1000)*256+128,int(p.cellID/1000)*256+128,from.z},dolphinpierce::cellOf(to)))){
     e.task.release();action=Action::RestoreIntent;
    }
   }
  }
  if(action==Action::RestoreIntent||action==Action::StopCellAttack){
   if(outgoingRoom()){
    const bool restore=action==Action::RestoreIntent;
    if(nativeMission(house,p.actor.id,restore?1:5,restore?p.target.id:0,0,0,0,0,
       taskarbiter::Owner::Generic,&e.restoreTicket))e.task.restoreQueued();
   }
  }
  if(!e.task.active()){active[i]=active.back();active.pop_back();}else ++i;
 }
}
static bool start(const unitmodes::Entry&e,uint32_t house,int frame){
 const auto p=e.unit.pointer,id=e.unit.id;
 if(e.mode!=unitmodes::Infinite||e.match!=match||e.house!=house||
    !actorValid(p,id,house)||!rawDolphinUnit(p)||stickyOwns(p)||formationOwns(id)||
    (orderIndex(p)>=0&&!nativeOrders[orderIndex(p)].panelAttack)||nativePlannedPath(p)||nativeRetainedAttackMove(p))return false;
 for(const auto&t:active)if(t.task.plan().actor.id==id)return false;
 int missions[3]{};uint32_t dest=0,target=0;
 if(!readLiveWorld(p+0xAC,missions,sizeof missions)||!readLiveWorld(p+0x5A4,&dest,4)||!readLiveWorld(p+0x2B4,&target,4)||
    !dolphinpierce::forwardStationary(missions[0],missions[2],dest))return false;
 // Adopt a native target while Guard/AreaGuard is still acquiring it;
 // no need to wait for the engine to enter Attack or fire first.
 const int remaining=rearm(p,frame);
 if(!dolphinevent::prepareWindow(remaining,wave(p,0)==dolphinevent::Wave::None))return false;
 if(!target||!worldObjects.contains(target))return false;
 const auto tid=get<uint32_t>(target+0x10);
 if(!targetValid(target,tid,house))return false;
 dolphinruntime::Prepared prepared;
 if(!prepare(p,id,target,tid,house,frame,remaining,0,prepared))return false;
 const auto c=prepared.candidate.cell;
 dolphinevent::Plan plan{};plan.actor={p,id};plan.target={target,tid};plan.house=house;plan.epoch=match;
 plan.manual=manualVersions.get(id);plan.cellPointer=prepared.cell;plan.cellID=uint32_t(c.y*1000+c.x);plan.submittedFrame=frame;
 plan.resumeTarget=tid;plan.resumeTargetTag=0x34;
 Entry task;
 if(!task.task.queued(plan)||!outgoingRoom())return false;
 if(!nativeMission(house,id,1,plan.cellID,0,0,0,0,taskarbiter::Owner::Generic,&task.cellTicket,11))return false;
 active.push_back(task);return true;
}
// PrimaryFacing at Techno+0x388 (VERA20k; YRpp FacingStruct layout).
// Avoid using the desired facing while a turn is in progress.
static bool settledFacing(uint32_t p,int frame,uint16_t&heading){
 struct Facing {uint16_t target,pad,initial,pad2;int start,clock,duration;int16_t rot;uint16_t pad3;} f{};
 static_assert(sizeof(Facing)==24,"retail FacingClass");
 if(!readLiveWorld(p+0x388,&f,sizeof f)||f.duration<0||f.start>frame)return false;
 if(f.rot>0&&f.duration>0&&(f.start<0||int64_t(frame)-f.start<f.duration))return false;
 heading=f.target;return true;
}
static void forwardTick(const unitmodes::Entry&e,uint32_t house,int frame){
 using namespace dolphinpierce;
 const uint32_t p=e.unit.pointer,id=e.unit.id;
 const bool on=forwardEnabled()&&e.mode==unitmodes::DolphinAhead;
 auto it=forward.find(id);
 if(e.match!=match||e.house!=house||!actorValid(p,id,house)||!rawDolphinUnit(p)){
  if(it!=forward.end())forward.erase(it);return;
 }
 if(it==forward.end()){
  if(!on||forward.size()>=8192)return;
  it=forward.emplace(id,ForwardTrack{}).first;
 }
 auto&state=it->second;
 const auto manual=manualVersions.get(id);
 if(state.pointer!=p||state.manual!=manual){
  state={};state.pointer=p;state.manual=manual;
 }
 int missions[3]{};uint32_t target=0,dest=0;
 Coord origin{};
 if(!readLiveWorld(p+0xAC,missions,sizeof missions)||!readLiveWorld(p+0x2B4,&target,4)||
    !readLiveWorld(p+0x5A4,&dest,4)||!dolphinLocation(p,origin))return;
 const bool stationary=forwardStationary(missions[0],missions[2],dest);
 // Explicit native routes, formation and manually held units win.
 const int existing=orderIndex(p);
 const bool protectedIntent=stickyOwns(p)||formationOwns(id)||nativePlannedPath(p)||nativeRetainedAttackMove(p)||
    (existing>=0&&!nativeOrders[existing].panelAttack);
 if(!stationary||protectedIntent){
  state.observed=-1;
  // The movement/route owns the new intent; never stop it to clear our cell.
  if(state.cell&&target!=state.cell){state.cell=state.ticket=0;state.applied=state.stopping=false;}
  if(!on&&!state.cell)forward.erase(it);
  return;
 }
 if(state.cell){
  const bool ownCell=target==state.cell&&(missions[0]==1||missions[2]==1);
  if(ownCell){
   state.applied=true;
   // The native Attack mission continuously fires at its retained cell.
   // No repeated attack event while the same target is installed.
   if(on||state.stopping)return;
   if(wave(p,state.cell)!=dolphinevent::Wave::None||!outgoingRoom())return;
   if(nativeMission(house,id,5,0,0,0,0,0,taskarbiter::Owner::Generic,&state.ticket))state.stopping=true;
   return;
  }
  if(!state.applied){
   // A generic same-mission receipt is not proof of a cell attack.
   // Never pile another event behind an unobserved delivery.
   if(receipt(state.ticket,id)!=dolphinevent::Receipt::Rejected)return;
  }
  if(wave(p,state.cell)!=dolphinevent::Wave::None)return;
  state.cell=state.ticket=0;state.applied=state.stopping=false;state.observed=-1;
 }
 if(!on){forward.erase(it);return;}
 if(state.observed<0||!sameDolphinCoord(state.origin,origin)){
  state.origin=origin;state.observed=frame;return;
 }
 if(frame<=state.observed)return;
 uint16_t heading=0;
 if(!settledFacing(p,frame,heading)||wave(p,0)!=dolphinevent::Wave::None)return;
 const int remaining=rearm(p,frame);
 if(!dolphinevent::prepareWindow(remaining,true))return;
 const auto type=typeOf(p,2),weapon=rawWeapon(type,get<float>(p+0x150),0);
 int ranges[2]{},xyz[3]{};
 if(!weapon||!readLiveWorld(weapon+0xB4,ranges,sizeof ranges)||!GuardedSonicMuzzle(p,xyz))return;
 uint32_t probed=0,chosen=0;
 const auto result=chooseForward(origin,{xyz[0],xyz[1],xyz[2]},heading,ranges[0],ranges[1],
  [&](Cell c,Coord&endpoint){
   probed=readMapCell(c.x,c.y);int pos[3]{};
   if(!probed||!GuardedSonicCellCoords(probed,pos))return false;
   endpoint={pos[0],pos[1],pos[2]};return true;
  },[&](Cell c,Coord){
   int error=-1;
   if(!probed||readMapCell(c.x,c.y)!=probed||!GuardedSonicCellFireError(p,probed,0,&error)||
      !dolphinevent::cellFireAdmitted(error,remaining))return false;
   chosen=probed;return true;
  });
 if(!result.found||!chosen||!outgoingRoom())return;
 // Same-frame live recheck: no stale or partially read snapshot authorizes an event.
 int nowMission[3]{};uint32_t nowDest=0;Coord nowOrigin{};uint16_t nowHeading=0;
 if(!actorValid(p,id,house)||manualVersions.get(id)!=manual||
    !readLiveWorld(p+0xAC,nowMission,sizeof nowMission)||!readLiveWorld(p+0x5A4,&nowDest,4)||
    !forwardStationary(nowMission[0],nowMission[2],nowDest)||!dolphinLocation(p,nowOrigin)||
    !sameDolphinCoord(origin,nowOrigin)||!settledFacing(p,frame,nowHeading)||nowHeading!=heading||
    readMapCell(result.cell.x,result.cell.y)!=chosen)return;
 const uint32_t cellID=uint32_t(result.cell.y*1000+result.cell.x);
 if(nativeMission(house,id,1,cellID,0,0,0,0,taskarbiter::Owner::Generic,&state.ticket,11)){
  state.cell=chosen;state.applied=state.stopping=false;
 }
}
static void tick(uint32_t house,int frame,bool ready){
 if(lastEpoch!=match){clear();lastEpoch=match;}
 if(!pending()||!ready||!commandRosterReady()||!simulationReady()||snap.chat||frame==lastFrame)return;
 lastFrame=frame;service(house,frame);
 // Retire only entries whose explicit identity has actually been removed.
 if((frame&63)==0){
  for(auto i=forward.begin();i!=forward.end();){
   if(!unitDolphinOverrides.find({i->second.pointer,i->first},house,match))i=forward.erase(i);else ++i;
  }
 }
 const unsigned count=unitDolphinOverrides.size(),limit=std::min(count,Budget);
 for(unsigned n=0;n<limit;++n){
  cursor%=count;const auto&e=unitDolphinOverrides.at(cursor++);
  if(e.mode==unitmodes::DolphinAhead||forward.find(e.unit.id)!=forward.end())forwardTick(e,house,frame);
  else if(enabled()&&active.size()<Capacity)start(e,house,frame);
 }
}
}
