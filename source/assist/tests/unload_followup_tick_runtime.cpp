// Source-extracted smartUnloadTick with controlled native read failures.
// Tests real cancellation/progression code, not only the observation helper.
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <vector>
#include "../source/native_orders.h"
#include "../source/unload_compute.h"
#include "../source/unload_policy.h"
#include "../source/unload_followup_state.h"
#include "../source/execution_proof.h"
using namespace assist;
using DWORD=uint32_t;
static std::unordered_map<uint32_t,uint8_t> memory;
static uint32_t bad=0,match=1,House=0x770000,Type=0x440000;
static int checked=0,doneCount=0,observedCount=0,frameNow=100,indexedFrame=100,unloadCursor=0;
static uint32_t nowMs=1600;
static bool commandRosterReady(){return indexedFrame==frameNow;}
static int unloadCount=0;
static unsigned rawCalls=0;
constexpr uint32_t SmartUnloadOrders=1, EjectAssist=2;
struct Shared {uint32_t flags=SmartUnloadOrders|EjectAssist;int computeApplied=0;};
static Shared shared,*sh=&shared;
struct Snapshot {int ejectWatched=0,unloadIssued=0;};static Snapshot snap;
struct Versions {
 std::unordered_map<uint32_t,uint32_t> versions;
 uint32_t get(uint32_t id)const{const auto f=versions.find(id);return f==versions.end()?0:f->second;}
}manualVersions;
struct Index {
 std::unordered_map<uint32_t,uint32_t> idToPointer;
 bool contains(uint32_t p)const{for(const auto&v:idToPointer)if(v.second==p)return true;return false;}
 uint32_t byId(uint32_t id)const{const auto f=idToPointer.find(id);return f==idToPointer.end()?0:f->second;}
}worldObjects;
struct FeatureFilter {bool custom=false;};
struct FeatureConfiguration {FeatureFilter filters[12];};
static FeatureConfiguration featureConfig;
namespace featuretypes {enum Feature{UnloadPassenger=1,UnloadTransport=2,EscapePassenger=3,EscapeTransport=4};}
static bool refreshFeatureTypes(){return true;}
static bool featureTypeAllowed(featuretypes::Feature,uint32_t){return true;}
template<class T>static void put(uint32_t at,T v){
 const uint8_t*src=reinterpret_cast<const uint8_t*>(&v);
 for(size_t n=0;n<sizeof v;++n)memory[at+uint32_t(n)]=src[n];
}
static bool read(uint32_t at,void*out,size_t n){
 ++rawCalls;
 if(bad&&uint64_t(at)<=bad&&uint64_t(at)+n>bad){std::memset(out,0xCC,n);return false;}
 auto*dest=static_cast<uint8_t*>(out);
 for(size_t i=0;i<n;++i){
  const auto f=memory.find(at+uint32_t(i));
  if(f==memory.end())return false;
  dest[i]=f->second;
 }
 return true;
}
static uint32_t sampleClock(Shared*){return nowMs;}
static int outgoingRoom(){return 8;}
namespace taskarbiter {enum class Owner {Unload};}
template<class... Args>static bool nativeMission(Args...){return true;}
template<class T,class...Args>static T call(uint32_t,Args...){return T{};}
static bool fixtureIvan=false;
static bool unloadIvanBomb(uint32_t,uint32_t){return fixtureIvan;}
#include UNLOAD_STATE_HEADER
static UnloadPassenger unloadPassengers[16];
static int budgetUsed=0;
static void finishUnloadFollowup(const UnloadPassenger&r,int){
 ++doneCount;if(r.followObserved)++observedCount;
}
static bool externalInputFrame=false;
static unloadcompute::Input unloadExternalInput,unloadLocalInput;
namespace compute{enum Lane{Unload,Escape};static bool inside(int enabled,Lane){return enabled!=0;}}
struct Vec {};
static Vec vec(uint32_t){return {};}
static bool nativeMember(uint32_t p){return worldObjects.contains(p);}
static bool localRosterProves(uint32_t p){return worldObjects.contains(p);}
static executionproof::LocalPair localExecutionPair;
static uint32_t worldByID(uint32_t id){
 const uint32_t p=localExecutionPair.active()&&!commandRosterReady()?localExecutionPair.pointer(id):worldObjects.byId(id);
 uint32_t actual=0;return p&&read(p+0x10,&actual,4)&&actual==id?p:0;
}

