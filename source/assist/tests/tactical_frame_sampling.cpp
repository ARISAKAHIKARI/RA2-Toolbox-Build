// Actual tactical collector functions are extracted by tactical_frame_sampling.py.
// Memory/native seams are synthetic; no original game or Windows is executed.
#include "protocol.h"
#include "command_sampling.h"
#include "unit_mode_policy.h"
#include "event_delivery.h"
#include "global_vehicle_scan_policy.h"
#include "object_index.h"
#include "external_planner.h"
#include "native_magnetron_policy.h"
#include "autoload.h"
#include "ore_queue.h"
#include "native_orders.h"
#include "combat_scan_cadence.h"
#include "unload_followup_state.h"
#include "repair_delivery.h"
#include "unit_task_arbiter.h"
#include "execution_proof.h"
#include "local_pointer_membership.h"
#include "../../shared/source/world_frame.h"
#include "../../shared/source/world_frame_capture.h"
#include "../../shared/source/world_frame_command_index.h"
#include "../../shared/source/runtime_fault.h"
#include "../../external_reader/source/cooperative_reader.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <map>
#include <unordered_map>
#include <set>
#include <memory>
#include <string>
#include <vector>
using namespace assist;
using DWORD=uint32_t;
static Shared*sh;static Snapshot snap;static uint32_t match=1,lastHouse=0x20000;
static unitmodes::Overrides unitASWOverrides,unitStanceOverrides,unitDolphinOverrides;
namespace dolphinorders {static bool ownsAutoIntent(uint32_t,uint32_t){return false;}}
static globalvehicle::Cursor panelStanceScan;
static bool fault=false,externalInputFrame=true;static DWORD clockNow=1000;
static uint64_t readRequests=0;
static unsigned leaseChecks=0;static bool leaseAllowed=true;
static unsigned nativeCalls=0,hostNotifies=0,submissions=0,liveReads=0,liveRosterReads=0,missingLiveReads=0;
static unsigned liveTechnoItemReads=0;
static unsigned liveMapHeaderReads=0;
static bool denyLivePage=false;static uint32_t missingPage=0,nextAddress=0x100000;static int enterResult=3;
static std::vector<uint8_t> memory(0xC00000);
static std::function<void()> nativeMutation;
static std::map<uint32_t,int> airOverride;
static std::set<uint64_t> forbiddenEnter;
static std::vector<std::pair<uint32_t,uint32_t>> assignments;
static std::vector<std::pair<uint32_t,uint32_t>> pickupMoves,boardingOrders;
static bool usePickupSubmit=false,moveBlocked=false;
static std::vector<uint32_t> undeployOrders;static bool undeploySeatReady=true;
static constexpr uint32_t DeployMethod=0x522000;
static constexpr uint32_t PickupWalkMethod=0x601000,PickupMapCells=0x400000;
static worldframe::Snapshot worldFrame;
static worldframe::Snapshot worldFrameCandidate;
static bool worldFrameCandidateAvailable=false;
static const worldframe::Snapshot*sampleWorldSource=nullptr;
static uint32_t sampleScopeTick=0;
static bool observationalFrameReady(){
 return worldFrameCandidateAvailable&&worldFrameCandidate.sealed()&&
        worldFrameCandidate.key.match==match&&worldFrameCandidate.key.frame<=snap.frame;
}
static uint32_t GetTickCount(){return clockNow;}
// This fixture seals raw synthetic bytes, then builds the same worker-owned
// CommandRoster used by production before exposing the immutable index.
static worldframe::CaptureScratch worldFrameCaptureScratch;
static bool worldFrameReady=false,sampleReadComplete=true;
static unsigned sampleReadDepth=0;
static std::array<uint64_t,8192> runtimeDemandBits{};
static std::vector<uint32_t> runtimeWorldDemands;
static bool runtimeDemandOverflow=false,runtimeDemandBufferPrepared=false;
static uint32_t runtimeDemandRevision=1;
struct CommandWorkerFixture {bool active=true;bool enabled()const{return active;}};static CommandWorkerFixture worldFrameCommandWorker;
static worldframe::CommandRoster worldFrameCommandRoster;
// The fixture models the canonical worker as already completed for each
// sealed synthetic frame. Observation-only candidates remain a separate type
// and are never treated as current command authority.
static worldframe::CommandRoster worldFrameCandidateRoster;
static uint32_t worldFrameCandidateVersion=0;
static bool candidateReadyForCooperative=false;
static bool candidateRosterReady(){return candidateReadyForCooperative;}
static bool candidateEntryCohortReady(){return candidateRosterReady()&&worldFrameCandidateRoster.count>0&&worldFrameCandidateRoster.count<=64;}
static bool verifyCandidateID(uint32_t id,uint32_t pointer){
 if(sampleReadDepth)return worldFrameCandidateRoster.objects->byId(id)==pointer;
 uint32_t liveID=0;std::memcpy(&liveID,memory.data()+pointer+0x10,4);return liveID==id;
}
static bool verifyCandidatePointer(uint32_t pointer){
 uint32_t id=0;
 if(sampleReadDepth)return worldFrameCandidateRoster.objects->contains(pointer);
 std::memcpy(&id,memory.data()+pointer+0x10,4);return worldFrameCandidateRoster.objects->byId(id)==pointer;
}
static bool commandRosterReady();
#include "sample_scope_production.h"
static bool liveRead(uint32_t at,void*out,size_t n){
 ++liveReads;if(at==0x87F7E8+316||at==0x87F7E8+320)++liveMapHeaderReads;
 if(at==0xA8EC78||(at>=0x800000&&at<0x810000))++liveRosterReads;
 if(at>=0x800000&&at<0x810000)++liveTechnoItemReads;
 if(missingPage&&at<missingPage+4096&&uint64_t(at)+n>missingPage){++missingLiveReads;if(denyLivePage)return false;}
 if(at<0x10000||uint64_t(at)+n>memory.size())return false;
 std::memcpy(out,memory.data()+at,n);return true;
}
static bool readLiveWorld(uint32_t at,void*out,size_t n){return liveRead(at,out,n);}
static bool read(uint32_t at,void*out,size_t n){++readRequests;return sampleReadDepth?readWorldSample(at,out,n):liveRead(at,out,n);}
static bool readNativeFields(uint32_t at,void*out,size_t n){return read(at,out,n);}
template<class T>static T get(uint32_t at){T value{};read(at,&value,sizeof value);return value;}
template<class T>static void set(uint32_t at,T value){assert(uint64_t(at)+sizeof value<=memory.size());std::memcpy(memory.data()+at,&value,sizeof value);}
static uint32_t alloc(){const uint32_t out=nextAddress;nextAddress+=0x2000;assert(nextAddress<0x400000);return out;}
struct Vec {uint32_t vt,items;int capacity;uint32_t flags;int count,step;};
static Vec vec(uint32_t at,int limit=16384){Vec v{};if(!read(at,&v,sizeof v)||v.count<0||v.count>limit||v.count>v.capacity||v.items<0x10000)return {};return v;}
static uint32_t item(Vec v,int n){return n>=0&&n<v.count?get<uint32_t>(v.items+uint32_t(n)*4):0;}
static ObjectIndexView worldObjects;static ManualVersions manualVersions;
static NativeRosterDirectory nativeRosterDirectory;
static loading::ObservationTypeValues<int> nativeBoardingCapacities;
static loading::ObservationTypeValues<double> nativePassengerSizes,nativePassengerLimits;
static int kind(uint32_t p){const uint32_t vt=get<uint32_t>(p);return vt==0x7F5C70?2:vt==0x7EB058?1:vt==0x7E3EBC?3:vt==0x7E22A4?0:-1;}
static uint32_t typeOf(uint32_t p,int k){return k>=0?get<uint32_t>(p+(k==3?0x520:k==1?0x6C0:0x6C4)):0;}
// Techno views use the real Runtime adapter. Passenger-only tests use their
// own fixtures with an independent InfantryClass array.
#include "native_roster_production.h"
#define ASSIST_NATIVE_ROSTER_VIEW_AVAILABLE
static NativePassengerView nativePassengerView(const Vec&,bool=false){return {};}
#include "tactical_frame_read.h"
static bool live(uint32_t p){return p>=0x10000&&get<int>(p+0x6C)>0&&get<bool>(p+0x74)&&!get<bool>(p+0x81)&&get<bool>(p+0x90);}
static bool own(uint32_t p,uint32_t h){return live(p)&&get<uint32_t>(p+0x21C)==h;}
static executionproof::LocalPair localExecutionPair;
static bool localRosterProves(uint32_t p){
 static localmembership::Pointers members;
 return members.capture(readLiveWorld,snap.frame)&&members.contains(p);
}
static uint32_t worldByID(uint32_t id){uint32_t p=localExecutionPair.active()&&!sampleReadDepth&&!commandRosterReady()?localExecutionPair.pointer(id):worldObjects.byId(id),actual=0;return p&&read(p+0x10,&actual,4)&&actual==id?p:0;}
static uint32_t rawObjectID(uint32_t p){uint32_t id=0;return worldObjects.contains(p)&&read(p+0x10,&id,4)?id:0;}
static int unitStanceMode(uint32_t p){return unitStanceOverrides.mode({p,rawObjectID(p)},lastHouse,match);}
static bool nativeEnemy(uint32_t p,uint32_t h){
 if(!live(p)||kind(p)<0)return false;uint32_t owner=get<uint32_t>(p+0x21C);if(owner<0x10000||owner==h)return false;
 uint32_t country=get<uint32_t>(owner+0x34);if(country<0x10000||get<bool>(country+0x1A6))return false;
 int idx=get<int>(owner+0x30);return idx>=0&&idx<32&&!(get<uint32_t>(h+0x5788)&(1u<<idx));
}
static bool unloadBuildingCandidate(uint32_t p,uint32_t h,bool){return nativeEnemy(p,h);}
static uint32_t readMapCell(int x,int y){if(x<=0||y<=0||x>=512||y>=512)return 0;const int index=y*512+x,count=get<int>(0x87F7E8+320);uint32_t cells=get<uint32_t>(0x87F7E8+316);return cells>=0x10000&&count>index&&count<=512*512?get<uint32_t>(cells+uint32_t(index)*4):0;}
static bool sameid(const char*a,const char*b){for(int i=0;i<24;++i){if(a[i]!=b[i])return false;if(!a[i])return true;}return true;}
static featuretypes::Config featureConfig{};
static bool refreshFeatureTypes(){return true;}static long featureConfigRevision=0;
static bool featureTypeAllowed(featuretypes::Feature,uint32_t type){return type>=0x10000;}
static bool featureObjectAllowed(featuretypes::Feature f,uint32_t p){return p&&featureTypeAllowed(f,typeOf(p,kind(p)));}
static bool stickyOwns(uint32_t){return false;}static bool formationOwns(uint32_t){return false;}static bool burstOwns(uint32_t){return false;}
static bool minerDefensePending(){return false;}static bool minerDefenseMiner(uint32_t);static bool minerDefenseType(uint32_t,int){return false;}static bool minerDefenseOwns(uint32_t){return false;}static bool minerDefenseThreat(uint32_t,uint32_t,bool){return false;}
static bool antiTheftBuilding(uint32_t,bool=false){return false;}static bool antiTheftThreat(uint32_t,uint32_t){return false;}
struct NativeOrder {
 uint32_t id=0,cell=0,token=0,mode=0;bool global=false;uint32_t p=0;
 uint32_t nearest=0,target=0;int gx=0,gy=0;nativeorders::Progress progress;bool attacking=false;
 bool panelAttack=false,panelStarted=false,panelSuspended=false;int stance=unitmodes::Mixed;targetselection::ScanCadence emptyScan{};
 bool enhancedAcquisition=false;uint32_t manualFirstPointer=0,manualFirstID=0;int manualFirstFrame=-1;targetselection::ActiveScanCadence activeScan{};bool implicitStance=false;uint32_t implicitAt=0;nativeorders::AreaAnchor area{};
};
static NativeOrder nativeOrders[128];static int nativeCount=0;
static ObjectIndex advancedObjects,globalMagnetronPauseIndex;
static void clearPanelMagnetronPause(uint32_t){globalMagnetronPauseIndex.clear();}
static int globalMagnetronPauseOverflow=-1;
static int orderIndex(uint32_t p){for(int n=0;n<nativeCount;++n)if(nativeOrders[n].p==p)return n;return -1;}
static bool effectiveGlobalMagnetron(uint32_t){return sh->magnetronGlobal!=0;}
static int unitMagnetronMode(uint32_t){return unitmodes::Mixed;}
static void magnetronTrace(uint32_t,uint8_t,unsigned=0,uint32_t=0){}
static bool nativeMagnetronPendingFor(uint32_t){return false;}
static bool nativeRetainedAttackMove(uint32_t p){return get<int>(p+0x5C4)==29;}
static int dodgeCount=0,missileHoldCount=0,dodgeCancelled=0,dodgeObserved=0;
static taskarbiter::LeaseArbiter<64> actorLeaseArbiter;
static oreconfig::Config oreConfig{};static long oreConfigRevision=0;
static bool refreshOreConfig(){return true;}
static DWORD sampleClock(Shared*){return clockNow;}
static void MemoryBarrier(){}
template<class T>static void InterlockedIncrement(volatile T*p){assert(!sampleReadDepth);++*p;}
static void notifyHost(){assert(!sampleReadDepth);++hostNotifies;}
static void nativeBoundary(){assert(!sampleReadDepth);nativeRosterDirectory.invalidateObservation();++nativeCalls;if(nativeMutation){auto mutation=std::move(nativeMutation);nativeMutation={};mutation();}}
template<class R,class...Args>static R call(uint32_t address,uint32_t,Args...){nativeBoundary();return R(address!=PickupWalkMethod);}
static bool nativeExecutableRange(uint32_t address,unsigned){return address==PickupWalkMethod||address==0x578460||address==0x5F5F00||address==DeployMethod;}
// This fixture has no per-unit mode overrides. Preserve its global settings
// and the real production collector, including the native-call boundary.
static uint32_t modeFlags(){return sh->flags;}
static bool modeDropDemand(){return sh->magnetronDrop!=0;}
static bool effectiveMagnetronDrop(uint32_t){return modeDropDemand();}
static bool nativeDependencyReady(uint32_t address){assert(!sampleReadDepth);return address==0x578080;}
static bool rawMagnetronDrop(uint32_t p,uint32_t q,uint32_t){nativeBoundary();return p&&q;}
namespace gameentry {enum class Client{Assist};static bool active(Client){++leaseChecks;return leaseAllowed;}}
static runtimefault::Context faultContext;
struct FaultPhase {runtimefault::Context previous=faultContext;FaultPhase(unsigned phase,unsigned source=0,unsigned target=0){faultContext={phase,source,target};}~FaultPhase(){faultContext=previous;}};
static uint32_t failedEnterActor=0;
extern "C" int GuardedEnterAction(unsigned,unsigned p,unsigned target,unsigned*out){
 if(!leaseAllowed)std::abort();nativeBoundary();
 if(failedEnterActor&&get<uint32_t>(p+0x10)==failedEnterActor)return 0;
 const uint64_t key=(uint64_t(get<uint32_t>(p+0x10))<<32)|get<uint32_t>(target+0x10);
 *out=live(p)&&live(target)&&!forbiddenEnter.count(key)?unsigned(enterResult):0;return 1;
}
extern "C" int GuardedObjectAir(unsigned p,int*out){nativeBoundary();auto found=airOverride.find(p);*out=found==airOverride.end()?(kind(p)==0||get<bool>(p+0x134)):found->second;return 1;}
extern "C" int GuardedCombatWeapon(unsigned p,unsigned q,unsigned*weapon,int*slot,int*close,int*air){nativeBoundary();*weapon=get<uint32_t>(typeOf(p,kind(p))+0x898);*slot=0;*close=1;auto found=airOverride.find(q);*air=found==airOverride.end()?(kind(q)==0||get<bool>(q+0x134)):found->second;return *weapon?1:0;}
static bool interfacesReady=true;
static unsigned loadingFinished=0,loadingBoarded=0,loadingResends=0;
static bool loadInterfaces(){assert(!sampleReadDepth);return interfacesReady;}
enum class EventLane {Boarding};
static int recurringBudget(EventLane){return 4;}
static bool outgoingRoom(){return true;}
static bool simulationReady(){return snap.commandStatus==1;}
static std::vector<int> stanceMissions;
static bool nativeMission(uint32_t house,uint32_t id,int mission,uint32_t target,uint32_t destination,
                          int destTag,uint32_t nearest,int nearestTag,taskarbiter::Owner owner){
 assert(!sampleReadDepth&&house==lastHouse&&worldByID(id)&&!target&&!destination&&!destTag&&!nearest&&!nearestTag&&owner==taskarbiter::Owner::Generic);
 stanceMissions.push_back(mission);return true;
}
static int planningRoom(int){return 64;}
static bool nativeReady(){return true;}
static int cooperativeSubmitted=0;
static uint32_t cooperativeUnreadable=0;
static int admitCooperative(const cooperative::Assignment&o,int,uint32_t house,int,DWORD now,const executionproof::Ticket*proof,bool=false){
 assert(!sampleReadDepth&&proof&&proof->actor.id==o.id&&proof->target.id==o.target);
 if(o.id==cooperativeUnreadable)return -2;
 const auto result=executionproof::verify(*proof,{match,house,now},
   [](uint32_t id){return worldByID(id);},
   [](uint32_t id){return manualVersions.get(id);},
   [](uint32_t p,uint32_t h){return get<uint32_t>(p+0x21C)==h;});
 if(result!=executionproof::Failure::None)return -1;
 ++cooperativeSubmitted;return 1;
}
static int loadingSubmitResult=1;
static bool loadingCandidatePath=false,candidateCapacityReady=false;
static uint32_t onlyCandidateActor=0;
static unsigned candidateCapacityChecks=0;
static bool candidateLoadAdmission(uint32_t,uint32_t,uint32_t id,uint32_t,int){
 assert(!sampleReadDepth);++candidateCapacityChecks;
 return candidateCapacityReady&&(!onlyCandidateActor||onlyCandidateActor==id);
}
static bool loadingSeatCurrent(uint32_t,uint32_t,uint32_t,uint32_t,int){return undeploySeatReady;}
static bool enterEvent(uint32_t,uint32_t id,uint32_t carrier,const executionproof::Ticket&,uint32_t*ticket){
 ++loadingResends;if(ticket)*ticket=1234;if(usePickupSubmit)boardingOrders.emplace_back(id,carrier);return true;
}
static bool submitProvenMission(uint32_t house,uint32_t id,int mission,uint32_t target,uint32_t cell,int tag,
 taskarbiter::Owner owner,const executionproof::Ticket&proof,uint32_t*ticket=nullptr){
 assert(!sampleReadDepth&&(mission==2||mission==16)&&!target&&tag==(mission==2?11:0)&&owner==taskarbiter::Owner::AutoLoad);
 assert(executionproof::verify(proof,{match,house,clockNow},worldByID,
   [](uint32_t uid){return manualVersions.get(uid);},own)==executionproof::Failure::None);
 if(moveBlocked)return false;
 if(mission==16){undeployOrders.push_back(id);if(ticket)*ticket=5678;return true;}
 pickupMoves.emplace_back(id,cell);return true;
}
static void cancelUnloadPassenger(uint32_t){}
static void tracePickup(const loading::Reservation&,loading::PickupTrace,uint32_t,unsigned=0){}
static loading::Ledger<> loadLedger;
// This fixture intentionally isolates AutoLoad sampling; cooperative pending
// capacity is exercised separately against source-extracted production code.
static bool cooperativePendingActor(uint32_t){return false;}
static void cooperativePendingSlotsBatch(const loading::Vehicle*,int count,int*out){std::fill_n(out,count,0);}
static void sharedPendingEntrySlotsBatch(const loading::Vehicle*vehicles,int count,int*out){
 for(int j=0;j<count;++j){out[j]=0;
  for(const auto&row:loadLedger.targetRows(vehicles[j].id)){
   const auto&r=loadLedger.records[row.row];
   if(r.vehicle!=vehicles[j].object||manualVersions.get(r.id)!=r.manualToken)continue;
   const uint32_t p=worldByID(r.id);
   if((p&&p!=r.object)||(p&&get<uint32_t>(p+0x11C)==r.vehicle))continue;
   out[j]+=r.slots;
  }
 }
}
static void cooperativePendingActors(std::unordered_set<uint32_t>&){}
static repairdelivery::Pending<> pendingRepairs;
static repairdelivery::Source repairOrders[8192];static uint32_t repairTaskSeen;static int repairCount,repairAt,repairCursor;
static bool repairCalculationPending;static DWORD repairCalculationStarted;
static void finishLoadingReservation(const loading::Reservation&,uint32_t,int,bool boarded){assert(!sampleReadDepth);++loadingFinished;if(boarded)++loadingBoarded;}
static int submitLoadingForPickup(uint32_t,const loading::Infantry*,int,const loading::Vehicle*,int,const int*,const uint32_t*,bool);
static int submitLoading(uint32_t house,const loading::Infantry*soldiers,int ns,const loading::Vehicle*vehicles,int nv,const int*assignment,const uint32_t*tokens,bool candidateOnly=false){
 if(usePickupSubmit)return submitLoadingForPickup(house,soldiers,ns,vehicles,nv,assignment,tokens,candidateOnly);
 loadingCandidatePath=candidateOnly;
 if(loadingSubmitResult==-30)return -30;
 assert(!sampleReadDepth);++submissions;assignments.clear();
 for(int n=0;n<ns;++n){const int target=assignment[n];if(target>=0&&target<nv&&worldByID(soldiers[n].id)==soldiers[n].object&&manualVersions.get(soldiers[n].id)==tokens[n])assignments.emplace_back(soldiers[n].id,vehicles[target].id);}
 return 1;
}
static int indexedFrame=-1,indexedCount=-1,globalVehicleCandidateCount=0;
static uint32_t indexedItems=0,indexedVehicleHouse=0,globalVehicleCandidates[16384]{};static bool indexedGlobalVehicles=false;
static bool commandRosterReady(){
 if(runtimeDirectActions)return indexedFrame==snap.frame&&indexedCount>=0&&indexedVehicleHouse==lastHouse&&indexedGlobalVehicles==bool(sh&&sh->magnetronGlobal);
 return worldFrameReady&&worldFrameCommandWorker.enabled()&&
        worldFrameCommandRoster.current(worldFrame.key)&&
        worldFrame.key.match==match&&worldFrame.key.frame==snap.frame&&
        worldFrame.key.house==lastHouse&&
        worldFrameCommandRoster.global==bool(sh&&sh->magnetronGlobal);
}
static void minerDefenseReindexManual(ManualVersions&){}
static commandsampling::SelectionReceipt selectionReceipt;
static bool enhancementChangedCatalogue=false;
#include "tactical_frame_production.h"
static void cancelDodge(uint32_t id){for(int i=0;i<dodgeCount;++i)if(dodgeJobs[i].id==id){dodgeJobs[i]=dodgeJobs[--dodgeCount];++dodgeCancelled;return;}}
static void recordReceipt(const gateway::Receipt&){++dodgeObserved;}
#include "fixtures/tactical_frame/missile_edge_pre1513.h"
static compute::FrameHistory<compute::LoadInput>legacyLoadFrames;
static DWORD loadCalculationStarted; // Used only by the frozen pre-migration controls.
static bool captureLoadSelection(const compute::LoadInput*legacy){assert(!legacy);return captureLoadSelection();}
static bool collectLoadFacts(uint32_t house,int frame){return collectLoadFacts(house,frame,false);}
#define loadFrames legacyLoadFrames
#include "fixtures/tactical_frame/autoload_before.h"
#include "fixtures/tactical_frame/autoload_pre1513.h"
#undef loadFrames
static int harvestEvents=0;static planner::Order harvestLast{};
static int admitPlannerOrder(const planner::Order&o,uint32_t house){assert(!sampleReadDepth);if(!oreHarvestOrderValid(o,house))return -1;++harvestEvents;harvestLast=o;return 1;}
static void check(bool value,const char*why){if(!value){std::fprintf(stderr,"FAIL %s\n",why);std::exit(1);}}
static void vectorAt(uint32_t at,uint32_t items,const std::vector<uint32_t>&list){Vec value{0,items,int(list.size()),0,int(list.size()),0};std::memcpy(memory.data()+at,&value,sizeof value);if(!list.empty())std::memcpy(memory.data()+items,list.data(),list.size()*4);}
static uint32_t makeType(){uint32_t type=alloc();set<bool>(type+0x231,true);set<bool>(type+0xD3A,true);set<bool>(type+0xD38,true);set<int>(type+0x684,-1);set<uint32_t>(type+0x10,type/0x2000);return type;}
static uint32_t object(uint32_t type,int k,uint32_t id,uint32_t owner=0x20000,int x=1000,int y=1000){
 const uint32_t tables[]={0x7E22A4,0x7EB058,0x7F5C70,0x7E3EBC};uint32_t p=alloc();set<uint32_t>(p,tables[k]);set<uint32_t>(p+0x10,id);set<uint32_t>(p+(k==3?0x520:k==1?0x6C0:0x6C4),type);
 set<uint32_t>(p+0x21C,owner);set<int>(p+0x6C,100);set<bool>(p+0x74,true);set<bool>(p+0x90,true);set<int>(p+0x9C,x);set<int>(p+0xA0,y);set<int>(p+0xAC,5);set<int>(p+0xB4,-1);set<int>(p+0x2FC,20);set<uint32_t>(tables[k]+0x74,0x600000);worldObjects.add(p,id);return p;
}
static uint32_t makeWeapon(uint32_t type,bool air=true,bool ground=true){uint32_t w=alloc(),projectile=alloc(),warhead=alloc();set<uint32_t>(type+0x898,w);set<int>(w+0xB4,4096);set<int>(w+0xA4,40);set<uint32_t>(w+0xA0,projectile);set<uint32_t>(w+0xAC,warhead);set<bool>(projectile+0x2A4,air);set<bool>(projectile+0x2A5,ground);for(int n=0;n<11;++n)set<double>(warhead+0xA0+n*8,1.);return w;}
static void seal(uint32_t omit=0,bool knownFailure=false){
 check(!sampleReadDepth,"scope leaked into next capture");worldFrameReady=false;
 worldObjects.unbind();worldObjects.clear();worldFrameCommandRoster.invalidate();
 indexedFrame=indexedCount=-1;indexedItems=0;globalVehicleCandidateCount=0;
 indexedGlobalVehicles=false;indexedVehicleHouse=0;
 worldframe::Key key{};key.match=match;key.frame=snap.frame;key.house=lastHouse;key.tick=clockNow;worldFrame.reset(key);
 runtimeWorldDemands.clear();runtimeDemandBits.fill(0);missingPage=omit&~4095u;
 for(uint32_t page=0x10000;page<memory.size();page+=4096){if(page==missingPage&&!knownFailure)continue;
  auto acquire=[&](uint32_t at,void*out,size_t n){if(missingPage&&at<missingPage+4096&&uint64_t(at)+n>missingPage)return false;return liveRead(at,out,n);};
  worldFrame.prefetch(acquire,page,4096);
 }
 check(worldFrame.seal(),"seal failed");
 worldFrameReady=worldFrameCommandRoster.build(worldFrame,bool(sh&&sh->magnetronGlobal),worldFrameCaptureScratch.list);
 if(worldFrameReady)check(refreshWorldIndex(snap.frame),"worker roster failed to bind");
 liveReads=liveRosterReads=missingLiveReads=0;
}
static void advance(uint32_t omit=0,bool failure=false){++snap.frame;clockNow+=16;set<int>(0xA8ED84,snap.frame);seal(omit,failure);}
static void reset(){
 check(!sampleReadDepth,"scope leaked between tests");memory.assign(memory.size(),0);::new(static_cast<void*>(sh)) Shared{};std::memset(&snap,0,sizeof snap);
 unitStanceOverrides.clear();unitDolphinOverrides.clear();panelStanceScan.reset();stanceMissions.clear();advancedObjects.clear();globalMagnetronPauseIndex.clear();
 nativeRosterDirectory.invalidate();worldFrameCommandWorker.active=true;liveTechnoItemReads=0;
 leaseChecks=0;leaseAllowed=true;worldObjects.unbind();worldObjects.clear();worldFrameCommandRoster.invalidate();worldFrameCandidateRoster.invalidate();worldFrameCandidateAvailable=false;indexedFrame=indexedCount=-1;indexedItems=0;globalVehicleCandidateCount=0;indexedGlobalVehicles=false;indexedVehicleHouse=0;manualVersions.clear();actorLeaseArbiter.clear();loadLedger.clear();nextAddress=0x100000;lastHouse=0x20000;++match;clockNow=1000;snap.status=snap.commandStatus=1;snap.frame=100;snap.session=3;snap.match=match;
 worldFrameReady=false;worldFrameCaptureScratch.reset();nativeCalls=hostNotifies=submissions=liveReads=liveRosterReads=0;missingPage=missingLiveReads=0;denyLivePage=false;nativeMutation={};airOverride.clear();forbiddenEnter.clear();assignments.clear();enterResult=3;nativeCount=dodgeCount=missileHoldCount=0;oreConfig={};oreConfigRevision=0;fault=false;
 loadCalculationPending=loadCaptureWaiting=loadVehicleOnly=false;loadPickupOptions=0;candidateReadyForCooperative=false;
 loadSelectionCount=loadFactCount=loadPickupCount=0;loadFrames.clear();loadTaskSeen=0;
 usePickupSubmit=moveBlocked=false;failedEnterActor=0;pickupMoves.clear();boardingOrders.clear();undeployOrders.clear();undeploySeatReady=true;
 missileSendCount=missileManualCount=missileMotionCursor=missileSourceCursor=missileTargetCursor=missileManagedCursor=0;for(auto&m:missileMotion)m={};
 dodgeThreatCount=dodgeCursor=dodgeJobCursor=0;unloadSampleTargetFrame=-1;unloadSampleTargetCount=0;planningFrame=-1;planningWorld.count=planningWorld.intentCount=0;planningSerial=inputSerial=0;std::memset(weaponCache,0,sizeof weaponCache);oreHarvestReset();harvestEvents=0;
 repairFrames.clear();pendingRepairs.clear();repairCount=repairAt=repairCursor=0;repairTaskSeen=repairCalculationStarted=0;repairCalculationPending=false;
 minerDefenseLinkedRefinery.clear();minerDefenseRefineryCount=0;minerDefenseRefineryIncomplete=false;
 set<uint32_t>(0xA83D4C,lastHouse);set<uint32_t>(lastHouse+0x10,101);set<uint32_t>(lastHouse+0x34,0x40000);set<int>(lastHouse+0x30,0);set<int>(0x30000+0x30,1);set<uint32_t>(0x30000+0x34,0x50000);
 set<uint32_t>(0xA8B230,0x60000);set<int>(0xA8B238,3);set<int>(0xA8ED84,100);set<uint8_t>(0xA8E9A0,1);set<double>(0xB0CD48,0.0866025403784);
 set<uint32_t>(0x87F924,0x400000);set<int>(0x87F928,512*512);const int bounds[]={100,100,0,0,100,100};std::memcpy(memory.data()+0x87F7E8+0xF4,bounds,sizeof bounds);
 vectorAt(0xA8EC78,0x800000,{});vectorAt(0xA8ED40,0x810000,{});vectorAt(0xA8ECB8,0x820000,{});vectorAt(0x8B4108,0x830000,{});vectorAt(0xA8EB40,0x840000,{});vectorAt(0xA83CE0,0x850000,{});
}
static void testCooperative(){
 // Exercise the legacy Host observation-only path explicitly; product policy fixes all action planners in Runtime.
 reset();sh->computeApplied=0;const uint32_t tt=makeType(),bt=makeType();set<double>(tt+0x380,3.);set<bool>(tt+0xD2E,true);set<bool>(bt+0x16AB,true);std::memcpy(memory.data()+bt+0x24,"TEST",5);
 uint32_t p=object(tt,2,7,lastHouse,25600,25600),target=object(bt,3,8,lastHouse,25600,25600);vectorAt(0xA8EC78,0x800000,{p,target});seal();
 cooperative::Request request{};request.serial=1;request.match=match;request.pointerRequest=1;sh->pointer.request=sh->pointer.ack=1;request.target=8;request.type=bt;request.mode=cooperative::Enter;request.count=1;request.sources[0]={7,0};request.cameraX=-320;request.cameraY=2700;request.viewWidth=640;request.viewHeight=480;
 compute::QuotaConfig quotas{};quotas.count=1;std::memcpy(quotas.entries[0].id,"TEST",5);quotas.entries[0].quota.first=7;
 cooperative::Input input;check(collectCooperativeInput(request,quotas,input)&&input.units.size()==1&&input.targets.size()==1,"cooperative complete capture");
 set<int>(p+0x6C,0);std::memcpy(memory.data()+bt+0x24,"LIVE",5);check(collectCooperativeInput(request,quotas,input)&&input.units.size()==1&&input.targets[0].quota.first==7,"cooperative shares frozen objects and quota type bytes");check(liveReads==0,"cooperative pure converter made a live read");
 set<int>(p+0x6C,100);advance(bt);check(!collectCooperativeInput(request,quotas,input)&&input.units.size()==1&&input.targets[0].quota.first==7,"cooperative missing page must preserve input");check(!missingLiveReads,"cooperative missing page fell back live");
 std::memcpy(memory.data()+bt+0x24,"TEST",5);seal();
 request.tick=clockNow;sh->cooperativeRequest=request;sh->quotaConfig=quotas;
 worldFrameCandidate.swap(worldFrame);worldFrameCandidateRoster.swap(worldFrameCommandRoster);worldFrameCandidateAvailable=true;worldFrameReady=false;
 ++snap.frame;clockNow+=16;set<int>(0xA8ED84,snap.frame);
 captureCooperativeFrame(clockNow,false);
 auto&frame=sh->cooperativeInputFrame;
 check(frame.request.serial==request.serial&&frame.frame==snap.frame-1&&frame.tick==request.tick,
       "cooperative candidate lost its source age during publication");
 sh->cooperativeFrameWanted=request.serial;
 const auto readsAfterPublication=readRequests;
 for(int i=0;i<12;++i){
  ++snap.frame;++clockNow;set<int>(0xA8ED84,snap.frame);
  captureCooperativeFrame(clockNow,false);
 }
 check(readRequests==readsAfterPublication&&frame.frame==snap.frame-13&&frame.tick==request.tick,
       "unsampled game frames rebuilt or retimestamped the cooperative graph");
 sh->quotaConfig.entries[0].quota.first=9;sh->quotaConfigSeq+=2;
 captureCooperativeFrame(clockNow,false);
 check(frame.targets[0].quota.first==9&&frame.tick==request.tick,
       "revised quota did not update the graph from the same sealed observation");
 ++snap.frame;++clockNow;set<int>(0xA8ED84,snap.frame);seal();
 const int secondSample=snap.frame;const DWORD secondTick=clockNow;
 worldFrameCandidate.swap(worldFrame);worldFrameCandidateRoster.swap(worldFrameCommandRoster);worldFrameReady=false;
 snap.frame+=9;clockNow+=10;set<int>(0xA8ED84,snap.frame);
 captureCooperativeFrame(clockNow,false);
 check(frame.frame==secondSample&&frame.tick==secondTick,
       "a newer delayed observation could not advance cooperative input");
 seal();
 captureCooperativeFrame(clockNow,true);
 check(frame.frame==snap.frame&&frame.tick==clockNow,
       "same-frame strict capture could not replace the pending cooperative observation");
 cooperative::CapturedIdentities identities;
 check(collectCooperativeInput(request,quotas,input,nullptr,&identities)&&
       identities.house==lastHouse&&identities.actors.front().pointer==p&&identities.targets.front().pointer==target,
       "capture identities did not come from the same sealed graph as the assignments");
 std::puts("PASS cooperative sealed fields, quota bytes and missing-frame retention");
}
static void testDelayedAircraftPlan(){
 reset();sh->computeApplied=0;cooperativeCaptures={};cooperativePlanSeen=cooperativeAt=0;cooperativeCandidateAt=0;cooperativeSubmitted=0;
 snap.session=0;set<int>(0xA8B238,snap.session);
 uint32_t type=makeType(),target=object(type,2,30,0x30000);
 cooperative::CapturedIdentities identities;
 identities.stamp={1,match,clockNow,snap.frame};identities.house=lastHouse;identities.mode=cooperative::AirDamage;
 identities.targets.push_back({30,target});
 for(uint32_t id=16;id>=10;--id){uint32_t p=object(type,0,id);identities.actors.push_back({id,p,0});}
 cooperativeCaptures.keep(std::move(identities));
 sh->flags=AircraftSpread;sh->cooperativeRequest.serial=1;sh->cooperativeRequest.match=match;sh->cooperativeRequest.tick=clockNow;
 sh->cooperativeRequest.mode=sh->cooperativeMode=cooperative::AirDamage;
 sh->cooperativeSerial=1;sh->cooperativeMatch=match;sh->cooperativeFrame=snap.frame;sh->cooperativeTick=clockNow;
 sh->cooperativeCount=7;for(int i=0;i<7;++i)sh->cooperativeOrders[i]={uint32_t(10+i),0,30,type,20};
 sh->cooperativePlan=1;candidateReadyForCooperative=true;
 snap.frame+=24;clockNow+=30;set<int>(0xA8ED84,snap.frame);
 const uint64_t start=uint64_t(clockNow)*1000;
 serviceCooperativePlan(lastHouse,snap.frame,clockNow,true,start);
 serviceCooperativePlan(lastHouse,snap.frame,clockNow,true,start);
 serviceCooperativePlan(lastHouse,snap.frame,clockNow,true,start+3999);
 check(cooperativeSubmitted==4&&sh->cooperativeProcessed==4&&!sh->cooperativeAck,
       "cross-frame plan exceeded its budget or acknowledged before completion");
 manualVersions.change(14);
 cooperativeUnreadable=15;worldFrameCandidate.key.frame=snap.frame;
 clockNow+=4;
 serviceCooperativePlan(lastHouse,snap.frame,clockNow,true,start+4000);
 check(cooperativeSubmitted==4&&sh->cooperativeAcceptedBits[0]==15&&sh->cooperativeProcessed==5&&
       sh->cooperativeResult==1&&!sh->cooperativeAck,
       "UNKNOWN aircraft identity must preserve accepted prefix and unprocessed suffix");
 cooperativeUnreadable=0;
 clockNow+=4;
 serviceCooperativePlan(lastHouse,snap.frame,clockNow,true,start+8000);
 check(cooperativeSubmitted==6&&sh->cooperativeAcceptedBits[0]==111&&sh->cooperativeProcessed==7&&
       sh->cooperativeAccepted==6&&sh->cooperativeRejected==1&&sh->cooperativeAck==1,
       "next complete game observation must drain remaining actors once without replaying prefix");
 sh->cooperativePlan=2;
 ++snap.frame;set<int>(0xA8ED84,snap.frame);
 serviceCooperativePlan(lastHouse,snap.frame,clockNow,true,start+12000);
 check(sh->cooperativeAck==1&&sh->cooperativeAccepted==4,"second plan must have a committed prefix");
 candidateReadyForCooperative=false;
 const int submitted=cooperativeSubmitted;
 serviceCooperativePlan(lastHouse,snap.frame,clockNow,true,start+13000);
 check(sh->cooperativeAck==1&&sh->cooperativeAccepted==4,"missing candidate alone must keep the live plan pending");
 ++sh->pointer.request;
 serviceCooperativePlan(lastHouse,snap.frame,clockNow,true,start+13000);
 check(sh->cooperativeAck==2&&sh->cooperativeResult==-4&&sh->cooperativeAccepted==4&&sh->cooperativeRejected==3&&
       cooperativeSubmitted==submitted,"superseded plan must release its mailbox without a candidate or replaying the accepted prefix");
 sh->pointer.request=sh->pointer.ack=0;
 sh->cooperativePlan=3;sh->cooperativeRequest.mode=sh->cooperativeMode=cooperative::Enter;sh->flags=AdvancedEnter;
 candidateReadyForCooperative=true;
 serviceCooperativePlan(lastHouse,snap.frame,clockNow,true,start+16000);
 check(sh->cooperativeAck==3&&sh->cooperativeResult==-7&&cooperativeSubmitted==submitted,"capacity-dependent boarding must reject aircraft-only capture provenance");
 candidateReadyForCooperative=false;
 std::puts("PASS delayed aircraft admission uses frozen identity; UNKNOWN retains suffix, later 4ms pass accepts once");
}
static void setupLoad(int variant){
 reset();sh->computeApplied=compute::All;sh->loadMode=variant%2;sh->loadRadius=30;
 uint32_t tt=makeType(),it=makeType();set<int>(tt+0x5E0,4);set<double>(tt+0x388,4.);set<double>(tt+0x380,2.);set<double>(it+0x380,1.);
 uint32_t a=object(tt,2,10,lastHouse,1000,1000),b=object(tt,2,11,lastHouse,1500,1000);std::vector<uint32_t> all{a,b},selected;
 for(int n=0;n<6;++n){uint32_t p=object(it,n%2?1:2,20+n,lastHouse,900+n*180,1000);all.push_back(p);selected.push_back(p);}
 if(variant&2){selected.push_back(a);selected.push_back(b);}if(variant&4){set<int>(all[2]+0xAC,7);set<uint32_t>(all[2]+0x500,a);}
 if(variant&8){set<int>(b+0x114,1);set<uint32_t>(b+0x118,all[3]);set<uint32_t>(all[3]+0x11C,b);}
 if(variant&16){forbiddenEnter.insert((uint64_t(20)<<32)|10);forbiddenEnter.insert((uint64_t(21)<<32)|11);}
 vectorAt(0xA8EC78,0x800000,all);vectorAt(0xA8ECB8,0x820000,selected);seal();
}
static void testLoad(){
 // The physical press is a transaction: one header, one pointer span, and
 // each UID. A later missing UID must not publish the earlier prefix.
 setupLoad(0);
 const auto beforeSelection=readRequests;
 check(captureLoadSelection()&&loadSelectionCount==6&&readRequests==beforeSelection+8,
       "physical selection repeated pointer reads");
 const uint32_t second=get<uint32_t>(0x820004);
 missingPage=(second+0x10)&~4095u;denyLivePage=true;
 check(!captureLoadSelection()&&loadSelectionCount==0,"partial selection escaped a failed UID read");
 denyLivePage=false;missingPage=0;
 check(captureLoadSelection()&&loadSelectionCount==6,"physical selection did not recover");
 unsigned avoidedQueries=0;
 for(int variant=0;variant<32;++variant){setupLoad(variant);int old=legacyAutoLoad(lastHouse,nullptr);auto expected=assignments;int oldUnits=snap.loadUnits,oldWaiting=snap.loadWaiting,oldUnassigned=snap.loadUnassigned;check(old==1,"legacy load fixture rejected");
  setupLoad(variant);check(pre1513AutoLoad(lastHouse,nullptr)==old&&assignments==expected,"pre.3 assignment reference changed");
  const auto oldLeases=leaseChecks,oldQueries=nativeCalls;assignments.clear();submissions=0;liveRosterReads=0;loadCalculationPending=false;leaseChecks=nativeCalls=0;
  const int next=autoLoad(lastHouse);
  check(nativeCalls<=oldQueries,"load repeated more native legality queries than the baseline");
  avoidedQueries+=oldQueries-nativeCalls;
  check(leaseChecks==1&&oldLeases>1,"load batch repeated manager validation");check(next==old&&assignments==expected,"load assignment changed");
  check(snap.loadUnits==oldUnits&&snap.loadWaiting==oldWaiting&&snap.loadUnassigned==oldUnassigned,"load cohort counters changed");
  check(liveRosterReads==0,"load collector reacquired Techno roster");
 }
 check(avoidedQueries>0,"same-pass boarding probes were not reused");
 std::printf("AutoBoard: avoided %u native legality queries across 32 equivalent allocations\n",avoidedQueries);
 setupLoad(0);uint32_t passenger=get<uint32_t>(0x820000),carrier=get<uint32_t>(0x800000);seal(carrier);const uint32_t task=sh->loadTask;
 check(autoLoad(lastHouse)==-30&&loadCaptureWaiting&&sh->loadTask==task&&!submissions,"load missing page published or executed");check(!missingLiveReads,"load missing raw page fell back live");
 vectorAt(0xA8ECB8,0x820000,{});advance();check(autoLoad(lastHouse,true)==1&&submissions==1&&!assignments.empty()&&assignments[0].first==get<uint32_t>(passenger+0x10),"load retry lost original click cohort");
 setupLoad(0);passenger=get<uint32_t>(0x820000);const uint32_t replacement=get<uint32_t>(passenger+0x10)+1000;set<uint32_t>(passenger+0x10,replacement);
 check(autoLoad(lastHouse)==-30&&loadCaptureWaiting&&!submissions,"load combined a new click identity with old sealed facts");
 advance();check(autoLoad(lastHouse,true)==1&&submissions==1&&!assignments.empty()&&assignments[0].first==replacement,"load replacement identity did not retry on its own frame");
 setupLoad(0);leaseAllowed=false;const auto beforeQueries=nativeCalls;check(autoLoad(lastHouse)==-12&&nativeCalls==beforeQueries&&!submissions,"load queried native engine without a lease");leaseAllowed=true;
 setupLoad(0);sh->computeApplied=0;
 check(autoLoad(lastHouse)==-30&&loadCalculationPending,"load did not stage the external calculation");
 const uint32_t originalTask=sh->loadTask;
 externalInputFrame=true;advance();loadingCalculationTick(lastHouse,clockNow);
 check(loadCalculationPending&&sh->loadTask==originalTask&&!submissions,
       "waiting for the worker replaced the original AutoBoard generation");
 static loading::Workspace workspace;
 sh->loadResult=compute::load(sh->loadInput,workspace);sh->loadComputed=sh->loadTask;
 loadingSubmitResult=-30;
 loadingCalculationTick(lastHouse,clockNow);
 check(loadCalculationPending&&loadTaskSeen!=sh->loadComputed,
       "load consumed a result before capacity pages were complete");
 loadingSubmitResult=1;advance();loadingCalculationTick(lastHouse,clockNow);
 check(!loadCalculationPending&&submissions==1,
       "load did not resume the same result after capacity pages became available");

 setupLoad(0);passenger=get<uint32_t>(0x820000);carrier=get<uint32_t>(0x800000);
 const uint32_t uid=get<uint32_t>(passenger+0x10),carrierID=get<uint32_t>(carrier+0x10);
 check(autoLoad(lastHouse,false,true)==-30&&loadCalculationPending&&loadSelectionCount>0&&
       !submissions,"candidate input did not retain the saved click");
 const uint32_t other=get<uint32_t>(0x820004);
 vectorAt(0xA8ECB8,0x820000,{other});
 worldFrameCandidate.swap(worldFrame);worldFrameCandidateRoster.swap(worldFrameCommandRoster);
 worldFrameCandidateAvailable=candidateReadyForCooperative=true;
 check(worldFrameCandidateRoster.current(worldFrameCandidate.key),
       "candidate load roster did not move with its sealed graph");
 worldFrameReady=false;++snap.frame;clockNow+=16;set<int>(0xA8ED84,snap.frame);
 check(refreshWorldIndex(snap.frame)&&!commandRosterReady(),"candidate load did not bind");
 liveRosterReads=0;
 loadingCalculationTick(lastHouse,clockNow,true);
 check(!loadCalculationPending&&loadingCandidatePath&&submissions==1&&!assignments.empty()&&
       assignments[0].first==uid&&!liveRosterReads,"delayed load lost the original selection or scanned the live roster");
 loading::Reservation waiting{passenger,uid,carrier,carrierID,1,snap.frame};
 waiting.kind=kind(passenger);waiting.manualToken=manualVersions.get(uid);waiting.initial=loadingObservation(passenger);
 check(loadLedger.add(waiting),"fixture could not reserve candidate passenger");
 candidateCapacityReady=false;candidateCapacityChecks=loadingResends=0;
 autoLoadTick(lastHouse,snap.frame,true);
 check(candidateCapacityChecks==1&&!loadingResends&&loadLedger.count==1,"unknown seats issued or retired a candidate load");
 candidateCapacityReady=true;++snap.frame;set<int>(0xA8ED84,snap.frame);refreshWorldIndex(snap.frame);
 autoLoadTick(lastHouse,snap.frame,true);autoLoadTick(lastHouse,snap.frame,true);
 check(candidateCapacityChecks==2&&loadingResends==1&&snap.loadIssued==1&&loadLedger.count==1,
       "proved candidate seats did not release the staged load exactly once");
 loadLedger.clear();loadLedger.add(waiting);
 for(int n=1;n<4;++n){
  auto next=waiting;next.object=get<uint32_t>(0x800008+4*n);
  next.id=get<uint32_t>(next.object+0x10);next.kind=kind(next.object);
  next.initial=loadingObservation(next.object);check(loadLedger.add(next),"candidate rotation setup");
 }
 onlyCandidateActor=uid;candidateCapacityChecks=loadingResends=0;
 for(int n=0;n<4;++n){++snap.frame;set<int>(0xA8ED84,snap.frame);refreshWorldIndex(snap.frame);autoLoadTick(lastHouse,snap.frame,true);}
 check(candidateCapacityChecks==4&&loadingResends==1,"a denied carrier starved the next candidate in the ledger");
 onlyCandidateActor=0;
 std::puts("PASS 32 load assignment variants, frozen candidate click, bounded seat proof and single retry");
}
struct PickupFixture {uint32_t carrier,other,first,second,overflow;};
static PickupFixture setupPickup(bool paired){
 reset();sh->computeApplied=compute::All;sh->loadRadius=30;usePickupSubmit=true;
 const uint32_t transportType=makeType(),infantryType=makeType();
 set<int>(transportType+0x5E0,2);set<double>(transportType+0x388,2.0);set<double>(infantryType+0x380,1.0);
 const uint32_t a=object(transportType,2,10,lastHouse,10*256,10*256),b=object(transportType,2,11,lastHouse,26*256,10*256);
 const uint32_t p=object(infantryType,1,20,lastHouse,22*256,10*256),q=object(infantryType,1,21,lastHouse,23*256,10*256);
 const uint32_t excess=object(infantryType,1,22,lastHouse,(paired?24:120)*256,10*256);
 const uint32_t busy=object(infantryType,1,23,lastHouse,11*256,10*256),foreign=object(infantryType,1,24,0x30000,12*256,10*256);
 set<int>(busy+0xAC,2);
 for(uint32_t table:{0x7EB058u,0x7F5C70u})set<uint32_t>(table+0x1AC,PickupWalkMethod);
 for(int y=6;y<=14;++y)for(int x=8;x<=32;++x)
  set<uint32_t>(PickupMapCells+uint32_t(y*512+x)*4,0x510000+uint32_t(y*512+x)*4);
 vectorAt(0xA8EC78,0x800000,{a,b,p,q,excess,busy,foreign});
 vectorAt(0xA8ECB8,0x820000,paired?std::vector<uint32_t>{a,p,q,excess}:std::vector<uint32_t>{a,b});seal();
 return {a,b,p,q,excess};
}
static void pickupTime(uint32_t delay=loading::FirstRetryMs){
 clockNow+=delay;advance();autoLoadTick(lastHouse,snap.frame);
}
static void arrived(const loading::Reservation&job){
 check(job.meeting&&job.meetingAddress,"expected carrier route is missing");
 set<int>(job.vehicle+0x9C,int(job.meeting%1000)*256+128);
 set<int>(job.vehicle+0xA0,int(job.meeting/1000)*256+128);
 set<int>(job.vehicle+0xAC,5);
}
static void testDeployedAutoBoard(){
 using namespace loading;
 const auto deploy=[](const PickupFixture&f,int sequence=28){
  set<int>(f.first+0x6C4,sequence);set<uint32_t>(0x7EB058+0x314,DeployMethod);
  vectorAt(0xA8ECB8,0x820000,{f.carrier,f.first});seal();
 };
 // Ordinary (infantry-only selection) load: reserve first, wait through the
 // deploy animation, queue precisely one native toggle, then wait for it.
 // An explicitly selected carrier+infantry pair now requests rendezvous.
 const auto ordinary=[](const PickupFixture&f){
  vectorAt(0xA8ECB8,0x820000,{f.first});set<bool>(f.other+0x1C8,true);seal();
 };
 auto f=setupPickup(true);deploy(f,27);ordinary(f);
 check(autoLoad(lastHouse)==2&&loadLedger.count==1&&loadLedger.records[0].deploymentWait&&undeployOrders.empty()&&boardingOrders.empty(),"deploying passenger must reserve without moving");
 pickupTime();check(undeployOrders.empty()&&boardingOrders.empty(),"Deploy animation is not toggle permission");
 set<int>(f.first+0x6C4,28);undeploySeatReady=false;pickupTime();
 check(undeployOrders.empty()&&loadLedger.count==1,"lost capacity must not toggle");
 undeploySeatReady=true;pickupTime(RetryIntervalMs);
 check(undeployOrders==std::vector<uint32_t>{20}&&boardingOrders.empty(),"reserved passenger must toggle exactly once");
 pickupTime(RetryIntervalMs);check(undeployOrders.size()==1&&boardingOrders.empty(),"still deployed must not toggle twice");
 set<int>(f.first+0x6C4,31);pickupTime();
 check(undeployOrders.size()==1&&boardingOrders.empty(),"Undeploy animation must finish before Enter");
 set<int>(f.first+0x6C4,0);set<int>(f.first+0xAC,5);pickupTime();
 check(boardingOrders==decltype(boardingOrders){{20,10}}&&undeployOrders.size()==1,"completed native undeploy resumes Enter");
 // No seats at allocation means no job and no toggle.
 f=setupPickup(true);deploy(f);set<int>(typeOf(f.carrier,2)+0x5E0,0);seal();
 // Ordinary selection could discover another free vehicle; explicitly
 // exhaust the other carrier too to isolate the no-capacity case.
 set<int>(typeOf(f.other,2)+0x5E0,0);seal();autoLoad(lastHouse);pickupTime();
 check(!loadLedger.count&&undeployOrders.empty()&&boardingOrders.empty(),"no seat means no undeploy");
 // A queued toggle is never blindly retried, even if the native action
 // never completes. Manual revision cancels a retained reservation.
 f=setupPickup(true);deploy(f);ordinary(f);check(autoLoad(lastHouse)==2,"deployed timeout setup");pickupTime();
 pickupTime(UndeployTimeoutMs);check(!loadLedger.count&&undeployOrders.size()==1&&boardingOrders.empty(),"undeploy timeout releases seat without a second toggle");
 f=setupPickup(true);deploy(f);ordinary(f);check(autoLoad(lastHouse)==2,"manual takeover setup");
 manualVersions.change(20);pickupTime();check(!loadLedger.count&&undeployOrders.empty(),"manual takeover before toggle must cancel");
 // Vehicle-only pickup: unselected deployed guard remains deployed until
 // its carrier arrives. Other unselected infantry are outside the radius.
 f=setupPickup(false);set<int>(f.first+0x6C4,29);set<uint32_t>(0x7EB058+0x314,DeployMethod);
 set<int>(f.second+0x9C,120*256);vectorAt(0xA8ECB8,0x820000,{f.carrier});seal();
 check(autoLoad(lastHouse,false,false,AutoBoardPickupVehiclesOnly)==2&&loadLedger.count==1&&loadLedger.records[0].id==20,"vehicle-only pickup must discover a deployed guard");
 pickupTime();check(pickupMoves.size()==1&&pickupMoves[0].first==10&&undeployOrders.empty(),"vehicle goes first, deployed infantry stays put");
 arrived(loadLedger.records[0]);pickupTime();check(undeployOrders.size()==1&&boardingOrders.empty(),"only arrival permits undeploy in vehicle-only pickup");
 set<int>(f.first+0x6C4,0);pickupTime();check(boardingOrders==decltype(boardingOrders){{20,10}},"vehicle-only pickup resumes boarding");
 // Mixed selection: native carrier rally first, then allow the passenger
 // to stand up and walk toward the agreed meeting cell.
 f=setupPickup(true);deploy(f);check(autoLoad(lastHouse)==2,"default mixed deployed pickup setup");
 pickupTime();check(pickupMoves.size()==1&&undeployOrders.empty(),"mixed pickup rally must start before passenger preparation");
 pickupTime();check(undeployOrders.size()==1&&pickupMoves.size()==1,"mixed pickup must undeploy before approach");
 set<int>(f.first+0x6C4,31);pickupTime();check(pickupMoves.size()==1&&boardingOrders.empty(),"mixed approach cannot interrupt undeploy");
 set<int>(f.first+0x6C4,0);pickupTime();check(pickupMoves.size()==2&&pickupMoves.back().first==20,"mixed pickup approaches only after undeploy");
 std::puts("PASS deployed AutoBoard: reserve, no seat, one toggle, animation, manual takeover, timeout, stationary and mutual pickup");
}
static void testPickup(){
 auto ready=setupPickup(true);
 // A nearby, natively enterable selected pair still boards directly and
 // must get two native legality checks; distant pairs now rendezvous.
 set<int>(ready.first+0x9C,11*256);vectorAt(0xA8ECB8,0x820000,{ready.carrier,ready.first});seal();
 const auto queries=nativeCalls;
 check(autoLoad(lastHouse)==1&&boardingOrders==decltype(boardingOrders){{20,10}}&&nativeCalls==queries+2,
       "AutoBoard should reuse the planning probe but check legality again at submission");
 ready=setupPickup(true);
 set<int>(ready.first+0x9C,11*256);vectorAt(0xA8ECB8,0x820000,{ready.carrier,ready.first});seal();
 nativeMutation=[=](){set<bool>(ready.carrier+0x1C8,true);};
 check(autoLoad(lastHouse)==1&&boardingOrders.empty()&&!loadLedger.count,
       "a planning probe permitted boarding a newly disabled carrier");
 auto moving=setupPickup(true);
 // No selected carrier: the original infantry-only request must wait for
 // the native moving carrier, without commanding an unselected vehicle.
 vectorAt(0xA8ECB8,0x820000,{moving.first});set<bool>(moving.other+0x1C8,true);
 set<int>(moving.carrier+0xAC,2);forbiddenEnter.insert((uint64_t(20)<<32)|10);seal();
 check(autoLoad(lastHouse)==2&&loadLedger.count==1&&boardingOrders.empty()&&pickupMoves.empty(),
       "ordinary AutoBoard should wait for a moving transport without ordering it to move");
 pickupTime();
 check(boardingOrders.empty()&&loadLedger.count==1,"native Enter was sent while the engine rejected boarding");
 set<int>(moving.carrier+0xAC,5);forbiddenEnter.clear();pickupTime();
 check(boardingOrders==decltype(boardingOrders){{20,10}}&&pickupMoves.empty(),
       "the original AutoBoard request should issue Enter once the transport is available");

 auto stationary=setupPickup(true);
 vectorAt(0xA8ECB8,0x820000,{stationary.first});set<bool>(stationary.other+0x1C8,true);
 const auto boardingPair=(uint64_t(20)<<32)|10;
 forbiddenEnter.insert(boardingPair);seal();
 check(autoLoad(lastHouse)==1&&!loadLedger.count&&boardingOrders.empty()&&pickupMoves.empty(),
       "ordinary AutoBoard should respect stationary carrier rejection");
 // Selecting the carrier together with that infantry is explicitly a
 // rendezvous request even when both optional expansion switches are off.
 vectorAt(0xA8ECB8,0x820000,{stationary.carrier,stationary.first});seal();
 check(autoLoad(lastHouse)==2&&loadLedger.count==1&&loadLedger.records[0].meeting,
       "default selected pair should reserve a rally before native Enter is available");
 pickupTime();
 check(pickupMoves.size()==1&&pickupMoves[0].first==10&&boardingOrders.empty(),
       "the stationary carrier should receive a verified rally without queuing Enter");
 arrived(loadLedger.records[0]);pickupTime();
 check(loadLedger.count==1&&boardingOrders.empty(),"arrival does not override native Enter rejection");
 forbiddenEnter.erase(boardingPair);pickupTime();
 check(boardingOrders==decltype(boardingOrders){{20,10}},"native Enter should run when available after pickup");

 stationary=setupPickup(true);
 vectorAt(0xA8ECB8,0x820000,{stationary.carrier,stationary.first});
 set<int>(stationary.first+0x9C,11*256);forbiddenEnter={boardingPair,(uint64_t(20)<<32)|11};seal();
 check(autoLoad(lastHouse)==2&&loadLedger.count==1&&loadLedger.records[0].pickup&&boardingOrders.empty(),
       "default selected nearby pair must retain a reservation after transient Enter rejection");
 pickupTime();check(boardingOrders.empty()&&loadLedger.count==1,"nearby reservation is not permission to Enter");
 forbiddenEnter.clear();pickupTime();
 check(boardingOrders==decltype(boardingOrders){{20,10}},"nearby explicitly selected pair retries native Enter");
 // Vehicle-only selection still must not move a nearby unselected soldier
 // or its carrier on a negative native Enter.
 stationary=setupPickup(false);vectorAt(0xA8ECB8,0x820000,{stationary.carrier});
 set<int>(stationary.first+0x9C,11*256);set<int>(stationary.second+0x9C,120*256);
 forbiddenEnter={boardingPair};seal();
 autoLoad(lastHouse,false,false,AutoBoardPickupVehiclesOnly);
 check(std::none_of(loadLedger.records,loadLedger.records+loadLedger.count,[](const auto&r){return r.id==20;})&&pickupMoves.empty()&&boardingOrders.empty(),
       "vehicle-only pickup preserves the nearby negative-Enter guard");

 auto f=setupPickup(true);
 set<uint32_t>(f.first+0x2B4,f.other);set<uint32_t>(f.second+0x2B4,f.other);
 set<int>(f.carrier+0xAC,2);forbiddenEnter.insert((uint64_t(20)<<32)|10);forbiddenEnter.insert((uint64_t(21)<<32)|10);seal();
 check(autoLoad(lastHouse,false,false,AutoBoardPickupSelected)==2&&loadLedger.count==3&&
       boardingOrders==decltype(boardingOrders){{22,11}}&&pickupMoves.empty(),
       "moving selected transport should reserve a full group and leave overflow on legacy boarding");
 check(loadLedger.records[0].meeting&&loadLedger.records[0].meeting==loadLedger.records[1].meeting,
       "two passengers assigned to one selected transport need one shared meeting");
 // Executing Enter owns Destination, not the stale QueuedTarget. Keep a
 // different stale queued target to exercise that distinction explicitly.
 set<int>(f.overflow+0xAC,7);set<uint32_t>(f.overflow+0x500,f.carrier);
 set<uint32_t>(f.overflow+0x5A4,f.other);
 moveBlocked=true;pickupTime();check(pickupMoves.empty()&&boardingOrders.size()==1,"queue refusal advanced a pickup");
 moveBlocked=false;pickupTime();pickupTime();
 check(pickupMoves.size()==3&&pickupMoves[0].first==10&&pickupMoves[1].first!=pickupMoves[2].first&&
       pickupMoves[1].second!=pickupMoves[2].second&&boardingOrders.size()==1,
       "mixed selection requires one carrier movement and two distinct infantry approaches");
 for(int n=0;n<2;++n){const auto&job=loadLedger.records[n];set<int>(job.object+0xAC,2);set<uint32_t>(job.object+0x5A4,job.approachAddress);
  set<uint32_t>(job.object+0x2B4,f.other); // Native Move may still expose a previous target.
 }
 arrived(loadLedger.records[0]);forbiddenEnter.clear();
 set<int>(f.carrier+0xAC,2);set<uint32_t>(f.carrier+0x5A4,loadLedger.records[0].meetingAddress);
 // Preserve the behavioral assertion; report the exact ledger and native
 // evidence if the rendezvous handoff is denied.
 auto dumpPickup=[&](const char*stage){
  std::fprintf(stderr,"pickup %s: clock=%u frame=%d moves=%zu boards=%zu ledger=%d\n",stage,clockNow,snap.frame,pickupMoves.size(),boardingOrders.size(),loadLedger.count);
  for(int j=0;j<loadLedger.count;++j){auto&r=loadLedger.records[j];auto v=loadingReservationView(r,lastHouse,snap.frame);auto copy=r;
   std::fprintf(stderr," id=%u carrier=%u state=%d mission=%d queued=%d target=%x dest=%x approach=%x meeting=%u meetingAddress=%x transport=%d queued=%d incoming=%x last=%d due=%u takeover=%d nearby=%d rally=%d\n",r.id,r.vehicleID,int(v.state),v.mission.mission,v.mission.queued,v.mission.target,v.mission.destination,r.approachAddress,r.meeting,r.meetingAddress,v.transport.mission,v.transport.queued,v.incoming,r.lastSent,r.retryAfterAt,int(loading::takenOver(copy,v.mission,v.incoming)),int(loading::freeToBoardPickup(r,v)),int(pickupVehicleApproaching(r,v,clockNow)));
  }
 };
 pickupTime();
 if(boardingOrders.size()!=3||boardingOrders[1].second!=10||boardingOrders[2].second!=10||pickupMoves.size()!=3)dumpPickup("after arrival service");
 check(boardingOrders.size()==3&&boardingOrders[1].second==10&&boardingOrders[2].second==10&&pickupMoves.size()==3,
       "after verified arrival both reservations must enter instead of losing their own approach missions");

 f=setupPickup(false);
 check(autoLoad(lastHouse,false,false,AutoBoardPickupSelected)==1&&!loadLedger.count&&
       boardingOrders.empty()&&pickupMoves.empty(),"mixed pickup switch should not discover unselected infantry");
 forbiddenEnter.insert(boardingPair);
 check(autoLoad(lastHouse,false,false,AutoBoardPickupVehiclesOnly)==2&&loadLedger.count==2,
       "vehicles-only mode did not find the two idle local unselected infantry");
 const auto first=loadLedger.records[0],second=loadLedger.records[1];
 check(first.object==f.first&&second.object==f.second&&first.vehicle!=second.vehicle&&
       first.stationaryPickup&&second.stationaryPickup,"vehicle-only matching should use two carriers and skip busy, foreign, and distant units");
 clockNow+=loading::FirstRetryMs;advance();autoLoadTick(lastHouse,snap.frame,true);
 check(pickupMoves.empty()&&boardingOrders.empty()&&loadLedger.count==2,"candidate-only lane sent a vehicle-only pickup");
 pickupTime();pickupTime();
 check(pickupMoves.size()==2&&pickupMoves[0].first==first.vehicleID&&pickupMoves[1].first==second.vehicleID&&boardingOrders.empty(),
       "only the selected carriers should move before pickup");
 arrived(loadLedger.records[0]);forbiddenEnter.erase(boardingPair);set<int>(first.vehicle+0xB4,2);manualVersions.change(second.vehicleID);
 pickupTime();check(boardingOrders==decltype(boardingOrders){{first.id,first.vehicleID}}&&loadLedger.count==1&&pickupMoves.size()==2,
       "unselected infantry should board after arrival and honor a new manual vehicle order");

 f=setupPickup(true);
 autoLoad(lastHouse,false,false,AutoBoardPickupVehiclesOnly);
 check(!loadVehicleOnly&&loadLedger.count==2&&std::all_of(loadLedger.records,loadLedger.records+loadLedger.count,[](const auto&r){return r.pickup&&!r.stationaryPickup&&r.vehicleID==10&&(r.id==20||r.id==21||r.id==22);}),
       "vehicle-only switch must not expand mixed selection or convert default paired pickup to stationary pickup");
 std::puts("PASS grouped pickup, ordinary overflow, vehicles-only rendezvous, independent switches, arrival and manual takeover");
}
static void testPickupGuardCandidates(){
 const auto f=setupPickup(false);
 // Ordinary Guard and AreaGuard retain target/destination data. Neither is
 // an explicit active movement or combat command; both can be collected.
 set<int>(f.first+0xAC,5);set<uint32_t>(f.first+0x2B4,f.other);set<uint32_t>(f.first+0x5A4,0x520000);
 set<int>(f.second+0xAC,11);set<uint32_t>(f.second+0x2B4,f.other);set<uint32_t>(f.second+0x5A4,0x520004);
 seal();
 check(autoLoad(lastHouse,false,false,AutoBoardPickupVehiclesOnly)==2&&loadLedger.count==2,"guard target and old destination must not discard pickup candidates");
 pickupTime();check(loadLedger.count==2&&pickupMoves.size()==2,"guard transitions retain their assigned carrier moves");
 std::puts("PASS vehicle-only guard candidates with residual targets/destinations");
}
static void testPickupStartRecovery(){
 const auto carrierMoves=[](){
  return std::count_if(pickupMoves.begin(),pickupMoves.end(),[](const auto&order){return order.first==10;});
 };
 for(bool paired:{false,true}){
  const auto f=setupPickup(paired);
  vectorAt(0xA8ECB8,0x820000,paired?std::vector<uint32_t>{f.carrier,f.first}:std::vector<uint32_t>{f.carrier});
  // The selected pair and seats are readable before the map exposes any cell.
  set<uint32_t>(0x87F7E8+316,0);seal();
  const auto mode=paired?AutoBoardPickupSelected:AutoBoardPickupVehiclesOnly;
  check(autoLoad(lastHouse,false,false,mode)==2&&loadLedger.count==1&&!loadLedger.records[0].meeting,
        "pickup requests can arrive before the map publishes a usable rally");
  pickupTime();
  check(loadLedger.count==1&&pickupMoves.empty()&&boardingOrders.empty(),
        "failed rally planning must preserve the request until a cell becomes available");
  set<uint32_t>(0x87F7E8+316,PickupMapCells);pickupTime(loading::RetryIntervalMs);
  check(carrierMoves()==1&&boardingOrders.empty(),"recovered map cells should start the original request");
  pickupTime(loading::PickupStartMs-17); // advance() adds the synthetic 16ms frame.
  check(carrierMoves()==1&&boardingOrders.empty(),"a queued Move gets time to execute before retrying");
  pickupTime();
  check(carrierMoves()==2&&boardingOrders.empty(),"one accepted but unobserved Move must not strand the carrier");
  set<int>(f.carrier+0xAC,2);set<uint32_t>(f.carrier+0x5A4,loadLedger.records[0].meetingAddress);
  pickupTime(loading::PickupStartMs);
  check(carrierMoves()==2&&boardingOrders.empty(),"an observed rally Move must never be duplicated");
  arrived(loadLedger.records[0]);pickupTime();
  check(boardingOrders==decltype(boardingOrders){{20,10}},"recovered rally must still hand off to native Enter");
 }
 const auto f=setupPickup(false);
 vectorAt(0xA8ECB8,0x820000,{f.carrier});seal();
 check(autoLoad(lastHouse,false,false,AutoBoardPickupVehiclesOnly)==2&&loadLedger.records[0].meeting,
       "first cell check should produce a rally");
 const auto firstCell=loadLedger.records[0].meeting;
 set<uint32_t>(PickupMapCells+uint32_t(firstCell/1000*512+firstCell%1000)*4,0);
 pickupTime();
 check(carrierMoves()==1&&pickupMoves.front().second!=firstCell&&boardingOrders.empty(),
       "blocked original cell should be replaced before sending the vehicle Move");
 pickupTime(loading::PickupStartMs);pickupTime(loading::PickupStartMs);
 check(carrierMoves()==3,"a non-starting vehicle receives bounded retries");
 pickupTime(loading::PickupStartMs);pickupTime(loading::PickupStartMs);
 check(carrierMoves()==3&&boardingOrders.empty()&&!loadLedger.count,
       "vehicle-only pickup must finish without ordering the unselected infantry when the carrier never starts");
 // Accepted Move can stay queued/executing without changing the carrier position.
 for(bool paired:{false,true}){
  const auto f=setupPickup(paired);
  vectorAt(0xA8ECB8,0x820000,paired?std::vector<uint32_t>{f.carrier,f.first}:std::vector<uint32_t>{f.carrier});seal();
  check(autoLoad(lastHouse,false,false,paired?AutoBoardPickupSelected:AutoBoardPickupVehiclesOnly)==2,"stall setup");
  pickupTime();const auto firstCell=loadLedger.records[0].meeting;
  set<int>(f.carrier+0xAC,2);set<uint32_t>(f.carrier+0x5A4,loadLedger.records[0].meetingAddress);
  pickupTime(loading::PickupStallMs);check(carrierMoves()==2&&loadLedger.records[0].meeting!=firstCell,"stalled native Move replans instead of waiting forever");
  set<int>(f.carrier+0xAC,5);set<int>(f.carrier+0xB4,-1);
  set<int>(f.carrier+0x9C,(paired?16:19)*256);set<uint32_t>(f.carrier+0x5A4,0);
  pickupTime();check(boardingOrders==decltype(boardingOrders){{20,10}},"partial trip hands off using actual stopped position");
 }
 std::puts("PASS carrier first Move recovery, alternate rally, observed Move dedupe, stalled native Move and partial-arrival handoff");
}
static void testBoardingLedgerUnknown(){
 setupLoad(0);const uint32_t passenger=get<uint32_t>(0x820000),carrier=get<uint32_t>(0x800000),passengerID=get<uint32_t>(passenger+0x10),carrierID=get<uint32_t>(carrier+0x10);
 const int sourceKind=kind(passenger);
 loading::Reservation r{passenger,passengerID,carrier,carrierID,1,snap.frame};
 r.kind=sourceKind;r.initial=loadingObservation(passenger);r.lastSent=snap.frame;r.progress=snap.frame;r.lastSentAt=clockNow;r.progressAt=clockNow;r.retryAfterAt=clockNow+loading::RetryIntervalMs;
 check(loadLedger.add(r),"boarding ledger fixture did not reserve");
 interfacesReady=true;loadingFinished=loadingBoarded=loadingResends=0;
 // Unknown live UID/owner/motion must not cancel, send, or change the ledger.
 for(uint32_t offset:{0x10u,0x21Cu,0x9Cu,0xACu}){
  advance();missingPage=(passenger+offset)&~4095u;denyLivePage=true;
  const int previousProgress=loadLedger.records[0].progress;
  autoLoadTick(lastHouse,snap.frame);
  check(loadLedger.count==1&&!loadingFinished&&!loadingResends&&loadLedger.records[0].progress==previousProgress,"missing live boarding field changed ledger");
  denyLivePage=false;missingPage=0;
 }
 // A fault from an otherwise available native Action query is UNKNOWN
 // for this passenger only. Its existing reservation remains retryable.
 failedEnterActor=passengerID;loadLedger.records[0].lastSent=-1;
 loadLedger.records[0].retryAfterAt=0;
 advance();autoLoadTick(lastHouse,snap.frame);
 check(loadLedger.count==1&&!loadingResends,"failed native Action discarded a live reservation");
 failedEnterActor=0;clockNow+=loading::RetryBackoffMs;
 advance();autoLoadTick(lastHouse,snap.frame);
 check(loadLedger.count==1&&loadingResends==1,"native Action recovery did not resume original reservation");
 loadingFinished=loadingBoarded=loadingResends=0;
 // A temporary query-interface outage does not discard accepted native tickets.
 advance();interfacesReady=false;autoLoadTick(lastHouse,snap.frame);
 check(loadLedger.count==1&&!loadingFinished&&!loadingResends,"interface outage erased pending boarding ticket");
 interfacesReady=true;
 // Confirm the transport pointer even when the passenger has left the roster.
 set<uint32_t>(passenger+0x11C,carrier);vectorAt(0xA8EC78,0x800000,{carrier});
 advance();autoLoadTick(lastHouse,snap.frame);
 check(!loadLedger.count&&loadingFinished==1&&loadingBoarded==1&&!loadingResends,"confirmed boarding did not complete native ticket");
 // A UID replacement cannot retain or complete the predecessor's reservation.
 setupLoad(0);const uint32_t p2=get<uint32_t>(0x820000),v2=get<uint32_t>(0x800000);
 loading::Reservation old{p2,get<uint32_t>(p2+0x10),v2,get<uint32_t>(v2+0x10),1,snap.frame};
 old.kind=kind(p2);old.initial=loadingObservation(p2);old.lastSent=snap.frame;old.progress=snap.frame;old.lastSentAt=clockNow;old.progressAt=clockNow;old.retryAfterAt=clockNow+loading::RetryIntervalMs;
 check(loadLedger.add(old),"replacement fixture ledger missing");
 loadingFinished=loadingBoarded=loadingResends=0;
 set<uint32_t>(p2+0x10,old.id+1000);advance();autoLoadTick(lastHouse,snap.frame);
 check(!loadLedger.count&&loadingFinished==1&&!loadingBoarded&&!loadingResends,"recycled source UID was not retired");
 // Native gateway unavailable is UNKNOWN, not a reason to expire a still-valid
 // reservation. The original UID and manual-version proof remains required.
 setupLoad(0);const uint32_t p3=get<uint32_t>(0x820000),v3=get<uint32_t>(0x800000);
 loading::Reservation expires{p3,get<uint32_t>(p3+0x10),v3,get<uint32_t>(v3+0x10),1,snap.frame};
 expires.kind=kind(p3);expires.initial=loadingObservation(p3);check(loadLedger.add(expires),"expiry fixture ledger missing");
 loadingFinished=loadingBoarded=loadingResends=0;interfacesReady=false;
 snap.frame+=901;clockNow+=901*16;set<int>(0xA8ED84,snap.frame);
 autoLoadTick(lastHouse,snap.frame);
 check(loadLedger.count==1&&!loadingFinished&&!loadingBoarded&&!loadingResends,"unavailable gateway must retain valid booking despite 900 game frames");
 interfacesReady=true;
 std::puts("PASS automatic boarding ledger: missing live reads retain, boarding confirms, identity replacement retires, age alone cannot expire");
}
static void testDodge(){
 reset();sh->dodgeEnabled=1;uint32_t type=makeType(),airType=makeType(),p=object(type,2,20),owner=object(airType,0,21,0x30000),bullet=alloc();
 set<uint32_t>(bullet,0x7E46E4);set<uint32_t>(bullet+0x10,30);set<int>(bullet+0x6C,25);set<bool>(bullet+0x90,true);set<uint32_t>(bullet+0xB0,owner);set<uint32_t>(bullet+0x10C,p);set<int>(bullet+0x140,1000);set<int>(bullet+0x144,1000);set<double>(bullet+0xE8,5.);
 vectorAt(0xA8EC78,0x800000,{p,owner});vectorAt(0xA8ED40,0x810000,{bullet});seal();int a=0,b=0;
 check(collectDodgeThreats()&&collectDodgeInput(lastHouse,snap.frame,clockNow,a,b)&&dodgeInput.count==1&&dodgeInput.sources[0].shots[0]==30,"dodge captured shot");check(liveReads==0,"dodge pure collector read live");
 reversedodge::Point delta{};set<double>(bullet+0xE8,-5.);check(collectReverseTargets(dodgeThreatRefs[0],lastHouse,delta)&&reverseTargetCount==1&&reverseTargets[0].id==20&&delta.x>0&&liveReads==0,"reverse targets/vector escaped sealed projectile");
 set<uint32_t>(bullet+0x10,31);check(collectDodgeInput(lastHouse,snap.frame,clockNow,a,b)&&dodgeInput.sources[0].shots[0]==30,"dodge sample changed after seal");check(!dodgeThreatCurrent(dodgeThreatRefs[0]),"dodge execute guard accepted reused bullet");
 advance(bullet,true);const int count=dodgeThreatCount;check(!collectDodgeThreats()&&dodgeThreatCount==count,"dodge failed roster became empty");check(!missingLiveReads,"dodge known failed page fell back live");
 // A genuinely empty bullet array is complete, including a null item buffer.
 set<uint32_t>(bullet+0x10,30);vectorAt(0xA8ED40,0,{});advance();check(collectDodgeThreats()&&dodgeThreatCount==0,"empty bullet roster rejected");
 std::puts("PASS dodge shared Bullet/Techno input, live reuse guard and failed/empty roster distinction");
}
static void testDodgeLeaseMissing(){
 reset();sh->dodgeEnabled=1;uint32_t type=makeType(),p=object(type,2,20);
 vectorAt(0xA8EC78,0x800000,{p});seal();
 dodgeJobs[0]={};dodgeCount=1;dodgeCancelled=dodgeObserved=0;
 auto&job=dodgeJobs[0];job.id=20;job.pointer=p;job.token=manualVersions.get(20);job.active=true;
 job.x=1000;job.y=1000;job.quietFrame=snap.frame;
 check(dodgeSourceKnowledge(p,lastHouse)==1,"complete same-frame dodge source should be eligible");
 // A live read can fail AFTER the sealed source was captured. That must not
 // synthesize movement, observe Scatter, or mutate the lease checkpoint.
 set<int>(p+0x9C,0);missingPage=p&~4095u;denyLivePage=true;
 updateDodgeJobs(lastHouse,snap.frame,clockNow);
 check(dodgeCount==1&&dodgeCancelled==0&&!dodgeObserved&&job.x==1000&&job.quietFrame==snap.frame,"missing motion page changed active dodge state");
 denyLivePage=false;missingPage=0;
 updateDodgeJobs(lastHouse,snap.frame,clockNow);
 check(dodgeCount==1&&dodgeCancelled==0&&job.x==0&&job.observed&&dodgeObserved==1,"recovered movement not observed");
 // Incomplete sealed source is unknown, not verified ineligible.
 advance(p);check(dodgeSourceKnowledge(p,lastHouse)==0,"missing dodge source did not report unknown");
 updateDodgeJobs(lastHouse,snap.frame,clockNow);
 check(dodgeCount==1&&!dodgeCancelled,"missing source retired active dodge owner");
 // Proven native mission loss still retires the old dodge task.
 set<int>(p+0xAC,0);advance();check(dodgeSourceKnowledge(p,lastHouse)==-1,"complete invalid native mission did not prove retirement");
 updateDodgeJobs(lastHouse,snap.frame,clockNow);
 check(dodgeCount==0&&dodgeCancelled==1,"confirmed ineligible dodge owner not retired");
 std::puts("PASS dodge lease state-machine: sealed unknown and live motion failures cannot cancel or advance job");
}
static void testReverse(){
 reset();sh->dodgeEnabled=1;uint32_t type=makeType(),airType=makeType(),p=object(type,2,20),owner=object(airType,0,21,0x30000),bullet=alloc(),cell=alloc();
 set<uint32_t>(bullet,0x7E46E4);set<uint32_t>(bullet+0x10,30);set<int>(bullet+0x6C,25);set<bool>(bullet+0x90,true);set<uint32_t>(bullet+0xB0,owner);set<uint32_t>(bullet+0x10C,cell);set<double>(bullet+0xE8,5.);
 set<uint32_t>(0x400000+uint32_t(3*512+3)*4,cell);vectorAt(0xA8EC78,0x800000,{p,owner});vectorAt(0xA8ED40,0x810000,{bullet});seal();reversedodge::Point delta{};
 check(collectDodgeThreats()&&collectReverseTargets(dodgeThreatRefs[0],lastHouse,delta)&&reverseTargetCount==1&&reverseTargets[0].id==20,"reverse Cell target lookup");check(!liveReads,"reverse Cell collector reacquired roster live");
 dodgeInput.count=1;dodgeInput.sources[0].id=77;dodgeJobs[0]={};dodgeJobs[0].active=true;dodgeJobs[0].pointer=p;dodgeJobs[0].id=20;dodgeCount=1;
 advance(p);check(!collectReverseTargets(dodgeThreatRefs[0],lastHouse,delta)&&!collectReverseDodgeInput(lastHouse,snap.frame,clockNow)&&dodgeInput.count==1&&dodgeInput.sources[0].id==77&&!missingLiveReads,"reverse missing input advanced old facts");
 reset();sh->dodgeEnabled=1;type=makeType();uint32_t crusherType=makeType();p=object(type,2,20);uint32_t crusher=object(crusherType,2,31,0x30000,1100,1000);set<bool>(type+0x22D,true);set<bool>(crusherType+0xD28,true);set<uint32_t>(crusher+0x2B4,p);set<int>(crusher+0xAC,2);vectorAt(0xA8EC78,0x800000,{p,crusher});seal();
 check(collectDodgeThreats()&&collectReverseDodgeInput(lastHouse,snap.frame,clockNow)&&dodgeInput.count==1&&dodgeInput.sources[0].id==20&&dodgeInput.sources[0].freshThreat&&dodgeInput.sources[0].count==1,"reverse crusher raw input");check(!liveReads&&!nativeCalls,"reverse pure crusher collector called live/native");
 std::puts("PASS reverse-dodge object/Cell candidates, pure crusher facts and failed-input retention");
}
static void testMissile(){
 reset();uint32_t type=makeType(),airType=makeType(),p=object(type,2,20),q=object(airType,0,40,0x30000,1300,1000);makeWeapon(type);set<bool>(airType+0xD68,true);set<int>(q+0xA4,200);sh->missileScope=0;vectorAt(0xA8EC78,0x800000,{p,q});
 const int targetCellX=1200/256,targetCellY=1000/256,targetCellIndex=targetCellY*512+targetCellX;
 const uint32_t targetCell=0x510000+uint32_t(targetCellIndex)*4;
 set<uint32_t>(0x400000+uint32_t(targetCellIndex)*4,targetCell);set<uint32_t>(targetCell+0xE4,q);
 seal();int sc=0,tc=0,mc=0;
 check(collectMissileInput(lastHouse,snap.frame,clockNow,sc,tc,mc)&&missileInput.count==1&&missileInput.targetCount==1&&missileInput.edges[0][0].damage==40,"missile raw capture");check(!nativeCalls&&liveReads==0,"raw missile collector escaped sample");const auto expected=missileInput.edges[0][0];
 missileManual[0]={20,p,snap.frame-20};missileManualCount=1;
 check(collectMissileInput(lastHouse,snap.frame,clockNow,sc,tc,mc)&&missileManualCount==1,"pure missile capture consumed a manual record");
 check(!missileManuallyOwned(p)&&missileManualCount==0,"live missile observation did not retire completed manual record");
 set<int>(q+0x9C,9000);check(collectMissileInput(lastHouse,snap.frame,clockNow,sc,tc,mc)&&missileInput.edges[0][0].distance==expected.distance,"missile coordinates were recaptured live");
 advance(q);check(!collectMissileInput(lastHouse,snap.frame,clockNow,sc,tc,mc)&&missileInput.targetCount==1&&missileInput.edges[0][0].distance==expected.distance,"missile incomplete target replaced input");check(!missingLiveReads,"missile missing target fell back live");
 reset();type=makeType();airType=makeType();p=object(type,2,20);makeWeapon(type);std::vector<uint32_t> objects{p};
 for(int n=0;n<257;++n){uint32_t candidate=object(airType,2,100+n,0x30000,1100,1000);objects.push_back(candidate);airOverride[candidate]=n==256;}
 sh->nativeCombatQueries=1;sh->missileScope=1;vectorAt(0xA8EC78,0x800000,objects);seal();
 check(collectMissileInput(lastHouse,snap.frame,clockNow,sc,tc,mc)&&missileInput.targetCount==1&&missileInput.targets[0].id==356,"native airborne phase starved a late target");check(nativeCalls>=258&&missileInput.edges[0][0].damage==40,"native missile queries or raw edge facts missing");
 reset();type=makeType();airType=makeType();p=object(type,2,20);q=object(airType,0,40,0x30000,1300,1000);makeWeapon(type);set<bool>(airType+0xD68,true);set<int>(q+0xA4,200);
 const uint32_t alternateType=makeType(),weapon=makeWeapon(alternateType);vectorAt(0xA8EC78,0x800000,{p,q});sh->nativeCombatQueries=sh->missileEnabled=1;seal(weapon,true);
 nativeMutation=[&]{set<uint32_t>(type+0x898,weapon);pauseMissileForManual(20,p);manualVersions.change(20,p,false);};
 check(!collectMissileInput(lastHouse,snap.frame,clockNow,sc,tc,mc)&&missileManualCount==1&&manualVersions.get(20)!=0,"failed missile capture erased a later native-boundary manual pause");

 {
 // Dense, non-close cohort: exact pre.3 edge parity while sharing only
 // Runtime-owned record/motion lookups inside this sealed observation.
 reset();type=makeType();airType=makeType();const uint32_t weapon=makeWeapon(type);
 std::vector<uint32_t>sources,targets,all;for(int n=0;n<32;++n){sources.push_back(object(type,2,500+n,lastHouse,1000+n,1000));targets.push_back(object(airType,0,1000+n,0x30000,2200+n,1000));all.push_back(sources.back());all.push_back(targets.back());}
 vectorAt(0xA8EC78,0x800000,all);seal();missileSendCount=1024;
 for(int n=0;n<1024;++n){missileSends[n]={};missileSends[n].id=10000+n;}
 for(int n=0;n<32;++n){auto&r=missileSends[992+n];r.id=500+n;r.pointer=sources[n];auto&m=missileMotion[224+n];m.id=1000+n;m.pointer=targets[n];m.known=true;m.vx=-20;}
 static missilecompute::Edge beforeEdges[32][32];readRequests=0;
 {SampleReadScope scope;for(int n=0;n<32;++n)for(int t=0;t<32;++t)beforeEdges[n][t]=legacyMissileEdgeFacts(sources[n],targets[t],weapon,0,1);check(scope.complete(),"reference matrix incomplete");}
 const auto oldReads=readRequests;readRequests=0;int motions[32];std::fill_n(motions,32,-2);
 {SampleReadScope scope;for(int n=0;n<32;++n){const int record=missileRecord(500+n);for(int t=0;t<32;++t){const auto edge=missileEdgeFacts(sources[n],targets[t],weapon,0,1,record,&motions[t]);check(!std::memcmp(&edge,&beforeEdges[n][t],sizeof edge),"cached missile edge changed");}}check(scope.complete(),"indexed matrix incomplete");}
 const auto newReads=readRequests;check(newReads*4<oldReads,"missile pair loop repeated per-target lookup");
 // The raw selector already produced these immutable facts. Edge projection
 // must match the unbatched path, even after the batch epoch is invalidated.
 static CombatProbeTargetSample edgeSamples[32]{};
 CombatProbeBatch edgeBatch{edgeSamples};
 {SampleReadScope scope;
  for(int t=0;t<32;++t){const auto q=targets[t];edgeSamples[t]={q,airType,edgeBatch.epoch,0,get<int>(airType+0x9C),get<int>(q+0x9C),get<int>(q+0xA0),get<int>(q+0xA4),planner::Airborne};}
  for(int n=0;n<32;++n){const auto p=sources[n];edgeBatch.sourcePointer=p;edgeBatch.sourceKind=2;edgeBatch.sourceEpoch=edgeBatch.epoch;
   edgeBatch.source.x=get<int>(p+0x9C);edgeBatch.source.y=get<int>(p+0xA0);edgeBatch.source.z=get<int>(p+0xA4);
   for(int t=0;t<32;++t){const auto edge=missileEdgeFacts(p,targets[t],weapon,0,1,992+n,&motions[t],&edgeBatch,t);check(!std::memcmp(&edge,&beforeEdges[n][t],sizeof edge),"batched coordinates or armor changed edge");}
  }
  edgeBatch.invalidate();const auto edge=missileEdgeFacts(sources[0],targets[0],weapon,0,1,992,&motions[0],&edgeBatch,0);
  check(!std::memcmp(&edge,&beforeEdges[0][0],sizeof edge)&&scope.complete(),"invalidated batch did not use current fields");
 }
 std::printf("PASS missile dense edge parity: 1024 pairs, logical field reads %llu -> %llu; source history lookup once per row and motion identity once per column\n",(unsigned long long)oldReads,(unsigned long long)newReads);
 }
 std::puts("PASS missile raw/fresh selector facts, missing retention, manual generations and native query boundaries");
}
static void testCapturedRosterIndex(){
 reset();const auto type=makeType(),p=object(type,2,20),q=object(type,2,21);
 vectorAt(0xA8EC78,0x800000,{p,q});seal();indexedFrame=-1;
 // seal() has already built and bound the exact worker-owned UID roster.
 readRequests=0;const auto beforeLive=liveReads;
 check(refreshWorldIndex(snap.frame)&&indexedFrame==snap.frame,"worker roster index marked incomplete");
 check(worldObjects.byId(20)==p&&worldObjects.byId(21)==q,"sealed worker roster lost native UIDs");
 check(liveReads==beforeLive&&readRequests==0,"worker index binding reacquired the live Techno roster");
 ++worldFrame.key.frame;indexedFrame=-1;readRequests=0;
 check(!refreshWorldIndex(snap.frame)&&indexedFrame==-1&&!worldObjects.byId(20),
       "stale worker frame remained visible");
 check(liveReads==beforeLive&&readRequests==0,"stale worker index fell back to a live roster scan");
 advance();
 check(refreshWorldIndex(snap.frame)&&worldObjects.byId(20)==p&&worldObjects.byId(21)==q,
       "next complete worker sample did not restore UID index");
 std::puts("PASS worker-owned native index: immutable UID handoff, stale serial fail-close and no live roster reads");
}
static void testIdleMagnetronAcquisition(){
 reset();sh->magnetronGlobal=1;sh->flags=MagnetronInput;sh->computeApplied=compute::All;
 const auto type=makeType(),victimType=makeType();
 const auto magnet=object(type,2,20),victim=object(victimType,2,21,0x30000,1500,1000);
 const auto weapon=makeWeapon(type,false,true);
 set<bool>(weapon+0x15C,true);set<bool>(get<uint32_t>(weapon+0xAC)+0x15B,true);
 set<int>(type+0x68,100);set<int>(victimType+0x68,100);set<bool>(victim+0x3D5,true);set<int>(victim+0x70,100);
 const auto cell=alloc();set<uint32_t>(cell+0xE4,victim);set<uint32_t>(0x400000+(3*512+5)*4,cell);
 set<int>(magnet+0xAC,5);set<int>(magnet+0xB4,-1);
 vectorAt(0xA8EC78,0x800000,{magnet,victim});seal();
 runtimeDirectActions=true;
 check(enrollGlobalMagnetron(magnet,lastHouse,true)&&nativeCount==1&&nativeOrders[0].progress.hold,
       "idle magnetic unit needed a manual attack before enrollment");
 check(publishPlanningWorld(lastHouse,snap.frame,clockNow)&&planningWorld.intentCount==1&&
       planningWorld.intents[0].global,"idle magnetic enrollment did not reach the planner");
 planner::Planner planner;
 auto orders=planner.step(planningWorld,MagnetronInput,200,300,90);
 check(orders.size()==1&&orders[0].unit==20&&orders[0].target==21&&orders[0].mission==1,
       "idle magnetic task did not acquire its first enemy");
 planner.accepted(orders[0],planningWorld.frame);
 // Observe a real positive-height attachment, release, and then acquire the
 // same sole enemy again without a new click or intent token.
 int sourceIndex=-1,victimIndex=-1;
 for(int i=0;i<planningWorld.count;++i){
  if(planningWorld.actors[i].id==20)sourceIndex=i;
  if(planningWorld.actors[i].id==21)victimIndex=i;
 }
 check(sourceIndex>=0&&victimIndex>=0,"magnetic actors missing from planner world");
 auto&source=planningWorld.actors[sourceIndex];auto&enemy=planningWorld.actors[victimIndex];
 source.mission=1;source.target=21;source.liftTarget=21;source.liftHeight=128;
 enemy.flags|=planner::Manipulated;
 ++planningWorld.frame;planningWorld.tick+=30;
 orders=planner.step(planningWorld,MagnetronInput,200,300,90);
 check(orders.size()==1&&orders[0].unit==20&&orders[0].mission==5,
       "stationary magnetic task did not release its confirmed attachment");
 planner.accepted(orders[0],planningWorld.frame);
 source.mission=5;source.target=source.liftTarget=0;source.liftHeight=0;
 enemy.flags&=~uint32_t(planner::Manipulated);
 ++planningWorld.frame;planningWorld.tick+=30;
 orders=planner.step(planningWorld,MagnetronInput,200,300,90);
 check(orders.size()==1&&orders[0].unit==20&&orders[0].target==21&&orders[0].mission==1,
       "stationary magnetic task lost the sole enemy after release");
 nativeCount=0;advancedObjects.clear();
 for(int mission:{1,2,29}){
  set<int>(magnet+0xB4,mission);
  check(!enrollGlobalMagnetron(magnet,lastHouse),"idle enrollment overrode a queued command");
 }
 set<int>(magnet+0xAC,5);set<int>(magnet+0xB4,-1);set<uint32_t>(magnet+0x514,0x400000);
 check(!enrollGlobalMagnetron(magnet,lastHouse),"idle enrollment overrode a planned route");
 set<uint32_t>(magnet+0x514,0);set<uint32_t>(magnet+0x2B4,victim);
 check(!enrollGlobalMagnetron(magnet,lastHouse),"idle enrollment overrode a native target outside pure infinite mode");
 set<uint8_t>(magnet+0x50C,0);
 check(!enrollGlobalMagnetron(magnet,lastHouse,true),"unclassified current target was treated as automatic");
 set<uint8_t>(magnet+0x50C,1);
 check(enrollGlobalMagnetron(magnet,lastHouse,true),"pure infinite failed to adopt a native Guard target");
 nativeCount=0;advancedObjects.clear();
 set<int>(magnet+0xAC,11);
 check(enrollGlobalMagnetron(magnet,lastHouse,true),"pure infinite failed to adopt an Area Guard target");
 nativeCount=0;advancedObjects.clear();
 set<int>(magnet+0xAC,1);set<uint32_t>(magnet+0x2AC,victim);
 set<uint32_t>(victim+0x2B0,magnet);
 globalMagnetronPauseIndex.add(magnet,20,1);
 check(!enrollGlobalMagnetron(magnet,lastHouse,true),"pending manual gesture was overridden");
 set<int>(magnet+0xB4,2);
 check(!enrollGlobalMagnetron(magnet,lastHouse,true,true),"attached unit overrode a queued move");
 set<int>(magnet+0xB4,-1);
 check(!enrollGlobalMagnetron(magnet,lastHouse,false,true),"non-infinite mode adopted a manual shot");
 check(!enrollGlobalMagnetron(magnet,lastHouse,true,true)&&nativeCount==0,
       "manual Attack without a configured acquisition stance was adopted");
 globalMagnetronPauseIndex.clear();
 nativeCount=0;advancedObjects.clear();
 // A manually queued first shot is not an automatic search, even in the
 // persistent Attack stance. Transfer only after a matching attachment.
 check(unitStanceOverrides.set({magnet,20},lastHouse,match,unitmodes::AttackStance),"manual magnetic stance setup");
 set<uint32_t>(magnet+0x2AC,0);set<uint32_t>(victim+0x2B0,0);
 set<uint32_t>(magnet+0x2B4,0);set<int>(magnet+0xAC,5);set<int>(magnet+0xB4,-1);set<uint8_t>(magnet+0x50C,0);
 check(continueManualInfiniteAttack(magnet,victim,lastHouse)&&nativeCount==1,"manual infinite continuation registration");
 check(panelAttackIntentFlags(nativeOrders[0],lastHouse)&planner::IntentSuspended,"first native manual shot was immediately replaced");
 set<int>(0xA8ED84,snap.frame+20);
 check(panelAttackIntentFlags(nativeOrders[0],lastHouse)&planner::IntentSuspended,"short idle observation stole delayed manual input");
 set<int>(magnet+0xAC,1);set<uint32_t>(magnet+0x2B4,victim);
 check(panelAttackIntentFlags(nativeOrders[0],lastHouse)&planner::IntentSuspended,"elapsed frames stole a still-active manual attack");
 set<uint32_t>(magnet+0x2AC,victim);
 check(panelAttackIntentFlags(nativeOrders[0],lastHouse)&planner::IntentSuspended,"nonreciprocal attachment released manual ownership");
 set<uint32_t>(victim+0x2B0,magnet);
 check(!(panelAttackIntentFlags(nativeOrders[0],lastHouse)&planner::IntentSuspended)&&!nativeOrders[0].manualFirstID&&nativeOrders[0].target==21,
       "confirmed first manual attachment could not resume infinite rotation");
 nativeCount=0;advancedObjects.clear();
 set<uint32_t>(magnet+0x2AC,0);set<uint32_t>(victim+0x2B0,0);
 set<uint32_t>(magnet+0x2B4,0);set<int>(magnet+0xAC,5);
 check(continueManualInfiniteAttack(magnet,victim,lastHouse),"second manual continuation registration");
 const int firstFrame=nativeOrders[0].manualFirstFrame;
 set<int>(0xA8ED84,firstFrame+89);
 check(panelAttackIntentFlags(nativeOrders[0],lastHouse)&planner::IntentSuspended,"manual grace shortened");
 set<int>(0xA8ED84,firstFrame+90);
 check(!(panelAttackIntentFlags(nativeOrders[0],lastHouse)&planner::IntentSuspended)&&!nativeOrders[0].manualFirstID,
       "positively idle manual continuation never resumed");
 nativeCount=0;advancedObjects.clear();unitStanceOverrides.clear();
 runtimeDirectActions=false;
 std::puts("PASS idle, Guard and Area Guard acquisition, manual attachment handoff, sustained magnetic rotation and pending native command protection");
}
static void testOrdinaryStanceAdmission(){
 reset();sh->flags=AdvancedInput;sh->magnetronGlobal=1;
 const auto type=makeType(),opponent=makeType();
 const auto actor=object(type,2,20),enemy=object(opponent,2,21,0x30000,1500,1000);
 makeWeapon(type);
 vectorAt(0xA8EC78,0x800000,{actor,enemy});seal();
 const unitmodes::Identity identity{actor,20};
 check(unitStanceOverrides.set(identity,lastHouse,match,unitmodes::AttackStance),"set ordinary Attack stance");
 auto&stance=*unitStanceOverrides.findMutable(identity,lastHouse,match);
 stance.force=true;
 set<int>(actor+0xAC,5);set<int>(actor+0xB4,1);set<uint32_t>(actor+0x2B4,enemy);set<uint8_t>(actor+0x50C,1);
 panelStanceTick(lastHouse,snap.frame);
 check(nativeCount==1&&nativeOrders[0].global&&nativeOrders[0].mode==planner::OrdinaryMove&&stanceMissions.empty(),
       "native Guard acquired before ordinary stance admission");
 check(panelAttackIntentFlags(nativeOrders[0],lastHouse)==(planner::IntentGlobal|planner::intentStanceFlags(unitmodes::AttackStance)),
       "the first native Guard target should enter the active planner");
 set<uint8_t>(actor+0x50C,0);
 check((panelAttackIntentFlags(nativeOrders[0],lastHouse)&planner::IntentSuspended)!=0,
       "an unclassified existing target must not be treated as automatically acquired");
 nativeOrders[0].attacking=true;nativeOrders[0].target=21;
 check((panelAttackIntentFlags(nativeOrders[0],lastHouse)&planner::IntentSuspended)==0,
       "an accepted matching toolbox target retains automatic ownership");
 nativeCount=0;advancedObjects.clear();manualVersions.change(20,actor,false);
 panelStanceTick(lastHouse,snap.frame);
 clockNow+=600;panelStanceTick(lastHouse,snap.frame+1);
 check(nativeCount==1&&stance.manualWait&&stanceMissions.empty()&&
       (panelAttackIntentFlags(nativeOrders[0],lastHouse)&planner::IntentSuspended),
       "manual Attack must retain ownership after the grace period");
 set<int>(actor+0xB4,-1);set<uint32_t>(actor+0x2B4,0);
 set<int>(actor+0x5C4,29);panelStanceTick(lastHouse,snap.frame+2);
 check(nativeCount==1&&stanceMissions.empty()&&
       (panelAttackIntentFlags(nativeOrders[0],lastHouse)&planner::IntentSuspended),
       "retained route owns the unit as it becomes idle");
 const uint32_t emptyToken=alloc();
 set<uint32_t>(actor+0x514,emptyToken);set<uint32_t>(emptyToken,actor);
 set<int>(emptyToken+0x8C,-1);set<int>(emptyToken+0x90,-1);set<int>(emptyToken+0x94,-1);
 set<int>(actor+0x5C4,-1);panelStanceTick(lastHouse,snap.frame+3);
 check(nativeCount==1&&nativeOrders[0].token==manualVersions.get(20)&&
       panelAttackIntentFlags(nativeOrders[0],lastHouse)==(planner::IntentGlobal|planner::intentStanceFlags(unitmodes::AttackStance))&&!stance.manualWait,
       "ordinary Attack stance must resume with the new manual revision");
 nativeCount=0;advancedObjects.clear();
 const std::pair<int,int> passiveModes[]={{unitmodes::GuardStance,5},{unitmodes::AreaGuardStance,11},{unitmodes::HarmlessStance,23}};
 for(const auto&[mode,mission]:passiveModes){
  stanceMissions.clear();
  check(unitStanceOverrides.set(identity,lastHouse,match,mode),"set native stance");
  unitStanceOverrides.findMutable(identity,lastHouse,match)->manual=manualVersions.get(20);
  set<int>(actor+0xAC,2);set<uint32_t>(actor+0x5A4,0x450000);
  panelStanceTick(lastHouse,snap.frame+4);check(stanceMissions.empty(),"native stance must yield to movement");
  set<int>(actor+0xAC,mission==5?11:5);set<uint32_t>(actor+0x5A4,0);
  panelStanceTick(lastHouse,snap.frame+5);panelStanceTick(lastHouse,snap.frame+6);
  check(stanceMissions==std::vector<int>{mission}&&!nativeCount,"restore the selected native stance once");
  set<int>(actor+0xAC,mission);set<int>(actor+0xB4,-1);
  panelStanceTick(lastHouse,snap.frame+7);
  if(mode==unitmodes::HarmlessStance)check(!nativeCount,"harmless acquired a combat task");
  else{
   check(nativeCount==1&&nativeOrders[0].stance==mode,"stationary stance did not acquire persistent intent");
   check(!(panelAttackIntentFlags(nativeOrders[0],lastHouse)&planner::IntentSuspended),"stationary intent unexpectedly blocked");
   set<uint32_t>(actor+0x2B4,enemy);set<uint8_t>(actor+0x50C,0);
   check(panelAttackIntentFlags(nativeOrders[0],lastHouse)&planner::IntentSuspended,"manual target was adopted");
   set<uint32_t>(actor+0x2B4,0);nativeCount=0;advancedObjects.clear();
  }
 }
 // Inferred guard has no UI override. Only observed native passive
 // authority or an acknowledged toolbox target may pass the execution gate.
 unitStanceOverrides.clear();
 nativeCount=1;auto&inferred=nativeOrders[0];inferred={};
 inferred.id=20;inferred.p=actor;inferred.token=manualVersions.get(20);
 inferred.global=inferred.panelAttack=inferred.implicitStance=true;
 inferred.stance=unitmodes::GuardStance;inferred.implicitAt=clockNow;
 set<int>(actor+0xAC,5);set<int>(actor+0xB4,-1);
 set<uint32_t>(actor+0x2B4,0);
 check(panelAttackIntentFlags(inferred,lastHouse)&planner::IntentSuspended,"inferred guard skipped input grace");
 clockNow+=600;
 check(!(panelAttackIntentFlags(inferred,lastHouse)&planner::IntentSuspended),"default Guard was not admitted without a UI override");
 set<uint32_t>(actor+0x2B4,enemy);set<uint8_t>(actor+0x50C,1);
 check(!(panelAttackIntentFlags(inferred,lastHouse)&planner::IntentSuspended),"passive native target not admitted");
 set<uint8_t>(actor+0x50C,0);
 check(panelAttackIntentFlags(inferred,lastHouse)&planner::IntentSuspended,"unclassified native target was adopted");
 set<uint32_t>(actor+0x2B4,0);set<int>(actor+0xAC,23);
 check(panelAttackIntentFlags(inferred,lastHouse)&planner::IntentSuspended,"default harmless mission was acquired");
 nativeCount=0;advancedObjects.clear();
 std::puts("PASS ordinary Attack adoption, manual ownership, inferred Guard and native stance restoration");
}
static void testIdentitySampleFailure(){
 reset();const auto t=makeType(),carrier=object(t,2,20),passenger=object(t,1,21);
 vectorAt(0xA8EC78,0x800000,{carrier,passenger});
 sh->magnetronGlobal=1;manualVersions.change(21,passenger,false);manualVersions.change(21,passenger,false);
 for(unsigned id=100;id<100+ManualVersions::Size/2;++id)manualVersions.change(id,0,false);
 seal(passenger);
 check(!worldFrameReady&&!refreshWorldIndex(snap.frame)&&!worldObjects.contains(carrier)&&
       !worldObjects.contains(passenger)&&!missingLiveReads&&manualVersions.get(21)==2,
       "incomplete worker UID graph was published or triggered a live roster fallback");
 advance(passenger);
 check(!worldFrameReady&&!refreshWorldIndex(snap.frame)&&!worldObjects.contains(passenger)&&
       !missingLiveReads&&manualVersions.get(21)==2,
       "repeated incomplete graph changed identity/manual state");
 advance();
 check(worldFrameReady&&refreshWorldIndex(snap.frame)&&worldObjects.contains(carrier)&&
       worldObjects.contains(passenger)&&manualVersions.get(21)==2&&!missingLiveReads,
       "complete next worker graph failed to restore index/manual state");
 std::puts("PASS identity sample fail-closed: incomplete graph stays UNKNOWN, no live roster fallback, next complete worker graph recovers");
}

