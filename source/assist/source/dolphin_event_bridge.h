#pragma once
// Game-thread native-event adapter. First integration is intentionally limited
// to an existing object Attack with no retained route or planner owner.
// The global featureavailability gate remains false until Windows/game tests.
namespace dolphinorders {
struct Entry {dolphinevent::Task task;uint32_t cellTicket=0,restoreTicket=0;};
static std::vector<Entry> active;
static unsigned cursor=0;
static int lastFrame=-1;
static uint32_t lastEpoch=0;
static constexpr unsigned Budget=8,Capacity=128;
static bool enabled(){return featureavailability::DolphinPierce&&sh&&sh->dolphinPierce;}
static bool pending(){return !active.empty()||(enabled()&&unitDolphinOverrides.hasMode(unitmodes::Infinite));}
static void clear(){active.clear();cursor=0;lastFrame=-1;lastEpoch=0;}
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
static void service(uint32_t house,int frame){
 using namespace dolphinevent;
 for(unsigned i=0;i<active.size();){
  auto&e=active[i];const auto p=e.task.plan();Observation o{};
  o.actor=p.actor;o.house=house;o.epoch=match;o.frame=frame;o.manual=manualVersions.get(p.actor.id);
  o.sourceValid=actorValid(p.actor.pointer,p.actor.id,house);
  o.readable=true;
  o.enabled=enabled()&&unitDolphinOverrides.mode({p.actor.pointer,p.actor.id},house,match)==unitmodes::Infinite;
  if(o.sourceValid){
   int missions[3]{};uint32_t target=0;
   o.readable=readLiveWorld(p.actor.pointer+0xAC,missions,sizeof missions)&&readLiveWorld(p.actor.pointer+0x2B4,&target,4);
   if(o.readable){
    o.targetPointer=target;o.stillCellAttack=(missions[0]==1||missions[2]==1)&&target==p.cellPointer;
    o.originalResumed=target==p.target.pointer&&(missions[0]==1||missions[2]==1);
    o.otherIntent=!o.stillCellAttack&&!o.originalResumed&&target!=0;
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
  const auto action=e.task.observe(o);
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
    orderIndex(p)>=0||nativePlannedPath(p)||nativeRetainedAttackMove(p))return false;
 for(const auto&t:active)if(t.task.plan().actor.id==id)return false;
 if(get<int>(p+0xAC)!=1||get<int>(p+0xB4)!=-1||get<uint32_t>(p+0x5A4))return false;
 const int remaining=rearm(p,frame);
 if(!dolphinevent::prepareWindow(remaining,wave(p,0)==dolphinevent::Wave::None))return false;
 const auto target=get<uint32_t>(p+0x2B4);
 if(!target||!worldObjects.contains(target))return false;
 const auto tid=get<uint32_t>(target+0x10);
 if(!targetValid(target,tid,house))return false;
 const auto type=typeOf(p,2),weapon=rawWeapon(type,get<float>(p+0x150),0);
 int xyz[3]{};if(!GuardedSonicMuzzle(p,xyz))return false;
 dolphinruntime::Shot s{};s.source=p;s.sourceID=id;s.target=target;s.targetID=tid;s.weapon=weapon;
 s.house=house;s.epoch=match;s.frame=frame;s.slot=0;s.rearm=remaining;s.muzzle={xyz[0],xyz[1],xyz[2]};
 dolphinruntime::Prepared prepared;
 if(!prepareDolphinShot(s,prepared))return false;
 const auto c=prepared.candidate.cell;
 dolphinevent::Plan plan{};plan.actor={p,id};plan.target={target,tid};plan.house=house;plan.epoch=match;
 plan.manual=manualVersions.get(id);plan.cellPointer=prepared.cell;plan.cellID=uint32_t(c.y*1000+c.x);plan.submittedFrame=frame;
 plan.resumeTarget=tid;plan.resumeTargetTag=0x34;
 Entry task;
 if(!task.task.queued(plan)||!outgoingRoom())return false;
 if(!nativeMission(house,id,1,plan.cellID,0,0,0,0,taskarbiter::Owner::Generic,&task.cellTicket,11))return false;
 active.push_back(task);return true;
}
static void tick(uint32_t house,int frame,bool ready){
 if(lastEpoch!=match){clear();lastEpoch=match;}
 if(!pending()||!ready||!commandRosterReady()||!simulationReady()||snap.chat||frame==lastFrame)return;
 lastFrame=frame;service(house,frame);
 if(!enabled()||active.size()>=Capacity)return;
 const unsigned count=unitDolphinOverrides.size(),limit=std::min(count,Budget);
 for(unsigned n=0;n<limit&&active.size()<Capacity;++n){
  cursor%=count;start(unitDolphinOverrides.at(cursor++),house,frame);
 }
}
}
