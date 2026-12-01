#pragma once
#include <stdint.h>

namespace assist { namespace childcontrol {
// Experimental synchronized-event lease. One explicit child, no global scan.
enum class Kind : uint8_t { None, CarrierAircraft, AntiSubAircraft, Slave };
enum class Intent : uint8_t { Move, Attack };
enum class Decision : uint8_t { Wait, Submit, Release };
struct Identity {
 uint32_t match=0,house=0,id=0,pointer=0,parent=0,parentId=0,manual=0;
 Kind kind=Kind::None;
 bool valid() const {return match&&house&&id&&pointer&&parent&&parentId&&kind!=Kind::None;}
 bool same(const Identity& b) const {
  return match==b.match&&house==b.house&&id==b.id&&pointer==b.pointer&&
   parent==b.parent&&parentId==b.parentId&&manual==b.manual&&kind==b.kind;
 }
};
struct Observation {
 Identity identity{};
 bool available=false,eligible=false,sessionAllowed=false,network=false,hasAmmo=true;
 bool targetValid=true,arrived=false,matching=false;
};
struct Lease {
 // Reclaim on the first observed overwritten frame. Before an MP order has
 // been observed, use a short retry window instead of sending every frame.
 static constexpr int RetryFrames=1, NetworkUnobservedRetryFrames=4, MaxDurationFrames=1200, MaxSends=256;
 Identity actor{};Intent intent=Intent::Move;
 uint32_t target=0,targetPointer=0;
 int startFrame=-1,lastCheck=-1,lastSend=-1,sends=0;
 bool matchedSinceSend=false;
 bool active() const {return actor.valid();}
 void clear(){*this={};}
 bool begin(Identity a,Intent i,uint32_t t,uint32_t p,int frame){
  if(!a.valid()||!t||frame<0||(i==Intent::Attack&&!p))return false;
  clear();actor=a;intent=i;target=t;targetPointer=p;startFrame=frame;return true;
 }
 Decision observe(const Observation& o,int frame){
  if(!active())return Decision::Wait;
  if(!o.sessionAllowed||frame<startFrame||frame-startFrame>=MaxDurationFrames||sends>=MaxSends)
   return Decision::Release;
  if(lastCheck==frame)return Decision::Wait;
  if(!o.available)return Decision::Wait; // incomplete roster: no speculative send
  lastCheck=frame;
  if(!o.eligible||!actor.same(o.identity)||!o.hasAmmo||!o.targetValid||o.arrived)
   return Decision::Release;
  if(o.matching){matchedSinceSend=true;return Decision::Wait;}
  const int wait=o.network&&!matchedSinceSend?NetworkUnobservedRetryFrames:RetryFrames;
  if(lastSend>=0&&frame-lastSend<wait)return Decision::Wait;
  return Decision::Submit;
 }
 void submitted(int frame){lastSend=frame;++sends;matchedSinceSend=false;}
};
}}
