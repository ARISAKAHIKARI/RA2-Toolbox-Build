#include "../../shared/source/runtime_fault.h"
#include "exception_policy.h"
extern "C" __declspec(dllimport) unsigned long __stdcall GetLastError();
extern "C" __declspec(dllimport) void __stdcall SetLastError(unsigned long);
extern "C" void* _exception_info();
extern "C" unsigned long _exception_code();
using ExceptionRecord32=assistguard::Record;
using ExceptionPointers32=assistguard::Pointers;
static_assert(sizeof(void*)==4&&sizeof(ExceptionRecord32)==80,"Windows x86 SEH ABI");
// Cleanup is owned by the caller. A resumed exception keeps this scope live;
// the callback runs on normal return or when an outer handler unwinds it.
extern "C" void RuntimeScopedCall(void* context,void(__cdecl*body)(void*),void(__cdecl*cleanup)(void*)){
 __try {body(context);}
 __finally {cleanup(context);}
}
extern "C" int AssistExceptionFilter(void* raw,unsigned boundary){
 const auto* pointers=(const ExceptionPointers32*)raw;const auto* record=pointers?pointers->record:nullptr;
 if(!record)return 0;
 const auto action=assistguard::disposition(boundary,record->code,record->flags);
 if(action==assistguard::Disposition::Search)return 0;
 const bool access=assistguard::accessFault(record->code)&&record->count>=2;
 AssistReportException(boundary,record->code,(unsigned)record->address,access?record->info[0]:~0u,access?record->info[1]:0);
 return action==assistguard::Disposition::ReportHandle?1:0;
}
// A live identity read must not turn an expired object pointer into a Runtime
// fault. Read on every call, without a cached success or process-memory syscall.
extern "C" unsigned AssistReadObjectIdentity(unsigned);
extern "C" int GuardedReadObjectIdentity(unsigned object,unsigned* id){
 if(!id||object<0x10000u||object>=0x80000000u-0x14u)return 0;
 const unsigned long saved=GetLastError();int result=0;
 __try {__try {*id=AssistReadObjectIdentity(object);result=1;}
  __except(assistguard::noReportAccess(_exception_info())){result=0;}}
 __finally {SetLastError(saved);}return result;
}
// A bounded, checked local field read. Do not expose partially copied fields
// to a caller on source failure; leave native exception policy unchanged.
extern "C" void AssistCopyNativeFields(unsigned,void*,unsigned);
extern "C" int GuardedReadNativeFields(unsigned address,void*out,unsigned bytes){
 if(!out||!bytes||bytes>64||address<0x10000u||address>=0x80000000u-bytes)return 0;
 const unsigned long saved=GetLastError();int result=0;unsigned char scratch[64];
 __try {__try {
  AssistCopyNativeFields(address,scratch,bytes);
  for(unsigned i=0;i<bytes;++i)static_cast<unsigned char*>(out)[i]=scratch[i];
  result=1;
 }__except(assistguard::noReportAccess(_exception_info())){result=0;}}
 __finally {SetLastError(saved);}return result;
}
// A failed native legality query rejects this batch before submission. SEH
// bounds faults, not side effects of platform/MOD overrides. UI marks this risk.
extern "C" void AssistInvalidateNativeRosterObservation();
extern "C" int GuardedEnterAction(unsigned address,unsigned source,unsigned target,unsigned* action){
 AssistInvalidateNativeRosterObservation();
 __try {*action=((unsigned(__thiscall*)(void*,void*,bool))address)((void*)source,(void*)target,true);return 1;}
 __except(_exception_code()==0xc0000005u?AssistExceptionFilter(_exception_info(),9):0){return 0;}
}
// ObjectClass virtual MouseOverCell (+70) / MouseOverObject (+74).
// Unlike the entry query, keep native force-attack / force-move modifiers.
extern "C" int GuardedWaypointAction(unsigned address,unsigned source,unsigned target,int x,int y,unsigned* action){
 AssistInvalidateNativeRosterObservation();
 struct Cell {short x,y;} cell{short(x),short(y)};
 __try {
  if(target)*action=((unsigned(__thiscall*)(void*,void*,bool))address)((void*)source,(void*)target,false);
  else *action=((unsigned(__thiscall*)(void*,const Cell*,bool,bool))address)((void*)source,&cell,false,false);
  return 1;
 }
 __except(_exception_code()==0xc0000005u?AssistExceptionFilter(_exception_info(),9):0){return 0;}
}
// YRpp virtual SelectWeapon (+2E4), GetWeapon (+3F8), IsCloseEnough (+3A8).
// Explicit experimental compatibility path. Platform/MOD virtual-method side
// effects are not verified; default callers use the raw query wrapper instead.
extern "C" int GuardedCombatWeapon(unsigned source,unsigned target,unsigned* weapon,int* selected,int* close,int* airborne){
 AssistInvalidateNativeRosterObservation();
 __try {
  auto table=*(unsigned**)source;
  // Only buildings have a meaningful powered-defense gate here.
  if(*(unsigned*)source==0x7E3EBCu&&!((bool(__thiscall*)(void*))table[0x350/4])((void*)source))return 0;
  int slot=((int(__thiscall*)(void*,void*))table[0x2E4/4])((void*)source,(void*)target);
  if(slot<0||slot>=18)return 0;
  auto info=((unsigned*(__thiscall*)(void*,int))table[0x3F8/4])((void*)source,slot);
  if(!info||!*info)return 0;
  *close=((bool(__thiscall*)(void*,void*,int))table[0x3A8/4])((void*)source,(void*)target,slot);
  *airborne=((bool(__thiscall*)(void*))(*(unsigned**)target)[0x54/4])((void*)target);
  *selected=slot;*weapon=*info;return 1;
 }__except(_exception_code()==0xc0000005u?AssistExceptionFilter(_exception_info(),9):0 ){return -1;}
}
// Retail cell target coordinates: CellClass vt+58 = 486890.
 // The slot is verified at the caller; these boundaries never write a
 // mission/target or perform FireAt. Query side effects remain a reason
 // for keeping the feature unavailable until native validation is complete.
