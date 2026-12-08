#pragma once
#include "game_core_isolation_win.h"
#include "world_frame_publication.h"
#include "world_frame_catalogue.h"
#include "world_frame_recovery.h"
#include "world_frame_transport.h"
#include "world_frame_display_worker_win.h"
#include <windows.h>

namespace worldframe {
struct RequestedSpan;
// Persistent, independent writer. Thread/data/mapping ownership never enters
// the game-entry lock; the game thread only exchanges bounded buffer leases.
template<class Writer=Server>class AsyncPublisher {
 PublicationPool pool_;
 RecoveryMailbox recovery_;
 CatalogueMailbox catalogue_;
 DisplayWorker<> display_;
 DisplayWorker<false,true> tactical_;
 DisplayWorker<true> viewport_;
 HANDLE thread_=nullptr,event_=nullptr;HMODULE module_=nullptr;
 std::atomic<bool>stopping_{false};
 std::atomic<uint32_t>attemptSerial_{0},attemptEpoch_{0},attemptAt_{0};
 uint32_t launchAt_=0;bool launchTried_=false;
 static bool readLocal(uint32_t at,void*out,size_t n){
  if(!range(at,n))return false;
  SIZE_T received=0;
  return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<LPCVOID>(uintptr_t(at)),out,n,&received)&&received==n;
 }
 static DWORD WINAPI run(void*opaque){
  coreisolation::applyRuntimeWorker();
  auto*self=static_cast<AsyncPublisher*>(opaque);
  {
   Writer writer(Server::Role::PublicationOnly);
   while(!self->stopping_.load(std::memory_order_acquire)){
    const DWORD wait=WaitForSingleObject(self->event_,100);if(wait==WAIT_FAILED)break;
    Publication job;
    while(!self->stopping_.load(std::memory_order_acquire)&&self->pool_.take(job)){
     const auto current=[&]{return !self->stopping_.load(std::memory_order_acquire)&&self->pool_.current(job)&&writer.observes(job.key);};
     if(self->pool_.current(job)&&writer.wanted(job.key.owner,GetTickCount()))writer.publish(job,current);
     self->attemptAt_.store(GetTickCount(),std::memory_order_relaxed);self->attemptEpoch_.store(job.epoch,std::memory_order_relaxed);self->attemptSerial_.store(job.key.serial,std::memory_order_release);
     self->pool_.finish(job);
    }
    // Bounded recovery probes only identify missing spans. Their returned bytes
     // are hints; Runtime re-reads them on the game thread before use.
    RecoveryJob recoveryJob{};
    if(self->recovery_.take(recoveryJob)){
     auto result=RecoveryMailbox::probe(recoveryJob,readLocal);
     self->recovery_.finish(result);
    }
    if(!self->stopping_.load(std::memory_order_acquire))
     self->catalogue_.work(readLocal,[]{return GetTickCount();});
   }
   writer.disconnect();
  }
  // The DLL reference protects this code even after Host removes its hook.
  const HMODULE module=self->module_;
  FreeLibraryAndExitThread(module,0);return 0;
 }
 void reap(){
  if(thread_&&WaitForSingleObject(thread_,0)==WAIT_OBJECT_0){
   CloseHandle(thread_);CloseHandle(event_);thread_=event_=nullptr;module_=nullptr;pool_.invalidate();
   attemptSerial_.store(0,std::memory_order_relaxed);
   recovery_.invalidate();
   catalogue_.invalidate();
   launchTried_=false;
  }
 }
 bool launch(){
  if(thread_){
   if(WaitForSingleObject(thread_,0)!=WAIT_OBJECT_0)return !stopping_.load(std::memory_order_acquire);
   CloseHandle(thread_);CloseHandle(event_);thread_=event_=nullptr;module_=nullptr;pool_.invalidate();
  }
  const uint32_t now=GetTickCount();if(launchTried_&&uint32_t(now-launchAt_)<1000)return false;launchTried_=true;launchAt_=now;
  HMODULE pin=nullptr;if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&run),&pin))return false;
  HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(!event){FreeLibrary(pin);return false;}
  module_=pin;event_=event;stopping_.store(false,std::memory_order_release);
  thread_=CreateThread(nullptr,0,run,this,0,nullptr);
  if(!thread_){CloseHandle(event_);event_=nullptr;module_=nullptr;FreeLibrary(pin);return false;}
  return true;
 }
