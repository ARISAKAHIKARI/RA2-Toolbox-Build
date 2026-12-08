#pragma once
#include <windows.h>
#include <cstdint>

namespace coreisolation {
// Host owns the lease; workers only read it once at their entry point.
// Single-group <=32 logical processors is intentional for the paired WOW64 DLL.
struct Wire { volatile LONG ready; DWORD pid; DWORD host; DWORD gameTid; uint32_t background; };
inline void mappingName(wchar_t (&name)[64],DWORD pid){
 const wchar_t prefix[]=L"Local\\RA2ToolboxCoreIsolation1_";
 unsigned n=0;for(;prefix[n];++n)name[n]=prefix[n];
 wchar_t rev[10];unsigned count=0;do{rev[count++]=wchar_t(L'0'+pid%10);pid/=10;}while(pid);
 while(count)name[n++]=rev[--count];name[n]=0;
}
inline bool supported(){
 return GetActiveProcessorGroupCount()==1&&GetActiveProcessorCount(0)<=32;
}
// Called by toolbox-owned Runtime workers, never by the game thread.
inline bool applyRuntimeWorker(){
 if(!supported())return false;
 const DWORD pid=GetCurrentProcessId();wchar_t name[64];mappingName(name,pid);
 HANDLE map=OpenFileMappingW(FILE_MAP_READ,FALSE,name);if(!map)return false;
 const auto*w=static_cast<const Wire*>(MapViewOfFile(map,FILE_MAP_READ,0,0,sizeof(Wire)));
 uint32_t mask=0;DWORD host=0,tid=0;
 if(w&&w->ready==1){MemoryBarrier();if(w->pid==pid){mask=w->background;host=w->host;tid=w->gameTid;}}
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
