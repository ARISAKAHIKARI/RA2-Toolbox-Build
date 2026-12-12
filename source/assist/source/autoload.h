#pragma once
#include <stdint.h>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <unordered_set>

namespace assist { namespace loading {
constexpr int MaxInfantry=1024, MaxVehicles=256, GraceFrames=90;
constexpr uint32_t FirstRetryMs=133,RetryIntervalMs=500,NoProgressMs=2000,RetryBackoffMs=100;
constexpr uint32_t PickupWindowMs=12000,StationaryPickupWindowMs=30000,PickupStartMs=750,PickupStallMs=2000;
constexpr uint8_t PickupRallyAttempts=3;
enum class PickupTrace : uint8_t { NoCell=0x90, MoveDeferred, MoveQueued, NoStart, RallyStalled, BoardQueued, BoardDeferred, CandidateRejected };
constexpr uint32_t BoardingStallMs=12000;
constexpr int RetryInspectBudget=64,CandidateInspectBudget=4;
inline int retryInspectCount(int count,bool candidateOnly){return std::min(count,candidateOnly?CandidateInspectBudget:RetryInspectBudget);}
// Infantry sequence 27 is Deploy; 28..30 are its deployed states.
inline bool deployedInfantry(int sequence){return sequence>=27&&sequence<=30;}
// Sequence::Undeploy follows DeployedIdle. Do not issue Move/Enter during
// either animation. A successfully queued toggle is never blindly repeated.
enum class PassengerMobility : uint8_t { Unknown, Mobile, Deploying, Deployed, Undeploying };
inline PassengerMobility infantryMobility(int sequence){
 if(sequence==27)return PassengerMobility::Deploying;
 if(sequence>=28&&sequence<=30)return PassengerMobility::Deployed;
 if(sequence==31)return PassengerMobility::Undeploying;
 return PassengerMobility::Mobile;
}
inline bool deploymentPending(PassengerMobility m){return m==PassengerMobility::Deploying||m==PassengerMobility::Deployed||m==PassengerMobility::Undeploying;}
constexpr uint32_t UndeployTimeoutMs=6000;
enum class DeploymentAction : uint8_t { Wait, Send, Ready, Expired };
inline DeploymentAction deploymentAction(PassengerMobility m,bool queuedToggle,bool nativeDeployMission,bool timedOut){
 if(timedOut)return DeploymentAction::Expired;
 if(m==PassengerMobility::Unknown||m==PassengerMobility::Deploying||m==PassengerMobility::Undeploying||nativeDeployMission)return DeploymentAction::Wait;
 if(m==PassengerMobility::Mobile)return DeploymentAction::Ready;
 return queuedToggle?DeploymentAction::Wait:DeploymentAction::Send;
}
constexpr int PickupTravelCells=12;
inline bool elapsed(uint32_t now,uint32_t since,uint32_t duration){return uint32_t(now-since)>=duration;}
inline bool deadlineReached(uint32_t now,uint32_t deadline){return int32_t(now-deadline)>=0;}
inline bool retryDue(uint32_t now,bool neverSent,uint32_t lastSentAt,uint32_t progressAt,
                     uint32_t retryAfterAt,bool incoming){
 if(!deadlineReached(now,retryAfterAt))return false;
 return neverSent||(elapsed(now,lastSentAt,RetryIntervalMs)&&
                    (!incoming||elapsed(now,progressAt,NoProgressMs)));
}
struct Infantry {uint32_t object=0,id=0;int x=0,y=0,slots=0;uint32_t type=0;int kind=1;uint32_t ticket=0,queuedAt=0;};
struct Vehicle {uint32_t object=0,id=0;int x=0,y=0,capacity=0,used=0,reserved=0;double sizeLimit=128;int passengers=0;};
// Small direct-mapped cache for static TypeClass fields in one pure
// observation. Collision is a miss, not a false hit. Checked callers only
// store successful reads; get() is for decoders whose enclosing observation
// already rejects any failed field read before publishing the result.
template<class T,unsigned N=128> class TypeValueCache {
 static_assert(N&&!(N&(N-1)),"power of two");
 struct Slot{uint32_t key=0;T value{};};
 Slot slots_[N]{};
 static unsigned index(uint32_t key){key^=key>>16;key*=0x7feb352du;key^=key>>15;return key&(N-1);}
public:
 bool lookup(uint32_t type,T&out)const{
  if(!type)return false;const auto&s=slots_[index(type)];if(s.key!=type)return false;
  out=s.value;return true;
 }
 void store(uint32_t type,const T&value){if(type)slots_[index(type)]={type,value};}
 template<class Read> bool checked(uint32_t type,T&out,Read reader){
  if(lookup(type,out))return true;
  T value{};
  if(!type||!reader(type,value))return false;
  store(type,value);out=value;return true;
 }
 template<class Read> T get(uint32_t type,Read read){T value{};if(!lookup(type,value)){value=read(type);store(type,value);}return value;}
};
// Checked TypeClass facts shared only inside a verified native observation.
// Changing epoch drops the cache without touching every slot on ordinary
// native boundaries. Clear on epoch rewind/wrap as well as explicit reset.
template<class T,unsigned N=128> class ObservationTypeValues {
 static_assert(N&&!(N&(N-1)),"power of two");
 struct Slot{uint32_t epoch=0,type=0;T value{};};
 Slot slots_[N]{};
 uint32_t epoch_=0;
 static unsigned index(uint32_t key){key^=key>>16;key*=0x7feb352du;key^=key>>15;return key&(N-1);}
public:
 template<class Read> bool read(uint32_t epoch,uint32_t type,T&out,Read reader){
  if(!epoch||!type)return false;
  if(epoch<epoch_)clear();
  epoch_=epoch;
  auto&slot=slots_[index(type)];
  if(slot.epoch==epoch&&slot.type==type){out=slot.value;return true;}
  T value{};
  if(!reader(type,value))return false;
  slot={epoch,type,value};out=value;return true;
 }
 void clear(){for(auto&slot:slots_)slot.epoch=0;epoch_=0;}
};
// A per-pass lookup, never a cross-frame permission cache. Preserve the
// first matching carrier index, including duplicate/zero keys, exactly as
// the original linear scan. Only the caller's bounded vehicle array is read.
class VehicleLookup {
 static constexpr unsigned Slots=512;
 static_assert(Slots>=2*MaxVehicles,"bounded load factor");
 struct Entry{uint32_t key=0;int index=-1;};
 Entry entries_[Slots]{};
 static unsigned hash(uint32_t key){key^=key>>16;key*=0x7feb352du;key^=key>>15;return key&(Slots-1);}
public:
 VehicleLookup(const Vehicle*vehicles,int count,bool byID=false){
  for(int i=0;i<count&&i<MaxVehicles;++i){
   const uint32_t key=byID?vehicles[i].id:vehicles[i].object;
   unsigned slot=hash(key);
   while(entries_[slot].index>=0&&entries_[slot].key!=key)slot=(slot+1)&(Slots-1);
   if(entries_[slot].index<0)entries_[slot]={key,i};
  }
 }
 int find(uint32_t key)const{
  unsigned slot=hash(key);
  while(entries_[slot].index>=0){if(entries_[slot].key==key)return entries_[slot].index;slot=(slot+1)&(Slots-1);}
  return -1;
 }
};
// Per-pass nonzero keys, with exact equality on collisions. At most N
// distinct keys are inserted; no heap allocation or quadratic duplicate scan.
template<unsigned N>class UniqueKeys {
 static_assert(N&&!(N&(N-1)),"power of two");
 static constexpr unsigned Slots=N*2;
 uint32_t keys_[Slots]{};
 static unsigned hash(uint32_t key){key^=key>>16;key*=0x7feb352du;key^=key>>15;return key&(Slots-1);}
public:
 bool contains(uint32_t key)const{
  if(!key)return false;unsigned at=hash(key);
  for(unsigned n=0;n<Slots;++n,at=(at+1)&(Slots-1)){
   if(keys_[at]==key)return true;if(!keys_[at])return false;
  }return false;
 }
 bool insert(uint32_t key){
  if(!key)return false;unsigned at=hash(key);
  for(unsigned n=0;n<Slots;++n,at=(at+1)&(Slots-1)){
   if(keys_[at]==key)return false;
   if(!keys_[at]){keys_[at]=key;return true;}
  }return false;
 }
};
// One capacity batch for all carrier targets. The caller supplies the
// current identity and destination observations; no result survives a native call.
template<class Entry,class Identity,class Token,class Represented>
inline void pendingSlotsBatch(const Vehicle*vehicles,int nv,const Entry*entries,int count,int*out,
 Identity identity,Token token,Represented represented){
 const VehicleLookup byID(vehicles,nv,true);
 for(int j=0;j<nv;++j)out[j]=vehicles[j].id&&vehicles[j].object&&identity(vehicles[j].id)==vehicles[j].object?0:1024;
 for(int i=0;i<count;++i){const auto&r=entries[i];const int j=byID.find(r.target);
  if(j<0||out[j]>=1024||r.slots<=0||token(r.id)!=r.token)continue;
  if(!represented(r.id,vehicles[j].object))out[j]=int(std::min<int64_t>(1024,int64_t(out[j])+r.slots));
 }
}
struct Observation {int mission=0,queued=-1;uint32_t target=0,destination=0;};
inline bool moving(const Observation&state){return state.mission==2||state.queued==2;}
// One destination policy for planning, reservation accounting and observation.
// A drained queued mission cannot lend its stale Move target to active Enter.
inline uint32_t enterDestination(int mission,int queued,uint32_t queuedTarget,uint32_t destination,uint32_t target){
 if(mission!=7&&queued!=7)return 0;
 if(queued==7&&queuedTarget>=0x10000)return queuedTarget;
 return destination>=0x10000?destination:target>=0x10000?target:0;
}
inline bool pickupGuardMission(int mission){return mission==0||mission==5||mission==11;}
inline bool idleForPickup(const Observation&state){
 // Guard/AreaGuard can retain an automatic target and an obsolete destination.
 // Explicit active/queued Move, Attack, Enter, etc. remain ineligible.
 return pickupGuardMission(state.mission)&&(state.queued<0||pickupGuardMission(state.queued));
}
// Vehicle-only pickup keeps its idle-only policy for ordinary infantry. A
// deployed guard may have a native automatic target or deployment mission.
inline bool idleForDeploymentPickup(const Observation&state,PassengerMobility mobility){
 return idleForPickup(state)||(deploymentPending(mobility)&&
  (state.mission==0||state.mission==5||state.mission==11||state.mission==16)&&
  (state.queued<0||state.queued==16)&&!state.destination);
}
struct Reservation {uint32_t object,id,vehicle,vehicleID;int slots,frame;int lastSent=-1,x=0,y=0,progress=0,lastAttempt=-1,attempts=0;Observation initial{};bool enterObserved=false;int kind=1;uint32_t ticket=0,queuedAt=0,manualToken=0,lastSentAt=0,progressAt=0,retryAfterAt=0;
 bool pickup=false,stationaryPickup=false,approachAttempted=false,rallyDeferredReported=false;
 bool rallyMoved=false,boardDeferredReported=false;
 int rallyX=0,rallyY=0;uint32_t rallyProgressAt=0;
 uint8_t rallyAttempts=0;
 uint32_t pickupAt=0,vehicleManual=0,meeting=0,meetingAddress=0,meetingAt=0,approachAddress=0;
 bool deploymentWait=false,deploymentParticipant=false,undeployQueued=false;
 uint32_t undeployAt=0,undeployTicket=0;
};
// A frozen planning-pass index of reservation rows by carrier. Preserve
// ledger order and exclude rows from earlier requests. It owns no live facts.
struct PickupGroups {
 int first[MaxVehicles],next[MaxInfantry];
 PickupGroups(const Vehicle* vehicles,int nv,const Reservation* jobs,int count,int prior){
  std::fill_n(first,MaxVehicles,-1);std::fill_n(next,MaxInfantry,-1);
  const VehicleLookup byPointer(vehicles,nv);
  for(int n=std::min(count,MaxInfantry)-1;n>=std::max(0,prior);--n){
   const auto&r=jobs[n];if(!r.pickup)continue;
   const int j=byPointer.find(r.vehicle);if(j<0||vehicles[j].id!=r.vehicleID)continue;
   next[n]=first[j];first[j]=n;
  }
 }
};
// The index is built from the current ledger, not cached across native calls
// or ledger compaction. Cell keys and native addresses have separate domains.
struct PickupOccupancy {
 std::unordered_set<uint32_t> meetings,approaches;
 PickupOccupancy(const Reservation* jobs,int count,bool includeApproaches){
  meetings.reserve(count);if(includeApproaches)approaches.reserve(count);
  for(int i=0;i<count;++i){const auto&r=jobs[i];if(r.meeting)meetings.insert(r.meeting);
   if(includeApproaches&&r.approachAddress)approaches.insert(r.approachAddress);}
 }
 bool occupied(uint32_t key,uint32_t address)const{return meetings.count(key)||approaches.count(address);}
};
inline bool boardingStalled(const Reservation&r,uint32_t now){
 // Pickup has its own arrival window until the first Enter is issued.
 return (r.lastSent>=0||!r.pickup)&&elapsed(now,r.progressAt,BoardingStallMs);
}
inline bool pickupCancelled(const Reservation&r,uint32_t vehicleManual,uint32_t now){
 const uint32_t limit=r.stationaryPickup?StationaryPickupWindowMs:PickupWindowMs;
 return r.pickup&&(vehicleManual!=r.vehicleManual||(r.lastSent<0&&elapsed(now,r.pickupAt,limit)));
}
// Native boarding reservations use a four-state observation. A read error is
// neither an absent passenger nor a finished Enter. Keep the old ledger state
// until all fields needed for that transition have been read successfully.
// Reader: bool(uint32_t,void*,size_t). Present: bool(pointer).
// Allowed: int(pointer,kind,isTransport) where -1 is unreadable, 0 denied, 1 accepted.
enum class ReservationState : uint8_t { Unknown, Active, Boarded, Invalid };
struct ReservationView {
 ReservationState state=ReservationState::Unknown;
 Observation mission{};uint32_t incoming=0;int x=0,y=0;
 Observation transport{};int vehicleX=0,vehicleY=0;bool restricted=false;
};
template<class Reader,class Present,class Allowed>
ReservationView inspectReservation(const Reservation&r,uint32_t house,int frame,Reader read,Present present,Allowed allowed,bool absenceAuthoritative=true){
 ReservationView view{};
 if(r.object<0x10000||r.vehicle<0x10000||r.id==0||r.vehicleID==0||frame<r.frame||
    uint64_t(r.object)+0x5A8>=0x80000000ull||uint64_t(r.vehicle)+0x220>=0x80000000ull)return view;
 auto get=[&](uint32_t p,auto&v){return read(p,&v,sizeof v);};
 uint32_t sourceID=0,vehicleID=0,carrier=0;
 if(!get(r.object+0x10,sourceID)||!get(r.vehicle+0x10,vehicleID)||!get(r.object+0x11C,carrier))return view;
 if(sourceID!=r.id||vehicleID!=r.vehicleID){view.state=ReservationState::Invalid;return view;}
 if(carrier==r.vehicle){view.state=ReservationState::Boarded;return view;}
 if(carrier){view.state=ReservationState::Invalid;return view;}
 // World identity index was published atomically before this game-thread tick.
 if(!present(r.object)||!present(r.vehicle)){if(absenceAuthoritative)view.state=ReservationState::Invalid;return view;}
 // Two bounded contiguous ReadProcessMemory calls replace ~20 individual
 // native field reads per active reservation. This is not a second world
 // capture and cannot introduce a different timestamp or computation mode.
 // The short boarded confirmation above intentionally avoids reading the
 // full possibly-limbo passenger allocation.
 uint8_t source[0x5A8],transport[0x220];
 if(!read(r.object,source,sizeof source)||!read(r.vehicle,transport,sizeof transport))return view;
 auto field=[](const uint8_t*bytes,size_t offset,auto&value){std::memcpy(&value,bytes+offset,sizeof value);};
 uint32_t confirmedID=0,confirmedVehicle=0,confirmedCarrier=0;
 field(source,0x10,confirmedID);field(transport,0x10,confirmedVehicle);field(source,0x11C,confirmedCarrier);
 if(confirmedID!=r.id||confirmedVehicle!=r.vehicleID){view.state=ReservationState::Invalid;return view;}
 if(confirmedCarrier==r.vehicle){view.state=ReservationState::Boarded;return view;}
 if(confirmedCarrier){view.state=ReservationState::Invalid;return view;}
 uint32_t sourceVT=0,vehicleVT=0,sourceHouse=0,vehicleHouse=0;
 int sourceHP=0,vehicleHP=0;
 uint8_t sourceAlive=0,vehicleAlive=0,sourceMap=0,vehicleMap=0,sourceLimbo=1,vehicleLimbo=1,sourceDisabled=0,vehicleDisabled=0;
 field(source,0,sourceVT);field(transport,0,vehicleVT);
 field(source,0x21C,sourceHouse);field(transport,0x21C,vehicleHouse);
 field(source,0x6C,sourceHP);field(transport,0x6C,vehicleHP);
 field(source,0x90,sourceAlive);field(transport,0x90,vehicleAlive);
 field(source,0x74,sourceMap);field(transport,0x74,vehicleMap);
 field(source,0x81,sourceLimbo);field(transport,0x81,vehicleLimbo);
 field(source,0x1C8,sourceDisabled);field(transport,0x1C8,vehicleDisabled);
 const uint32_t expectedSource=r.kind==1?0x7EB058u:r.kind==2?0x7F5C70u:0;
 if(sourceVT!=expectedSource||vehicleVT!=0x7F5C70u||sourceHouse!=house||vehicleHouse!=house||
    sourceHP<=0||vehicleHP<=0||!sourceAlive||!vehicleAlive||!sourceMap||!vehicleMap||
    sourceLimbo||vehicleLimbo){view.state=ReservationState::Invalid;return view;}
 if(sourceDisabled||vehicleDisabled){view.restricted=true;return view;} // Proven temporary native restriction, not missing data.
 const int passengerAllowed=allowed(r.object,r.kind,false),transportAllowed=allowed(r.vehicle,2,true);
 if(passengerAllowed<0||transportAllowed<0)return view;
 if(!passengerAllowed||!transportAllowed){view.state=ReservationState::Invalid;return view;}
 field(source,0xAC,view.mission.mission);field(source,0xB4,view.mission.queued);
 field(source,0x2B4,view.mission.target);field(source,0x5A4,view.mission.destination);
 field(source,0x9C,view.x);field(source,0xA0,view.y);
 if(r.pickup||r.meeting||r.stationaryPickup){
  field(transport,0x9C,view.vehicleX);field(transport,0xA0,view.vehicleY);
  field(transport,0xAC,view.transport.mission);field(transport,0xB4,view.transport.queued);
 }
 if(view.mission.mission==7||view.mission.queued==7){
  uint32_t queued=0;field(source,0x500,queued);
  // Only a queued Enter owns QueuedTarget. Executing Enter may follow Move.
  view.incoming=enterDestination(view.mission.mission,view.mission.queued,queued,view.mission.destination,view.mission.target);
 }
 view.state=ReservationState::Active;
 return view;
}
inline bool takenOver(Reservation&r,const Observation&now,uint32_t incoming){
 if(incoming&&incoming!=r.vehicle)return true;
 // Manual revision is checked by the caller. Own deployment/undeployment
 // transitions must not look like a competing mission. Never mask a foreign
 // Enter, or a normal takeover after the deployment stage has completed.
 if(r.deploymentWait&&!incoming)return false;
 // Before boarding, autonomous guard transitions do not cancel an explicit
 // vehicle-only reservation. The caller still checks the manual revision.
 if(r.stationaryPickup&&r.lastSent<0&&!incoming&&idleForPickup(now))return false;
 // The one-shot approach Move still belongs to this reservation. A player
 // move changes the manual revision before this check is reached.
 if(!incoming&&r.pickup&&!r.stationaryPickup&&r.approachAddress&&(!now.target||now.target==r.initial.target)){
  if(now.destination==r.approachAddress&&(moving(now)||now.mission==0||now.mission==5))return false;
  if(!r.enterObserved&&(now.queued==2||(now.mission==2&&!now.destination)))return false;
 }
 if(now.queued>=0&&now.queued!=7&&now.queued!=r.initial.queued)return true;
 if(incoming==r.vehicle&&(now.mission==7||now.queued==7)){r.enterObserved=true;return false;}
 // The engine may abandon a blocked Enter and fall back to idle. The frozen
 // manual version is checked by the caller; a new target is still a takeover.
 if(now.mission==0||now.mission==5)return r.enterObserved&&
  ((now.target&&now.target!=r.vehicle)||(now.destination&&now.destination!=r.vehicle));
 if(now.mission==7&&!incoming)return false;
 return r.enterObserved||now.mission!=r.initial.mission||now.target!=r.initial.target||now.destination!=r.initial.destination;
}
inline int slots(double size){
 // Vanilla sizes are integral. Round a mod's positive fraction upward so
 // an assignment cannot consume more space than we reserved.
 if(!(size>0&&size<=128))return 0;
 int n=int(size);return n+(size>n);
}
inline bool coordinate(int n){return n>=-1048576&&n<=1048576;}
inline bool pickupNearby(int x,int y,int vx,int vy){
 return coordinate(x)&&coordinate(y)&&coordinate(vx)&&coordinate(vy)&&
  std::max(std::abs(x/256-vx/256),std::abs(y/256-vy/256))<=2;
}
inline bool pickupArrived(uint32_t meeting,int vx,int vy){
 if(!meeting||!coordinate(vx)||!coordinate(vy))return false;
 const int x=int(meeting%1000)*256+128,y=int(meeting/1000)*256+128;
 return std::max(std::abs(int64_t(vx)-x),std::abs(int64_t(vy)-y))<=256;
}
inline void observePickupProgress(Reservation&r,const ReservationView&v,uint32_t now){
 if(!r.pickup||!r.meetingAddress||!coordinate(v.vehicleX)||!coordinate(v.vehicleY))return;
 if(v.vehicleX!=r.rallyX||v.vehicleY!=r.rallyY){r.rallyMoved=true;r.rallyProgressAt=now;r.rallyX=v.vehicleX;r.rallyY=v.vehicleY;}
}
inline bool pickupStalled(const Reservation&r,uint32_t now){
 return r.meetingAddress&&r.rallyProgressAt&&elapsed(now,r.rallyProgressAt,PickupStallMs);
}
inline bool freeToBoardPickup(const Reservation&r,const ReservationView&v){
 return pickupNearby(v.x,v.y,v.vehicleX,v.vehicleY)||(r.meetingAddress&&pickupArrived(r.meeting,v.vehicleX,v.vehicleY));
}
// After a real partial trip, a stopped/stalled carrier is a valid handoff
// candidate even if native pathfinding parked it short of the planned cell.
// Vehicle-only pickup still limits how far the unselected passenger may walk.
inline bool pickupHandoff(const Reservation&r,const ReservationView&v,uint32_t now){
 if(freeToBoardPickup(r,v))return true;
 if(!r.rallyMoved||(moving(v.transport)&&!pickupStalled(r,now)))return false;
 return !r.stationaryPickup||(coordinate(v.x)&&coordinate(v.y)&&coordinate(v.vehicleX)&&coordinate(v.vehicleY)&&
   std::max(std::abs(v.x/256-v.vehicleX/256),std::abs(v.y/256-v.vehicleY/256))<=4);
}
// Do not replace the approach with Enter while the owned rally is moving.
inline bool pickupRallyPending(const Reservation&r,const ReservationView&v,uint32_t now,uint32_t destination){
 if(!r.meetingAddress||pickupArrived(r.meeting,v.vehicleX,v.vehicleY)||pickupStalled(r,now))return false;
 if(r.rallyMoved&&!moving(v.transport))return false;
 if(v.transport.queued==2)return true;
 if(v.transport.mission==2&&destination==r.meetingAddress)return true;
 return !freeToBoardPickup(r,v)&&!elapsed(now,r.meetingAt,PickupStartMs);
}
inline int freeSlots(const Vehicle&v){
 if(v.capacity<1||v.capacity>1024||v.used<0||v.reserved<0)return 0;
 int64_t n=int64_t(v.capacity)-v.used-v.reserved;return n>0?int(n):0;
}
// Pure assignment policy shared by both modes. Geometry/size checks precede
// the original UI legality predicate. No mission, pathfinding or RNG callback.
struct Composition {
 uint32_t types[MaxInfantry]{};int count=0;int16_t numbers[MaxVehicles][MaxInfantry]{};
 void clear(){count=0;for(auto&v:numbers)for(auto&n:v)n=0;}
 int index(uint32_t type){for(int i=0;i<count;++i)if(types[i]==type)return i;if(count>=MaxInfantry)return -1;types[count]=type;return count++;}
 void add(int vehicle,uint32_t type){int i=index(type);if(vehicle>=0&&vehicle<MaxVehicles&&i>=0&&numbers[vehicle][i]<32767)++numbers[vehicle][i];}
};
struct Workspace {
 uint8_t nearRank[MaxInfantry][MaxVehicles];int nearAt[MaxInfantry];bool known[MaxInfantry];
 int sourceType[MaxInfantry],begin[MaxInfantry+1];
 uint16_t fairRank[MaxVehicles][MaxInfantry],fairAt[MaxInfantry][MaxVehicles];
 int8_t legality[MaxInfantry][MaxVehicles];
};
template<class Compatible> int assignRange(const Infantry*p,int ns,Vehicle*v,int first,int nv,int mode,int radius,Composition&composition,Workspace&work,int*out,Compatible compatible,bool singlePickup=false){
 int64_t limit=radius>0&&radius<=512?int64_t(radius)*256:131072;limit*=limit;
 auto distance=[&](int i,int j){if(!coordinate(p[i].x)||!coordinate(p[i].y)||!coordinate(v[j].x)||!coordinate(v[j].y))return INT64_MAX;int64_t dx=int64_t(p[i].x)-v[j].x,dy=int64_t(p[i].y)-v[j].y;return dx*dx+dy*dy;};
 if(singlePickup){
  // One passenger per selected carrier. First take nearest free assignments,
  // then augment unmatched passengers through existing pairs. Do not mutate
  // seats until the maximum-cardinality matching is complete, so a tentative
  // greedy reservation cannot hide an otherwise compatible carrier.
  auto&rank=work.nearRank;auto&legal=work.legality;auto&at=work.nearAt;
  int owner[MaxVehicles];std::fill_n(owner,MaxVehicles,-1);
  for(int i=0;i<ns;++i){
   at[i]=0;for(int j=first;j<nv;++j){rank[i][j-first]=uint8_t(j);legal[i][j]=0;}
   std::sort(rank[i],rank[i]+nv-first,[&](uint8_t a,uint8_t b){const auto da=distance(i,a),db=distance(i,b);return da!=db?da<db:v[a].id<v[b].id;});
  }
  const auto allowed=[&](int i,int j){
   auto&state=legal[i][j];if(state)return state>0;
   const bool ok=p[i].slots>0&&!v[j].reserved&&freeSlots(v[j])>=p[i].slots&&v[j].sizeLimit>=p[i].slots&&distance(i,j)<=limit&&compatible(p[i],v[j]);
   state=ok?1:-1;return ok;
  };
  int assigned=0;
  for(;;){int bi=-1,bj=-1;int64_t best=INT64_MAX;
   for(int i=0;i<ns;++i)if(out[i]<0)for(;at[i]<nv-first;++at[i]){
    const int j=rank[i][at[i]];if(owner[j]>=0||!allowed(i,j))continue;
    const auto d=distance(i,j);if(bi<0||d<best||(d==best&&(p[i].id<p[bi].id||(p[i].id==p[bi].id&&v[j].id<v[bj].id)))){bi=i;bj=j;best=d;}break;
   }
   if(bi<0)break;owner[bj]=bi;out[bi]=bj;++assigned;
  }
  for(int i=0;i<ns&&assigned<nv-first;++i)if(out[i]<0){
   bool seen[MaxVehicles]{};
   const auto augment=[&](auto&&self,int actor)->bool{
    for(int k=0;k<nv-first;++k){const int j=rank[actor][k];if(seen[j]||!allowed(actor,j))continue;
     seen[j]=true;if(owner[j]<0||self(self,owner[j])){owner[j]=actor;out[actor]=j;return true;}
    }return false;
   };
   if(augment(augment,i))++assigned;
  }
  for(int j=first;j<nv;++j)if(owner[j]>=0){const auto&actor=p[owner[j]];v[j].reserved+=actor.slots;++v[j].passengers;composition.add(j,actor.type);}
  return assigned;
 }
 if(mode!=1){
  // Capacity only decreases: each source's ranked carrier cursor advances.
  auto&rank=work.nearRank;auto&at=work.nearAt;auto&known=work.known;
  for(int i=0;i<ns;++i){at[i]=0;known[i]=false;}
  for(int i=0;i<ns;++i){for(int j=first;j<nv;++j)rank[i][j-first]=uint8_t(j);std::sort(rank[i],rank[i]+(nv-first),[&](uint8_t a,uint8_t b){int64_t da=distance(i,a),db=distance(i,b);return da!=db?da<db:v[a].id<v[b].id;});}
  int assigned=0;
  for(;;){int bi=-1,bj=-1;int64_t best=INT64_MAX;
   for(int i=0;i<ns;++i){if(out[i]>=0||p[i].slots<=0)continue;
    while(at[i]<nv-first){int j=rank[i][at[i]];int64_t d=distance(i,j);bool valid=d<=limit&&freeSlots(v[j])>=p[i].slots&&v[j].sizeLimit>=p[i].slots&&(!singlePickup||!v[j].reserved);
     if(valid&&!known[i]){valid=compatible(p[i],v[j]);known[i]=valid;}
     if(!valid){++at[i];known[i]=false;continue;}
     if(bi<0||d<best||(d==best&&(p[i].id<p[bi].id||(p[i].id==p[bi].id&&v[j].id<v[bj].id)))){bi=i;bj=j;best=d;}break;
    }
   }
   if(bi<0)break;out[bi]=bj;v[bj].reserved+=p[bi].slots;++v[bj].passengers;composition.add(bj,p[bi].type);++assigned;
  }return assigned;
 }
 // Fair type turns compare one nearest eligible source per carrier.
 auto&sourceType=work.sourceType;auto&begin=work.begin;for(auto&n:begin)n=0;
 for(int i=0;i<ns;++i){sourceType[i]=composition.index(p[i].type);if(sourceType[i]>=0)++begin[sourceType[i]+1];}
 for(int t=0;t<composition.count;++t)begin[t+1]+=begin[t];
 auto&rank=work.fairRank;auto&at=work.fairAt;auto&legality=work.legality;
 for(int i=0;i<ns;++i)for(int j=first;j<nv;++j)legality[i][j]=0;
 for(int j=first;j<nv;++j){for(int i=0;i<ns;++i)rank[j][i]=uint16_t(i);
  std::sort(rank[j],rank[j]+ns,[&](uint16_t a,uint16_t b){int ta=sourceType[a]<0?MaxInfantry:sourceType[a],tb=sourceType[b]<0?MaxInfantry:sourceType[b];if(ta!=tb)return ta<tb;int64_t da=distance(a,j),db=distance(b,j);return da!=db?da<db:p[a].id<p[b].id;});
  for(int t=0;t<composition.count;++t)at[t][j]=uint16_t(begin[t]);
 }
 int assigned=0;bool progress=true;
 while(progress){progress=false;
  for(int type=0;type<composition.count;++type){int bi=-1,bj=-1,same=0,total=0;int64_t best=INT64_MAX;
   for(int j=first;j<nv;++j){auto&position=at[type][j];
    while(position<begin[type+1]){int i=rank[j][position];int64_t d=distance(i,j);
     bool valid=out[i]<0&&p[i].slots>0&&freeSlots(v[j])>=p[i].slots&&v[j].sizeLimit>=p[i].slots&&d<=limit;
     if(valid){if(!legality[i][j])legality[i][j]=compatible(p[i],v[j])?1:-1;valid=legality[i][j]>0;}
     if(!valid){++position;continue;}
     int n=composition.numbers[j][type],t=v[j].passengers;
     if(bi<0||n<same||(n==same&&(t<total||(t==total&&(d<best||(d==best&&(p[i].id<p[bi].id||(p[i].id==p[bi].id&&v[j].id<v[bj].id)))))))){bi=i;bj=j;same=n;total=t;best=d;}break;
    }
   }
   if(bi<0)continue;out[bi]=bj;v[bj].reserved+=p[bi].slots;++v[bj].passengers;composition.add(bj,p[bi].type);++assigned;progress=true;
  }
 }return assigned;
}
struct PickupSelectionPlan {int pickupCount=0;bool includeAllCarriers=false,vehicleOnly=false;};
// An explicitly selected carrier+infantry pair is itself a pickup request.
// Optional switches only expand to unselected carriers or enable vehicle-only pickup.
inline PickupSelectionPlan pickupSelectionPlan(int selectedCarriers,bool selectedInfantry,bool onlyVehicles,
 bool selectedPickupOption,bool vehicleOnlyOption){
 selectedCarriers=std::clamp(selectedCarriers,0,MaxVehicles);
 PickupSelectionPlan p{};
 p.includeAllCarriers=selectedPickupOption&&selectedInfantry;
 p.vehicleOnly=vehicleOnlyOption&&onlyVehicles&&selectedCarriers>0;
 if(selectedCarriers>0&&(selectedInfantry||p.vehicleOnly))p.pickupCount=selectedCarriers;
 return p;
}
template<class Compatible> int assign(const Infantry*p,int ns,Vehicle*v,int nv,int mode,int radius,
 Composition&composition,Workspace&work,int*out,Compatible compatible,int preferred=0,bool vehicleOnly=false){
 if(ns<0||ns>MaxInfantry||nv<0||nv>MaxVehicles||preferred<0||preferred>nv)return 0;
 std::fill_n(out,ns,-1);
 if(vehicleOnly)return assignRange(p,ns,v,0,preferred,0,radius,composition,work,out,compatible,true);
 int assigned=preferred?assignRange(p,ns,v,0,preferred,mode,radius,composition,work,out,compatible):0;
 if(preferred<nv&&assigned<ns)assigned+=assignRange(p,ns,v,preferred,nv,mode,radius,composition,work,out,compatible);
 return assigned;
}

// The fixed rendezvous is shared by all passengers assigned to this carrier.
// For an even group, the axiswise median interval may contain the carrier.
// Keeping the center closest to the carrier avoids favoring one side.
template<class Walkable> uint32_t meetingCell(int vx,int vy,int*x,int*y,int count,bool carrierMoving,Walkable walkable,bool stationary=false,bool force=false){
 if(count<=0||count>MaxInfantry||!coordinate(vx)||!coordinate(vy))return 0;
 const auto median=[count](int*values,int origin){
  const int half=count/2;
  std::nth_element(values,values+half,values+count);
  const int high=values[half],low=count%2?high:*std::max_element(values,values+half);
  return std::clamp(origin,low,high);
 };
 const int mx=median(x,vx),my=median(y,vy);
 if(!coordinate(mx)||!coordinate(my))return 0;
 const int dx=mx-vx,dy=my-vy,distance=std::max(std::abs(dx),std::abs(dy));
 if(!force&&!carrierMoving&&(stationary?pickupNearby(mx,my,vx,vy):distance<2*256))return 0;
 const int step=stationary?distance:std::min(distance*2/3,PickupTravelCells*256);
 const int cx=distance?(vx+int(int64_t(dx)*step/distance))/256:vx/256;
 const int cy=distance?(vy+int(int64_t(dy)*step/distance))/256:vy/256;
 const int fromX=vx/256,fromY=vy/256;
 // Prefer the original two-cell neighbourhood. Expand only if it has no
 // passable cell; bounded to 6 cells around the passenger (or 4 paired).
 for(int radius=0;radius<=(stationary?6:4);++radius)
  for(int oy=-radius;oy<=radius;++oy)for(int ox=-radius;ox<=radius;++ox){
   if(std::max(std::abs(ox),std::abs(oy))!=radius)continue;
   const int tx=cx+ox,ty=cy+oy;
   const int travel=std::max(std::abs(tx-fromX),std::abs(ty-fromY));
   if(tx<=0||ty<=0||tx>=512||ty>=512||!travel||(!stationary&&travel>PickupTravelCells))continue;
   if(walkable(tx,ty))return uint32_t(ty*1000+tx);
  }
 return 0;
}

template<class Compatible> int nearest(const Infantry&p,const Vehicle*v,int n,Compatible compatible){
 if(p.slots<=0||!coordinate(p.x)||!coordinate(p.y))return -1;
 int best=-1;uint64_t distance=~uint64_t(0);
 for(int i=0;i<n;++i){
  if(!coordinate(v[i].x)||!coordinate(v[i].y)||freeSlots(v[i])<p.slots)continue;
  int64_t dx=int64_t(p.x)-v[i].x,dy=int64_t(p.y)-v[i].y;
  uint64_t d=uint64_t(dx*dx+dy*dy);
  if((d<distance||(d==distance&&(best<0||v[i].id<v[best].id)))&&compatible(p,v[i])){best=i;distance=d;}
 }return best;
}
// Completion, not entry into a function, permits suppressing duplicate work.
struct RetryCompletion {
 uint32_t match=0,revision=0,input=0,config=0;int frame=-1;bool valid=false;
 bool matches(uint32_t m,int f,uint32_t r,uint32_t i=0,uint32_t c=0)const{
  return valid&&match==m&&frame==f&&revision==r&&input==i&&config==c;
 }
 void finish(uint32_t m,int f,uint32_t r,bool complete,uint32_t i=0,uint32_t c=0){
  if(complete){match=m;frame=f;revision=r;input=i;config=c;valid=true;}
  else if(matches(m,f,r,i,c))valid=false;
 }
};
// Shared Enter ledger index: row identities only, never live admission facts.
// Maintain warm indexes after structural edits, including swap-erase followed by append.
template<int N> class EntryReservationRows {
public:
 struct Row{uint32_t target;int row;};
 struct Range{const Row* first;const Row* last;
  const Row* begin()const{return first;}const Row* end()const{return last;}
 };
private:
 Row rows_[N]{},actors_[N]{};
 int indexedCount_=-1,actorCount_=-1;
 static bool before(const Row&a,const Row&b){return a.target<b.target||(a.target==b.target&&a.row<b.row);}
 static void insertRow(Row* rows,int n,Row row){
  auto at=std::lower_bound(rows,rows+n,row,before);std::move_backward(at,rows+n,rows+n+1);*at=row;
 }
 static bool removeRow(Row* rows,int n,Row row){
  auto at=std::lower_bound(rows,rows+n,row,before);
  if(at==rows+n||at->target!=row.target||at->row!=row.row)return false;
  std::move(at+1,rows+n,at);return true;
 }
 static void appendIndex(Row* rows,int& indexed,int n,uint32_t key){
  if(indexed!=n){indexed=-1;return;}
  insertRow(rows,n,{key,n});++indexed;
 }
 static void eraseIndex(Row* rows,int& indexed,int n,int row,uint32_t key,uint32_t lastKey){
  if(indexed!=n||!removeRow(rows,n,{key,row})){indexed=-1;return;}
  if(row!=n-1){
   if(!removeRow(rows,n-1,{lastKey,n-1})){indexed=-1;return;}
   insertRow(rows,n-2,{lastKey,row});
  }
  --indexed;
 }
 template<class Entry,class Key> static Range find(Row* rows,int& indexed,const Entry* entries,int count,uint32_t key,Key entryKey){
  if(count<0||count>N)return {rows,rows};
  if(indexed!=count){
   for(int i=0;i<count;++i)rows[i]={entryKey(entries[i]),i};
   std::sort(rows,rows+count,before);
   indexed=count;
  }
  const auto first=std::lower_bound(rows,rows+count,key,[](const Row&a,uint32_t t){return a.target<t;});
  const auto last=std::upper_bound(first,rows+count,key,[](uint32_t t,const Row&a){return t<a.target;});
  return {first,last};
 }
public:
 void invalidate(){indexedCount_=actorCount_=-1;}
 // All structural production writes go through these adapters. Cold
 // indexes stay cold; warm indexes are updated without a full sort.
 template<class Entry> bool append(Entry* entries,int& count,const Entry& value){
  if(count<0||count>=N)return false;
  entries[count]=value;
  appendIndex(rows_,indexedCount_,count,value.target);
  appendIndex(actors_,actorCount_,count,value.id);
  ++count;return true;
 }
 template<class Entry> bool erase(Entry* entries,int& count,int row){
  if(count<0||count>N||row<0||row>=count)return false;
  eraseIndex(rows_,indexedCount_,count,row,entries[row].target,entries[count-1].target);
  eraseIndex(actors_,actorCount_,count,row,entries[row].id,entries[count-1].id);
  entries[row]=entries[--count];return true;
 }
 template<class Entry> void eraseActor(Entry* entries,int& count,uint32_t id){
  while(count>0){
   const auto found=actorRange(entries,count,id);
   if(found.first==found.last)return;
   if(!erase(entries,count,found.first->row))return;
  }
 }
 template<class Entry> Range range(const Entry* entries,int count,uint32_t target){
  return find(rows_,indexedCount_,entries,count,target,[](const Entry&e){return e.target;});
 }
 // Keep actor lookups separate and lazy: one crowded target must not make
 // each actor/target candidate scan all the other reservations at that target.
 template<class Entry> Range actorRange(const Entry* entries,int count,uint32_t id){
  return find(actors_,actorCount_,entries,count,id,[](const Entry&e){return e.id;});
 }
};
template<int N=MaxInfantry> struct Ledger {
 Reservation records[N]{};int count=0;uint32_t revision=0;
 struct TargetRow {uint32_t target;int row;};
 struct TargetRange {const TargetRow* first;const TargetRow* last;
  const TargetRow* begin()const{return first;}
  const TargetRow* end()const{return last;}
 };
 // Only row membership is cached. Preserve row order on swap erase.
 // Maintain a warm index incrementally; a cold index is built on demand.
 mutable TargetRow targetIndex[N]{},actorIndex[N]{};
 mutable bool targetIndexReady=false,actorIndexReady=false;
 static bool before(const TargetRow&a,const TargetRow&b){
  return a.target<b.target||(a.target==b.target&&a.row<b.row);
 }
 static TargetRange range(const TargetRow* index,int n,uint32_t key){
  const auto first=std::lower_bound(index,index+n,key,[](const TargetRow&a,uint32_t t){return a.target<t;});
  const auto last=std::upper_bound(first,index+n,key,[](uint32_t t,const TargetRow&a){return t<a.target;});
  return {first,last};
 }
 static void insertRow(TargetRow* index,int n,TargetRow row){
  auto at=std::lower_bound(index,index+n,row,before);
  std::move_backward(at,index+n,index+n+1);*at=row;
 }
 static bool removeRow(TargetRow* index,int n,TargetRow row){
  auto at=std::lower_bound(index,index+n,row,before);
  if(at==index+n||at->target!=row.target||at->row!=row.row)return false;
  std::move(at+1,index+n,at);return true;
 }
 static void eraseRow(TargetRow* index,bool& ready,int n,int row,uint32_t key,uint32_t lastKey){
  if(!ready)return;
  if(!removeRow(index,n,{key,row})){ready=false;return;}
  if(row!=n-1){
   if(!removeRow(index,n-1,{lastKey,n-1})){ready=false;return;}
   insertRow(index,n-2,{lastKey,row});
  }
 }
 TargetRange targetRows(uint32_t target)const{
  if(!targetIndexReady){
   for(int i=0;i<count;++i)targetIndex[i]={records[i].vehicleID,i};
   std::sort(targetIndex,targetIndex+count,before);targetIndexReady=true;
  }
  return range(targetIndex,count,target);
 }
 TargetRange actorRows(uint32_t id)const{
  if(!actorIndexReady){
   for(int i=0;i<count;++i)actorIndex[i]={records[i].id,i};
   std::sort(actorIndex,actorIndex+count,before);actorIndexReady=true;
  }
  return range(actorIndex,count,id);
 }
 void clear(){count=0;targetIndexReady=actorIndexReady=false;++revision;}
 bool contains(uint32_t id)const{const auto rows=actorRows(id);return rows.first!=rows.last;}
 // The business reservation (not an EventClass receipt or its 45-frame
 // lease) owns its passenger until boarding, replacement or cancellation.
 // A pickup also owns the carrier while any member of that cohort is live.
 // Non-pickup seats never take over an independently driven transport.
 template<class Version> bool ownsTask(uint32_t id,uint32_t object,Version version)const{
  if(!id||!object||!count)return false;
  for(const auto&row:actorRows(id)){
   const auto&r=records[row.row];
   if(r.object==object&&version(id)==r.manualToken&&
      (!r.pickup||version(r.vehicleID)==r.vehicleManual))return true;
  }
  for(const auto&row:targetRows(id)){
   const auto&r=records[row.row];
   if(r.pickup&&r.vehicle==object&&version(id)==r.vehicleManual&&version(r.id)==r.manualToken)return true;
  }
  return false;
 }
 bool add(const Reservation&r){
  if(count>=N||contains(r.id))return false;
  records[count]=r;
  if(targetIndexReady)insertRow(targetIndex,count,{r.vehicleID,count});
  if(actorIndexReady)insertRow(actorIndex,count,{r.id,count});
  ++count;++revision;return true;
 }
 void erase(int i){
  if(i<0||i>=count)return;
  eraseRow(targetIndex,targetIndexReady,count,i,records[i].vehicleID,records[count-1].vehicleID);
  eraseRow(actorIndex,actorIndexReady,count,i,records[i].id,records[count-1].id);
  records[i]=records[--count];++revision;
 }
};
// Both exact-frame and candidate-local capacity proofs use this reducer.
// A missing actor observation is UNKNOWN: keep its pending seat. Only a
// positive identity replacement, a visible native entry/boarding or a newer
// manual revision can remove the booking. Deduplicate the two ledgers by UID
// at this target; no global scan or per-query heap allocation is necessary.
template<size_t EntryLimit,class EntryRange,class Entries,class LoadRange,class Loads,class Token,class Resolve,class Represented,class Budget>
int pendingTargetSlots(uint32_t targetID,uint32_t target,uint32_t ignore,
 EntryRange entryRows,const Entries& entries,LoadRange loadRows,const Loads& loads,
 Token token,Resolve resolve,Represented represented,Budget withinBudget){
 std::array<uint32_t,EntryLimit> shared{};size_t sharedCount=0;
 int reserved=0,inspected=0;
 const auto add=[&](int slots){reserved=int(std::min<int64_t>(1024,int64_t(reserved)+slots));};
 for(const auto&row:entryRows){
  if((inspected++&15)==0&&!withinBudget())return -1;
  const auto&r=entries[row.row];
  if(r.target!=targetID||r.id==ignore||!r.id||r.slots<=0||token(r.id)!=r.token)continue;
  if(sharedCount>=shared.size())return -1;
  shared[sharedCount++]=r.id;
  if(!represented(resolve(r.id)))add(r.slots);
 }
 std::sort(shared.begin(),shared.begin()+sharedCount);
 for(const auto&row:loadRows){
  if((inspected++&15)==0&&!withinBudget())return -1;
  const auto&r=loads[row.row];
  if(r.id==ignore||!r.id||r.vehicleID!=targetID||r.vehicle!=target||r.slots<=0||
     token(r.id)!=r.manualToken||std::binary_search(shared.begin(),shared.begin()+sharedCount,r.id))continue;
  const uint32_t pointer=resolve(r.id);
  if((pointer&&pointer!=r.object)||represented(pointer))continue;
  add(r.slots);
 }
 return withinBudget()?reserved:-1;
}
inline bool capacityFits(int maximum,int used,int reserved,int slots,bool ownContact=false){
 return maximum>0&&maximum<=1024&&used>=0&&reserved>=0&&slots>0&&
  int64_t(used)-(ownContact&&used>0?1:0)+reserved+slots<=maximum;
}
} }
