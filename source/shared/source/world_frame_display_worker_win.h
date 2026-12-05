#pragma once
#include "world_frame_display_capture.h"
#include "world_frame_transport.h"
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
 template<class Current>static void sampleViewport(Server&writer,const Key&boundary,const ViewportRequest&options,Current current){
  using external::mainview::ReadStatus;
  ViewportFrame frame;frame.world=boundary;
  frame.display=external::display::inspectLive(readLocal);
  if(!frame.display.readable)return;
  if(frame.display.visible()){
   if(!options.ready)return;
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
  ViewportRequest verified;
  if(current()&&writer.viewportRequest(verified)&&verified==options)writer.publishViewport(frame);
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
   Key boundary;ViewportRequest options;
   if(!owner||!writer.wanted(owner,now)||!writer.displayDemandMask()||
      !writer.observedBoundary(boundary,now)||!writer.viewportRequest(options)||!running(owner,epoch)){
    wait=100;continue;
   }
   sampleViewport(writer,boundary,options,[&]{return running(owner,epoch);});
   wait=cadence.next(now);
  }
 }
 void publishGraphs(){
  Server writer(Server::Role::DisplayPublicationOnly);
  std::unique_ptr<DisplayCapture> capture;
  std::vector<uint32_t> requests;
  Server::DisplayRequestCursor requestCursor;
  uint32_t idleAt=GetTickCount(),lastOwner=0,lastEpoch=0;
  bool published=false;
  Cadence cadence;
  DWORD wait=100;
  while(poll(wait)){
   const uint32_t owner=owner_.load(std::memory_order_acquire),epoch=epoch_.load(std::memory_order_acquire),now=GetTickCount();
   if(owner!=lastOwner||epoch!=lastEpoch){
    writer.disconnect();requests.clear();requestCursor.valid=false;published=false;
    lastOwner=owner;lastEpoch=epoch;
   }
   Key boundary{};
   const uint32_t profile=owner&&writer.wanted(owner,now)?writer.displayDemandMask():0;
   const auto current=[&]{return running(owner,epoch);};
   if(!profile||!writer.observedBoundary(boundary,now)||!current()){
    wait=100;
    if(capture&&uint32_t(now-idleAt)>1000){
     writer.disconnect();capture.reset();requests.clear();requestCursor.valid=false;published=false;
    }
    continue;
   }
   idleAt=now;
   if(writer.viewportHidden(boundary)){wait=100;continue;}
   if(!capture)capture=std::make_unique<DisplayCapture>();
   const bool hadRequests=requestCursor.valid;
   const LONG priorRequests=requestCursor.seq;
   writer.readDisplayRequests(boundary,requests,&requestCursor);
   const bool sameRequests=hadRequests==requestCursor.valid&&(!hadRequests||priorRequests==requestCursor.seq);
   if(!(published&&sameRequests&&capture->reusable(boundary,profile,now))){
    writer.announceDisplayCapture(boundary,profile);
    const auto*frame=capture->capture(boundary,profile,requests,readLocal,[]{return GetTickCount();},current);
    published=frame&&current()&&writer.observes(frame->key)&&
      writer.publish(*frame,[&]{return current()&&writer.observes(frame->key)&&writer.displayDemandMask();});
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
