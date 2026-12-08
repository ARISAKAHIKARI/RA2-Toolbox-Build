#pragma once
#include "../../shared/source/game_core_isolation_win.h"
#include <vector>
#include <string>

namespace coreisolation {
class HostLease {
 HANDLE thread_=nullptr,map_=nullptr;
 Wire* wire_=nullptr;
 DWORD_PTR originalHost_=0,appliedHost_=0;
 LONG reportedState_=Released;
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
  if(thread_){CloseHandle(thread_);thread_=nullptr;}
  if(appliedHost_&&appliedHost_!=originalHost_){
   DWORD_PTR current=0,system=0;
   if(!GetProcessAffinityMask(GetCurrentProcess(),&current,&system))ok=false;
   else if(current==appliedHost_&&!SetProcessAffinityMask(GetCurrentProcess(),originalHost_))ok=false;
  }
  originalHost_=appliedHost_=0;reportedState_=Released;pid_=tid_=reserved_=background_=0;
  return ok;
 }
 bool active()const{return wire_!=nullptr;}
 std::wstring attach(DWORD pid,DWORD tid){
  if(active()&&pid_==pid&&tid_==tid){
   const LONG state=InterlockedCompareExchange(&wire_->ready,0,0);
   if(state==reportedState_)return L"unchanged";
   reportedState_=state;
   if(state==Applied)return L"applied runtime-confirmed";
   if(state==Rejected||state==Released){const bool restored=reset();return L"runtime-retired host-restored="+std::to_wstring(restored);}
   return L"unchanged";
  }
  if(!reset())return L"restore-failed";
  if(!pid||!tid)return L"no-game-thread";
  if(!supported())return L"unsupported-topology";
  auto failure=[&](const wchar_t*why,DWORD code=0){
   const bool restored=reset();
   return std::wstring(why)+L" error="+std::to_wstring(code)+L" rollback="+std::to_wstring(restored);
  };
  thread_=OpenThread(THREAD_QUERY_INFORMATION|SYNCHRONIZE,FALSE,tid);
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
  wire_=static_cast<Wire*>(MapViewOfFile(map_,FILE_MAP_ALL_ACCESS,0,0,sizeof(Wire)));
  if(!wire_)return failure(L"lease-map-failed",GetLastError());
  InterlockedExchange(&wire_->ready,0);
  originalHost_=host;
  if((host&~best)!=host&&!SetProcessAffinityMask(GetCurrentProcess(),host&~best))
   return failure(L"host-avoidance-failed",GetLastError());
  appliedHost_=host&~best;
  pid_=pid;tid_=tid;reserved_=DWORD(best);background_=DWORD(game&~best);
  wire_->pid=pid;wire_->host=GetCurrentProcessId();wire_->gameTid=tid;wire_->background=background_;wire_->mainMask=uint32_t(main);
  MemoryBarrier();InterlockedExchange(&wire_->ready,Requested);reportedState_=Requested;
  return L"requested mainMask="+std::to_wstring(uint64_t(main))+L" reservedMask="+std::to_wstring(reserved_)+
   L" hostMask="+std::to_wstring(uint64_t(appliedHost_))+L" runtimeMask="+std::to_wstring(background_)+
   L" performanceClass="+std::to_wstring(efficiency);
 }
};
}
