#pragma once
#include <cstdint>

// Runtime-owned observation/receipt state; no native memory or event calls.
namespace movingacquisition {
struct Observation {
 uint32_t pointer=0,id=0,type=0,revision=0,destination=0,cell=0,aux=0,auxCell=0,target=0,targetID=0;
 bool passive=false;
 bool sameRoute(const Observation&o)const{
  return pointer==o.pointer&&id==o.id&&type==o.type&&revision==o.revision&&destination==o.destination&&
   cell==o.cell&&aux==o.aux&&auxCell==o.auxCell;
 }
 bool same(const Observation&o)const{return sameRoute(o)&&target==o.target&&targetID==o.targetID&&passive==o.passive;}
};
struct State {
 Observation observed{};uint32_t options=0,ownedTarget=0,ownedID=0,submittedTarget=0,submittedID=0;
 int frame=-1,nextScan=0,submittedFrame=-1;bool pending=false,ready=false;
 void unavailable(){ready=false;} // incomplete observation never grants ownership
 bool expired(int now)const{return frame<0||now<frame||now-frame>=600;}
 bool due(int now,uint32_t flags)const{return ready&&!pending&&frame==now&&options==flags&&now>=nextScan;}
 void scanned(int now,int period){ready=false;nextScan=now+period;}
 bool owned(const Observation&o)const{return o.target&&o.target==ownedTarget&&o.targetID==ownedID;}
 bool observe(const Observation&o,uint32_t flags,int now){
  if(frame<0||now<frame||!observed.sameRoute(o)){
   *this={};observed=o;options=flags;frame=now;return false; // establish the route before the next decision
  }
  // Multiple callbacks for one logic frame are not a second observation.
  // Preserve a due scan only if the entire source and option set is unchanged.
  if(now==frame){if(!observed.same(o)||options!=flags)ready=false;return ready;}
  ready=false;
  if(options!=flags){options=flags;nextScan=now;}
  if(pending){
   if(o.target==submittedTarget&&o.targetID==submittedID){
    ownedTarget=o.target;ownedID=o.targetID;pending=false;
   }else if(now-submittedFrame<120){observed=o;frame=now;return false;}
   else{pending=false;ownedTarget=ownedID=0;nextScan=now+30;}
  }
  if(!owned(o)){ownedTarget=ownedID=0;}
  observed=o;frame=now;
  ready=(!o.target||o.passive||owned(o))&&now>=nextScan;
  return ready;
 }
 void submitted(uint32_t pointer,uint32_t id,int now){
  submittedTarget=pointer;submittedID=id;submittedFrame=now;pending=true;ready=false;
 }
};
}
