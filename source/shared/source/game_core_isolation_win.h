#pragma once
#include <windows.h>
#include <cstdint>

namespace coreisolation {
// Host owns the lease; workers only read it once at their entry point.
// Single-group <=32 logical processors is intentional for the paired WOW64 DLL.
enum LeaseState:LONG { Released=0,Requested=1,Applied=2,Rejected=-1 };
struct Wire { volatile LONG ready; DWORD pid; DWORD host; DWORD gameTid; uint32_t background,mainMask; };
static_assert(sizeof(Wire)==24,"cross-bitness affinity lease");
inline void mappingName(wchar_t (&name)[64],DWORD pid){
 const wchar_t prefix[]=L"Local\\RA2ToolboxCoreIsolation2_";
 unsigned n=0;for(;prefix[n];++n)name[n]=prefix[n];
 wchar_t rev[10];unsigned count=0;do{rev[count++]=wchar_t(L'0'+pid%10);pid/=10;}while(pid);
 while(count)name[n++]=rev[--count];name[n]=0;
}
inline bool supported(){
 return GetActiveProcessorGroupCount()==1&&GetActiveProcessorCount(0)<=32;
}
// The game thread itself owns its affinity change. Before applying it, it
// retains both the exact controller process object and the recovery mapping.
// A dead Host can therefore never leave a pin with no recovery owner.
class RuntimeLease {
 HANDLE mapping_=nullptr,owner_=nullptr,thread_=nullptr;
 Wire* wire_=nullptr;
 DWORD_PTR original_=0,applied_=0;
 DWORD tid_=0,lastProbe_=0;
 void close(){
  if(wire_)UnmapViewOfFile(wire_);if(mapping_)CloseHandle(mapping_);if(owner_)CloseHandle(owner_);if(thread_)CloseHandle(thread_);
  mapping_=owner_=thread_=nullptr;wire_=nullptr;original_=applied_=0;tid_=0;
 }
 bool restore(){
  if(!applied_)return true;
  if(!thread_)return false;
  const DWORD alive=WaitForSingleObject(thread_,0);
  if(alive==WAIT_OBJECT_0){applied_=original_=0;return true;}
  if(alive!=WAIT_TIMEOUT)return false;
  GROUP_AFFINITY current{};
  if(!GetThreadGroupAffinity(thread_,&current))return false;
  // Another program changed the affinity: do not overwrite its decision.
  if(current.Group==0&&current.Mask==applied_){
   DWORD_PTR process=0,system=0;
   if(!GetProcessAffinityMask(GetCurrentProcess(),&process,&system))return false;
   const DWORD_PTR eligible=original_&process;
   if(!eligible||!SetThreadAffinityMask(thread_,eligible))return false;
  }
  applied_=original_=0;return true;
 }
public:
 // Called only by the existing pinned Runtime watchdog, or on a new
 // controller connection before any worker is dispatched. No blocking wait.
 void maintain(DWORD controllerId,HANDLE controller,bool force=false){
  if(wire_){
   const LONG state=InterlockedCompareExchange(&wire_->ready,0,0);
   if(state==Applied&&tid_==GetCurrentThreadId()&&WaitForSingleObject(owner_,0)==WAIT_TIMEOUT)return;
   if(!restore())return; // retain recovery ownership and retry next watchdog
   InterlockedCompareExchange(&wire_->ready,Released,Applied);
   close();
  }
  if(!controllerId||!controller||WaitForSingleObject(controller,0)!=WAIT_TIMEOUT)return;
  const DWORD now=GetTickCount();
  if(!force&&lastProbe_&&DWORD(now-lastProbe_)<1000)return;lastProbe_=now;
  if(!supported())return;
  const DWORD pid=GetCurrentProcessId(),tid=GetCurrentThreadId();
  wchar_t name[64];mappingName(name,pid);
  mapping_=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);if(!mapping_)return;
  wire_=static_cast<Wire*>(MapViewOfFile(mapping_,FILE_MAP_ALL_ACCESS,0,0,sizeof(Wire)));
  if(!wire_||InterlockedCompareExchange(&wire_->ready,0,0)!=Requested||
     wire_->pid!=pid||wire_->host!=controllerId||wire_->gameTid!=tid){close();return;}
  if(!DuplicateHandle(GetCurrentProcess(),controller,GetCurrentProcess(),&owner_,0,FALSE,DUPLICATE_SAME_ACCESS)){
   InterlockedCompareExchange(&wire_->ready,Rejected,Requested);close();return;
  }
  const DWORD_PTR mask=wire_->mainMask;DWORD_PTR process=0,system=0;GROUP_AFFINITY current{};
  if(!mask||(mask&(mask-1))||!GetProcessAffinityMask(GetCurrentProcess(),&process,&system)||
     !GetThreadGroupAffinity(GetCurrentThread(),&current)||current.Group!=0||
     !(mask&process&current.Mask)||WaitForSingleObject(owner_,0)!=WAIT_TIMEOUT){
   InterlockedCompareExchange(&wire_->ready,Rejected,Requested);close();return;
  }
  // Retain a real thread object, not just its recyclable numeric ID.
  if(!DuplicateHandle(GetCurrentProcess(),GetCurrentThread(),GetCurrentProcess(),&thread_,0,FALSE,DUPLICATE_SAME_ACCESS)){
   InterlockedCompareExchange(&wire_->ready,Rejected,Requested);close();return;
  }
  tid_=tid;original_=SetThreadAffinityMask(thread_,mask);
  if(!original_){InterlockedCompareExchange(&wire_->ready,Rejected,Requested);close();return;}
  applied_=mask;
  // Cancellation racing the pin is repaired immediately, or on the next
  // watchdog if the OS temporarily refuses restoration.
  if(InterlockedCompareExchange(&wire_->ready,Applied,Requested)!=Requested||
     WaitForSingleObject(owner_,0)!=WAIT_TIMEOUT){
   if(restore()){InterlockedCompareExchange(&wire_->ready,Released,Applied);close();}
  }
 }
};
// Called by toolbox-owned Runtime workers, never by the game thread.
inline bool applyRuntimeWorker(){
 if(!supported())return false;
 const DWORD pid=GetCurrentProcessId();wchar_t name[64];mappingName(name,pid);
 HANDLE map=OpenFileMappingW(FILE_MAP_READ,FALSE,name);if(!map)return false;
 const auto*w=static_cast<const Wire*>(MapViewOfFile(map,FILE_MAP_READ,0,0,sizeof(Wire)));
 uint32_t mask=0;DWORD host=0,tid=0;
 if(w&&(w->ready==Requested||w->ready==Applied)){MemoryBarrier();if(w->pid==pid){mask=w->background;host=w->host;tid=w->gameTid;}}
 if(w)UnmapViewOfFile(w);CloseHandle(map);
 if(!mask||!host||!tid||tid==GetCurrentThreadId())return false;
 HANDLE owner=OpenProcess(SYNCHRONIZE,FALSE,host);if(!owner)return false;
 const bool alive=WaitForSingleObject(owner,0)==WAIT_TIMEOUT;CloseHandle(owner);
 DWORD_PTR process=0,system=0;GROUP_AFFINITY original{};
 // Never broaden an existing per-thread restriction imposed by the platform.
 if(!alive||!GetProcessAffinityMask(GetCurrentProcess(),&process,&system)||
    !GetThreadGroupAffinity(GetCurrentThread(),&original)||original.Group!=0)return false;
 const DWORD_PTR eligible=DWORD_PTR(mask)&process&original.Mask;
 return eligible&&(eligible==original.Mask||SetThreadAffinityMask(GetCurrentThread(),eligible)!=0);
}
}
