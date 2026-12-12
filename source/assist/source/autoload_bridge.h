#include "tactical_frame_read.h"
#include "reverse_dodge.h"
#include "../../shared/source/debug_entry_checks.h"
// Implemented by cooperative_bridge.h later in this translation unit.
static void cooperativePendingSlotsBatch(const loading::Vehicle*,int,int*);
static void sharedPendingEntrySlotsBatch(const loading::Vehicle*,int,int*);
static void cooperativePendingActors(std::unordered_set<uint32_t>&);
static bool cooperativePendingActor(uint32_t actorID);
static bool candidateLoadAdmission(uint32_t actor,uint32_t carrier,uint32_t id,uint32_t house,int slots);
static bool loadingSeatCurrent(uint32_t actor,uint32_t carrier,uint32_t id,uint32_t house,int slots);
static uint32_t readMapCell(int x,int y);
// Runs on the game's message thread. Only the normal outgoing event queue
// receives writes: no direct passenger insertion or mission mutation.
static bool loadInterfaces(){
 static uint32_t checkedMatch,checkedPolicy;static DWORD checkedAt;static bool valid;
 DWORD now=sampleClock(sh);if(checkedMatch==match&&checkedPolicy==debugentries::policyRevision&&DWORD(now-checkedAt)<500)return valid;
 checkedMatch=match;checkedPolicy=debugentries::policyRevision;checkedAt=now;valid=false;
 static constexpr Signature required[]={
  {0x4C6860,8,{0x8B,0xC1,0x8B,0x4C,0x24,0x04,0x85,0xC9}}
  // MouseOverObject is a YRpp virtual call. Do not demand the unused vanilla
  // Infantry implementation at 0x51E3B0 remain unhooked by Ares/MO.
 };
 for(auto&s:required)if(!debugentries::pattern(debugentries::Kind::Call,s.address,s.bytes,s.length,read))return false;
 valid=true;return true;
}
static bool loadingObject(uint32_t p,uint32_t house,int expected){
 const bool member=localExecutionPair.active()&&!sampleReadDepth&&!commandRosterReady()?
  localExecutionPair.id(p)&&localRosterProves(p):worldObjects.contains(p);
 return member&&own(p,house)&&kind(p)==expected&&!get<bool>(p+0x1C8)&&!get<uint32_t>(p+0x11C);
}
// Only read the infantry-specific sequence for a verified infantry object.
// Unknown is not permission to move, enter or toggle deployment.
static loading::PassengerMobility loadingPassengerMobility(uint32_t p,int k){
 using M=loading::PassengerMobility;
 if(k!=1)return M::Mobile;
 int sequence=0;if(!read(p+0x6C4,&sequence,sizeof sequence))return M::Unknown;
 return loading::infantryMobility(sequence);
}
static uint32_t incomingVehicle(uint32_t p,const NativeRosterView& view=NativeRosterView(),int ordinal=-1){
 if(const auto* actor=nativeRosterBasic(view,ordinal,BasicCarrier|BasicMissions)){
  if(actor->carrier||(actor->mission!=7&&actor->queued!=7))return 0;
  if(actor->queued==7){
   actor=nativeRosterBasic(view,ordinal,BasicQueuedTarget);
   if(actor&&actor->queuedTarget>=0x10000)return actor->queuedTarget;
  }
  actor=nativeRosterBasic(view,ordinal,BasicDestination|BasicTarget);
  if(actor)return loading::enterDestination(actor->mission,actor->queued,0,actor->destination,actor->target);
  // A retired observation cannot provide additional cached fields. Fall
  // through to the existing live observation instead of dereferencing null.
 }
 if(get<uint32_t>(p+0x11C))return 0;
 const int mission=get<int>(p+0xAC),queued=get<int>(p+0xB4);
 if(mission!=7&&queued!=7)return 0;
 if(queued==7){const uint32_t target=get<uint32_t>(p+0x500);if(target>=0x10000)return target;}
 const uint32_t destination=get<uint32_t>(p+0x5A4);
 return loading::enterDestination(mission,queued,0,destination,destination>=0x10000?0:get<uint32_t>(p+0x2B4));
}
static bool enterEvent(uint32_t house,uint32_t infantry,uint32_t vehicle,
 const executionproof::Ticket&proof,uint32_t* receiptID=nullptr){
 // The original capture-time passenger and carrier pointers are not trusted
 // until the native dispatcher confirms both UIDs and the manual revision.
 return submitProvenMission(house,infantry,7,0,vehicle,0x34,
   taskarbiter::Owner::AutoLoad,proof,receiptID);
}
static loading::Observation loadingObservation(uint32_t p){return {get<int>(p+0xAC),get<int>(p+0xB4),get<uint32_t>(p+0x2B4),get<uint32_t>(p+0x5A4)};}
// Explicitly distinguish a configured exclusion from an unreadable type name
// or an in-flight Host configuration publication.
static int loadingFilterStatus(featuretypes::Feature feature,uint32_t p,int kind){
 if(!refreshFeatureTypes())return -1;
 if(!featureConfig.filters[feature].custom)return 1;
 uint32_t type=0;char id[24]{};
 if(!read(p+(kind==1?0x6C0u:0x6C4u),&type,sizeof type))return -1;
 if(type<0x10000)return 0;
 if(!read(type+0x24,id,23))return -1;
 return featuretypes::allowed(featureConfig,feature,id)?1:0;
}
static loading::ReservationView loadingReservationView(const loading::Reservation&r,uint32_t house,int frame,bool local=false){
 return loading::inspectReservation(r,house,frame,
  [](uint32_t at,void*out,size_t n){return read(at,out,n);},
  [&](uint32_t p){return local?localRosterProves(p):worldObjects.contains(p);},
  [](uint32_t p,int kind,bool transport){return loadingFilterStatus(transport?featuretypes::LoadTransport:featuretypes::LoadPassenger,p,kind);},!local);
}
extern "C" int GuardedEnterAction(unsigned,unsigned,unsigned,unsigned*);
static bool loadQueryFailed;
// Called only inside an already validated, non-pumping Runtime query batch.
// Native failures still abort the batch; final submission uses canEnter below.
static bool queryEnterAction(uint32_t p,uint32_t target){
 if(p==target||loadQueryFailed)return false;
 FaultPhase phase(runtimefault::LoadLegality,p,target);unsigned action=0;
 if(!GuardedEnterAction(get<uint32_t>(get<uint32_t>(p)+0x74),p,target,&action)){loadQueryFailed=true;return false;}
 return action==3;
}
static bool canEnter(uint32_t p,uint32_t target){return gameentry::active(gameentry::Client::Assist)&&queryEnterAction(p,target);}
static int passengerSlots(uint32_t p){int k=kind(p);uint32_t type=typeOf(p,k);return type?loading::slots(get<double>(type+0x380)):0;}
static void finishLoadingReservation(const loading::Reservation&r,uint32_t session,int frame,bool boarded){
 (void)frame; // Age alone is not a terminal reservation state.
 if(r.undeployTicket){
  cancelReceiptTicket(session,r.undeployTicket);
  actorLeaseArbiter.release(session,r.id,r.undeployTicket);
 }
 if(!r.ticket)return;gateway::Receipt outcome{};
 gateway::Intent intent{session,0,r.id,r.vehicleID,0};
 gateway::planned(outcome,r.ticket,intent);outcome.owner=taskarbiter::Owner::AutoLoad;outcome.queuedAt=r.queuedAt;
 if(boarded){outcome.phase=gateway::Phase::Completed;outcome.observedAt=sampleClock(sh);}
 else{outcome.phase=gateway::Phase::Cancelled;outcome.failure=gateway::Failure::Superseded;}
 // Business terminal supersedes the generic task-change observer for this
 // specific send; otherwise a late generic Expired would contradict Completed.
 missionObserver.dismissTicket(session,r.ticket);
 recordReceipt(outcome);actorLeaseArbiter.release(session,r.id,r.ticket);
}
static bool loadCalculationPending;static uint32_t loadTaskSeen;
static bool loadCaptureWaiting;
static uint32_t loadPickupOptions;
static bool loadVehicleOnly;
struct LoadSelectedIdentity {uint32_t pointer,id,token;};
static LoadSelectedIdentity loadSelection[4096];
static int loadSelectionCount;
static uint32_t loadPickupTokens[loading::MaxVehicles];
static int loadPickupCount;static bool loadDefaultPair=false;
struct LoadSelectionFact {loading::Infantry unit;uint32_t token=0;bool acceptable=false,candidate=false,waiting=false;loading::PassengerMobility mobility=loading::PassengerMobility::Unknown;};
static LoadSelectionFact loadSelectionFacts[4096];
static int loadFactCount;
static compute::LoadInput loadSample;
static int loadAcceptRoom[loading::MaxVehicles];
static compute::FrameHistory<compute::LoadObservation> loadFrames;static compute::LoadObservation loadObservation;static compute::LoadResult loadResultCopy;
static int autoLoad(uint32_t house,bool resume=false,bool candidateOnly=false,uint32_t pickup=0);
static bool pickupPair(const loading::Infantry&passenger,const loading::Vehicle&vehicle,int carrierIndex){
 return carrierIndex<loadPickupCount&&passenger.kind==1&&manualVersions.trackable(passenger.id)&&
  manualVersions.trackable(vehicle.id)&&manualVersions.get(vehicle.id)==loadPickupTokens[carrierIndex];
}
static bool waitForBoarding(const loading::Infantry&passenger,const loading::Vehicle&vehicle,bool pickup=false){
 if(passenger.kind!=1||!manualVersions.trackable(passenger.id))return false;
 // An explicit pickup may reserve a compatible pair even when the
 // current native Enter predicate is temporarily negative at close range.
 // The reservation grants no Enter authority; retry checks native legality.
 return pickup||loading::moving(loadingObservation(vehicle.object));
}
static void tracePickup(const loading::Reservation&r,loading::PickupTrace stage,uint32_t key,unsigned error=0){
 gateway::Receipt receipt{};
 receipt.serial=missionObserver.allocateSerial();receipt.match=match;receipt.unit=r.vehicleID;receipt.target=key;
 receipt.queuedAt=uint32_t(snap.frame);receipt.observedAt=error;receipt.owner=taskarbiter::Owner::AutoLoad;
 recordReceipt(receipt);
 auto&entry=snap.recentReceipts[(snap.receiptWrite-1)%RecentReceiptCapacity];
 entry.flags=uint8_t(stage);entry.phase=r.rallyAttempts;entry.failure=r.stationaryPickup?1:0;
}
struct PickupWalk {
 uint32_t actor,method=0;int fromX,fromY,speed=0;
 PickupWalk(uint32_t p,int x,int y):actor(p),fromX(x),fromY(y){
  if(!loading::coordinate(x)||!loading::coordinate(y)||!gameentry::active(gameentry::Client::Assist))return;
  const uint32_t query=get<uint32_t>(get<uint32_t>(actor)+0x1AC);
  if(!nativeExecutableRange(query,1)||!nativeExecutableRange(0x578460,1)||!nativeExecutableRange(0x5F5F00,1))return;
  method=query;speed=call<int>(0x5F5F00,actor);
 }
 uint32_t operator()(int x,int y)const{
  const uint32_t cell=method?readMapCell(x,y):0;
  if(!cell)return 0;
  vanilla::Cell xy{short(x),short(y)};
  if(!call<bool>(0x578460,0x87F7E8,&xy,1))return 0;
  const int direction=reversedodge::direction(x*256+128-fromX,y*256+128-fromY);
  return call<int>(method,actor,cell,direction,speed,0,1)==0?cell:0;
 }
};
static bool pickupMove(uint32_t house,uint32_t id,uint32_t actor,uint32_t token,uint32_t cell){
 if(!outgoingRoom()||!manualVersions.trackable(id))return false;
 const executionproof::Ticket proof{match,house,sampleClock(sh),{id,actor,token},{},{}};
 return submitProvenMission(house,id,2,0,cell,11,taskarbiter::Owner::AutoLoad,proof);
}
static void planPickupRallies(uint32_t house,const loading::Vehicle*vehicles,int prior){
 const loading::PickupGroups groups(vehicles,loadPickupCount,loadLedger.records,loadLedger.count,prior);
 loading::PickupOccupancy occupied(loadLedger.records,loadLedger.count,false);
 for(int j=0;j<loadPickupCount;++j){
  if(groups.first[j]<0)continue;
  const auto&v=vehicles[j];int x[loading::MaxInfantry],y[loading::MaxInfantry],count=0;
  const uint32_t token=loadPickupTokens[j];
  if(worldByID(v.id)!=v.object||!loadingObject(v.object,house,2)||manualVersions.get(v.id)!=token)continue;
  for(int n=groups.first[j];n>=0;n=groups.next[n]){const auto&r=loadLedger.records[n];x[count]=r.x;y[count++]=r.y;}
  if(!count)continue;
  const int vx=get<int>(v.object+0x9C),vy=get<int>(v.object+0xA0);
  const PickupWalk walk(v.object,vx,vy);
  const uint32_t meeting=loading::meetingCell(vx,vy,x,y,count,loading::moving(loadingObservation(v.object)),[&](int tx,int ty){
   const uint32_t key=uint32_t(ty*1000+tx);
   if(occupied.meetings.count(key))return false;
   return walk(tx,ty)!=0;
  },loadVehicleOnly);
  if(!meeting)continue;
  occupied.meetings.insert(meeting);
  for(int n=groups.first[j];n>=0;n=groups.next[n])loadLedger.records[n].meeting=meeting;
 }
}
static bool startPickupRally(uint32_t house,loading::Reservation&r,const loading::ReservationView&view,DWORD now,bool force=false){
 const auto rows=loadLedger.targetRows(r.vehicleID);
 const auto samePickup=[&](const loading::Reservation&job){
  return job.pickup&&job.lastSent<0&&job.vehicle==r.vehicle&&job.vehicleManual==r.vehicleManual;
 };
 const PickupWalk walk(r.vehicle,view.vehicleX,view.vehicleY);
 const bool retry=r.meetingAddress!=0;
 uint32_t key=r.meeting,cell=!retry&&key?walk(int(key%1000),int(key/1000)):0;
 if(retry)tracePickup(r,loading::PickupTrace::RallyStalled,r.meeting);
 if(!cell){
  // A missing or newly blocked cell does not discard the original pairing.
  // Recompute only this carrier's rally from the retained passenger group.
  int x[loading::MaxInfantry],y[loading::MaxInfantry],count=0;
  for(const auto&row:rows){const auto&job=loadLedger.records[row.row];
   if(samePickup(job)&&manualVersions.get(job.id)==job.manualToken){x[count]=job.x;y[count++]=job.y;}
  }
  const loading::PickupOccupancy occupied(loadLedger.records,loadLedger.count,true);
  key=loading::meetingCell(view.vehicleX,view.vehicleY,x,y,count,loading::moving(view.transport),[&](int tx,int ty){
   const uint32_t candidate=uint32_t(ty*1000+tx),address=readMapCell(tx,ty);
   if(!address||candidate==r.meeting||occupied.occupied(candidate,address))return false;
   return (cell=walk(tx,ty))!=0;
  },r.stationaryPickup,force);
 }
 const bool sent=cell&&pickupMove(house,r.vehicleID,r.vehicle,r.vehicleManual,key);
 const bool reportDeferred=cell&&!sent&&!r.rallyDeferredReported;
 // Deduplicate carrier retries across every passenger waiting for this Move.
 for(const auto&row:rows){auto&job=loadLedger.records[row.row];
  if(!samePickup(job))continue;
  job.rallyDeferredReported=cell&&!sent;
  if(sent||!cell)++job.rallyAttempts;
  if(sent){job.meeting=key;job.meetingAddress=cell;job.meetingAt=now;
    job.rallyX=view.vehicleX;job.rallyY=view.vehicleY;job.rallyProgressAt=now;job.rallyMoved=false;
    job.approachAttempted=false;job.boardDeferredReported=false;}
  else job.retryAfterAt=now+(cell?loading::RetryBackoffMs:loading::RetryIntervalMs);
 }
 if(sent)tracePickup(r,loading::PickupTrace::MoveQueued,key);
 else if(!cell)tracePickup(r,loading::PickupTrace::NoCell,r.meeting);
 else if(reportDeferred)tracePickup(r,loading::PickupTrace::MoveDeferred,key,unsigned(snap.lastSubmitError));
 return sent;
}
static bool pickupApproach(uint32_t house,loading::Reservation&r,DWORD now){
 if(!loading::coordinate(r.x)||!loading::coordinate(r.y))return false;
 const int cx=int(r.meeting%1000),cy=int(r.meeting/1000);
 const int dx=cx-r.x/256,dy=cy-r.y/256;
 if(std::max(std::abs(dx),std::abs(dy))<=2){r.approachAttempted=true;return false;}
 PickupWalk walk(r.object,r.x,r.y);
 struct Cell {int x,y,distance;};Cell cells[24];int count=0;
 for(int y=cy-2;y<=cy+2;++y)for(int x=cx-2;x<=cx+2;++x){
  if((x==cx&&y==cy)||x<=0||y<=0||x>=512||y>=512)continue;
  const int sx=x-r.x/256,sy=y-r.y/256;cells[count++]={x,y,sx*sx+sy*sy};
 }
 std::sort(cells,cells+count,[](const Cell&a,const Cell&b){
  if(a.distance!=b.distance)return a.distance<b.distance;
  return a.y!=b.y?a.y<b.y:a.x<b.x;
 });
 const loading::PickupOccupancy occupied(loadLedger.records,loadLedger.count,true);
 for(int i=0;i<count;++i){
  const auto&point=cells[i];const uint32_t key=uint32_t(point.y*1000+point.x),cell=readMapCell(point.x,point.y);
  if(!cell)continue;
  if(occupied.occupied(key,cell)||!walk(point.x,point.y))continue;
  if(!pickupMove(house,r.id,r.object,r.manualToken,key)){r.retryAfterAt=now+loading::RetryBackoffMs;return false;}
  r.approachAttempted=true;
  r.approachAddress=cell;return true;
 }
 r.approachAttempted=true;return false;
}
static bool pickupVehicleApproaching(const loading::Reservation&r,const loading::ReservationView&view,DWORD now){
 const uint32_t destination=view.transport.mission==2?get<uint32_t>(r.vehicle+0x5A4):0;
 return loading::pickupRallyPending(r,view,now,destination);
}
// Only a reserved, live passenger may reach this path. Reuse the existing
// proven mission gateway (Mission 16, the native deploy/unload path). No
// direct writes to sequence, mission, locomotor or game code.
static bool sendLoadingUndeploy(uint32_t house,loading::Reservation&r,bool candidateOnly,DWORD now){
 if(r.kind!=1||r.undeployQueued||worldByID(r.id)!=r.object||worldByID(r.vehicleID)!=r.vehicle||
    manualVersions.get(r.id)!=r.manualToken||!manualVersions.trackable(r.id))return false;
 if(candidateOnly?!candidateLoadAdmission(r.object,r.vehicle,r.id,house,r.slots):
                   !loadingSeatCurrent(r.object,r.vehicle,r.id,house,r.slots))return false;
 // Recheck the animation immediately before sending a toggle. Native
 // deployment ability is the same virtual used for unload followup.
 if(loadingPassengerMobility(r.object,r.kind)!=loading::PassengerMobility::Deployed)return false;
 int missions[3]{};
 if(!read(r.object+0xAC,missions,sizeof missions)||missions[0]==16||missions[2]==16)return false;
 uint32_t vt=0,method=0;
 if(!read(r.object,&vt,sizeof vt)||vt<0x10000||!read(vt+0x314,&method,sizeof method)||
    !nativeExecutableRange(method,1)||!call<bool>(method,r.object))return false;
 const executionproof::Ticket proof{match,house,0,{r.id,r.object,r.manualToken},{},{}};
 uint32_t ticket=0;
 if(!submitProvenMission(house,r.id,16,0,0,0,taskarbiter::Owner::AutoLoad,proof,&ticket))return false;
 r.undeployQueued=true;r.undeployAt=now;r.undeployTicket=ticket;
 r.progressAt=now;r.retryAfterAt=now+loading::FirstRetryMs;
 return true;
}
static int submitLoading(uint32_t house,const loading::Infantry*soldiers,int ns,const loading::Vehicle*vehicles,int nv,const int*assignment,const uint32_t*tokens,bool candidateOnly=false){
 using namespace loading;int frame=get<int>(0xA8ED84);loadQueryFailed=false;
 faultContext.phase=runtimefault::LoadSubmit;
 bool assigned[MaxVehicles]{};
 for(int i=0;i<ns;++i)if(assignment[i]>=0&&assignment[i]<nv)assigned[assignment[i]]=true;
 int room[MaxVehicles]{};bool pickupBusy[MaxVehicles]{};
 bool anyRoom=false;
 for(int j=0;j<nv;++j){
  if(!assigned[j])continue;
  const auto&v=vehicles[j];if(worldByID(v.id)!=v.object||!loadingObject(v.object,house,2))continue;
  // Prove each assigned carrier's actual occupied seats independently.
  // Failed or inconsistent passenger chains must not appear as free seats.
  bool readable=true;
  auto checked=[&](uint32_t at,void*out,size_t bytes){
   if(!readable)return false;
   return readable=read(at,out,bytes);
  };
  external::GameView<decltype(checked)> current(checked);
  const auto capacity=current.capacity(v.object);
  if(!readable||capacity.singleVehicle||capacity.maximum<=0||capacity.used>capacity.maximum)continue;
  room[j]=capacity.maximum-capacity.used;
  anyRoom|=room[j]>0;
 }
 if(anyRoom){
  const VehicleLookup byPointer(vehicles,nv);
  const auto reserveIncoming=[&]()->bool{
   Vec all{};if(!sampleRoster(0xA8EC78,all))return false;
   const auto directory=nativeRosterView(all,NativeRosterGroup::Ground);
   for(int n=0;n<rosterCount(directory,all);++n){
    const uint32_t other=rosterPointer(directory,all,n);
    const int k=rosterKind(directory,n,other);
    if(k!=1&&k!=2)continue;
    const auto* actor=nativeRosterBasic(directory,n,BasicOwner);
    if(actor?actor->owner!=house:!own(other,house))continue;
    const uint32_t target=incomingVehicle(other,directory,n);if(!target)continue;
    const int j=byPointer.find(target);if(j<0||room[j]<=0)continue;
    if(actor){const auto*life=nativeRosterBasic(directory,n,BasicHealth|BasicMap|BasicLife);
     if(!life)return false; // Unknown incoming seats must defer allocation.
     if(!life->live())continue;
    }
    const int size=passengerSlots(other);
    room[j]-=size?size:1024;pickupBusy[j]=true;
   }
   return true;
  };
  if(runtimeDirectActions&&!candidateOnly){if(!reserveIncoming())return -30;}
  else {SampleReadScope frameRead(candidateOnly);if(!frameRead||!reserveIncoming()||!frameRead.complete())return -30;}
  // The native incoming pass above is shared by all selected carriers.
  // Reconcile both pending ledgers in one exact per-target reducer.
  int pendingSeats[MaxVehicles]{};sharedPendingEntrySlotsBatch(vehicles,nv,pendingSeats);
  for(int j=0;j<nv;++j)if(room[j]>0){
   const int pending=pendingSeats[j];room[j]-=pending;pickupBusy[j]=pickupBusy[j]||pending>0;
  }
 }
 const int prior=loadLedger.count;
 for(int i=0;i<ns;++i){const auto&p=soldiers[i];int j=assignment[i];
  if(j<0||j>=nv){if(p.slots)++snap.loadUnassigned;continue;}auto&v=vehicles[j];
  if(room[j]<p.slots||loadLedger.count>=MaxInfantry||worldByID(p.id)!=p.object||worldByID(v.id)!=v.object||manualVersions.get(p.id)!=tokens[i]||
     !loadingObject(p.object,house,p.kind)||!loadingObject(v.object,house,2)||incomingVehicle(p.object)||loadLedger.contains(p.id)||cooperativePendingActor(p.id)){
   ++snap.loadUnassigned;continue;
  }
  const auto mobility=loadingPassengerMobility(p.object,p.kind);
  if(mobility==PassengerMobility::Unknown){++snap.loadUnassigned;continue;}
  const bool pending=deploymentPending(mobility);
  if(pending&&!manualVersions.trackable(p.id)){++snap.loadUnassigned;continue;}
  // Candidate planning may reserve the original pickup intent. It cannot
  // emit an event here; the bounded live admission in autoLoadTick owns it.
  const auto vehicleInitial=loadDefaultPair?loadingObservation(v.object):loading::Observation{};
  const bool pickup=!pickupBusy[j]&&pickupPair(p,v,j)&&(!loadDefaultPair||!loading::moving(vehicleInitial));
  const auto initial=loadingObservation(p.object);
  if(loadVehicleOnly&&(!pickup||!idleForDeploymentPickup(initial,mobility))){++snap.loadUnassigned;continue;}
  // A deployed passenger is a tentative capacity match, not permission to
  // Enter. Live native legality is checked once it has become mobile.
  const bool canBoard=!pending&&canEnter(p.object,v.object);
  if(loadQueryFailed)return -15;
  // A nearby mobile passenger rejected by native Enter cannot benefit from
  // moving its selected carrier. Retain distant and deployment pickup only.
  // Vehicle-only pickup is deliberately stationary when a passenger is already nearby.
   // An explicitly selected carrier+passenger pair may still rendezvous after a
   // transient negative CanEnter result, even inside the two-cell threshold.
   if(!pending&&!canBoard&&pickup&&loadVehicleOnly&&pickupNearby(p.x,p.y,v.x,v.y)){++snap.loadUnassigned;continue;}
  if(!pending&&!canBoard&&!waitForBoarding(p,v,pickup)){++snap.loadUnassigned;continue;}
  room[j]-=p.slots;
  // Saved source/target identities come from the frozen LoadInput cohort.
  // Never upgrade a delayed worker assignment to permission to Enter.
  const executionproof::Ticket proof{match,house,sampleClock(sh),
   {p.id,p.object,tokens[i]}, {},{v.id,v.object}};
  cancelUnloadPassenger(p.object);uint32_t ticket=0;
  // A delayed observation can plan and reserve an assignment. The retry
  // service proves up-to-date shared seat capacity before emitting Enter.
  const bool direct=canBoard&&(!pickup||pickupNearby(p.x,p.y,v.x,v.y)||loadDefaultPair);
  const DWORD submittedAt=sampleClock(sh);
  Reservation job{p.object,p.id,v.object,v.id,p.slots,frame};job.lastAttempt=frame;job.attempts=1;
  job.progressAt=submittedAt;job.retryAfterAt=submittedAt+loading::FirstRetryMs;
  job.x=p.x;job.y=p.y;job.progress=frame;job.initial=initial;job.kind=p.kind;job.manualToken=tokens[i];
  job.deploymentWait=job.deploymentParticipant=pending;
  if(pickup){job.pickup=true;job.stationaryPickup=loadVehicleOnly;job.pickupAt=submittedAt;job.vehicleManual=loadPickupTokens[j];}
  // Reserve ownership before the first packet, including a deferred or
  // temporarily rejected native Enter. Enqueue receipts never own the job.
  if(!loadLedger.add(job)){++snap.loadUnassigned;continue;}
  auto&accepted=loadLedger.records[loadLedger.count-1];
  const bool sent=direct&&!candidateOnly&&outgoingRoom()>0&&enterEvent(house,p.id,v.id,proof,&ticket);
  if(sent){
   accepted.lastSent=frame;accepted.lastSentAt=accepted.queuedAt=submittedAt;accepted.attempts=0;
   accepted.retryAfterAt=submittedAt+loading::RetryIntervalMs;accepted.ticket=ticket;
   // Direct boarding did not request a carrier rendezvous.
   accepted.pickup=false;++snap.loadIssued;
  }else ++snap.loadWaiting;
 }
 if(loadPickupCount&&!candidateOnly)planPickupRallies(house,vehicles,prior);
 return snap.loadWaiting?2:1;
}
static void loadingCalculationTick(uint32_t house,DWORD now,bool candidateOnly=false){
 if(!loadCalculationPending)return;
 auto finish=[&](){loadCalculationPending=false;loadCaptureWaiting=false;};
 // Preserve the original pickup intent while waiting for authoritative
 // capacity evidence. A later explicit input or world reset replaces it.
 const uint32_t completed=sh->loadComputed;
 if(compute::newer(completed,loadTaskSeen)){
  long seq=sh->loadResultSeq;if(!(seq&1)){MemoryBarrier();loadResultCopy=sh->loadResult;MemoryBarrier();
   if(seq==sh->loadResultSeq&&completed==sh->loadComputed){const auto*source=loadFrames.find(completed);const auto&r=loadResultCopy;
    if(source&&compute::valid(*source)&&source->mode==int(sh->loadMode==1)&&source->radius==std::clamp(sh->loadRadius,1,512)&&r.count==source->ns&&r.match==source->match&&r.tick==source->tick&&r.frame==source->frame&&
       freshness::valid(source->match,match,source->tick,source->frame,now,get<int>(0xA8ED84),freshness::Cooperative)){
     if(get<bool>(0xA8BC60+25))return;
     const int result=submitLoading(house,source->soldiers,source->ns,source->vehicles,source->nv,r.assignment,source->tokens,candidateOnly);
     // A partial capacity sample leaves the same assignment and click pending.
     if(result==-30)return;
     loadTaskSeen=completed;finish();return;
    }
    loadTaskSeen=completed;loadCaptureWaiting=true;
   }
  }
 }
 // A pending worker already owns a plan. Recapture only after a missed
 // input, a rejected result or a change back to native calculation.
 if((loadCaptureWaiting||compute::inside(sh->computeApplied,compute::Load))&&
    (externalInputFrame||candidateOnly)&&!get<bool>(0xA8BC60+25)){
  const int result=autoLoad(house,true,candidateOnly);
  if(result!=-30&&result!=-6)finish();
 }
}
// Capture the user's selection as a separate input generation. Repeated world
// captures keep this exact cohort and its manual tokens even if selection moves.
static bool captureLoadSelection(){
 loadSelectionCount=0;
 Vec selected{};if(!read(0xA8ECB8,&selected,sizeof selected)||selected.count<0||selected.count>4096||selected.capacity<selected.count||(selected.count&&selected.items<0x10000))return false;
 // Read the selection vector once. Publish only after all UID reads
 // succeed, so a partial physical-key capture cannot be resumed later.
 static uint32_t pointers[4096];
 if(selected.count&&!read(selected.items,pointers,size_t(selected.count)*sizeof(uint32_t)))return false;
 int count=0;
 for(int n=0;n<selected.count;++n){const uint32_t p=pointers[n];uint32_t id=0;if(!p)continue;
  if(!read(p+0x10,&id,sizeof id))return false;if(id)loadSelection[count++]={p,id,manualVersions.get(id)};
 }
 loadSelectionCount=count;return true;
}
static bool collectLoadFacts(uint32_t house,int frame,bool candidateOnly){
 using namespace loading;
 // Identity and permission belong to this live input cohort, not the frozen
 // raw world. Validate once before entering the pure decoder below.
 static uint32_t selected[4096];
 for(int n=0;n<loadSelectionCount;++n){
  const auto&p=loadSelection[n];selected[n]=0;
  if(manualVersions.get(p.id)!=p.token)continue;
  const uint32_t pointer=worldObjects.byId(p.id);
  if(!pointer){
   if(candidateOnly)return false;
   // An index lagging a live selection is different from a dead or
   // replaced member of the frozen selection. The latter cannot block peers.
   if(worldObjects.contains(p.pointer)){
    uint32_t liveID=0;
    if(!read(p.pointer+0x10,&liveID,sizeof liveID)||liveID==p.id)return false;
   }
   continue;
  }
  if(pointer!=p.pointer)continue;
  uint32_t id=0;if(!read(pointer+0x10,&id,sizeof id))return false;
  if(id==p.id)selected[n]=pointer;
 }
 const auto collect=[&]()->bool{
 // Keep the original click cohort,
 // match exact UIDs in the frozen pages, and revalidate live UID/manual
 // versions before any native Enter action. No sampled command authority.
 for(int n=0;n<loadSelectionCount;++n)if(selected[n]&&get<uint32_t>(selected[n]+0x10)!=loadSelection[n].id)return false;
 auto&in=loadSample;in.match=match;in.tick=sampleClock(sh);in.frame=frame;in.ns=in.nv=0;in.mode=sh->loadMode==1;in.radius=std::clamp(sh->loadRadius,1,512);in.composition.clear();
 loadPickupCount=loadFactCount=0;loadVehicleOnly=false;
 Vec all{};if(!sampleRoster(0xA8EC78,all))return false;
 const auto directory=nativeRosterView(all,NativeRosterGroup::Ground);
 TypeValueCache<int> typeCapacities;
 TypeValueCache<double> passengerSizes,typeLimits;
 bool typeFactsComplete=true;
 const auto capacityOf=[&](uint32_t type){
  int value=0;typeFactsComplete&=typeCapacities.checked(type,value,[](uint32_t t,int&v){
   return nativeObservedTypeCapacity(t,v)||read(t+0x5E0,&v,sizeof v);
  });return value;
 };
 const auto sizeOf=[&](uint32_t type){
  double value=0;typeFactsComplete&=passengerSizes.checked(type,value,[](uint32_t t,double&v){
   return nativeObservedPassengerSize(t,v)||read(t+0x380,&v,sizeof v);
  });return slots(value);
 };
 const auto limitOf=[&](uint32_t type){
  double value=0;typeFactsComplete&=typeLimits.checked(type,value,[](uint32_t t,double&v){
   return nativeObservedPassengerLimit(t,v)||read(t+0x388,&v,sizeof v);
  });return value;
 };
 // Both projections use the same native observation. submitLoading still
 // computes current capacity and validates the live actors before sending.
 const auto observedLoading=[&](const NativeRosterView&view,int n,uint32_t p,int expected)->bool{
  const auto* actor=nativeRosterBasic(view,n,BasicClass|BasicOwner);
  if(!actor)return loadingObject(p,house,expected);
  if(actor->kind!=expected||actor->owner!=house||!worldObjects.contains(p))return false;
  actor=nativeRosterBasic(view,n,BasicHealth|BasicMap|BasicLife|BasicCarrier|BasicDisabled);
  return actor&&actor->live()&&!actor->disabled&&!actor->carrier;
 };
 const auto idle=[&](const NativeRosterView&view,int n,uint32_t p,PassengerMobility mobility){
  const auto* actor=nativeRosterBasic(view,n,BasicMissions|BasicTarget|BasicDestination);
  return idleForDeploymentPickup(actor?Observation{actor->mission,actor->queued,actor->target,actor->destination}:loadingObservation(p),mobility);
 };
 bool selectedCarrier=false;
 for(int n=0;n<loadSelectionCount;++n){uint32_t p=selected[n];
  if(p&&own(p,house)&&kind(p)==2&&featureObjectAllowed(featuretypes::LoadTransport,p)){uint32_t t=typeOf(p,2);if(t&&capacityOf(t)>0){selectedCarrier=true;break;}}
 }
 const auto addCarrier=[&](uint32_t p,uint32_t token,const NativeRosterView& view,int n){
  if(!p||in.nv>=MaxVehicles||!observedLoading(view,n,p,2)||incomingVehicle(p,view,n))return;
  const auto* actor=nativeRosterBasic(view,n,BasicType);
  const uint32_t t=actor?actor->type:typeOf(p,2);if(!t||!featureTypeAllowed(featuretypes::LoadTransport,t))return;
  int capacity=capacityOf(t),count=get<int>(p+0x114);double limit=limitOf(t);if(capacity<=0||capacity>1024||count<0||count>256||!(limit>0&&limit<=128))return;
  for(auto&number:in.composition.numbers[in.nv])number=0;
  int used=0;uint32_t q=get<uint32_t>(p+0x118),seen[256]{};int steps=0;
  while(q>=0x10000&&steps<256){bool cycle=false;for(int j=0;j<steps;++j)if(seen[j]==q)cycle=true;if(cycle){used=capacity;break;}seen[steps++]=q;
   const uint32_t passengerType=typeOf(q,kind(q));
   const int size=passengerType?sizeOf(passengerType):0;
   if(!size){used=capacity;break;}
   used+=size;in.composition.add(in.nv,passengerType);q=get<uint32_t>(q+0x30);
  }
  if(used>capacity||steps!=count)return;
  uint32_t id=get<uint32_t>(p+0x10);if(!id)return;
  for(int j=0;j<in.nv;++j)if(in.vehicles[j].id==id)return;
  actor=nativeRosterBasic(view,n,BasicPosition);
  const int index=in.nv++;
  in.vehicles[index]={p,id,actor?actor->x:get<int>(p+0x9C),actor?actor->y:get<int>(p+0xA0),capacity,used,0,limit,count};
  loadAcceptRoom[index]=freeSlots(in.vehicles[index]);
  loadPickupTokens[index]=token;
 };
 if(selectedCarrier)for(int n=0;n<loadSelectionCount&&in.nv<MaxVehicles;++n)addCarrier(selected[n],loadSelection[n].token,{},-1);
  const int selectedCarrierCount=in.nv;
 bool selectedInfantry=false,onlyVehicles=loadSelectionCount!=0;
 for(int n=0;n<loadSelectionCount;++n){
  const int k=selected[n]?kind(selected[n]):-1;
  selectedInfantry|=k==1;onlyVehicles&=k==2;
 }
 const auto pickupPlan=loading::pickupSelectionPlan(selectedCarrierCount,selectedInfantry,onlyVehicles,
  (loadPickupOptions&AutoBoardPickupSelected)!=0,(loadPickupOptions&AutoBoardPickupVehiclesOnly)!=0);
 loadVehicleOnly=pickupPlan.vehicleOnly;
 loadDefaultPair=selectedCarrierCount>0&&selectedInfantry&&!(loadPickupOptions&AutoBoardPickupSelected)&&!loadVehicleOnly;
 loadPickupCount=pickupPlan.pickupCount;
 if(!in.nv||pickupPlan.includeAllCarriers){
  const auto carriers=nativeRosterView(all,NativeRosterGroup::Vehicle);
  for(int n=0;n<rosterCount(carriers,all)&&in.nv<MaxVehicles;++n)
   addCarrier(rosterPointer(carriers,all,n),0,carriers,n);
 }
 // Collect pending actor IDs once for both selected and pickup candidates.
 std::unordered_set<uint32_t> pendingActors;pendingActors.reserve(loadLedger.count);
 for(int n=0;n<loadLedger.count;++n)pendingActors.insert(loadLedger.records[n].id);
 cooperativePendingActors(pendingActors);
 const auto passengerFact=[&](uint32_t p,int k,uint32_t token,LoadSelectionFact&fact,const NativeRosterView& view,int n){
  fact={};const auto* actor=nativeRosterBasic(view,n,BasicType);
  const uint32_t t=actor?actor->type:typeOf(p,k);if(!t||!featureTypeAllowed(featuretypes::LoadPassenger,t))return;
  actor=nativeRosterBasic(view,n,BasicPosition);
  fact.unit={p,get<uint32_t>(p+0x10),actor?actor->x:get<int>(p+0x9C),actor?actor->y:get<int>(p+0xA0),sizeOf(t),t,k};
  fact.acceptable=fact.unit.slots>0;fact.token=token;
  if(get<bool>(p+0x134)||get<int>(p+0x94)==3||get<bool>(p+0x84)||get<bool>(p+0x8D))return;
  fact.mobility=loadingPassengerMobility(p,k);
  if(fact.mobility==PassengerMobility::Unknown)return;
  if(deploymentPending(fact.mobility)&&!manualVersions.trackable(fact.unit.id))return;
  fact.candidate=true;fact.waiting=incomingVehicle(p,view,n)||pendingActors.count(fact.unit.id);
 };
 for(int n=0;!loadVehicleOnly&&n<loadSelectionCount;++n){
  const uint32_t p=selected[n];const int k=p?kind(p):-1;
  if((k==1||k==2)&&loadingObject(p,house,k))passengerFact(p,k,loadSelection[n].token,loadSelectionFacts[loadFactCount++],{},-1);
 }
 if(!in.nv)return typeFactsComplete;
 const VehicleLookup byPointer(in.vehicles,in.nv),byID(in.vehicles,in.nv,true);
 int pickupRejectReports=0;
 const auto rejectPickup=[&](uint32_t uid,unsigned reason){
  if(!candidateOnly&&pickupRejectReports++<8){Reservation diagnostic{};diagnostic.vehicleID=uid;diagnostic.stationaryPickup=true;
   tracePickup(diagnostic,PickupTrace::CandidateRejected,0,reason);}
 };
 // The original incoming roster is shared with every other collector; this
 // capacity observation is independent of the later live submit revalidation.
 for(int n=0;n<rosterCount(directory,all);++n){
  const uint32_t p=rosterPointer(directory,all,n);
  const int k=rosterKind(directory,n,p);
  if((k!=1&&k!=2)||!observedLoading(directory,n,p,k))continue;
  const uint32_t target=incomingVehicle(p,directory,n);
  if(loadVehicleOnly&&k==1&&!target&&loadFactCount<MaxInfantry){
   LoadSelectionFact fact{};const uint32_t uid=get<uint32_t>(p+0x10);
   passengerFact(p,1,manualVersions.get(uid),fact,directory,n);
   if(uid&&fact.candidate&&fact.acceptable&&!fact.waiting&&idle(directory,n,p,fact.mobility)){
    const int j=nearest(fact.unit,in.vehicles,in.nv,[&](const Infantry&actor,const Vehicle&v){
     const int64_t dx=int64_t(actor.x)-v.x,dy=int64_t(actor.y)-v.y,limit=int64_t(in.radius)*256;
     return dx*dx+dy*dy<=limit*limit;
    });
    if(j>=0)loadSelectionFacts[loadFactCount++]=fact;
    else rejectPickup(uid,4); // distance or free capacity
   }else rejectPickup(uid,!uid||!fact.candidate||!fact.acceptable?1:fact.waiting?2:3);
  }
  if(!target)continue;
  const int j=byPointer.find(target);
  if(j>=0){
   const auto* actor=nativeRosterBasic(directory,n,BasicType);
   const uint32_t t=actor?actor->type:typeOf(p,k);
   const int size=t?sizeOf(t):0;
   in.vehicles[j].reserved+=size?size:in.vehicles[j].capacity;++in.vehicles[j].passengers;in.composition.add(j,t);
  }
 }
 for(int n=0;n<loadLedger.count;++n){const auto&r=loadLedger.records[n];
  // An invalid retained pointer cannot be dereferenced on the native lane.
  if(runtimeDirectActions&&worldObjects.byId(r.id)!=r.object)continue;
  if(incomingVehicle(r.object))continue;
  const int j=byID.find(r.vehicleID);if(j>=0){in.vehicles[j].reserved+=r.slots;++in.vehicles[j].passengers;in.composition.add(j,typeOf(r.object,r.kind));}
 }
 int pendingSeats[MaxVehicles]{};cooperativePendingSlotsBatch(in.vehicles,in.nv,pendingSeats);
 for(int j=0;j<in.nv;++j){int pending=pendingSeats[j];
  if(pending>0){in.vehicles[j].reserved+=pending;++in.vehicles[j].passengers;}
 }
 return typeFactsComplete;
 };
 if(runtimeDirectActions)return collect();
 ObservationReadScope frameRead;return frameRead&&collect()&&frameRead.complete();
}
static int autoLoad(uint32_t house,bool resume,bool candidateOnly,uint32_t pickup){
 using namespace loading;
 FaultPhase phase(runtimefault::LoadCollect);loadQueryFailed=false;
 if(!loadInterfaces())return -12;const int frame=get<int>(0xA8ED84);
 // The native input cohort can be sampled again after an incomplete world.
 // Only a complete live reservation observation is allowed to retire a ticket.
 for(int n=0;!candidateOnly&&n<loadLedger.count;){auto&r=loadLedger.records[n];
  if(manualVersions.get(r.id)!=r.manualToken){finishLoadingReservation(r,match,frame,false);loadLedger.erase(n);continue;}
  const auto view=loadingReservationView(r,house,frame);
  if(view.state==loading::ReservationState::Unknown){++n;continue;}
  const bool boarded=view.state==loading::ReservationState::Boarded;
  const bool remove=view.state==loading::ReservationState::Invalid||boarded||
    (r.pickup&&loading::pickupCancelled(r,manualVersions.get(r.vehicleID),sampleClock(sh)))||
    (view.state==loading::ReservationState::Active&&takenOver(r,view.mission,view.incoming));
  if(remove){finishLoadingReservation(r,match,frame,boarded);loadLedger.erase(n);}else ++n;
 }
 // A new physical press can replace an unresolved selection. Already queued
 // actors keep their own original seat reservation and manual version.
 if(!resume){loadFrames.clear();loadTaskSeen=sh->loadComputed;loadCalculationPending=loadCaptureWaiting=false;
  loadPickupOptions=pickup&(AutoBoardPickupSelected|AutoBoardPickupVehiclesOnly);
  loadPickupCount=0;loadVehicleOnly=false;loadDefaultPair=false;
  snap.loadUnits=snap.loadVehicles=snap.loadIssued=snap.loadWaiting=snap.loadUnassigned=0;
  if(!captureLoadSelection())return -4;
  // A repeated explicit vehicle-only request may recover an unstarted old
  // reservation. Preserve progressing moves, issued Enter and undeploys.
  if(!candidateOnly&&(loadPickupOptions&AutoBoardPickupVehiclesOnly)){
   bool vehiclesOnly=loadSelectionCount>0;std::unordered_set<uint32_t> selected;
   for(int n=0;n<loadSelectionCount;++n){const auto&member=loadSelection[n];vehiclesOnly&=kind(member.pointer)==2;selected.insert(member.id);}
   if(vehiclesOnly)for(int n=0;n<loadLedger.count;){auto&r=loadLedger.records[n];
    if(!r.stationaryPickup||r.lastSent>=0||r.undeployQueued||!selected.count(r.vehicleID)||!r.rallyAttempts){++n;continue;}
    const auto view=loadingReservationView(r,house,frame);const auto now=sampleClock(sh);
    if(view.state==ReservationState::Active&&!view.incoming){observePickupProgress(r,view,now);
     if(!r.meetingAddress||pickupStalled(r,now)){finishLoadingReservation(r,match,frame,false);loadLedger.erase(n);continue;}}
    ++n;
   }
  }
 }
 if(!loadSelectionCount)return 1;
 // Freeze the actual press even when neither strict nor observation pages
 // have arrived. The load job outlives its receipt in the command mailbox.
 if(candidateOnly&&!resume){loadCaptureWaiting=true;loadCalculationPending=true;return -30;}
 if(!collectLoadFacts(house,frame,candidateOnly)){loadCaptureWaiting=true;loadCalculationPending=true;return -30;}
 // A complete observation may propose pickup pairs without exact-frame
 // authority. submitLoading reserves them; the retry lane proves each live
 // action separately.
 loadCaptureWaiting=false;auto&in=loadSample;
 snap.loadUnits=snap.loadIssued=snap.loadWaiting=snap.loadUnassigned=0;snap.loadVehicles=in.nv;
 // Engine legality is its own phase. No SampleReadScope survives into a
 // GuardedEnterAction call, assignment, reservation, or outgoing event.
 if(!gameentry::active(gameentry::Client::Assist))return -12;
 bool accepts[MaxVehicles]{};
 // Keep the successful carrier-detection probe for this allocation pass.
 // submitLoading checks the selected pair with the engine again.
 uint32_t knownCompatibleActor[MaxVehicles]{};
 for(int j=0;!loadPickupCount&&j<in.nv;++j)if(loadAcceptRoom[j]>0&&worldByID(in.vehicles[j].id)==in.vehicles[j].object)
  for(int n=0;n<loadFactCount;++n){const auto&fact=loadSelectionFacts[n];const auto&p=fact.unit;
   if(!fact.acceptable||p.object==in.vehicles[j].object||p.slots>loadAcceptRoom[j]||worldByID(p.id)!=p.object)continue;
   if(fact.mobility==PassengerMobility::Mobile&&queryEnterAction(p.object,in.vehicles[j].object))knownCompatibleActor[j]=p.object;
   if(knownCompatibleActor[j]||(fact.candidate&&deploymentPending(fact.mobility)&&p.slots<=in.vehicles[j].sizeLimit)||waitForBoarding(p,in.vehicles[j])){accepts[j]=true;break;}
  }
 if(loadQueryFailed)return -15;
 // Only accepted carriers exclude a selected actor. Preserve first
 // passenger UID/order and all counters, without scanning the lists per fact.
 UniqueKeys<MaxVehicles> acceptedCarriers;
 for(int j=0;j<in.nv;++j)if(accepts[j]||j<loadPickupCount)acceptedCarriers.insert(in.vehicles[j].object);
 UniqueKeys<MaxInfantry> acceptedPassengers;
 PassengerMobility mobility[MaxInfantry]{};
 for(int n=0;n<loadFactCount;++n){const auto&fact=loadSelectionFacts[n];const auto&p=fact.unit;if(!fact.candidate)continue;
  if(acceptedCarriers.contains(p.object))continue;
  ++snap.loadUnits;if(!p.id)continue;if(fact.waiting){++snap.loadWaiting;continue;}
  if(!p.slots||in.ns>=MaxInfantry){++snap.loadUnassigned;continue;}
  if(!acceptedPassengers.insert(p.id))continue;
  in.tokens[in.ns]=fact.token;mobility[in.ns]=fact.mobility;in.soldiers[in.ns++]=p;
 }
 if(!in.nv){snap.loadUnassigned+=in.ns;return 1;}
 faultContext.phase=runtimefault::LoadAssign;
 bool pickupAvailable[MaxVehicles]{};
 for(int j=0;j<loadPickupCount;++j)pickupAvailable[j]=in.vehicles[j].reserved==0;
 const auto compatible=[&](const Infantry&p,const Vehicle&v){
  int64_t dx=int64_t(p.x)-v.x,dy=int64_t(p.y)-v.y,limit=int64_t(in.radius)*256;
  const bool withinRange=coordinate(p.x)&&coordinate(p.y)&&coordinate(v.x)&&coordinate(v.y)&&dx*dx+dy*dy<=limit*limit;
  const int j=int(&v-in.vehicles);
  return p.slots<=freeSlots(v)&&p.slots<=v.sizeLimit&&withinRange&&worldByID(p.id)==p.object&&worldByID(v.id)==v.object&&
   (deploymentPending(mobility[&p-in.soldiers])||knownCompatibleActor[j]==p.object||queryEnterAction(p.object,v.object)||waitForBoarding(p,v,pickupAvailable[j]&&pickupPair(p,v,j)));
 };
 static int assignment[MaxInfantry];static Workspace workspace;
 if(loadPickupCount){
  // Probe the selected carriers first. Overflow alone needs to query
  // unselected vehicles for legality.
  assign(in.soldiers,in.ns,in.vehicles,in.nv,in.mode,in.radius,in.composition,workspace,assignment,compatible,loadPickupCount,loadVehicleOnly);
  if(loadQueryFailed)return -15;
 }else{
  for(int n=0;n<in.ns;++n)for(int j=0;j<in.nv;++j){
   in.compatible[n][j]=compatible(in.soldiers[n],in.vehicles[j]);if(loadQueryFailed)return -15;
  }
  if(!compute::inside(sh->computeApplied,compute::Load)){
   compute::copyInput(sh->loadInput,in);loadCalculationPending=true;
   const uint32_t serial=compute::nextTask(sh->loadTask);compute::observe(loadObservation,in);loadFrames.retain(serial,loadObservation);MemoryBarrier();sh->loadTask=serial;notifyHost();return -30;
  }
  assign(in.soldiers,in.ns,in.vehicles,in.nv,in.mode,in.radius,in.composition,workspace,assignment,[&](const Infantry&p,const Vehicle&v){return in.compatible[&p-in.soldiers][&v-in.vehicles]!=0;});
 }
 const int result=submitLoading(house,in.soldiers,in.ns,in.vehicles,in.nv,assignment,in.tokens,candidateOnly);
 if(result==-30){loadCaptureWaiting=true;loadCalculationPending=true;}
 return result;
}

