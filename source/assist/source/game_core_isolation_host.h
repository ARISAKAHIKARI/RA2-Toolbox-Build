#pragma once
#include "../../shared/source/game_core_isolation_win.h"
#include <vector>
#include <string>

namespace coreisolation {
class HostLease {
 HANDLE thread_=nullptr,map_=nullptr;
 Wire* wire_=nullptr;
 DWORD_PTR originalGame_=0,appliedGame_=0,originalHost_=0,appliedHost_=0;
 DWORD pid_=0,tid_=0;
 DWORD reserved_=0,background_=0;
public:
 HostLease()=default;
 HostLease(const HostLease&)=delete;
 HostLease&operator=(const HostLease&)=delete;
 ~HostLease(){reset();}
 // Only restore masks we still own. Never override a later external change.
 bool reset(){
  bool ok=true;
  if(wire_){InterlockedExchange(&wire_->ready,0);UnmapViewOfFile(wire_);wire_=nullptr;}
  if(map_){CloseHandle(map_);map_=nullptr;}
  if(thread_){
   if(appliedGame_&&WaitForSingleObject(thread_,0)==WAIT_TIMEOUT){
    GROUP_AFFINITY current{};
    if(!GetThreadGroupAffinity(thread_,&current))ok=false;
    else if(current.Group==0&&current.Mask==appliedGame_&&
       !SetThreadAffinityMask(thread_,originalGame_))ok=false;
   }
   CloseHandle(thread_);thread_=nullptr;
  }
  if(appliedHost_&&appliedHost_!=originalHost_){
   DWORD_PTR current=0,system=0;
   if(!GetProcessAffinityMask(GetCurrentProcess(),&current,&system))ok=false;
   else if(current==appliedHost_&&!SetProcessAffinityMask(GetCurrentProcess(),originalHost_))ok=false;
  }
  originalGame_=appliedGame_=originalHost_=appliedHost_=0;pid_=tid_=reserved_=background_=0;
  return ok;
 }
 bool active()const{return wire_!=nullptr;}
 std::wstring attach(DWORD pid,DWORD tid){
  if(active()&&pid_==pid&&tid_==tid)return L"unchanged";
  if(!reset())return L"restore-failed";
  if(!pid||!tid)return L"no-game-thread";
  if(!supported())return L"unsupported-topology";
  auto failure=[&](const wchar_t*why,DWORD code=0){
   const bool restored=reset();
   return std::wstring(why)+L" error="+std::to_wstring(code)+L" rollback="+std::to_wstring(restored);
  };
  thread_=OpenThread(THREAD_QUERY_INFORMATION|THREAD_SET_INFORMATION|SYNCHRONIZE,FALSE,tid);
  if(!thread_)return failure(L"open-thread-failed",GetLastError());
  if(GetProcessIdOfThread(thread_)!=pid||WaitForSingleObject(thread_,0)!=WAIT_TIMEOUT)
   return failure(L"thread-identity-mismatch");
  HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
  if(!process)return failure(L"open-process-failed",GetLastError());
  DWORD_PTR game=0,system=0,host=0,hostSystem=0;
  const bool masks=GetProcessAffinityMask(process,&game,&system)!=FALSE;
  CloseHandle(process);
  GROUP_AFFINITY gameThread{};
  if(!masks||!GetProcessAffinityMask(GetCurrentProcess(),&host,&hostSystem)||
     !GetThreadGroupAffinity(thread_,&gameThread)||gameThread.Group!=0)
   return failure(L"affinity-query-failed",GetLastError());
  DWORD bytes=0;GetLogicalProcessorInformationEx(RelationProcessorCore,nullptr,&bytes);
  if(!bytes||bytes>1024*1024)return failure(L"topology-size-invalid");
  std::vector<unsigned char> data(bytes);
  if(!GetLogicalProcessorInformationEx(RelationProcessorCore,
     reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(data.data()),&bytes))
   return failure(L"topology-query-failed",GetLastError());
  DWORD_PTR best=0,main=0;unsigned efficiency=0;
  for(DWORD off=0;off<bytes;){
   const auto*info=reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(data.data()+off);
   if(bytes-off<sizeof(DWORD)*2||info->Size<sizeof(DWORD)*2||info->Size>bytes-off)
    return failure(L"topology-entry-invalid");
   if(info->Relationship==RelationProcessorCore&&info->Processor.GroupCount==1&&info->Processor.GroupMask[0].Group==0){
    const DWORD_PTR core=info->Processor.GroupMask[0].Mask;
    const DWORD_PTR eligible=core&game&gameThread.Mask;
    if(eligible&&(game&~core)&&(host&~core)){
     const unsigned rank=info->Processor.EfficiencyClass;
     // Prefer the highest performance class; avoid CPU 0 on a tie if possible.
     if(!best||rank>efficiency||(rank==efficiency&&(best&1)&&!(core&1))){
      best=core;main=eligible&(~eligible+1);efficiency=rank;
     }
    }
   }
   off+=info->Size;
  }
  if(!best||!main)return failure(L"no-safe-spare-core");
  wchar_t name[64];mappingName(name,pid);
  map_=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Wire),name);
  if(!map_)return failure(L"lease-create-failed",GetLastError());
  if(GetLastError()==ERROR_ALREADY_EXISTS)return failure(L"lease-already-owned");
  wire_=static_cast<Wire*>(MapViewOfFile(map_,FILE_MAP_WRITE,0,0,sizeof(Wire)));
  if(!wire_)return failure(L"lease-map-failed",GetLastError());
  InterlockedExchange(&wire_->ready,0);
  originalHost_=host;
  const DWORD_PTR previous=SetThreadAffinityMask(thread_,main);
  if(!previous)return failure(L"game-pin-failed",GetLastError());
  originalGame_=previous;appliedGame_=main;
  if((host&~best)!=host&&!SetProcessAffinityMask(GetCurrentProcess(),host&~best))
   return failure(L"host-avoidance-failed",GetLastError());
  appliedHost_=host&~best;
  pid_=pid;tid_=tid;reserved_=DWORD(best);background_=DWORD(game&~best);
  wire_->pid=pid;wire_->host=GetCurrentProcessId();wire_->gameTid=tid;wire_->background=background_;
  MemoryBarrier();InterlockedExchange(&wire_->ready,1);
  return L"applied mainMask="+std::to_wstring(uint64_t(main))+L" reservedMask="+std::to_wstring(reserved_)+
   L" hostMask="+std::to_wstring(uint64_t(appliedHost_))+L" runtimeMask="+std::to_wstring(background_)+
   L" performanceClass="+std::to_wstring(efficiency);
 }
};
}
