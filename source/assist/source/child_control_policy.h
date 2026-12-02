#pragma once
#include <stdint.h>

namespace assist { namespace childcontrol {
// Experimental synchronized-event lease. Independent selection and per-child leases; discovery only on input.
enum class Kind : uint8_t { None, CarrierAircraft, AntiSubAircraft, Slave };
enum class Intent : uint8_t { Move, Attack };
enum class Decision : uint8_t { Wait, Submit, Release };
enum class ReleaseReason : uint8_t { None, Session, Deadline, SendLimit, Actor, Manual, Ammo, Target, Arrived };
// Selection and orders are mutually exclusive on one native left release.
enum class ClickAction { Ignore, Select, Clear, Move, Attack };
// Native selection only changes initial delivery, never task ownership.
// Let the existing native click settle, then observe the actual mission.
inline int nativeLeadFrames(bool nativeFollow,bool nativeSelected){return nativeFollow&&nativeSelected?2:0;}
inline ClickAction clickAction(bool childHit,bool ownHit,bool enemyHit,bool ground,bool selected,bool shift){
 if(childHit)return ClickAction::Select;
 if(ownHit)return shift?ClickAction::Ignore:ClickAction::Clear;
 if(shift||!selected)return ClickAction::Ignore;
 if(enemyHit)return ClickAction::Attack;
 if(ground)return ClickAction::Move;
 return ClickAction::Ignore;
}
// Use the original cursor definitions for admitted click actions. Unsupported
// actions use native NoMove only when denial is known; unknown stays native.
inline int cursorDefinition(ClickAction action,bool independentSelected=false,bool orderSurface=false,bool knownDenied=false){
 switch(action){
 case ClickAction::Select:return 17;
 case ClickAction::Move:return 18;
 case ClickAction::Attack:return 20;
 default:return independentSelected&&orderSurface&&knownDenied?19:-1;
 }
}
struct Identity {
 uint32_t match=0,house=0,id=0,pointer=0,parent=0,parentId=0,manual=0;
 Kind kind=Kind::None;
 bool valid() const {return match&&house&&id&&pointer&&parent&&parentId&&kind!=Kind::None;}
 // Selection identity survives unrelated manual revisions; task leases do not.
 bool sameSelection(const Identity& b) const {
  return match==b.match&&house==b.house&&id==b.id&&pointer==b.pointer&&
   parent==b.parent&&parentId==b.parentId&&kind==b.kind;
 }
 bool same(const Identity& b) const {return sameSelection(b)&&manual==b.manual;}
};
struct Observation {
 Identity identity{};
 bool available=false,eligible=false,sessionAllowed=false,network=false,hasAmmo=true;
 bool targetValid=true,arrived=false,matching=false,pending=false,temporarilyInactive=false;
 // Actual Attack with our target may still be executing while the parent
 // queues a replacement. Reissuing now can reset the firing animation.
 bool executingAttack=false;
 uint32_t pursuitCell=0; // nonzero only for an Attack lease outside its known firing range
};
// A queued mission is not proof that the native receiver is executing it.
inline bool missionMatches(int current,int queued,int desired,bool sameTarget){
 return sameTarget&&current==desired&&(queued==-1||queued==desired);
}
inline bool missionPending(int current,int queued,int desired,bool sameTarget){
 return sameTarget&&current!=desired&&queued==desired;
}
struct Lease {
 // Reclaim on the first observed overwritten frame. Before an MP order has
 // been observed, use a short retry window instead of sending every frame.
 static constexpr int RetryFrames=1, NetworkUnobservedRetryFrames=4, AttackUnobservedRetryFrames=2, MaxDurationFrames=1200, MaxSends=256;
 Identity actor{};Intent intent=Intent::Move;
 uint32_t target=0,targetPointer=0,pursuitCell=0;
 int startFrame=-1,lastCheck=-1,lastSend=-1,sends=0,initialLead=0;
 // Attack can span many successful sorties. Bound only a continuous period
 // without confirmed execution, not the lifetime of the player's target.
 int lastProgressFrame=-1,unverifiedSends=0;
 bool matchedSinceSend=false,everMatched=false;
 uint8_t diagnosticState=0;int diagnosticFrame=-1;
 ReleaseReason reason=ReleaseReason::None;
 Decision release(ReleaseReason r){reason=r;return Decision::Release;}
 bool active() const {return actor.valid();}
 void clear(){*this={};}
 bool begin(Identity a,Intent i,uint32_t t,uint32_t p,int frame,int lead=0){
  if(!a.valid()||!t||frame<0||(i==Intent::Attack&&!p))return false;
  clear();actor=a;intent=i;target=t;targetPointer=p;startFrame=lastProgressFrame=frame;initialLead=lead;return true;
 }
 Decision observe(const Observation& o,int frame){
  if(!active())return Decision::Wait;
  if(!o.sessionAllowed)return release(ReleaseReason::Session);
  const int progressAnchor=intent==Intent::Attack?lastProgressFrame:startFrame;
  if(frame<startFrame||frame<progressAnchor||frame-progressAnchor>=MaxDurationFrames)return release(ReleaseReason::Deadline);
  if(intent==Intent::Move&&sends>=MaxSends)return release(ReleaseReason::SendLimit);
  if(lastCheck==frame)return Decision::Wait;
  if(!o.available)return Decision::Wait; // incomplete roster: no speculative send
  lastCheck=frame;
  if(!actor.sameSelection(o.identity))return release(ReleaseReason::Actor);
  if(actor.manual!=o.identity.manual)return release(ReleaseReason::Manual);
  // Docking and short off-map transitions do not prove destruction. Keep
  // the bounded lease without issuing orders until the child is active.
  if(o.temporarilyInactive)return Decision::Wait;
  if(!o.eligible)return release(ReleaseReason::Actor);
  if(!o.targetValid)return release(ReleaseReason::Target);
  // A spent aircraft must be allowed to return/rearm naturally. Retain the
  // explicit target but do not contend with its native return while empty.
  if(intent==Intent::Attack&&!o.hasAmmo)return Decision::Wait;
  if(intent==Intent::Attack&&pursuitCell!=o.pursuitCell){
   // Move/Attack are delivery phases of ONE target lease, not new clicks.
   pursuitCell=o.pursuitCell;lastSend=-1;initialLead=0;matchedSinceSend=false;
  }
  if(intent==Intent::Move&&o.arrived)return release(ReleaseReason::Arrived);
  // Independent selection has no vanilla command to observe. Even if the
  // parent happens to have assigned the same mission, the explicit click
  // must first deliver our own event. Native lead is only for a real
  // native-selected actor that also received the original click.
  if(lastSend<0&&!initialLead){
   if(intent==Intent::Attack&&unverifiedSends>=MaxSends)return release(ReleaseReason::SendLimit);
   return Decision::Submit;
  }
  if(o.matching||(intent==Intent::Attack&&!pursuitCell&&o.executingAttack)){
   matchedSinceSend=everMatched=true;
   if(intent==Intent::Attack){lastProgressFrame=frame;unverifiedSends=0;}
   return Decision::Wait;
  }
  if(intent==Intent::Attack&&unverifiedSends>=MaxSends)return release(ReleaseReason::SendLimit);
  if(lastSend<0&&frame-startFrame<(o.pending&&initialLead<NetworkUnobservedRetryFrames?NetworkUnobservedRetryFrames:initialLead))return Decision::Wait;
  // A queued native mission may still execute; give it a bounded window,
  // but do not treat it as observed execution or wait forever on it.
  const int unobserved=intent==Intent::Attack?AttackUnobservedRetryFrames:NetworkUnobservedRetryFrames;
  const int wait=o.pending||(o.network&&!matchedSinceSend)?unobserved:RetryFrames;
  if(lastSend>=0&&frame-lastSend<wait)return Decision::Wait;
  return Decision::Submit;
 }
 void submitted(int frame){lastSend=frame;++sends;++unverifiedSends;matchedSinceSend=false;}
};
constexpr int Capacity=128, FrameAttempts=16;
struct Selection {
 Identity items[Capacity]{};int count=0;
 void clear(){count=0;}
 bool remove(uint32_t id){for(int i=0;i<count;++i)if(items[i].id==id){for(int j=i+1;j<count;++j)items[j-1]=items[j];--count;return true;}return false;}
 bool add(Identity a){
  if(!a.valid()||count>=Capacity)return false;
  for(int i=0;i<count;++i)if(items[i].id==a.id)return false;
  items[count++]=a;return true;
 }
 template<class Refresh>void refresh(Refresh get){int retained=0;for(int n=0;n<count;++n){Identity updated=get(items[n]);if(updated.valid()&&updated.sameSelection(items[n]))items[retained++]=updated;}count=retained;}
 void merge(const Selection& other,bool toggleSingle){for(int n=0;n<other.count;++n){const auto&a=other.items[n];if(!(toggleSingle&&remove(a.id)))add(a);}}
};
struct Tasks {
 Lease slots[Capacity]{};int count=0,cursor=0,attemptFrame=-1,attempts=0;
 void clear(){if(count)for(auto&l:slots)l.clear();count=cursor=attempts=0;attemptFrame=-1;}
 bool begin(Identity a,Intent i,uint32_t t,uint32_t p,int frame,int lead=0){
  int free=-1;
  for(int n=0;n<Capacity;++n){
   if(slots[n].active()&&slots[n].actor.id==a.id)return slots[n].begin(a,i,t,p,frame,lead);
   if(!slots[n].active()&&free<0)free=n;
  }
  if(free<0||!slots[free].begin(a,i,t,p,frame,lead))return false;
  ++count;return true;
 }
 void release(int n){if(slots[n].active()){slots[n].clear();--count;}}
 void releaseActor(uint32_t id,uint32_t pointer){for(int n=0;n<Capacity;++n)if(slots[n].active()&&slots[n].actor.id==id&&slots[n].actor.pointer==pointer)release(n);}
 // Round robin over fixed slots, at most one visit per actor per pass.
 // Only actual submit attempts consume the feature budget.
 template<class Visit>void service(int frame,Visit visit){
  if(attemptFrame!=frame){attemptFrame=frame;attempts=0;}
  for(int n=0;n<Capacity&&count&&attempts<FrameAttempts;++n){
   const int i=cursor;cursor=(cursor+1)%Capacity;
   if(slots[i].active()&&visit(i,slots[i]))++attempts;
  }
 }
};
}}
