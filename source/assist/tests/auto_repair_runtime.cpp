// Extracted production repair collection, completion and dispatch. Native queue
// and sampled game objects are explicit boundaries; no game process executes.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <stdexcept>
#include <array>
#include <algorithm>
#include "../../shared/source/world_frame.h"
#include "../../shared/source/world_frame_command_index.h"
#include "../source/compute_tasks.h"
#include "../source/compute_frame.h"
#include "../source/compute_policy.h"
#include "../source/plan_freshness.h"
#include "../source/repair_delivery.h"
#include "../source/object_index.h"
#include "../source/repair_result_filter.h"
#include "../source/feature_type_config.h"
using namespace assist;
using DWORD=uint32_t;
constexpr uint32_t AutoRepair=64,RepairUnrepairable=134217728;
static featuretypes::Config featureConfig;
static bool repairFilterKnown=true;
static bool refreshFeatureTypes(){return repairFilterKnown;}
struct Shared {
 uint32_t flags=0,repairMs=2000,computeApplied=compute::Default,repairTask=0,repairComputed=0;
 int32_t repairResultSeq=0,featureConfigSeq=0;compute::RepairInput repairInput;compute::RepairResult repairResult;int result=0,count=0;
};
static Shared shared,*sh=&shared;
struct Snapshot{uint32_t autoRepair=0,repairTotal=0;int frame=0;};static Snapshot snap;
struct Building{uint32_t pointer,type,id,house;int hp=50,maximum=100;bool repairing=false,repairable=true,allowed=true,alive=true,selectable=true,insignificant=false,immune=false;int foundation=0;bool customFoundationHasCells=true;uint32_t customFoundationData=0xA00000;};
static std::vector<Building> buildings;
static uint32_t match=1,lastHouse=0x200000;
static int currentFrame=0;static bool chat=false,externalInputFrame=false,queueAvailable=true;
static unsigned buildingScans=0,notifications=0,queueAttempts=0,typeReads=0,frameReads=0,chatReads=0;static int perFrameBudget=64;
struct Queued{uint32_t id;int frame;};static std::vector<Queued> sent;
static repairdelivery::Source repairOrders[8192];
static int repairCount,repairAt,repairCursor;
static ManualVersions manualVersions;
static bool pendingAckReady,manualRepairPending,manualRepairNeedsInput;
static uint32_t pendingAck;static DWORD manualRepairStarted;
static constexpr int RepairStaged=3;
static bool repairCalculationPending;static DWORD repairCalculationStarted;static uint32_t repairTaskSeen;
static bool autoWas;static DWORD lastAuto;
static repairdelivery::Pending<> pendingRepairs;
static worldframe::Snapshot worldFrame;
static bool worldFrameReady=false,sampleReadComplete=true,sampleAvailable=true;
static bool runtimeDirectActions=false;
static unsigned sampleReadDepth=0;static uint32_t missingSamplePage=0;
static std::array<uint64_t,8192> runtimeDemandBits{};static std::vector<uint32_t> runtimeWorldDemands;
static bool runtimeDemandOverflow=false,runtimeDemandBufferPrepared=false;
static uint32_t runtimeDemandRevision=1;
#include SAMPLE_SCOPE
struct Vec{uint32_t vt,items;int capacity;uint32_t flags;int count,step;};
static uint32_t missingLiveRead=0;
static bool read(uint32_t at,void*out,size_t n){
 for(const auto&b:buildings)if(at==b.type+0x24||at==b.type+0x230||at==b.type+0x232||at==b.type+0x233||at==b.type+0xE20||at==b.type+0xEF0||at==b.type+0xA0||at==b.type+0x157A){++typeReads;break;}
 if(!sampleReadDepth){
  if(missingLiveRead&&uint64_t(at)<=missingLiveRead&&uint64_t(at)+n>missingLiveRead)return false;
  auto copy=[&](const auto&value){if(n!=sizeof value)return false;std::memcpy(out,&value,n);return true;};
  if(at>=0x8192B8u&&at<0x8192B8u+21u*4u)return copy(int(1));
  if(at>=0x819310u&&at<0x819310u+21u*4u)return copy(int(1));
  for(const auto&b:buildings){
   if(at==b.pointer)return copy(uint32_t(0x7E3EBC));
   if(at==b.pointer+0x10)return copy(b.id);
   if(at==b.pointer+0x21C)return copy(b.house);
   if(at==b.pointer+0x6C)return copy(b.hp);
   if(at==b.pointer+0x90)return copy(uint8_t(b.alive));
   if(at==b.pointer+0x74)return copy(uint8_t(b.alive));
   if(at==b.pointer+0x81)return copy(uint8_t(!b.alive));
   if(at==b.pointer+0x520)return copy(b.type);
   if(at==b.pointer+0x6E8)return copy(uint8_t(b.repairing));
   if(at==b.type+0xA0)return copy(b.maximum);
   if(at==b.type+0x157A)return copy(uint8_t(b.repairable));
   if(at==b.type+0x230)return copy(uint8_t(b.selectable));
   if(at==b.type+0x232)return copy(uint8_t(b.insignificant));
   if(at==b.type+0x233)return copy(uint8_t(b.immune));
   if(at==b.type+0xE20)return copy(b.customFoundationData);
   if(at==b.type+0xEF0)return copy(b.foundation);
   if(at==b.customFoundationData)return copy(b.customFoundationHasCells?uint32_t(0):uint32_t(0x7FFF7FFFu));
   if(at==b.type+0x24&&n==23){std::memset(out,0,n);std::memcpy(out,b.allowed?"FACTORY":"BLOCKED",8);return true;}
  }
  return false;
 }
 if(at==0xA8EB40)++buildingScans;
 return readWorldSample(at,out,n);
}
template<class T>static T get(uint32_t at);
static Vec vec(uint32_t at){Vec out{};read(at,&out,sizeof out);return out;}
static uint32_t item(Vec v,int i){return get<uint32_t>(v.items+uint32_t(i)*4);}
#include "../source/tactical_frame_read.h"
static Building* byPointer(uint32_t p){for(auto&b:buildings)if(b.pointer==p)return &b;return nullptr;}
static int indexedFrame=-1;
static uint32_t missingCandidateId=0;
static worldframe::CommandRoster workerRoster;
static std::vector<uint32_t> workerRosterScratch;
struct BuildingIndex {uint32_t byId(uint32_t id)const{return id!=missingCandidateId&&worldFrameReady&&workerRoster.current(worldFrame.key)&&workerRoster.objects?workerRoster.objects->byId(id):0;}};
static BuildingIndex worldObjects;
static uint32_t worldByID(uint32_t id){
 const uint32_t p=worldObjects.byId(id);if(!p)return 0;
 for(const auto&b:buildings)if(b.pointer==p&&b.alive&&b.id==id){
  uint32_t liveID=0;return read(p+0x10,&liveID,4)&&liveID==id?p:0;
 }
 return 0;
}
static bool own(uint32_t p,uint32_t house){if(sampleReadDepth)return get<bool>(p+0x74)&&get<uint32_t>(p+0x21C)==house;auto*b=byPointer(p);return b&&b->alive&&b->house==house;}
static int kind(uint32_t p){if(sampleReadDepth)return get<bool>(p+0x74)?3:-1;auto*b=byPointer(p);return b&&b->alive?3:-1;}
static uint32_t typeOf(uint32_t p,int){if(sampleReadDepth)return get<uint32_t>(p+0x520);auto*b=byPointer(p);return b?b->type:0;}
template<class T>static T get(uint32_t at){
 if(sampleReadDepth){T out{};readWorldSample(at,&out,sizeof out);return out;}
 if(at==0xA8ED84){++frameReads;return T(currentFrame);}if(at==0xA8BC60+25){++chatReads;return T(chat);}if(at==lastHouse+0x30)return T(0);
 for(const auto&b:buildings){if(at==b.pointer+0x10)return T(b.id);if(at==b.pointer+0x6C)return T(b.hp);if(at==b.pointer+0x6E8)return T(b.repairing);if(at==b.type+0xA0)return T(b.maximum);if(at==b.type+0x157A)return T(b.repairable);}
 throw std::runtime_error("unexpected read");
}
static void prepareSample(){
 snap.frame=currentFrame;if(worldFrameReady&&worldFrame.key.match==match&&worldFrame.key.frame==currentFrame)return;
 worldFrameReady=false;indexedFrame=-1;workerRoster.invalidate();if(!sampleAvailable)return;
 static std::vector<uint8_t> bytes(0xC00000);std::fill(bytes.begin(),bytes.end(),0);
 auto set=[&](uint32_t at,const auto&value){std::memcpy(bytes.data()+at,&value,sizeof value);};
 Vec list{0,0x100000,int(buildings.size()),0,int(buildings.size()),0};
 set(0xA8EB40,list);set(0xA8EC78,list);set(0xA8ED84,currentFrame);
 for(int i=0;i<21;++i){set(0x8192B8u+uint32_t(i)*4,int(1));set(0x819310u+uint32_t(i)*4,int(1));}
 for(size_t i=0;i<buildings.size();++i){const auto&b=buildings[i];set(list.items+uint32_t(i)*4,b.pointer);set(b.pointer,uint32_t(0x7E3EBC));set(b.pointer+0x10,b.id);set(b.pointer+0x6C,b.hp);set(b.pointer+0x74,b.alive);set(b.pointer+0x90,b.alive);set(b.pointer+0x81,uint8_t(!b.alive));set(b.pointer+0x21C,b.house);set(b.pointer+0x520,b.type);set(b.pointer+0x6E8,b.repairing);set(b.type+0xA0,b.maximum);set(b.type+0x157A,b.repairable);set(b.type+0x230,uint8_t(b.selectable));set(b.type+0x232,uint8_t(b.insignificant));set(b.type+0x233,uint8_t(b.immune));set(b.type+0xE20,b.customFoundationData);set(b.type+0xEF0,b.foundation);set(b.customFoundationData,b.customFoundationHasCells?uint32_t(0):uint32_t(0x7FFF7FFFu));std::memcpy(bytes.data()+b.type+0x24,b.allowed?"FACTORY":"BLOCKED",8);}
 worldframe::Key key{};key.match=match;key.frame=currentFrame;key.house=lastHouse;worldFrame.reset(key);
 auto acquire=[&](uint32_t at,void*out,size_t n){if(missingSamplePage&&at<missingSamplePage+4096&&uint64_t(at)+n>missingSamplePage)return false;std::memcpy(out,bytes.data()+at,n);return true;};
 worldFrame.prefetch(acquire,0xA8EB40,sizeof list);worldFrame.prefetch(acquire,list.items,buildings.size()*4);
 worldFrame.prefetch(acquire,0x8192B8u,21u*4u);worldFrame.prefetch(acquire,0x819310u,21u*4u);
 for(const auto&b:buildings){worldFrame.prefetch(acquire,b.pointer,0x800);worldFrame.prefetch(acquire,b.type,0x1600);if(b.foundation==0x7F)worldFrame.prefetch(acquire,b.customFoundationData,4);}
 worldFrameReady=worldFrame.seal()&&workerRoster.build(worldFrame,false,workerRosterScratch);
 if(worldFrameReady)indexedFrame=currentFrame;
}
static void MemoryBarrier(){}
static void notifyHost(){if(sampleReadDepth)throw std::runtime_error("publication inside sample scope");++notifications;}
struct StubCommandWorker {bool enabled()const{return true;}};
static StubCommandWorker worldFrameCommandWorker;
static bool commandRosterReady(){return worldFrameReady&&workerRoster.current(worldFrame.key);}
enum class EventLane{Repair};static int recurringBudget(EventLane){return perFrameBudget;}
static bool nativeObjectEvent(int player,int event,uint32_t id){if(sampleReadDepth)throw std::runtime_error("native event inside sample scope");if(player!=0||event!=0x15)throw std::runtime_error("wrong event");++queueAttempts;if(!queueAvailable)return false;sent.push_back({id,currentFrame});return true;}
#include REPAIR_EVENT
#include REPAIR_CALCULATION
#include REPAIR_OBSERVE
#include REPAIR_ADMISSION
#include REPAIR_TICK
// Exactly the manual Repair intake branch and publication from command().
static void manualRepair(uint32_t req,DWORD now){int result=1,n=0;
#include REPAIR_MANUAL
 sh->result=result;sh->count=n;pendingAck=req;pendingAckReady=true;
}
static void productionWorldReset(){
#include REPAIR_RESET
}
static unsigned checks=0,failed=0,cases=0;static bool regressionOnly=false;
static void expect(bool condition,const char*name){++checks;if(!condition)throw std::runtime_error(name);}
static void setup(bool automatic=true,bool internal=true,unsigned count=1){
 shared={};snap={};sh=&shared;sh->flags=automatic?AutoRepair:0;sh->computeApplied=internal?compute::Default:0;
 ++match;lastHouse=0x200000;currentFrame=0;chat=externalInputFrame=false;queueAvailable=true;perFrameBudget=64;buildingScans=notifications=queueAttempts=typeReads=frameReads=chatReads=0;sent.clear();buildings.clear();
 for(unsigned i=0;i<count;++i)buildings.push_back({0x300000+i*0x10000,0x800000+i*0x10000,100+i,lastHouse});
 resetRepairBatch();manualRepairPending=manualRepairNeedsInput=pendingAckReady=false;manualRepairStarted=pendingAck=0;autoWas=false;lastAuto=0;pendingRepairs.clear();manualVersions.clear();missingCandidateId=0;
 worldFrameReady=false;indexedFrame=-1;runtimeDemandOverflow=false;runtimeDemandBufferPrepared=false;workerRoster.invalidate();workerRosterScratch.clear();sampleAvailable=true;sampleReadDepth=0;sampleReadComplete=true;missingSamplePage=missingLiveRead=0;indexedFrame=-1;featureConfig={};repairFilterKnown=true;runtimeDemandBits.fill(0);runtimeWorldDemands.clear();
}
static void tick(DWORD now,int frame,bool input=false){currentFrame=frame;externalInputFrame=input;prepareSample();repairTick(lastHouse,now,false);}
struct WorkerResult{uint32_t task;compute::RepairResult value;};
static WorkerResult calculate(){return {sh->repairTask,compute::repair(sh->repairInput)};}
static void deliver(const WorkerResult&r){++sh->repairResultSeq;sh->repairResult=r.value;sh->repairComputed=r.task;++sh->repairResultSeq;}
template<class F>static void run(const char*name,bool regression,F fn){if(regressionOnly&&!regression)return;const unsigned before=checks;++cases;try{fn();std::printf("CASE\t%s\tPASS\t%u\n",name,checks-before);}catch(const std::exception&e){++failed;std::printf("CASE\t%s\tFAIL\t%u\t%s\n",name,checks-before,e.what());}}
int main(int argc,char**argv){regressionOnly=argc>1&&std::string(argv[1])=="--regression-only";
 run("idle_repair_no_native_reads_first_enable_immediate",false,[]{
  setup(false,true);
  for(int n=0;n<100;++n)repairTick(lastHouse,1000+n,false);
  expect(frameReads==0&&chatReads==0&&buildingScans==0&&sent.empty(),"idle repair touches no live frame or chat fields");
  sh->flags=AutoRepair;tick(1100,1);
  expect(sent.size()==1&&autoWas,"first callback after enable executes immediately");
 });
 run("repair_requires_selectable_nonimmune_real_building",false,[]{
  setup();buildings[0].selectable=false;tick(1000,1);
  expect(sent.empty(),"Selectable=no building is never auto-repaired");
  setup();buildings[0].immune=true;tick(1000,1);
  expect(sent.empty(),"Immune=yes building is never auto-repaired");
  setup();buildings[0].insignificant=true;tick(1000,1);
  expect(sent.empty(),"Insignificant helper building is never auto-repaired");
 });
 run("repair_requires_nonempty_foundation",false,[]{
  setup();buildings[0].foundation=-1;tick(1000,1);
  expect(sent.empty(),"Foundation=None has no repairable footprint");
  setup();buildings[0].foundation=21;tick(1000,1);
  expect(sent.empty(),"unknown foundation index fails closed");
 });
 run("ares_custom_foundation_virtual_without_cells_is_rejected",false,[]{
  setup();buildings[0].foundation=0x7F;buildings[0].customFoundationHasCells=false;tick(1000,1);
  expect(sent.empty(),"Ares custom foundation with only end marker is a virtual/no-footprint building");
  setup();buildings[0].foundation=0x7F;buildings[0].customFoundationHasCells=true;tick(1000,1);
  expect(sent.size()==1,"Ares custom foundation with occupied cells remains eligible");
 });
 run("unrepairable_override_does_not_bypass_hard_repair_gates",false,[]{
  setup();sh->flags=AutoRepair|RepairUnrepairable;buildings[0].repairable=false;tick(1000,1);
  expect(sent.size()==1,"unrepairable override still admits a selectable physical building");
  setup();sh->flags=AutoRepair|RepairUnrepairable;buildings[0].immune=true;tick(1000,1);
  expect(sent.empty(),"unrepairable override cannot bypass Immune=yes");
  setup();sh->flags=AutoRepair|RepairUnrepairable;buildings[0].foundation=-1;tick(1000,1);
  expect(sent.empty(),"unrepairable override cannot bypass missing footprint");
 });
 run("hard_repair_gates_rechecked_at_live_admission",false,[]{
  setup(true,true,1);currentFrame=1;prepareSample();
  expect(collectRepairs(lastHouse,1000)==1,"eligible building enters candidate batch");
  buildings[0].immune=true;
  expect(checkedRepairAdmission(repairOrders[0],lastHouse,true)==RepairAdmission::Skip,
         "live Immune=yes change rejects candidate before native Repair event");
 });
 run("shared_building_type_metadata_per_collection_only",false,[]{
  setup(true,true,32);
  for(auto&building:buildings)building.type=buildings.front().type;
  auto&filter=featureConfig.filters[featuretypes::RepairBuilding];
  filter.custom=1;filter.count=1;std::memcpy(filter.ids[0],"FACTORY",8);
  currentFrame=1;prepareSample();
  expect(collectRepairs(lastHouse,1000)==32&&typeReads==7,"type policy, selection, immunity, footprint and strength read once for 32 buildings");
  typeReads=0;
  expect(checkedRepairAdmission(repairOrders[0],lastHouse,true)==RepairAdmission::Issue&&typeReads==7,"live admission rereads current type metadata once");
  missingLiveRead=buildings[0].type+0x24;
  expect(checkedRepairAdmission(repairOrders[0],lastHouse,true)==RepairAdmission::Unknown,"unreadable filtered TypeID is unknown");
 });
 run("missing_sample_preserves_immediate_retry",false,[]{
  setup();sampleAvailable=false;tick(1000,1);expect(!autoWas&&lastAuto==0&&sent.empty(),"missing frame must not consume automatic interval");sampleAvailable=true;tick(1016,2);expect(sent.size()==1&&lastAuto==1016&&autoWas,"next complete frame retries without two-second delay");
 });
 run("missing_page_preserves_due_retry",false,[]{
  setup(true,true,0);tick(1000,1);buildings.push_back({0x300000,0x800000,100,lastHouse});missingSamplePage=0x300000;tick(3000,2);expect(!autoWas&&lastAuto==1000&&sent.empty(),"incomplete collector must not advance timer or publish empty candidates");missingSamplePage=0;tick(3016,3);expect(sent.size()==1&&lastAuto==3016,"page recovery retries on next admitted frame");
 });
 run("unknown_live_repair_admission_preserves_unsent_cursor",false,[]{
  setup(true,true,1);missingLiveRead=buildings[0].pointer+0x10;tick(1000,1);
  expect(repairAt==0&&repairCount==1&&sent.empty(),"missing candidate UID advanced repair cursor");
  missingLiveRead=buildings[0].type+0xA0;tick(1016,2);
  expect(repairAt==0&&sent.empty(),"missing maximum HP advanced repair cursor");
  missingLiveRead=0;repairFilterKnown=false;tick(1032,3);
  expect(repairAt==0&&sent.empty(),"incomplete feature filter advanced repair cursor");
  repairFilterKnown=true;tick(1048,4);
  expect(repairAt==1&&sent.size()==1&&sent[0].id==100,"repair admission recovery failed to send original candidate");
 });
 run("unknown_live_repair_receipt_does_not_retire_pending_toggle",false,[]{
  setup(true,true,1);tick(1000,1);
  expect(sent.size()==1&&pendingRepairs.count==1,"repair toggle not queued");
  missingLiveRead=buildings[0].pointer+0x10;
  tick(1016,2);
  expect(pendingRepairs.count==1,"unreadable UID erroneously cleared pending repair");
  missingLiveRead=buildings[0].pointer+0x6E8;tick(1032,3);
  expect(pendingRepairs.count==1,"unreadable repair flag erroneously cleared pending");
  missingLiveRead=0;buildings[0].repairing=true;tick(1048,4);
  expect(pendingRepairs.count==0,"confirmed repair native flag must retire ticket");
 });
 run("pending_repair_receipts_bounded_active_and_unknown",true,[]{
  setup(false,true,0);
  bool queued=true;
  for(uint32_t id=1;id<=4096;++id)queued&=pendingRepairs.queued(id,0x100000+id);
  expect(queued&&pendingRepairs.count==4096,"4K outstanding receipts accepted");
  // Low cardinality is the common case: do not repeat the same live RPM
  // 64 times merely because the default per-frame budget is 64.
  pendingRepairs.clear();
  expect(pendingRepairs.queued(37,0x200037),"single receipt accepted");
  unsigned singleReads=0;
  pendingRepairs.observeBudgeted([&](uint32_t,uint32_t){
   ++singleReads;return repairdelivery::Observation{false,false,false,true};
  });
  expect(singleReads==1&&pendingRepairs.count==1,"single unknown receipt read at most once");
  pendingRepairs.clear();
  for(uint32_t id=1;id<=4096;++id)expect(pendingRepairs.queued(id,0x100000+id),
   "restored large receipt cohort");

  unsigned observed=0;
  pendingRepairs.observeBudgeted([&](uint32_t id,uint32_t){
   ++observed;return repairdelivery::Observation{true,(id%2)==0,false,false};
  });
  expect(observed==64&&pendingRepairs.count==4064,"first tick bounded to 64 identity reads");
  for(unsigned n=1;n<64;++n){
   observed=0;
   pendingRepairs.observeBudgeted([&](uint32_t id,uint32_t){
    ++observed;return repairdelivery::Observation{true,(id%2)==0,false,false};
   });
   expect(observed==64,"no game callback may scan more than 64 receipts");
  }
  expect(pendingRepairs.count==2048,"round-robin covers all 4K identities");
  for(uint32_t id=1;id<=4096;++id)
   expect(pendingRepairs.contains(id,0x100000+id)==((id%2)!=0),
          "only confirmed repairing tickets retired");
  observed=0;
  pendingRepairs.observeBudgeted([&](uint32_t,uint32_t){
   ++observed;return repairdelivery::Observation{false,false,false,true};
  });
  expect(observed==64&&pendingRepairs.count==2048,"unknown page retains all tickets");
  for(unsigned n=0;n<32;++n)pendingRepairs.observeBudgeted(
   [&](uint32_t,uint32_t){return repairdelivery::Observation{true,false,true,false};});
  expect(pendingRepairs.count==0,"confirmed healthy tickets retire after bounded cycles");
  expect(pendingRepairs.queued(99,0x200099),"generational empty reuse");
  expect(pendingRepairs.queued(99,0x200199)&&pendingRepairs.count==1,
         "requeued identical UID changes pointer without duplicate");
  expect(!pendingRepairs.contains(99,0x200099)&&pendingRepairs.contains(99,0x200199),
         "identity pointer update remains accurate");
  pendingRepairs.observeBudgeted([&](uint32_t,uint32_t){
   return repairdelivery::Observation{true,true,false,false};
  });
  expect(pendingRepairs.count==0,"single ticket is checked immediately");
 });
 run("late_automatic_result_after_off",true,[]{
  setup(true,false);tick(1000,1);auto old=calculate();expect(repairCalculationPending,"automatic calculation started");
  sh->flags=0;tick(1008,2);deliver(old);tick(1016,3);
  expect(sent.empty(),"disabled automatic calculation must not enqueue a late Repair toggle");expect(!repairCalculationPending,"disabled calculation retired");expect(!repairFrames.find(old.task),"cancelled provenance retired");expect(!snap.autoRepair,"off published");
 });
 run("off_then_manual_in_same_dispatch",true,[]{
  setup(true,false);tick(1000,1);auto old=calculate();sh->flags=0;currentFrame=2;manualRepair(17,1008);
  expect(manualRepairPending&&pendingAckReady&&pendingAck==17&&sh->result==RepairStaged,"manual receipt is released on intake");tick(1008,2);auto manual=calculate();expect(manual.task!=old.task,"manual has new task serial");
  deliver(old);tick(1016,3);expect(sent.empty()&&manualRepairPending,"old automatic result does not satisfy manual request");
  pendingAck=18;sh->result=81;sh->count=82;deliver(manual);tick(1024,4);
  expect(sent.size()==1&&!manualRepairPending,"manual repair completes with automation off");
  expect(pendingAck==18&&sh->result==81&&sh->count==82,"delayed completion leaves the next command receipt intact");
 });
 run("off_on_rejects_old_generation",true,[]{
  setup(true,false);tick(1000,1);auto old=calculate();sh->flags=0;tick(1008,2);sh->flags=AutoRepair;tick(1016,3);auto fresh=calculate();
  expect(fresh.task!=old.task,"re-enable must capture a new cohort");expect(!repairFrames.find(old.task),"old task cannot be reused");
  deliver(old);tick(1024,4);expect(sent.empty()&&repairCalculationPending,"late cancelled task rejected after re-enable");deliver(fresh);tick(1032,5);expect(sent.size()==1&&!repairCalculationPending,"fresh task works");
 });
 run("off_before_result_poll_same_tick",false,[]{
  setup(true,false);tick(1000,1);auto old=calculate();deliver(old);sh->flags=0;tick(1008,2,true);
  expect(sent.empty()&&!repairCalculationPending,"ready old result cancelled before polling");expect(notifications==1,"off does not publish replacement automatic jobs");
 });
 run("off_keeps_manual_async_work",false,[]{
  setup(false,false);currentFrame=1;manualRepair(25,1000);tick(1000,1);auto manual=calculate();expect(manualRepairPending,"manual pending");
  sh->flags=AutoRepair;tick(1008,2);sh->flags=0;tick(1016,3);expect(manualRepairPending&&repairCalculationPending,"automatic toggles do not cancel manual computation");
  deliver(manual);tick(1024,4);expect(sent.size()==1&&pendingAck==25&&sh->result==RepairStaged,"only the intake receipt belongs to the mailbox");
 });
 run("manual_internal_supersedes_unsent_auto_batch",false,[]{
  setup(true,true,3);perFrameBudget=1;tick(1000,1);expect(sent.size()==1&&repairAt<repairCount,"automatic partial batch");
  sh->flags=0;currentFrame=2;manualRepair(31,1008);tick(1008,2);expect(manualRepairPending&&repairCount==2,"manual retains only unsubmitted buildings");tick(1016,3);
  expect(sent.size()==3&&snap.repairTotal==3&&pendingAck==31,"manual sends only its original unsent targets");expect(pendingRepairs.count==3,"already queued identities retained");
 });
 run("off_discards_unsubmitted_batch",false,[]{
  setup(true,true,3);perFrameBudget=1;tick(1000,1);sh->flags=0;tick(1008,2);tick(1016,3);
  expect(sent.size()==1&&repairAt>=repairCount,"disabled batch stops before remaining targets");expect(pendingRepairs.count==1,"submitted toggle receipt survives off");expect(!buildings[0].repairing,"tool does not mutate native repairing flag");
 });
 run("queue_full_off_stops_retry",false,[]{
  setup();queueAvailable=false;tick(1000,1);expect(queueAttempts==1&&sent.empty(),"queue refusal captured");sh->flags=0;queueAvailable=true;tick(1008,2);tick(1016,3);
  expect(queueAttempts==1&&sent.empty(),"closing prevents unsent queue retry");
 });
 run("default_interval_and_no_frame_scan",false,[]{
  setup(true,true,0);tick(1000,1);expect(buildingScans==1,"enable scans immediately");for(int i=1;i<20;++i)tick(1000+DWORD(i*100),i+1);
  expect(buildingScans==1,"no recurring scan before two seconds");tick(3000,21);expect(buildingScans==2,"two-second deadline");tick(3000,21);expect(buildingScans==2,"duplicate wake cannot rescan");
 });
 run("live_interval_shortening_and_lengthening",false,[]{
  setup(true,true,0);tick(1000,1);sh->repairMs=500;tick(1499,2);expect(buildingScans==1,"new shorter interval not early");tick(1500,3);expect(buildingScans==2,"shorter interval applies now");
  sh->repairMs=4000;tick(2000,4);expect(buildingScans==2,"longer interval postpones next sweep");tick(5499,5);expect(buildingScans==2,"long interval just before deadline");tick(5500,6);expect(buildingScans==3,"long interval exact deadline");
  sh->repairMs=500;tick(6300,7);expect(buildingScans==4,"shortening after elapsed interval triggers one sweep");
 });
 run("interval_clamp_extremes",false,[]{
  for(uint32_t value:{0u,1u,499u,500u,2000u,30000u,30001u,UINT32_MAX}){const DWORD expected=value<500?500:value>30000?30000:value;expect(clampedRepairInterval(value)==expected,"runtime interval clamp");
   setup(true,true,0);sh->repairMs=value;tick(0,1);tick(expected-1,2);expect(buildingScans==1,"clamped interval not early");tick(expected,3);expect(buildingScans==2,"clamped interval deadline");}
 });
 run("clock_wrap_interval",false,[]{
  setup(true,true,0);sh->repairMs=500;const DWORD start=UINT32_MAX-249;tick(start,1);tick(DWORD(start+499),2);expect(buildingScans==1,"wrap does not shorten interval");tick(DWORD(start+500),3);expect(buildingScans==2,"wrap deadline works");
 });
 run("enable_after_off_scans_immediately",false,[]{
  setup(true,true,0);sh->repairMs=30000;tick(1000,1);sh->flags=0;tick(1008,2);sh->flags=AutoRepair;tick(1016,3);expect(buildingScans==2,"re-enable does not inherit old long delay");
 });
 run("queued_toggle_dedup_survives_off_on",false,[]{
  setup();sh->repairMs=500;tick(1000,1);expect(sent.size()==1,"first toggle queued");sh->flags=0;tick(1008,2);sh->flags=AutoRepair;tick(1016,3);
  for(int i=1;i<=5;++i)tick(1016+DWORD(500*i),3+i);expect(sent.size()==1&&pendingRepairs.count==1,"unobserved toggle is never retried by timers");
  buildings[0].repairing=true;tick(3600,10);expect(!pendingRepairs.count&&sent.size()==1,"native repairing evidence retires receipt");
  buildings[0].repairing=false;buildings[0].hp=100;tick(4100,11);expect(sent.size()==1,"healthy building not toggled");buildings[0].hp=50;tick(4600,12);expect(sent.size()==2,"new repair need can be submitted later");
 });
 run("manual_native_repair_untouched",false,[]{
  setup(false,true,2);buildings[0].repairing=true;currentFrame=1;manualRepair(40,1000);tick(1000,1);expect(sent.size()==1&&sent[0].id==buildings[1].id,"already repairing building excluded");
  expect(buildings[0].repairing&&sh->result==RepairStaged&&pendingAck==40,"manual existing repair preserved");
 });
 run("same_frame_submission_budget",false,[]{
  setup(true,true,3);perFrameBudget=1;tick(1000,1);tick(1001,1);expect(sent.size()==1,"duplicate callback shares frame budget");tick(1008,2);expect(sent.size()==2,"next frame resumes batch");tick(1016,3);expect(sent.size()==3,"batch completes");
 });
 run("duplicate_host_ids_submit_once",false,[]{
  setup(true,false);tick(1000,1);auto result=calculate();result.value.count=2;result.value.ids[1]=result.value.ids[0];deliver(result);tick(1008,2);
  expect(sent.size()==1&&queueAttempts==1,"duplicate candidates never duplicate Repair event");
 });
 run("manual_timeout_retained_while_off",false,[]{
  setup(false,false);currentFrame=1;manualRepair(50,1000);tick(1000,1);tick(2000,2);expect(manualRepairPending&&repairCalculationPending,"manual stays pending through deadline");tick(2001,3);
  expect(!manualRepairPending&&!repairCalculationPending&&pendingAck==50&&sh->result==RepairStaged&&sent.empty(),"manual timeout stays in the repair lane");
 });
 run("automatic_timeout_respects_scan_interval",false,[]{
  setup(true,false);tick(1000,1);tick(2001,2);expect(!repairCalculationPending&&notifications==1,"timeout does not scan each frame");tick(2999,3);expect(notifications==1,"retry waits interval");tick(3000,4);expect(repairCalculationPending&&notifications==2,"next scheduled attempt");
 });
 run("manual_timeout_clock_wrap",false,[]{
  setup(false,false);const DWORD start=UINT32_MAX-499;currentFrame=1;manualRepair(60,start);tick(start,1);tick(DWORD(start+1000),2);expect(manualRepairPending,"timeout wrap not early");tick(DWORD(start+1001),3);expect(pendingAck==60&&!manualRepairPending&&!repairCalculationPending,"timeout wrap terminal");
 });
 run("new_world_resets_timer_and_receipts",false,[]{
  setup();sh->repairMs=30000;tick(1000,1);expect(sent.size()==1&&pendingRepairs.count==1,"old world receipt");productionWorldReset();++match;tick(1008,1);
  expect(sent.size()==2&&snap.repairTotal==1&&buildingScans==2,"new world scans immediately with fresh accounting");
 });
 run("old_world_result_rejected",false,[]{
  setup(true,false);tick(1000,1);auto old=calculate();productionWorldReset();++match;tick(1008,1);auto fresh=calculate();deliver(old);tick(1016,2);expect(sent.empty(),"old world result cannot publish candidates");deliver(fresh);tick(1024,3);expect(sent.size()==1,"fresh world result accepted");
 });
 run("task_serial_wrap_rejects_cancelled_work",false,[]{
  setup(true,false);sh->repairTask=sh->repairComputed=UINT32_MAX-1;tick(1000,1);auto old=calculate();expect(old.task==UINT32_MAX,"last nonzero task");sh->flags=0;tick(1008,2);sh->flags=AutoRepair;tick(1016,3);auto fresh=calculate();expect(fresh.task==1,"task wrap skips zero");
  deliver(old);tick(1024,4);expect(sent.empty(),"cancelled task before wrap rejected");deliver(fresh);tick(1032,5);expect(sent.size()==1,"new wrapped task accepted");
 });
 run("manual_refresh_survives_auto_off",false,[]{
  setup(false,false);currentFrame=1;manualRepair(70,1000);tick(1000,1);tick(1008,2,true);expect(notifications==2&&manualRepairPending,"manual can refresh source even with automation off");auto fresh=calculate();deliver(fresh);tick(1016,3);expect(sent.size()==1&&pendingAck==70,"refreshed manual work completed");
 });
 run("retained_request_membership_full_capacity",false,[]{
  setup(false,false,0);currentFrame=1;manualRepair(80,1000);tick(1000,1);
  static RepairCapture proof;auto&input=proof.input;input=sh->repairInput;input.count=8192;
  for(int j=0;j<input.count;++j){
   const uint32_t id=uint32_t(j*2);
   input.items[j].id=id;proof.identities[j]={id,0x200000u+id,9};
  }
  repairFrames.clear();repairFrames.retain(sh->repairTask,proof);
  WorkerResult result{sh->repairTask,{}};result.value.match=input.match;result.value.tick=input.tick;result.value.frame=input.frame;result.value.count=8192;
  std::vector<uint32_t> expected;
  for(int i=0;i<result.value.count;++i){uint32_t id=uint32_t((8191-i)*2);if(i%11==0)id+=1;if(i%37==0)id=2;
   result.value.ids[i]=id;if(id&&!(id&1))expected.push_back(id);
  }
  deliver(result);repairCalculationTick(1008);
  // Proof membership is deliberately sliced across frames to avoid a
  // synchronous 8192-entry scan on the game's main thread.
  for(unsigned step=1;repairCalculationPending&&step<128;++step)
   repairCalculationTick(1008+step);
  expect(!repairCalculationPending&&repairCount==int(expected.size()),"full-capacity results filter unknown IDs");
  expect(std::equal(expected.begin(),expected.end(),repairOrders,[](uint32_t id,const repairdelivery::Source& proof){
   return proof.id==id&&proof.pointer==0x200000u+id&&proof.manual==9;
  }),"membership preserves original identity and revision in Host result order");
  expect(sent.empty(),"membership acceptance does not itself issue game events");
 });
 run("retained_request_empty_membership",false,[]{
  setup(false,false,0);currentFrame=1;manualRepair(81,1000);tick(1000,1);auto result=calculate();result.value.count=3;result.value.ids[0]=0;result.value.ids[1]=100;result.value.ids[2]=UINT32_MAX;
  deliver(result);repairCalculationTick(1008);expect(!repairCalculationPending&&repairCount==0,"empty captured request accepts no forged candidates");
 });
 run("manual_wait_without_sample_releases_mailbox",false,[]{
  setup(false,true);sampleAvailable=false;manualRepair(90,1000);tick(1000,1);
  expect(manualRepairNeedsInput&&sent.empty()&&pendingAck==90&&sh->result==RepairStaged,"receipt is available before any sample");
  pendingAck=91;sh->result=82;sh->count=12;tick(1016,120);
  sampleAvailable=true;tick(1032,240);
  expect(sent.size()==1&&!manualRepairPending&&pendingAck==91&&sh->count==12&&sh->result==82,"repair succeeds without touching a later receipt");
 });
 run("candidate_missing_uid_rotates_and_manual_revision_wins",false,[]{
  setup(false,false,3);manualRepair(92,1000);tick(1000,1);auto work=calculate();
  missingCandidateId=100;manualVersions.change(101);deliver(work);
  currentFrame=100;indexedFrame=-1;repairTick(lastHouse,1032,true);
  expect(sent.size()==1&&sent[0].id==102&&manualRepairPending,"present unchanged building can progress despite a missing peer");
  missingCandidateId=0;buildings[2].repairing=true;
  currentFrame=160;repairTick(lastHouse,1048,true);
  expect(sent.size()==2&&sent[1].id==100&&!manualRepairPending,"previously missing candidate is retried and newer manual revision is preserved");
  expect(!pendingRepairs.contains(102,buildings[2].pointer),"live repair-in-progress retires the matching positive receipt");
 });
 run("pending_receipt_without_index_has_independent_observation",false,[]{
  setup(false,true);const auto id=buildings[0].id,pointer=buildings[0].pointer;
  expect(pendingRepairs.queued(id,pointer),"seed exact submitted identity");
  sampleAvailable=false;worldFrameReady=false;indexedFrame=-1;buildings[0].repairing=true;
  missingLiveRead=pointer+0x6E8;currentFrame=1;repairTick(lastHouse,1000,false);
  expect(pendingRepairs.contains(id,pointer)&&sent.empty(),"unknown local field does not retire pending repair");
  missingLiveRead=0;currentFrame=2;repairTick(lastHouse,1020,false);
  expect(!pendingRepairs.count&&sent.empty()&&buildingScans==0,"live confirmation observes saved identity without roster scan or new event");
 });
 run("pending_request_without_sample_expires_or_resets",false,[]{
  setup(false,true);sampleAvailable=false;manualRepair(93,1000);tick(4001,40);
  sampleAvailable=true;tick(4010,41);expect(sent.empty()&&!manualRepairPending,"expired intake cannot issue when samples recover");
  sampleAvailable=false;manualRepair(94,4100);tick(4100,42);productionWorldReset();++match;
  sampleAvailable=true;tick(4110,43);expect(sent.empty()&&!manualRepairPending,"new round cannot execute a previous manual intake");
 });
 std::printf("SUMMARY\t%u\t%u\t%u\n",cases,checks,failed);return failed?1:0;
}
