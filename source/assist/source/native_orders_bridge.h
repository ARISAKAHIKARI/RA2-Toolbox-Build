#include "native_orders.h"
#include "combat_scan_cadence.h"
#include "native_magnetron_policy.h"
#include "unload_followup_state.h"
#include "unload_policy.h"
#include "unload_admission.h"
static unloadadmission::Queue queuedUnload;
// All simulation commands go through EventClass constructors and the game's
// outgoing queue. This file NEVER writes a unit's mission, target, or locomotor.
struct NativeOrder {uint32_t p,id,cell,nearest,token,mode;int gx,gy;nativeorders::Progress progress;uint32_t target;int sentFrame;bool attacking,stopped,global,panelAttack,panelStarted,panelSuspended;int stance=unitmodes::Mixed;targetselection::ScanCadence emptyScan{};bool enhancedAcquisition=false;uint32_t manualFirstPointer=0,manualFirstID=0;int manualFirstFrame=-1;targetselection::ActiveScanCadence activeScan{};bool implicitStance=false;uint32_t implicitAt=0;nativeorders::AreaAnchor area{};};
// YRpp WarheadTypeClass::IvanBomb is +0x157 (MindControl +0x155).
static bool unloadIvanBomb(uint32_t p,uint32_t type);
struct UnloadPassenger : unloadcompute::State {
 uint32_t p,id,carrier,carrierID,carrierType,followTarget,followTargetPointer,job;
 int frame,mode,landedFrame,followMission;
 uint32_t followTicket,followQueuedAt,manualToken;
 bool cancelled,followObserved;
 unloadfollowup::ExitWait exitWait;
 unloadfollowup::BuildingSearch buildingSearch;
 uint32_t viewOptions(const unloadcompute::View&v,uint32_t target,uint32_t destination,uint32_t now)const{
  uint32_t options=v.deployer&&buildingSearch.settled&&v.x==buildingSearch.x&&v.y==buildingSearch.y?uint32_t(unloadcompute::DeploySettled):0u;
  if(mode!=0)return options;
  if(!v.deployer&&unloadcompute::specialist(v)&&buildingSearch.keepSearching(now))options|=unloadcompute::KeepBuildingSearch;
  if(unloadfollowup::exitMove(v.mission,v.queued,target,destination,carrier))options|=unloadcompute::ExitMotion;
  if(stage==2&&uint32_t(now-followQueuedAt)>=unloadfollowup::BuildingSearch::CommandGraceMs)options|=unloadcompute::RetryDeploy;
  return options;
 }
};
static uint32_t unloadJobSerial;
static void resetUnloadCalculation();
static NativeOrder nativeOrders[nativeorders::MaxOrders];static int nativeCount,nativeCursor,nativeFrame=-1;
// A manual click can precede its native event by several simulation frames.
// Cancellation alone is insufficient: the still-idle unit would immediately
// re-enrol with the NEW manual token and then overwrite that arriving Attack.
struct GlobalMagnetronPause {uint32_t pointer,id;int frame;uint32_t victim;};
static GlobalMagnetronPause globalMagnetronPauses[nativeorders::MaxOrders];static int globalMagnetronPauseCount=0,globalMagnetronPauseOverflow=-1;
static ObjectIndex globalMagnetronPauseIndex;
static int unitMagnetronMode(uint32_t p){
 if(!unitModeOverrides.size())return unitmodes::Mixed;
 return unitmodes::gatedMagnetron(unitModeOverrides.mode({p,get<uint32_t>(p+0x10)},get<uint32_t>(p+0x21C),match),sh->magnetronGlobal!=0,sh->magnetronDrop!=0);
}
static int unitStanceMode(uint32_t p){
 const int mode=unitStanceOverrides.size()?unitStanceOverrides.mode({p,get<uint32_t>(p+0x10)},get<uint32_t>(p+0x21C),match):unitmodes::Mixed;
 return unitmodes::stanceAllowed(mode,(sh->flags&AdvancedInput)!=0)?mode:unitmodes::Mixed;
}
static bool effectiveGlobalMagnetron(uint32_t p){return unitStanceMode(p)!=unitmodes::HarmlessStance&&unitmodes::infiniteEnabled(unitMagnetronMode(p),sh->magnetronGlobal!=0,sh->magnetronDrop!=0);}
static bool pureMagnetronDrop(uint32_t p){return unitmodes::pureDropMode(unitMagnetronMode(p),sh->magnetronDrop!=0);}
// Ordinary acquisition may start a shot in Drop mode, but it must not
// retarget/Idle an attached victim before the independent hazard controller.
static bool heldPureDrop(uint32_t p){
 if(!sh->magnetronDrop||!pureMagnetronDrop(p)||!rawMagnetron(p,featuretypes::MagnetronDrop))return false;
 uint32_t victim=0;
 return !read(p+0x2AC,&victim,sizeof victim)||victim!=0;
}
static bool effectiveGlobalOrder(const NativeOrder&o){
 const int current=unitStanceMode(o.p);
 if(o.implicitStance){
  if(current!=unitmodes::Mixed||!(sh->flags&AdvancedInput)||o.mode!=planner::OrdinaryMove||
     (rawMagnetron(o.p)&&effectiveGlobalMagnetron(o.p)))return false;
  int mission=-1,queued=-1;
  if(read(o.p+0xAC,&mission,4)&&read(o.p+0xB4,&queued,4)){
   const int native=unitmodes::nativeStance(mission,queued);
   if(native!=unitmodes::Mixed&&native!=o.stance&&
      !(o.stance==unitmodes::AreaGuardStance&&o.area.managed&&native==unitmodes::GuardStance))return false;
  }
  return true;
 }
 if(o.panelAttack&&current!=o.stance)return false;
 if(!o.panelAttack&&unitMagnetronMode(o.p)==unitmodes::Combined&&globalMagnetronPauseIndex.contains(o.p))return false;
 if(o.mode==planner::MagnetronMove){
  return effectiveGlobalMagnetron(o.p)&&unitmodes::automaticAcquisitionStance(o.stance)&&
         (current==unitmodes::Mixed||current==o.stance);
 }
 return o.panelAttack&&current==o.stance&&unitmodes::automaticAcquisitionStance(current)&&
        (sh->flags&AdvancedInput)&&!(rawMagnetron(o.p)&&effectiveGlobalMagnetron(o.p));
}
static int orderIndex(uint32_t p);
// Read-only retail Foot fields: YRpp FootClass.h and Vera20k
// tools/spatial_oracle/foot_attack_move.py, retained MegaMission +5C4,
// MegaDestination +5C8, MegaTarget +5CC; Techno PlanningToken +514.
static bool nativeRetainedAttackMove(uint32_t p){int mission=-1;return read(p+0x5C4,&mission,4)&&mission==29;}
// PlanningToken can remain allocated with an empty graph. Validate its owner
// and scalar graph state directly on the admitted simulation thread. A failed
// observation is not an empty route; preserve native ownership until known.
static bool nativePlannedPath(uint32_t p){
 uint32_t token=0;
 if(!readLiveWorld(p+0x514,&token,4))return true;
 if(!token)return false;
 if(token<0x10000||token>=0x7fffff00u)return true;
 uint32_t owner=0;int nodes=-1,states[3]{};
 if(!readLiveWorld(token,&owner,4)||owner!=p||
    !readLiveWorld(token+0x14,&nodes,4)||!readLiveWorld(token+0x8C,states,sizeof states))return true;
 return unitmodes::planningPathBlocks(nodes,states[0],states[1],states[2]);
}
static bool automaticMagnetronSource(uint32_t p){
 const int index=orderIndex(p);
 const bool manual=globalMagnetronPauseIndex.contains(p)||globalMagnetronPauseOverflow>=0;
 const bool tracked=index>=0&&nativeOrders[index].token==manualVersions.get(nativeOrders[index].id)&&(!manual||!nativeOrders[index].global);
 if(tracked)return true;
 if(manual)return false;
 int mission=-1,queued=-1,retained=-1;uint32_t plan=0;
 if(!read(p+0xAC,&mission,4)||!read(p+0xB4,&queued,4)||!read(p+0x5C4,&retained,4)||!read(p+0x514,&plan,4))return false;
 bool activeLoop=false;
 if(plan>=0x10000&&(mission==1||mission==2||mission==29)){
  uint32_t owner=0;int nodes=0,states[3]{};
  activeLoop=read(plan,&owner,4)&&owner==p&&read(plan+0x14,&nodes,4)&&read(plan+0x8C,states,sizeof states)&&unitmodes::committedPatrol(nodes,states[0],states[1],states[2]);
 }
 return unitmodes::nativeAutomaticSource(mission,queued,retained,activeLoop,false);
}
static bool effectiveMagnetronDrop(uint32_t p){
 const int mode=unitMagnetronMode(p);
 if(mode!=unitmodes::Combined)return unitmodes::dropEnabled(mode,sh->magnetronDrop!=0);
 return unitmodes::dropEnabled(mode,sh->magnetronDrop!=0,automaticMagnetronSource(p));
}
static globalvehicle::Cursor panelMagnetronScan,panelStanceScan;
static void pauseGlobalMagnetron(uint32_t p){
 if(!sh||!effectiveGlobalMagnetron(p)||!rawMagnetron(p))return;
 int frame=get<int>(0xA8ED84);uint32_t id=get<uint32_t>(p+0x10),victim=get<uint32_t>(p+0x2AC);
 for(int i=0;i<globalMagnetronPauseCount;++i)if(globalMagnetronPauses[i].id==id){globalMagnetronPauses[i]={p,id,frame,victim};globalMagnetronPauseIndex.add(p,id,uint32_t(i+1));return;}
 if(globalMagnetronPauseCount<nativeorders::MaxOrders){globalMagnetronPauses[globalMagnetronPauseCount++]={p,id,frame,victim};globalMagnetronPauseIndex.add(p,id,uint32_t(globalMagnetronPauseCount));}
 else globalMagnetronPauseOverflow=frame; // bounded capacity: defer enrolment, never evict another manual command
}
static void pruneMagnetronPauses(int frame){
 globalMagnetronPauseIndex.clear();
 for(int i=0;i<globalMagnetronPauseCount;){const auto&p=globalMagnetronPauses[i];
  bool expired=frame<p.frame||frame-p.frame>=90;
  uint32_t uid=0;
  const bool known=worldObjects.contains(p.pointer)&&read(p.pointer+0x10,&uid,sizeof uid);
  if(expired&&frame>=p.frame&&known&&uid==p.id){
   int mission=-1,queued=-1,retained=-1;uint32_t victim=0,target=0;
   // Do not turn a long manual Attack/Move into automatic acquisition
   // merely because the original input grace period elapsed. Unknown reads retain it.
   if(!read(p.pointer+0xAC,&mission,4)||!read(p.pointer+0xB4,&queued,4)||!read(p.pointer+0x5C4,&retained,4)||!read(p.pointer+0x2AC,&victim,4)||!read(p.pointer+0x2B4,&target,4))expired=false;
   else expired=!unitmodes::manualAcquisitionStillActive(mission,queued,retained,victim!=0,target!=0);
  }
  if(expired||!worldObjects.contains(p.pointer)||(known&&uid!=p.id))
   globalMagnetronPauses[i]=globalMagnetronPauses[--globalMagnetronPauseCount];
  else {globalMagnetronPauseIndex.add(p.pointer,p.id,uint32_t(i+1));++i;}
 }
 if(globalMagnetronPauseOverflow>=0&&(frame<globalMagnetronPauseOverflow||frame-globalMagnetronPauseOverflow>=90))globalMagnetronPauseOverflow=-1;
}
static UnloadPassenger unloadPassengers[nativeorders::MaxPassengers];static int unloadCount,unloadCursor;
// Read-only roster history bridges native D before Ctrl+D's WM_HOTKEY.
// Bound the unconsumed click history by real milliseconds, NEVER logic frames:
// high-FPS sessions can advance >90 frames in less than a normal key latency.
// It never creates a task without the explicit original Ctrl+D.
struct RecentPassenger {uint32_t p,id,carrier,carrierID,carrierType,token,tick;int frame;};
static RecentPassenger recentPassengers[nativeorders::MaxPassengers];static int recentPassengerCount;
// Explicit Ctrl+D owns this frozen click cohort, separate from transient 1500ms
// read-only history. It is never an authorization to bypass native admission.
static RecentPassenger frozenUnloadPassengers[nativeorders::MaxPassengers];static int frozenUnloadCount;
static DWORD lastUnloadHistoryTick=0; // wall-clock cadence independent of game FPS
static ObjectIndex watchedPassengers;
static void restoreNativeHooks();
namespace nativebeam {
struct Goal {uint32_t pointer=0,id=0;uint8_t tag=0;bool destination=false;};
struct Episode {
 uint32_t pointer=0,id=0,house=0,epoch=0,manual=0,victim=0,stamp=0,tick=0;
 Goal goal{};bool planned=false,hazard=false;
};
static std::vector<Episode> episodes;
static std::unordered_map<uint32_t,unsigned> index;
static unsigned cursor=0;
static void erase(unsigned i){
 index.erase(episodes[i].id);if(i+1!=episodes.size()){episodes[i]=episodes.back();index[episodes[i].id]=i;}episodes.pop_back();
}
static const Episode* find(uint32_t id,uint32_t pointer){
 auto i=index.find(id);if(i==index.end())return nullptr;const auto&e=episodes[i->second];return e.pointer==pointer&&e.epoch==match?&e:nullptr;
}
static void forget(uint32_t id,uint32_t pointer){auto i=index.find(id);if(i!=index.end()&&episodes[i->second].pointer==pointer)erase(i->second);}
static void clear(){episodes.clear();index.clear();cursor=0;}
static Goal reference(uint32_t pointer,bool destination){
 if(pointer<0x10000)return {};
 if(worldObjects.contains(pointer)){
  uint32_t uid=0;if(!read(pointer+0x10,&uid,4)||!uid||worldByID(uid)!=pointer||!live(pointer))return {};
  return {pointer,uid,0x34,destination};
 }
 short x=0,y=0;
 if(!read(pointer+0x24,&x,2)||!read(pointer+0x26,&y,2)||x<=0||y<=0||x>=512||y>=512||readMapCell(x,y)!=pointer)return {};
 return {pointer,uint32_t(y*1000+x),11,destination};
}
static Goal retainedGoal(uint32_t p){
 int mission=-1;uint32_t destination=0,target=0;
 if(!read(p+0x5C4,&mission,4)||mission!=29||!read(p+0x5C8,&destination,4)||!read(p+0x5CC,&target,4))return {};
 return destination?reference(destination,true):reference(target,false);
}
static bool goalValid(const Goal&g){
 if(!g.id)return false;auto current=reference(g.pointer,g.destination);
 return current.pointer==g.pointer&&current.id==g.id&&current.tag==g.tag;
}
static bool reached(uint32_t p,const Goal&g){
 if(!g.destination||!g.id)return false;
 int x=get<int>(p+0x9C)/256,y=get<int>(p+0xA0)/256;
 if(g.tag==11)return g.id==uint32_t(y*1000+x);
 if(g.tag==0x34&&goalValid(g))return x==get<int>(g.pointer+0x9C)/256&&y==get<int>(g.pointer+0xA0)/256;
 return false;
}
}
static bool nativeMagnetronPending(){return !nativebeam::episodes.empty();}
static bool nativeMagnetronPendingFor(uint32_t p){return nativebeam::find(get<uint32_t>(p+0x10),p)!=nullptr;}
// Common original IDLE6 release for hazard drops, native rotation and held
// planner rotation. Record only after the synchronized event really queues.
static bool submitMagnetronIdle(uint32_t house,uint32_t id,bool hazard){
 const uint32_t p=worldByID(id);if(!p||!own(p,house)||!live(p))return false;
 const uint32_t victim=get<uint32_t>(p+0x2AC),stamp=get<uint32_t>(p+0x2EC);
 if(nativebeam::find(id,p)||!rawMagnetronMayRelease(p))return false;
 const auto goal=nativebeam::retainedGoal(p);
 const bool planned=nativePlannedPath(p);
 const bool remember=victim||goal.id;
 if(remember&&nativebeam::episodes.size()>=unsigned(nativeorders::MaxOrders))return false;
 if(!nativeObjectEvent(get<int>(house+0x30),vanilla::EventType::Idle,id,OrderAuthority::Local,nullptr,hazard))return false;
 if(remember){
  auto existing=nativebeam::index.find(id);if(existing!=nativebeam::index.end())nativebeam::erase(existing->second);
  nativebeam::index[id]=unsigned(nativebeam::episodes.size());
  nativebeam::episodes.push_back({p,id,house,match,manualVersions.get(id),victim,stamp,sampleClock(sh),goal,planned,hazard});
 }
 return true;
}
static void nativeMagnetronResumeTick(uint32_t house){
 if(!nativeMagnetronPending()||!simulationReady()||snap.chat)return;
 const DWORD now=sampleClock(sh);
 const unsigned count=unsigned(nativebeam::episodes.size());
 const unsigned limit=std::min<unsigned>(count,nativeorders::WorkPerFrame);
 // Retirement swaps entries. Take the visit list before the first swap so
 // one pending release cannot consume multiple visits in the same frame.
 uint32_t ids[nativeorders::WorkPerFrame]{};
 for(unsigned i=0;i<limit;++i)ids[i]=nativebeam::episodes[(nativebeam::cursor+i)%count].id;
 nativebeam::cursor=(nativebeam::cursor+limit)%count;
 for(unsigned i=0;i<limit;++i){
  const uint32_t id=ids[i];const auto at=nativebeam::index.find(id);
  if(at==nativebeam::index.end())continue;
  const unsigned slot=at->second;const auto&e=nativebeam::episodes[slot];
  const uint32_t p=e.pointer;
  bool finish=e.epoch!=match||e.house!=house||worldByID(id)!=p||!own(p,house)||!live(p)||
      manualVersions.get(id)!=e.manual||DWORD(now-e.tick)>3500;
  if(!finish){
   uint32_t victim=0,stamp=0,dest=0,target=0,savedDest=0,savedTarget=0,plan=0;int mission=-1,queued=-1,retained=-1;
   if(read(p+0x2AC,&victim,4)&&read(p+0x2EC,&stamp,4)&&read(p+0x5A4,&dest,4)&&read(p+0x2B4,&target,4)&&
      read(p+0xAC,&mission,4)&&read(p+0xB4,&queued,4)&&read(p+0x5C4,&retained,4)&&
      read(p+0x5C8,&savedDest,4)&&read(p+0x5CC,&savedTarget,4)&&read(p+0x514,&plan,4)){
    if(victim&&(victim!=e.victim||stamp!=e.stamp))finish=true; // a new native shot, never replay the old route
    else{
     const bool released=!victim;
     const bool same=retained==29&&e.goal.id&&(e.goal.destination?savedDest==e.goal.pointer:!savedDest&&savedTarget==e.goal.pointer);
     const bool other=retained==29&&!same;
     const bool resumed=e.goal.id&&(e.goal.destination?dest==e.goal.pointer:target==e.goal.pointer);
     const bool idle=unitmodes::stanceIdle(mission,queued,target!=0,dest!=0);
     const auto action=unitmodes::decideNativeResume(released,nativebeam::goalValid(e.goal),same,other,resumed,
       e.planned||nativePlannedPath(p),idle,nativebeam::reached(p,e.goal));
     if(action==unitmodes::ResumeAction::Finish)finish=true;
     else if(action==unitmodes::ResumeAction::Restore&&outgoingRoom()&&!stickyOwns(p)&&!formationOwns(id)){
      // Prefer retail RefreshMegaMission; only reconstruct its single saved
      // token if the original retention disappeared. Never rewrite Foot fields
      // or synthesize a closed planning graph. Mission 29 is native AttackMove.
      const auto&g=e.goal;
      const uint32_t t=g.destination?0:g.id,d=g.destination?g.id:0;
      const int tt=g.destination?0:g.tag,dt=g.destination?g.tag:0;
      if(nativeMission(house,id,29,t,d,dt,0,0,e.hazard?taskarbiter::Owner::MagnetronDrop:taskarbiter::Owner::Magnetron,nullptr,tt))finish=true;
     }
    }
   }
  }
  if(finish)nativebeam::erase(slot);
 }
}
static void nativeMagnetronRotation(uint32_t p,uint32_t house,bool unclassifiedHeld=false){
 if(!p||!own(p,house)||!live(p)||!rawMagnetron(p)||(!unclassifiedHeld&&orderIndex(p)>=0)||stickyOwns(p)||formationOwns(get<uint32_t>(p+0x10))||
    get<bool>(p+0x1C8)||get<uint32_t>(p+0x11C)||get<uint32_t>(p+0x2B0))return;
 const int mode=unitMagnetronMode(p);const bool automatic=!unclassifiedHeld&&automaticMagnetronSource(p);
 if(automatic&&unitStanceMode(p)==unitmodes::HarmlessStance)return;
 const bool rotate=mode==unitmodes::Infinite||(mode==unitmodes::Mixed&&sh->magnetronGlobal&&!sh->magnetronDrop)||
                   (mode==unitmodes::Combined&&automatic);
 if(!rotate||!outgoingRoom())return;
 const uint32_t victim=get<uint32_t>(p+0x2AC),id=get<uint32_t>(p+0x10);
 if(!victim||!worldObjects.contains(victim)||kind(victim)!=2||!live(victim)||get<uint32_t>(victim+0x2B0)!=p||nativebeam::find(id,p))return;
 // submitMagnetronIdle rechecks positive relative height at admission.
 // A native source already chose its own target. Rotate by IDLE6 rather than
 // injecting an Attack MegaMission that would erase retained AttackMove.
 // Ordinary infinite rotation must not claim the higher-priority hazard-drop
 // lease: it would block the next magnetic Attack for up to 45 frames.
 submitMagnetronIdle(house,id,false);
}
static bool advancedIndexDirty=false;
static void clearNativeOrders(bool retireHooks){nativebeam::clear();unitModeOverrides.clear();unitStanceOverrides.clear();unitASWOverrides.clear();unitDolphinOverrides.clear();panelMagnetronScan.reset();panelStanceScan.reset();queuedUnload.clear();globalMagnetronPauseCount=0;globalMagnetronPauseOverflow=-1;globalMagnetronPauseIndex.clear();nativeCount=nativeCursor=unloadCount=unloadCursor=recentPassengerCount=frozenUnloadCount=0;nativeFrame=-1;lastUnloadHistoryTick=0;advancedObjects.clear();advancedIndexDirty=false;snap.advancedUnits=snap.unloadPending=0;if(retireHooks)restoreNativeHooks();resetUnloadCalculation();}
static bool nativeMember(uint32_t p){return worldObjects.contains(p);}
static bool nativeReady(){return simulationReady()&&sh->foreground&&!get<bool>(0xA8BC60+25);}

