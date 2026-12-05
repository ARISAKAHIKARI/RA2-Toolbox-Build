#pragma once
#include "world_frame_display_capture.h"
#include "world_frame_transport.h"
#include "../../external_reader/source/tactical_sampler.h"
#include <atomic>
#include <memory>

namespace worldframe {
// One observational producer, independent of the command publisher and
// CommandCaptureWorker. The game callback only supplies the owner/epoch.
// All capture, dependency imports, payload allocation and publication
// belong to the pinned low-priority thread.
template<bool ViewportOnly=false> class DisplayWorker {
 std::atomic<uint32_t> owner_{0},epoch_{1};
 std::atomic<bool> stopping_{false};
 HANDLE thread_=nullptr,event_=nullptr;HMODULE module_=nullptr;
 uint32_t launchAt_=0;bool launchTried_=false;
 static bool readLocal(uint32_t address,void*out,size_t bytes){
  if(!out||!range(address,bytes))return false;
  SIZE_T received=0;
  return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<LPCVOID>(uintptr_t(address)),out,bytes,&received)&&received==bytes;
 }
 struct Cadence {
  unsigned step=0;
  DWORD next(DWORD started){
   constexpr DWORD periods[]={16,17,17};
   const DWORD period=periods[step++%3],elapsed=GetTickCount()-started;
   return elapsed<period?period-elapsed:1;
  }
 };
 template<class Current>static void sampleViewport(Server&writer,const Key&boundary,const external::presentation::Options&options,Current current){
  using external::mainview::ReadStatus;
  ViewportFrame frame;frame.world=boundary;
  frame.display=external::display::inspectLive(readLocal);
  if(!frame.display.readable)return;
  if(frame.display.visible()){
   if(!(options.features&external::presentation::Options::ViewportReady))return;
   if(!external::mainview::sample(readLocal,frame.view,options.transform,&frame.display,&frame.status)){
    if(frame.status!=ReadStatus::DisplayHidden)return;
    frame.display.tactical=0;
   }else{
    if(frame.view.scenario!=boundary.scenario||frame.view.house!=boundary.house||frame.view.frame<boundary.frame)return;
    frame.bounds=external::mapbounds::sample(readLocal);
    int w=0,h=0;uint8_t side=0;
    frame.radarReady=readLocal(0x7F5BF8,&w,4)&&readLocal(0x886F94,&h,4)&&readLocal(0xA8EB7C,&side,1)&&
     w>=64&&w<=512&&h>=32&&h<=512&&w<=frame.view.screenW&&h+5<=frame.view.screenH;
    if(frame.radarReady)frame.radar={side?frame.view.screenW-w:0,0,w,h+5};
   }
  }else frame.status=ReadStatus::DisplayHidden;
  external::presentation::Options verified;
  if(current()&&writer.displayOptions(verified)&&verified.compatible(options))writer.publishViewport(frame);
 }
 struct TacticalReads {
  const Snapshot*frame=nullptr;
  std::unordered_map<uint32_t,uint32_t> wanted;
  std::unordered_map<uint64_t,RequestedSpan> exactWanted;
  uint32_t now=0;
  bool complete=false;
  void retain(uint32_t page){
   auto found=wanted.find(page);
   if(found!=wanted.end())found->second=now;
   else if(wanted.size()<DisplayPageLimit)wanted.emplace(page,now);
  }
  // A discovered dependency stays warm while a consumer actually uses it.
  // Preserve the missing byte range as well as the page: a partially
  // readable page may never succeed as a whole, even though its field does.
  void observe(uint32_t address,size_t size,bool ok){
   if(!range(address,size)|| (ok&&wanted.empty()&&exactWanted.empty()))return;
   for(uint32_t page=address&~4095u;page<uint64_t(address)+size;page+=4096){
    if(!ok)retain(page);
    else if(auto it=wanted.find(page);it!=wanted.end())it->second=now;
   }
   while(size){
    const uint32_t count=uint32_t(std::min<size_t>({size,256,PageSize-(address&(PageSize-1))}));
    const uint64_t key=(uint64_t(address)<<32)|count;
    auto it=exactWanted.find(key);
    if(it!=exactWanted.end())it->second.tick=now;
    else if(!ok&&exactWanted.size()<DisplayPageLimit&&!frame->observed(address,count))
     exactWanted.emplace(key,RequestedSpan{address,count,now});
    else if(!ok&&exactWanted.size()<DisplayPageLimit){
     // Observed failure is not readable coverage. Retry that field in the
     // next unsealed acquisition, rather than reading live in this one.
     uint8_t scratch[256];
     if(!frame->read(address,scratch,count))exactWanted.emplace(key,RequestedSpan{address,count,now});
    }
    address+=count;size-=count;
   }
  }
  void clear(){frame=nullptr;wanted.clear();exactWanted.clear();complete=false;}
  struct Read {
   TacticalReads*context;
   bool operator()(uint32_t address,void*out,size_t size)const{
    const bool ok=context->frame->read(address,out,size);
    context->observe(address,size,ok);
    if(!ok)context->complete=false;
    return ok;
   }
   void retainWorldPages(const std::vector<uint32_t>&pages)const{for(auto page:pages)context->retain(page);}
   template<class Work>bool isolatedVisual(Work work)const{
    const bool prior=context->complete;context->complete=true;
    const bool ok=work()&&context->complete;
    context->complete=prior;return ok;
   }
  };
  void bind(const Snapshot&source){frame=&source;now=source.key.tick;complete=true;}
  void appendRequests(std::vector<uint32_t>&pages,std::vector<RequestedSpan>&exact,uint32_t tick){
   exact.clear();
   for(auto it=exactWanted.begin();it!=exactWanted.end();){
    if(uint32_t(tick-it->second.tick)>500)it=exactWanted.erase(it);
    else{exact.push_back(it->second);++it;}
   }
   std::sort(exact.begin(),exact.end(),[](const RequestedSpan&a,const RequestedSpan&b){return a.address!=b.address?a.address<b.address:a.bytes<b.bytes;});
   for(auto it=wanted.begin();it!=wanted.end();){
    if(uint32_t(tick-it->second)>500)it=wanted.erase(it);
    else{if(pages.size()<MaxPages)pages.push_back(it->first);++it;}
   }
  }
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
 static DWORD WINAPI run(void*opaque){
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
  Cadence cadence;
  DWORD wait=100;
  while(poll(wait)){
   const auto now=GetTickCount();const auto owner=owner_.load(std::memory_order_acquire),epoch=epoch_.load(std::memory_order_acquire);
   Key boundary;external::presentation::Options options;
   if(!owner||!writer.wanted(owner,now)||!writer.displayDemandMask()||
      !writer.observedBoundary(boundary,now)||!writer.displayOptions(options)||!running(owner,epoch)){
    wait=100;continue;
   }
   sampleViewport(writer,boundary,options,[&]{return running(owner,epoch);});
   wait=cadence.next(now);
  }
 }
 void publishGraphs(){
  using Options=external::presentation::Options;
  Server writer(Server::Role::DisplayPublicationOnly);
  std::unique_ptr<DisplayCapture> capture;
  std::unique_ptr<external::TacticalSampler<typename TacticalReads::Read>> sampler;
  std::unique_ptr<external::presentation::Tactical> prepared;
  TacticalReads reads;
  Key sampledWorld;
  Options publishedOptions;
  std::vector<uint32_t> requested,requests;
  std::vector<RequestedSpan> exact;
  Server::DisplayRequestCursor requestCursor;
  uint32_t idleAt=GetTickCount(),lastOwner=0,lastEpoch=0;
  bool published=false;
  Cadence cadence;
  DWORD wait=100;
  while(poll(wait)){
   const uint32_t owner=owner_.load(std::memory_order_acquire),epoch=epoch_.load(std::memory_order_acquire),now=GetTickCount();
   if(owner!=lastOwner||epoch!=lastEpoch){
    writer.disconnect();requested.clear();requestCursor.valid=false;published=false;
    sampler.reset();reads.clear();
    lastOwner=owner;lastEpoch=epoch;
   }
   Key boundary{};Options options;
   const uint32_t profile=owner&&writer.wanted(owner,now)?writer.displayDemandMask():0;
   const auto current=[&]{return running(owner,epoch);};
   if(!profile||!writer.observedBoundary(boundary,now)||!writer.displayOptions(options)||!current()){
    wait=100;
    if(capture&&uint32_t(now-idleAt)>1000){
     writer.disconnect();capture.reset();sampler.reset();prepared.reset();
     requested.clear();reads.clear();requestCursor.valid=false;published=false;
    }
    continue;
   }
   idleAt=now;
   if(writer.viewportHidden(boundary)){wait=100;continue;}
   if(!capture)capture=std::make_unique<DisplayCapture>();
   if(!sampledWorld.sameWorld(boundary)){
    sampledWorld=boundary;sampler.reset();reads.clear();published=false;
   }
   const bool hadRequests=requestCursor.valid;
   const LONG priorRequests=requestCursor.seq;
   writer.readDisplayRequests(boundary,requested,&requestCursor);
   const bool sameRequests=hadRequests==requestCursor.valid&&(!hadRequests||priorRequests==requestCursor.seq);
   if(!(published&&sameRequests&&options==publishedOptions&&capture->reusable(boundary,profile,now))){
    requests=requested;reads.appendRequests(requests,exact,now);
    std::sort(requests.begin(),requests.end());
    requests.erase(std::unique(requests.begin(),requests.end()),requests.end());
    writer.announceDisplayCapture(boundary,profile);
    const auto*frame=capture->capture(boundary,profile,requests,readLocal,[]{return GetTickCount();},current,exact);
    published=false;
    if(frame&&current()&&writer.observes(frame->key)){
     const external::presentation::Tactical* payload=nullptr;
     if((profile&HostVisualBase)&&(options.features&Options::ViewportReady)){
      if(!sampler)sampler=std::make_unique<external::TacticalSampler<typename TacticalReads::Read>>(typename TacticalReads::Read{&reads});
      reads.bind(*frame);sampler->worldEpoch(frame->key.match);
      sampler->viewport(options.transform);sampler->displayStopped(options);
      sampler->unitPanelEnabled(options.features&Options::Panel);
      const auto&state=sampler->sample(frame->key.tick,options.flags,options.features&Options::Enemies,options.status,
       frame->key.serial,false,options.features&Options::Special,options.features&Options::Owned,true,options.features&Options::ReadSuperweapons,options.features&Options::ReadSuperweapons);
      uint32_t house=0,scenario=0;
      if(reads.complete&&state.status==1&&state.renderStatus==1&&
         readLocal(0xA83D4C,&house,4)&&house==frame->key.house&&
         readLocal(0xA8B230,&scenario,4)&&scenario==frame->key.scenario){
       if(!prepared)prepared=std::make_unique<external::presentation::Tactical>();
       using Tactical=external::presentation::Tactical;
       prepared->options=options;
       const auto required=prepared->required()&~uint32_t(Tactical::Passengers);
       if((sampler->completedDisplayGroups()&required)==required&&
          prepareCargo(prepared->cargo,state,options,reads,frame->key.house)){
        sampler->commitSample();sampler->prepareDisplay(*prepared,options);
        prepared->complete|=Tactical::Passengers;
        if(prepared->ready())payload=prepared.get();
       }
      }
      if(!payload)sampler->invalidateSample();
     }
     published=writer.publish(*frame,[&]{
      Options latest;
      return current()&&writer.observes(frame->key)&&writer.displayDemandMask()&&
       (!payload||(writer.displayOptions(latest)&&latest.compatible(options)));
     },payload);
     // A missing tactical dependency can recover on the next capture, even
     // while the native logic frame remains paused.
     if((profile&HostVisualBase)&&(options.features&Options::ViewportReady)&&!payload)published=false;
     publishedOptions=options;
    }
    if(!published)writer.clearDisplayCapture();
   }
   wait=cadence.next(now);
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
  if(!owner||!launch())return;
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
