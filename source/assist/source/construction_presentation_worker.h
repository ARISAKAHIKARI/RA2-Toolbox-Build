#pragma once
#include "../../shared/source/game_core_isolation_win.h"
#include "construction_presentation.h"
#include "../../shared/source/world_frame.h"
#include <atomic>
#include <mutex>

namespace assist { namespace construction {
// The game callback never waits for this worker and owns all Shared writes.
// A retired job can finish reading but cannot publish across the epoch.
class PresentationWorker {
 std::mutex exchange_;
 PresentationInput input_{};
 PresentationResult result_{};
 bool pending_=false,ready_=false;
 uint32_t ticket_=0,resultTicket_=0;
 std::atomic<uint32_t> generation_{1};
 std::atomic<bool> stopping_{false};
 HANDLE thread_=nullptr,event_=nullptr;
 HMODULE module_=nullptr;
 DWORD lastLaunch_=0;

 static bool readLocal(uint32_t address,void*out,size_t bytes){
  SIZE_T got=0;
  return worldframe::range(address,bytes)&&
   ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<LPCVOID>(uintptr_t(address)),out,bytes,&got)&&got==bytes;
 }
 static DWORD WINAPI run(void*opaque){
  coreisolation::applyRuntimeWorker();
  auto&self=*static_cast<PresentationWorker*>(opaque);
  SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
  while(WaitForSingleObject(self.event_,INFINITE)==WAIT_OBJECT_0){
   if(self.stopping_.load(std::memory_order_acquire))break;
   PresentationInput input;
   uint32_t ticket=0;
   {
    std::lock_guard<std::mutex> lock(self.exchange_);
    if(!self.pending_)continue;
    input=self.input_;ticket=self.ticket_;self.pending_=false;
   }
   const auto current=[&]{return !self.stopping_.load(std::memory_order_acquire)&&
     ticket==self.generation_.load(std::memory_order_acquire);};
   if(!current())continue;
   const auto began=GetTickCount();
   const auto read=[&](uint32_t at,void*out,size_t size){
    return current()&&DWORD(GetTickCount()-began)<=80&&readLocal(at,out,size);
   };
   auto result=sampleReservationPresentation(read,input,began);
   if(!result.match||!current())continue;
   std::lock_guard<std::mutex> lock(self.exchange_);
   if(current()){self.result_=result;self.resultTicket_=ticket;self.ready_=true;}
  }
  FreeLibraryAndExitThread(self.module_,0);
 }
 void reap(){
  if(thread_&&WaitForSingleObject(thread_,0)==WAIT_OBJECT_0){
   CloseHandle(thread_);CloseHandle(event_);thread_=event_=nullptr;module_=nullptr;
   pending_=ready_=false;
  }
 }
 bool launch(){
  reap();
  if(thread_)return !stopping_.load(std::memory_order_acquire);
  const auto now=GetTickCount();
  if(lastLaunch_&&DWORD(now-lastLaunch_)<1000)return false;
  lastLaunch_=now;
  if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&run),&module_))return false;
  event_=CreateEventW(nullptr,FALSE,FALSE,nullptr);
  if(event_){
   stopping_.store(false,std::memory_order_release);
   thread_=CreateThread(nullptr,0,run,this,0,nullptr);
   if(thread_)return true;
   CloseHandle(event_);event_=nullptr;
  }
  FreeLibrary(module_);module_=nullptr;return false;
 }
public:
 bool submit(const PresentationInput&input){
  if(!launch())return false;
  std::unique_lock<std::mutex> lock(exchange_,std::try_to_lock);
  if(!lock||pending_)return false;
  input_=input;ticket_=generation_.load(std::memory_order_acquire);pending_=true;
  lock.unlock();SetEvent(event_);return true;
 }
 bool take(PresentationResult&out){
  std::unique_lock<std::mutex> lock(exchange_,std::try_to_lock);
  if(!lock||!ready_)return false;
  ready_=false;
  if(resultTicket_!=generation_.load(std::memory_order_acquire))return false;
  out=result_;return true;
 }
 void invalidate(){generation_.fetch_add(1,std::memory_order_acq_rel);}
 bool stop(){
  stopping_.store(true,std::memory_order_release);invalidate();
  if(event_)SetEvent(event_);
  reap();return !thread_;
 }
};
}}
