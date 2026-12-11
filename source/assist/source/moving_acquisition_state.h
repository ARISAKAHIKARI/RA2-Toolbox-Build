#pragma once
#include <cstdint>

// Runtime-owned observation/receipt state; no native memory or event calls.
namespace movingacquisition {
struct Observation {
 uint32_t pointer=0,id=0,type=0,revision=0,destination=0,cell=0,aux=0,auxCell=0,target=0,targetID=0;
 bool passive=false;int queued=-1;
 bool sameRoute(const Observation&o)const{
  return pointer==o.pointer&&id==o.id&&type==o.type&&revision==o.revision&&destination==o.destination&&
   cell==o.cell&&aux==o.aux&&auxCell==o.auxCell;
 }
 bool same(const Observation&o)const{return sameRoute(o)&&target==o.target&&targetID==o.targetID&&passive==o.passive&&queued==o.queued;}
};
enum class Transition:uint8_t {None,RouteEstablished,TargetSeen,TargetLost,Timeout};
enum TraceStage:uint8_t {TypeBlocked=0xA0,ActorBlocked,RouteBlocked,OwnedBlocked,RouteEstablished,Awaiting,ScanEmpty,ScanUnknown,Winner,QueueRejected,Queued,TargetSeen,TargetLost,Timeout,WeaponBlocked,Held};
struct State {
 Observation observed{};uint32_t options=0,ownedTarget=0,ownedID=0,submittedTarget=0,submittedID=0;
 int frame=-1,nextScan=0,submittedFrame=-1,timeoutFrames=120,retryFrames=30;
 bool pending=false,ready=false;
 Transition transition=Transition::None;
 void unavailable(){ready=false;} // incomplete observation never grants ownership
 bool expired(int now)const{return frame<0||now<frame||now-frame>=600;}
 bool due(int now,uint32_t flags)const{return ready&&!pending&&frame==now&&options==flags&&now>=nextScan;}
 void scanned(int now,int period){ready=false;nextScan=now+period;}
 bool owned(const Observation&o)const{return o.target&&o.target==ownedTarget&&o.targetID==ownedID;}
 bool observe(const Observation&o,uint32_t flags,int now){
  transition=Transition::None;
  if(frame<0||now<frame||!observed.sameRoute(o)){
   *this={};observed=o;options=flags;frame=now;transition=Transition::RouteEstablished;return false; // establish the route before the next decision
  }
  // Multiple callbacks for one logic frame are not a second observation.
  // Preserve a due scan only if the entire source and option set is unchanged.
  if(now==frame){if(!observed.same(o)||options!=flags)ready=false;return ready;}
  ready=false;
  if(options!=flags){options=flags;nextScan=now;}
  const bool previouslyOwned=owned(observed);
  if(pending){
   if(o.target==submittedTarget&&o.targetID==submittedID){
    ownedTarget=o.target;ownedID=o.targetID;pending=false;transition=Transition::TargetSeen;
   }else if(now-submittedFrame<timeoutFrames){observed=o;frame=now;return false;}
   else{pending=false;ownedTarget=ownedID=0;nextScan=now+retryFrames;transition=Transition::Timeout;}
  }
  if(!owned(o)){
   if(previouslyOwned&&transition==Transition::None)transition=Transition::TargetLost;
   ownedTarget=ownedID=0;
  }
  observed=o;frame=now;
  // Recording a target while the native Move is queued is observation
  // only. Wait for the queue to settle; the existing scan cadence then
  // reacquires a positively lost target, without streaming duplicate events.
  ready=o.queued==-1&&(!o.target||o.passive||owned(o))&&now>=nextScan;
  return ready;
 }
 void submitted(uint32_t pointer,uint32_t id,int now,int timeout=120,int retry=30){
  submittedTarget=pointer;submittedID=id;submittedFrame=now;pending=true;ready=false;
  timeoutFrames=timeout;retryFrames=retry;transition=Transition::None;
 }
};
}