static int orderIndex(uint32_t p){uint32_t slot=advancedObjects.byId(get<uint32_t>(p+0x10));if(!slot||slot>uint32_t(nativeCount))return -1;int i=int(slot-1);return nativeOrders[i].p==p&&nativeOrders[i].id==get<uint32_t>(p+0x10)?i:-1;}
// All additions and swap moves already update their index slot. Removed
// keys remain negative after orderIndex's pointer/UID check, but must be
// reclaimed before the next discovery pass to avoid accumulating old keys.
static void removeOrder(int i){
 nativeOrders[i]=nativeOrders[--nativeCount];
 if(i<nativeCount)advancedObjects.add(nativeOrders[i].p,nativeOrders[i].id,uint32_t(i+1));
 advancedIndexDirty=true;
}
static void refreshAdvancedIndex(){
 if(!advancedIndexDirty)return;
 advancedObjects.clear();
 for(int i=0;i<nativeCount;++i)advancedObjects.add(nativeOrders[i].p,nativeOrders[i].id,uint32_t(i+1));
 advancedIndexDirty=false;
}
static void finishUnloadFollowup(const UnloadPassenger&r,int frame){
 (void)frame; // Receipt cancellation is state-driven, not frame-age-driven.
 if(!r.followTicket)return;
 gateway::Receipt rec{};gateway::Intent intent{match,r.followQueuedAt,r.id,r.followTarget,0};
 gateway::planned(rec,r.followTicket,intent);rec.queuedAt=r.followQueuedAt;rec.owner=taskarbiter::Owner::Unload;
 if(r.followObserved){rec.phase=gateway::Phase::Observed;rec.observedAt=sampleClock(sh);}
 else {rec.phase=gateway::Phase::Cancelled;rec.failure=gateway::Failure::Superseded;++snap.receiptCancelled;}
 missionObserver.dismissTicket(match,r.followTicket);recordReceipt(rec);
 actorLeaseArbiter.release(match,r.id,r.followTicket);
}
static void cancelUnloadPassenger(uint32_t p){for(int i=0;i<unloadCount;)
 if(unloadPassengers[i].p==p){finishUnloadFollowup(unloadPassengers[i],get<int>(0xA8ED84));unloadPassengers[i]=unloadPassengers[--unloadCount];}
 else ++i;}
static void cancelNative(uint32_t p,bool manual=true,bool pauseMagnetron=true){
 nativebeam::forget(get<uint32_t>(p+0x10),p);
 // Existing input cancellation yields execution, but preserves the chosen
 // stance. Observe manual arrival before considering idle restoration.
 if(auto*e=unitStanceOverrides.findMutable({p,get<uint32_t>(p+0x10)},get<uint32_t>(p+0x21C),match)){
  e->force=e->waiting=false;e->manualWait=true;e->manualAt=sampleClock(sh);e->manual=manualVersions.get(e->unit.id);
 }
 // If the original Ctrl+D has already unloaded the transporter, its
 // passenger roster may still await the next admission tick. Retain that
 // pending handoff while moving this now-empty transport. An interruption
 // with passengers still aboard cancels only the unstarted unload.
 const uint32_t carrierID=get<uint32_t>(p+0x10);
 if(queuedUnload.find(p,carrierID)<0||get<int>(p+0x114)>0)
  queuedUnload.cancel(p,carrierID);
 if(manual)releaseSticky(p);
 if(pauseMagnetron)pauseGlobalMagnetron(p);
 cancelBurst(get<uint32_t>(p+0x10));cancelDodge(get<uint32_t>(p+0x10));cancelOreJob(p);cancelLoadingJobs(p);int i=orderIndex(p);if(i>=0)removeOrder(i);for(i=0;i<unloadCount;)
 // Transport commands must not cancel the passengers' independent post-ejection jobs.
 if(unloadPassengers[i].p==p){finishUnloadFollowup(unloadPassengers[i],get<int>(0xA8ED84));unloadPassengers[i]=unloadPassengers[--unloadCount];}
 else ++i;}
