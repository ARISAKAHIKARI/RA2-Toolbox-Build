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
class DisplayWorker {
 std::atomic<uint32_t> owner_{0},epoch_{1};
 std::atomic<bool> stopping_{false};
 HANDLE thread_=nullptr,event_=nullptr;HMODULE module_=nullptr;
 uint32_t launchAt_=0;bool launchTried_=false;
 static bool readLocal(uint32_t address,void*out,size_t bytes){
  if(!out||!range(address,bytes))return false;
  SIZE_T received=0;
  return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<LPCVOID>(uintptr_t(address)),out,bytes,&received)&&received==bytes;
 }
 static DWORD WINAPI run(void*opaque){
  auto*self=static_cast<DisplayWorker*>(opaque);
  SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
  {
   Server writer(Server::Role::DisplayPublicationOnly);
   std::unique_ptr<DisplayCapture> capture;std::vector<uint32_t>requests;
   Server::DisplayRequestCursor requestCursor;
   uint32_t idleAt=GetTickCount(),lastOwner=0,lastEpoch=0;
   bool published=false;
   // Start at 40 Hz at most, with work duration naturally reducing the
   // rate. This clock does not follow monitor FPS or native command wakes.
   DWORD waitMs=100;
   for(;;){
    if(self->stopping_.load(std::memory_order_acquire))break;
    if(WaitForSingleObject(self->event_,waitMs)==WAIT_FAILED)break;
    if(self->stopping_.load(std::memory_order_acquire))break;
    const uint32_t owner=self->owner_.load(std::memory_order_acquire);
    const uint32_t epoch=self->epoch_.load(std::memory_order_acquire);
    const uint32_t now=GetTickCount();
    if(owner!=lastOwner||epoch!=lastEpoch){writer.disconnect();requests.clear();requestCursor.valid=false;published=false;lastOwner=owner;lastEpoch=epoch;}
    const auto current=[&]{return !self->stopping_.load(std::memory_order_acquire)&&
       owner==self->owner_.load(std::memory_order_acquire)&&epoch==self->epoch_.load(std::memory_order_acquire);};
    Key boundary{};
    const uint32_t profile=owner&&writer.wanted(owner,now)?writer.displayDemandMask():0;
    if(!profile||!writer.observedBoundary(boundary,now)||!current()){
     waitMs=100;
     if(capture&&uint32_t(now-idleAt)>1000){writer.disconnect();capture.reset();requests.clear();requestCursor.valid=false;published=false;}
     continue;
    }
    idleAt=now;waitMs=25;
    if(!capture)capture=std::make_unique<DisplayCapture>();
    const bool hadRequests=requestCursor.valid;
    const LONG priorRequests=requestCursor.seq;
    writer.readDisplayRequests(boundary,requests,&requestCursor);
    const bool sameRequests=hadRequests==requestCursor.valid&&(!hadRequests||priorRequests==requestCursor.seq);
    if(published&&sameRequests&&capture->reusable(boundary,profile,now))continue;
    writer.announceDisplayCapture(boundary,profile);
    const auto*frame=capture->capture(boundary,profile,requests,readLocal,[]{return GetTickCount();},current);
    published=frame&&current()&&writer.observes(frame->key)&&
       uint32_t(GetTickCount()-frame->key.tick)<=150&&
       writer.publish(*frame,[&]{return current()&&writer.observes(frame->key)&&writer.displayDemandMask();});
    // On failure release Host immediately; on success the bounded lease
    // bridges the race between Host acquisition and the slot publication.
    if(!published){writer.clearDisplayCapture();waitMs=50;}
   }
   writer.disconnect();
  }
  const HMODULE module=self->module_;
  FreeLibraryAndExitThread(module,0);return 0;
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