extern "C" int GuardedSonicMuzzle(unsigned source,int* xyz){
 struct Coord{int x,y,z;};
 if(!xyz||source<0x10000u)return 0;
 AssistInvalidateNativeRosterObservation();
 __try{
  const auto vt=*(unsigned**)source;
  if(vt[0xB0/4]!=0x6F3AD0u)return 0;
  Coord value{},base{};
  auto*ret=((Coord*(__thiscall*)(void*,Coord*,int,Coord))vt[0xB0/4])((void*)source,&value,0,base);
  if(ret!=&value)return 0;
  xyz[0]=value.x;xyz[1]=value.y;xyz[2]=value.z;return 1;
 }__except(_exception_code()==0xc0000005u?AssistExceptionFilter(_exception_info(),9):0){return 0;}
}
extern "C" int GuardedSonicCellCoords(unsigned cell,int* xyz){
 struct Coord{int x,y,z;};
 if(!xyz||cell<0x10000u)return 0;
 AssistInvalidateNativeRosterObservation();
 __try {
  const auto vt=*(unsigned**)cell;
  if(vt[0x58/4]!=0x486890u)return 0;
  Coord value{};auto*ret=((Coord*(__thiscall*)(void*,Coord*))vt[0x58/4])((void*)cell,&value);
  if(ret!=&value)return 0;
  xyz[0]=value.x;xyz[1]=value.y;xyz[2]=value.z;return 1;
 }__except(_exception_code()==0xc0000005u?AssistExceptionFilter(_exception_info(),9):0){return 0;}
}
extern "C" int GuardedSonicCellFireError(unsigned source,unsigned cell,int slot,int* code){
 if(!code||source<0x10000u||cell<0x10000u||slot!=0)return 0;
 AssistInvalidateNativeRosterObservation();
 __try {
  const auto vt=*(unsigned**)source;
  if(vt[0x3C0/4]!=0x740FD0u||(*(unsigned**)cell)[0x58/4]!=0x486890u)return 0;
  *code=((int(__thiscall*)(void*,void*,int,bool))vt[0x3C0/4])((void*)source,(void*)cell,slot,false);
  return 1;
 }__except(_exception_code()==0xc0000005u?AssistExceptionFilter(_exception_info(),9):0){return 0;}
}
extern "C" int GuardedObjectAir(unsigned object,int* airborne){
 AssistInvalidateNativeRosterObservation();
 __try {*airborne=((bool(__thiscall*)(void*))(*(unsigned**)object)[0x54/4])((void*)object);return 1;}
 __except(_exception_code()==0xc0000005u?AssistExceptionFilter(_exception_info(),9):0){return 0;}
}
extern "C" unsigned BeginAssistCapture();
extern "C" void EndAssistCapture(unsigned);
extern "C" int __cdecl AssistRiskAction(unsigned,unsigned,unsigned);
extern "C" int __cdecl GuardedRiskAction(unsigned op,unsigned object,unsigned house){
 const unsigned long savedError=GetLastError();
 unsigned token=BeginAssistCapture();if(!token){SetLastError(savedError);return 0;}
 int result=0;
 __try {
  __try {result=AssistRiskAction(op,object,house);}
  __except(AssistExceptionFilter(_exception_info(),11)){}
 }__finally {EndAssistCapture(token);SetLastError(savedError);}
 return result;
}
// Compile this tiny boundary with the MSVC x86 ABI. MinGW x86's DWARF
// exception mode cannot emit Windows SEH funclets reliably.
// Report native dispatcher faults without claiming ownership or disabling
// Hooks. The caller/OS retains exception dispatch and unwind decisions.
extern "C" void AssistTick();
extern "C" void GuardedAssistTick() {
    __try { AssistTick(); }
    __except(AssistExceptionFilter(_exception_info(),1)) {}
}


