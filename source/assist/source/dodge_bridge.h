#include "tactical_frame_read.h"
// Observe shots, then submit the original synchronized Scatter event (0x07).
// Native aircraft Scatter supplies attacker coordinates; EventClass Scatter
// supplies the engine's default coordinate. Both dispatch Scatter(...,true,false).
// Do not call Scatter locally: its destination/randomness must run on all peers.
struct DodgeJob {
 uint32_t serial=0,id=0,pointer=0,token=0;int sentFrame=0,quietFrame=0,lastSeen=0,x=0,y=0;uint32_t sentAt=0,lastSeenAt=0;
 bool active=false,observed=false,marker=false;uint32_t shots[32]{};unsigned shotNext=0;
 gateway::Receipt receipt{};
 uint32_t reverseAt=0;
};
static DodgeJob dodgeJobs[512];static int dodgeCursor,dodgeJobCursor;static uint32_t dodgeSerial,dodgeTask;static bool dodgePending;
struct DodgeThreatRef {uint32_t pointer,target;bool projectile;uint32_t id;};static DodgeThreatRef dodgeThreatRefs[8192];static int dodgeThreatCount;
static dodgecompute::DiscoveryFrame dodgeDiscovery;
static int dodgeRetryAt=-1;
static bool collectDodgeThreats(){
 // Draining existing jobs after disable never consumes new threats.
 if(!dodgecompute::needsThreatDiscovery(runtimeDirectActions,sh->dodgeEnabled!=0)){dodgeThreatCount=0;return true;}
 static DodgeThreatRef next[8192];int count=0;
 const auto collect=[&]()->bool{
 // BulletClass::Array and fields are checked against YRpp and native
 // Construct 4664C0: owner B0, target 10C, damage 6C, type AC.
 Vec bullets{};if(!sampleRoster(0xA8ED40,bullets))return false;
 for(int n=0;n<bullets.count&&count<8192;++n){uint32_t q=item(bullets,n);
  if(!q||get<uint32_t>(q)!=0x7E46E4||get<bool>(q+0x81)||!get<bool>(q+0x90)||get<int>(q+0x6C)<=0)continue;
  uint32_t owner=get<uint32_t>(q+0xB0);if(!worldObjects.contains(owner))continue;int k=kind(owner);
  if(k!=0&&k!=2)continue;uint32_t type=typeOf(owner,k);
  if(!type||get<bool>(type+0xD68)||(k!=0&&!get<bool>(owner+0x134)&&get<int>(owner+0x94)!=3))continue;
  next[count++]={q,get<uint32_t>(q+0x10C),true,get<uint32_t>(q+0x10)};
 }
 Vec all{};if(!sampleRoster(0xA8EC78,all))return false;
 const auto directory=nativeRosterView(all,NativeRosterGroup::Vehicle);
 for(int n=0;n<rosterCount(directory,all)&&count<8192;++n){
  const uint32_t q=rosterPointer(directory,all,n);
  if(!q||(!directory&&kind(q)!=2))continue;
  const auto* actor=nativeRosterBasic(directory,n,BasicTarget);
  uint32_t target=actor?actor->target:get<uint32_t>(q+0x2B4);
  if(!worldObjects.contains(target)){
   actor=nativeRosterBasic(directory,n,BasicDestination);
   target=actor?actor->destination:get<uint32_t>(q+0x5A4);
  }
  if(worldObjects.contains(target))next[count++]={q,target,false,get<uint32_t>(q+0x10)};
 }
 return true;
 };
 if(runtimeDirectActions){if(!collect())return false;}
 else {ObservationReadScope frameRead;if(!frameRead||!collect()||!frameRead.complete())return false;}
 memcpy(dodgeThreatRefs,next,size_t(count)*sizeof(next[0]));dodgeThreatCount=count;return true;
}
// A sealed roster is a candidate list, not current permission to dereference a
// destroyed/reused projectile during native submission or effect observation.
static bool dodgeThreatCurrent(const DodgeThreatRef&ref){
 uint32_t id=0,vt=0;uint8_t limbo=1,alive=0;int hp=0;
 if(!ref.pointer||!ref.id||!read(ref.pointer+0x10,&id,sizeof id)||id!=ref.id)return false;
 if(!ref.projectile)return worldObjects.contains(ref.pointer)&&kind(ref.pointer)==2;
 return read(ref.pointer,&vt,sizeof vt)&&vt==0x7E46E4&&read(ref.pointer+0x81,&limbo,sizeof limbo)&&!limbo&&
  read(ref.pointer+0x90,&alive,sizeof alive)&&alive&&read(ref.pointer+0x6C,&hp,sizeof hp)&&hp>0;
}
static compute::FrameHistory<dodgecompute::Input> dodgeFrames;static uint32_t dodgeApplied=0;
static dodgecompute::Input dodgeInput,dodgeCapture;static dodgecompute::Result dodgeResult;
static int dodgeIndex(uint32_t id){for(int n=0;n<dodgeCount;++n)if(dodgeJobs[n].id==id)return n;return -1;}
static bool dodgeOwns(uint32_t id){int n=dodgeIndex(id);return n>=0&&dodgeJobs[n].active;}
static void finishDodge(DodgeJob&j,bool cancelled=false){
 if(!j.active)return;
 actorLeaseArbiter.release(match,j.id,j.receipt.serial);
 if(cancelled)gateway::cancelled(j.receipt,gateway::Failure::Superseded);
 else if(j.observed)gateway::finished(j.receipt);
 else {j.receipt.phase=gateway::Phase::Expired;j.receipt.failure=gateway::Failure::Stale;}
 recordReceipt(j.receipt);j.active=false;
}
static void cancelDodge(uint32_t id){int n=dodgeIndex(id);if(n>=0){finishDodge(dodgeJobs[n],true);dodgeJobs[n]=dodgeJobs[--dodgeCount];}}
static void resetDodgeControl(){dodgeCount=dodgeCursor=dodgeJobCursor=0;dodgePending=false;dodgeDiscovery={};dodgeRetryAt=-1;dodgeFrames.clear();dodgeApplied=sh?sh->dodgeComputed:0;if(sh)sh->dodgeActive=sh->dodgeIssued=0;}
static bool dodgeSource(uint32_t p,uint32_t house,const NativeRosterView* view=nullptr,int ordinal=0){
 if(!p||stickyOwns(p))return false;
 const auto* actor=view?nativeRosterBasic(*view,ordinal,BasicClass|BasicOwner):nullptr;
 const int k=actor?actor->kind:kind(p);if(k!=1&&k!=2)return false;
 if(actor){
  if(actor->owner!=house)return false;
  actor=nativeRosterBasic(*view,ordinal,BasicHealth|BasicMap|BasicLife|BasicCarrier|BasicDisabled);
  if(!actor||!actor->live()||actor->disabled||actor->carrier)return false;
  actor=nativeRosterBasic(*view,ordinal,BasicType);
 }else if(!own(p,house)||get<bool>(p+0x1C8)||get<uint32_t>(p+0x11C))return false;
 const uint32_t type=actor?actor->type:typeOf(p,k);
 if(!type||!featureTypeAllowed(featuretypes::Dodge,type))return false;
 planner::Actor a{};rawCombatInfo(p,type,k,a,false);if(a.flags&(planner::Airborne|planner::Manipulated|planner::Protected))return false;
 actor=view?nativeRosterBasic(*view,ordinal,BasicMissions):nullptr;
 const int m=actor?actor->mission:get<int>(p+0xAC);
 return m==1||m==2||m==5||m==6||m==11||m==13||m==29;
}
static int dodgeThreat(uint32_t p,uint32_t q,uint32_t house){
 if(!q||q==p||!live(q)||get<uint32_t>(q+0x11C)||get<int>(q+0x220))return 0;
 int k=kind(q);uint32_t type=typeOf(q,k);if(!type)return 0;
 int64_t dx=int64_t(get<int>(p+0x9C))-get<int>(q+0x9C),dy=int64_t(get<int>(p+0xA0))-get<int>(q+0xA0);
 if(dx< -16384||dx>16384||dy< -16384||dy>16384)return 0;int64_t distance=dx*dx+dy*dy;
 uint32_t target=get<uint32_t>(q+0x2B4),dest=k==3?0:get<uint32_t>(q+0x5A4);
 // Original INI readers: Crusher +D28, OmniCrusher +D29, resistance +D2A;
 // ObjectType::Crushable +22D. No local rank/ability/ownership modifications.
 if(nativeEnemy(q,house)&&k==2&&(get<bool>(type+0xD28)||get<bool>(type+0xD29))&&distance<=int64_t(640)*640&&
    (target==p||dest==p)&&(get<int>(q+0xAC)==2||get<int>(q+0xAC)==1)){
  uint32_t ownType=typeOf(p,kind(p));if(get<bool>(type+0xD29)?!get<bool>(ownType+0xD2A):get<bool>(ownType+0x22D))return 1;
 }
 return 0;
}
static bool dodgeBusy(uint32_t p,int frame){
 // UnitClass::Scatter 743A50 checks PrimaryFacing::IsRotating (4C9480)
 // and Destination before choosing another cell. Read the same timer fields.
 bool rotating=get<short>(p+0x388+0x14)>0&&remaining(get<int>(p+0x388+8),get<int>(p+0x388+0x10),frame)>0;
 int queued=get<int>(p+0xB4);
 return rotating||get<uint32_t>(p+0x5A4)||queued==2||queued==29;
}
static bool dodgeSeen(const DodgeJob&j,uint32_t id){for(auto shot:j.shots)if(shot==id)return true;return false;}
static void dodgeRemember(DodgeJob&j,const dodgecompute::Source&s,DWORD now){
 if(s.count){j.lastSeen=s.frame;j.lastSeenAt=now;}
 for(int k=0;k<s.count;++k)if(s.shots[k]&&!dodgeSeen(j,s.shots[k]))j.shots[j.shotNext++%32]=s.shots[k];
}
static void dodgeObserve(uint32_t p,uint32_t house,dodgecompute::Source&s,const dodgecompute::ThreatIndex*index=nullptr){
 s.id=get<uint32_t>(p+0x10);s.pointer=p;s.token=manualVersions.get(s.id);s.frame=get<int>(0xA8ED84);s.busy=dodgeBusy(p,s.frame);
 int j=dodgeIndex(s.id);if(j>=0){const auto&job=dodgeJobs[j];s.job=job.serial;s.active=job.active;s.sentAt=job.sentAt;s.quietFrame=job.quietFrame;s.observed=job.observed;}
 int px=get<int>(p+0x9C),py=get<int>(p+0xA0);
 if(!sh->dodgeEnabled)return;
 auto observe=[&](int n)->bool{
  if(s.count>=dodgecompute::MaxThreats)return false;
  const auto&ref=dodgeThreatRefs[n];uint32_t q=ref.pointer;if(!dodgeThreatCurrent(ref))return true;
  if(!ref.projectile){if(dodgeThreat(p,q,house)){++s.count;s.freshThreat=1;}return true;}
  int64_t dx=int64_t(get<int>(q+0x140))-px,dy=int64_t(get<int>(q+0x144))-py;
  if(dx < -8192||dx>8192||dy < -8192||dy>8192)return true;
  const uint32_t target=get<uint32_t>(q+0x10C);
  if(target!=p&&(worldObjects.contains(target)||target!=readMapCell(px/256,py/256)))return true;
  uint32_t id=get<uint32_t>(q+0x10);if(!id)return true;
  s.shots[s.count++]=id;if(j<0||!dodgeSeen(dodgeJobs[j],id))s.freshThreat=1;
  return true;
 };
 if(index)index->visit(p,readMapCell(px/256,py/256),observe);
 else for(int n=0;n<dodgeThreatCount;++n)if(!observe(n))break;
}
static int createDodge(const dodgecompute::Source&s,DWORD now){
 int n=dodgeIndex(s.id);if(n>=0)return n;
 if(dodgeCount==512){int oldest=-1;uint32_t oldestAge=0;for(int k=0;k<dodgeCount;++k)if(!dodgeJobs[k].active){uint32_t age=uint32_t(now-dodgeJobs[k].lastSeenAt);if(oldest<0||age>oldestAge){oldest=k;oldestAge=age;}}
  if(oldest<0)return -1;dodgeJobs[oldest]=dodgeJobs[--dodgeCount];}
 n=dodgeCount++;auto&j=dodgeJobs[n];j={};j.serial=++dodgeSerial;if(!j.serial)j.serial=++dodgeSerial;
 j.id=s.id;j.pointer=s.pointer;j.token=s.token;j.lastSeen=s.frame;j.lastSeenAt=now;return n;
}
// A missing sealed page is not evidence that a live dodge owner disappeared.
// Return -1 only after a complete same-frame source observation; 0 is unknown.
static int dodgeSourceKnowledge(uint32_t p,uint32_t house,bool candidateOnly=false){
 if(!p)return -1;
 if(runtimeDirectActions&&!candidateOnly)return dodgeSource(p,house)?1:-1;
 SampleReadScope sample(candidateOnly);if(!sample)return 0;
 const bool eligible=dodgeSource(p,house);
 return sample.complete()?(eligible?1:-1):0;
}
static void updateDodgeJobs(uint32_t house,int frame,DWORD now,bool candidateOnly=false){
 // An unavailable/stale worker roster is UNKNOWN, not proof that every
 // active dodge owner disappeared. Only a complete same-frame index can
 // authorize membership-based retirement.
 if(indexedFrame!=frame||(!commandRosterReady()&&!candidateOnly))return;
 for(int n=0;n<dodgeCount;){auto&j=dodgeJobs[n];
  // A complete index can prove absence. worldByID adds another fallible
  // live UID read; its failure cannot retire an otherwise owned job.
  const uint32_t p=worldObjects.byId(j.id);
  if((p!=j.pointer&&(!candidateOnly||p))||manualVersions.get(j.id)!=j.token||(!j.active&&(!sh->dodgeEnabled||dodgecompute::retentionExpired(now,j.lastSeenAt)))){
   cancelDodge(j.id);continue;
  }
  if(!p){++n;continue;}
  uint32_t uid=0;if(!read(p+0x10,&uid,sizeof uid)){++n;continue;}
  if(uid!=j.id){cancelDodge(j.id);continue;}
  const int eligible=dodgeSourceKnowledge(p,house,candidateOnly);
  if(eligible<0&&!candidateOnly){cancelDodge(j.id);continue;}
  if(eligible<=0||(candidateOnly&&!dodgeSource(p,house))){++n;continue;}
  if(j.active){
   const auto owner=j.receipt.owner==taskarbiter::Owner::Scatter?taskarbiter::Owner::Scatter:taskarbiter::Owner::Dodge;
   if(owner==taskarbiter::Owner::Scatter&&!actorLeaseArbiter.canIssue(match,frame,j.id,p,j.token,owner)){
    finishDodge(j,true);++n;continue;
   }
   int x=0,y=0,queued=0,rotatingStart=0,rotatingDuration=0;uint32_t destination=0;
   short rotatingFlag=0;uint8_t marker=0;
   // Validate all fields before changing a receipt, quiet clock or position.
   // One failed live read must not synthesize movement to coordinate (0,0).
   if(!read(p+0x9C,&x,sizeof x)||!read(p+0xA0,&y,sizeof y)||
      !read(p+0x5A4,&destination,sizeof destination)||!read(p+0xB4,&queued,sizeof queued)||
      !read(p+0x6B2,&marker,sizeof marker)||!read(p+0x39C,&rotatingFlag,sizeof rotatingFlag)||
      !read(p+0x390,&rotatingStart,sizeof rotatingStart)||!read(p+0x398,&rotatingDuration,sizeof rotatingDuration)){
    ++n;continue;
   }
   const bool moved=x!=j.x||y!=j.y;
   const bool busy=(rotatingFlag>0&&remaining(rotatingStart,rotatingDuration,frame)>0)||
      destination||queued==2||queued==29;
   if(!j.observed&&(moved||destination||queued==2||(!j.marker&&marker))){
    j.observed=true;j.quietFrame=frame;gateway::observed(j.receipt,now);recordReceipt(j.receipt);
   }
   if(moved||busy)j.quietFrame=frame;
   j.x=x;j.y=y;
   actorLeaseArbiter.record(match,frame,j.id,p,j.token,owner,j.receipt.serial);
  }
  ++n;
 }
}
// Return the first unprocessed decision when the queue or budget is full.
static int applyDodgeResult(const dodgecompute::Result&r,uint32_t house,int frame,DWORD now,const dodgecompute::Input*source=nullptr,bool candidateOnly=false,int first=0){
 if(indexedFrame!=frame||(!commandRosterReady()&&!candidateOnly))return -1;
 const auto&input=source?*source:dodgeInput;
 if(r.match!=input.match||r.tick!=input.tick||r.frame!=input.frame||r.count!=input.count||first<0||first>=r.count||r.count>dodgecompute::MaxSources)return -1;
 for(int n=first;n<r.count;++n){if(!freshness::valid(r.match,match,r.tick,r.frame,now,frame,freshness::Tactical)||snap.chat)break;
  const auto&old=input.sources[n];uint32_t p=worldObjects.byId(old.id);int j=dodgeIndex(old.id);
  if(manualVersions.get(old.id)!=old.token||(p!=old.pointer&&(!candidateOnly||p))){cancelDodge(old.id);continue;}
  if(!p)continue;
  uint32_t uid=0;if(!read(p+0x10,&uid,sizeof uid))continue;
  if(uid!=old.id){cancelDodge(old.id);continue;}
  const int eligible=dodgeSourceKnowledge(p,house,candidateOnly);
  if(eligible<0&&!candidateOnly){cancelDodge(old.id);continue;}
  if(eligible<=0||(candidateOnly&&!dodgeSource(p,house)))continue;
  if((old.job&&(j<0||dodgeJobs[j].serial!=old.job))||(!old.job&&j>=0))continue;
  dodgecompute::Source s{};dodgeObserve(p,house,s);auto liveDecision=dodgecompute::decide(s,now);auto d=r.decisions[n];
  if(s.token!=old.token||d.scatter!=liveDecision.scatter||d.release!=liveDecision.release)continue;
  if(d.scatter){
   if(!planningRoom(4)||!outgoingRoom())return n;
   j=createDodge(s,now);if(j<0)continue;
   gateway::Receipt receipt;
   if(!nativeObjectEvent(get<int>(house+0x30),0x07,s.id,OrderAuthority::Local,&receipt))continue;
   consumePlanning(4);++sh->dodgeIssued;cancelBurst(s.id);
   auto&job=dodgeJobs[j];job.active=true;job.observed=false;job.sentFrame=job.quietFrame=frame;job.sentAt=now;
   job.x=get<int>(p+0x9C);job.y=get<int>(p+0xA0);job.marker=get<bool>(p+0x6B2);job.receipt=receipt;
  }else if(j<0&&(s.busy&&s.count))j=createDodge(s,now);
  if(j>=0){dodgeRemember(dodgeJobs[j],s,now);if(d.release)finishDodge(dodgeJobs[j]);}
 }
 return -1;
}
// Both dodge modes use the same Host calculation/publication path. The third
// retained cursor records the mode so an old async result cannot cross modes.
static void dispatchDodgeCalculation(uint32_t house,int frame,DWORD now,int nextCursor,int nextJobCursor,int mode,bool candidateOnly=false){
 const auto&i=dodgeInput;if(!i.count)return;
 if(compute::inside(sh->computeApplied,compute::Dodge)){
  const auto result=dodgecompute::calculate(i);
  if(runtimeDirectActions&&!candidateOnly&&mode==1){
   dodgeResult=result;
   dodgeRetryAt=applyDodgeResult(dodgeResult,house,frame,now);
  }else applyDodgeResult(result,house,frame,now,nullptr,candidateOnly);
  return;
 }
 if(!externalInputFrame&&!candidateOnly)return;
 InterlockedIncrement(&sh->dodgeInputSeq);MemoryBarrier();sh->dodgeInput=i;
 dodgeTask=compute::nextTask(sh->dodgeTask);dodgeFrames.retain(dodgeTask,i,{nextCursor,nextJobCursor,mode});
 sh->dodgeTask=dodgeTask;MemoryBarrier();InterlockedIncrement(&sh->dodgeInputSeq);dodgePending=true;notifyHost();
}
#include "reverse_dodge_bridge.h"
// Capture only facts. Native events, identity/lease checks and receipt changes
// run after this scope has restored live reads.
static bool collectDodgeInput(uint32_t house,int frame,DWORD now,int&nextCursor,int&nextJobCursor){
 auto&i=dodgeCapture;
 const auto collect=[&]()->bool{
 memset(&i,0,sizeof i);i.match=match;
 // Native capture uses the current dispatch time; legacy samples retain provenance.
 i.tick=sampleWorldSource&&sampleWorldSource->key.tick?sampleWorldSource->key.tick:now;
 i.frame=sampleWorldSource?sampleWorldSource->key.frame:frame;
 // Native observation is read-only until dispatchDodgeCalculation. Index
 // both vehicle links and the CURRENT projectile target, not old references.
 // No index is retained across callbacks or used by the command recheck.
 static dodgecompute::ThreatIndex threatIndex;
 const dodgecompute::ThreatIndex*index=nullptr;
 if(runtimeDirectActions&&sh->dodgeEnabled){
  threatIndex.clear();bool complete=true;
  for(int n=0;n<dodgeThreatCount;++n){
   const auto&ref=dodgeThreatRefs[n];if(!dodgeThreatCurrent(ref))continue;
   const auto q=ref.pointer;
   if(ref.projectile)complete=threatIndex.add(get<uint32_t>(q+0x10C),n)&&complete;
   else{
    const auto target=get<uint32_t>(q+0x2B4),destination=get<uint32_t>(q+0x5A4);
    complete=threatIndex.add(target,n)&&complete;
    if(destination!=target)complete=threatIndex.add(destination,n)&&complete;
   }
  }
  if(complete){threatIndex.seal();index=&threatIndex;}
 }
 int checkedJobs=0;
 for(;checkedJobs<dodgeCount&&i.count<dodgecompute::MaxSources/2;++checkedJobs){const auto&j=dodgeJobs[(dodgeJobCursor+checkedJobs)%dodgeCount];
  if(j.active&&(!runtimeDirectActions||worldObjects.byId(j.id)==j.pointer)&&get<uint32_t>(j.pointer+0x10)==j.id)dodgeObserve(j.pointer,house,i.sources[i.count++],index);
 }
 nextJobCursor=dodgeCount?(dodgeJobCursor+checkedJobs)%dodgeCount:0;
 // A complete empty threat list cannot generate a new scatter decision.
 // Keep active-job release/receipt observations above and retain the
 // discovery cursor for the next real threat. No second full Techno walk.
 if(!dodgecompute::needsSourceDiscovery(runtimeDirectActions,sh->dodgeEnabled!=0,dodgeThreatCount)){
  nextCursor=dodgeCursor;return true;
 }
 Vec all{};if(!sampleRoster(0xA8EC78,all))return false;int visited=0,checked=0;
 const auto directory=nativeRosterView(all);
 if(sh->dodgeEnabled)for(;visited<all.count&&i.count<dodgecompute::MaxSources&&checked<dodgecompute::MaxSources;++visited){
  const int n=(dodgeCursor+visited)%all.count;
  const uint32_t p=rosterPointer(directory,all,n);
  if(!dodgeSource(p,house,&directory,n)||dodgeOwns(get<uint32_t>(p+0x10)))continue;++checked;
  dodgecompute::Source source{};dodgeObserve(p,house,source,index);if(source.count)i.sources[i.count++]=source;
 }
 nextCursor=all.count?(dodgeCursor+visited)%all.count:0;
 return true;
 };
 if(runtimeDirectActions){if(!collect())return false;}
 else {ObservationReadScope frameRead;if(!frameRead||!collect()||!frameRead.complete())return false;}
 dodgeInput=i;return true;
}
static int dodgeDiscoveryMode(){return sh->dodgeEnabled?(sh->dodgeMode==0?0:1):2;}
static bool dodgeRetryReady(int mode){
 if(mode==0)return reverseDodgeRetryCount&&outgoingRoom();
 return mode==1&&dodgeRetryAt>=0&&planningRoom(4)&&outgoingRoom();
}
static bool dodgeIndexNeeded(uint32_t house,int frame,DWORD now){
 if(!sh->dodgeEnabled&&!dodgeCount)return false;
 const int mode=dodgeDiscoveryMode();
 if(!runtimeDirectActions||!dodgeDiscovery.same(match,house,frame,mode,uint32_t(sh->featureConfigSeq)))return true;
 if(!dodgeDiscovery.complete)return dodgeDiscovery.retryDue(now);
 return dodgeRetryReady(mode);
}
static void updateDodgeActive(){
 sh->dodgeActive=0;
 for(int n=0;n<dodgeCount;++n)if(dodgeJobs[n].active)++sh->dodgeActive;
}
static bool dodgeControlTick(uint32_t house,int frame,DWORD now,bool candidateOnly=false){
 if(!sh->dodgeEnabled&&!dodgeCount){dodgePending=false;dodgeDiscovery={};dodgeRetryAt=-1;return false;}
 if(snap.chat||!simulationReady())return false;
 const int mode=dodgeDiscoveryMode();
 const bool native=runtimeDirectActions&&!candidateOnly;
 if(native){
  const uint32_t config=uint32_t(sh->featureConfigSeq);
  if(dodgeDiscovery.same(match,house,frame,mode,config)){
   if(dodgeDiscovery.complete){
    if(!dodgeRetryReady(mode))return false;
    if(mode==0)return reverseDodgeTick(house,frame,now,false,true);
    dodgeRetryAt=applyDodgeResult(dodgeResult,house,frame,now,nullptr,false,dodgeRetryAt);
    updateDodgeActive();
    return true;
   }
   if(!dodgeDiscovery.retryDue(now))return false;
  }else dodgeDiscovery={match,house,config,now,frame,mode};
  dodgeDiscovery.attemptedAt=now;
 }else dodgeDiscovery={};
 dodgeRetryAt=-1;
 const bool outside=!compute::inside(sh->computeApplied,compute::Dodge);
 bool threatsCollected=native&&dodgeDiscovery.threatsReady;
 const auto collect=[&]{
  if(!threatsCollected){
   threatsCollected=collectDodgeThreats();
   if(native)dodgeDiscovery.threatsReady=threatsCollected;
  }
  return threatsCollected;
 };
 // Effect/lease maintenance is live even when no complete raw frame is ready.
 updateDodgeJobs(house,frame,now,candidateOnly);
 if(outside&&compute::newer(sh->dodgeComputed,dodgeApplied)){
  const uint32_t completed=sh->dodgeComputed;long seq=sh->dodgeResultSeq;
  if(!(seq&1)){MemoryBarrier();dodgeResult=sh->dodgeResult;MemoryBarrier();if(seq==sh->dodgeResultSeq&&completed==sh->dodgeComputed){
   const auto*source=dodgeFrames.find(completed);
   const auto*c=dodgeFrames.cursors(completed);const int resultMode=dodgeDiscoveryMode()==0?0:1;
   if(!source||!c||(*c)[2]!=resultMode)dodgeApplied=completed;
   else if(collect()){dodgeApplied=completed;applyDodgeResult(dodgeResult,house,frame,now,source,candidateOnly);if(resultMode){dodgeCursor=(*c)[0];dodgeJobCursor=(*c)[1];}}
  }}
 }
 if(dodgeDiscoveryMode()==0){
  if(!collect())return false;
  const bool complete=reverseDodgeTick(house,frame,now,candidateOnly);
  if(native)dodgeDiscovery.complete=complete;
  return complete;
 }
 reverseWasEnabled=false;
 if(outside&&!externalInputFrame&&!candidateOnly)return false;
 int nextCursor=0,nextJobCursor=0;
 if(!collect()||!collectDodgeInput(house,frame,now,nextCursor,nextJobCursor))return false;
 if(native)dodgeDiscovery.complete=true;
 if(!outside){dodgeCursor=nextCursor;dodgeJobCursor=nextJobCursor;}
 dispatchDodgeCalculation(house,frame,now,nextCursor,nextJobCursor,1,candidateOnly);
 updateDodgeActive();
 return true;
}
