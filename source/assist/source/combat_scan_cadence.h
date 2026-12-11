#pragma once
#include "combat_ownership_types.h"
namespace assist::targetselection {
struct TargetingDelays {int32_t normal=27,area=36;};
struct NativeScanFacts {
 bool timerKnown=false,lastScanKnown=false,passiveMarkKnown=false,passiveMark=false;
 int32_t start=-1,duration=0;uint32_t lastScan=0;
};
template<class Read> NativeScanFacts readNativeScanFacts(Read&& read,uint32_t pointer){
 NativeScanFacts out{};
 if(pointer<0x10000||pointer>UINT32_MAX-0x50D)return out;
 int32_t timer[3]{};
 if(read(pointer+0x180,timer,sizeof timer)){
  out.timerKnown=timer[2]>=0;out.start=timer[0];out.duration=timer[2];
 }
 out.lastScanKnown=read(pointer+0x4FC,&out.lastScan,4);
 uint8_t mark=0;
 if(read(pointer+0x50C,&mark,1)&&mark<=1){out.passiveMarkKnown=true;out.passiveMark=mark!=0;}
 return out;
}
constexpr bool nativeTimerDue(const NativeScanFacts& f,uint32_t frame){
 if(!f.timerKnown||f.duration<0)return false;
 if(f.start==-1)return f.duration==0;
 return uint32_t(frame-uint32_t(f.start))>=uint32_t(f.duration);
}
// Values are simulation frames, never wall-clock or render frames.
// Caller supplies its own stable jitter, not the game's scenario RNG.
constexpr uint32_t scanJitter(uint32_t id,uint32_t generation,uint32_t scanSerial){
 uint32_t x=id^(generation*0x9e3779b9u)^(scanSerial*0x85ebca6bu);
 x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;
 return x%3;
}
struct CadenceConfig {
 TargetingDelays retail{};
 uint32_t attackFrames=27,advancedFrames=6; // local defaults, not retail Hunt
};
constexpr uint32_t fasterThanNative(uint32_t nativeFrames){
 const uint32_t local=nativeFrames/4u;
 return local?local:1u;
}
constexpr uint32_t delayFor(uint8_t source,const CadenceConfig& config){
 switch(source){
 case 2:case 5:
  return fasterThanNative(config.retail.normal>=0?uint32_t(config.retail.normal):27u);
 case 3:
  return fasterThanNative(config.retail.area>=0?uint32_t(config.retail.area):36u);
 case 4:return fasterThanNative(config.attackFrames?config.attackFrames:27u);
 case 6:return config.advancedFrames?config.advancedFrames:1u;
 default:return 0;
 }
}
struct ScanIdentity {uint32_t match=0,id=0,pointer=0,revision=0;uint8_t source=2;uint32_t priority=0,anchor=0,probePolicy=0;};
constexpr bool sameScan(const ScanIdentity&a,const ScanIdentity&b){
 return a.match==b.match&&a.id==b.id&&a.pointer==b.pointer&&a.revision==b.revision&&a.source==b.source&&a.priority==b.priority&&a.anchor==b.anchor&&a.probePolicy==b.probePolicy;
}
struct ScanCadence {
 ScanIdentity key{};uint32_t last=0,delay=0,serial=0,lastAttempt=0;
 bool initialized=false,attempted=false,completed=false,retry=false;
 constexpr void reset(const ScanIdentity& id){*this={};key=id;initialized=true;}
 constexpr bool due(const ScanIdentity& id,uint32_t frame,Ownership owner,bool invalidated=false)const{
  if(!id.match||!id.id||!id.pointer||id.source<2||id.source>6||
     (owner!=Ownership::Idle&&owner!=Ownership::NativeAutomatic&&owner!=Ownership::ToolAutomatic))return false;
  if(!initialized||!sameScan(key,id))return true;
  if(attempted&&lastAttempt==frame)return false;
  return invalidated||retry||!completed||uint32_t(frame-last)>=delay;
 }
 constexpr void record(const ScanIdentity& id,uint32_t frame,bool complete,const CadenceConfig& config){
  if(!initialized||!sameScan(key,id))reset(id);
  attempted=true;lastAttempt=frame;
  // Missing data never advances a successful scan's clock; it may retry on
  // a subsequent world generation, subject to the caller's budget.
  if(!complete){retry=true;return;}
  retry=false;completed=true;last=frame;++serial;
  const uint32_t base=delayFor(id.source,config);
  const uint32_t jitter=base>=3?scanJitter(id.id,id.match,serial):0u;
  delay=base>0x7fffffffu-jitter?0x7fffffffu:base+jitter;
  if(!delay)delay=1;
 }
};
struct ActiveScanCadence {
 ScanIdentity key{};uint32_t frame=0,tick=0,target=0,period=0,attachment=0;
 int mission=-1,queued=-1;bool raised=false,attempted=false,complete=false;
 constexpr bool due(const ScanIdentity& id,uint32_t f,uint32_t now,uint32_t ms,uint32_t t,int m,int q,uint32_t lift=0,bool positive=false)const{
  if(!attempted||!sameScan(key,id))return true;
  if(frame==f)return false;
  return !complete||period!=ms||target!=t||mission!=m||queued!=q||attachment!=lift||raised!=positive||uint32_t(now-tick)>=ms;
 }
 constexpr void record(const ScanIdentity&id,uint32_t f,uint32_t now,uint32_t ms,uint32_t t,int m,int q,bool ok,uint32_t lift=0,bool positive=false){
  key=id;frame=f;tick=now;period=ms;target=t;mission=m;queued=q;attachment=lift;raised=positive;attempted=true;complete=ok;
 }
};
}