extern "C" int AssistFilterMessage(void*);
extern "C" int GuardedAssistFilter(void* message){
 __try{return AssistFilterMessage(message);}
 __except(AssistExceptionFilter(_exception_info(),10)){return 0;}
}


extern "C" int GuardedViewResize(unsigned enableZoom,int width,int height){
 __try {((void(__cdecl*)())enableZoom)();return ((bool(__fastcall*)(int,int))0x560BF0)(width,height)?1:0;}
 __except(AssistExceptionFilter(_exception_info(),12)){return -1;}
}


// Native sender callback: the outer wrapper owns one capture lease across all
// original packing/timing/transport calls; cleanup runs before releasing it.
extern "C" int __cdecl AssistNetworkSend(unsigned,unsigned,int,int,int);
extern "C" void __cdecl AssistNetworkSenderAbort();
extern "C" int __cdecl GuardedNetworkSend(unsigned transport,unsigned buffer,int capacity,int delay,int serial){
 const unsigned long savedError=GetLastError();
 unsigned token=BeginAssistCapture();if(!token){SetLastError(savedError);return 0;}
 int result=0;
 __try {
  __try {result=AssistNetworkSend(transport,buffer,capacity,delay,serial);}
  __except(AssistExceptionFilter(_exception_info(),13)){AssistNetworkSenderAbort();}
 }__finally {EndAssistCapture(token);SetLastError(savedError);}
 return result;
}

// A failed local text query retains the original tooltip and other services.
extern "C" unsigned AssistBuildTimeTooltip(unsigned,unsigned);
extern "C" void AssistBuildTimeTooltipFailed();
extern "C" unsigned GuardedBuildTimeTooltip(unsigned id,unsigned original){
 const unsigned long savedError=GetLastError();
 unsigned token=BeginAssistCapture();if(!token){SetLastError(savedError);return original;}
 unsigned result=original;
 __try {
  __try {result=AssistBuildTimeTooltip(id,original);}
  __except(AssistExceptionFilter(_exception_info(),17)){AssistBuildTimeTooltipFailed();result=original;}
 }__finally {EndAssistCapture(token);SetLastError(savedError);}
 return result;
}

// CRC leaves return the already-loaded native EBX on failure. No game writes
// or CRC/RNG recomputation in this boundary; capture is owned by native logic.
extern "C" unsigned __cdecl AssistMapCrcShadow(unsigned,unsigned,unsigned);
extern "C" void __cdecl AssistMapCrcAbort();
extern "C" unsigned __cdecl GuardedMapCrcShadow(unsigned op,unsigned house,unsigned savedEBX){
 const unsigned long savedError=GetLastError();unsigned result=savedEBX;
 __try {result=AssistMapCrcShadow(op,house,savedEBX);}
 __except(AssistExceptionFilter(_exception_info(),14)){AssistMapCrcAbort();}
 SetLastError(savedError);return result;
}

#include "pause_view_guard.h"

#include "sidebar_view_guard.h"
#include "native_pip_guard.h"
#include "tech_ui_breakpoint_guard.h"
#include "tech_ui_breakpoint_rendezvous_guard.h"
