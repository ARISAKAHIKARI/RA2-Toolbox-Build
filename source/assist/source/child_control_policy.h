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
// Click coordinates belong to the release view. A drag rectangle, unlike a
// click, must have a coherent camera transform on both edges.
inline bool clickGesture(int x0,int y0,int x1,int y1){
 const int64_t dx=int64_t(x1)-x0,dy=int64_t(y1)-y0;
 return dx>=-5&&dx<=5&&dy>=-5&&dy<=5;
}
inline bool coherentGesture(bool sameCamera,int x0,int y0,int x1,int y1){
 return sameCamera||clickGesture(x0,y0,x1,y1);
}
constexpr int AttackRetryFrames=6;
// A moving target changing cells must not restart the pending delivery
// window every frame. Entry to firing range is never delayed.
inline uint32_t stablePursuitCell(uint32_t previous,uint32_t candidate,int lastSend,int frame){
 return previous&&candidate&&lastSend>=0&&frame>=lastSend&&frame-lastSend<AttackRetryFrames?previous:candidate;
}
inline ClickAction clickAction(bool childHit,bool selectedFriendly,bool enemyHit,bool ground,bool selected,bool shift){
 if(childHit)return ClickAction::Select;
 if(selectedFriendly)return shift?ClickAction::Ignore:ClickAction::Clear;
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
 bool targetValid=true,targetAvailable=true,arrived=false,matching=false,pending=false,temporarilyInactive=false;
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
 static constexpr int RetryFrames=1, NetworkUnobservedRetryFrames=4, MaxDurationFrames=1200, MaxSends=256, MaxRearmFrames=3600;
 static constexpr unsigned PursuitConfirmations=3;
 Identity actor{};Intent intent=Intent::Move;
 uint32_t target=0,targetPointer=0,pursuitCell=0;
 int startFrame=-1,lastCheck=-1,lastSend=-1,sends=0,initialLead=0;
 // Attack can span many successful sorties. Bound only a continuous period
 // without confirmed execution, not the lifetime of the player's target.
 int lastProgressFrame=-1,unverifiedSends=0,inactiveSince=-1;
 unsigned outsideAttackObservations=0;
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
  if(!o.available){outsideAttackObservations=0;return Decision::Wait;}
  lastCheck=frame;
  if(!actor.sameSelection(o.identity))return release(ReleaseReason::Actor);
  if(actor.manual!=o.identity.manual)return release(ReleaseReason::Manual);
  if(o.targetAvailable&&!o.targetValid)return release(ReleaseReason::Target);
  if(!o.temporarilyInactive&&!o.eligible)return release(ReleaseReason::Actor);
  // A verified aircraft return/docking/rearm is not a failed attack.
  // Retain the exact actor/target, but bound a continuous inactive episode.
  // Unknown observations do not renew either timeout.
  const bool rearming=intent==Intent::Attack&&actor.kind!=Kind::Slave&&
      (o.temporarilyInactive||!o.hasAmmo);
  if(rearming){
   outsideAttackObservations=0;
   if(inactiveSince<0)inactiveSince=frame;
   if(frame-inactiveSince>=MaxRearmFrames)return release(ReleaseReason::Deadline);
   lastProgressFrame=frame;return Decision::Wait;
  }
  if(o.temporarilyInactive)return Decision::Wait;
  if(intent==Intent::Attack&&(!o.hasAmmo||!o.targetAvailable)){
   outsideAttackObservations=0;return Decision::Wait;
  }
  if(inactiveSince>=0){
   inactiveSince=-1;lastSend=-1;initialLead=0;matchedSinceSend=false;
   // Verified replenishment is a new delivery episode, not a failed retry.
   unverifiedSends=0;lastProgressFrame=frame;
  }
  if(intent==Intent::Attack&&pursuitCell!=o.pursuitCell){
   // The range hint can cross the boundary as an aircraft circles. Let
   // an executing Attack keep its target through brief out-of-range reads.
   if(!pursuitCell&&sends&&o.executingAttack&&
      ++outsideAttackObservations<PursuitConfirmations){
    matchedSinceSend=everMatched=true;lastProgressFrame=frame;unverifiedSends=0;
    return Decision::Wait;
   }
   // Move/Attack are delivery phases of ONE target lease, not new clicks.
   pursuitCell=o.pursuitCell;lastSend=-1;initialLead=0;matchedSinceSend=false;
  }
  outsideAttackObservations=0;
  if(intent==Intent::Move&&o.arrived)return release(ReleaseReason::Arrived);
  // Independent selection has no vanilla command to observe. Even if the
  // parent happens to have assigned the same mission, the explicit click
  // must first deliver our own event. Native lead is only for a real
  // native-selected actor that also received the original click.
  const bool stillAttacking=intent==Intent::Attack&&!pursuitCell&&o.executingAttack;
  if(lastSend<0&&!initialLead&&(!sends||!stillAttacking)){
   if(intent==Intent::Attack&&unverifiedSends>=MaxSends)return release(ReleaseReason::SendLimit);
   return Decision::Submit;
  }
  if(o.matching||stillAttacking){
   matchedSinceSend=everMatched=true;
   if(intent==Intent::Attack){lastProgressFrame=frame;unverifiedSends=0;}
   return Decision::Wait;
  }
  if(intent==Intent::Attack&&unverifiedSends>=MaxSends)return release(ReleaseReason::SendLimit);
  if(lastSend<0&&frame-startFrame<(o.pending&&initialLead<NetworkUnobservedRetryFrames?NetworkUnobservedRetryFrames:initialLead))return Decision::Wait;
  // A queued native mission may still execute; give it a bounded window,
  // but do not treat it as observed execution or wait forever on it.
  const int wait=intent==Intent::Attack?AttackRetryFrames:
    (o.pending||(o.network&&!matchedSinceSend)?NetworkUnobservedRetryFrames:RetryFrames);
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
 Lease slots[Capacity]{};int count=0,cursor=0,attemptFrame=-1,attempts=0,visited=0;
 void clear(){if(count)for(auto&l:slots)l.clear();count=cursor=attempts=visited=0;attemptFrame=-1;}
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
 // Round robin over fixed slots, at most one visit per slot per simulation
 // frame, even when the runtime callback runs multiple times in that frame.
 // Only actual submit attempts consume the delivery budget.
 template<class Visit>void service(int frame,Visit visit){
  if(attemptFrame!=frame){attemptFrame=frame;attempts=visited=0;}
  for(;visited<Capacity&&count&&attempts<FrameAttempts;++visited){
   const int i=cursor;cursor=(cursor+1)%Capacity;
   if(slots[i].active()&&visit(i,slots[i]))++attempts;
  }
 }
};
}}
