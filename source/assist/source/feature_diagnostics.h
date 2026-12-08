#pragma once
// Debug-only transport, independent of the command ABI. Fixed-width, single writer.
// The Runtime never writes files or formats log lines; the Host reads this view.
#include <windows.h>
#include <stdint.h>
#include <type_traits>
namespace assist::featurediag {
constexpr uint32_t ProbeBit=1, LogBit=2, Schema=5;
enum Stage : unsigned {
 Dispatch, WorldCapture, UnitIndex, Catalogue, Input, Formation, MoOrders,
 Aircraft, BombBoard, LoadCalculation, AutoLoad, Repair, NativeOrders,
 UnloadAdmission, Unload, EjectObservation, OreObservation, OreReturn,
 CooperativeCapture, CooperativeDelivery, PlanningCapture, RuntimePlanner,
 MinerDefense, Dodge, Missile, Sticky, ReceiptObservation, Superweapon,
 Sell, PrivateQueue, NativePlacement, ViewZoom, SidebarView, SmallMap,
 Radar, Scroll, Summary, DisplayScan, TechMaintenance, InputLock,
 HostSample, HostSelection, HostCommand, HostCalculation, HostPlanner,
 HostCooperative, HostPointer, HostHotkey, HostConstruction, HostAirPath,
 PlannerCalculate, PlannerAdmission, PlannerReuse, PlannerDeferred, PlannerExpired,
 UnloadCalculation, PrivateDelivery, OrePauseObservation, SidebarProjection, HostResult, UnloadRoster,
 WorldReset, StartupRules, BackgroundGraphDeferred, DispatchGap, StartupAdmission, StartupSignatures,
 TickMaintenance, LifecycleProbe, SnapshotPublish, TickGateSkip, TickGateAdmit, ReadOnlyService,
 Count
};
inline constexpr const wchar_t* Names[Count]={
 L"dispatch",L"world-capture",L"unit-index",L"catalogue",L"input",L"formation",
 L"mo-orders",L"aircraft",L"bomb-board",L"load-calculation",L"auto-load",
 L"repair",L"native-orders",L"unload-admission",L"unload",L"eject-observation",
 L"ore-observation",L"ore-return",L"cooperative-capture",L"cooperative-delivery",
 L"planning-capture",L"runtime-planner",L"miner-defense",L"dodge",L"missile",
 L"sticky",L"receipt-observation",L"superweapon",L"sell",L"private-queue",
 L"native-placement",L"view-zoom",L"sidebar-view",L"small-map",L"radar",
 L"scroll",L"summary",L"display-scan",L"tech-maintenance",L"input-lock",
 L"host-sample",L"host-selection",L"host-command",L"host-calculation",
 L"host-planner",L"host-cooperative",L"host-pointer",L"host-hotkey",
 L"host-construction",L"host-air-path",L"planner-calculate",L"planner-admission",
 L"planner-reuse",L"planner-deferred",L"planner-expired",L"unload-calculation",
 L"private-delivery",L"ore-pause-observation",L"sidebar-projection",L"host-result",L"unload-roster",L"world-reset",L"startup-rules",L"background-graph-deferred",L"dispatch-gap",L"startup-admission",L"startup-signatures",
 L"tick-maintenance",L"lifecycle-probe",L"snapshot-publish",L"tick-gate-skip",L"tick-gate-admit",L"read-only-service"
};
struct Effects {
 uint32_t sent=0,queued=0,rejected=0,observed=0;
 uint64_t liveReads=0,sampleReads=0,readFailures=0,readBytes=0;
};
struct Row {
 uint32_t calls=0,sameFrameCalls=0,totalUs=0,maxUs=0,liveReads=0,sampleReads=0,
  readFailures=0,readBytes=0,trueResults=0,falseResults=0,sent=0,queued=0,
  rejected=0,observed=0,positiveResults=0,zeroResults=0,negativeResults=0;
 int32_t firstFrame=-1,lastFrame=-1;
};
struct Report {
 uint32_t schema=Schema,serial=0,match=0,intervalMs=0,tick=0,interrupted=0;
 Row rows[Count]{};
};
struct Wire {volatile LONG seq=0;Report report{};};
static_assert(sizeof(Row)==76 && sizeof(Report)==24+Count*76 && sizeof(Wire)==4+sizeof(Report),"cross-bit diagnostic layout");
inline void mapName(wchar_t* out,uint32_t pid,uint32_t owner){
 const wchar_t prefix[]=L"Local\\RA2AssistFeatureDiag5_";unsigned n=0;
 for(;prefix[n];++n)out[n]=prefix[n];
 const wchar_t hex[]=L"0123456789abcdef";
 for(int shift=28;shift>=0;shift-=4)out[n++]=hex[(pid>>shift)&15];
 out[n++]=L'_';
 for(int shift=28;shift>=0;shift-=4)out[n++]=hex[(owner>>shift)&15];
 out[n]=0;
}
inline uint32_t delta(uint64_t after,uint64_t before){
 const uint64_t difference=after>=before?after-before:0;
 return difference>UINT32_MAX?UINT32_MAX:uint32_t(difference);
}
struct Tracker {
 Report data{};DWORD thread=0,started=0;int current=-1,frame=-1;
 LARGE_INTEGER frequency{};bool enabled=false,hasWork=false;
 void begin(DWORD now,uint32_t match,int at){
  if(!enabled||data.match!=match){data={};data.match=match;started=now;hasWork=false;}
  enabled=true;thread=GetCurrentThreadId();frame=at;
  if(!frequency.QuadPart)QueryPerformanceFrequency(&frequency);
 }
 void context(DWORD now,uint32_t match,int at){if(enabled)begin(now,match,at);}
 void stop(){if(!enabled)return;enabled=hasWork=false;current=-1;data={};started=0;}
 void interrupted(){if(current>=0){++data.interrupted;current=-1;}}
 void read(bool sampled,bool ok,size_t bytes){
  if(!enabled||current<0||thread!=GetCurrentThreadId())return;
  auto&r=data.rows[current];if(sampled)++r.sampleReads;else ++r.liveReads;
  if(!ok)++r.readFailures;else r.readBytes+=uint32_t(bytes);
 }
 struct Scope {
  Tracker& t;Row& r;int previous;Effects before;LARGE_INTEGER start{};
  Scope(Tracker& tracker,Stage stage,Effects e):t(tracker),r(t.data.rows[stage]),previous(t.current),before(e){
   t.current=int(stage);t.hasWork=true;
   if(r.calls&&r.lastFrame==t.frame&&t.frame>=0)++r.sameFrameCalls;
   if(!r.calls)r.firstFrame=t.frame;
   r.lastFrame=t.frame;++r.calls;QueryPerformanceCounter(&start);
  }
  void finish(Effects after){
   LARGE_INTEGER end{};QueryPerformanceCounter(&end);
   uint32_t us=t.frequency.QuadPart&&end.QuadPart>=start.QuadPart?
    uint32_t((end.QuadPart-start.QuadPart)*1000000/t.frequency.QuadPart):0;
   r.totalUs+=us;if(us>r.maxUs)r.maxUs=us;
   r.sent+=delta(after.sent,before.sent);r.queued+=delta(after.queued,before.queued);
   r.rejected+=delta(after.rejected,before.rejected);r.observed+=delta(after.observed,before.observed);
   r.liveReads+=delta(after.liveReads,before.liveReads);r.sampleReads+=delta(after.sampleReads,before.sampleReads);
   r.readFailures+=delta(after.readFailures,before.readFailures);r.readBytes+=delta(after.readBytes,before.readBytes);
   t.current=previous;
  }
 };
 template<class Fn,class EffectFn> decltype(auto) run(Stage stage,Fn&& fn,EffectFn&& effects){
  if(!enabled)return fn();
  Scope scope(*this,stage,effects());
  if constexpr(std::is_void_v<decltype(fn())>){
   fn();scope.finish(effects());return;
  }else{
   auto result=fn();
   if constexpr(std::is_same_v<decltype(result),bool>){
    if(result)++scope.r.trueResults;else ++scope.r.falseResults;
   }else if constexpr(std::is_integral_v<decltype(result)> && std::is_signed_v<decltype(result)>){
    if(result>0)++scope.r.positiveResults;else if(result<0)++scope.r.negativeResults;else ++scope.r.zeroResults;
   }
   scope.finish(effects());return result;
  }
 }
 void elapsed(Stage stage,uint32_t us){
  if(!enabled)return;auto&r=data.rows[stage];hasWork=true;
  if(r.calls&&r.lastFrame==frame&&frame>=0)++r.sameFrameCalls;
  if(!r.calls)r.firstFrame=frame;r.lastFrame=frame;++r.calls;r.totalUs+=us;
  if(us>r.maxUs)r.maxUs=us;
 }
 bool due(DWORD now)const{return enabled&&hasWork&&DWORD(now-started)>=1000;}
 void take(DWORD now,Report& out){
  const uint32_t serial=data.serial+1;data.serial=serial?serial:1;
  data.intervalMs=now-started;data.tick=now;out=data;
  const auto match=data.match;const auto seq=data.serial;
  data={};data.match=match;data.serial=seq;started=now;hasWork=false;
 }
};
inline bool readReport(const Wire* wire,Report& out){
 for(unsigned i=0;i<3;++i){
  const LONG seq=wire->seq;if(seq&1)continue;MemoryBarrier();
  out=wire->report;MemoryBarrier();
  if(seq==wire->seq&&out.schema==Schema&&out.serial)return true;
 }
 return false;
}
}
