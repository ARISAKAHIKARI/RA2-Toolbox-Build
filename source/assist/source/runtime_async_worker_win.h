#pragma once
#include "runtime_async_scheduler.h"
#include <windows.h>

namespace assist { namespace runtimeasync {
// GameRuntime DLL adapter. No std::thread destructor, exceptions, joining,
// or wait-for-work on the game thread. No instance is created by this header.
// The future owner must poll stop() before retiring module-static lanes.
template<size_t Capacity=8>class Worker {
 Scheduler<Capacity> scheduler_;
 HANDLE thread_=nullptr,event_=nullptr;
 HMODULE module_=nullptr;
 static DWORD WINAPI run(void* opaque){
  auto& self=*static_cast<Worker*>(opaque);
  SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
  while(!self.scheduler_.stopping()){
   if(WaitForSingleObject(self.event_,INFINITE)!=WAIT_OBJECT_0)break;
   while(self.scheduler_.runOne()){}
  }
  const HMODULE module=self.module_;
  FreeLibraryAndExitThread(module,0);return 0;
 }
 bool launch()noexcept{
  if(scheduler_.stopping())return false;
  if(thread_)return WaitForSingleObject(thread_,0)==WAIT_TIMEOUT;
  HMODULE pin=nullptr;
  if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&run),&pin))return false;
  HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
  if(!event){FreeLibrary(pin);return false;}
  module_=pin;event_=event;
  thread_=CreateThread(nullptr,0,&run,this,0,nullptr);
  if(thread_)return true;
  CloseHandle(event_);event_=nullptr;module_=nullptr;FreeLibrary(pin);return false;
 }
public:
 Worker()=default;Worker(const Worker&)=delete;Worker&operator=(const Worker&)=delete;
 bool attach(LaneBase& lane)noexcept{return !thread_&&scheduler_.attach(lane);}
 template<class I,class O>Begin begin(Lane<I,O>& lane,const Key&key,I*& input)noexcept{
  return scheduler_.begin(lane,key,input);
 }
 bool abandon(LaneBase& lane)noexcept{return scheduler_.abandon(lane);}
 bool submit(LaneBase& lane)noexcept{
  if(!launch()){scheduler_.abandon(lane);return false;}
  if(!scheduler_.submit(lane))return false;
  SetEvent(event_);return true;
 }
 template<class I,class O>Result poll(Lane<I,O>& lane,const O*& out,Key*key=nullptr)const noexcept{
  return scheduler_.poll(lane,out,key);
 }
 bool release(LaneBase&lane,bool accepted=false)noexcept{return scheduler_.release(lane,accepted);}
 void invalidate()noexcept{scheduler_.invalidate();if(event_)SetEvent(event_);}
 bool started()const noexcept{return thread_!=nullptr;}
 bool stop()noexcept{
  scheduler_.requestStop();if(event_)SetEvent(event_);
  if(thread_){
   if(WaitForSingleObject(thread_,0)!=WAIT_OBJECT_0)return false;
   CloseHandle(thread_);CloseHandle(event_);thread_=event_=nullptr;module_=nullptr;
  }
  scheduler_.retireStopped();return true;
 }
 bool resume()noexcept{
  if(thread_||!scheduler_.stopping())return false;
  scheduler_.resumeStopped();return true;
 }
};
}}
