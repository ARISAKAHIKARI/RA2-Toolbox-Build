#include "../source/plan_freshness.h"
#include "../source/cooperative_types.h"
#include "../source/cooperative_plan.h"
#include "../source/external_planner.h"
#include "../source/compute_policy.h"
#include "../source/unit_task_arbiter.h"
#include "../source/execution_proof.h"
#include <cassert>
#include <memory>
#include <unordered_set>
#include <iostream>
using namespace assist;
namespace runtime_fixture {
using DWORD=uint32_t;
static struct {
 uint32_t flags=AntiTheft,computeApplied=compute::All;
 uint32_t veteranPercent=200,elitePercent=300,pathTimeout=90,advancedScanHz=10,advancedPriority=0,advancedRangeCells=2;
 uint32_t magnetronDrop=0,runtimeTracking=0,runtimePlannerMicros=0;
} settings,*sh=&settings;
static struct {bool chat=false;int session=0;int oreQueued,oreDocking,oreIssued,oreYielded;uint32_t oreDelivered,oreUnverified,magnetShots,magnetUnverified;} snap{};
static uint32_t match=2,planningWorldPublication=0;
static int indexedFrame=10,slots=0,timingCalls=0;
static planner::World planningWorld;
static taskarbiter::FrameArbiter<16> actorFrameArbiter;
static std::vector<planner::Order> attempts,accepted;
struct LARGE_INTEGER {int64_t value;};
static void QueryPerformanceCounter(LARGE_INTEGER* time){time->value=++timingCalls;}
static void QueryPerformanceFrequency(LARGE_INTEGER* frequency){frequency->value=1;}
static uint32_t micros(LARGE_INTEGER from,LARGE_INTEGER to,LARGE_INTEGER){return uint32_t(to.value-from.value);}
static DWORD sampleClock(decltype(sh)){return planningWorld.tick;}
template<class T>static T get(uint32_t){return T(indexedFrame);}
static bool strictReady=true,runtimeDirectActions=false;
static bool commandRosterReady(){return strictReady;}
static int planningRoom(int){return slots;}
static int outgoingRoom(){return slots;}
static int admitPlannerOrder(const planner::Order&order,uint32_t,uint32_t sourceMatch,uint32_t tick,bool=false){
 assert(sourceMatch==match&&tick==planningWorld.tick);
 attempts.push_back(order);
 if(!slots||!actorFrameArbiter.record(order.unit,order.token,taskarbiter::Owner::Combat))return 0;
 --slots;accepted.push_back(order);return 1;
}
// Model both strict freshness and bounded local retry. The real identity
// scope is independently extracted and exercised by local_attack_identity.py.
static bool candidateRosterReady(){return false;}
namespace eventdelivery {static bool isSingleplayer(int){return true;}}
static bool individualAttackCandidate(const planner::Order&o){return o.mission==1&&o.unit&&o.target;}
static int admitIndividualAttack(const planner::Order&o,uint32_t house,uint32_t m,uint32_t t){
 return runtimeDirectActions?admitPlannerOrder(o,house,m,t,true):0;
}
static int orderIndex(uint32_t){return -1;}
static struct {bool global=false;} nativeOrders[1];
// No per-unit overrides in this freshness-only fixture.
static uint32_t modeFlags(){return sh->flags;}
static bool modeDropDemand(){return sh->magnetronDrop!=0;}
static void runtimePlannerTraceStep(uint32_t,unsigned,unsigned){}
static void runtimePlannerTraceOrder(uint32_t,const planner::Order&,int){}
#include "../source/runtime_planner_bridge.h"

static void setup(){
 strictReady=true;runtimeDirectActions=false;sh->computeApplied=compute::All;
 resetRuntimePlanner();actorFrameArbiter.clear();attempts.clear();accepted.clear();timingCalls=0;
 auto&w=planningWorld;w.frame=indexedFrame;w.match=match;w.tick=1000;w.count=3;
 for(int i=0;i<2;++i){auto&a=w.actors[i];a={};a.id=100+i;a.sourcePointer=0x20000+0x1000*i;
  a.kind=3;a.flags=planner::Own|planner::PointDefense;a.x=a.y=50*256;a.range=10*256;
  a.weapons[0].flags=planner::GroundWeapon;a.weapons[0].range=a.range;a.weapons[0].armorMask=1;}
 auto&e=w.actors[2];e={};e.id=600;e.kind=1;e.flags=planner::Enemy|planner::Saboteur;e.x=51*256;e.y=50*256;
 ++planningWorldPublication;
}
static void tick(){runtimePlanningTick(0x34000,indexedFrame,planningWorld.tick);}
static void checkLocalRetry(){
 setup();slots=0;tick();
 assert(runtimePlanOrders.size()==2&&accepted.empty());
 const uint32_t first=runtimePlanOrders.front().unit;
 // A quarantined native roster still has a positive observation for these
 // frozen actors. The exact computation lane itself is unavailable.
 strictReady=false;runtimeDirectActions=true;++indexedFrame;slots=1;
 actorFrameArbiter.begin(match,indexedFrame);
 runtimePlanningTick(0x34000,indexedFrame,planningWorld.tick+16);
 assert(accepted.size()==1&&accepted.front().unit==first&&runtimePlanOrders.size()==1);
 // Moving this family to Host cannot let a pending Runtime proposal run.
 sh->computeApplied&=~(1u<<compute::Defense);++indexedFrame;slots=1;
 actorFrameArbiter.begin(match,indexedFrame);
 runtimePlanningTick(0x34000,indexedFrame,planningWorld.tick+32);
 assert(accepted.size()==1&&runtimePlanOrders.empty());
 strictReady=true;runtimeDirectActions=false;sh->computeApplied=compute::All;
}
static void checkDelivery(){
 setup();slots=1;tick();
 assert(attempts.size()==2&&accepted.size()==1&&timingCalls==2);
 const uint32_t pendingID=attempts.back().unit;
 for(int i=0;i<20;++i)tick();
 assert(attempts.size()==2&&timingCalls==2);
 slots=1;tick();
 assert(accepted.size()==2&&attempts.size()==3&&accepted.back().unit==pendingID&&timingCalls==2);
 slots=1;tick();
 assert(attempts.size()==3&&timingCalls==2);

 setup();slots=0;tick();
 assert(attempts.size()==2&&accepted.empty());
 planningWorld.actors[0].id=200;planningWorld.actors[0].sourcePointer=0x42000;
 planningWorld.actors[1].id=201;planningWorld.actors[1].sourcePointer=0x43000;
 ++planningWorldPublication;slots=2;tick();
 assert(attempts.size()==4&&accepted.size()==2&&timingCalls==4);
 assert(accepted[0].unit>=200&&accepted[1].unit>=200);
 assert(accepted[0].unitPointer>=0x42000&&accepted[1].unitPointer>=0x42000);

 setup();slots=2;actorFrameArbiter.begin(match,indexedFrame);
 assert(actorFrameArbiter.record(100,0,taskarbiter::Owner::Generic));
 tick();assert(attempts.size()==2&&accepted.size()==1&&accepted[0].unit==101);
 for(int i=0;i<20;++i)tick();
 assert(attempts.size()==2&&accepted.size()==1&&timingCalls==2);
}
}
int main(){
 using namespace freshness;
 // 800+ FPS must not turn a 15 ms old worker result into an invalid input.
 assert(valid(1,1,1000,100,1150,106,Tactical));
 assert(valid(1,1,1000,100,1151,106,Tactical));
 assert(valid(1,1,1000,100,1010,107,Tactical));
 assert(valid(1,1,1000,100,60000,20000,Tactical));
 assert(valid(1,1,1000,100,999,100,Tactical));
 assert(!valid(1,2,1000,100,1010,100,Tactical));
 assert(!valid(0,0,1000,100,1010,100,Tactical));
 assert(!valid(1,1,1000,100,1010,99,Tactical));
 assert(!valid(1,1,1000,-1,1010,100,Tactical));
 assert(valid(1,1,0xfffffff0u,100,20,101,Tactical));
 assert(valid(1,1,1000,100,1250,112,Cooperative));
 assert(valid(1,1,1000,100,1251,112,Cooperative));
 assert(valid(1,1,1000,100,1010,113,Cooperative));
 assert(intentAlive(1000,6000)&&!intentAlive(1000,6001));
 cooperative::Request request{};request.serial=9;request.tick=1000;request.match=3;
 cooperative::Assignment assignments[512]{};for(int i=0;i<512;++i)assignments[i]={uint32_t(i+1),17,99,10};
 assert(cooperative::retryRemaining(request,assignments,512,24));
 assert(request.count==488&&request.sources[0].id==25&&request.sources[487].id==512);
 assert(request.tick==1000&&request.serial==9&&request.match==3);
 assert(!cooperative::retryRemaining(request,assignments,512,513));
 assert(!cooperative::retryRemaining(request,assignments,512,512));
 // A rejected live submission must replan, preserving accepted jobs.
 auto storage=std::make_unique<planner::World>();auto&w=*storage;w.match=1;w.frame=10;w.count=2;
 auto&a=w.actors[0];a.id=1;a.type=20;a.kind=2;a.flags=planner::Own|planner::Harvester;a.mission=10;a.x=a.y=3000;a.storageLimit=28;a.storage[0]=28;a.dockTypes[0]=900;
 auto&b=w.actors[1];b.id=2;b.type=900;b.kind=3;b.flags=planner::Own;b.x=4000;b.y=4000;
 planner::Planner p;auto first=p.step(w,AutoOreReturn,200,300,90);assert(first.size()==1);
 assert(p.step(w,AutoOreReturn,200,300,90).empty());p.expired(first[0]);
 auto retry=p.step(w,AutoOreReturn,200,300,90);assert(retry.size()==1&&retry[0].unit==1&&retry[0].destination==first[0].destination);
 p.accepted(retry[0],10);assert(p.hasJobs());
 cooperative::Input air;air.mode=cooperative::AirFirst;air.clicked=99;
 air.units.push_back({{1,0},1,0,0,1});air.targets.push_back({99,10,0,0,0,0,{1,2,1},1});air.compatible={1};
 assert(cooperative::allocate(air).empty());air.targets[0].quota.maximum=2;
 assert(cooperative::allocate(air).size()==1);
 runtime_fixture::checkDelivery();
 runtime_fixture::checkLocalRetry();
 executionproof::LocalPair lane{};
 {executionproof::LocalPairScope current(lane,{{10,0x20000},{20,0x40000}});
  assert(lane.active()&&lane.pointer(10)==0x20000&&lane.pointer(77)==0&&lane.id(0x40000)==20);
  {executionproof::LocalPairScope nested(lane,{{30,0x50000},{40,0x60000}});
   assert(!lane.pointer(10)&&lane.pointer(30)==0x50000);}
  assert(lane.pointer(10)==0x20000&&!lane.pointer(30));}
 assert(!lane.active()&&!lane.pointer(10));
 std::cout<<"PASS no source-age/frame deadlines; epoch/ordering/clock-wrap boundaries; 512-source retry excludes handled prefix; same-frame planner expiration\n";
 std::cout<<"PASS Runtime replans only for new input and retries only deferred proposals\n";
}
