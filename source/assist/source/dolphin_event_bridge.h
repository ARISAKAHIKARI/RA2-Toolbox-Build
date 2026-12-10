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
struct Rearm {int remaining=-1,duration=-1;};
static Rearm rearm(uint32_t p,int frame){
 int timer[3]{};
 if(!readLiveWorld(p+0x2EC,timer,sizeof timer))return {};
 return {dolphinevent::rearmRemaining(frame,timer[0],timer[2]),timer[2]};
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
static bool ownsAutoIntent(uint32_t id,uint32_t pointer){
 if(active.empty())return false;
 const auto revision=manualVersions.get(id);
 for(const auto&e:active){
  const auto&p=e.task.plan();
  if(p.actor.id==id&&p.actor.pointer==pointer&&p.epoch==match&&p.manual==revision)return true;
 }
 return false;
}
static bool targetValid(uint32_t p,uint32_t id,uint32_t house){
 return p&&id&&worldByID(id)==p&&live(p)&&nativeEnemy(p,house)&&get<int>(p+0x220)==0&&
        !get<uint32_t>(p+0x11C)&&!rawObjectAirborne(p,kind(p));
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
static bool prepare(uint32_t p,uint32_t id,uint32_t target,uint32_t tid,uint32_t house,int frame,int remaining,uint32_t expectedTarget,dolphinruntime::Prepared&prepared){
 if(!targetValid(target,tid,house))return false;
 const auto type=typeOf(p,2);const int tk=kind(target);const auto targetType=typeOf(target,tk);
 if(!type||!targetType)return false;
 const auto weapon=rawWeapon(type,get<float>(p+0x150),0);
 if(!weapon)return false;
 planner::Actor source{},victim{};rawCombatInfo(p,type,2,source,true,true);rawCombatInfo(target,targetType,tk,victim,false);
 source.flags|=planner::FixedWeapon;source.weapons[0]=rawWeaponInfo(weapon,true);
 if(!planner::compatibleTarget(source,victim,false))return false;
 int xyz[3]{};if(!GuardedSonicMuzzle(p,xyz))return false;
 dolphinruntime::Shot s{};s.source=p;s.sourceID=id;s.target=target;s.targetID=tid;s.weapon=weapon;
 s.house=house;s.epoch=match;s.frame=frame;s.slot=0;s.rearm=remaining;s.expectedTarget=expectedTarget;s.muzzle={xyz[0],xyz[1],xyz[2]};
 return prepareDolphinShot(s,prepared);
}
static void service(uint32_t house,int frame){
 using namespace dolphinevent;
 for(unsigned i=0;i<active.size();){
  auto&e=active[i];const auto p=e.task.plan();Observation o{};
  o.actor=p.actor;o.house=house;o.epoch=match;o.frame=frame;o.manual=manualVersions.get(p.actor.id);
  const bool sourcePresent=worldByID(p.actor.id)==p.actor.pointer&&own(p.actor.pointer,house);
  const auto life=sourcePresent?readObjectLife(p.actor.pointer):ObjectLife::Inactive;
  o.sourceValid=sourcePresent&&life==ObjectLife::Live;
  o.readable=life!=ObjectLife::Unavailable;
  o.enabled=enabled()&&unitDolphinOverrides.mode({p.actor.pointer,p.actor.id},house,match)==unitmodes::Infinite;
  Rearm cooldown{};
  if(o.sourceValid){
   int missions[3]{};uint32_t target=0,dest=0;
   o.readable=readLiveWorld(p.actor.pointer+0xAC,missions,sizeof missions)&&readLiveWorld(p.actor.pointer+0x2B4,&target,4)&&readLiveWorld(p.actor.pointer+0x5A4,&dest,4);
   cooldown=rearm(p.actor.pointer,frame);
   o.rearm=cooldown.remaining;
   if(o.readable){
    o.targetPointer=target;o.stillCellAttack=(missions[0]==1||missions[2]==1)&&target==p.cellPointer;
    o.targetValid=targetValid(p.target.pointer,p.target.id,house);
    if(!o.targetValid&&worldByID(p.target.id)==p.target.pointer&&readObjectLife(p.target.pointer)==ObjectLife::Unavailable)o.readable=false;
    const int resume=resumeMission(p.resume,o.targetValid);
    o.originalResumed=resume==1?target==p.target.pointer&&(missions[0]==1||missions[2]==1):
      !o.stillCellAttack&&(missions[0]==resume||missions[2]==resume);
    o.otherIntent=!dolphinpierce::forwardStationary(missions[0],missions[2],dest)||stickyOwns(p.actor.pointer)||formationOwns(p.actor.id)||nativePlannedPath(p.actor.pointer)||nativeRetainedAttackMove(p.actor.pointer)||(!o.stillCellAttack&&!o.originalResumed&&target!=0&&target!=p.previousCell);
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
  if(action==Action::Reevaluate&&prepareWindow(o.rearm,cooldown.duration,o.wave==Wave::None)){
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
    dolphinpierce::Coord from{},to{};int range[2]{},muzzle[3]{},endpoint[3]{};
    const auto type=typeOf(p.actor.pointer,2),weapon=rawWeapon(type,get<float>(p.actor.pointer+0x150),0);
    if(weapon&&readLiveWorld(weapon+0xB4,range,sizeof range)&&range[0]>0&&
       dolphinLocation(p.actor.pointer,from)&&dolphinLocation(p.target.pointer,to)&&
       (dolphinpierce::distanceSquared(from,to)>dolphinpierce::square(std::min(range[0],dolphinpierce::RetailTrackingLimit))||
        (GuardedSonicMuzzle(p.actor.pointer,muzzle)&&GuardedSonicCellCoords(p.cellPointer,endpoint)&&
         !dolphinpierce::activePathHits({muzzle[0],muzzle[1],muzzle[2]},
            {endpoint[0],endpoint[1],endpoint[2]},dolphinpierce::cellOf(to))))){
     e.task.release();action=Action::RestoreIntent;
    }
   }
  }
  if(action==Action::RestoreIntent||action==Action::StopCellAttack){
   if(outgoingRoom()){
    const int mission=resumeMission(p.resume,action==Action::RestoreIntent);
    if(nativeMission(house,p.actor.id,mission,mission==1?p.target.id:0,0,0,0,0,
       taskarbiter::Owner::Generic,&e.restoreTicket))e.task.restoreQueued();
   }
  }
  if(!e.task.active()){active[i]=active.back();active.pop_back();}else ++i;
 }
}
static bool acquire(uint32_t p,uint32_t id,uint32_t house,int frame,int remaining,dolphinruntime::Prepared&prepared){
 using namespace dolphinpierce;
 const auto weapon=rawWeapon(typeOf(p,2),get<float>(p+0x150),0);
 Coord origin{};int range=0;
 if(!weapon||!dolphinLocation(p,origin)||!readLiveWorld(weapon+0xB4,&range,4)||range<=0)return false;
 range=std::min(range,RetailTrackingLimit);
 const auto originCell=cellOf(origin);
 const int firstX=std::max(0,(origin.x-range)/CellSize),lastX=std::min(MapCells-1,(origin.x+range)/CellSize);
 const int firstY=std::max(0,(origin.y-range)/CellSize),lastY=std::min(MapCells-1,(origin.y+range)/CellSize);
 struct Candidate {uint32_t pointer=0,id=0;int64_t distance=0;};
 Candidate nearest[4]{};
 for(int y=firstY;y<=lastY;++y)for(int x=firstX;x<=lastX;++x){
  if(same(originCell,{x,y}))continue;
  uint32_t q=0;Coord location{};
  if(!childVisibleCellTarget(uint32_t(y*1000+x),house,false,q)||!q||!dolphinLocation(q,location)||
     !same(cellOf(location),{x,y}))continue;
  const auto distance=distanceSquared(origin,location);
  if(distance>square(range))continue;
  const auto uid=get<uint32_t>(q+0x10);
  for(auto&candidate:nearest){
   if(!candidate.pointer||distance<candidate.distance){
    Candidate next{q,uid,distance};
    for(auto*at=&candidate;at!=std::end(nearest)&&next.pointer;++at)std::swap(*at,next);
    break;
   }
  }
 }
 for(const auto&q:nearest){
  if(!q.pointer)break;
  uint32_t selected=0;int slot=-1,close=0,airborne=0;
  if(GuardedCombatWeapon(p,q.pointer,&selected,&slot,&close,&airborne)>0&&
     selected==weapon&&slot==0&&close&&!airborne&&prepare(p,id,q.pointer,q.id,house,frame,remaining,0,prepared))return true;
 }
 return false;
}
static bool start(const unitmodes::Entry&e,uint32_t house,int frame,bool&acquisitionAvailable){
 const auto p=e.unit.pointer,id=e.unit.id;
 if(e.mode!=unitmodes::Infinite||e.match!=match||e.house!=house||
    !actorValid(p,id,house)||!rawDolphinUnit(p)||stickyOwns(p)||formationOwns(id)||
    (orderIndex(p)>=0&&!nativeOrders[orderIndex(p)].panelAttack)||nativePlannedPath(p)||nativeRetainedAttackMove(p))return false;
 if(ownsAutoIntent(id,p))return false;
 int missions[3]{};uint32_t dest=0,target=0;
 if(!readLiveWorld(p+0xAC,missions,sizeof missions)||!readLiveWorld(p+0x5A4,&dest,4)||!readLiveWorld(p+0x2B4,&target,4)||
    !dolphinpierce::forwardStationary(missions[0],missions[2],dest))return false;
 if(!unitmodes::stanceNativeAttack(missions[0],missions[2],true))return false;
 const auto cooldown=rearm(p,frame);
 if(!dolphinevent::prepareWindow(cooldown.remaining,cooldown.duration,wave(p,0)==dolphinevent::Wave::None))return false;
 const int intent=missions[2]<0?missions[0]:missions[2];
 dolphinruntime::Prepared prepared{};
 if(target){
  if(!worldObjects.contains(target)||!prepare(p,id,target,get<uint32_t>(target+0x10),house,frame,cooldown.remaining,target,prepared))return false;
 }else{
  if(!acquisitionAvailable||(intent!=5&&intent!=11))return false;
  acquisitionAvailable=false;
  if(!acquire(p,id,house,frame,cooldown.remaining,prepared))return false;
 }
 const auto c=prepared.candidate.cell;
 dolphinevent::Plan plan{};plan.actor={p,id};plan.target={prepared.shot.target,prepared.shot.targetID};plan.house=house;plan.epoch=match;
 plan.manual=manualVersions.get(id);plan.cellPointer=prepared.cell;plan.cellID=uint32_t(c.y*1000+c.x);plan.submittedFrame=frame;
 plan.resume=intent==11?dolphinevent::Resume::AreaGuard:intent==5?dolphinevent::Resume::Guard:dolphinevent::Resume::Attack;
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
 if(ownsAutoIntent(id,p))return;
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
 const int remaining=rearm(p,frame).remaining;
 if(remaining<0)return;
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
 const bool strict=commandRosterReady();
 const bool localCandidate=!strict&&eventdelivery::isSingleplayer(snap.session)&&!sampleReadDepth&&candidateRosterReady();
 if(!pending()||(!ready&&!localCandidate)||(!strict&&!localCandidate)||sampleReadDepth||
    !gameentry::active(gameentry::Client::Assist)||!simulationReady()||snap.chat||frame==lastFrame)return;
 lastFrame=frame;service(house,frame);
 // Retire only entries whose explicit identity has actually been removed.
 if((frame&63)==0){
  for(auto i=forward.begin();i!=forward.end();){
   if(!unitDolphinOverrides.find({i->second.pointer,i->first},house,match))i=forward.erase(i);else ++i;
  }
 }
 const unsigned count=unitDolphinOverrides.size(),limit=std::min(count,Budget);
 bool acquisitionAvailable=true;
 for(unsigned n=0;n<limit;++n){
  cursor%=count;const auto&e=unitDolphinOverrides.at(cursor++);
  if(e.mode==unitmodes::DolphinAhead||forward.find(e.unit.id)!=forward.end())forwardTick(e,house,frame);
  else if(enabled()&&active.size()<Capacity)start(e,house,frame,acquisitionAvailable);
 }
 // When the entire list fits, start the next frame at a different actor
 // so the one local acquisition pass does not always go to the first unit.
 if(count&&limit==count)++cursor;
}
}
