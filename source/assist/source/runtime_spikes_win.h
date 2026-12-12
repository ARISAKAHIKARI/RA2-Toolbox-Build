#pragma once
#include <windows.h>
#include "runtime_spikes.h"
#include "feature_diagnostics.h"

namespace assist::runtimespike {
// Additional coarse stage for stop/command branches not covered by the
// pre-existing detailed diagnostics. Its value is local to this transport.
constexpr unsigned ManualCommand=featurediag::Count,StageCount=ManualCommand+1;
inline const wchar_t* stageName(unsigned id){
 return id<featurediag::Count?featurediag::Names[id]:id==ManualCommand?L"manual-command":L"unknown";
}
struct Wire {volatile LONG seq=0;Report report{};};
static_assert(sizeof(Wire)==4+sizeof(Report),"cross-bit runtime spike wire");
inline void mapName(wchar_t*out,uint32_t pid,uint32_t owner){
 const wchar_t prefix[]=L"Local\\RA2RuntimeSpikes1_";unsigned n=0;
 for(;prefix[n];++n)out[n]=prefix[n];
 const wchar_t hex[]=L"0123456789abcdef";
 for(int shift=28;shift>=0;shift-=4)out[n++]=hex[(pid>>shift)&15];
 out[n++]=L'_';
 for(int shift=28;shift>=0;shift-=4)out[n++]=hex[(owner>>shift)&15];
 out[n]=0;
}
inline bool readReport(const Wire*wire,Report& out){
 for(unsigned n=0;n<3;++n){
  const LONG seq=wire->seq;if(seq&1)continue;MemoryBarrier();
  out=wire->report;MemoryBarrier();
  if(seq==wire->seq&&out.schema==Schema)return true;
 }
 return false;
}
// Coarse, outermost scopes only: do not double-count nested planner phases
// or call QPC for each object/read/proposal when detailed diagnostics are off.
struct ClockScope {
 Timings<StageCount>&timings;
 unsigned stage;
 bool measure;
 LARGE_INTEGER start{};
 ClockScope(Timings<StageCount>&t,unsigned s):timings(t),stage(s),measure(t.enter(s)){
  if(measure)QueryPerformanceCounter(&start);
 }
 ~ClockScope(){
  if(!measure)return;
  LARGE_INTEGER end{};QueryPerformanceCounter(&end);
  timings.leave(stage,uint64_t(start.QuadPart),uint64_t(end.QuadPart));
 }
};
}
