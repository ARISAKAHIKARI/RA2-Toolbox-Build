#pragma once
#include "game_core_isolation_win.h"
#include "performance_thread_name_win.h"
#include "world_frame_display_capture.h"
#include "world_frame_artwork_win.h"
#include "world_frame_transport.h"
#include "viewport_cadence.h"
#include "../../external_reader/source/tactical_sampler.h"
#include "../../external_reader/source/sidebar_shapes.h"
#include "../../external_reader/source/child_overlay_sample.h"
#include "../../external_reader/source/feedback_orders.h"
#include <atomic>
#include <chrono>
#include <memory>

namespace worldframe {
// One observational producer, independent of the command publisher and
// CommandCaptureWorker. The game callback only supplies the owner/epoch.
// All capture, dependency imports, payload allocation and publication
// belong to the pinned low-priority thread.
template<bool ViewportOnly=false,bool TacticalOnly=false> class DisplayWorker {
 std::atomic<uint32_t> owner_{0},epoch_{1};
 std::atomic<bool> stopping_{false};
 HANDLE thread_=nullptr,event_=nullptr;HMODULE module_=nullptr;
 uint32_t launchAt_=0,threadProbeAt_=0;bool launchTried_=false;
 static bool readLocal(uint32_t address,void*out,size_t bytes){
  if(!out||!range(address,bytes))return false;
  SIZE_T received=0;
  return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<LPCVOID>(uintptr_t(address)),out,bytes,&received)&&received==bytes;
 }
 struct Cadence {
  unsigned step=0;
  DWORD period(){constexpr DWORD periods[]={16,17,17};return periods[step++%3];}
  DWORD next(DWORD started){
   constexpr DWORD periods[]={16,17,17};
   const DWORD period=periods[step++%3],elapsed=GetTickCount()-started;
   return elapsed<period?period-elapsed:1;
  }
 };
 template<class Current>static void sampleViewport(Server&writer,const Key&boundary,const external::presentation::Options&options,
                                                   ViewportFrame&prior,external::presentation::Options&priorOptions,viewportcadence::ChildSample&children,uint32_t&fullAt,Current current){
  using external::mainview::ReadStatus;
  ViewportFrame frame;frame.world=boundary;
  const uint32_t now=GetTickCount();
  const bool fullDue=!fullAt||uint32_t(now-fullAt)>=16||!prior.world.sameWorld(boundary)||
   !priorOptions.compatible(options)||!priorOptions.children.same(options.children);
  frame.display=external::display::inspectLive(readLocal);
  if(!frame.display.readable)return;
  if(frame.display.visible()){
   if(!(options.features&external::presentation::Options::ViewportReady))return;
   if(!external::mainview::sample(readLocal,frame.view,options.transform,&frame.display,&frame.status)){
    if(frame.status!=ReadStatus::DisplayHidden)return;
    frame.display.tactical=0;children.reset();
   }else{
    if(frame.view.scenario!=boundary.scenario||frame.view.house!=boundary.house||frame.view.frame<boundary.frame)return;
    // High-rate samples are useful only when native geometry changes.
    // Keep a regular full heartbeat and immediately publish changed camera
    // or display identity. Do not republish 500 identical rectangles/sec.
    if(!fullDue&&prior.display.visible()&&prior.status==ReadStatus::Ready&&
       external::mainview::sameViewport(prior.view,frame.view))return;
    // Camera-only publications reuse the last full viewport's ancillary
    // facts. High-rate movement must not multiply the map/child/cursor
    // sampling cadence. A geometry change requires a fresh full sample.
    const bool geometryChanged=prior.status!=ReadStatus::Ready||
     prior.view.screenW!=frame.view.screenW||prior.view.screenH!=frame.view.screenH||
     prior.view.x!=frame.view.x||prior.view.y!=frame.view.y||
     prior.view.width!=frame.view.width||prior.view.height!=frame.view.height;
    if(!fullDue&&!geometryChanged){
     const auto view=frame.view;const auto display=frame.display;
     frame=prior;frame.world=boundary;frame.view=view;frame.display=display;frame.status=ReadStatus::Ready;
    }else{
    if(options.features&external::presentation::Options::OfflineToolCursor){
     frame.offlineToolsReadable=readLocal(0x880998,frame.offlineTools,sizeof frame.offlineTools);
     if(frame.offlineToolsReadable&&(frame.offlineTools[0]||frame.offlineTools[1]))
      frame.offlineCursorReadable=readLocal(0x87F7E8+0x555C,frame.offlineCursorState,sizeof frame.offlineCursorState);
    }
    frame.bounds=external::mapbounds::sample(readLocal);
    int w=0,h=0;uint8_t side=0;
    frame.radarReady=readLocal(0x7F5BF8,&w,4)&&readLocal(0x886F94,&h,4)&&readLocal(0xA8EB7C,&side,1)&&
     w>=64&&w<=512&&h>=32&&h<=512&&w<=frame.view.screenW&&h+5<=frame.view.screenH;
    if(frame.radarReady)frame.radar={side?frame.view.screenW-w:0,0,w,h+5};
    // Child positions/line endpoints are world-space observations, not
    // camera offsets. Keep their established <=60 Hz acquisition while
    // the independent viewport is published at the display's higher rate.
    frame.children=children.observe(options.children,now,[&](auto&next){
     return external::childoverlay::sample(readLocal,options.children,frame.view,boundary.match,next);
    });
    }
   }
  }else {frame.status=ReadStatus::DisplayHidden;children.reset();}
  if(options.flags&assist::UnsafeTech){
   const auto now=GetTickCount();
   if(prior.world.sameWorld(boundary)&&prior.productionProgress.valid(boundary.match,boundary.house)){
    frame.productionProgress=prior.productionProgress;
   }
   if(fullDue&&(!frame.productionProgress.tick||uint32_t(now-frame.productionProgress.tick)>=150))
    external::production::sampleProgress(readLocal,boundary.match,boundary.house,now,frame.productionProgress);
  }
  external::presentation::Options verified;
  if(!current()||!writer.displayOptions(verified)||!verified.compatible(options))return;
  if(!verified.children.same(options.children))frame.children={};
  if(writer.publishViewport(frame)){prior=frame;priorOptions=options;if(fullDue)fullAt=now;}
 }
 struct TacticalReads {
  Snapshot*frame=nullptr;
  const void*source=nullptr;
  bool (*readSource)(const void*,uint32_t,void*,size_t)=nullptr;
  bool complete=false;uint32_t firstFailure=0;
  template<class Live>void bind(Snapshot&snapshot,const Live&live){
   frame=&snapshot;source=&live;complete=true;firstFailure=0;
   readSource=[](const void*opaque,uint32_t address,void*out,size_t size){
    return (*static_cast<const Live*>(opaque))(address,out,size);
   };
  }
  void clear(){frame=nullptr;source=nullptr;readSource=nullptr;complete=false;}
  struct Read {
   TacticalReads*context;
   bool operator()(uint32_t address,void*out,size_t size)const{
    if(!context->frame||!context->readSource){context->complete=false;return false;}
    const auto live=[&](uint32_t at,void*dest,size_t bytes){
     return context->readSource(context->source,at,dest,bytes);
    };
    const bool ok=context->frame->capture(live,address,out,size);
    if(!ok){context->complete=false;if(!context->firstFailure)context->firstFailure=address;}
    return ok;
   }
   // Cached catalogue metadata is a model, not a lease on raw game pages.
   // The current model's actual reads join the current acquisition.
   void retainWorldPages(const std::vector<uint32_t>&)const{}
   template<class Work>bool isolatedVisual(Work work)const{
    const bool prior=context->complete;context->complete=true;
    const bool ok=work()&&context->complete;
    context->complete=prior;return ok;
   }
  };
 };
 static bool prepareCargo(external::presentation::Cargo&out,const assist::Snapshot&state,
  const external::presentation::Options&options,TacticalReads&reads,uint32_t house){
  using external::presentation::Options;
  out.count=0;
  if(!(options.features&(Options::InspectCargo|Options::WarnCargo)))return true;
  const auto&t=options.transform;
  const typename TacticalReads::Read read{&reads};
  return read.isolatedVisual([&]{
   const external::Projection projection{state.cameraX,state.cameraY,t.active?t.logical.w:state.width-160,
    t.active?t.logical.h:state.height,external::projectionZScale(read)};
   const auto passengers=external::passengers::sampleChecked(read,house,projection,options.features&Options::InspectCargo,
    options.features&Options::WarnCargo,options.features&Options::OwnCargo,options.features&Options::AllCargo,
    options.features&Options::DangerousCargo);
   if(!passengers.complete||!reads.complete||passengers.bubbles.size()>out.bubbles.size())return false;
   for(const auto&from:passengers.bubbles){
    auto&to=out.bubbles[out.count++];
    to.id=from.id;to.color=from.color;to.x=from.x;to.y=from.y;
    to.dangerous=from.dangerous;to.groupCount=uint32_t(from.groups.size());
    std::copy_n(from.groups.begin(),std::min(to.groups.size(),from.groups.size()),to.groups.begin());
   }
   return true;
  });
 }
 static bool prepareRally(external::presentation::RallySample&out,const assist::Snapshot&state,
  const external::presentation::Options&options,TacticalReads&reads,uint32_t house){
  using external::presentation::Options;
  namespace nf=external::nativefeedback;
  out={};
  if(!(options.features&Options::AirportRally))return true;
  const typename TacticalReads::Read read{&reads};
  external::presentation::RallySample model{};
  model.match=state.match;model.tick=state.sampledTick;model.frame=state.frame;
  const bool ok=read.isolatedVisual([&]{
   uint32_t head[6]{},again[6]{},p=0,owner=0,type=0,cell=0,id=0,verify=0,vt=0;
   if(!read(0xA8ECB8,head,sizeof head)||head[4]>head[2]||head[4]>8192)return false;
   if(head[4]!=1)return true;
   if(!nf::range(head[1],4)||!read(head[1],&p,4)||!nf::range(p,0x524)||!read(p,&vt,4))return false;
   if(vt!=0x7E3EBC)return true;
   if(!read(p+0x10,&id,4)||!id||!read(p+0x21C,&owner,4))return false;
   if(owner!=house)return true;
   if(!read(p+0x520,&type,4)||!nf::range(type,0xEBC))return false;
   int factory=-1,hp=0;uint8_t flags[4]{};
   if(!read(type+0xEB8,&factory,4))return false;
   if(factory!=3)return true;
   if(!read(p+0x6C,&hp,4)||!read(p+0x80,flags,4))return false;
   if(hp<=0||flags[1])return true;
   if(!read(p+0x218,&cell,4))return false;
   if(!cell)return true;
   if(!nf::range(cell,0x144)||!read(cell,&vt,4))return false;
   if(vt!=0x7E4EEC)return true;
   external::mainview::View view{};
   const double zscale=external::projectionZScale(read);
   double x=0,y=0,tx=0,ty=0;
   if(!nf::actionPoint(read,p,view,zscale,x,y)||!nf::actionPoint(read,cell,view,zscale,tx,ty)||
      !read(p+0x218,&verify,4)||verify!=cell||!read(p+0x10,&verify,4)||verify!=id||
      !read(p+0x21C,&verify,4)||verify!=house||!read(0xA8ECB8,again,sizeof again)||
      again[1]!=head[1]||again[4]!=1||!read(head[1],&verify,4)||verify!=p||
      !read(0xA83D4C,&verify,4)||verify!=house)return false;
   model.present=1;model.x=float(x);model.y=float(y);model.tx=float(tx);model.ty=float(ty);return true;
  });
  if(ok)out=model;
  return ok;
 }
 static bool prepareSuperweapons(external::presentation::SuperweaponSample&out,const assist::Snapshot&state,
  const external::presentation::Options&options,TacticalReads&reads,uint32_t house,std::vector<swsidebar::Entry>&entries,std::vector<swsidebar::Entry>&staging){
  out={};
  if(!(options.features&external::presentation::Options::SuperweaponPanel))return true;
  const typename TacticalReads::Read read{&reads};
  entries.clear();
  int w=0,h=0,right=0;
  const bool ok=read.isolatedVisual([&]{
   if(!swsidebar::sample(read,entries,w,h,right,options.transform,&staging)||entries.size()>out.entries.size())return false;
   return std::all_of(entries.begin(),entries.end(),[&](const auto&e){return e.house==house;});
  });
  if(!ok)return false;
  out.match=state.match;out.tick=state.sampledTick;out.frame=state.frame;
  out.screenW=w;out.screenH=h;out.mapRight=right;out.count=uint32_t(entries.size());
  std::copy(entries.begin(),entries.end(),out.entries.begin());
  return true;
 }
 static DWORD WINAPI run(void*opaque){
  coreisolation::applyRuntimeWorker();
  performancethread::name(ViewportOnly?L"RA2 Runtime Viewport":TacticalOnly?L"RA2 Runtime Tactical":L"RA2 Runtime Scene");
  auto*self=static_cast<DisplayWorker*>(opaque);
  SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
  if constexpr(ViewportOnly)self->publishViewports();
  else self->publishGraphs();
  const HMODULE module=self->module_;
  FreeLibraryAndExitThread(module,0);return 0;
 }
 bool running(uint32_t owner,uint32_t epoch)const{
  return !stopping_.load(std::memory_order_acquire)&&owner==owner_.load(std::memory_order_acquire)&&epoch==epoch_.load(std::memory_order_acquire);
 }
 bool poll(DWORD wait)const{
  return !stopping_.load(std::memory_order_acquire)&&WaitForSingleObject(event_,wait)!=WAIT_FAILED&&!stopping_.load(std::memory_order_acquire);
 }
 void publishViewports(){
  Server writer(Server::Role::ViewportPublicationOnly);
  ViewportFrame prior{};external::presentation::Options priorOptions{};viewportcadence::ChildSample children;Key viewportWorld{};uint32_t fullAt=0;
  // Runtime's small camera publication has its own high-resolution clock.
  // Do not accelerate the full Scene/Tactical graph, native rendering or
  // game logic; only this small checked read-only observation.
  using ViewClock=viewportcadence::Clock;
  HANDLE timer=CreateWaitableTimerExW(nullptr,nullptr,0x2,TIMER_ALL_ACCESS);
  if(!timer)timer=CreateWaitableTimerW(nullptr,FALSE,nullptr);
  struct TimerOwner{HANDLE h;~TimerOwner(){if(h)CloseHandle(h);}} timerOwner{timer};
  auto deadline=ViewClock::now();
  auto waitForViewport=[&]{
   if(stopping_.load(std::memory_order_acquire))return false;
   const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(deadline-ViewClock::now()).count();
   if(ns<=0)return true;
   LARGE_INTEGER due{};due.QuadPart=-((ns+99)/100);
   const bool armed=timer&&SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE);
   HANDLE handles[]{event_,timer};
   const auto timeout=armed?INFINITE:DWORD((ns+999999)/1000000);
   return WaitForMultipleObjects(armed?2:1,handles,FALSE,timeout)!=WAIT_FAILED&&!stopping_.load(std::memory_order_acquire);
  };
  while(waitForViewport()){
   const auto started=ViewClock::now();const auto now=GetTickCount();const auto owner=owner_.load(std::memory_order_acquire),epoch=epoch_.load(std::memory_order_acquire);
   Key boundary;external::presentation::Options options;
   if(!owner||!writer.wanted(owner,now)||!writer.displayDemandMask()||
      !writer.observedBoundary(boundary,now)||!writer.displayOptions(options)||!running(owner,epoch)){
    deadline=started+std::chrono::milliseconds(100);continue;
   }
   if(!viewportWorld.sameWorld(boundary)){children.reset();fullAt=0;viewportWorld=boundary;}
   sampleViewport(writer,boundary,options,prior,priorOptions,children,fullAt,[&]{return running(owner,epoch);});
   const int requested=prior.display.visible()?options.viewportRate():60;
   deadline=viewportcadence::next(started,ViewClock::now(),requested);
  }
 }
 void publishGraphs(){
  using Options=external::presentation::Options;
  Server writer(TacticalOnly?Server::Role::TacticalPublicationOnly:Server::Role::DisplayPublicationOnly);
  std::unique_ptr<DisplayCapture> capture;
  std::unique_ptr<external::TacticalSampler<typename TacticalReads::Read>> sampler;
  std::unique_ptr<external::presentation::Tactical> prepared;
  TacticalReads reads;
  std::vector<swsidebar::Entry> superweaponScratch,superweaponStaging;
  Key sampledWorld;
  Options publishedOptions;
  std::unique_ptr<external::presentation::Tactical> lastPrepared;
  DisplayHealth health;
  artwork::Writer artBank;artwork::Pending artPending;bool repairPending=false;

  uint32_t idleAt=GetTickCount(),lastOwner=0,lastEpoch=0,gapSince=0;
  bool published=false;
  Cadence cadence;
  DWORD wait=100;
  while(poll(wait)){
   using Clock=std::chrono::steady_clock;
   const auto iterationAt=Clock::now();
   const auto elapsedUs=[](Clock::time_point at){return uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-at).count());};
   const auto elapsedMs=[&](Clock::time_point at){return uint32_t(elapsedUs(at)/1000);};
   const uint32_t owner=owner_.load(std::memory_order_acquire),epoch=epoch_.load(std::memory_order_acquire),now=GetTickCount();
   if(owner!=lastOwner||epoch!=lastEpoch){
    writer.disconnect();artBank.close();artPending.reset();repairPending=false;published=false;
    sampler.reset();reads.clear();lastPrepared.reset();
    lastOwner=owner;lastEpoch=epoch;health={};gapSince=0;
   }
   Key boundary{};Options options;
   const uint32_t profile=owner&&writer.wanted(owner,now)?writer.displayLaneDemand():0;
   const auto current=[&]{return running(owner,epoch);};
   const bool boundaryReady=profile&&writer.observedBoundary(boundary,now);
   const bool optionsReady=boundaryReady&&writer.displayOptions(options);
   const auto observeGap=[&](uint32_t at){
    if(gapSince)health.maxGapMs=std::max(health.maxGapMs,uint32_t(at-gapSince));
   };
   const auto blocked=[&](DisplayStage stage){
    health.stage=stage;health.updated=GetTickCount();++health.blocked;health.profile=profile;
    observeGap(health.updated);
    writer.reportDisplayHealth(health);
   };
   if(!profile){
    gapSince=0;
    if(health.stage!=DisplayStage::Idle){
     health.stage=DisplayStage::Idle;health.updated=now;health.profile=0;health.consecutive=0;
     writer.reportDisplayHealth(health);
    }
   }else if(!gapSince||health.profile!=profile)gapSince=now;
   if(!profile||!boundaryReady||!optionsReady||!current()){
    if(profile)blocked(!boundaryReady?DisplayStage::Boundary:!optionsReady?DisplayStage::Options:DisplayStage::Cancelled);
    wait=100;
    if(!profile&&capture&&uint32_t(now-idleAt)>1000){
     writer.disconnect();capture.reset();sampler.reset();prepared.reset();lastPrepared.reset();
     reads.clear();published=false;
    }
    continue;
   }
   idleAt=now;
   if(writer.viewportHidden(boundary)){gapSince=0;blocked(DisplayStage::Hidden);wait=100;continue;}
   if(!capture)capture=std::make_unique<DisplayCapture>();
   if(!sampledWorld.sameWorld(boundary)){
    // Pending artwork holds native addresses from its original world.
    // Retire it before any new capture, even if that capture fails.
    if constexpr(!TacticalOnly){artBank.close();artPending.reset();repairPending=false;}
    sampledWorld=boundary;sampler.reset();reads.clear();lastPrepared.reset();published=false;health={};health.match=boundary.match;gapSince=now;
   }
   if(TacticalOnly&&(profile&HostVisualBase)&&!(options.features&Options::ViewportReady)){blocked(DisplayStage::ViewportPending);wait=16;continue;}
   if(!(published&&options==publishedOptions&&capture->reusable(boundary,profile,now))){
    if(!health.firstAttempt)health.firstAttempt=now;
    ++health.attempts;health.stage=DisplayStage::Sampling;health.updated=now;health.profile=profile;health.frame=boundary.frame;
    health.modelMs=health.captureMs=health.publishMs=health.missingGroups=health.firstModelReadFailure=0;
    writer.reportDisplayHealth(health);
    bool modelComplete=false,cargoComplete=false;external::presentation::RallySample rally{};external::presentation::SuperweaponSample superweapons{};const auto captureAt=GetTickCount();
    writer.announceDisplayCapture(boundary,profile);
    const bool needModel=TacticalOnly&&(profile&HostVisualBase)&&(options.features&Options::ViewportReady);
    const auto prepare=[&](Snapshot&building,const auto&checked){
     if(!needModel){modelComplete=true;return true;}
     const auto modelAt=GetTickCount();
     auto*frame=&building;
     {
      if(!sampler)sampler=std::make_unique<external::TacticalSampler<typename TacticalReads::Read>>(typename TacticalReads::Read{&reads});
      reads.bind(*frame,checked);sampler->worldEpoch(frame->key.match);
      sampler->viewport(options.transform);sampler->displayStopped(options);
      sampler->unitPanelEnabled(options.features&Options::Panel);sampler->specialModelMode((options.features&Options::SpecialModels)!=0);
      const auto&state=sampler->sample(frame->key.tick,options.flags,options.features&Options::Enemies,options.status,
       frame->key.serial,false,options.features&Options::Special,options.features&Options::Owned,true,options.features&Options::ReadSuperweapons,options.features&Options::ReadSuperweapons);
      if(reads.complete&&state.status==1&&state.renderStatus==1){
       if(!prepared)prepared=std::make_unique<external::presentation::Tactical>();
       using Tactical=external::presentation::Tactical;
       prepared->options=options;
       const auto required=prepared->required()&~uint32_t(Tactical::Passengers|Tactical::Rally|Tactical::Superweapons);
       health.missingGroups=(required&~sampler->completedDisplayGroups())|sampler->auxiliaryFailedGroups();
       cargoComplete=prepareCargo(prepared->cargo,state,options,reads,frame->key.house);
       if(!cargoComplete)health.missingGroups|=Tactical::Passengers;
       if(!prepareRally(rally,state,options,reads,frame->key.house))health.missingGroups|=Tactical::Rally;
       if(!prepareSuperweapons(superweapons,state,options,reads,frame->key.house,superweaponScratch,superweaponStaging))health.missingGroups|=Tactical::Superweapons;
       health.firstModelReadFailure=reads.firstFailure;health.modelMs=GetTickCount()-modelAt;
       reads.clear();modelComplete=true;return true;
      }
      health.firstModelReadFailure=reads.firstFailure;health.modelMs=GetTickCount()-modelAt;
      reads.clear();return false;
     }
    };
    const auto artwork=[&](Snapshot&building,const auto&optionalRead){
     if(!needModel||!(options.flags&assist::Production)||!sampler)return;
     const auto&state=sampler->state();
     const auto read=[&](uint32_t at,void*out,size_t bytes){
      // Guard page admission before capture() can allocate a new page.
      if(building.pageCount()>=MaxPages-16)return false;
      return building.capture(optionalRead,at,out,bytes);
     };
     external::sidebar::captureDependencies(read,state.width,state.height);
    };
    const auto*frame=capture->capturePrepared(boundary,profile,readLocal,[]{return GetTickCount();},current,prepare,TacticalOnly,artwork);
    health.captureMs=GetTickCount()-captureAt;health.calls=capture->calls;health.readBytes=uint32_t(capture->bytes);health.budgetLevel=capture->budgetLevel();
    health.pages=frame?uint32_t(frame->pages.size()):0;
    if(frame){++health.captured;health.frame=frame->key.frame;}
    const auto publishAt=GetTickCount();
    published=false;
    if(frame&&current()&&writer.observes(frame->key)){
     const external::presentation::Tactical* payload=nullptr;
     if(needModel){
      sampler->prepareDisplay(*prepared,options,true);
      const auto*prior=lastPrepared&&lastPrepared->options.compatible(options)?lastPrepared.get():nullptr;
      prepared->finishCargo(cargoComplete,prior&&(prior->complete&external::presentation::Tactical::Passengers)?&prior->cargo:nullptr);
      prepared->finishGroups(prior);prepared->rally=rally;prepared->superweapons=superweapons;prepared->finishAuxiliary();
      if(prepared->ready())payload=prepared.get();
     }
     if(!needModel||payload)published=writer.publish(*frame,[&]{
      Options latest;
      return current()&&writer.observes(frame->key)&&writer.displayLaneDemand()&&
       (!payload||(writer.displayOptions(latest)&&latest.compatible(options)));
     },payload);
     if(published&&needModel){
      sampler->commitSample();
      // Move the accepted model into the retained slot without copying its
      // large fixed-capacity arrays. The next attempt uses separate storage.
      prepared.swap(lastPrepared);
     }
     publishedOptions=options;
    }
    health.publishMs=GetTickCount()-publishAt;
    const auto finishedAt=GetTickCount();
    observeGap(finishedAt);
    if(published)gapSince=finishedAt;
    if constexpr(!TacticalOnly){
     if(published&&frame&&(profile&(Visual|Resources))&&current()&&artBank.bind(frame->key)){
      if(artBank.revision())artPending.collect(frame->key,capture->artworkRoots());
     }
    }
    using CaptureStatus=DisplayCapture::Status;
    const auto reason=published?DisplayStage::Ready:frame?DisplayStage::Transport:
     capture->status==CaptureStatus::Cancelled?DisplayStage::Cancelled:
     capture->status==CaptureStatus::InvalidWorld?DisplayStage::World:
     capture->status==CaptureStatus::Budget?DisplayStage::Budget:
     !modelComplete?DisplayStage::Model:DisplayStage::Graph;
    health.finish(reason,finishedAt);writer.reportDisplayHealth(health);
    // Never replace an accepted tactical model with an unfinished one.
    // Ordinary cadence continues; there is no dependency feedback loop.
    if(!published){
     if(needModel&&sampler)sampler->discardDisplayCandidate();
     writer.clearDisplayCapture();
    }
   }else if(health.stage!=DisplayStage::Ready){
    // A still-reusable publication can immediately satisfy returning demand.
    health.stage=DisplayStage::Ready;health.updated=now;health.profile=profile;
    gapSince=now;writer.reportDisplayHealth(health);
   }
   // Compute the existing Scene throttle from dynamic work, before artwork.
   // Use the remaining interval for resources, not a separate low byte quota.
   const uint64_t sceneUs=elapsedUs(iterationAt);
   const uint32_t sceneWork=uint32_t((sceneUs+999)/1000);
   uint32_t period=cadence.period();
   if constexpr(!TacticalOnly){
    if(health.readBytes){
     const uint32_t bytesPeriod=uint32_t((uint64_t(health.readBytes)*1000+402653183)/402653184);
     period=std::max(period,std::clamp(std::max(bytesPeriod,(sceneWork*5+2)/3),16u,66u));
    }
    const uint64_t periodUs=uint64_t(period)*1000;
    const uint64_t spareUs=periodUs>sceneUs+2000?periodUs-sceneUs-2000:0;
    const uint32_t artRevision=artBank.revision();
    // Recovery must run before the empty-queue gate, even while the next
    // inventory audit is cooling down. It only admits observed roots.
    if(current()&&(profile&(Visual|Resources))&&artRevision&&writer.observes(sampledWorld))
     artPending.recoverObserved(now);
    const bool pendingArt=artPending.runnable(now);
    const bool auditDue=artRevision&&artBank.validationDue(now);
    if(current()&&(profile&(Visual|Resources))&&artRevision&&writer.observes(sampledWorld)&&
      (pendingArt||repairPending||auditDue)){
     // Neither an endless initial-load queue nor a busy Scene can starve
     // validation permanently. Publish dynamic Scene first; then use the
     // spare budget with a bounded 1ms maintenance floor.
     const uint64_t budgetUs=std::max(spareUs,uint64_t(1000));
     const auto artAt=Clock::now();
     health.artBudgetMs=uint32_t((budgetUs+999)/1000);
     const auto more=[&]{return elapsedUs(artAt)<budgetUs&&current()&&writer.observes(sampledWorld);};
     const bool deferredRepair=repairPending;
     const uint64_t verifyUs=artwork::verificationSlice(budgetUs,pendingArt,deferredRepair);
     const auto moreVerify=[&]{return more()&&elapsedUs(artAt)<verifyUs;};
     if((auditDue||repairPending)&&moreVerify()){
      repairPending=!artBank.validateScheduled(readLocal,moreVerify,GetTickCount());
      // Never start a new atomic repair at the tail of a budget. An already
      // deferred mismatch has first claim on the next full work slice.
      if(repairPending&&more()&&(deferredRepair||elapsedUs(artAt)+500<budgetUs)){
       repairPending=false;
       if(!artBank.repairLeaf(readLocal)){
        artwork::Root retry{};uint32_t domain=0;
        if(artBank.invalidateStandalone(retry))artPending.retryRoot(retry);
        else if(published&&artBank.invalidateDomain(domain))artPending.restartDomain(sampledWorld,capture->artworkRoots(),domain);
        else{
         artBank.reportValidationRetirement();artPending.reset();
         if(!artBank.rotate())artBank.close();
         if(published&&artBank.revision())artPending.collect(sampledWorld,capture->artworkRoots());
        }
       }
      }
     }
     const auto loadAt=Clock::now();
     health.artVerifyMs=elapsedMs(artAt);
     if(!repairPending&&artBank.revision()&&more()&&artPending.runnable(GetTickCount()))
      artPending.workUntil(readLocal,artBank,[]{return GetTickCount();},[&](const artwork::Report&r){artBank.report(r);},more);
     health.artLoadMs=elapsedMs(loadAt);
     artBank.progress(artPending);
     const uint64_t artUs=elapsedUs(artAt);
     const uint32_t artMs=uint32_t((artUs+999)/1000);
     ++health.artPasses;health.artOverruns+=artUs>budgetUs;
     health.artMaxMs=std::max(health.artMaxMs,artMs);
     health.artLoadTotalMs+=health.artLoadMs;health.artVerifyTotalMs+=health.artVerifyMs;
    }else health.artBudgetMs=health.artLoadMs=health.artVerifyMs=0;
    health.sceneWorkMs=sceneWork;health.scenePeriodMs=period;
    writer.reportDisplayHealth(health);
   }
   const uint64_t usedUs=elapsedUs(iterationAt),periodUs=uint64_t(period)*1000;
   wait=periodUs>usedUs?DWORD(std::max<uint64_t>(1,(periodUs-usedUs+999)/1000)):1;
  }
 }
 void reap(){
  if(!thread_||WaitForSingleObject(thread_,0)!=WAIT_OBJECT_0)return;
  CloseHandle(thread_);CloseHandle(event_);thread_=event_=nullptr;module_=nullptr;launchTried_=false;
 }
 bool launch(){
  reap();if(thread_)return !stopping_.load(std::memory_order_acquire);
  const uint32_t now=GetTickCount();
  if(launchTried_&&uint32_t(now-launchAt_)<1000)return false;
  launchAt_=now;launchTried_=true;
  HMODULE pin=nullptr;
  if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&run),&pin))return false;
  HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
  if(!event){FreeLibrary(pin);return false;}
  module_=pin;event_=event;stopping_.store(false,std::memory_order_release);
  thread_=CreateThread(nullptr,0,run,this,0,nullptr);
  if(!thread_){CloseHandle(event_);event_=nullptr;module_=nullptr;FreeLibrary(pin);return false;}
  return true;
 }
public:
 DisplayWorker()=default;DisplayWorker(const DisplayWorker&)=delete;DisplayWorker&operator=(const DisplayWorker&)=delete;
 ~DisplayWorker(){if(thread_)CloseHandle(thread_);if(event_)CloseHandle(event_);}
 void request(uint32_t owner){
  if(!owner)return;
  const uint32_t now=GetTickCount();
  // Stable subscriptions do not need a kernel thread-handle probe on every
  // native callback. Owner changes, invalidation and stop remain immediate.
  if(thread_&&owner_.load(std::memory_order_acquire)==owner&&!stopping_.load(std::memory_order_acquire)&&uint32_t(now-threadProbeAt_)<250)return;
  threadProbeAt_=now;
  if(!launch())return;
  if(owner_.exchange(owner,std::memory_order_acq_rel)!=owner)SetEvent(event_);
 }
 void invalidate(){
  owner_.store(0,std::memory_order_release);epoch_.fetch_add(1,std::memory_order_acq_rel);
  if(event_)SetEvent(event_);
 }
 bool stop(){
  stopping_.store(true,std::memory_order_release);invalidate();reap();return !thread_;
 }
};
}
