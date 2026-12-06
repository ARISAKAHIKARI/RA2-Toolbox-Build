#pragma once
#include "world_frame_visual.h"

namespace worldframe {
// Worker-owned capture storage. This class never adopts a command roster,
// touches Runtime globals, waits for the game thread, or submits an event.
// The caller owns the background thread and validates the transport epoch
// before publishing the immutable result. No Host fallback is hidden here.
class DisplayCapture {
 Snapshot frame_;
 CaptureScratch scratch_;
 uint32_t serial_=0;
 // Retry only a fresh observation with bounded additional work. Snapshot
 // capacity and world identity validation are unchanged.
 Key budgetWorld_{};uint32_t budgetProfile_=0;
 unsigned budgetLevel_=0,lightSuccesses_=0;
 void budgetFailure(){budgetLevel_=std::min(2u,budgetLevel_+1);lightSuccesses_=0;}
public:
 static constexpr uint32_t MaxDurationMs=120,MaxCalls=8192,SameFrameReuseMs=100;
 static constexpr size_t MaxBytes=64u*1024u*1024u;
 enum class Status {Idle,Ready,Cancelled,InvalidWorld,Budget,Incomplete};
 struct NoOptional {template<class Read>void operator()(Snapshot&,const Read&)const{}};
 Status status=Status::Idle;
 uint32_t calls=0;size_t bytes=0;
 uint32_t durationLimit()const{return MaxDurationMs<<budgetLevel_;}
 uint32_t callLimit()const{return MaxCalls<<budgetLevel_;}
 size_t readByteLimit()const{return MaxBytes*size_t(1+budgetLevel_);}
 unsigned budgetLevel()const{return budgetLevel_;}
 uint64_t terrainPlanBuilds()const{return scratch_.displayTopologyBuilds;}
 const std::vector<artwork::Root>& artworkRoots()const{return scratch_.artworkRoots;}
 // Reuse the advertised bytes for a short pause. The old tick and serial
 // remain authoritative for display age and are never advanced here.
 bool reusable(const Key&boundary,uint32_t profile,uint32_t now)const{
  return status==Status::Ready&&frame_.key.sameFrame(boundary)&&
   !(profile&~frame_.key.demand)&&uint32_t(now-frame_.key.tick)<SameFrameReuseMs;
 }
 template<class Live,class Clock,class Current>
 const Snapshot* capture(Key boundary,uint32_t profile,Live live,Clock clock,Current current){
  return capturePrepared(boundary,profile,live,clock,current,
   [](Snapshot&,const auto&){return true;});
 }
 // A producer model is built inside the original, budgeted acquisition.
 // The callback can discover object dependencies through the same mutable
 // snapshot. No missing-page queue or second pass on a sealed token.
 template<class Live,class Clock,class Current,class Prepare,class Optional=NoOptional>
 const Snapshot* capturePrepared(Key boundary,uint32_t profile,
                         Live live,Clock clock,Current current,Prepare prepare,bool tacticalLane=false,Optional optional={}){
  status=Status::Idle;calls=0;bytes=0;
  if(!profile||(profile&~DisplayCaptureProfile)||
     !boundary.pid||!boundary.owner||!boundary.match||boundary.frame<0){
   status=Status::Incomplete;return nullptr;
  }
  if(!current()){status=Status::Cancelled;return nullptr;}
  if(!budgetWorld_.sameWorld(boundary)||budgetProfile_!=profile){
   budgetWorld_=boundary;budgetProfile_=profile;budgetLevel_=lightSuccesses_=0;
  }
  const uint32_t duration=durationLimit(),maxCalls=callLimit();
  const size_t maxBytes=readByteLimit();
  const uint32_t started=clock();
  if(uint32_t(started-boundary.tick)>250){status=Status::InvalidWorld;return nullptr;}
  boundary.demand=BoundaryOnlyKeyBit;
  frame_.resetBoundary(boundary);
  bool cancelled=false,exhausted=false;
  const auto checked=[&](uint32_t at,void*out,size_t n){
   if(cancelled||!current()){cancelled=true;return false;}
   if(exhausted||uint32_t(clock()-started)>duration||calls>=maxCalls||n>maxBytes-bytes){
    exhausted=true;return false;
   }
   ++calls;bytes+=n;return live(at,out,n);
  };
  const auto before=visualStamp(checked,frame_);
  if(!before.valid){
   status=cancelled?Status::Cancelled:exhausted?Status::Budget:Status::InvalidWorld;
   if(status==Status::Budget)budgetFailure();return nullptr;
  }
  // Preserve the actual first observation frame, not the request's frame.
  // The boundary bit is removed only after the independent final bookend.
  frame_.key.frame=before.frame;frame_.key.tick=started;
  frame_.key.demand|=DisplayGraphKeyBit;
  CaptureGraph<decltype(checked)> graph(frame_,checked,scratch_);
  if(!++serial_)++serial_;
  frame_.key.serial=serial_;
  // Read the precise model fields before broad graph warmup can mark a
  // partly readable page unavailable. Both traversals share this capture.
  const bool modelComplete=prepare(frame_,checked);
  const bool complete=modelComplete&&graph.capture(profile|Base,{});
  // Optional artwork is attempted only after the required graph is ready.
  // Reserve time/calls/bytes for the independent final world bookend. A
  // refused optional read does not set the required capture's exhaustion bit.
  if(!budgetLevel_&&complete&&!frame_.overflow()&&!cancelled&&!exhausted&&
     uint32_t(clock()-started)<MaxDurationMs-20&&calls<MaxCalls-80&&
     bytes<MaxBytes-512*1024&&frame_.pageCount()<MaxPages-64){
   const uint32_t tailAt=clock(),tailCalls=calls;
   const size_t tailBytes=bytes;
   const auto optionalRead=[&](uint32_t at,void*out,size_t n){
    if(uint32_t(clock()-tailAt)>=4||uint32_t(clock()-started)>=MaxDurationMs-16||
       calls-tailCalls>=64||calls>=MaxCalls-16||n>256*1024-(bytes-tailBytes)||
       n>MaxBytes-128*1024-bytes||frame_.pageCount()>=MaxPages-16)return false;
    return checked(at,out,n);
   };
   optional(frame_,optionalRead);
  }
  const auto after=visualStamp(checked,frame_);
  if(cancelled||!current()){status=Status::Cancelled;return nullptr;}
  if(exhausted||uint32_t(clock()-started)>duration){status=Status::Budget;budgetFailure();return nullptr;}
  if(!before.sameWorld(after)||after.frame<before.frame){status=Status::InvalidWorld;return nullptr;}
  if(!complete||frame_.overflow()){status=Status::Incomplete;return nullptr;}
  frame_.key.demand=DisplayGraphKeyBit|ObservationOnlyKeyBit|
      ((profile&Visual)?SceneKeyBit:0u)|(tacticalLane?TacticalLaneKeyBit:0u)|(profile|Base);
  if(!frame_.seal()){status=Status::Incomplete;return nullptr;}
  status=Status::Ready;
  if(budgetLevel_&&uint32_t(clock()-started)<duration/3&&calls<maxCalls/3&&bytes<maxBytes/3){
   if(++lightSuccesses_>=8){--budgetLevel_;lightSuccesses_=0;}
  }else lightSuccesses_=0;
  return &frame_;
 }
};
}
