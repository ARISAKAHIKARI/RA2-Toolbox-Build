#include "protocol.h"
#include "compute_frame.h"
#include <cassert>
#include <cstdio>
using namespace assist;using DWORD=uint32_t;
struct FakeShared {bool dodgeEnabled=true;int dodgeMode=1;uint32_t computeApplied=0,dodgeTask=0,dodgeComputed=0,dodgeActive=0,featureConfigSeq=0;long dodgeInputSeq=0,dodgeResultSeq=0;dodgecompute::Input dodgeInput;dodgecompute::Result dodgeResult;};
static FakeShared data,*sh=&data;static struct {bool chat=false;}snap;
static bool externalInputFrame=true,reverseWasEnabled=false,dodgePending=false,readable=true,ready=true;
static bool runtimeDirectActions=false,sourceReadable=true,queueRoom=true;
static dodgecompute::DiscoveryFrame dodgeDiscovery;
static uint32_t match=1;
static int reverseDodgeRetryCount;
static int dodgeRetryAt=-1;
static int dodgeCount=0,dodgeCursor=0,dodgeJobCursor=0;static struct {bool active=false;}dodgeJobs[2];
static uint32_t dodgeTask=0,dodgeApplied=0,notifies=0,applications=0,maintenance=0,reverseCalls=0,collections=0,candidateApplications=0;
static int sourceFrame=-1;static dodgecompute::Input dodgeInput;static dodgecompute::Result dodgeResult;
static compute::FrameHistory<dodgecompute::Input>dodgeFrames;
static bool simulationReady(){return ready;}static bool collectDodgeThreats(){++collections;return readable;}
static bool outgoingRoom(){return queueRoom;}
struct CandidateWorldLookupScope {explicit CandidateWorldLookupScope(bool){}};
static int planningRoom(int){return 1;}
static void updateDodgeJobs(uint32_t,int,DWORD,bool){++maintenance;}
static void MemoryBarrier(){}static void InterlockedIncrement(long*p){++*p;}static void notifyHost(){++notifies;}
static void fill(int frame,DWORD tick){dodgeInput={};dodgeInput.match=1;dodgeInput.frame=frame;dodgeInput.tick=tick;dodgeInput.count=1;dodgeInput.sources[0].id=123;dodgeInput.sources[0].freshThreat=1;dodgeInput.sources[0].count=1;}
static bool collectDodgeInput(uint32_t,int f,DWORD n,int&cursor,int&job){if(!readable||!sourceReadable)return false;fill(f,n);cursor=17;job=19;return true;}
static int applyDodgeResult(const dodgecompute::Result&r,uint32_t,int,DWORD,const dodgecompute::Input*source=nullptr,bool candidateOnly=false,int first=0){
 ++applications;candidateApplications+=candidateOnly;const auto&in=source?*source:dodgeInput;
 assert(r.match==in.match&&r.tick==in.tick&&r.frame==in.frame&&first>=0&&first<r.count);
 sourceFrame=in.frame;
 return queueRoom?-1:first;
}
static bool reverseDodgeTick(uint32_t,int,DWORD,bool,bool=false);
#include "routing.h"
static bool reverseDodgeTick(uint32_t h,int f,DWORD n,bool candidateOnly,bool retriesOnly){
 if(retriesOnly){if(!queueRoom)return false;--reverseDodgeRetryCount;++reverseCalls;return true;}
 ++reverseCalls;reverseWasEnabled=true;fill(f,n);dispatchDodgeCalculation(h,f,n,-1,-1,0,candidateOnly);return true;
}
static void reset(int mode,bool internal){data={};sh=&data;data.dodgeMode=mode;data.computeApplied=internal?(1u<<compute::Dodge):0;externalInputFrame=readable=ready=sourceReadable=queueRoom=true;reverseWasEnabled=dodgePending=runtimeDirectActions=false;dodgeDiscovery={};reverseDodgeRetryCount=0;dodgeRetryAt=-1;match=1;dodgeCount=dodgeCursor=dodgeJobCursor=0;dodgeTask=dodgeApplied=notifies=applications=maintenance=reverseCalls=collections=candidateApplications=0;dodgeFrames.clear();sourceFrame=-1;snap.chat=false;}
static void complete(){data.dodgeResult=dodgecompute::calculate(data.dodgeInput);data.dodgeComputed=data.dodgeTask;}
int main(){unsigned cases=0;
 // No-threat or disabled native discovery skips only the new-source walk.
 // Host/legacy observations must still prove their original source scope.
 for(bool native:{false,true})for(bool enabled:{false,true})for(int threats:{0,1,8192}){
  assert(dodgecompute::needsThreatDiscovery(native,enabled)==(!native||enabled));
  assert(dodgecompute::needsSourceDiscovery(native,enabled,threats)==(!native||(enabled&&threats>0)));
  ++cases;
 }
 // A quiet native job still releases via the common calculator.
 dodgecompute::Source quiet{};quiet.active=1;quiet.observed=1;quiet.frame=52;quiet.quietFrame=50;
 assert(dodgecompute::decide(quiet,1000).release==1);
 dodgecompute::Source pending{};pending.frame=100;pending.active=1;pending.sentAt=1000;
 assert(!dodgecompute::decide(pending,6000).release);
 assert(dodgecompute::decide(pending,6001).release);
 pending.observed=1;pending.quietFrame=99;
 assert(!dodgecompute::decide(pending,9000).release);
 pending.frame=101;assert(dodgecompute::decide(pending,9000).release);
 assert(!dodgecompute::retentionExpired(6000,1000));
 assert(dodgecompute::retentionExpired(6001,1000));
 assert(!dodgecompute::retentionExpired(0x20,0xfffffe28u));
 assert(dodgecompute::retentionExpired(0x13A0,0xfffffe28u));
 for(int mode:{0,1})for(bool internal:{false,true}){
  reset(mode,internal);assert(dodgeControlTick(1,50,1000));assert(maintenance==1&&reverseCalls==unsigned(mode==0));
  if(internal){assert(applications==1&&!notifies&&!data.dodgeTask&&sourceFrame==50);}
  else {assert(!applications&&notifies==1&&data.dodgeTask==1&&!(data.dodgeInputSeq&1));const auto*in=dodgeFrames.find(1);const auto*c=dodgeFrames.cursors(1);assert(in&&in->frame==50&&c&&(*c)[2]==mode);complete();externalInputFrame=false;assert(dodgeControlTick(1,51,1016)==bool(mode==0));assert(applications==1&&sourceFrame==50&&data.dodgeTask==1&&dodgeApplied==1);if(mode)assert(dodgeCursor==17&&dodgeJobCursor==19);}
  ++cases;
 }
 // A hundred message wakes in one game frame admit one native discovery.
 for(int mode:{0,1}){
  reset(mode,true);runtimeDirectActions=true;externalInputFrame=false;
  assert(dodgeIndexNeeded(1,50,1000)&&dodgeControlTick(1,50,1000));
  for(int n=1;n<100;++n){
   assert(!dodgeIndexNeeded(1,50,1000+n));
   assert(!dodgeControlTick(1,50,1000+n));
  }
  assert(collections==1&&maintenance==1&&applications==1&&reverseCalls==unsigned(mode==0));
  assert(dodgeIndexNeeded(1,51,1100)&&dodgeControlTick(1,51,1100)&&collections==2);
  sh->featureConfigSeq+=2;
  assert(dodgeIndexNeeded(1,51,1101)&&dodgeControlTick(1,51,1101)&&collections==3);
  sh->dodgeMode=1-mode;
  assert(dodgeIndexNeeded(1,51,1102)&&dodgeControlTick(1,51,1102)&&collections==4);
  ++match;
  assert(dodgeIndexNeeded(1,51,1103)&&dodgeControlTick(1,51,1103)&&collections==5);
  ++cases;
 }
 reset(1,true);runtimeDirectActions=true;sourceReadable=false;
 assert(!dodgeControlTick(1,50,1000)&&collections==1);
 sourceReadable=true;
 assert(!dodgeIndexNeeded(1,50,1003)&&!dodgeControlTick(1,50,1003));
 assert(dodgeIndexNeeded(1,50,1004)&&dodgeControlTick(1,50,1004)&&collections==1);
 ++cases;
 reset(0,true);runtimeDirectActions=true;
 assert(dodgeControlTick(1,50,1000)&&collections==1);
 reverseDodgeRetryCount=1;queueRoom=false;
 assert(!dodgeIndexNeeded(1,50,1001));
 queueRoom=true;
 assert(dodgeIndexNeeded(1,50,1002)&&dodgeControlTick(1,50,1002));
 assert(collections==1&&reverseCalls==2&&applications==1);
 assert(!dodgeIndexNeeded(1,50,1003)&&!dodgeControlTick(1,50,1003));
 ++cases;
 reset(1,true);runtimeDirectActions=true;queueRoom=false;
 assert(dodgeControlTick(1,50,1000)&&collections==1&&dodgeRetryAt==0);
 assert(!dodgeIndexNeeded(1,50,1001)&&!dodgeControlTick(1,50,1001));
 queueRoom=true;
 assert(dodgeIndexNeeded(1,50,1002)&&dodgeControlTick(1,50,1002));
 assert(collections==1&&applications==2&&dodgeRetryAt==-1);
 ++cases;
 for(int mode:{0,1}){
  reset(mode,false);assert(dodgeControlTick(1,50,1000));complete();externalInputFrame=false;data.dodgeMode=1-mode;
  dodgeControlTick(1,51,1016);assert(!applications&&dodgeApplied==1);++cases;
  reset(mode,false);assert(dodgeControlTick(1,50,1000));complete();externalInputFrame=false;readable=false;
  assert(!dodgeControlTick(1,51,1016)&&!applications&&!dodgeApplied);readable=true;dodgeControlTick(1,52,1032);assert(applications==1&&sourceFrame==50);++cases;
  reset(mode,false);assert(dodgeControlTick(1,50,1000));complete();externalInputFrame=false;data.dodgeResultSeq=1;
  dodgeControlTick(1,51,1016);assert(!applications&&!dodgeApplied);data.dodgeResultSeq=2;dodgeControlTick(1,52,1032);assert(applications==1);++cases;
 }
 // Disabling reverse mode keeps ordinary active-job maintenance and external
 // result processing alive, without accepting an old reverse-mode answer.
 reset(0,false);assert(dodgeControlTick(1,50,1000));complete();data.dodgeEnabled=false;dodgeCount=1;dodgeJobs[0].active=true;
 assert(dodgeControlTick(1,51,1016));assert(!applications&&data.dodgeTask==2&&dodgeFrames.cursors(2)->at(2)==1);complete();externalInputFrame=false;dodgeControlTick(1,52,1032);assert(applications==1);++cases;
 // A previous-frame candidate can keep both modes moving even if the
 // shared exact-frame input pulse never fires.
 for(int mode:{0,1})for(bool internal:{false,true}){
  reset(mode,internal);externalInputFrame=false;
  assert(dodgeControlTick(1,51,1016,true));
  if(internal)assert(applications==1&&candidateApplications==1&&!notifies);
  else{
   assert(!applications&&notifies==1&&data.dodgeTask==1);
   complete();readable=false;
   assert(!dodgeControlTick(1,52,1032,true)&&!applications&&!dodgeApplied);
   readable=true;assert(dodgeControlTick(1,53,1048,true));
   assert(applications==1&&candidateApplications==1&&sourceFrame==51);
  }
  ++cases;
 }
 printf("PASS dodge routing: %u cases; both modes honor Host/Runtime selection, retain exact inputs, reject mode changes, retry incomplete/racing results and maintain disabled jobs\n",cases);
}