public:
 // Module-static lifetime. The worker's module reference reaches this
 // destructor only after its body released all leases and mapping handles.
 ~AsyncPublisher(){if(thread_)CloseHandle(thread_);if(event_)CloseHandle(event_);}
 AsyncPublisher()=default;AsyncPublisher(const AsyncPublisher&)=delete;AsyncPublisher&operator=(const AsyncPublisher&)=delete;
 bool begin(Snapshot&frame){return pool_.begin(frame);}
 void requestDisplay(uint32_t owner){display_.request(owner);tactical_.request(owner);viewport_.request(owner);}
 void invalidate(){display_.invalidate();tactical_.invalidate();viewport_.invalidate();pool_.invalidate();
  recovery_.invalidate();
  catalogue_.invalidate();
  if(event_)SetEvent(event_);}
 void invalidateCatalogue(){catalogue_.invalidate();}
 bool requestCatalogue(const Key&key){
  reap();
  if(!launch()||!catalogue_.request(key))return false;
  SetEvent(event_);return true;
 }
 bool takeCatalogue(const Key&key,Snapshot&catalogue,CatalogueRows* rows=nullptr){return catalogue_.take(key,catalogue,rows);}
 // Targeted recovery is limited to missing-page hints. It never supplies
  // command observations; the game-thread CaptureGraph must re-read the data.
 bool requestRecovery(const Key&key,const RequestedSpan*fields,size_t count){
  if(stopping_.load(std::memory_order_acquire))return false;
  reap();
  if(!recovery_.submit(key,fields,count))return false;
  if(!launch())return false;
  SetEvent(event_);return true;
 }
 size_t recovered(const Key&key,RequestedSpan*out,size_t limit){
  return recovery_.ready(key,out,limit);
 }
 bool publish(const Snapshot&frame,Server&control){
  reap();
  // Local automatic consumers may need a sample without any Host subscriber.
  // Keep their capture buffer local and do not launch/wake a transport worker.
  // A stale descriptor/subscription is not a live consumer. In particular,
  // never start the publisher merely because an old mapping still exists.
  if(!control.wanted(frame.key.owner,GetTickCount())||!control.observes(frame.key))return false;
  const uint32_t epoch=pool_.epoch();
  // A prior success is not sufficient: heartbeat expiry/retirement can remove
  // the advertised descriptor while this immutable game frame stays paused.
  // A descriptor can outlive a failed/exited worker's DataView handles.
  // After reap/stop, do not trust it as proof that the backing data is still
  // reachable. Restart a worker and let its own Server verify/rebuild the map.
  if(thread_&&control.published(frame))return true;
  if(attemptSerial_.load(std::memory_order_acquire)==frame.key.serial&&attemptEpoch_.load(std::memory_order_relaxed)==epoch&&uint32_t(GetTickCount()-attemptAt_.load(std::memory_order_relaxed))<16)return false;
  // A pinned view is already pending or in flight. Waking its worker
  // repeatedly on the same logic frame does not publish another byte.
  bool queued=false;
  if(!launch()||!pool_.submit(frame,&queued))return false;
  if(queued)SetEvent(event_);
  return true;
 }
 // Poll only. Ordinary Runtime detach cannot acknowledge stop or unload while
 // the worker still uses a source lease or executes module code. No join here.
 bool stop(){
  const bool displayStopped=display_.stop();
  const bool tacticalStopped=tactical_.stop();
  const bool viewportStopped=viewport_.stop();
  stopping_.store(true,std::memory_order_release);pool_.invalidate();
  recovery_.invalidate();
  catalogue_.invalidate();
  if(event_)SetEvent(event_);
  if(!thread_)return displayStopped&&tacticalStopped&&viewportStopped;if(WaitForSingleObject(thread_,0)!=WAIT_OBJECT_0)return false;
  CloseHandle(thread_);CloseHandle(event_);thread_=event_=nullptr;module_=nullptr;launchTried_=false;return displayStopped&&tacticalStopped&&viewportStopped;
 }
};
}