static void watchEjections(uint32_t,int){}
static void serviceUnloadCalculation(uint32_t,int,int&){}
static void publishUnloadCalculation(){}
static std::vector<std::pair<uint32_t,int>> missions;
static uint8_t buildingAction=0;
static bool deployerReady=true;
static constexpr uint32_t Building=0x310000, BuildingID=901;
static bool collectUnloadSource(unloadcompute::Input&input,const UnloadPassenger&r,uint32_t house,int frame,bool local=false){
 unloadfollowup::Observation live{};
 if(unloadfollowup::observe(r.p,r.id,house,read,live)!=unloadfollowup::Knowledge::Current)return false;
 if(local&&!live.deployer)return false;
 if(local)assert(localExecutionPair.pointer(r.id)==r.p);
 auto&s=input.sources[0];s={};s.state=r;
 auto&v=s.view;v.frame=frame;v.mode=r.mode;v.x=live.x;v.y=live.y;
 v.deployer=live.deployer;v.ready=live.deployer&&deployerReady;
 v.engineer=live.engineer;v.spy=live.spy;v.c4=live.c4;
 if(fixtureIvan)v.options|=unloadcompute::IvanBomb;
 const bool idle=r.exitWait.idle(live.mission,live.queued,live.x,live.y,live.target,live.destination,r.carrier);
 v.mission=idle?0:live.mission;v.queued=idle?-1:live.queued;
 v.options|=r.viewOptions(v,live.target,live.destination,nowMs);
 if(buildingAction&&!local){
  input.targetCount=1;input.targets[0]={BuildingID,Building,1400,2100};
  input.actions[0][0]=buildingAction;
 }
 return true;
}
static bool applyUnloadDecision(UnloadPassenger&r,const unloadcompute::Input&,int,const unloadcompute::Decision&decision,uint32_t,int,int&,bool){
 static_cast<unloadcompute::State&>(r)=decision.mission>=0?decision.accepted:decision.observed;
 if(decision.mission>=0)missions.emplace_back(r.id,decision.mission);
 if(decision.mission==16&&r.mode==0)r.followQueuedAt=nowMs;
 if(decision.follow){
  r.followTarget=decision.target;r.followTargetPointer=Building;r.followQueuedAt=nowMs;r.followMission=decision.mission;
 }
 return decision.done||decision.doneAfter;
}
namespace planner {struct Actor{};}
static void rawCombatInfo(uint32_t,uint32_t,int,planner::Actor&,bool){}
static uint8_t unloadTargetAction(uint32_t,uint32_t,const unloadcompute::View&,uint32_t target,uint32_t,planner::Actor&,bool&failed){
 failed=!buildingAction;return target==Building?buildingAction:0;
}
static struct {void dismissTicket(uint32_t,uint32_t){}} missionObserver;
static bool submitProvenMission(uint32_t house,uint32_t id,int mission,uint32_t target,uint32_t destination,int tag,
 taskarbiter::Owner,const executionproof::Ticket&proof,uint32_t*ticket){
 assert(localExecutionPair.active());
 if(executionproof::ordered(proof,id,target,target?0x34:0,destination,uint8_t(tag))!=executionproof::Failure::None||
    executionproof::verify(proof,{match,house,nowMs},worldByID,[](uint32_t a){return manualVersions.get(a);},
      [](uint32_t p,uint32_t h){uint32_t owner=0;return read(p+0x21C,&owner,4)&&owner==h;})!=executionproof::Failure::None)return false;
 *ticket=123;missions.emplace_back(id,mission);return true;
}
#include UNLOAD_RETRY_HEADER
#include UNLOAD_TICK_HEADER
static void check(bool pass,const char*label){
 ++checked;if(!pass){std::fprintf(stderr,"FAIL %s\n",label);std::abort();}
}
static void spawn(uint32_t pointer,uint32_t uid,int mission,bool loaded=false){
 for(unsigned n=0;n<0x6C8;++n)memory[pointer+n]=0;
 for(unsigned n=0;n<0xEC9;++n)memory[Type+n]=0;
 put<uint32_t>(pointer,0x7EB058);
 put<uint32_t>(pointer+0x10,uid);put<int>(pointer+0x6C,100);
 put<uint8_t>(pointer+0x74,!loaded);put<uint8_t>(pointer+0x81,loaded);put<uint8_t>(pointer+0x90,!loaded);
 put<int>(pointer+0x9C,1000+int(uid));put<int>(pointer+0xA0,2000+int(uid));
 put<int>(pointer+0xAC,mission);put<int>(pointer+0xB4,-1);
 put<uint32_t>(pointer+0x11C,loaded?0x600000:0);
 put<uint32_t>(pointer+0x21C,House);put<uint32_t>(pointer+0x2B4,0);
 put<uint32_t>(pointer+0x5A4,0);put<uint32_t>(pointer+0x6C0,Type);
 worldObjects.idToPointer[uid]=pointer;
}
static void push(uint32_t pointer,uint32_t uid,int stage,int mode=0){
 auto&r=unloadPassengers[unloadCount++];r={};r.p=pointer;r.id=uid;r.job=uid;
 r.carrier=0x600000;r.carrierID=8;r.carrierType=Type;r.manualToken=manualVersions.get(uid);
 r.frame=10;r.landedFrame=20;r.mode=mode;r.stage=stage;r.sentFrame=20;r.stableSince=20;
 r.x=700;r.y=800;
}
static void reset(){
 memory.clear();worldObjects.idToPointer.clear();manualVersions.versions.clear();
 shared={};featureConfig={};bad=0;frameNow=indexedFrame=100;
 ++match;nowMs=1600;buildingAction=0;deployerReady=true;fixtureIvan=false;
 unloadCount=unloadCursor=doneCount=observedCount=budgetUsed=0;rawCalls=0;missions.clear();
}
static void tick(int frame,uint32_t now=0){
 frameNow=indexedFrame=frame;nowMs=now?now:uint32_t(frame*16);
 int budget=8;smartUnloadTick(House,frame,budget);
 budgetUsed+=8-budget;
}
static void building(uint8_t action){
 worldObjects.idToPointer[BuildingID]=Building;
 put<uint32_t>(Building+0x10,BuildingID);
 put<uint32_t>(Building+0x21C,House+0x10000);
 put<uint32_t>(Building+0x38,0);
 buildingAction=uint8_t((action+1)|64);
}
int main(){
 reset();spawn(0x210000,101,5);spawn(0x220000,102,13);
 push(0x210000,101,3);push(0x220000,102,3);
 bad=0x210000+0xAC;tick(100);
 check(unloadCount==1&&unloadPassengers[0].id==101&&doneCount==1,
       "missing first passenger should not stop second passenger's own followup");
 check(unloadPassengers[0].stage==3&&unloadPassengers[0].retries==0&&
       unloadPassengers[0].stableSince==20&&unloadPassengers[0].x==700,
       "unreadable mission advanced the first followup checkpoint");
 bad=0;put<int>(0x210000+0xAC,13);tick(101);
 check(unloadCount==0&&doneCount==2,"recovered first passenger did not retire separately");

 reset();spawn(0x210000,101,5);push(0x210000,101,3);
 const uint32_t target=0x310000;worldObjects.idToPointer[901]=target;
 unloadPassengers[0].followTarget=901;unloadPassengers[0].followTargetPointer=target;
 put<uint32_t>(target+0x21C,House);
 bad=target+0x21C;tick(100);
 check(unloadCount==1&&doneCount==0&&unloadPassengers[0].retries==0&&
       unloadPassengers[0].x==700&&!unloadPassengers[0].followObserved,
       "missing target owner advanced follow receipt or motion");
 bad=0;tick(101);
 check(unloadCount==0&&doneCount==1&&observedCount==1,
       "confirmed same-owner follow target did not observe and finish");

 reset();spawn(0x210000,101,0);push(0x210000,101,1);
 bad=0x210000+0x9C;tick(100);
 check(unloadCount==1&&!unloadPassengers[0].sleepObserved,
       "missing position incorrectly observed native Sleep");
 bad=0;tick(101);
 check(unloadCount==1&&unloadPassengers[0].sleepObserved,
       "confirmed mission 0 did not update native Sleep checkpoint");
 manualVersions.versions[101]=1;bad=0x210000+0xAC;tick(102);
 check(unloadCount==0&&doneCount==1,"manual command must supersede even during missing memory");

 reset();spawn(0x210000,101,5);push(0x210000,101,3);
 for(int f=100;f<114;++f){bad=0x210000+0xB4;tick(f);}
 check(unloadCount==1&&unloadPassengers[0].retries==0,
       "14 consecutive missing queued-mission reads consumed follow retries");
 bad=0;put<int>(0x210000+0xAC,13);tick(114);
 check(unloadCount==0&&doneCount==1,"resumed followup could not complete after consecutive missing pages");

 reset();spawn(0x210000,101,7);spawn(0x220000,102,2);
 push(0x210000,101,0);push(0x220000,102,0);
 put<uint32_t>(0x210000+0x5A4,0x600000);
 shared.computeApplied=1;
 tick(100);tick(130);
 check(unloadCount==2&&missions.empty(),"normal unload exit must have time to complete");
 tick(132);tick(134);
 check(unloadCount==0&&missions.size()==2&&missions[0].second==5&&missions[1].second==5,
       "stationary landed passengers stranded in Enter or Move must wake independently");

 reset();spawn(0x210000,101,7);push(0x210000,101,0);
 put<uint32_t>(0x210000+0x5A4,0x600000);
 put<uint8_t>(Type+0xEC8,1);
 shared.computeApplied=1;
 deployerReady=false;tick(100,1600);
 check(unloadCount==1&&missions.empty(),"deployer must be ready before overriding the native exit");
 deployerReady=true;tick(101,1601);
 check(missions.empty(),"ready deployer must not override native scatter");
 tick(130,2001);
 check(missions.size()==1&&missions[0]==std::make_pair(101u,16),
       "a ready deployer may deploy after the exit settles");
 put<int>(0x210000+0xAC,2);put<uint32_t>(0x210000+0x5A4,0x630000);
 put<int>(0x210000+0xB4,16);tick(1200,2100);
 check(unloadCount==1&&missions.size()==1,"native Deploy awaiting dispatch lost its passenger or was repeated");
 put<int>(0x210000+0xB4,-1);put<int>(0x210000+0x9C,1500);tick(2400,2751);
 check(missions.size()==1,"restarted scatter must delay deploy retry");
 tick(2450,3152);
 check(unloadCount==1&&missions.size()==2&&missions[1].second==16,
       "an overwritten Deploy should retry during the exit");

 reset();spawn(0x210000,101,7);push(0x210000,101,0);
 put<uint32_t>(0x210000+0x5A4,0x600000);
 shared.computeApplied=1;
 tick(100);put<int>(0x210000+0x9C,5000);tick(132);
 check(unloadCount==1&&missions.empty(),"a passenger still moving through the exit must not be woken early");
 put<uint32_t>(0x210000+0x5A4,0x610000);tick(170);
 check(unloadCount==0&&missions.empty(),"Enter toward another carrier must never be replaced");

 reset();spawn(0x210000,101,2);push(0x210000,101,0);
 put<uint8_t>(Type+0xEC3,1);put<uint32_t>(0x210000+0x5A4,0x630000);
 shared.computeApplied=1;
 tick(100,1000);tick(450,1150);
 put<int>(0x210000+0x9C,1300);tick(1300,1300);
 check(unloadCount==1&&missions.empty(),"frame count retired an engineer before scatter ended");
 put<int>(0x210000+0xAC,5);tick(2150,1450);
 building(8);tick(3090,1590);
 check(missions.size()==1&&missions[0]==std::make_pair(101u,8),
       "an eligible building after scatter did not receive Capture");

 reset();spawn(0x210000,101,2);push(0x210000,101,0);
 put<uint8_t>(Type+0xEBE,1);put<uint32_t>(0x210000+0x5A4,0x630000);
 shared.computeApplied=1;building(7);tick(100,1000);
 put<int>(0x210000+0x9C,1600);tick(470,1200);
 put<int>(0x210000+0x9C,1950);tick(1450,1520);
 check(missions.size()==1&&unloadCount==1&&unloadPassengers[0].stage==3,
       "scatter consumed the infiltration retry before the first command could run");
 put<int>(0x210000+0x9C,2080);tick(1800,1760);
 check(missions.size()==2&&missions[1]==std::make_pair(101u,7),
       "native scatter overwrote infiltration without a retry while moving");

 reset();spawn(0x210000,101,7);push(0x210000,101,0);
 put<uint8_t>(Type+0xEC3,1);put<uint32_t>(0x210000+0x5A4,0x600000);
 shared.computeApplied=1;building(8);tick(100,1000);
 check(missions.size()==1&&missions[0].second==8,
       "eligible engineer should Capture even with the old carrier Enter");
 put<int>(0x210000+0xB4,13);tick(3000,1900);
 check(unloadCount==0&&missions.size()==1,"queued manual Stop must cancel the retry");

 reset();spawn(0x210000,101,2);push(0x210000,101,0);
 put<uint32_t>(0x210000+0x5A4,0x630000);
 put<uint8_t>(Type+0xEC2,1);
 shared.computeApplied=1;building(17);tick(100,1000);
 check(missions.size()==1&&missions[0].second==17&&unloadPassengers[0].stage==3,
       "legal C4 action should be submitted during the native exit");
 put<int>(0x210000+0x9C,1600);tick(1300,1750);
 check(missions.size()==2&&missions[1].second==17,"C4 overwritten by scatter should retry");
 put<int>(0x210000+0xAC,17);put<uint32_t>(0x210000+0x5A4,Building);tick(1301,1751);
 check(unloadCount==1&&missions.size()==2,"C4 must retain ownership while sabotage is active");
 worldObjects.idToPointer.erase(BuildingID);tick(1302,1752);
 check(unloadCount==0&&missions.size()==2&&observedCount==1,"C4 target disappearance completes observed sabotage");

 reset();spawn(0x210000,101,8);push(0x210000,101,3);
 put<uint8_t>(Type+0xEC3,1);put<uint32_t>(0x210000+0x5A4,Building);
 shared.computeApplied=1;building(8);
 unloadPassengers[0].followTarget=BuildingID;unloadPassengers[0].followTargetPointer=Building;
 unloadPassengers[0].followQueuedAt=1000;
 tick(100,1000);tick(2200,1700);
 check(missions.empty()&&unloadCount==1,"linked Capture retried based only on game frames");
 tick(4000,3600);
 check(missions.size()==1&&missions[0]==std::make_pair(101u,8)&&unloadCount==1,
       "stalled Capture referencing its original building was silently dropped");
 reset();spawn(0x210000,101,2);push(0x210000,101,0);
 fixtureIvan=true;shared.computeApplied=1;building(1);
 tick(100,1000);
 check(unloadCount==1&&missions.size()==1&&missions[0].second==1,"Ivan must submit native attack without waiting for scatter");
 put<int>(0x210000+0xAC,1);put<uint32_t>(0x210000+0x2B4,Building);tick(101,1016);
 check(unloadCount==1&&missions.size()==1,"Ivan attack observation alone must not retire the job");
 put<uint32_t>(Building+0x38,0x480000);tick(102,1032);
 check(unloadCount==0&&missions.size()==1,"attached bomb completes the Ivan objective");
 {
  unloadcompute::Source s{};s.view.spy=1;s.view.queryFailed=1;
  unloadcompute::Target target{901,Building,100,100};
  uint8_t action=uint8_t((7+1)|64);
  auto decision=unloadcompute::decide(s,&target,&action,1);
  check(decision.mission==7&&decision.target==901,"one failed candidate must not block a legal spy target");
  action=0;decision=unloadcompute::decide(s,&target,&action,1);
  check(decision.mission<0&&!decision.done,"all unknown candidates must retain the job");
 }
 reset();spawn(0x210000,101,8);push(0x210000,101,3);
 put<uint8_t>(Type+0xEC3,1);building(8);
 auto& localJob=unloadPassengers[0];localJob.followTarget=BuildingID;localJob.followTargetPointer=Building;localJob.followMission=8;localJob.followQueuedAt=1000;
 put<uint32_t>(0x210000+0x5A4,Building);frameNow=101;indexedFrame=100;nowMs=1016;
 int noBudget=0;smartUnloadTick(House,101,noBudget,false,true);
 check(localJob.followObserved&&unloadCount==1&&missions.empty(),"local observation must track capture without strict index or event submission");
 worldObjects.idToPointer.erase(BuildingID);smartUnloadTick(House,101,noBudget,false,true);
 check(unloadCount==1,"unknown local target membership must not retire existing follow-up");
 worldObjects.idToPointer[BuildingID]=Building;put<uint32_t>(Building+0x21C,House);
 smartUnloadTick(House,101,noBudget,false,true);
 check(unloadCount==0&&observedCount==1&&missions.empty(),"capture confirmation must progress independently of strict index");
 reset();spawn(0x210000,101,5);push(0x210000,101,3);
 put<uint8_t>(Type+0xEBE,1);building(7);
 auto&localRetry=unloadPassengers[0];localRetry.followTarget=BuildingID;localRetry.followTargetPointer=Building;
 localRetry.followMission=7;localRetry.followQueuedAt=1000;localRetry.followTicket=7;
 frameNow=300;indexedFrame=-1;nowMs=1900;int budget=8;
 smartUnloadTick(House,frameNow,budget,true);
 check(unloadCount==1&&missions.size()==1&&missions[0]==std::make_pair(101u,7)&&localRetry.retries==1&&budget==7,
       "local retry must issue the same verified specialist target without a complete index");
 check(!localExecutionPair.active(),"local proof scope must be retired");
 ++frameNow;nowMs=1920;smartUnloadTick(House,frameNow,budget,true);
 check(missions.size()==1,"no high-frequency retry during command receipt grace");
 ++frameNow;nowMs=2800;buildingAction=0;smartUnloadTick(House,frameNow,budget,true);
 check(unloadCount==1&&localRetry.retries==1&&missions.size()==1,"failed target query is unknown, not another consumed retry");
 reset();spawn(0x210000,101,5);push(0x210000,101,0);
 put<uint8_t>(Type+0xEC8,1);shared.computeApplied=1;frameNow=500;indexedFrame=-1;nowMs=2000;budget=8;
 smartUnloadTick(House,frameNow,budget,true);
 check(missions.size()==1&&missions[0]==std::make_pair(101u,16),"settled deployer can issue without a complete index");
 reset();spawn(0x210000,101,5);push(0x210000,101,0);put<uint8_t>(Type+0xEBE,1);building(7);
 frameNow=600;indexedFrame=-1;nowMs=2000;budget=8;smartUnloadTick(House,frameNow,budget,true);
 check(unloadCount==1&&missions.empty(),"local continuation must not discover a first target from incomplete index");
 {
  UnloadPassenger job{};job.buildingSearch.settled=true;job.buildingSearch.x=100;job.buildingSearch.y=100;
  unloadcompute::View v{};v.deployer=1;v.x=101;v.y=100;
  check(!(job.viewOptions(v,0,0,1000)&unloadcompute::DeploySettled),"moved deployer cannot reuse stale settle proof");
 }
 std::printf("PASS %d source-extracted smartUnloadTick multi-passenger, target, Sleep, manual and retry checks\n",checked);
}