static void cancelLoadingJobs(uint32_t p){
 for(int i=0;i<loadLedger.count;){auto &r=loadLedger.records[i];
  if(r.object==p||r.vehicle==p){finishLoadingReservation(r,match,get<int>(0xA8ED84),false);loadLedger.erase(i);}
  else ++i;
 }
}
static void autoLoadTick(uint32_t house,int frame,bool candidateOnly=false,uint32_t inputRevision=0,uint32_t configRevision=0){
 static loading::RetryCompletion processed[2];
 const int lane=candidateOnly?1:0;
 if(!loadLedger.count)return;
 // Manual input and filter publication can change within one logic frame.
 // Neither may be hidden by an earlier successful reservation service.
 if(processed[lane].matches(match,frame,loadLedger.revision,inputRevision,configRevision)||
    (candidateOnly&&processed[0].matches(match,frame,loadLedger.revision,inputRevision,configRevision)))return;
 FaultPhase phase(runtimefault::LoadRetry);loadQueryFailed=false;const DWORD now=sampleClock(sh);
 bool complete=true;
 // Interface availability gates sending, not observation or cancellation.
 const bool interfaces=loadInterfaces();
 int budget=interfaces&&outgoingRoom()?recurringBudget(EventLane::Boarding):0;
 bool candidateProbed=false;
 static int cursor[2]={0,0};static uint32_t cursorMatch=0;
 if(cursorMatch!=match){cursorMatch=match;cursor[0]=cursor[1]=0;}
 int i=cursor[lane];
 int budgeted=loading::retryInspectCount(loadLedger.count,candidateOnly);
 while(budgeted--&&loadLedger.count){
  // Do not wrap and inspect the same surviving reservation twice after
  // swap-erasing boarded passengers. The next tick resumes at the start.
  if(i>=loadLedger.count)break;auto&r=loadLedger.records[i];
  // A player order cancels the original AutoLoad permission.
  if(manualVersions.get(r.id)!=r.manualToken){finishLoadingReservation(r,match,frame,false);loadLedger.erase(i);continue;}
  const auto view=loadingReservationView(r,house,frame,candidateOnly||!interfaces);
  if(view.state==loading::ReservationState::Unknown){
   if(!interfaces){complete=false;++i;continue;}
   if(!view.restricted)complete=false;
   if(r.deploymentWait&&r.undeployQueued&&loading::elapsed(now,r.undeployAt,loading::UndeployTimeoutMs)){
    finishLoadingReservation(r,match,frame,false);++snap.loadUnassigned;loadLedger.erase(i);continue;
   }
   // Unknown bytes do not prove a terminal state. A verified disabled actor,
   // however, must not reserve seats indefinitely without making progress.
   if(view.restricted&&(loading::boardingStalled(r,now)||loading::pickupCancelled(r,manualVersions.get(r.vehicleID),now))){
    finishLoadingReservation(r,match,frame,false);++snap.loadUnassigned;loadLedger.erase(i);continue;
   }
   ++i;continue;
  }
  const bool boarded=view.state==loading::ReservationState::Boarded;
  if(boarded||view.state==loading::ReservationState::Invalid||
     (interfaces&&r.pickup&&loading::pickupCancelled(r,manualVersions.get(r.vehicleID),now))||
     (interfaces&&r.stationaryPickup&&r.lastSent<0&&!view.incoming&&!r.deploymentParticipant&&!loading::idleForPickup(view.mission))||
     (interfaces&&loading::takenOver(r,view.mission,view.incoming))){
   finishLoadingReservation(r,match,frame,boarded);loadLedger.erase(i);continue;
  }
  if(!interfaces){complete=false;++i;continue;} // Native delivery is unknown, not an expired booking.
  const uint32_t incoming=view.incoming;
  loading::observePickupProgress(r,view,now);
  if(view.x!=r.x||view.y!=r.y){r.x=view.x;r.y=view.y;r.progress=frame;r.progressAt=now;}
  if((r.deploymentWait&&r.undeployQueued&&loading::elapsed(now,r.undeployAt,loading::UndeployTimeoutMs))||loading::boardingStalled(r,now)){
   finishLoadingReservation(r,match,frame,false);++snap.loadUnassigned;loadLedger.erase(i);continue;
  }
  // The observation already proved live membership of these two frozen
  // identities. Restrict all subsequent UID lookups to this pair.
  executionproof::LocalPairScope localScope(localExecutionPair,candidateOnly?
   executionproof::LocalPair{{r.id,r.object},{r.vehicleID,r.vehicle}}:executionproof::LocalPair{});
  bool due=loading::retryDue(now,r.lastSent<0,r.lastSentAt,r.progressAt,r.retryAfterAt,incoming!=0);
  if(due&&budget>0&&outgoingRoom()>0&&loadingObject(r.object,house,r.kind)&&loadingObject(r.vehicle,house,2)){
   const auto mobility=loadingPassengerMobility(r.object,r.kind);
   if(mobility==loading::PassengerMobility::Unknown){complete=false;++i;continue;}
   if(loading::deploymentPending(mobility)&&!r.deploymentWait){
    // A fresh native deployment after a completed stage is not permission
    // to issue another toggle; a new explicit load request is required.
    if(r.deploymentParticipant||r.lastSent>=0||!manualVersions.trackable(r.id)){
     finishLoadingReservation(r,match,frame,false);++snap.loadUnassigned;loadLedger.erase(i);continue;
    }
    r.deploymentWait=r.deploymentParticipant=true;
   }
   bool approaching=false;
   if(r.pickup&&r.lastSent<0&&!incoming){
    approaching=r.meetingAddress&&pickupVehicleApproaching(r,view,now);
    const bool canBoardNow=loading::pickupHandoff(r,view,now);
    if(!approaching&&!canBoardNow&&r.rallyAttempts<loading::PickupRallyAttempts){
     // A new rendezvous depends on current map and cohort occupancy, not
     // merely the candidate identities and seat capacity. Resume on the
     // strict lane rather than planning a new route from a delayed roster.
     if(candidateOnly){complete=false;++i;continue;}
     if(startPickupRally(house,r,view,now))--budget;
     ++i;if(candidateProbed)break;continue;
    }
    if(approaching&&(candidateOnly||r.stationaryPickup)){
     if(candidateOnly)complete=false;
     ++i;continue;
    }
    if(r.stationaryPickup&&!canBoardNow){
     tracePickup(r,loading::PickupTrace::NoStart,r.meeting);
     finishLoadingReservation(r,match,frame,false);++snap.loadUnassigned;loadLedger.erase(i);continue;
    }
   }
   if(r.deploymentWait){
    const auto action=loading::deploymentAction(mobility,r.undeployQueued,
      view.mission.mission==16||view.mission.queued==16,
      r.undeployQueued&&loading::elapsed(now,r.undeployAt,loading::UndeployTimeoutMs));
    if(action==loading::DeploymentAction::Expired){
     finishLoadingReservation(r,match,frame,false);++snap.loadUnassigned;loadLedger.erase(i);continue;
    }
    if(action==loading::DeploymentAction::Send){
     if(candidateOnly)candidateProbed=true;
     if(sendLoadingUndeploy(house,r,candidateOnly,now))--budget;
     else r.retryAfterAt=now+loading::RetryIntervalMs;
     ++i;if(candidateProbed)break;continue;
    }
    if(action==loading::DeploymentAction::Wait){++i;continue;}
    // The animation has completed. Adopt the native post-deploy mission
    // as the baseline; no host snapshot or repeated toggle is needed.
    if(r.undeployTicket){actorLeaseArbiter.release(match,r.id,r.undeployTicket);r.undeployTicket=0;}
    r.deploymentWait=false;r.initial=view.mission;r.progressAt=now;
   }
   if(approaching){
    if(!r.approachAttempted&&pickupApproach(house,r,now)){
     --budget;r.retryAfterAt=now+loading::FirstRetryMs;
    }
    ++i;continue;
   }
   if(candidateOnly){
    candidateProbed=true;
    if(!candidateLoadAdmission(r.object,r.vehicle,r.id,house,r.slots)){complete=false;++i;break;}
   }else if(!loadingSeatCurrent(r.object,r.vehicle,r.id,house,r.slots)){
    r.retryAfterAt=now+loading::RetryIntervalMs;++i;continue;
   }
   if(canEnter(r.object,r.vehicle)){
    r.lastAttempt=frame;
    uint32_t ticket=0;
    // Reissue the same job under its original manual token.
    const executionproof::Ticket proof{match,house,0,
       {r.id,r.object,r.manualToken}, {},{r.vehicleID,r.vehicle}};
    if(enterEvent(house,r.id,r.vehicleID,proof,&ticket)){
     if(r.lastSent<0){++snap.loadIssued;r.progress=frame;r.progressAt=now;
       if(r.pickup)tracePickup(r,loading::PickupTrace::BoardQueued,r.meeting);}
     finishLoadingReservation(r,match,frame,false);
     r.ticket=ticket;r.queuedAt=now;r.lastSent=frame;r.lastSentAt=now;r.retryAfterAt=now+loading::RetryIntervalMs;r.attempts=0;--budget;
    }else{
     if(r.attempts<10)++r.attempts;
     r.retryAfterAt=now+loading::RetryBackoffMs*uint32_t(r.attempts);
    }
   }else{
     r.retryAfterAt=now+loading::RetryBackoffMs;
     if(r.pickup&&r.lastSent<0&&!loadQueryFailed&&!r.boardDeferredReported){
      tracePickup(r,loading::PickupTrace::BoardDeferred,r.meeting);r.boardDeferredReported=true;
     }
     // A stopped carrier can be tried immediately via the native Enter
     // predicate. If rejected away from the intended point, plan an alternate
     // approach rather than waiting indefinitely on the previous route.
     if(!candidateOnly&&r.pickup&&r.lastSent<0&&!incoming&&!loadQueryFailed&&
        !approaching&&r.rallyAttempts<loading::PickupRallyAttempts&&
        (!loading::freeToBoardPickup(r,view)||!r.meetingAddress||loading::pickupStalled(r,now))){
      if(startPickupRally(house,r,view,now,true))--budget;
     }
    }
   }
   if(loadQueryFailed){
   // A failed native predicate is not a negative legality result. Preserve
   // the reservation and its accepted receipt, back off this actor only,
   // and allow a later valid observation to resolve it. Do not spin here.
   complete=false;r.retryAfterAt=now+loading::RetryBackoffMs;loadQueryFailed=false;
   ++i;if(candidateProbed)break;
   continue;
  }
  ++i;
  if(candidateProbed)break;
 }
 cursor[lane]=loadLedger.count?i%loadLedger.count:0;
 processed[lane].finish(match,frame,loadLedger.revision,complete,inputRevision,configRevision);
 snap.loadWaiting=loadLedger.count;
}

static void resetLoadCalculation(){
 loadCalculationPending=loadCaptureWaiting=loadVehicleOnly=false;loadPickupOptions=0;
 loadSelectionCount=loadFactCount=loadPickupCount=0;loadDefaultPair=false;
}