static void cancelAutomatic(uint32_t p){nativebeam::forget(get<uint32_t>(p+0x10),p);queuedUnload.cancel(p,get<uint32_t>(p+0x10));releaseSticky(p);cancelBurst(get<uint32_t>(p+0x10));cancelDodge(get<uint32_t>(p+0x10));
 cancelOreJob(p);cancelLoadingJobs(p);int i=orderIndex(p);if(i>=0)removeOrder(i);
 // Keep a release record until a native Guard can follow a tool-issued Sleep.
 // Manual click paths still use cancelNative because their own order takes over.
 for(i=0;i<unloadCount;++i)if(unloadPassengers[i].p==p)unloadPassengers[i].cancelled=true;
}
// Registers a new explicit intent only after its native event is accepted.
static bool nativeOutgoing(uint32_t p,int mission,uint32_t packedCell,uint32_t target,uint32_t destination,uint32_t bindings){
 if(!nativeReady()||!own(p,lastHouse))return false;
 int k=kind(p),cx=int(packedCell%1000),cy=int(packedCell/1000);
 bool mag=(bindings&pointerinput::Magnetron)&&(sh->flags&MagnetronInput)&&!pureMagnetronDrop(p);
 if(!manualVersions.trackable(get<uint32_t>(p+0x10))||(!(bindings&pointerinput::Advanced)||!(sh->flags&AdvancedInput))&&!mag||(mag?!rawMagnetron(p):!featureObjectAllowed(featuretypes::AdvancedAttack,p))||(k!=1&&k!=2)||get<bool>(p+0x1C8)||get<uint32_t>(p+0x11C)||target||
  (mission!=2&&mission!=29)||cx<=0||cy<=0||cx>=512||cy>=512||!rawArmed(p))return false;
 int previous=orderIndex(p);if(previous>=0)removeOrder(previous);if(nativeCount>=nativeorders::MaxOrders)return false;
 auto&o=nativeOrders[nativeCount++];o={};o.p=p;o.id=get<uint32_t>(p+0x10);o.mode=mag?planner::MagnetronMove:planner::OrdinaryMove;
 o.enhancedAcquisition=(bindings&pointerinput::Advanced)&&(sh->flags&AdvancedInput)&&featureObjectAllowed(featuretypes::AdvancedAttack,p);
 o.token=manualVersions.get(o.id);o.cell=o.nearest=packedCell;o.gx=cx*256+128;o.gy=cy*256+128;
 advancedObjects.add(p,o.id,uint32_t(nativeCount));snap.advancedUnits=nativeCount;
 o.progress.begin(get<int>(p+0x9C),get<int>(p+0xA0),get<int>(0xA8ED84));o.sentFrame=get<int>(0xA8ED84);return true;
}
static bool nativeEnemy(uint32_t p,uint32_t house){
 if(!live(p)||kind(p)<0)return false;uint32_t owner=get<uint32_t>(p+0x21C);if(owner<0x10000||owner==house)return false;uint32_t country=get<uint32_t>(owner+0x34);if(country<0x10000||get<bool>(country+0x1A6))return false;
 int idx=get<int>(owner+0x30);return idx>=0&&idx<32&&!(get<uint32_t>(house+0x5788)&(1u<<idx));
}
static bool unloadBuildingCandidate(uint32_t p,uint32_t house,bool engineer){
 if(!engineer)return nativeEnemy(p,house);
 if(!live(p)||kind(p)!=3)return false;uint32_t owner=get<uint32_t>(p+0x21C);if(owner<0x10000||owner==house)return false;
 int index=get<int>(owner+0x30);return index>=0&&index<32&&!(get<uint32_t>(house+0x5788)&(1u<<index));
 // Neutral capturable tech structures are legal too; MouseOverObject remains
 // authoritative. Do not attempt friendly repair or bypass Capturable.
}
static bool unloadExit(const UnloadPassenger&r,int mission,int frame){
 if(mission!=7)return false;uint32_t destination=get<uint32_t>(r.p+0x5A4);
 return destination==r.carrier||(r.mode==0&&!destination&&!get<uint32_t>(r.p+0x2B4)&&frame-r.landedFrame<=unloadpolicy::ScatterFrames);
}
static void observeUnloadRoster(uint32_t house,int frame,DWORD now){
 if(!(sh->flags&SmartUnloadOrders)||snap.chat){recentPassengerCount=0;return;}
 if(indexedFrame!=frame)return; // incomplete identity sample: retain history until retry
 // No 16K passenger walk on every game frame (which can exceed 800Hz).
 // The explicit Ctrl+D command independently gathers its own latest cohort.
 if(lastUnloadHistoryTick&&DWORD(now-lastUnloadHistoryTick)<33)return;
 static RecentPassenger staged[nativeorders::MaxPassengers];
 int stagedCount=recentPassengerCount;
 const auto collect=[&]()->bool{
 Vec inf{};if(!sampleRoster(0xA83DE8,inf))return false;
 const auto passengers=nativePassengerView(inf);
 std::memcpy(staged,recentPassengers,sizeof(RecentPassenger)*stagedCount);
 for(int n=0;n<stagedCount;){auto&r=staged[n];
  const bool expired=DWORD(now-r.tick)>1500||frame<r.frame;
  const bool present=worldObjects.contains(r.p);
  uint32_t uid=0;const bool known=present&&read(r.p+0x10,&uid,sizeof uid);
  if(expired||!present||manualVersions.get(r.id)!=r.token||(known&&uid!=r.id))
   r=staged[--stagedCount];
  else ++n; // Unreadable UID is not proof the prior Ctrl+D passenger vanished.
 }
 static unloadpolicy::RosterLookup<nativeorders::MaxPassengers> history;history.clear();
 for(int n=0;n<stagedCount;++n)history.add(staged[n].p,n);
 for(int n=0;n<passengerRosterCount(passengers,inf);++n){uint32_t p=passengerRosterPointer(passengers,inf,n);if(!p)continue;uint32_t carrier=passengerRosterCarrier(passengers,p,n);
  // Normal loaded passengers must be remembered too. 0x83 is an
  // exceptional vehicle state used by EjectAssist; requiring it here
  // left ordinary Ctrl+D with no pre-ejection passenger history.
  if(!carrier||!worldObjects.contains(carrier)||!own(carrier,house)||kind(carrier)!=2||
     !featureObjectAllowed(featuretypes::UnloadTransport,carrier)||get<uint32_t>(p+0x21C)!=house||
     !featureObjectAllowed(featuretypes::UnloadPassenger,p))continue;
  uint32_t uid=0,carrierUID=0;
  if(!read(p+0x10,&uid,sizeof uid)||!read(carrier+0x10,&carrierUID,sizeof carrierUID)||!uid||!carrierUID)continue;
  int at=history.find(p);
  if(at<0){if(stagedCount==nativeorders::MaxPassengers)continue;at=stagedCount++;history.add(p,at);}
  staged[at]={p,uid,carrier,carrierUID,typeOf(carrier,2),manualVersions.get(uid),now,frame};
 }
 return true;
 };
 if(runtimeDirectActions){if(!collect())return;}
 else {SampleReadScope sample;if(!sample||!collect()||!sample.complete())return;}
 recentPassengerCount=stagedCount;
 std::memcpy(recentPassengers,staged,sizeof(RecentPassenger)*stagedCount);
 lastUnloadHistoryTick=now;
}
// Build one carrier-keyed roster per admission tick. A large selected cohort
// must not rescan every infantry object once for each selected transport.
// Loaded passengers are alive but in limbo/off-map; own() deliberately means
// a live on-map actor. Keep their identity/owner/life checks without applying
// that map-presence gate until they have actually left the carrier.
static bool unloadPassengerEligible(uint32_t p,uint32_t house){
 return p&&worldObjects.contains(p)&&kind(p)==1&&get<uint32_t>(p+0x21C)==house&&
  get<int>(p+0x6C)>0&&
  // Loaded infantry is often Limbo/inactive until the engine ejects each one.
  // Enrollment must not be restricted to the first currently active exit.
  (get<uint32_t>(p+0x11C)||get<bool>(p+0x74)&&live(p));
}
// Every carrier commits its Ctrl+D roster atomically: unknown later
// passengers block the entire admission instead of creating a one-person job.
// 0 unknown, -1 confirmed invalid, 1 eligible (loaded/limbo allowed).
static int unloadPassengerKnowledge(uint32_t p,uint32_t house,uint32_t&id,uint32_t&carrier,bool local=false){
 id=carrier=0;if(!p)return -1;
 if(local?!localRosterProves(p):!worldObjects.contains(p))return local?0:-1;
 uint32_t vt=0,owner=0;int hp=0;uint8_t onMap=0,alive=0,limbo=0;
 if(!read(p,&vt,sizeof vt)||!read(p+0x10,&id,sizeof id)||
    !read(p+0x11C,&carrier,sizeof carrier)||!read(p+0x21C,&owner,sizeof owner)||
    !read(p+0x6C,&hp,sizeof hp)||!read(p+0x74,&onMap,sizeof onMap)||
    !read(p+0x90,&alive,sizeof alive)||!read(p+0x81,&limbo,sizeof limbo))return 0;
 if(vt!=0x7EB058u||!id||owner!=house||hp<=0)return -1;
 if(!carrier&&(!onMap||!alive||limbo))return -1;
 return 1;
}
struct UnloadRosterEntry {uint32_t carrier,pointer,id,token;int history=-1;};
static UnloadRosterEntry unloadRoster[nativeorders::MaxPassengers*3];static UnloadRosterEntry unloadRosterScratch[nativeorders::MaxPassengers*3];static int unloadRosterCount;
static bool buildUnloadAdmissionRoster(uint32_t house,bool local=false){
 unloadRosterCount=0;
 const auto collect=[&]()->bool{
 // A click-scoped frozen cohort owns the carrier's initial passengers.
 // Determine coverage before touching the live infantry vector. The native
 // cargo chain and frozen UID/manual-token checks still run at admission.
 static unloadpolicy::RosterLookup<nativeorders::MaxPassengers> frozenCarriers;frozenCarriers.clear();
 for(int n=0;n<frozenUnloadCount;++n){const auto&r=frozenUnloadPassengers[n];
  if(queuedUnload.find(r.carrier,r.carrierID)>=0)frozenCarriers.add(r.carrier,n);
 }
 bool discover=!local&&(!runtimeDirectActions||!queuedUnload.count);
 for(int n=0;!local&&!discover&&n<queuedUnload.count;++n)
  discover=frozenCarriers.find(queuedUnload.carriers[n].pointer)<0;
 if(discover){
  Vec inf{};if(!sampleRoster(0xA83DE8,inf))return false;
  const auto passengers=nativePassengerView(inf);
  for(int n=0;n<passengerRosterCount(passengers,inf)&&unloadRosterCount<nativeorders::MaxPassengers;++n){
   uint32_t p=passengerRosterPointer(passengers,inf,n),carrier=passengerRosterCarrier(passengers,p,n);
   if(!carrier||frozenCarriers.find(carrier)>=0||!worldObjects.contains(carrier)||
      queuedUnload.find(carrier,get<uint32_t>(carrier+0x10))<0||!unloadPassengerEligible(p,house)||
      !featureObjectAllowed(featuretypes::UnloadPassenger,p))continue;
   const uint32_t id=get<uint32_t>(p+0x10);
   unloadRoster[unloadRosterCount++]={carrier,p,id,manualVersions.get(id),-1};
  }
 }
 for(int n=0;!local&&n<recentPassengerCount&&unloadRosterCount<nativeorders::MaxPassengers*3;++n){const auto&r=recentPassengers[n];
  if(frozenCarriers.find(r.carrier)<0&&queuedUnload.find(r.carrier,r.carrierID)>=0)
   unloadRoster[unloadRosterCount++]={r.carrier,r.p,r.id,r.token,n};
 }
 // Negative index -2-n is a frozen record, never subject to 1500ms expiry.
 for(int n=0;n<frozenUnloadCount&&unloadRosterCount<nativeorders::MaxPassengers*3;++n){const auto&r=frozenUnloadPassengers[n];
  if(queuedUnload.find(r.carrier,r.carrierID)>=0)
   unloadRoster[unloadRosterCount++]={r.carrier,r.p,r.id,r.token,-n-2};
 }
 return true;
 };
 bool collected=false;
 if(runtimeDirectActions||local)collected=collect();
 else {SampleReadScope sample;collected=sample&&collect()&&sample.complete();}
 if(!collected||!unloadpolicy::radixSortRoster(unloadRoster,unloadRosterScratch,unloadRosterCount)){
  unloadRosterCount=0;
  return false;
 }
 return true;
}
// A Ctrl+D command may arrive after the game's native D began deploying.
// Reject stale/foreign carriers, not the transport's own unload-in-progress
// state; otherwise the queued command is acknowledged then discarded next tick.
// Three-state admission for an already-accepted Ctrl+D request.
//  1: native fields prove an eligible carrier
//  0: unreadable or query unavailable; do NOT retire the player's intent
// -1: complete roster/fields prove replacement, death or manual takeover
static int unloadCarrierKnowledge(const unloadadmission::Carrier&task,uint32_t house,bool local=false){
 const uint32_t p=task.pointer;
 if(!p)return -1;
 if(local?!localRosterProves(p):!worldObjects.contains(p))return local?0:-1;
 uint32_t id=0,vt=0,owner=0,carried=0;int hp=0,cargo=0;
 uint8_t map=0,alive=0,limbo=1;
 if(!read(p+0x10,&id,sizeof id)||!read(p,&vt,sizeof vt)||
    !read(p+0x21C,&owner,sizeof owner)||!read(p+0x6C,&hp,sizeof hp)||
    !read(p+0x114,&cargo,sizeof cargo)||!read(p+0x11C,&carried,sizeof carried)||
    !read(p+0x74,&map,sizeof map)||!read(p+0x90,&alive,sizeof alive)||
    !read(p+0x81,&limbo,sizeof limbo))return 0;
 if(id!=task.id||vt!=0x7F5C70u||owner!=house||hp<=0||!map||!alive||limbo||carried)return -1;
 if(!unloadadmission::retainAfterCarrierMove(task.token,manualVersions.get(task.id),cargo))return -1;
 // A failed optional TypeID/feature-query observation cannot establish death
 // or cancellation. Retain the request until the missing facts are available.
 if(!featureObjectAllowed(featuretypes::UnloadTransport,p))return 0;
 return 1;
}
static bool unloadCarrierEligible(uint32_t p,uint32_t house,bool local=false){return p&&(local?localRosterProves(p):worldObjects.contains(p))&&own(p,house)&&live(p)&&kind(p)==2&&featureObjectAllowed(featuretypes::UnloadTransport,p)&&!get<uint32_t>(p+0x11C);}
static int smartUnloadNow(uint32_t house,uint32_t p,bool firstAttempt=true,bool chainOnly=false){
 if(!unloadCarrierEligible(p,house,chainOnly))return 0;
 const int frame=get<int>(0xA8ED84);const DWORD now=sampleClock(sh);
 int cargoCount=0;uint32_t nativeCarrierID=0;
 if(!read(p+0x114,&cargoCount,sizeof cargoCount)||!read(p+0x10,&nativeCarrierID,sizeof nativeCarrierID))return -6;
 if(cargoCount<0||cargoCount>256||!nativeCarrierID)return -6;
 static uint32_t roster[nativeorders::MaxPassengers];int count=0;uint32_t previous=0;
 auto*begin=std::lower_bound(unloadRoster,unloadRoster+unloadRosterCount,p,[](const UnloadRosterEntry&r,uint32_t carrier){return r.carrier<carrier;});
 auto*rosterEnd=std::upper_bound(begin,unloadRoster+unloadRosterCount,p,[](uint32_t carrier,const UnloadRosterEntry&r){return carrier<r.carrier;});
 bool frozenCohort=false;
 for(auto*at=begin;at<rosterEnd;++at)if(at->history<=-2)frozenCohort=true;
 // Without a click-scoped frozen cohort, a local admission may prove only
 // an intact native cargo chain. Never infer an already-ejected passenger.
 if(chainOnly&&!frozenCohort){
  uint8_t unloading=0;int mission=0,queued=0;
  if(!firstAttempt||cargoCount==0||cargoCount>64||
     !read(p+0x1C8,&unloading,sizeof unloading)||!read(p+0xAC,&mission,sizeof mission)||
     !read(p+0xB4,&queued,sizeof queued)||unloading||mission==16||queued==16)return -6;
 }
 for(auto*at=begin;at<rosterEnd;++at){uint32_t q=at->pointer;
  if(q==previous)continue;
  uint32_t uid=0,carrier=0;const int known=unloadPassengerKnowledge(q,house,uid,carrier,chainOnly);
  if(!known)return -6; // Unknown later passenger must not be dropped.
  if(known<0||uid!=at->id||manualVersions.get(at->id)!=at->token||
     !featureObjectAllowed(featuretypes::UnloadPassenger,q))continue;
  if(at->history>=0){const auto&old=recentPassengers[at->history];
   if(old.carrierID!=nativeCarrierID||old.carrierType!=typeOf(p,2)||DWORD(now-old.tick)>1500||frame<old.frame||carrier)continue;
  }else if(at->history<=-2){
   int index=-at->history-2;
   if(index>=frozenUnloadCount)continue;
   const auto&saved=frozenUnloadPassengers[index];
   if(saved.id!=uid||saved.carrierID!=nativeCarrierID||saved.carrierType!=typeOf(p,2)||
      saved.token!=manualVersions.get(uid)||frame<saved.frame||carrier)continue;
  }else if(carrier!=p)continue;
  if(count==nativeorders::MaxPassengers)return -6;
  previous=q;roster[count++]=q;
 }
  // Native cargo chain contains the entire load even while later occupants
 // remain inactive/limbo. Supplement the infantry inventory once per carrier
 // admission; do not turn a partial active-unit sample into a one-person job.
 if(cargoCount>0){
  uint32_t q=0;if(!read(p+0x118,&q,sizeof q))return -6;
  if(chainOnly&&!frozenCohort&&!q)return -6;
  // A transport can contain vehicles only, or have no infantry-chain head
  // while vanilla Deploy is still pending. Issue at most one native Deploy,
  // but retain the Ctrl+D queue until a complete passenger handoff exists.
  const bool awaitingNativeRoster=!q&&!count;
  uint32_t seen[256]{};int scanned=0;
  while(!awaitingNativeRoster&&q&&scanned<cargoCount){
   uint32_t id=0,carrier=0,vt=0;
   if(!read(q,&vt,sizeof vt))return -6;
   int known=0;
   if(vt==0x7EB058u){
    known=unloadPassengerKnowledge(q,house,id,carrier,chainOnly);
   }
   else {
    // The native cargo chain contains vehicles as well as infantry. Visit
    // every link, but create post-ejection work only for actual infantry.
    if(!read(q+0x10,&id,sizeof id)||!read(q+0x11C,&carrier,sizeof carrier))return -6;
    known=id? -1:0;
   }
   if(!known)return -6;
   if(carrier!=p)break;
   if(known<0&&vt==0x7EB058u)break; // Proven-invalid infantry, not vehicle cargo.
   bool duplicate=false;for(int k=0;k<scanned;++k)if(seen[k]==q){duplicate=true;break;}
   if(duplicate)break;
   seen[scanned++]=q;
   const bool eligible=known>0&&featureObjectAllowed(featuretypes::UnloadPassenger,q);
   if(chainOnly&&!frozenCohort&&known>0&&!eligible)return -6;
   if(eligible){
    const uint32_t token=manualVersions.get(id);
    // The roster is ordered by (carrier,pointer,history). Never walk all
    // passengers again for every native cargo link; check *all* duplicate
    // records for the same pointer to preserve mismatched-token rejection.
    auto*same=unloadpolicy::firstRosterPointer(begin,rosterEnd,q);
    bool frozenMember=false;
    for(auto*at=same;at<rosterEnd&&at->pointer==q;++at){
     if(at->id!=id||at->token!=token)return -6;
     frozenMember|=at->history<=-2;
    }
    // Units boarded AFTER the original Ctrl+D never inherit its follow-up.
    if(frozenCohort&&!frozenMember){uint32_t next=0;
     if(!read(q+0x30,&next,sizeof next))return -6;
     q=next;continue;
    }
    bool enrolled=false;for(int k=0;k<count;++k)if(roster[k]==q){enrolled=true;break;}
    if(!enrolled){if(count==nativeorders::MaxPassengers)return -6;roster[count++]=q;}
   }
   uint32_t next=0;if(!read(q+0x30,&next,sizeof next))return -6;
   q=next;
  }
  // Validate every native link, including the final null tail.
  if(!awaitingNativeRoster&&(scanned!=cargoCount||q))return -6;
 }
 const bool loaded=cargoCount>0;
  // Missing infantry is not proof of an empty transport: it may carry tanks,
 // or the infantry list may lag native D. Issue at most one ordinary Deploy
 // on initial admission, but retain this Ctrl+D for later passenger enrolment.
 // Return 2 means "native event issued, passenger admission still pending".
 if(!count){
  if(chainOnly||frozenCohort)return -6;
  if(!loaded||!firstAttempt||get<bool>(p+0x1C8)||get<int>(p+0xAC)==16||get<int>(p+0xB4)==16)return -6;
  return nativeMission(house,get<uint32_t>(p+0x10),16,0,0,0,0,0,taskarbiter::Owner::Unload)?2:-6;
 }
 int replace=0;for(int j=0;j<unloadCount;++j)if(unloadPassengers[j].p==p||unloadPassengers[j].carrier==p)++replace;
 if(count>nativeorders::MaxPassengers-unloadCount+replace)return -6;
 // Queue acceptance is separate from this native Deploy. Existing active
 // unload and empty historical carriers never receive a second Deploy.
 // Original D can already have initiated unloading. Never queue a second
 // native Deploy while its in-progress state is present.
 if(loaded&&firstAttempt&&!get<bool>(p+0x1C8)&&get<int>(p+0xAC)!=16&&get<int>(p+0xB4)!=16&&
    !nativeMission(house,get<uint32_t>(p+0x10),16,0,0,0,0,0,taskarbiter::Owner::Unload))return -6;
 // A NEW Ctrl+D supersedes this carrier's prior unload episode. Moving
 // the carrier does not; the passenger's own manual order does.
 for(int j=0;j<unloadCount;)if(unloadPassengers[j].carrier==p){
  finishUnloadFollowup(unloadPassengers[j],frame);
  unloadPassengers[j]=unloadPassengers[--unloadCount];
 }else ++j;
 cancelNative(p);
 for(int j=0;j<count;++j){uint32_t q=roster[j];auto&r=unloadPassengers[unloadCount++];r={};r.job=++unloadJobSerial;r.p=q;r.id=get<uint32_t>(q+0x10);r.carrier=p;r.carrierID=get<uint32_t>(p+0x10);r.carrierType=typeOf(p,2);r.frame=frame;r.manualToken=manualVersions.get(r.id);}
 return 1;
}
static int smartUnload(uint32_t house,bool candidateOnly=false){
 if(!(sh->flags&SmartUnloadOrders)||!loadInterfaces())return -12;
 if(!simulationReady()||get<bool>(0xA8BC60+25))return -11;
 const DWORD now=sampleClock(sh);queuedUnload.begin(match,house,now);
 static unloadadmission::Carrier candidates[unloadadmission::Capacity];static unloadpolicy::RosterLookup<unloadadmission::Capacity> selected;selected.clear();
 static unloadpolicy::RosterLookup<nativeorders::MaxPassengers> recent;recent.clear();
 const int frame=get<int>(0xA8ED84);
 for(int n=0;!candidateOnly&&n<recentPassengerCount;++n){const auto&r=recentPassengers[n];
  if(DWORD(now-r.tick)<=1500&&frame>=r.frame)recent.add(r.carrier,n);
 }
 static unloadpolicy::RosterLookup<nativeorders::MaxPassengers> active;active.clear();
 for(int n=0;n<unloadCount;++n)if(unloadPassengers[n].mode==0)
  active.add(unloadPassengers[n].carrier,n);
 int count=0,added=0,ongoing=0;Vec v=vec(0xA8ECB8);
 if(candidateOnly&&(v.count<=0||v.count>64))return -30;
 for(int n=0;n<v.count;++n){uint32_t p=item(v,n);
  if(candidateOnly&&(!p||!worldObjects.contains(p)))return -30;
  if(!unloadCarrierEligible(p,house)||selected.find(p)>=0)continue;
  uint32_t id=get<uint32_t>(p+0x10);int old=recent.find(p);
  const int cargo=get<int>(p+0x114);
  const uint32_t token=manualVersions.get(id);
  const int pending=queuedUnload.find(p,id),working=active.find(p);
  if((pending>=0&&queuedUnload.carriers[pending].token==token&&queuedUnload.carriers[pending].frozen)||
     (working>=0&&unloadPassengers[working].carrierID==id&&
      (cargo<=0||get<bool>(p+0x1C8)||get<int>(p+0xAC)==16||get<int>(p+0xB4)==16))){
   ++ongoing;continue;
  }
  if(candidateOnly&&!cargo){
   const uint32_t type=typeOf(p,2);
   if(type&&get<int>(type+0x5E0)>0)return -30;
  }
  if(cargo<=0&&(old<0||recentPassengers[old].carrierID!=id||recentPassengers[old].carrierType!=typeOf(p,2)))continue;
  if(count==unloadadmission::Capacity)return -42;
  selected.add(p,count);candidates[count++]={p,id,token};
  if(pending<0)++added;
 }
 if(candidateOnly&&!count&&!ongoing)return -30;
 // Preflight the whole request; never report a silently truncated prefix.
 if(added>unloadadmission::Capacity-queuedUnload.count)return -42;
 for(int n=0;n<count;++n)queuedUnload.add(candidates[n]);
 // Latch the passenger identities at the command boundary, not one frame
 // later: native D may unlink their carrier before admissionTick runs.
 // This only remembers members of the explicitly selected own transports;
 // all UID/manual-command/owner/filter checks still run at admission.
 if(count&&!candidateOnly){
  const auto capture=[&](SampleReadScope* sample)->bool{
   Vec inf{};if(!sampleRoster(0xA83DE8,inf))return false;
   const auto passengers=nativePassengerView(inf);
   static RecentPassenger staged[nativeorders::MaxPassengers];
   int stagedCount=recentPassengerCount;
   std::memcpy(staged,recentPassengers,sizeof(RecentPassenger)*stagedCount);
   static unloadpolicy::RosterLookup<nativeorders::MaxPassengers> tracked;tracked.clear();
   for(int n=0;n<stagedCount;++n)tracked.add(staged[n].p,n);
   for(int n=0;n<passengerRosterCount(passengers,inf);++n){uint32_t q=passengerRosterPointer(passengers,inf,n);if(!q)continue;
   uint32_t carrier=passengerRosterCarrier(passengers,q,n);
   if(selected.find(carrier)<0||!unloadPassengerEligible(q,house)||!featureObjectAllowed(featuretypes::UnloadPassenger,q))continue;
   const uint32_t id=get<uint32_t>(q+0x10),carrierID=get<uint32_t>(carrier+0x10);
   int at=tracked.find(q);
   if(at<0){if(stagedCount==nativeorders::MaxPassengers)continue;at=stagedCount++;tracked.add(q,at);}
   staged[at]={q,id,carrier,carrierID,typeOf(carrier,2),manualVersions.get(id),now,frame};
   }
   if(!sample||sample->complete()){
    // Publish only an all-or-nothing click cohort. Keep still-pending other
    // carriers; a fresh Ctrl+D supersedes only its selected carrier identities.
    static RecentPassenger cohort[nativeorders::MaxPassengers];
    static unloadpolicy::RosterLookup<nativeorders::MaxPassengers> seen;
    seen.clear();int cohortCount=0;bool complete=true;
    auto append=[&](const RecentPassenger&r)->bool{
     int old=seen.find(r.p);
     if(old>=0){const auto&prior=cohort[old];
      return prior.id==r.id&&prior.carrier==r.carrier&&prior.token==r.token;
     }
     if(cohortCount>=nativeorders::MaxPassengers||!seen.add(r.p,cohortCount))return false;
     cohort[cohortCount++]=r;return true;
    };
    for(int n=0;n<frozenUnloadCount;++n){const auto&r=frozenUnloadPassengers[n];
     if(queuedUnload.find(r.carrier,r.carrierID)>=0&&selected.find(r.carrier)<0&&!append(r)){complete=false;break;}
    }
    // Staged history includes already-ejected passengers, while the sealed
    // infantry roster contributes everyone still aboard at the click boundary.
    for(int n=0;complete&&n<stagedCount;++n){const auto&r=staged[n];
     if(selected.find(r.carrier)<0)continue;
     uint32_t uid=0,carrier=0;
     int known=unloadPassengerKnowledge(r.p,house,uid,carrier);
     if(!known){complete=false;break;}
     if(known<0||uid!=r.id||(carrier&&carrier!=r.carrier)||
        manualVersions.get(uid)!=r.token||
        get<uint32_t>(r.carrier+0x10)!=r.carrierID)continue;
     if(!append(r)){complete=false;break;}
    }
    if(complete&&(!sample||sample->complete())){
     for(int n=0;n<cohortCount;++n){
      const auto&r=cohort[n];
      const int at=queuedUnload.find(r.carrier,r.carrierID);
      if(at>=0)queuedUnload.carriers[at].frozen=true;
     }
     frozenUnloadCount=cohortCount;
     std::memcpy(frozenUnloadPassengers,cohort,sizeof(RecentPassenger)*cohortCount);
     recentPassengerCount=stagedCount;
     std::memcpy(recentPassengers,staged,sizeof(RecentPassenger)*stagedCount);
    }
   }
   return true;
  };
  if(runtimeDirectActions)capture(nullptr);
  else {SampleReadScope sample;if(sample)capture(&sample);}
 }
 return count+ongoing;
}
static void smartUnloadAdmissionTick(uint32_t house,int frame,int&budget,bool candidateOnly=false){
 const DWORD now=sampleClock(sh);
 if(!(sh->flags&SmartUnloadOrders)||queuedUnload.epoch!=match||queuedUnload.house!=house){queuedUnload.clear();return;}
 // Complete identity index gates only global discovery. Local admission
 // uses the original click cohort or a fully checked intact cargo chain.
 if(!candidateOnly&&!unloadpolicy::completeIdentityIndex(indexedFrame,frame))return;
 if(!queuedUnload.count||(!candidateOnly&&queuedUnload.frame==frame)||!loadInterfaces()||!simulationReady()||get<bool>(0xA8BC60+25))return;
 if(candidateOnly){
  static uint32_t lastMatch=0,lastAt=0;static int lastFrame=-1;
  if(lastMatch==match&&(lastFrame==frame||DWORD(now-lastAt)<16))return;
  lastMatch=match;lastFrame=frame;lastAt=now;
 }
 queuedUnload.reindex();
 if(budget<=0||!outgoingRoom())return;
 // Reserve delivery room for passengers already on the ground. Enlarging
 // carrier storage must not starve their follow-up commands until timeout.
 int admissionBudget=std::min(budget,nativeorders::EventBudget);
 if(unloadCount)admissionBudget=std::min(admissionBudget,outgoingRoom()/2);
 if(admissionBudget<=0)return;
 if(!candidateOnly)queuedUnload.frame=frame;
 if(!buildUnloadAdmissionRoster(house,candidateOnly))return;
 int todo=std::min(queuedUnload.count,candidateOnly?2:nativeorders::WorkPerFrame);
 while(todo--&&queuedUnload.count&&budget>0&&admissionBudget>0&&outgoingRoom()){
  if(queuedUnload.cursor>=queuedUnload.count)queuedUnload.cursor=0;
  int at=queuedUnload.cursor++;auto task=queuedUnload.carriers[at];
  if(candidateOnly&&task.attempted&&!task.frozen)continue;
  const int knowledge=unloadCarrierKnowledge(task,house,candidateOnly);
  if(knowledge<0){queuedUnload.remove(at);continue;}
  if(!knowledge)continue; // Missing page is not a completed Ctrl+D.
  // A missing passenger page must not consume the one native Deploy attempt.
  // Remember a confirmed Deploy so a later attempt does not send it again.
  executionproof::LocalPairScope localScope(localExecutionPair,candidateOnly?
   executionproof::LocalPair{{task.id,task.pointer},{}}:executionproof::LocalPair{});
  const int result=smartUnloadNow(house,task.pointer,!task.attempted,candidateOnly);
  if(result==2){
   if(!task.attempted){queuedUnload.carriers[at].attempted=true;queuedUnload.carriers[at].attemptedAt=now;}
   queuedUnload.lastProgress=now;--budget;--admissionBudget;
  }else if(result==1){
   queuedUnload.cancel(task.pointer,task.id);queuedUnload.lastProgress=now;--budget;--admissionBudget;
  }
  // A result without a native Deploy or an enrolled cohort may be retried.
 }
}
static void watchEjections(uint32_t house,int frame){
 snap.ejectWatched=0;if(!(sh->flags&EjectAssist))return;
 auto rebuildWatched=[&]{
  watchedPassengers.clear();
  for(int i=0;i<unloadCount;++i)watchedPassengers.add(unloadPassengers[i].p,unloadPassengers[i].id);
 };
 rebuildWatched();
 static UnloadPassenger pending[nativeorders::MaxPassengers];
 static ObjectIndex pendingIndex;
 pendingIndex.clear();int pendingCount=0,observed=0;
 // Passengers in the same transport share one complete carrier observation
 // during discovery. A failed read leaves the carrier eligible for retry.
 struct CarrierFacts {uint32_t id,type;bool eligible;};
 static CarrierFacts carriers[nativeorders::MaxPassengers];
 static unloadpolicy::RosterLookup<nativeorders::MaxPassengers> carrierLookup;
 carrierLookup.clear();
 const auto observeCarrier=[&](uint32_t carrier,CarrierFacts&facts){
  const int at=carrierLookup.find(carrier);
  if(at>=0){facts=carriers[at];return true;}
  uint32_t vt=0,owner=0;int hp=0;
  uint8_t eject=0,onMap=0,alive=0,limbo=1;
  if(!read(carrier,&vt,sizeof vt)||!read(carrier+0x10,&facts.id,sizeof facts.id)||
     !read(carrier+0x21C,&owner,sizeof owner)||!read(carrier+0x6C,&hp,sizeof hp)||
     !read(carrier+0x74,&onMap,sizeof onMap)||!read(carrier+0x90,&alive,sizeof alive)||
     !read(carrier+0x81,&limbo,sizeof limbo)||!read(carrier+0x83,&eject,sizeof eject)||
     !read(carrier+0x6C4,&facts.type,sizeof facts.type))return false;
  facts.eligible=vt==0x7F5C70u&&facts.id&&owner==house&&hp>0&&onMap&&alive&&!limbo&&eject;
  const unsigned slot=carrierLookup.count;
  if(carrierLookup.add(carrier,int(slot)))carriers[slot]=facts;
  return true;
 };
 const auto collect=[&]()->bool{
 Vec inf{};if(!sampleRoster(0xA83DE8,inf))return false;
 const auto passengers=nativePassengerView(inf,true);
 for(int j=0;j<passengerRosterCount(passengers,inf);++j){
  const uint32_t p=passengerRosterPointer(passengers,inf,j);if(!p||!worldObjects.contains(p))continue;
  uint32_t owner=0,carrier=0;
  // No default-zero owner/carrier can justify a new ejection ticket.
  if(!read(p+0x21C,&owner,sizeof owner))continue;
  if(passengers)carrier=passengers.links[j].carrier;
  else if(!read(p+0x11C,&carrier,sizeof carrier))continue;
  if(owner!=house||!carrier||!nativeMember(carrier)||
     !featureObjectAllowed(featuretypes::EscapePassenger,p))continue;
  CarrierFacts facts{};
  if(!observeCarrier(carrier,facts)||!facts.eligible||
     !featureTypeAllowed(featuretypes::EscapeTransport,facts.type))continue;
  ++observed;
  if(watchedPassengers.contains(p)||pendingIndex.contains(p)||
     pendingCount>=nativeorders::MaxPassengers)continue;
  uint32_t id=0,vt=0;
  if(!read(p,&vt,sizeof vt)||!read(p+0x10,&id,sizeof id)||vt!=0x7EB058u||!id||facts.type<0x10000)continue;
  auto&r=pending[pendingCount++];r={};r.p=p;r.id=id;r.carrier=carrier;
  r.carrierID=facts.id;r.carrierType=facts.type;r.frame=frame;r.mode=1;
  r.manualToken=manualVersions.get(id);pendingIndex.add(p,id);
 }
 return true;
 };
 bool collected=false;
 if(runtimeDirectActions)collected=collect();
 else {SampleReadScope frameRead;collected=frameRead&&collect()&&frameRead.complete();}
 if(!collected){snap.ejectWatched=0;rebuildWatched();return;}
 snap.ejectWatched=observed;
 for(int i=0;i<pendingCount&&unloadCount<nativeorders::MaxPassengers;++i){
  auto&r=unloadPassengers[unloadCount++];r=pending[i];r.job=++unloadJobSerial;
  watchedPassengers.add(r.p,r.id);
 }
}
static bool unloadIvanBomb(uint32_t p,uint32_t type){
 if(type<0x10000)return false;
 int slots[2];const int count=rawWeaponSlots(p,type,slots,1);const float veteran=get<float>(p+0x150);
 for(int i=0;i<count;++i){const uint32_t w=rawWeapon(type,veteran,slots[i]);if(w<0x10000)continue;
  const uint32_t wh=get<uint32_t>(w+0xAC);if(wh>=0x10000&&get<bool>(wh+0x157))return true;}
 return false;
}
#include "unload_compute_bridge.h"
static void smartUnloadTick(uint32_t house,int frame,int&budget,bool candidateOnly=false,bool observeOnly=false){
 // Global target discovery still requires the current complete index.
 // Existing jobs may observe and continue their frozen identities locally.
 const bool exact=unloadpolicy::completeIdentityIndex(indexedFrame,frame)&&commandRosterReady();
 if(!exact&&!observeOnly&&!candidateOnly)return;
 const DWORD now=sampleClock(sh);
 if(observeOnly){
  // No candidate discovery, compute publication or native event emission.
 }else if(candidateOnly){
  static uint32_t observedMatch=0;static int observedFrame=-1;
  if(observedMatch==match&&observedFrame==frame)return;
  observedMatch=match;observedFrame=frame;
 }else{
#ifdef FEATURE_MEASURE
  FEATURE_MEASURE(UnloadCalculation,serviceUnloadCalculation(house,frame,budget));
#else
  serviceUnloadCalculation(house,frame,budget);
#endif
  if(externalInputFrame){unloadExternalInput.count=0;unloadExternalInput.targetCount=0;unloadExternalInput.match=match;unloadExternalInput.tick=sampleClock(sh);unloadExternalInput.frame=frame;}
#ifdef FEATURE_MEASURE
  FEATURE_MEASURE(EjectObservation,watchEjections(house,frame));
#else
  watchEjections(house,frame);
#endif
 }
 int todo=std::min(unloadCount,(candidateOnly||observeOnly)?4:nativeorders::WorkPerFrame);
 while(todo--&&unloadCount){if(unloadCursor>=unloadCount)unloadCursor=0;int i=unloadCursor++;auto&r=unloadPassengers[i];uint32_t p=r.p;
  // Manual commands and a complete UID roster are authoritative retirements.
  // Everything else must pass a checked live field observation first.
  if(observeOnly&&(r.stage!=3||r.mode==1))continue;
  const bool member=exact?worldObjects.contains(p):localRosterProves(p);
  if(manualVersions.get(r.id)!=r.manualToken||(exact&&!member)){
   finishUnloadFollowup(r,frame);r=unloadPassengers[--unloadCount];unloadCursor=i;continue;
  }
  if(!member)continue; // Unknown local membership must not retire the job.
  unloadfollowup::Observation live{};
  const auto knowledge=unloadfollowup::observe(p,r.id,house,
      [](uint32_t at,void*out,size_t bytes){return read(at,out,bytes);},live);
  if(knowledge==unloadfollowup::Knowledge::Unknown)continue; // Preserve all mutable task checkpoints.
  if(knowledge==unloadfollowup::Knowledge::Invalid){
   finishUnloadFollowup(r,frame);r=unloadPassengers[--unloadCount];unloadCursor=i;continue;
  }
  if(observeOnly&&(live.carrier||!live.live()))continue;
  executionproof::LocalPairScope localScope(localExecutionPair,!exact&&!observeOnly?
   executionproof::LocalPair{{r.id,r.p},{}}:executionproof::LocalPair{});
  // Carrier membership matters only while still boarding or watching an
  // ejection. A landed Ctrl+D passenger no longer depends on its carrier.
  const bool carrierNeeded=live.carrier||r.mode==1;
  const bool carrierMember=!observeOnly&&carrierNeeded&&(exact?nativeMember(r.carrier):localRosterProves(r.carrier));
  if(!exact&&!observeOnly&&carrierNeeded&&!carrierMember)continue;
  bool carrierValid=false,carrierAlive=false,carrierEject=false;uint32_t carrierOwner=0;
  if(carrierMember){
   uint8_t raw[0x220-0x10]{};
   if(!read(r.carrier+0x10,raw,sizeof raw))continue;
   auto field=[&](size_t at,auto&value){std::memcpy(&value,raw+at-0x10,sizeof value);};
   uint32_t carrierUID=0;int carrierHP=0;uint8_t onMap=0,alive=0,limbo=1,eject=0;
   field(0x10,carrierUID);field(0x21C,carrierOwner);field(0x6C,carrierHP);
   field(0x74,onMap);field(0x90,alive);field(0x81,limbo);field(0x83,eject);
   carrierValid=carrierUID==r.carrierID;
   carrierAlive=carrierValid&&carrierOwner==house&&carrierHP>0&&onMap&&alive&&!limbo;
   carrierEject=eject!=0;
  }
  // During a filter update or type-name page failure, do not "cancel" an
  // otherwise legitimate multi-passenger follow-up.
  if(!refreshFeatureTypes())continue;
  const auto passengerFeature=r.mode?featuretypes::EscapePassenger:featuretypes::UnloadPassenger;
  const auto transportFeature=r.mode?featuretypes::EscapeTransport:featuretypes::UnloadTransport;
  if(featureConfig.filters[passengerFeature].custom){
   char id[24]{};if(!read(live.type+0x24,id,23))continue;
  }
  if(featureConfig.filters[transportFeature].custom){
   char id[24]{};if(r.carrierType<0x10000||!read(r.carrierType+0x24,id,23))continue;
  }
  if(!featureTypeAllowed(passengerFeature,live.type)||!featureTypeAllowed(transportFeature,r.carrierType))r.cancelled=true;
  const bool ejectDeployer=r.mode!=1&&live.deployer;
  bool done=false;const bool onFoot=!live.carrier&&live.live();
  const bool nativeExit=r.mode==0&&onFoot&&
   unloadfollowup::nativeExitOrder(live.mission,live.queued,live.target,live.destination,r.carrier);
  r.exitWait.observe(nativeExit,live.x,live.y,now);
  const int currentMission=r.exitWait.stalled?0:live.mission;
  const int currentQueued=r.exitWait.stalled?-1:live.queued;
  const bool exitMotion=r.mode==0&&onFoot&&
   unloadfollowup::exitMove(currentMission,currentQueued,live.target,live.destination,r.carrier);
  const bool ivan=onFoot&&!live.deployer&&unloadIvanBomb(p,live.type);
  const bool specialist=!live.deployer&&(live.engineer||live.spy||live.c4||ivan);
  const bool explicitBuilding=specialist&&r.mode==0;
  if((explicitBuilding||live.deployer)&&onFoot)
   r.buildingSearch.observe(live.x,live.y,currentMission==2||currentQueued==2||currentMission==7,now);
  const bool retryingBuilding=explicitBuilding&&(currentMission==7||currentMission==8||((live.c4||ivan)&&(currentMission==1||currentMission==17)))&&
   r.followTargetPointer&&(live.target==r.followTargetPointer||live.destination==r.followTargetPointer)&&
   (exact?worldObjects.byId(r.followTarget)==r.followTargetPointer:localRosterProves(r.followTargetPointer));
  if(live.carrier&&(live.carrier!=r.carrier||!carrierValid||r.stage!=0||r.landedFrame))done=true;
  if(onFoot&&!r.landedFrame)r.landedFrame=frame;
  const bool mayContinue=exitMotion||retryingBuilding||
   unloadpolicy::initialMayContinue(currentMission,r.mode,frame-r.landedFrame,
    unloadfollowup::unloadExit(live,r.carrier,r.mode,r.landedFrame,frame),ejectDeployer);
  if(onFoot&&(currentMission==13||currentQueued==13||(!r.stage&&!mayContinue)))done=true;
  if(!done&&(r.stage==1||r.stage==2)&&onFoot){
   const int mission=currentMission;
   if(r.stage==1&&r.sleepObserved&&(mission==13||mission==7))done=true;
   else if(mission!=0&&mission!=5&&mission!=6&&mission!=11&&
       !exitMotion&&!(r.mode!=0&&ejectDeployer&&mission==2&&frame-r.landedFrame<=unloadpolicy::ScatterFrames)&&
       !(r.stage==2&&(mission==16||currentQueued==16))&&!(mission==7&&live.destination==r.carrier))done=true;
   else if(r.stage==1&&mission==0)r.sleepObserved=true;
  }
  bool release=!done&&(r.cancelled||(r.mode==0&&!(sh->flags&SmartUnloadOrders))||
      (r.mode!=0&&!(sh->flags&EjectAssist)));
  if(!done&&!release&&r.stage==3&&onFoot){
   // Missing worker roster is UNKNOWN; keep the follow task pending rather
   // than interpreting an unavailable target index as target destruction.
   uint32_t target=0;
   if(exact){target=worldObjects.byId(r.followTarget);if(target!=r.followTargetPointer)target=0;}
   else if(r.followTarget&&r.followTargetPointer){
    if(!localRosterProves(r.followTargetPointer))continue;
    uint32_t uid=0;if(!read(r.followTargetPointer+0x10,&uid,sizeof uid)||uid!=r.followTarget)continue;
    target=r.followTargetPointer;
   }else continue;
   uint32_t targetHouse=0,bomb=0;
   if(target&&!read(target+0x21C,&targetHouse,sizeof targetHouse))continue;
   if(ivan&&target&&!read(target+0x38,&bomb,sizeof bomb))continue;
   const int mission=live.mission;
   const bool linked=target&&(live.target==target||live.destination==target);
   const bool following=linked&&(mission==r.followMission||live.queued==r.followMission);
   const bool approaching=linked&&(mission==2||(specialist&&(mission==8||mission==7)));
   if(live.x!=r.x||live.y!=r.y){r.x=live.x;r.y=live.y;r.stableSince=frame;}
   if(approaching||following)r.followObserved=true;
   if((ivan&&bomb>=0x10000)||(exact&&specialist&&r.followObserved&&!target)||(target&&targetHouse==house)||(r.mode==0&&!specialist&&following)){r.followObserved=true;done=true;}
   else if(mission==13||live.queued==13)done=true;
   else if(mission!=0&&mission!=5&&mission!=6&&mission!=11&&mission!=2&&mission!=7&&mission!=8&&!(specialist&&(mission==1||mission==17)))done=true;
   else if(r.mode==0?r.buildingSearch.awaitOrder(explicitBuilding&&(approaching||following),r.followQueuedAt,now):
      ((approaching&&frame-r.stableSince<120)||frame-r.sentFrame<30||frame-r.stableSince<2))continue;
   else if(observeOnly)continue; // Observation only never emits or replans.
   else if(!exact&&r.retries<5){
    // Continue only the SAME captured target with current UID/legality proof.
    // Finding a different target remains the strict discovery lane's job.
    if(r.buildingSearch.mayProbe(now)){
     r.buildingSearch.noteProbe(now);
     retryUnloadFollowupLocal(r,live,ivan,target,house,frame,budget);
    }
    continue;
   }else if(++r.retries>=6){
    if(mission==0){if(budget<=0||!nativeMission(house,r.id,5,0,0,0,0,0,taskarbiter::Owner::Unload))continue;--budget;}
    done=true;
   }else {finishUnloadFollowup(r,frame);r.followTicket=0;r.followObserved=false;r.stage=0;r.sentFrame=0;}
  }
  if(!done&&r.mode==1){
   if(!(sh->flags&EjectAssist))done=true;
   else if(carrierAlive){if(!carrierEject||live.carrier!=r.carrier)done=true;}
   else if(carrierValid&&carrierOwner!=house)done=true;
   else {r.mode=2;r.frame=frame;}
  }
  release=!done&&(release||((r.mode!=0&&!(sh->flags&EjectAssist))));
  if(release){
   if(observeOnly)continue;
   // Repair a genuine idle Sleep, not a fabricated mission=0 from a bad page.
   if((r.stage==1||r.stage==2||r.stage==3)&&live.mission==0&&onFoot){
    uint32_t vt=0,wakeMethod=0;
    if(!read(p,&vt,sizeof vt)||vt<0x10000||!read(vt+0x554,&wakeMethod,sizeof wakeMethod))continue;
    if(!call<bool>(wakeMethod,p)){
     if(budget>0&&nativeMission(house,r.id,5,0,0,0,0,0,taskarbiter::Owner::Unload)){--budget;done=true;}else continue;
    }else done=true;
   }else done=true;
  }
  if(!done&&!observeOnly&&r.mode!=1&&onFoot){
   if(!exact&&!live.deployer)continue; // First/new target is not a local continuation.
   const bool probeLimited=explicitBuilding||(exitMotion&&!live.deployer);
   if(!r.stage&&!mayContinue)done=true;
   else if(probeLimited&&!r.buildingSearch.mayProbe(now))continue;
   else if(candidateOnly||compute::inside(sh->computeApplied,r.mode==0?compute::Unload:compute::Escape)){
    if(probeLimited)r.buildingSearch.noteProbe(now);
    auto&input=unloadLocalInput;input.count=0;input.targetCount=0;input.match=match;input.tick=sampleClock(sh);input.frame=frame;
    if(collectUnloadSource(input,r,house,frame,candidateOnly)){
     auto decision=unloadcompute::decide(input.sources[0],input.targets,input.actions[0],input.targetCount);
     done=applyUnloadDecision(r,input,0,decision,house,frame,budget,false);
    }
   }else if(!candidateOnly&&externalInputFrame&&unloadExternalInput.count<unloadcompute::MaxSources){
    if(probeLimited)r.buildingSearch.noteProbe(now);
    collectUnloadSource(unloadExternalInput,r,house,frame);
   }
  }
  if(done){finishUnloadFollowup(r,frame);r=unloadPassengers[--unloadCount];unloadCursor=i;}
 }
 if(!candidateOnly&&!observeOnly)publishUnloadCalculation();
}
// Normal-log diagnostics for a selected magnet only. No unbounded work or
// game-thread file I/O. Independent throttles for enrollment and delivery.
static void magnetronTrace(uint32_t p,uint8_t stage,unsigned detail=0,uint32_t target=0){
 if(!p||!get<bool>(p+0x83))return;
 const uint32_t id=get<uint32_t>(p+0x10);
 if(!id)return;
 const int frame=get<int>(0xA8ED84);
 struct Previous {uint32_t match=0,id=0,detail=0,target=0;int frame=-1;uint8_t stage=0;};
 static Previous prev[2][64]{};
 auto&old=prev[stage>=0x68][id%64];
 if(old.match==match&&old.id==id&&old.stage==stage&&old.detail==detail&&old.target==target&&frame>=old.frame&&frame-old.frame<90)return;
 old={match,id,detail,target,frame,stage};
 gateway::Receipt receipt{};receipt.serial=missionObserver.allocateSerial();receipt.match=match;receipt.unit=id;receipt.target=target;
 receipt.phase=gateway::Phase::Idle;receipt.queuedAt=uint32_t(frame);receipt.observedAt=detail;
 recordReceipt(receipt);
 auto&entry=snap.recentReceipts[(snap.receiptWrite-1)%RecentReceiptCapacity];entry.flags=stage;
 entry.phase=uint8_t(unitStanceMode(p)+2);entry.owner=uint8_t(unitMagnetronMode(p)+2);
}
// A held task is durable across an empty target set and release. The stored
// unit stance remains the sole authority for automatic target acquisition.
static bool registerHeldMagnetron(uint32_t p,uint32_t house,int stance){
 if(!p||!own(p,house)||!live(p)||!rawMagnetron(p)||!effectiveGlobalMagnetron(p)||stickyOwns(p)||get<bool>(p+0x1C8)||
    get<uint32_t>(p+0x11C)||get<uint32_t>(p+0x2B0)||formationOwns(get<uint32_t>(p+0x10)))return false;
 const int x=get<int>(p+0x9C)/256,y=get<int>(p+0xA0)/256;
 const uint32_t id=get<uint32_t>(p+0x10);
 if(orderIndex(p)>=0)return false;
 if(x<=0||x>=512||y<=0||y>=512||!manualVersions.trackable(id)||nativeCount>=nativeorders::MaxOrders)return false;
 auto&o=nativeOrders[nativeCount++];o={};o.p=p;o.id=id;o.token=manualVersions.get(id);o.mode=planner::MagnetronMove;o.cell=o.nearest=y*1000+x;o.gx=x*256+128;o.gy=y*256+128;o.global=true;o.stance=stance;o.progress.hold=true;
 advancedObjects.add(p,o.id,uint32_t(nativeCount));
 magnetronTrace(p,0x60,uint32_t(nativeCount));return true;
}
static bool enrollGlobalMagnetron(uint32_t p,uint32_t house,bool infiniteEnabled=false,bool freshManualBeam=false,bool explicitStance=false){
 (void)freshManualBeam;if(!infiniteEnabled&&!explicitStance)return false;
 if(!p||!own(p,house)||!live(p)||!effectiveGlobalMagnetron(p)||!rawMagnetron(p)||stickyOwns(p)||formationOwns(get<uint32_t>(p+0x10))||orderIndex(p)>=0)return false;
 const bool paused=globalMagnetronPauseIndex.contains(p);
 if(paused){magnetronTrace(p,0x61);return false;}
 int mission=-1,queued=-1;uint32_t destination=0,target=0,victim=0;
 if(!read(p+0xAC,&mission,4)||!read(p+0xB4,&queued,4)||!read(p+0x5A4,&destination,4)||
    !read(p+0x2B4,&target,4)||!read(p+0x2AC,&victim,4)){magnetronTrace(p,0x62);return false;}
 const unsigned block=(nativeMagnetronPendingFor(p)?1u:0u)|(nativeRetainedAttackMove(p)?2u:0u)|(nativePlannedPath(p)?4u:0u)|(get<bool>(p+0x1C8)?8u:0u)|(get<uint32_t>(p+0x11C)?16u:0u)|(get<uint32_t>(p+0x2B0)?32u:0u);
 if(block){magnetronTrace(p,0x63,block);return false;}
 // Infinite beam handling is independent from target-acquisition authority.
 // The stored Guard/Area Guard/Attack stance alone determines search policy.
 const bool passive=unitmodes::idleMagnetronMissions(mission,queued);
 const bool ownedBeam=victim&&worldObjects.contains(victim)&&kind(victim)==2&&nativeEnemy(victim,house)&&get<uint32_t>(victim+0x2B0)==p;
 const int overrideStance=unitStanceMode(p);
 const int stance=overrideStance!=unitmodes::Mixed?overrideStance:unitmodes::nativeStance(mission,queued);
 if(!unitmodes::automaticAcquisitionStance(stance)){
  magnetronTrace(p,0x64,unsigned((mission+1)&255)|(unsigned((queued+1)&255)<<8));return false;
 }
 uint8_t passiveTarget=0;
 const bool automaticTarget=target&&read(p+0x50C,&passiveTarget,1)&&passiveTarget==1;
 const bool guardTarget=automaticTarget&&unitmodes::magneticStanceAcquisition(mission,queued,explicitStance||overrideStance!=unitmodes::Mixed,paused)&&target&&worldObjects.contains(target)&&kind(target)==2&&nativeEnemy(target,house)&&(!victim||ownedBeam)&&(!destination||destination==target);
 if(!guardTarget&&(!passive||destination||target||victim)){
  magnetronTrace(p,0x64,unsigned((mission+1)&255)|(unsigned((queued+1)&255)<<8)|(destination?1u<<16:0)|(target?1u<<17:0)|(victim?1u<<18:0));return false;
 }
 if(registerHeldMagnetron(p,house,stance))return true;
 magnetronTrace(p,0x65);return false;
}
static unsigned heldMagnetronAttackBlock(const NativeOrder&o,uint32_t house){
 if(!o.global||o.mode!=planner::MagnetronMove)return 0;
 if(worldByID(o.id)!=o.p||!own(o.p,house)||manualVersions.get(o.id)!=o.token)return 8;
 if(o.manualFirstID||globalMagnetronPauseIndex.contains(o.p)||globalMagnetronPauseOverflow>=0)return 16;
 if(o.stance==unitmodes::AreaGuardStance&&o.area.nativeObject)return 32;
 if(nativeMagnetronPendingFor(o.p))return 1;
 uint32_t current=0;if(!read(o.p+0x2B4,&current,4))return 64;
 if(o.stance==unitmodes::AreaGuardStance&&o.area.cell){
  int mission=-1,queued=-1;uint32_t destination=0;uint8_t passive=0;
  if(!read(o.p+0xAC,&mission,4)||!read(o.p+0xB4,&queued,4)||!read(o.p+0x5A4,&destination,4))return 32;
  if(nativeRetainedAttackMove(o.p)||nativePlannedPath(o.p)||stickyOwns(o.p)||formationOwns(o.id))return 8;
  if(destination||mission==2||queued==2){
   const bool attack=o.area.managed&&o.attacking&&current&&worldByID(o.target)==current;
   const bool native=current&&(!destination||destination==current)&&read(o.p+0x50C,&passive,1)&&passive==1;
   const bool returning=o.area.managed&&o.area.returning&&(!destination||
      destination==readMapCell(int(o.area.cell%1000),int(o.area.cell/1000)));
   if(!attack&&!native&&!returning)return 32;
  }
 }
 if(!current)return 0;
 if(o.attacking&&o.target&&worldByID(o.target)==current)return 0;
 uint8_t passive=0;
 return read(o.p+0x50C,&passive,1)&&passive==1?0u:64u;
}
static void serviceGlobalMagnetron(uint32_t p,uint32_t house){
 if(!p||!own(p,house)||!live(p)||!rawMagnetron(p))return;
 const int index=orderIndex(p);
 if(index>=0){
  const auto&o=nativeOrders[index];
  // Unknown target ownership cannot authorize a replacement Attack. Pure
  // Infinite can still release a positively attached, raised native beam.
  // Do not let this fallback turn Combined's manual hazard policy into auto.
  if(!o.panelAttack&&o.global&&o.mode==planner::MagnetronMove&&
     effectiveGlobalMagnetron(p)&&heldMagnetronAttackBlock(o,house)==64)
   nativeMagnetronRotation(p,house,true);
  magnetronTrace(p,0x66);return;
 }
 if(!effectiveGlobalMagnetron(p)){magnetronTrace(p,0x67);return;}
 const bool infinite=effectiveGlobalMagnetron(p);
 if(!enrollGlobalMagnetron(p,house,infinite,false))nativeMagnetronRotation(p,house);
}
static void clearPanelMagnetronPause(uint32_t p){
 if(!globalMagnetronPauseIndex.contains(p))return;
 globalMagnetronPauseIndex.clear();
 for(int i=0;i<globalMagnetronPauseCount;){
  if(globalMagnetronPauses[i].pointer==p)globalMagnetronPauses[i]=globalMagnetronPauses[--globalMagnetronPauseCount];
  else{const auto&e=globalMagnetronPauses[i];globalMagnetronPauseIndex.add(e.pointer,e.id,uint32_t(i+1));++i;}
 }
}
// The manual native Attack remains the original first command. Register
// its persistent continuation with the *new* manual revision after cancelNative.
static bool continueManualInfiniteAttack(uint32_t p,uint32_t target,uint32_t house){
 if(!p||!target||!rawMagnetron(p)||!nativeEnemy(target,house)||kind(target)!=2||rawObjectAirborne(target,2))return false;
 const auto sourceType=typeOf(p,2),targetType=typeOf(target,2);
 if(!sourceType||!targetType)return false;
 planner::Actor source{},victim{};rawCombatInfo(p,sourceType,2,source,true,true);rawCombatInfo(target,targetType,2,victim,false);
 if(!planner::compatibleTarget(source,victim,true,true))return false;
 if(!effectiveGlobalMagnetron(p))return false;
 const int stance=unitStanceMode(p);
 // A manual click is an explicit one-shot command in Guard/Area Guard; it
 // must not silently become a persistent global acquisition task. Only the
 // dedicated Attack stance owns that continuation.
 const uint32_t targetID=get<uint32_t>(target+0x10);
 if(!targetID||worldByID(targetID)!=target||stance!=unitmodes::AttackStance||!registerHeldMagnetron(p,house,stance))return false;
 // The user owns the first native shot. Do not let a fresh automatic scan
 // replace it while its native command or beam is still awaiting receipt.
 const int index=orderIndex(p);
 if(index>=0){
  auto&o=nativeOrders[index];o.manualFirstPointer=target;o.manualFirstID=targetID;
  o.manualFirstFrame=get<int>(0xA8ED84);o.panelSuspended=true;
 }
 clearPanelMagnetronPause(p);
 return true;
}
// The explicit Attack policy owns an intent immediately. Mission/route
// readiness belongs to execution, not to registration. The per-unit policy
// remains the durable authority if capacity or a transient observation fails.
static bool ensurePanelAttack(unitmodes::Entry&e,uint32_t house){
 const uint32_t p=e.unit.pointer,id=e.unit.id;
 if(!unitmodes::automaticAcquisitionStance(e.mode)||e.match!=match||e.house!=house||
    worldByID(id)!=p||!own(p,house)||!manualVersions.trackable(id))return false;
 if(orderIndex(p)>=0)return true; // a newer explicit click owns its own task
 const bool mag=rawMagnetron(p)&&effectiveGlobalMagnetron(p);
 // Existing magnetic Guard/AreaGuard rotation owns its separate mechanical lane.
 if(e.mode!=unitmodes::AttackStance&&(mag||!(sh->flags&AdvancedInput)))return false;
 if(!rawArmed(p)||(!mag&&!featureObjectAllowed(featuretypes::AdvancedAttack,p))||
    nativeCount>=nativeorders::MaxOrders)return false;
 int x=get<int>(p+0x9C)/256,y=get<int>(p+0xA0)/256;
 if(x<=0||x>=512||y<=0||y>=512)return false;
 auto&o=nativeOrders[nativeCount++];o={};o.p=p;o.id=id;o.token=manualVersions.get(id);
 o.mode=mag?planner::MagnetronMove:planner::OrdinaryMove;
 o.cell=o.nearest=y*1000+x;o.gx=x*256+128;o.gy=y*256+128;
 o.global=o.panelAttack=o.panelSuspended=true;o.stance=e.mode;o.progress.hold=mag;
 advancedObjects.add(p,id,uint32_t(nativeCount));
 if(mag)magnetronTrace(p,0x60,uint32_t(nativeCount));
 return true;
}
// A blocked intent never authorizes an event. Re-evaluate at capture and
// again at admission; native routes and manual ownership remain protected.
namespace dolphinorders {static bool ownsAutoIntent(uint32_t id,uint32_t pointer);}
static bool manualMagnetronFirstPending(NativeOrder&o){
 if(!o.manualFirstID)return false;
 int mission=-1,queued=-1,retained=-1,frame=-1;uint32_t target=0,destination=0,victim=0;
 if(!read(o.p+0xAC,&mission,4)||!read(o.p+0xB4,&queued,4)||!read(o.p+0x5C4,&retained,4)||
    !read(o.p+0x2B4,&target,4)||!read(o.p+0x5A4,&destination,4)||
    !read(o.p+0x2AC,&victim,4)||!read(0xA8ED84,&frame,4))return true;
 uint32_t controller=0;
 if(victim==o.manualFirstPointer&&worldByID(o.manualFirstID)==victim&&
    read(victim+0x2B0,&controller,4)&&controller==o.p){
  // Only a reciprocal attachment transfers rotation authority. The planner
  // still waits for positive relative height before releasing the beam.
  o.attacking=true;o.target=o.manualFirstID;
  o.manualFirstID=o.manualFirstPointer=0;return false;
 }
 // Match the established ninety-frame native input grace; an idle unit
 // can still be waiting for the synchronized manual event.
 if(frame>=o.manualFirstFrame&&frame-o.manualFirstFrame>=90&&
    retained!=29&&!target&&!destination&&!victim&&unitmodes::idleMagnetronMissions(mission,queued)){
  o.manualFirstID=o.manualFirstPointer=0;return false;
 }
 return true;
}
static unsigned panelAttackBlock(const NativeOrder&o,uint32_t house){
 if(!o.panelAttack)return heldMagnetronAttackBlock(o,house);
 const uint32_t p=o.p;
 if(worldByID(o.id)!=p||!own(p,house)||manualVersions.get(o.id)!=o.token)return 8;
 const auto*e=unitStanceOverrides.find({p,o.id},house,match);
 if(!unitmodes::automaticAcquisitionStance(o.stance))return 8;
 if(o.stance==unitmodes::AreaGuardStance&&o.area.nativeObject)return 32;
 if(o.implicitStance){
  if(e||unitStanceMode(p)!=unitmodes::Mixed||!(sh->flags&AdvancedInput)||
     (rawMagnetron(p)&&effectiveGlobalMagnetron(p)))return 8;
 }else if(!e||e->mode!=o.stance||unitStanceMode(p)!=o.stance)return 8;
 if(dolphinorders::ownsAutoIntent(o.id,p)||(featureavailability::DolphinForward&&sh->dolphinPierce&&unitDolphinOverrides.mode({p,o.id},house,match)==unitmodes::DolphinAhead))return 8;
 unsigned block=0;
 if(nativeMagnetronPendingFor(p)||heldPureDrop(p))block|=1;
 if(kind(p)!=3){
  int retained=-1;
  if(!read(p+0x5C4,&retained,4)||retained==29)block|=2;
  if(nativePlannedPath(p))block|=4;
 }
 if(stickyOwns(p)||get<bool>(p+0x1C8)||get<uint32_t>(p+0x11C)||
    get<uint32_t>(p+0x2B0)||formationOwns(o.id))block|=8;
 if(o.mode==planner::MagnetronMove&&(globalMagnetronPauseIndex.contains(p)||globalMagnetronPauseOverflow>=0))block|=16;
 int mission=-1,queued=-1;
 if(!read(p+0xAC,&mission,4)||!read(p+0xB4,&queued,4))return block|32;
 const bool manualWait=e&&e->manualWait;
 if((manualWait&&DWORD(sampleClock(sh)-e->manualAt)<500)||
    (o.implicitStance&&!o.panelStarted&&DWORD(sampleClock(sh)-o.implicitAt)<500))block|=16;
 if(o.implicitStance){
  const int native=unitmodes::nativeStance(mission,queued);
  if(native!=unitmodes::Mixed&&native!=o.stance&&
     !(o.stance==unitmodes::AreaGuardStance&&o.area.managed&&native==unitmodes::GuardStance))block|=32;
 }
 bool areaMotion=false;
 if(o.stance==unitmodes::AreaGuardStance){
  uint32_t destination=0,target=0;uint8_t passive=0;
  if(!read(p+0x5A4,&destination,4)||!read(p+0x2B4,&target,4))block|=32;
  else if(destination||mission==2||queued==2){
   const bool ownAttack=o.area.managed&&o.attacking&&target&&worldByID(o.target)==target;
   const bool nativeAttack=o.area.cell&&target&&(!destination||destination==target)&&
      read(p+0x50C,&passive,1)&&passive==1;
   const bool ownReturn=o.area.managed&&o.area.returning&&
      (!destination||destination==readMapCell(int(o.area.cell%1000),int(o.area.cell/1000)));
   areaMotion=o.area.cell&&(ownAttack||nativeAttack||ownReturn);
   if(!areaMotion)block|=32;
  }
 }
 if(!unitmodes::panelAttackMayExecute(mission,queued,manualWait,areaMotion||(o.panelStarted&&o.stance==unitmodes::AttackStance)))block|=32;
 // A current target is not itself evidence of a manual or automatic order.
 // Native Assign_Target clears +50C; passive acquisition marks it again.
 // A matching accepted toolbox attack is separate proof. A missing or
 // unclassified active target is protected, not adopted merely on timeout.
 uint32_t currentTarget=0;
 if(!read(p+0x2B4,&currentTarget,4))return block|64;
 if(loadLedger.ownsTask(o.id,p,[](uint32_t id){return manualVersions.get(id);}))block|=8;
 if(currentTarget){
  const bool toolOwned=(o.attacking&&o.target&&worldByID(o.target)==currentTarget)||
    taskarbiter::defenseAttackHistory.owns(match,o.id,p,o.token,rawObjectID(currentTarget),currentTarget);
  uint8_t passive=0;
  if(!toolOwned&&(!read(p+0x50C,&passive,1)||passive!=1))block|=64;
 }
 return block;
}
static uint32_t panelAttackIntentFlags(NativeOrder&o,uint32_t house){
 if(!o.panelAttack){
  if(!o.global)return o.mode==planner::MagnetronMove&&o.enhancedAcquisition?planner::IntentEnhancedAcquisition:0u;
  if(o.mode==planner::MagnetronMove){
   manualMagnetronFirstPending(o);
   o.panelSuspended=heldMagnetronAttackBlock(o,house)!=0;
  }
  return planner::IntentGlobal|planner::intentStanceFlags(o.stance)|(o.area.cell?planner::IntentAreaAnchor:0u)|(o.area.managed?planner::IntentAreaManaged:0u)|(o.area.returning?planner::IntentAreaReturning:0u)|(o.panelSuspended?planner::IntentSuspended:0u);
 }
 const unsigned block=panelAttackBlock(o,house);
 o.panelSuspended=block!=0;
 if(!block){
  o.panelStarted=true;
  if(auto*e=unitStanceOverrides.findMutable({o.p,o.id},house,match))e->manualWait=e->force=e->waiting=false;
 }
 if(o.mode==planner::MagnetronMove&&block&&worldByID(o.id)==o.p&&own(o.p,house))
  magnetronTrace(o.p,0x63,block);
 return planner::IntentGlobal|planner::intentStanceFlags(o.stance)|(o.area.cell?planner::IntentAreaAnchor:0u)|(o.area.managed?planner::IntentAreaManaged:0u)|(o.area.returning?planner::IntentAreaReturning:0u)|(block?planner::IntentSuspended:0u);
}
static void panelStanceTick(uint32_t house,int frame){
 if(!unitStanceOverrides.size()){panelStanceScan.reset();return;}
 if(!simulationReady()||snap.chat||!eventdelivery::mayQueue(get<int>(0xA8B238)))return;
 const DWORD now=sampleClock(sh);
 const unsigned total=unitStanceOverrides.size(),budget=panelStanceScan.budget(total);
 unsigned examined=0,submitted=0;
 for(;examined<budget;++examined){
  auto&e=unitStanceOverrides.at(panelStanceScan.index(total,examined));
  const uint32_t p=e.unit.pointer,id=e.unit.id;
  if(!unitmodes::stanceAllowed(e.mode,(sh->flags&AdvancedInput)!=0))continue;
  if(e.match!=match||e.house!=house||worldByID(id)!=p||!own(p,house)||!live(p)||
     stickyOwns(p)||get<bool>(p+0x1C8)||get<uint32_t>(p+0x11C)||get<uint32_t>(p+0x2B0)||formationOwns(id))continue;
  // Passive restoration of a previously selected stance cannot take an
  // actor away from an explicit boarding task. Manual stance changes carry
  // their own cancellation/revision through input admission.
  if(loadLedger.ownsTask(id,p,[](uint32_t uid){return manualVersions.get(uid);}))continue;
  const uint32_t revision=manualVersions.get(id);
  if(revision!=e.manual){e.manual=revision;e.force=e.waiting=false;e.manualWait=true;e.manualAt=now;}
  // Attack uses the persistent intent even while the actor is moving,
  // waiting for a manual command, or has an active native route.
  if(dolphinorders::ownsAutoIntent(id,p)||(featureavailability::DolphinForward&&sh->dolphinPierce&&unitDolphinOverrides.mode({p,id},house,match)==unitmodes::DolphinAhead))continue;
  if(e.mode==unitmodes::AttackStance){ensurePanelAttack(e,house);continue;}
  if(e.manualWait&&DWORD(now-e.manualAt)<500)continue;
  int mission=-1,queued=-1;
  uint32_t target=0,destination=0;
  if(!read(p+0xAC,&mission,4)||!read(p+0xB4,&queued,4)||
     !read(p+0x2B4,&target,4)||!read(p+0x5A4,&destination,4))continue;
  if(mission==6||queued==6)continue;
  const int desired=unitmodes::stanceMission(e.mode);
  const bool idle=unitmodes::stanceIdle(mission,queued,target!=0,destination!=0);
  const bool magnetic=e.mode==unitmodes::AreaGuardStance&&rawMagnetron(p)&&effectiveGlobalMagnetron(p);
  // A manual command still owns the unit while it has an active mission.
  // The grace interval alone cannot turn a manual Attack into a Guard target.
  // A timeout is not an ownership transfer: keep manual Attack/Move
  // protected until its mission is passive, including pure Drop/Infinite.
  if(e.manualWait&&!unitmodes::panelAttackMayExecute(mission,queued,true,false))continue;
  if(e.manualWait)e.manualWait=false;
  const int existing=orderIndex(p);
  // Persistent Attack and Area Guard have their own admission route. Do
  // not wait for a second global scan or a transient target-free Guard.
  // Keep the original Area Guard mission on explicit stance transitions.
  if(magnetic&&existing<0&&(!e.force||mission==desired||queued==desired)){
   const bool infinite=effectiveGlobalMagnetron(p);
   if(enrollGlobalMagnetron(p,house,infinite,false,true)){e.force=e.waiting=false;continue;}
  }
  if(e.waiting){
   if(mission==desired||queued==desired)e.waiting=false;
   else if(DWORD(now-e.queuedAt)<1000)continue;
   else e.waiting=false;
  }
  if(existing<0&&(sh->flags&AdvancedInput)&&(e.mode==unitmodes::GuardStance||e.mode==unitmodes::AreaGuardStance)&&
     !(rawMagnetron(p)&&effectiveGlobalMagnetron(p))){
   uint8_t passive=0;
   const bool nativeAutomatic=mission==1&&target&&!e.force&&!e.waiting&&
      read(p+0x50C,&passive,1)&&passive==1;
   if((mission==desired||nativeAutomatic)&&!destination&&(queued==-1||queued==desired||queued==1)&&
      ensurePanelAttack(e,house)){e.force=e.waiting=false;continue;}
  }
  if(existing>=0){
   // Never interrupt a temporary explicit task or active automatic combat.
   // An idle magnetic task may coexist with a passive native stance.
   const auto&o=nativeOrders[existing];
   if(!o.global||o.attacking||!idle)continue;
  }
  if(!e.force&&(!idle||nativeMagnetronPendingFor(p)||nativeRetainedAttackMove(p)||nativePlannedPath(p)))continue;
  if(mission!=desired||!idle){
   if(submitted>=8||!outgoingRoom())continue;
   if(nativeMission(house,id,desired,0,0,0,0,0,taskarbiter::Owner::Generic)){
    ++submitted;e.force=false;e.waiting=true;e.queuedAt=now;
   }
   continue;
  }
  e.force=false;
 }
 panelStanceScan.advance(total,examined);
 (void)frame;
}
// A persistent preference belongs to a verified object identity, not its
// current on-map / limbo / mission state. A temporary failed field read is
// not evidence of death or ownership change. Execution still uses own/live.
static bool persistentCombatIdentity(uint32_t p,uint32_t id,uint32_t house){
 if(!p||!id)return false;
 if(!commandRosterReady())return true;
 if(worldObjects.byId(id)!=p)return false;
 uint32_t uid=0,owner=0;int hp=0;
 if(!read(p+0x10,&uid,sizeof uid))return true;
 if(uid!=id)return false;
 if(read(p+0x21C,&owner,sizeof owner)&&owner!=house)return false;
 return !read(p+0x6C,&hp,sizeof hp)||hp>0;
}
static void nativeOrdersTick(uint32_t house,int frame){
 if(frame==nativeFrame){
  if(queuedUnload.count&&queuedUnload.frame!=frame){
#ifdef FEATURE_MEASURE
   int budget=recurringBudget(EventLane::Unload);FEATURE_MEASURE(UnloadAdmission,smartUnloadAdmissionTick(house,frame,budget));
#else
   int budget=recurringBudget(EventLane::Unload);smartUnloadAdmissionTick(house,frame,budget);
#endif
  }
  return;
 }
 nativeFrame=frame;
 pruneMagnetronPauses(frame); // drop is independently enabled, even without NativeOrders
 // Do not retire a mode against an incomplete roster. Both magnetic and
 // stance preferences survive transport / temporary off-map transitions.
 unitModeOverrides.prune([&](const unitmodes::Entry&e){return e.match==match&&e.house==house&&persistentCombatIdentity(e.unit.pointer,e.unit.id,house);});
 unitASWOverrides.prune([&](const unitmodes::Entry&e){return e.match==match&&e.house==house&&worldByID(e.unit.id)==e.unit.pointer&&own(e.unit.pointer,house)&&live(e.unit.pointer);});
 unitDolphinOverrides.prune([&](const unitmodes::Entry&e){return e.match==match&&e.house==house&&persistentCombatIdentity(e.unit.pointer,e.unit.id,house);});
 // Explicit directories are small in normal play; prune stance identities on
 // a wall-time cadence rather than repeating the entire list at high FPS.
 static DWORD lastStancePrune=0;const DWORD stanceNow=sampleClock(sh);
 if(unitStanceOverrides.size()&&(!lastStancePrune||DWORD(stanceNow-lastStancePrune)>=250)){
  lastStancePrune=stanceNow;unitStanceOverrides.prune([&](const unitmodes::Entry&e){return e.match==match&&e.house==house&&persistentCombatIdentity(e.unit.pointer,e.unit.id,house);});
 }
 if(!(modeFlags()&NativeOrders)&&!unloadCount&&!queuedUnload.count){if(nativeCount||advancedIndexDirty)advancedObjects.clear();advancedIndexDirty=false;nativeCount=0;snap.advancedUnits=snap.unloadPending=0;return;}
 // Input interception is for advanced click / CS capture ONLY.  An input
 // hook error must not cancel an independently observed disembark/ejection:
 // those workers issue vanilla EventClass orders and need no code patch.
 // Interface readiness may recover next tick; retain explicit intents.
 const bool typesReady=refreshFeatureTypes();
 for(int i=0;i<nativeCount;){
  const auto&o=nativeOrders[i];
  const bool identity=persistentCombatIdentity(o.p,o.id,house)&&manualVersions.get(o.id)==o.token;
  bool retire=!identity||!((o.global?modeFlags():sh->flags)&(o.mode==planner::MagnetronMove?MagnetronInput:AdvancedInput));
  // A seqlock writer can be in progress when the bounded worker runs.
  // Never turn a failed refresh into a permanent task cancellation.
  if(!retire&&typesReady&&featureConfigRevision==sh->featureConfigSeq&&
     worldByID(o.id)==o.p&&own(o.p,house)){
   const bool allowed=o.mode==planner::MagnetronMove?rawMagnetron(o.p):featureObjectAllowed(featuretypes::AdvancedAttack,o.p);
   retire=(!allowed||(o.mode==planner::MagnetronMove&&pureMagnetronDrop(o.p)))&&featureConfigRevision==sh->featureConfigSeq;
  }
  if(retire)removeOrder(i);else ++i;
 }
 // Global mode enrolls only idle magnets; manual movement/attacks are not
 // converted into automation. Existing explicit enhanced-click tasks survive.
 // An enrolled Attack may set its own destination while approaching. Only the
 // manual-input token cancels it; destination alone is not a manual command.
 for(int i=0;i<nativeCount;){
  const auto&o=nativeOrders[i];
  if(o.global&&(manualVersions.get(o.id)!=o.token||
      (typesReady&&featureConfigRevision==sh->featureConfigSeq&&worldByID(o.id)==o.p&&own(o.p,house)&&!effectiveGlobalOrder(o))))removeOrder(i);
  else ++i;
 }
 refreshAdvancedIndex();
 nativeMagnetronResumeTick(house);
 panelStanceTick(house,frame);
 // Discover default native Guard/AreaGuard without fabricating UI overrides.
 // Never infer automatic authority from a current Attack mission alone.
 if(typesReady&&(sh->flags&AdvancedInput)&&runtimeDirectActions&&!sampleReadDepth&&commandRosterReady()&&
    simulationReady()&&!snap.chat&&eventdelivery::mayQueue(get<int>(0xA8B238))){
  static uint32_t inferredMatch=0;static int inferredCursor=0;
  if(inferredMatch!=match){inferredMatch=match;inferredCursor=0;}
  Vec all{};
  if(sampleRoster(0xA8EC78,all)){
   const auto roster=nativeRosterView(all);
   const int count=roster.count;
   int examined=0;
   for(;roster&&examined<std::min(count,128)&&nativeCount<nativeorders::MaxOrders;++examined){
    const int n=(inferredCursor+examined)%count;const uint32_t p=rosterPointer(roster,all,n);
    if(!p||!own(p,house))continue;
    const int k=kind(p);if(k!=1&&k!=2&&k!=3)continue;
    const uint32_t id=get<uint32_t>(p+0x10);
    if(!id||worldByID(id)!=p||!manualVersions.trackable(id)||orderIndex(p)>=0||
       unitStanceOverrides.find({p,id},house,match)||stickyOwns(p)||formationOwns(id)||
       loadLedger.ownsTask(id,p,[](uint32_t uid){return manualVersions.get(uid);})||
       (rawMagnetron(p)&&effectiveGlobalMagnetron(p)))continue;
    int mission=-1,queued=-1;
    if(!read(p+0xAC,&mission,4)||!read(p+0xB4,&queued,4)||(mission!=5&&mission!=11)||
       (queued!=-1&&queued!=mission)||!live(p)||!rawArmed(p)||
       !featureObjectAllowed(featuretypes::AdvancedAttack,p))continue;
    if(k==3&&mission!=5)continue;
    if(k!=3){
     uint32_t destination=0;int retained=-1;
     if(!read(p+0x5A4,&destination,4)||destination||!read(p+0x5C4,&retained,4)||retained==29||nativePlannedPath(p))continue;
    }
    uint32_t target=0;uint8_t passive=0;
    if(!read(p+0x2B4,&target,4)||(target&&!taskarbiter::defenseAttackHistory.owns(match,id,p,manualVersions.get(id),rawObjectID(target),target)&&(!read(p+0x50C,&passive,1)||passive!=1)))continue;
    const int x=get<int>(p+0x9C)/256,y=get<int>(p+0xA0)/256;
    if(x<=0||x>=512||y<=0||y>=512)continue;
    auto&o=nativeOrders[nativeCount++];o={};o.p=p;o.id=id;o.token=manualVersions.get(id);
    o.mode=planner::OrdinaryMove;o.cell=o.nearest=y*1000+x;o.gx=x*256+128;o.gy=y*256+128;
    o.global=o.panelAttack=o.panelSuspended=o.implicitStance=true;o.implicitAt=sampleClock(sh);
    o.stance=mission==11?unitmodes::AreaGuardStance:unitmodes::GuardStance;
    advancedObjects.add(p,id,uint32_t(nativeCount));
   }
   if(count)inferredCursor=(inferredCursor+examined)%count;
  }
 }
 // Match the pending-input horizon. After it expires, normal mission, queued
 // mission, destination and target checks still protect an ongoing command.
 if(sh->magnetronGlobal&&!snap.chat&&globalMagnetronPauseOverflow<0){
  // Never inspect all 16K worker candidates on the native callback. The
  // cursor advances across frames, so a busy roster is admitted fairly.
  // Each visited object must still pass the live native eligibility checks.
  const unsigned total=unsigned(globalVehicleCandidateCount);
  const unsigned candidateBudget=globalVehicleScan.budget(total);
  unsigned examined=0;
  for(;examined<candidateBudget;++examined){
   const int n=int(globalVehicleScan.index(total,examined));const uint32_t p=globalVehicleCandidateAt(n);
   serviceGlobalMagnetron(p,house);
  }
  globalVehicleScan.advance(total,examined);
 }else if(!sh->magnetronGlobal)globalVehicleScan.reset();
 // Explicit overrides do not demand a second world roster scan. Admit only
 // their own dense directory, with the same bounded rotating cursor.
 if(enabledPanelMagnetron()&&!snap.chat&&globalMagnetronPauseOverflow<0){
  const unsigned total=unitModeOverrides.size(),budget=panelMagnetronScan.budget(total);
  unsigned examined=0;
  for(;examined<budget;++examined){
   const auto&e=unitModeOverrides.at(panelMagnetronScan.index(total,examined));
   if(e.match==match&&e.house==house&&worldByID(e.unit.id)==e.unit.pointer&&
      unitmodes::magnetronAllowed(e.mode,sh->magnetronGlobal!=0,sh->magnetronDrop!=0)&&
      unitmodes::infiniteEnabled(e.mode,false)){serviceGlobalMagnetron(e.unit.pointer,house);}
  }
  panelMagnetronScan.advance(total,examined);
 }else panelMagnetronScan.reset();
#ifdef FEATURE_MEASURE
 int budget=recurringBudget(EventLane::Unload);FEATURE_MEASURE(UnloadAdmission,smartUnloadAdmissionTick(house,frame,budget));if(unloadCount||(sh->flags&EjectAssist))FEATURE_MEASURE(Unload,smartUnloadTick(house,frame,budget));
#else
 int budget=recurringBudget(EventLane::Unload);smartUnloadAdmissionTick(house,frame,budget);if(unloadCount||(sh->flags&EjectAssist))smartUnloadTick(house,frame,budget);
#endif
 // Advanced decisions use the selected shared Planner backend.
 // This state stores click intents and validates actor identities in either mode.
 for(int i=0;i<nativeCount;){auto&o=nativeOrders[i];
  const bool valid=persistentCombatIdentity(o.p,o.id,house)&&manualVersions.get(o.id)==o.token;
  if(!valid){removeOrder(i);continue;}
  if(o.global&&o.stance==unitmodes::AreaGuardStance&&kind(o.p)!=3&&runtimeDirectActions&&!sampleReadDepth){
   int mission=-1,queued=-1;uint32_t target=0,destination=0;int32_t x=0,y=0;
   if(read(o.p+0xAC,&mission,4)&&read(o.p+0xB4,&queued,4)&&read(o.p+0x2B4,&target,4)&&
      read(o.p+0x5A4,&destination,4)&&read(o.p+0x9C,&x,4)&&read(o.p+0xA0,&y,4)){
    if(!o.area.cell&&!o.area.nativeObject&&(mission==11||queued==11)){
     if(o.area.capture(o.p,mission==11&&!destination&&(queued==-1||queued==11),
        [](uint32_t p,void*out,size_t n){return read(p,out,n);},
        [](int cx,int cy){return readMapCell(cx,cy);},
        [](uint32_t p){return worldObjects.contains(p)&&kind(p)>=0;}))o.cell=o.area.cell;
    }
    if(o.area.managed&&mission==11&&queued==-1&&!target&&!destination&&o.area.arrived(x,y)){
     o.area.managed=o.area.returning=false;
    }
   }
  }
  ++i;
 }
 refreshAdvancedIndex();
 snap.advancedUnits=nativeCount;snap.unloadPending=queuedUnload.count;for(int i=0;i<unloadCount;++i)if(unloadPassengers[i].mode!=1)++snap.unloadPending;
}

