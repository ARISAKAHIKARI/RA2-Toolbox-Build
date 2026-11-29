#include "tactical_frame_read.h"
// Owned by the sole GameRuntime dispatcher. All attacks/reservations/releases are native events.

static compute::FrameHistory<missilecompute::Observation> missileFrames;static missilecompute::Observation missileObservation;static uint32_t missileApplied=0;
static missilecompute::Input missileInput,missileCapture;
static missilecompute::Workspace missileWorkspace;
static missilecompute::Result missileResult;
static bool missilePending,missileScanned;
static uint32_t missileSerial,missileScanTick,missileSettings;
static int missileSourceCursor,missileTargetCursor,missileManagedCursor,missileFrame=-1;
struct MissileSend {uint32_t id=0,pointer=0,token=0,target=0,tick=0;int frame=0,mission=-1;bool held=false;int holdStart=-1,releasedAt=-1;bool controlled=false;int advanceStart=-1,anchorX=0,anchorY=0;int observedRearm=-1,shotUntil=-1,shotDamage=0,shotHP=0;uint32_t shotTarget=0;};
static MissileSend missileSends[1024];static int missileSendCount;
struct MissileMotion {uint32_t id=0,pointer=0;int frame=-1,x=0,y=0,z=0;double vx=0,vy=0,vz=0;bool known=false;};
static MissileMotion missileMotion[256];static int missileMotionCursor;
struct MissileManual {uint32_t id=0,pointer=0;int frame=0;};
static MissileManual missileManual[1024];static int missileManualCount;
static bool missileManualBlocked;
static uint32_t missileManualPruneMatch;static int missileManualPruneFrame=-1;
static bool missileManualOverflowed(){return missileManualBlocked;}
static void pruneMissileManual(){
 // Reuse the canonical worker-built UID index. Rebuilding a 16K-entry
 // identity array and sorting it on the Game callback duplicated work
 // already completed by CommandRoster::build on the capture worker.
 static bool retired[1024];
 const auto collect=[&](int frame,uint32_t epoch)->bool{
  if(missileManualPruneMatch==epoch&&missileManualPruneFrame==frame)return false;
  // A candidate/stale index is not proof of absence. Bind the strict
  // current-frame roster and fail closed if that exact index is unavailable.
  if(!refreshWorldIndex(frame)||indexedFrame!=frame||!commandRosterReady())return false;
  for(int n=0;n<missileManualCount;++n){const auto&r=missileManual[n];retired[n]=false;
   // An input can follow this frame's capture; older raw facts cannot
   // retire an intent that was created later in the same logic frame.
   if(frame<=r.frame)continue;
   if(worldObjects.byId(r.id)!=r.pointer){retired[n]=true;continue;}
   const int mission=get<int>(r.pointer+0xAC),queued=get<int>(r.pointer+0xB4);
   retired[n]=!get<uint32_t>(r.pointer+0x2B4)&&!get<uint32_t>(r.pointer+0x5A4)&&
    (mission==5||mission==6||mission==11||mission==13)&&(queued==-1||queued==mission)&&frame-r.frame>=12;
  }
  return true;
 };
 const int frame=runtimeDirectActions?get<int>(0xA8ED84):worldFrame.key.frame;
 const uint32_t epoch=runtimeDirectActions?match:worldFrame.key.match;
 if(runtimeDirectActions){if(!collect(frame,epoch))return;}
 else {SampleReadScope source;if(!source||!collect(frame,epoch)||!source.complete())return;}
 missileManualPruneMatch=epoch;missileManualPruneFrame=frame;
 int kept=0;for(int n=0;n<missileManualCount;++n)if(!retired[n])missileManual[kept++]=missileManual[n];missileManualCount=kept;
}
static void pauseMissileForManual(uint32_t id,uint32_t pointer){
 if(!sh||!sh->missileEnabled)return;
 // The explicit input owns this actor now. In particular an accepted
 // cooperative Attack preserves its token; a later automatic Guard must not
 // overwrite it merely because the old missile-control token still matches.
 for(int n=0;n<missileSendCount;)if(missileSends[n].id==id)missileSends[n]=missileSends[--missileSendCount];else ++n;
 if(missileManualBlocked)return;
 for(int n=0;n<missileManualCount;++n)if(missileManual[n].id==id){missileManual[n]={id,pointer,get<int>(0xA8ED84)};return;}
 if(missileManualCount>=1024)pruneMissileManual();
 if(missileManualCount<1024)missileManual[missileManualCount++]={id,pointer,get<int>(0xA8ED84)};
 // No safe slot means we cannot distinguish this manual command later.
 // Latch off new fire control until explicit disable/reset or a new match;
 // neither elapsed time nor a free slot proves that untracked work ended.
 else missileManualBlocked=true;
}
static bool missileManuallyOwned(uint32_t p,bool observe=true){
 // Missing live fields do not prove the player's manual Attack/Move ended.
 // Fail closed for automatic fire, even when the UID itself is unreadable.
 uint32_t id=0;if(!p||!read(p+0x10,&id,sizeof id))return true;
 for(int n=0;n<missileManualCount;++n)if(missileManual[n].id==id){
  auto&r=missileManual[n];
  if(p!=r.pointer){if(observe)r=missileManual[--missileManualCount];return false;}
  int mission=0,queued=0;uint32_t target=0,destination=0;
  if(!read(p+0xAC,&mission,sizeof mission)||!read(p+0xB4,&queued,sizeof queued)||
     !read(p+0x2B4,&target,sizeof target)||!read(p+0x5A4,&destination,sizeof destination))return true;
  const bool ended=!target&&!destination&&(mission==5||mission==6||mission==11||mission==13)&&
    (queued==-1||queued==mission)&&get<int>(0xA8ED84)-r.frame>=12;
  if(ended){if(observe)r=missileManual[--missileManualCount];return false;}
  return true;
 }
 return false;
}
static int missileRecord(uint32_t id){for(int n=0;n<missileSendCount;++n)if(missileSends[n].id==id)return n;return -1;}
static void publishMissileHeld(){missileHoldCount=0;for(int n=0;n<missileSendCount;++n)missileHoldCount+=missileSends[n].held||missileSends[n].controlled;if(sh)sh->missileHeld=missileHoldCount;}
static void resetMissileControl(){
 missileManualBlocked=false;missileManualPruneMatch=0;missileManualPruneFrame=-1;
 missileManualCount=0;missileFrames.clear();missileApplied=sh?sh->missileComputed:0;missilePending=missileScanned=false;missileFrame=-1;missileSendCount=missileSourceCursor=missileTargetCursor=missileManagedCursor=missileHoldCount=0;
 // Every first motion observation advances the cursor; an already-empty
 // history does not need another 256-row write on an idle callback.
 if(missileMotionCursor){for(auto&m:missileMotion)m={};missileMotionCursor=0;}
 if(sh){sh->missileSources=sh->missileTargets=sh->missileIssued=sh->missileHeld=0;}
}
static bool missileTarget(uint32_t p,uint32_t house,bool rawOnly=false,bool deferAir=false){
 if(!p||!nativeEnemy(p,house)||get<uint32_t>(p+0x11C)||get<int>(p+0x220))return false;
 int k=kind(p);uint32_t t=typeOf(p,k);if(!t||!featureTypeAllowed(featuretypes::MissileTarget,t))return false;
 if(sh->missileScope==0){if(k!=0||!get<bool>(t+0xD68))return false;}
 else {if(k==3)return false;
  if(!deferAir){int airborne=0;if(rawOnly)airborne=rawObjectAirborne(p,k);else if(!objectAirQuery(p,&airborne))return false;if(!airborne)return false;}
 }
 return get<bool>(t+0x231)&&!get<bool>(t+0x233)&&!remaining(get<int>(p+0x18C),get<int>(p+0x194),get<int>(0xA8ED84));
}
static bool missileSource(uint32_t p,uint32_t house,bool rawOnly=false,bool deferAir=false){
 if(!p||stickyOwns(p)||!own(p,house)||kind(p)<0||get<bool>(p+0x1C8)||get<uint32_t>(p+0x11C)||!featureObjectAllowed(featuretypes::MissileDefense,p))return false;
 if(formationOwns(get<uint32_t>(p+0x10))||missileManuallyOwned(p,!rawOnly))return false;
 int at=missileRecord(get<uint32_t>(p+0x10));bool held=at>=0&&missileSends[at].held&&missileSends[at].token==manualVersions.get(get<uint32_t>(p+0x10));
 const int m=get<int>(p+0xAC),q=get<int>(p+0xB4);
 if((m!=1&&m!=5&&m!=6&&m!=11&&m!=13&&!(m==0&&held))||(q!=-1&&q!=m)||orderIndex(p)>=0||burstOwns(get<uint32_t>(p+0x10))||dodgeOwns(get<uint32_t>(p+0x10)))return false;
 // Never commandeer explicit movement. Only our own observed Attack may move.
 uint32_t target=get<uint32_t>(p+0x2B4);
 if(m==1&&target&&!missileTarget(target,house,rawOnly,deferAir))return false;
 if(kind(p)!=3&&(m==6||get<uint32_t>(p+0x5A4))&&
    !(m==1&&at>=0&&missileSends[at].controlled&&missileSends[at].pointer==p&&
      missileSends[at].token==manualVersions.get(get<uint32_t>(p+0x10))&&target==worldByID(missileSends[at].target)))return false;
 if((sh->flags&AntiTheft)&&antiTheftBuilding(p)&&antiTheftThreat(target,house))return false;
 uint32_t t=typeOf(p,kind(p));if(!t||(get<int>(t+0x684)>=0&&get<int>(p+0x2FC)<=0))return false;
 planner::Actor a{};rawCombatInfo(p,t,kind(p),a,true,true);if(a.flags&planner::BurstFiring)return false;
 for(const auto&w:a.weapons)if((w.flags&planner::AirWeapon)&&!(w.flags&planner::HealingWeapon)&&w.range>0)return true;
 return false;
}
static void sampleMissileMotion(uint32_t p,int frame){
 uint32_t id=get<uint32_t>(p+0x10);int at=-1;
 for(int n=0;n<256;++n)if(missileMotion[n].id==id&&missileMotion[n].pointer==p){at=n;break;}
 if(at<0){at=missileMotionCursor++%256;missileMotion[at]={};}
 auto&m=missileMotion[at];if(m.frame==frame)return;
 int x=get<int>(p+0x9C),y=get<int>(p+0xA0),z=get<int>(p+0xA4),dt=frame-m.frame;
 m.known=m.id==id&&dt>0&&dt<=30;
 if(m.known){m.vx=double(int64_t(x)-m.x)/dt;m.vy=double(int64_t(y)-m.y)/dt;m.vz=double(int64_t(z)-m.z)/dt;
  if(std::abs(m.vx)>512||std::abs(m.vy)>512||std::abs(m.vz)>512)m.known=false;}
 m.id=id;m.pointer=p;m.frame=frame;m.x=x;m.y=y;m.z=z;
}
static missilecompute::Edge missileEdgeFacts(uint32_t p,uint32_t q,uint32_t weapon,int close,int airborne,int sourceRecord=-2,int*motionCache=nullptr,const CombatProbeBatch*batch=nullptr,int targetIndex=-1){
 missilecompute::Edge e{};e.close=0;if(!weapon||!airborne)return e;
 // Only the pure raw selector supplies this callback-local batch. Native
 // selectors and final command admission still reread all live fields.
 const bool sampled=batch&&targetIndex>=0&&targetIndex<missilecompute::MaxTargets&&
  batch->sourceEpoch==batch->epoch&&batch->sourcePointer==p&&
  batch->targets[targetIndex].epoch==batch->epoch&&batch->targets[targetIndex].pointer==q;
 const auto*target=sampled?&batch->targets[targetIndex]:nullptr;
 auto info=rawWeaponInfo(weapon,true);int armor=target?target->armor:get<int>(typeOf(q,kind(q))+0x9C);
 if(armor<0||armor>10||!(info.flags&planner::AirWeapon)||!(info.selectMask&(1u<<armor))||
    (info.flags&(planner::HealingWeapon|planner::MindControlWeapon|planner::TemporalWeapon|planner::ParasiteWeapon|planner::LocomotorWeapon)))return e;
 double damage=double(get<int>(weapon+0xA4))*info.effectiveness[armor];if(damage<=0)return e;
 if(sh->lowDamageFilter&&!(get<double>(get<uint32_t>(weapon+0xAC)+0xA0+armor*8)>0.02))return e;
 const int px=sampled?batch->source.x:get<int>(p+0x9C),py=sampled?batch->source.y:get<int>(p+0xA0),pz=sampled?batch->source.z:get<int>(p+0xA4);
 const int qx=target?target->x:get<int>(q+0x9C),qy=target?target->y:get<int>(q+0xA0),qz=target?target->z:get<int>(q+0xA4);
 double dx=double(qx)-px,dy=double(qy)-py,dz=double(qz)-pz;
 double distance=std::sqrt(dx*dx+dy*dy+dz*dz);if(!std::isfinite(distance)||distance>1048576)return e;
 int eta=0;
 if(!close){
  int bonus=std::clamp(get<int>(typeOf(p,kind(p))+0x68C),-32768,32768);
  double range=std::max(0,info.range+bonus),gap=distance-range;
  // The selected raw/native range query controls the in-range estimate. This
  // gap only limits acquisition; the synced Attack mission owns actual fire.
  if(gap>missilecompute::AdvanceLeash||distance<info.minimum)return e;
  int at=sourceRecord==-2?missileRecord(get<uint32_t>(p+0x10)):sourceRecord;
  if(at>=0){const auto&r=missileSends[at];int frame=get<int>(0xA8ED84);
   if(r.releasedAt>=0&&frame-r.releasedAt<missilecompute::ReleaseGraceFrames)return e;
   if((sampled?batch->sourceKind:kind(p))!=3&&r.advanceStart>=0){double ax=double(px)-r.anchorX,ay=double(py)-r.anchorY;
    double tx=double(qx)-r.anchorX,ty=double(qy)-r.anchorY;
    if(frame-r.advanceStart>=missilecompute::MaxAdvanceFrames||ax*ax+ay*ay>=double(missilecompute::AdvanceLeash)*missilecompute::AdvanceLeash||
       std::sqrt(tx*tx+ty*ty)>range+missilecompute::AdvanceLeash)return e;
   }
  }
  int motionIndex=motionCache?*motionCache:-2;
  if(motionIndex==-2){const uint32_t id=get<uint32_t>(q+0x10);motionIndex=-1;
   for(int n=0;n<256;++n)if(missileMotion[n].id==id&&missileMotion[n].pointer==q){motionIndex=n;break;}
   if(motionCache)*motionCache=motionIndex;
  }
  const MissileMotion*motion=motionIndex>=0?&missileMotion[motionIndex]:nullptr;
  if(motion&&motion->known){double closing=distance>0?-(dx*motion->vx+dy*motion->vy+dz*motion->vz)/distance:0;
   if(sh->missileReserve&&(closing<=.5||gap/closing>missilecompute::LookAhead))return e;
   if((sampled?batch->sourceKind:kind(p))!=3&&closing<-.5)return e;
   eta=closing>.5?std::min(missilecompute::LookAhead,std::max(1,int(std::ceil(std::max(0.0,gap)/closing)))):missilecompute::LookAhead;
  }else eta=missilecompute::LookAhead;
 }
 e.damage=int(std::min(damage+0.999999,1000000.0));e.distance=uint32_t(std::min(distance*distance,double(UINT32_MAX)));e.eta=eta;e.close=close;return e;
}
// Execution validation always selects again from current live state.
static missilecompute::Edge missileEdge(uint32_t p,uint32_t q){
 uint32_t weapon=0;int slot=0,close=0,airborne=0;
 if(combatWeaponQuery(p,q,&weapon,&slot,&close,&airborne)<=0){missilecompute::Edge edge{};edge.close=0;return edge;}
 return missileEdgeFacts(p,q,weapon,close,airborne);
}
static void pruneMissileSends(uint32_t now){
 for(int n=0;n<missileSendCount;){auto&s=missileSends[n];uint32_t p=worldByID(s.id);
  if(p!=s.pointer||!p||!live(p)||!own(p,lastHouse)||manualVersions.get(s.id)!=s.token){missileSends[n]=missileSends[--missileSendCount];continue;}
  const int frame=get<int>(0xA8ED84),rearm=get<int>(p+0x2EC);uint32_t shot=worldByID(s.shotTarget);
  if(s.shotDamage&&(frame>=s.shotUntil||!shot||!missileTarget(shot,lastHouse)||get<int>(shot+0x6C)!=s.shotHP))s.shotDamage=0;
  // A newly started native rearm timer is observed fire evidence, not a hit.
  // Reserve one estimated shot briefly, then expire or clear on HP change.
  if(sh->missileReserve&&s.controlled&&rearm!=s.observedRearm&&get<int>(p+0xAC)==1&&remaining(rearm,get<int>(p+0x2F4),frame)>0){
   uint32_t q=worldByID(s.target);if(q&&get<uint32_t>(p+0x2B4)==q&&missileTarget(q,lastHouse)){auto e=missileEdge(p,q);if(e.damage&&e.close){s.shotTarget=s.target;s.shotDamage=e.damage;s.shotHP=get<int>(q+0x6C);s.shotUntil=frame+missilecompute::ShotReserveFrames;}}
  }s.observedRearm=rearm;
  int m=get<int>(p+0xAC);bool observed=s.mission>=0&&m==s.mission&&(m==0?!get<uint32_t>(p+0x2B4):m!=1||get<uint32_t>(p+0x2B4)==worldByID(s.target));
  if(observed){if(m!=0){s.held=false;s.holdStart=-1;}if(m==5){s.controlled=false;s.advanceStart=-1;s.releasedAt=get<int>(0xA8ED84);}s.mission=-1;}
  if(s.mission>=0&&DWORD(now-s.tick)>=350&&get<int>(0xA8ED84)-s.frame>=12)s.mission=-1;
  if(!s.held&&!s.controlled&&s.mission<0&&(s.releasedAt<0||get<int>(0xA8ED84)-s.releasedAt>=missilecompute::ReleaseGraceFrames)){missileSends[n]=missileSends[--missileSendCount];continue;}++n;
 }publishMissileHeld();
}
static bool submitMissile(uint32_t p,int action,uint32_t target,uint32_t house,int frame,DWORD now,bool advance=false){
 if(missileManualOverflowed()&&action!=5)return false;
 uint32_t id=get<uint32_t>(p+0x10);int at=missileRecord(id);if(at<0&&missileSendCount>=1024)return false;
 if(!planningRoom(2)||!outgoingRoom())return false;
 if(!nativeMission(house,id,action,action==0?0:target,0,0,0,0,taskarbiter::Owner::MissileDefense))return false;
 consumePlanning(2);++sh->missileIssued;if(at<0){at=missileSendCount++;missileSends[at]={};missileSends[at].observedRearm=get<int>(p+0x2EC);}
 auto&r=missileSends[at];r.id=id;r.pointer=p;r.token=manualVersions.get(id);r.target=target;r.tick=now;r.frame=frame;r.mission=action;
 if(action==1||action==0)r.controlled=true;
 if(action==0){r.held=true;r.holdStart=frame;}
 if(advance&&r.advanceStart<0){r.advanceStart=frame;r.anchorX=get<int>(p+0x9C);r.anchorY=get<int>(p+0xA0);}
 publishMissileHeld();return true;
}
static bool releaseMissileHolds(uint32_t house,int frame,DWORD now){
 pruneMissileSends(now);bool unknown=false;
 for(int n=0;n<missileSendCount;++n){auto&s=missileSends[n];if((!s.held&&!s.controlled)||s.mission==5)continue;
  // Cleanup owns an exact object locator from the accepted missile order.
  // Revalidate only that object; never rebuild the entire world roster to
  // release a small set of already-known holds during pause/exit.
  const uint32_t p=s.pointer;uint32_t id=0,owner=0;int health=0;
  uint8_t active=0,deactivated=0,alive=0;
  if(p<0x10000){s.held=s.controlled=false;s.mission=-1;s.releasedAt=frame;continue;}
  if(!readLiveWorld(p+0x10,&id,sizeof id)||
     !readLiveWorld(p+0x21C,&owner,sizeof owner)||
     !readLiveWorld(p+0x6C,&health,sizeof health)||
     !readLiveWorld(p+0x74,&active,sizeof active)||
     !readLiveWorld(p+0x81,&deactivated,sizeof deactivated)||
     !readLiveWorld(p+0x90,&alive,sizeof alive)){
   unknown=true;continue;
  }
  if(id!=s.id||owner!=house||health<=0||!active||deactivated||!alive){
   // The original object is gone, dead or no longer ours. Do not issue an
   // order to a reused address; retire only this stale local hold receipt.
   s.held=s.controlled=false;s.mission=-1;s.releasedAt=frame;continue;
  }
  // Explicit disable/exit also interrupts a burst: the user asked to stop
  // automation. Normal automatic releases below wait for burst completion.
  // Queue Guard after a pending Attack too, so disable ends automatic pursuit.
  if(!submitMissile(p,5,0,house,frame,now)){unknown=true;break;}
 }
 publishMissileHeld();
 return !unknown&&missileHoldCount==0;
}
static void applyMissileResult(const missilecompute::Result&r,uint32_t house,int frame,DWORD now,const missilecompute::Observation*source=nullptr){
 if(missileManualOverflowed())return;
 const auto&input=source?*source:missileObservation;
 if(r.match!=input.match||r.tick!=input.tick||r.frame!=input.frame||r.count<0||r.count>missilecompute::MaxOrders)return;
 if(missileSettings!=(sh->missileScope|(sh->missileAllocation<<8)|(sh->missileReserve<<16)|(sh->lowDamageFilter<<17)))return;
 for(int n=0;n<r.count;++n){
  if(!sh->missileEnabled||snap.chat||!freshness::valid(r.match,match,r.tick,r.frame,sampleClock(sh),frame,freshness::Tactical))break;
  int si=r.orders[n].source,ti=r.orders[n].target,action=r.orders[n].action;
  if(si<0||si>=input.count||(action!=missilecompute::Advance&&action!=0&&action!=1&&action!=5))continue;
  auto&s=input.sources[si];uint32_t p=worldByID(s.id);
  if(p!=s.pointer||manualVersions.get(s.id)!=s.token)continue;
  int at=missileRecord(s.id);if(at>=0&&missileSends[at].mission>=0)continue;
  uint32_t q=0;bool outside=false;
  if(action==5){
   if(at<0||(!missileSends[at].held&&!missileSends[at].controlled))continue;
   // External computation may return after a native burst has begun. Recheck
   // here as well as at snapshot time before an automatic Guard interrupts it.
   planner::Actor firing{};rawCombatInfo(p,typeOf(p,kind(p)),kind(p),firing,true,true);
   if(firing.flags&planner::BurstFiring)continue;
  }
  else {
   if(!missileSource(p,house))continue;
   if(ti<0||ti>=input.targetCount)continue;auto&t=input.targets[ti];q=worldByID(t.id);
   if(q!=t.pointer||!missileTarget(q,house))continue;auto e=missileEdge(p,q);if(!e.damage||(action==1&&!e.close))continue;outside=!e.close;
   if((action==0||(action==missilecompute::Advance&&kind(p)==3&&outside))&&at>=0&&missileSends[at].held&&get<int>(p+0xAC)==0&&!get<uint32_t>(p+0x2B4)){missileSends[at].target=get<uint32_t>(q+0x10);continue;}
   if(get<uint32_t>(p+0x2B4)==q&&at>=0&&missileSends[at].controlled){
    if(action==1&&get<int>(p+0xAC)==1&&!missileSends[at].held)continue;
    if(action==missilecompute::Advance&&missileSends[at].advanceStart>=0&&
       (get<int>(p+0xAC)==1||(kind(p)==3&&get<int>(p+0xAC)==0&&missileSends[at].held)))continue;
   }
  }
  // Hold is shared by buildings and mobile guns. The assigned ID stays in
  // tool metadata; Sleep carries no firing target. Legacy Advance remains opt-in.
  int mission=action;if(action==missilecompute::Advance)mission=kind(p)==3&&outside?0:1;
  if(!submitMissile(p,mission,q?get<uint32_t>(q+0x10):0,house,frame,now,action==missilecompute::Advance))break;
 }
}
// The producer has already sealed all raw pages. Re-entering a read scope
// after an optional native query only decodes that same immutable sample; it
// cannot acquire new bytes or extend a sample across the native boundary.
static bool collectMissileInput(uint32_t house,int frame,DWORD now,int&nextSourceCursor,int&nextTargetCursor,int&nextManagedCursor){
 auto&i=missileCapture;missilecompute::beginCapture(i);i.match=match;i.tick=now;i.frame=frame;i.mode=sh->missileAllocation|(sh->missileReserve?missilecompute::ReserveSleep:0);
 const bool native=sh->nativeCombatQueries!=0,deferredAir=native&&sh->missileScope!=0;
 struct Candidate {missilecompute::Target target;int after;};
 static Candidate candidates[16384]{};int candidateCount=0,allCount=0,visited=0;
 const bool direct=runtimeDirectActions&&compute::inside(sh->computeApplied,compute::MissileDefense);
 const auto collectTargets=[&]()->bool{
  // Retain the real observation age across the deferred native query phase.
  i.tick=sampleWorldSource&&sampleWorldSource->key.tick?sampleWorldSource->key.tick:now;
  Vec all{};if(!sampleRoster(0xA8EC78,all))return false;allCount=all.count;
  const auto directory=nativeRosterView(all);
  for(;visited<all.count&&candidateCount<(deferredAir?16384:missilecompute::MaxTargets);++visited){
   const int ordinal=(missileTargetCursor+visited)%all.count;
   const uint32_t q=rosterPointer(directory,all,ordinal);
   if(!missileTarget(q,house,true,deferredAir))continue;
   const auto* actor=nativeRosterBasic(directory,ordinal,BasicHealth|BasicTarget);
   uint32_t victim=actor?actor->target:get<uint32_t>(q+0x2B4);if(!worldObjects.contains(victim))victim=0;
   uint32_t priority=0;
   if(victim&&own(victim,house)){
    const auto* position=nativeRosterBasic(directory,ordinal,BasicPosition);
    const int x=position?position->x:get<int>(q+0x9C),y=position?position->y:get<int>(q+0xA0);
    const int64_t distance=std::abs(int64_t(x)-get<int>(victim+0x9C))+std::abs(int64_t(y)-get<int>(victim+0xA0));
    priority=distance<=3*256?2:1;
   }
   candidates[candidateCount++]={{get<uint32_t>(q+0x10),q,actor?actor->hp:get<int>(q+0x6C),priority},visited+1};
  }
  return true;
 };
 if(direct){if(!collectTargets())return false;}
 else {ObservationReadScope frameRead;if(!frameRead||!collectTargets()||!frameRead.complete())return false;}
 int acceptedThrough=visited;
 for(int n=0;n<candidateCount&&i.targetCount<missilecompute::MaxTargets;++n){const auto&candidate=candidates[n];const auto&t=candidate.target;
  // Native airborne queries are never invoked in a raw read scope. Preserve
  // full-roster traversal so ground candidates cannot starve later aircraft.
  if(deferredAir&&(worldByID(t.id)!=t.pointer||!missileTarget(t.pointer,house)))continue;
  i.targets[i.targetCount++]=t;if(i.targetCount==missilecompute::MaxTargets)acceptedThrough=candidate.after;
 }
 nextTargetCursor=allCount?(missileTargetCursor+acceptedThrough)%allCount:0;
 static MissileMotion motionBefore[256];static WeaponCacheEntry cacheBefore[1024]{};
 memcpy(motionBefore,missileMotion,sizeof missileMotion);memcpy(cacheBefore,weaponCache,sizeof weaponCache);
 const int motionCursorBefore=missileMotionCursor;
 auto failed=[&]{memcpy(missileMotion,motionBefore,sizeof missileMotion);missileMotionCursor=motionCursorBefore;memcpy(weaponCache,cacheBefore,sizeof weaponCache);return false;};
 static bool eligible[missilecompute::MaxSources];
 static int motionIndices[missilecompute::MaxTargets];std::fill_n(motionIndices,missilecompute::MaxTargets,-2);
 const auto collectSources=[&]()->bool{
  Vec all{};if(!sampleRoster(0xA8EC78,all))return false;
  const auto directory=nativeRosterView(all);
  for(int t=0;t<i.targetCount;++t){const auto&target=i.targets[t];if(direct&&worldByID(target.id)!=target.pointer)return false;sampleMissileMotion(target.pointer,frame);}
  static CombatProbeTargetSample targetSamples[missilecompute::MaxTargets];
  struct TargetPosition {int x,y;};
  static TargetPosition positions[missilecompute::MaxTargets];
  for(int t=0;t<i.targetCount;++t){
   targetSamples[t].epoch=0;
   if(!native){const auto q=i.targets[t].pointer;positions[t]={get<int>(q+0x9C),get<int>(q+0xA0)};}
  }
  CombatProbeBatch batch{targetSamples};
  // Raw selection uses the current weapon slots and a firing annulus; the
  // subsequent Edge permits at most AdvanceLeash beyond its cached range.
  // Take an upper bound of BOTH fresh and still-valid cached range facts.
  // Native selector geometry is not approximated by this broad phase.
  auto rawReach=[&](uint32_t p){
   const uint32_t type=typeOf(p,kind(p));if(!type)return int64_t(0);
   int slots[2];const int count=rawWeaponSlots(p,type,slots);
   const float veteran=get<float>(p+0x150);
   int range=0;
   for(int n=0;n<count;++n){
    const uint32_t weapon=rawWeapon(type,veteran,slots[n]);if(weapon<0x10000)continue;
    const int fresh=get<int>(weapon+0xB4);
    if(fresh>0&&fresh<65536)range=std::max(range,fresh);
    const auto&cached=weaponCache[(weapon>>4)&1023];
    if(cached.pointer==weapon&&cached.match==match&&frame>=cached.frame&&frame-cached.frame<30)
     range=std::max(range,cached.data.range);
   }
   const int bonus=std::clamp(get<int>(type+0x68C),0,32768);
   return int64_t(range)+bonus+missilecompute::AdvanceLeash;
  };
  auto add=[&](uint32_t p){if(i.count>=missilecompute::MaxSources||!p)return;for(int n=0;n<i.count;++n)if(i.sources[n].pointer==p)return;
   uint32_t id=get<uint32_t>(p+0x10);int at=missileRecord(id);bool held=at>=0&&missileSends[at].held,managed=at>=0&&missileSends[at].controlled;
   const bool source=missileSource(p,house,true,native);if(!held&&!managed&&!source)return;
   int n=i.count++;missilecompute::resetActiveRow(i,n);eligible[n]=source;auto&s=i.sources[n];s={id,p,manualVersions.get(id),rawObjectID(get<uint32_t>(p+0x2B4)),0};
   s.cooldown=remaining(get<int>(p+0x2EC),get<int>(p+0x2F4),frame);s.held=held;s.managed=managed;
   if(at>=0){const auto&record=missileSends[at];s.pending=record.target;s.pendingMission=record.mission;s.advanceFrames=record.advanceStart>=0?std::max(0,frame-record.advanceStart):-1;s.releaseFrames=record.releasedAt>=0?std::max(0,missilecompute::ReleaseGraceFrames-(frame-record.releasedAt)):0;s.committedTarget=record.shotTarget;s.committedDamage=record.shotDamage;}
   if((held||managed)&&s.pendingMission<0){planner::Actor firing{};rawCombatInfo(p,typeOf(p,kind(p)),kind(p),firing,true,true);if(firing.flags&planner::BurstFiring)s.pendingMission=missilecompute::TransientBusy;}
   if(source&&!native){
    const int64_t reach=rawReach(p);const int px=get<int>(p+0x9C),py=get<int>(p+0xA0);
    for(int t=0;t<i.targetCount;++t){
     const int64_t dx=int64_t(positions[t].x)-px,dy=int64_t(positions[t].y)-py;
     // A square enclosing both possible range circles is sufficient; keep
     // boundary points and every uncertain/close pair on the original path.
     if(reach>0&&(dx>reach||dx< -reach||dy>reach||dy< -reach))continue;
     uint32_t weapon=0;int slot=0,close=0,airborne=0;
     if(sampledCombatWeaponQuery(batch,t,p,i.targets[t].pointer,&weapon,&slot,&close,&airborne)>0)i.edges[n][t]=missileEdgeFacts(p,i.targets[t].pointer,weapon,close,airborne,at,&motionIndices[t],&batch,t);
    }
   }
  };
  int revisited=0,managedBudget=i.targetCount?missilecompute::MaxSources/2:missilecompute::MaxSources;
  for(;revisited<missileSendCount&&i.count<managedBudget;++revisited){const auto&r=missileSends[(missileManagedCursor+revisited)%missileSendCount];if(r.held||r.controlled)add(worldByID(r.id));}
  nextManagedCursor=missileSendCount?(missileManagedCursor+revisited)%missileSendCount:0;
  visited=0;if(i.targetCount)for(;visited<all.count&&i.count<missilecompute::MaxSources;++visited)
   add(rosterPointer(directory,all,(missileSourceCursor+visited)%all.count));
  nextSourceCursor=all.count?(missileSourceCursor+visited)%all.count:0;
  return true;
 };
 if(direct){if(!collectSources())return failed();}
 else {ObservationReadScope frameRead;if(!frameRead||!collectSources()||!frameRead.complete())return failed();}
 if(native){
  struct Query {uint32_t weapon;int close,airborne,status;};
  static Query queries[missilecompute::MaxSources][missilecompute::MaxTargets];
  for(int n=0;n<i.count;++n){const auto&s=i.sources[n];bool current=eligible[n]&&worldByID(s.id)==s.pointer&&missileSource(s.pointer,house);
   for(int t=0;t<i.targetCount;++t){auto&q=queries[n][t];q={};const auto&target=i.targets[t];
    if(!current||worldByID(target.id)!=target.pointer)continue;
    int slot=0;q.status=combatWeaponQuery(s.pointer,target.pointer,&q.weapon,&slot,&q.close,&q.airborne);
   }
  }
  const auto collectEdges=[&]()->bool{
   for(int n=0;n<i.count;++n){
    const auto&s=i.sources[n];
    if(direct&&worldByID(s.id)!=s.pointer)continue;
    const int record=missileRecord(s.id);
    for(int t=0;t<i.targetCount;++t){const auto&q=queries[n][t];const auto&target=i.targets[t];
     if(q.status>0&&(!direct||worldByID(target.id)==target.pointer))
      i.edges[n][t]=missileEdgeFacts(s.pointer,target.pointer,q.weapon,q.close,q.airborne,record,&motionIndices[t]);
    }
   }
   return true;
  };
  if(direct){if(!collectEdges())return failed();}
  else {ObservationReadScope frameRead;if(!frameRead||!collectEdges()||!frameRead.complete())return failed();}
 }
 compute::copyInput(missileInput,i);missilecompute::observe(missileObservation,i);return true;
}
static bool missileControlTick(uint32_t house,int frame,DWORD now){
 // releaseMissileHolds owns its own prune on either cleanup branch.
 if(!sh->missileEnabled){missilePending=false;releaseMissileHolds(house,frame,now);if(!missileSendCount)resetMissileControl();return false;}
 if(missileManualOverflowed()){
  missileFrames.clear();missileApplied=sh->missileComputed;missilePending=missileScanned=false;missileFrame=-1;
  sh->missileSources=sh->missileTargets=0;releaseMissileHolds(house,frame,now);return false;
 }
 pruneMissileSends(now);
 if(snap.chat||!simulationReady())return false;
 uint32_t settings=sh->missileScope|(sh->missileAllocation<<8)|(sh->missileReserve<<16)|(sh->lowDamageFilter<<17);
 if(settings!=missileSettings){missileFrames.clear();missileApplied=sh->missileComputed;missilePending=missileScanned=false;missileFrame=-1;missileSettings=settings;}
 const bool outside=!compute::inside(sh->computeApplied,compute::MissileDefense);
 if(outside&&compute::newer(sh->missileComputed,missileApplied)){
  const uint32_t completed=sh->missileComputed;long seq=sh->missileResultSeq;
  if(!(seq&1)){MemoryBarrier();missileResult=sh->missileResult;MemoryBarrier();if(seq==sh->missileResultSeq&&completed==sh->missileComputed){missileApplied=completed;if(const auto*source=missileFrames.find(completed)){applyMissileResult(missileResult,house,frame,now,source);if(const auto*c=missileFrames.cursors(completed)){missileSourceCursor=(*c)[0];missileTargetCursor=(*c)[1];missileManagedCursor=(*c)[2];}}}}
 }
 if(outside&&!externalInputFrame)return false;
 if(frame==missileFrame)return false;
 if(!outside&&missileScanned&&DWORD(now-missileScanTick)<1000u/std::clamp(uint32_t(sh->missileScanHz),1u,60u))return false;
 int nextSourceCursor=0,nextTargetCursor=0,nextManagedCursor=0;
 if(!collectMissileInput(house,frame,now,nextSourceCursor,nextTargetCursor,nextManagedCursor))return false;
 missileFrame=frame;missileScanTick=now;missileScanned=true;
 if(!outside){missileSourceCursor=nextSourceCursor;missileTargetCursor=nextTargetCursor;missileManagedCursor=nextManagedCursor;}
 const auto&i=missileInput;sh->missileSources=i.count;sh->missileTargets=i.targetCount;if(!i.count)return true;
 if(!outside)applyMissileResult(missilecompute::calculateWithWorkspace(i,missileWorkspace),house,frame,now);
 else {InterlockedIncrement(&sh->missileInputSeq);MemoryBarrier();compute::copyInput(sh->missileInput,i);missileSerial=compute::nextTask(sh->missileTask);missileFrames.retain(missileSerial,missileObservation,{nextSourceCursor,nextTargetCursor,nextManagedCursor});sh->missileTask=missileSerial;MemoryBarrier();InterlockedIncrement(&sh->missileInputSeq);missilePending=true;notifyHost();}
 return true;
}