static void testMissionReceiptIncomplete(){
 reset();uint32_t t=makeType(),p=object(t,2,20);set<int>(p+0xAC,0);set<int>(p+0xB4,-1);
 vectorAt(0xA8EC78,0x800000,{p});seal();
 gateway::MissionTicket probe{};probe.receipt.unit=20;probe.object=p;probe.manualVersion=manualVersions.get(20);
 auto observed=observeMissionReceipt(probe);
 check(observed.valid&&observed.mission==0&&observed.queued==-1,"complete mission 0 observation rejected");
 // Native receipt must not treat an unreadable mission as a zero-value mission.
 for(uint32_t off:{0x10u,0xACu,0xB4u,0x11Cu}){
  missingPage=(p+off)&~4095u;denyLivePage=true;
  check(!observeMissionReceipt(probe).valid,"missing UID/mission/queue/carrier yielded a valid native receipt");
  denyLivePage=false;missingPage=0;
 }
 // A recycled pointer or a new player revision must never acknowledge the
 // original event, even though all mission fields are readable.
 set<uint32_t>(p+0x10,21);
 check(!observeMissionReceipt(probe).valid,"receipt accepted a recycled actor");
 set<uint32_t>(p+0x10,20);
 manualVersions.change(20);
 check(!observeMissionReceipt(probe).valid,"receipt accepted manual takeover");
 probe.manualVersion=manualVersions.get(20);
 check(observeMissionReceipt(probe).valid,"valid original identity was not recovered");
 gateway::MissionObserver<4> observer;
 gateway::MissionState before{true,2,-1,0};
 const uint32_t ticket=observer.record(match,20,0,0,snap.frame,clockNow,before,taskarbiter::Owner::Dodge,p,manualVersions.get(20));
 check(ticket&&observer.pending(),"cannot start receipt observer");
 missingPage=p&~4095u;denyLivePage=true;
 unsigned received=0;
 check(observer.pollWithIdentityReceipts(match,snap.frame+1,clockNow+16,[](const gateway::MissionTicket&t){return observeMissionReceipt(t);},
    [&](const gateway::Receipt&){++received;})==0&&observer.pending()&&!received,"missing page acknowledged native order");
 denyLivePage=false;missingPage=0;
 check(observer.pollWithIdentityReceipts(match,snap.frame+2,clockNow+32,[](const gateway::MissionTicket&t){return observeMissionReceipt(t);},
    [&](const gateway::Receipt&){++received;})==1&&!observer.pending()&&received==1,"complete native mission did not resolve receipt");
 std::puts("PASS native mission receipts: missing UID/mission/queue/carrier never acknowledges default-zero mission");
}
static void testLeasesNeedCompleteIdentityNotSecondLiveRead(){
 reset();const uint32_t type=makeType(),p=object(type,2,20);vectorAt(0xA8EC78,0x800000,{p});seal();
 check(actorLeaseArbiter.record(match,snap.frame,20,p,manualVersions.get(20),taskarbiter::Owner::Dodge,77),"cannot seed original automatic lease");
 // The live roster has already produced a complete indexed UID. A second
 // readWorldByID may nevertheless fail between the producer and sweep.
 missingPage=p&~4095u;denyLivePage=true;
 check(!worldByID(20),"fixture did not reproduce double live UID failure");
 check(persistentCombatIdentity(p,20,lastHouse),"failed live UID read erased the persistent stance");
 const unsigned attempted=liveReads;
 sweepActiveLeases(snap.frame);
 check(actorLeaseArbiter.find(20)>=0&&liveReads==attempted,"secondary UID failure released valid automatic lease or read live again");
 denyLivePage=false;missingPage=0;
 set<uint32_t>(p+0x10,22);
 check(!persistentCombatIdentity(p,20,lastHouse),"verified UID replacement retained the stance");
 set<uint32_t>(p+0x10,20);
 set<bool>(p+0x81,true);
 check(persistentCombatIdentity(p,20,lastHouse),"temporary limbo erased the stance");
 set<bool>(p+0x81,false);
 manualVersions.change(20,p,false);sweepActiveLeases(snap.frame);
 check(actorLeaseArbiter.find(20)<0,"explicit manual revision must still release lease");
 manualVersions.clear();check(actorLeaseArbiter.record(match,snap.frame,20,p,0,taskarbiter::Owner::Dodge,79),"cannot seed replacement lease");
 vectorAt(0xA8EC78,0x800000,{});advance();sweepActiveLeases(snap.frame);
 check(actorLeaseArbiter.find(20)<0,"complete index absence must retire old lease");
 std::puts("PASS shared automatic lease sweep: unknown second UID does not retire ownership; manual and complete absence do");
}
static void testUnload(){
 reset();uint32_t type=makeType(),bt=makeType(),p=object(type,1,20),target=object(bt,3,30,0x30000);set<bool>(type+0xEC3,true);sh->flags=SmartUnloadOrders;enterResult=9;vectorAt(0xA8EC78,0x800000,{p,target});seal();
 UnloadPassenger r{};r.p=p;r.id=20;r.job=1;r.mode=0;r.carrierType=bt;r.frame=r.landedFrame=snap.frame;r.x=r.y=1000;static unloadcompute::Input input;input.count=input.targetCount=0;
 check(collectUnloadSource(input,r,lastHouse,snap.frame)&&input.count==1&&input.targetCount==1&&input.actions[0][0]==uint8_t(9|64),"unload specialist query capture");check(nativeCalls==1,"unload native query lost");check(unloadSourceCurrent(r,input.sources[0],lastHouse,snap.frame),"unload valid live source rejected");
 // A completed sealed sample does not imply later native fields remain
 // readable. Failed live source or specialist type reads cannot admit orders.
 missingPage=p&~4095u;denyLivePage=true;
 check(!unloadSourceCurrent(r,input.sources[0],lastHouse,snap.frame),
       "unload accepted a missing live mission/owner/UID page at final admission");
 denyLivePage=false;missingPage=type&~4095u;denyLivePage=true;
 check(!unloadSourceCurrent(r,input.sources[0],lastHouse,snap.frame),
       "unload accepted unreadable specialist flags at final admission");
 denyLivePage=false;missingPage=missingLiveReads=0;
 check(unloadSourceCurrent(r,input.sources[0],lastHouse,snap.frame),
       "unload final admission did not recover after missing live pages");
 set<int>(p+0xAC,2);check(!unloadSourceCurrent(r,input.sources[0],lastHouse,snap.frame),"unload local apply would accept later mission");
 r.carrier=0x980000;
 set<int>(p+0xAC,7);set<uint32_t>(p+0x5A4,r.carrier);seal();
 r.exitWait.observe(true,r.x,r.y,clockNow-unloadfollowup::ExitWait::StallMs);
 r.exitWait.observe(true,r.x,r.y,clockNow);
 input.count=0;
 check(collectUnloadSource(input,r,lastHouse,snap.frame)&&input.sources[0].view.mission==0&&
       unloadSourceCurrent(r,input.sources[0],lastHouse,snap.frame),
       "stalled landed passenger cannot run its follow-up through the native gateway");
 set<uint32_t>(p+0x5A4,r.carrier+0x2000);
 check(!unloadSourceCurrent(r,input.sources[0],lastHouse,snap.frame),
       "a new boarding destination must invalidate an already captured follow-up");
 const auto queries=nativeCalls;set<uint32_t>(p+0x10,44);r.id=44;check(!collectUnloadSource(input,r,lastHouse,snap.frame)&&input.count==1&&nativeCalls==queries,"unload combined a new job identity with old sampled fields");r.id=20;set<uint32_t>(p+0x10,20);
 advance(target);const int before=input.count;check(!collectUnloadSource(input,r,lastHouse,snap.frame)&&input.count==before,"unload missing target published partial source");check(!missingLiveReads,"unload missing target fell back live");
 std::puts("PASS unload raw facts/native legality split, source-current guard and failed-source retention");
}
static void testPlanning(){
 // This test covers the read-only Host projection path, not Runtime action planning.
 reset();sh->computeApplied=0;uint32_t type=makeType(),targetType=makeType(),p=object(type,2,20),q=object(targetType,2,30,0x30000,1200,1000),weapon=makeWeapon(type);nativeOrders[0]={20,0,0,planner::OrdinaryMove,false,p};nativeCount=1;sh->flags=AdvancedInput;vectorAt(0xA8EC78,0x800000,{p,q});seal();
 check(publishPlanningWorld(lastHouse,snap.frame,clockNow)&&planningWorld.count==2&&planningWorld.actors[0].x==1000,"planning raw capture");check(liveReads==0,"planning pure projection read live");const auto seq=sh->worldSeq;
 advance(p);check(!publishPlanningWorld(lastHouse,snap.frame,clockNow)&&sh->worldSeq==seq&&planningWorld.actors[0].x==1000,"incomplete planning input replaced world");check(!missingLiveReads,"planning missing source fell back live");
 set<bool>(weapon+0x15C,true);set<bool>(get<uint32_t>(weapon+0xAC)+0x15B,true);set<uint32_t>(p+0x2AC,q);sh->magnetronDrop=1;sh->nativeCombatQueries=1;
 sh->flags|=AutoOreReturn;set<bool>(type+0xE0E,true);set<int>(type+0x800,20);set<int>(p+0xAC,2);advance();
 nativeMutation=[&]{++inputSerial;manualVersions.change(20,p,true);};
 check(publishPlanningWorld(lastHouse,snap.frame,clockNow)&&nativeCalls>=1,"planning native enrichment missing");
 check(planningSerial==planningWorld.inputSerial&&planningSerial!=inputSerial,"planning publication swallowed a newer input generation");
 check(manualVersions.oreState[manualVersions.slot(20)]==1,"old sealed mission confirmed a newer manual pause");
 check(publishPlanningWorld(lastHouse,snap.frame,clockNow)&&manualVersions.oreState[manualVersions.slot(20)]==1,"same-frame reprojection confirmed a newer manual pause");
 std::puts("PASS planning staging publication, missing-frame retention and native enrichment boundaries");
}
static void testRepair(){
 reset();uint32_t type=makeType(),other=makeType(),a=object(type,3,20),b=object(type,3,21),c=object(type,3,22),d=object(other,3,23);
 set<int>(type+0xA0,200);set<uint8_t>(type+0x157A,1);set<int>(other+0xA0,200);set<bool>(b+0x6E8,true);pendingRepairs.queued(22,c);
 vectorAt(0xA8EB40,0x840000,{a,b,c,d});sh->computeApplied=1u<<compute::Repair;seal();
 set<int>(a+0x6C,200);set<uint8_t>(type+0x157A,0);
 check(collectRepairs(lastHouse,clockNow)==1&&repairCount==1&&repairOrders[0].id==20,"repair internal sealed candidates");check(!liveReads&&!hostNotifies,"repair internal collector escaped sample");
 repairAt=1;repairCursor=3;advance(a);check(collectRepairs(lastHouse,clockNow)==-6&&repairCount==1&&repairAt==1&&repairCursor==3&&repairOrders[0].id==20,"repair missing sample cleared internal candidates");check(!missingLiveReads,"repair missing page fell back live");
 set<int>(a+0x6C,100);set<uint8_t>(type+0x157A,1);advance();sh->computeApplied=0;
 check(collectRepairs(lastHouse,clockNow)==-30&&repairCalculationPending&&sh->repairInput.count==3&&sh->repairInput.items[0].id==20&&sh->repairInput.items[1].view.alreadyRepairing&&sh->repairInput.items[2].view.issuedRecently,"repair Host publication facts");
 const auto task=sh->repairTask;const auto notices=hostNotifies;const auto started=repairCalculationStarted;const auto published=sh->repairInput;
 repairCount=2;repairAt=1;repairCursor=5;repairOrders[0].id=70;repairOrders[1].id=71;advance(type);
 check(collectRepairs(lastHouse,clockNow,true)==-6&&repairCount==2&&repairAt==1&&repairCursor==5&&repairOrders[0].id==70&&repairOrders[1].id==71,"repair missing refresh cleared candidate IDs");
 check(sh->repairTask==task&&hostNotifies==notices&&repairCalculationStarted==started&&repairCalculationPending&&!std::memcmp(&published,&sh->repairInput,sizeof published)&&repairFrames.find(task),"repair missing refresh replaced Host input or history");
 worldFrameReady=false;check(collectRepairs(lastHouse,clockNow,true)==-6&&sh->repairTask==task&&repairCount==2,"repair absent sample published empty work");
 std::puts("PASS repair internal/Host outputs, pending-toggle facts and failed refresh retention");
}
static void testDodgeThreatIndex(){
 static dodgecompute::ThreatIndex index;index.clear();
 check(index.add(100,4)&&index.add(200,2)&&index.add(100,2)&&index.add(200,5)&&index.add(300,1)&&index.add(100,0),"threat index admission");
 index.seal();int seen[8]{},count=0;
 index.visit(100,200,[&](int n){seen[count++]=n;return true;});
 check(count==4&&seen[0]==0&&seen[1]==2&&seen[2]==4&&seen[3]==5,"threat index must preserve collection order and deduplicate two keys");
 count=0;index.visit(100,100,[&](int n){seen[count++]=n;return count<2;});
 check(count==2&&seen[0]==0&&seen[1]==2,"same-key query or threat cap");
 count=0;index.visit(400,500,[&](int){++count;return true;});check(!count,"unrelated threats visited");
 index.clear();index.seal();index.visit(100,200,[&](int){++count;return true;});check(!count,"old threats survived callback reset");
 std::puts("PASS ordered native dodge index, duplicate keys, cap and callback reset");
}
static void testRuntimeEmptyCombatCadence(){
 reset();sh->computeApplied=compute::All;sh->flags=AdvancedInput;
 const uint32_t type=makeType(),p=object(type,2,20),rules=alloc();
 makeWeapon(type);set<uint32_t>(0x8871E0,rules);set<int32_t>(rules+0xE04,13);set<int32_t>(rules+0xE08,9);
 nativeOrders[0]={20,0,0,planner::OrdinaryMove,true,p};
 auto&o=nativeOrders[0];o.stance=unitmodes::GuardStance;nativeCount=1;
 worldObjects.unbind();worldObjects.clear();worldObjects.add(p,20);
 runtimeDirectActions=true;
 auto w=std::make_unique<planner::World>();w->match=match;w->frame=100;w->count=1;
 auto&a=w->actors[0];a.id=20;a.sourcePointer=p;a.flags=planner::Own;a.mission=5;a.queued=-1;
 collectCombatProbes(*w,true);
 check(a.combatFirst==0&&a.combatCount==0&&o.emptyScan.completed&&o.emptyScan.delay==2,
       "Runtime empty acquisition did not use accelerated current Rules delay");
 a.combatFirst=-1;++w->frame;collectCombatProbes(*w,true);
 check(a.combatFirst==-1,"completed-empty source scanned again before its deadline");
 // A live task transition cancels throttling rather than pausing a shot.
 a.target=30;a.mission=1;collectCombatProbes(*w,true);
 check(a.combatFirst==0&&!o.emptyScan.initialized,"active attack was throttled");
 sh->advancedScanHz=10;w->tick=1000;++w->frame;a.combatFirst=-1;collectCombatProbes(*w,true);
 check(a.combatFirst==0&&o.activeScan.complete,"active scan failed after frequency change");
 a.combatFirst=-1;w->tick+=20;++w->frame;collectCombatProbes(*w,true);
 check(a.combatFirst==-1,"active attack rescanned before the configured deadline");
 a.combatFirst=-1;w->tick+=80;++w->frame;collectCombatProbes(*w,true);
 check(a.combatFirst==0,"active target was not reconsidered at its deadline");
 a.target=0;a.mission=5;a.combatFirst=-1;++w->frame;collectCombatProbes(*w,true);
 check(a.combatFirst==0&&o.emptyScan.completed,"lost target did not re-enter acquisition immediately");
 a.combatFirst=-1;w->frame+=int(o.emptyScan.delay);collectCombatProbes(*w,true);
 check(a.combatFirst==0&&o.emptyScan.last==uint32_t(w->frame),"due acquisition failed to rescan");
 a.combatFirst=-1;++o.token;++w->frame;collectCombatProbes(*w,true);
 check(a.combatFirst==0&&o.emptyScan.key.revision==o.token,"new input inherited old scan deadline");
 // Host-consumed direct publications use the same Runtime-owned clock.
 sh->computeApplied=0;a.target=30;a.mission=1;a.combatFirst=-1;++w->frame;w->tick+=100;
 collectCombatProbes(*w,true,nullptr,nullptr,true);
 check(a.combatFirst==0&&o.activeScan.complete,"direct Host publication missed active scan");
 a.combatFirst=-1;++w->frame;w->tick+=20;collectCombatProbes(*w,true,nullptr,nullptr,true);
 check(a.combatFirst==-1,"direct Host publication bypassed active scan cadence");
 a.combatFirst=-1;++w->frame;w->tick+=80;collectCombatProbes(*w,true,nullptr,nullptr,true);
 check(a.combatFirst==0,"direct Host publication did not reconsider at deadline");
 runtimeDirectActions=false;
 std::puts("PASS direct Runtime completed-empty combat cadence and active-target bypass");
}
static void testMovingCaptureWiring(){
 reset();sh->computeApplied=compute::All;runtimeDirectActions=true;worldFrameCommandWorker.active=false;
 sh->advancedPriority=targetselection::MovingAcquisitionFlag;
 const uint32_t type=makeType(),p=object(type,2,20,lastHouse,8192,8192);
 makeWeapon(type);set<int>(p+0xAC,2);
 const uint32_t cell=alloc();set<short>(cell+0x24,40);set<short>(cell+0x26,40);
 set<uint32_t>(0x400000+(40*512+40)*4,cell);set<uint32_t>(p+0x5A4,cell);
 vectorAt(0xA8EC78,0x800000,{p});
 static int callbacks=0;
 const auto eligible=+[](uint32_t,uint32_t,int k,uint32_t){return k==2;};
 const auto due=+[](const planner::Actor&a){++callbacks;return a.id==20;};
 static bool scanned[planner::MaxActors]{};
 for(int nativeBit:{0,1}){
  sh->nativeCombatQueries=nativeBit;callbacks=0;
  check(refreshWorldIndex(snap.frame)&&publishPlanningWorld(lastHouse,snap.frame,clockNow,true,eligible,due,scanned),
        "ordinary move did not publish independently of the selector option");
  check(callbacks==1&&planningWorld.count==1&&scanned[0]&&planningWorld.actors[0].combatFirst>=0,
        "ordinary Move's probe callback was missing from raw/native selection lane");
  ++snap.frame;clockNow+=16;set<int>(0xA8ED84,snap.frame);
 }
 // A non-null unresolved target is not an observed removal of a target.
 const uint32_t unknown=alloc();set<uint32_t>(p+0x2B4,unknown);
 check(refreshWorldIndex(snap.frame)&&publishPlanningWorld(lastHouse,snap.frame,clockNow,true,eligible,due,scanned),
       "unresolved source publication");
 check(planningWorld.actors[0].combatFirst==planner::UnknownCommandObservation&&!scanned[0],
       "non-null unresolved source target became an empty successful scan");
 runtimeDirectActions=false;
 std::puts("PASS ordinary Move callbacks with raw/native selector, unresolved source protection");
}
static void testDirectCombatDodge(){
 reset();sh->computeApplied=compute::All;sh->flags=AdvancedInput;sh->dodgeEnabled=1;
 const uint32_t type=makeType(),airType=makeType(),p=object(type,2,20),
  target=object(type,2,30,0x30000,1200,1000),owner=object(airType,0,21,0x30000),bullet=alloc();
 makeWeapon(type);nativeOrders[0]={20,0,0,planner::OrdinaryMove,false,p};nativeCount=1;
 // Weapon compatibility alone is no longer sufficient for the live veto.
 set<int>(type+0x68,100);set<bool>(target+0x3D5,true);set<int>(target+0x70,100);
 set<uint32_t>(bullet,0x7E46E4);set<uint32_t>(bullet+0x10,50);set<int>(bullet+0x6C,25);
 set<bool>(bullet+0x90,true);set<uint32_t>(bullet+0xB0,owner);set<uint32_t>(bullet+0x10C,p);
 set<int>(bullet+0x140,1000);set<int>(bullet+0x144,1000);set<double>(bullet+0xE8,5.);
 vectorAt(0xA8EC78,0x800000,{target,p,owner});vectorAt(0xA8ED40,0x810000,{bullet});
 // Model the dispatcher-local native index without copying a single page.
 worldObjects.unbind();worldObjects.clear();worldObjects.add(p,20);worldObjects.add(target,30);worldObjects.add(owner,21);
 worldframe::Key key{};key.match=match;key.frame=snap.frame;key.house=lastHouse;key.tick=clockNow;
 worldFrame.resetBoundary(key);check(worldFrame.seal(),"direct combat boundary");
 worldFrameReady=worldFrameBoundaryOnly=runtimeDirectActions=true;runtimeWorldDemands.clear();runtimeDemandBits.fill(0);
 // Emulate the current native roster proof (the worker remains a fixture
 // seam for the other cases). No graph is available on this boundary.
 indexedFrame=snap.frame;indexedCount=3;indexedVehicleHouse=lastHouse;indexedGlobalVehicles=false;
 check(advancedTargetInRange(20,lastHouse),"native movement range recheck required full graph");
 set<int>(target+0xAC,23);
 check(!advancedTargetInRange(20,lastHouse),"in-range NoThreat target blocked movement");
 set<int>(target+0xAC,5);
 nativeOrders[0].global=true;nativeOrders[0].stance=unitmodes::AttackStance;
 check(!advancedTargetInRange(20,lastHouse),"native ranking accidentally inherited custom range priority");
 nativeOrders[0].global=false;
 check(liveRetailAcquisitionProbe(p,target,lastHouse,RetailProbeGuard).flags&planner::RetailCandidate,
       "known live Guard threat was rejected");
 set<int>(target+0x9C,5608);set<int>(type+0x5B8,6000);sh->advancedRangeCells=0;
 const auto ordinary=liveRetailAcquisitionProbe(p,target,lastHouse,RetailProbeAttack);
 check((ordinary.flags&planner::RetailCandidate)&&(ordinary.flags&planner::InAcquisitionRange)&&!(ordinary.flags&planner::InWeaponRange),
       "ordinary Attack pursuit incorrectly used the custom acquisition padding");
 check(!(liveRetailAcquisitionProbe(p,target,lastHouse,RetailProbeGuard).flags&planner::RetailCandidate),"Guard pursued beyond weapon range");
 check(!(liveRetailAcquisitionProbe(p,target,lastHouse,RetailProbeAdvancedMove).flags&planner::RetailCandidate),"advanced pursuit ignored configured route padding");
 set<int>(type+0x5B8,0);set<int>(target+0x9C,4500);set<int>(target+0xA0,4500);
 const auto defaultSearch=liveRetailAcquisitionProbe(p,target,lastHouse,RetailProbeAttack);
 check((defaultSearch.flags&planner::RetailCandidate)&&!(defaultSearch.flags&planner::InWeaponRange),
       "default Attack stance collapsed to weapon-range-only Guard inside the scan ring");
 set<int>(target+0x9C,1200);set<int>(target+0xA0,1000);
 check(worldFrame.pages.size()==0&&runtimeWorldDemands.empty(),"native range recheck registered graph dependencies");
 int a=0,b=0;
 const auto initialSequence=sh->worldSeq;
 const auto initialSharedFrame=sh->world.frame;
 check(publishPlanningWorld(lastHouse,snap.frame,clockNow,true)&&planningWorld.count>=2&&planningWorld.actors[0].id==20&&planningWorld.actors[0].x==1000&&planningWorld.actors[1].id==30,
       "native planner required a copied graph");
 check(sh->worldSeq==initialSequence&&sh->world.frame==initialSharedFrame,
       "all-Runtime local publication needlessly copied the Host mailbox");
 // A legacy Host consumer still tracking work can arrive on the same frame.
 sh->plannerTracking=AdvancedInput;
 check(publishPlanningWorld(lastHouse,snap.frame,clockNow,true)&&sh->worldSeq==initialSequence+2&&
       sh->world.frame==snap.frame&&sh->world.count==planningWorld.count&&sh->world.actors[0].id==20,
       "Host tracking did not restore same-frame mailbox publication");
 sh->plannerTracking=0;
 const auto hostSequence=sh->worldSeq;
 check(collectDodgeThreats()&&collectDodgeInput(lastHouse,snap.frame,clockNow,a,b)&&dodgeInput.count==1&&dodgeInput.sources[0].shots[0]==50,
       "native dodge required a copied graph");
 reversedodge::Point delta{};
 check(collectReverseTargets(dodgeThreatRefs[0],lastHouse,delta)&&reverseTargetCount==1&&reverseTargets[0].id==20,
       "native reverse targets required a copied graph");
 ++snap.frame;clockNow+=16;set<int>(0xA8ED84,snap.frame);set<int>(p+0x9C,1100);set<uint32_t>(bullet+0x10,51);
 check(publishPlanningWorld(lastHouse,snap.frame,clockNow,true)&&planningWorld.frame==snap.frame&&planningWorld.actors[0].x==1100,
       "native planner did not use current game frame");
 check(sh->worldSeq==hostSequence,"local-only frame republished stale Host work");
 check(collectDodgeThreats()&&collectDodgeInput(lastHouse,snap.frame,clockNow,a,b)&&dodgeInput.sources[0].shots[0]==51,
       "native dodge reused old projectile facts");
 check(worldFrame.pages.size()==0&&runtimeWorldDemands.empty()&&!sampleReadDepth,
       "direct tactical collectors copied pages or registered dependencies");
 // Retiring the final native planning task must publish an empty world
 // without touching the Techno vector, including if the old roster is gone.
 sh->flags=0;sh->runtimeTracking=AdvancedInput;nativeCount=0;
 ++snap.frame;clockNow+=16;set<int>(0xA8ED84,snap.frame);
 const auto emptyRosterReads=liveRosterReads;
 check(publishPlanningWorld(lastHouse,snap.frame,clockNow,true)&&planningWorld.count==0&&planningWorld.intentCount==0,
       "empty native planning publication could not drain old actors");
 check(liveRosterReads==emptyRosterReads&&sh->worldSeq==hostSequence,
       "empty native planning publication read the Techno roster or copied Host mailbox");
 runtimeDirectActions=worldFrameBoundaryOnly=worldFrameReady=false;
 std::puts("PASS direct native combat and dodge collectors without copied world pages");
}
static void testNativeRosterObservation(){
 reset();
 runtimeDirectActions=true;worldFrameCommandWorker.active=false;sh->computeApplied=compute::All;sh->dodgeEnabled=1;
 const uint32_t type=makeType(),enemyType=makeType();
 const uint32_t infantry=object(type,1,21),vehicle=object(type,2,22),enemy=object(enemyType,2,23,0x30000,1200,1000);
 const uint32_t replacement=object(enemyType,2,24,0x30000,1400,1000);
 set<int>(type+0x5E0,5);set<double>(type+0x388,4.);set<double>(type+0x380,1.);
 vectorAt(0xA8EC78,0x800000,{enemy,infantry,vehicle});
 check(refreshWorldIndex(snap.frame)&&liveTechnoItemReads==1,"native identity index did not batch the Techno entries");
 Vec all{};check(sampleRoster(0xA8EC78,all),"native roster header");
 const auto headerReads=readRequests;
 Vec sharedHeader{};check(sampleRoster(0xA8EC78,sharedHeader)&&sharedHeader.items==all.items&&sharedHeader.count==all.count&&readRequests==headerReads,
       "same-observation collectors repeated the roster header");
 check(!sampleRoster(0xA8EC78,sharedHeader,2)&&readRequests==headerReads,"shared header bypassed caller count limit");
 const auto ground=nativeRosterView(all,NativeRosterGroup::Ground);
 check(ground&&ground.count==3,"native ground projection rejected current membership");
 check(collectDodgeThreats()&&collectUnloadTargets(lastHouse,snap.frame)&&unloadSampleTargetCount==1,
       "multiple collectors could not use the current roster");
 cooperative::Input input;
 cooperative::Request request{};
 request.serial=1;request.match=match;request.pointerRequest=1;request.target=22;request.type=type;
 request.mode=cooperative::Enter;request.count=1;request.sources[0]={21,0};
 request.viewWidth=640;request.viewHeight=480;
 check(collectCooperativeInput(request,{},input)&&input.units.size()==1&&input.targets.size()==1&&input.targets[0].id==22,
       "native cooperative reader lost its target or source identity");
 check(refreshWorldIndex(snap.frame)&&liveTechnoItemReads==1,"overlapping collectors repeated the pointer array read");
 const auto* before=nativeRosterBasic(ground,0,BasicPosition|BasicMissions);
 check(before&&before->x==1200&&before->mission==5,"initial position or mission observation");
 set<int>(enemy+0x9C,1300);set<int>(enemy+0xAC,7);
 nativeBoundary();
 check(!nativeRosterBasic(ground,0,BasicPosition),"a native call left an old observation accessible");
 const auto beforeHeaderRetry=readRequests;
 check(sampleRoster(0xA8EC78,sharedHeader)&&readRequests==beforeHeaderRetry+1,"native boundary failed to retire collector header");
 const auto current=nativeRosterView(all,NativeRosterGroup::Ground);
 const auto* after=nativeRosterBasic(current,0,BasicPosition|BasicMissions);
 check(after&&after->x==1300&&after->mission==7&&liveTechnoItemReads==2,"post-call observation did not refresh precisely once");
 nativeBoundary();vectorAt(0xA8EC78,0x800000,{replacement,infantry,vehicle});
 check(!nativeRosterView(all),"same-count pointer replacement kept the old roster live");
 check(refreshWorldIndex(snap.frame)&&worldByID(24)==replacement&&!worldByID(23),"native identity index did not rebuild after replacement");
 nativeBoundary();vectorAt(0xA8EC78,0x800000,{enemy,infantry,vehicle});
 const auto reads=liveTechnoItemReads;
 check(refreshWorldIndex(snap.frame)&&worldByID(23)==enemy&&!worldByID(24)&&liveTechnoItemReads==reads+1,
       "same-frame identity rebuild repeated the pointer array read after finding a replacement");
 nativeBoundary();set<int>(0xA8EC78+16,-1);
 check(!sampleRoster(0xA8EC78,sharedHeader),"malformed roster accepted");
 set<int>(0xA8EC78+16,3);
 check(sampleRoster(0xA8EC78,sharedHeader)&&sharedHeader.count==3,"failed same-observation roster did not retry");
 runtimeDirectActions=false;worldFrameCommandWorker.active=true;
 std::puts("PASS native roster array and headers shared across collectors; engine boundary and same-count replacement refresh identities and mutable facts");
}
static void testDirectMissileLoad(){
 reset();sh->computeApplied=compute::All;
 const uint32_t type=makeType(),airType=makeType(),p=object(type,2,20),q=object(airType,0,40,0x30000,1300,1000);
 const uint32_t weapon=makeWeapon(type);set<int>(type+0x808,1);set<bool>(airType+0xD68,true);set<int>(q+0xA4,200);sh->missileScope=0;
 vectorAt(0xA8EC78,0x800000,{p,q});
 worldObjects.unbind();worldObjects.clear();worldObjects.add(p,20);worldObjects.add(q,40);
 worldframe::Key key{};key.match=match;key.frame=snap.frame;key.house=lastHouse;key.tick=clockNow;
 worldFrame.resetBoundary(key);check(worldFrame.seal(),"direct missile boundary");
 worldFrameReady=worldFrameBoundaryOnly=runtimeDirectActions=true;
 runtimeWorldDemands.clear();runtimeDemandBits.fill(0);
 int sc=0,tc=0,mc=0;
 check(collectMissileInput(lastHouse,snap.frame,clockNow,sc,tc,mc)&&missileInput.count==1&&missileInput.targetCount==1&&missileInput.edges[0][0].damage==40,"native missile required copied pages");
 const auto distance=missileInput.edges[0][0].distance;
 set<int>(q+0x9C,1700);
 check(collectMissileInput(lastHouse,snap.frame,clockNow,sc,tc,mc)&&missileInput.edges[0][0].distance!=distance,"native missile reused old target coordinates");
 // A target outside the firing circle can still be inside acquisition.
 // Keep the exact inclusive advance boundary, and the still-valid cached
 // weapon range even if fresh type metadata changes in this callback.
 set<int>(q+0xA4,0);set<int>(q+0x9C,1000+4096+missilecompute::AdvanceLeash);
 check(collectMissileInput(lastHouse,snap.frame,clockNow,sc,tc,mc)&&missileInput.edges[0][0].damage==40&&!missileInput.edges[0][0].close,
       "AA spatial screening lost exact advance boundary");
 set<int>(weapon+0xB4,2048);
 check(collectMissileInput(lastHouse,snap.frame,clockNow,sc,tc,mc)&&missileInput.edges[0][0].damage==40,
       "AA spatial screening lost cached-range acquisition");
 set<int>(q+0x9C,1000+4096+missilecompute::AdvanceLeash+1);
 check(collectMissileInput(lastHouse,snap.frame,clockNow,sc,tc,mc)&&missileInput.edges[0][0].damage==0,
       "AA spatial screening admitted a distant target");
 check(runtimeWorldDemands.empty()&&worldFrame.pages.size()==0&&!sampleReadDepth,"native missile registered page requests");
 runtimeDirectActions=worldFrameBoundaryOnly=worldFrameReady=false;
 setupLoad(0);const int legacy=autoLoad(lastHouse);const auto expected=assignments;
 setupLoad(0);worldObjects.unbind();worldObjects.clear();
 Vec all=vec(0xA8EC78);for(int n=0;n<all.count;++n){const auto p=item(all,n);if(p)worldObjects.add(p,get<uint32_t>(p+0x10));}
 key.match=match;key.frame=snap.frame;key.house=lastHouse;key.tick=clockNow;
 worldFrame.resetBoundary(key);check(worldFrame.seal(),"direct boarding boundary");
 worldFrameReady=worldFrameBoundaryOnly=runtimeDirectActions=true;
 runtimeWorldDemands.clear();runtimeDemandBits.fill(0);
 check(autoLoad(lastHouse)==legacy&&assignments==expected&&!assignments.empty(),"native boarding changed assignment or required a copied graph");
 check(runtimeWorldDemands.empty()&&worldFrame.pages.size()==0&&!sampleReadDepth,"native boarding registered page requests");
 runtimeDirectActions=worldFrameBoundaryOnly=worldFrameReady=false;
 std::puts("PASS direct missile and boarding collectors without world copies");
}
static void testDirectRuntimeRepair(){
 reset();const uint32_t type=makeType(),p=object(type,3,20);
 set<int>(type+0xA0,200);set<uint8_t>(type+0x157A,1);
 set<int>(p+0x6C,100);vectorAt(0xA8EB40,0x840000,{p});
 sh->computeApplied=1u<<compute::Repair;
 worldframe::Key key{};key.match=match;key.frame=snap.frame;key.house=lastHouse;key.tick=clockNow;
 worldFrame.resetBoundary(key);check(worldFrame.seal(),"direct boundary seal");
 worldFrameReady=worldFrameBoundaryOnly=true;runtimeDirectActions=true;
 runtimeWorldDemands.clear();runtimeDemandBits.fill(0);
 {SampleReadScope legacy;check(!legacy,"unmigrated collector accepted direct boundary");}
 check(collectRepairs(lastHouse,clockNow)==1&&repairOrders[0].id==20&&liveReads&&!hostNotifies,
       "direct repair did not collect native facts");
 set<int>(p+0x6C,200);
 check(collectRepairs(lastHouse,clockNow)==0,"direct repair reused stale object fields");
 set<int>(p+0x6C,100);
 check(collectRepairs(lastHouse,clockNow)==1,"direct repair missed native change");
 // Native scalar access does not emulate snapshot missing-page behavior.
 // Keep the single bounded roster admission check before traversing objects.
 set<int>(0xA8EB40+16,16385);
 check(collectRepairs(lastHouse,clockNow)==-6&&repairCount==1&&repairOrders[0].id==20,
       "invalid native roster destroyed previous candidate list");
 check(runtimeWorldDemands.empty()&&worldFrame.pages.size()==0&&!sampleReadDepth,
       "direct collector copied pages, created dependencies or leaked scope");
 runtimeDirectActions=false;
 check(collectRepairs(lastHouse,clockNow)==-6,"direct collector escaped dispatcher admission");
 worldFrameBoundaryOnly=false;worldFrameReady=false;
 std::puts("PASS direct repair: native changes, invalid roster retention, explicit admission and zero copied pages");
}
struct OreFixture {uint32_t miner,type,refinery,refineryType,links,resource,distant;};
static uint32_t resource(int x,int y){uint32_t cell=alloc();set<int16_t>(cell+0x24,int16_t(x));set<int16_t>(cell+0x26,int16_t(y));set<int>(cell+0x44,0);set<int>(cell+0xEC,0);set<uint32_t>(0x400000+uint32_t(y*512+x)*4,cell);return cell;}
static OreFixture setupOre(){
 reset();sh->flags=AutoOreReturn;OreFixture f{};f.type=makeType();f.refineryType=makeType();f.miner=object(f.type,2,20,lastHouse,51*256,62*256);f.refinery=object(f.refineryType,3,30,lastHouse,50*256,60*256);f.links=alloc();
 set<bool>(f.type+0xE0E,true);set<int>(f.type+0x800,20);set<int>(f.type+0x67C,1);uint32_t docks=alloc();vectorAt(f.type+0x3E8,docks,{f.refineryType});
 set<float>(f.miner+0x33C,20);set<bool>(f.miner+0x6D1,true);set<int>(f.miner+0xAC,16);set<uint32_t>(f.miner+0x5A4,f.refinery);set<uint32_t>(f.refinery+0xE4,f.links);set<int>(f.refinery+0xE8,1);set<uint32_t>(f.links,f.miner);
 uint32_t overlay=alloc(),tiberium=alloc(),overlayItems=alloc(),tibItems=alloc();vectorAt(0xA83D80,overlayItems,{overlay});vectorAt(0xB0F4E8,tibItems,{tiberium});set<bool>(overlay+0x2A9,true);set<int>(overlay+0x294,0);set<uint32_t>(tiberium+0xE0,overlay);set<int>(tiberium+0xE8,1);set<int>(tiberium+0xB8,25);
 for(int land=0;land<12;++land)for(int speed=0;speed<8;++speed)set<float>(0x89EA40+uint32_t(land*9+speed)*4,1.);
 vectorAt(0xA8EC78,0x800000,{f.miner,f.refinery});vectorAt(0x8B4108,0x830000,{f.miner});vectorAt(0xA8EB40,0x840000,{f.refinery});vectorAt(0xA83CE0,0x850000,{f.type});f.resource=resource(56,62);f.distant=resource(80,62);seal();return f;
}
static void unloaded(const OreFixture&f){set<float>(f.miner+0x33C,0);set<bool>(f.miner+0x6D1,false);set<int>(f.miner+0xAC,10);set<uint32_t>(f.miner+0x5A4,f.distant);set<int>(f.refinery+0xE8,0);}
static void testOre(){
 auto f=setupOre();oreHarvestObserve(lastHouse,snap.frame,clockNow);check(oreHarvestPending()&&!oreHarvestNeedsWork(),"ore unload episode not captured");
 unloaded(f);advance(f.refinery);oreHarvestObserve(lastHouse,snap.frame,clockNow);check(oreHarvestPending()&&!oreHarvestNeedsWork()&&oreHarvestObservedFrame==100,"ore failed observer committed partial state");check(!missingLiveReads,"ore observer read missing refinery live");
 advance(f.resource);oreHarvestTick(lastHouse,snap.frame,clockNow);check(oreHarvestNeedsWork()&&!harvestEvents,"ore missing search page submitted");
 const auto before=oreHarvestJobs[0].search;check(before.radius==0&&before.at==0&&!before.done,"ore incomplete search advanced checkpoint");
 advance();oreHarvestTick(lastHouse,snap.frame,clockNow,false);
 check(oreHarvestJobs[0].search.done&&oreHarvestJobs[0].attemptedFrame!=snap.frame&&!harvestEvents,
       "deferred ore search failed to prepare the destination without consuming its submit turn");
 oreHarvestTick(lastHouse,snap.frame,clockNow);check(harvestEvents==1&&harvestLast.destination==62056&&!oreHarvestPending(),"ore retry failed to find/send exact nearest cell");
 f=setupOre();oreHarvestObserve(lastHouse,snap.frame,clockNow);unloaded(f);advance();set<int>(f.resource+0x44,-1);oreHarvestTick(lastHouse,snap.frame,clockNow);check(!harvestEvents,"ore execution guard used stale sampled resource");
 std::puts("PASS ore Unit/Building observation, failed transaction/search retry and live admission guard");
}
static void testDirectOre(){
 auto f=setupOre();sh->computeApplied=compute::All;
 worldObjects.unbind();worldObjects.clear();worldObjects.add(f.miner,20);worldObjects.add(f.refinery,30);
 worldframe::Key key{};key.match=match;key.frame=snap.frame;key.house=lastHouse;key.tick=clockNow;
 worldFrame.resetBoundary(key);check(worldFrame.seal(),"direct ore boundary");
 worldFrameReady=worldFrameBoundaryOnly=runtimeDirectActions=true;
 runtimeWorldDemands.clear();runtimeDemandBits.fill(0);
 oreHarvestObserve(lastHouse,snap.frame,clockNow);check(oreHarvestPending()&&!oreHarvestNeedsWork(),"native ore failed to detect unloading");
 const auto&job=oreHarvestJobs[0];
 OreHarvestState observed{};const auto readsBefore=liveReads;
 check(oreHarvestState(job,lastHouse,observed)==1&&observed.unloading,"batched native miner facts changed");
 check(liveReads-readsBefore==9,"native miner field grouping did not reduce read count");
 const auto refineryReads=liveReads;
 check(oreHarvestRefinery(job,lastHouse)==1,"batched refinery radio facts changed");
 check(liveReads-refineryReads==7,"native refinery field grouping did not reduce read count");
 unloaded(f);++snap.frame;clockNow+=16;set<int>(0xA8ED84,snap.frame);
 oreHarvestTick(lastHouse,snap.frame,clockNow);
 check(harvestEvents==1&&harvestLast.destination==62056&&!oreHarvestPending(),"native ore failed to find and submit exact nearest resource");
 check(runtimeWorldDemands.empty()&&worldFrame.pages.size()==0&&!sampleReadDepth,"native ore required copied pages");
 // Unsorted native dock metadata must retain its original membership, and
 // an off-map unloading miner must remain in the planner with OffMap set.
 const auto extraType=makeType(),otherType=makeType();
 const auto extraDock=object(extraType,3,31,lastHouse,54*256,60*256);
 const auto otherBuilding=object(otherType,3,32,lastHouse,58*256,60*256);
 const auto docks=get<uint32_t>(f.type+0x3EC);
 vectorAt(f.type+0x3E8,docks,{extraType,f.refineryType,extraType});
 vectorAt(0xA8EC78,0x800000,{f.miner,f.refinery,extraDock,otherBuilding});
 worldObjects.add(extraDock,31);worldObjects.add(otherBuilding,32);
 ++oreConfigRevision;++snap.frame;clockNow+=16;set<int>(0xA8ED84,snap.frame);
 set<bool>(f.miner+0x74,false);set<bool>(f.miner+0x6D1,true);
 set<uint32_t>(f.miner+0x5A4,0); // No unrelated destination cell lookup.
 const auto mapHeaderReads=liveMapHeaderReads;
 check(publishPlanningWorld(lastHouse,snap.frame,clockNow,true)&&planningWorld.count==3,
       "native planning lost dock membership or unloading miner");
 check(planningWorld.actors[0].id==20&&(planningWorld.actors[0].flags&planner::OffMap)&&
       (planningWorld.actors[0].flags&planner::Unloading)&&planningWorld.actors[1].id==30&&planningWorld.actors[2].id==31,
       "native planning changed own roster order, dock membership or off-map flags");
 check(planningWorld.refineryCount==2&&liveMapHeaderReads-mapHeaderReads==2,
       "native waiting rings repeatedly read the same map-vector header");
 runtimeDirectActions=worldFrameBoundaryOnly=worldFrameReady=false;
 std::puts("PASS native ore unload transition and resource search with no copied graph");
}
static void testDelayedPlanning(){
 auto f=setupOre();sh->computeApplied=0;const auto sourceFrame=snap.frame;const auto sourceTick=clockNow;
 worldFrameCandidate.swap(worldFrame);worldFrameCandidateRoster.swap(worldFrameCommandRoster);worldFrameCandidateAvailable=true;worldFrameReady=false;
 ++snap.frame;clockNow+=16;set<int>(0xA8ED84,snap.frame);
 set<int>(f.miner+0x9C,52*256);
 check(!commandRosterReady()&&publishPlanningWorld(lastHouse,snap.frame,clockNow,false),
       "a late complete observation should publish without strict index authority");
 check(planningWorld.frame==sourceFrame&&planningWorld.tick==sourceTick&&
       planningWorld.actors[0].x==51*256&&!liveReads&&!nativeCalls&&!submissions,
       "delayed planning substituted current live data or advanced its source age");
 const auto seq=sh->worldSeq;
 ++snap.frame;clockNow+=16;set<int>(0xA8ED84,snap.frame);
 check(!publishPlanningWorld(lastHouse,snap.frame,clockNow,false)&&sh->worldSeq==seq,
       "the same candidate was republished as a new world frame");
 seal();
 check(commandRosterReady()&&publishPlanningWorld(lastHouse,snap.frame,clockNow,true)&&
       planningWorld.frame==snap.frame&&planningWorld.actors[0].x==52*256,
       "strict data arriving in the same dispatcher frame did not replace the candidate");
 std::puts("PASS delayed planner observations keep source age and never use native enrichment before strict admission");
}
static void testDefenseIndex(){
 auto f=setupOre();sh->computeApplied=0;check(publishPlanningWorld(lastHouse,snap.frame,clockNow)&&minerDefenseIndexRefineries()&&minerDefenseRefineryCount==1&&minerDefenseLinkedRefinery.at(20)==30&&!minerDefenseRefineryIncomplete,"defense shared radio index");
 set<uint32_t>(f.links,0);check(minerDefenseIndexRefineries()&&minerDefenseLinkedRefinery.at(20)==30&&!liveReads,"defense recaptured radio links live");
 advance(f.links);planningWorld.frame=snap.frame;check(!minerDefenseIndexRefineries()&&minerDefenseRefineryIncomplete&&minerDefenseRefineryCount==1&&minerDefenseLinkedRefinery.at(20)==30&&!missingLiveReads,"defense missing radio index replaced prior facts");
 --planningWorld.frame;check(!minerDefenseIndexRefineries()&&minerDefenseLinkedRefinery.at(20)==30,"defense mixed prior planning world with a new frame");
 std::puts("PASS harvester-defense shared refinery/radio index, missing retention and frame identity");
}
static void testCommandAdmission(){
 using namespace commandsampling;
 reset();worldFrameCommandWorker.active=false;runtimeDirectActions=worldFrameBoundaryOnly=true;
 const uint32_t actor=object(makeType(),2,71,lastHouse,25600,25600);
 vectorAt(0xA8EC78,0x800000,{actor});vectorAt(0xA8ECB8,0x820000,{actor});
 SelectionMember members[SelectionReceipt::Capacity]{};
 const auto token=selectionReceipt.capture(members,readSelectionReceipt(members));
 check(token&&!commandRosterReady(),"selected receipt should not require a world index");
 sh->requestMatch=match;sh->requestTick=clockNow;sh->requestToken=token;
 int count=0,receipt=0;Sample sample=Sample::Exact;
 auto admit=[&](int cmd){sample=Sample::Exact;count=receipt=0;return admitCommand(cmd,0,clockNow,sample,members,count,receipt);};
 check(admit(SmartUnload)==CommandAwaitingSample&&sample==Sample::Missing&&receipt==int(token),"missing direct roster must release the command mailbox with the original receipt");
 check(admit(AutoBoard)==1&&sample==Sample::Missing&&admit(Repair)==1,"unrelated intake may proceed without a current roster");
 check(admit(OpenTech)==0,"late graph command must wait for graph demand");
 clockNow+=3501;check(admit(OpenTech)==-7&&admit(SmartUnload)==-7,"expired requests must finish even when evidence is missing");
 sh->requestTick=clockNow;
 check(refreshWorldIndex(snap.frame)&&commandRosterReady(),"current roster recovery");
 missingPage=0x820000;denyLivePage=true;
 check(admit(SetPanelStance)==CommandAwaitingSample&&receipt==int(token),"failed selection reread must retain its receipt for the retry");
 denyLivePage=false;
 check(admit(SetPanelStance)==1&&count==1&&panelCohortResult(lastHouse,members,count)==1,"same receipt should pass after the reread recovers");
 missingPage=actor;denyLivePage=true;
 check(panelCohortResult(lastHouse,members,count)==CommandAwaitingSample,"unreadable panel actor must wait before changing any modes");
 denyLivePage=false;set<uint32_t>(actor+0x21C,0x30000);
 check(panelCohortResult(lastHouse,members,count)==CommandSelectionChanged,"verified owner change must still reject the cohort");
 manualVersions.change(71);
 check(admit(SetPanelStance)==CommandSelectionChanged,"manual revision change must still reject the retry");
 clockNow+=PanelFreshMs+1;
 check(admit(SetPanelStance)==-7,"panel expiry retains the original click deadline");
 runtimeDirectActions=worldFrameBoundaryOnly=false;
 std::puts("PASS command admission releases blocked mailboxes and preserves the original valid selection");
}
#ifndef TACTICAL_FRAME_NO_MAIN
int main(int argc,char**){sh=new Shared{};if(argc>1){testIdentitySampleFailure();return 0;}testCooperative();testDelayedAircraftPlan();testLoad();testPickup();testDeployedAutoBoard();testPickupGuardCandidates();testPickupStartRecovery();testBoardingLedgerUnknown();testDodge();testDodgeLeaseMissing();testReverse();testMissile();testCapturedRosterIndex();testIdleMagnetronAcquisition();testOrdinaryStanceAdmission();testIdentitySampleFailure();testMissionReceiptIncomplete();testLeasesNeedCompleteIdentityNotSecondLiveRead();testUnload();testPlanning();testRepair();testDirectRuntimeRepair();testDodgeThreatIndex();testRuntimeEmptyCombatCadence();testMovingCaptureWiring();testDirectCombatDodge();testNativeRosterObservation();testDirectMissileLoad();testOre();testDirectOre();testDelayedPlanning();testDefenseIndex();testCommandAdmission();check(!sampleReadDepth,"final scope leaked");delete sh;std::puts("PASS all tactical sampling production-path checks (synthetic CPU fixture)");}
#endif
