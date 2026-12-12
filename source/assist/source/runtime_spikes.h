#pragma once
// Lightweight dispatch timing. No allocations, game reads, waits or file IO.
// The transport is independent of the command ABI.
#include <stdint.h>
#include <stddef.h>

namespace assist::runtimespike {
constexpr uint32_t Schema=1,WindowMs=1000,SlowUs=4000,ReportSlots=16,TopSlots=4;
struct Context {
 uint32_t match=0,tick=0,request=0,command=0;
 int32_t frame=-1,indexedUnits=-1;
 uint32_t nativeTasks=0,inputEdge=0;
};
struct StageTime {uint32_t stage=0,us=0;};
struct Peak {
 Context context{};
 uint32_t totalUs=0,unattributedUs=0,interrupted=0;
 StageTime top[TopSlots]{};
};
struct Window {
 uint32_t serial=0,match=0,started=0,observed=0,calls=0;
 uint32_t slow4=0,slow8=0,slow16=0,sealed=0;
 Peak peak{};
};
struct Report {
 uint32_t schema=Schema;
 Window slots[ReportSlots]{};
};
static_assert(sizeof(Context)==32&&sizeof(Peak)==76&&sizeof(Window)==112&&sizeof(Report)==4+ReportSlots*112,
 "fixed-width runtime spike transport");

// QPC units stay native until an actual slow dispatch needs attribution.
inline uint32_t micros(uint64_t ticks,uint64_t frequency){
 if(!frequency)return 0;
 // Real dispatches are short; guard pathological counters before multiplying.
 if(ticks>UINT64_MAX/1000000)return UINT32_MAX;
 const uint64_t value=ticks*1000000/frequency;
 return value>UINT32_MAX?UINT32_MAX:uint32_t(value);
}
template<unsigned Stages>struct Timings {
 uint64_t ticks[Stages]{};
 bool active=false,inside=false;
 void begin(){
  for(auto&v:ticks)v=0;
  active=true;inside=false;
 }
 bool enter(unsigned stage){
  if(!active||inside||stage>=Stages)return false;
  inside=true;return true;
 }
 void leave(unsigned stage,uint64_t start,uint64_t end){
  if(active&&inside&&stage<Stages&&end>=start)ticks[stage]+=end-start;
  inside=false;
 }
 Peak peak(Context c,uint32_t total,uint64_t frequency)const{
  Peak result{};result.context=c;result.totalUs=total;result.interrupted=inside?1u:0u;
  uint64_t accounted=0;
  for(unsigned i=0;i<Stages;++i){
   const uint32_t us=micros(ticks[i],frequency);
   accounted+=us;if(!us)continue;
   StageTime candidate{i,us};
   for(auto&v:result.top)if(candidate.us>v.us){
    const auto old=v;v=candidate;candidate=old;
   }
  }
  result.unattributedUs=accounted<total?total-uint32_t(accounted):0;
  return result;
 }
 void finish(){active=inside=false;}
};
class Windows {
 Window current_{};
 uint32_t serial_=0;
public:
 void reset(){current_={};}
 template<unsigned Stages,class Publish>
 void record(Context context,uint32_t totalUs,uint64_t frequency,const Timings<Stages>&timings,Publish publish){
  const uint32_t now=context.tick;
  if(!current_.serial||current_.match!=context.match||uint32_t(now-current_.started)>=WindowMs){
   if(current_.slow4){current_.sealed=1;publish(current_);}
   current_={};if(++serial_==0)++serial_;current_.serial=serial_;
   current_.match=context.match;current_.started=now;
  }
  ++current_.calls;current_.observed=now;
  if(totalUs<SlowUs)return;
  ++current_.slow4;if(totalUs>=8000)++current_.slow8;if(totalUs>=16000)++current_.slow16;
  if(totalUs>current_.peak.totalUs)current_.peak=timings.peak(context,totalUs,frequency);
  // Preserve even one isolated spike immediately. The Host logs each window
  // once; when callbacks cease, its last observation is still readable.
  publish(current_);
 }
};
}
