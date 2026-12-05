#include "../source/child_control_policy.h"
#include <cassert>
using namespace assist::childcontrol;
int main(){
 assert(coherentGesture(false,100,100,104,95));
 assert(!coherentGesture(false,100,100,110,100));
 assert(coherentGesture(true,100,100,110,100));
 assert(stablePursuitCell(1001,1002,10,11)==1001);
 assert(stablePursuitCell(1001,1002,10,10+PursuitCellHoldFrames-1)==1001);
 assert(stablePursuitCell(1001,1002,10,10+PursuitCellHoldFrames)==1002);
 assert(stablePursuitCell(1001,0,10,11)==0);
 assert(stablePursuitCell(0,1002,10,11)==1002);
 assert(clickAction(true,false,false,false,true,false)==ClickAction::Select);
 assert(clickAction(false,true,false,false,true,false)==ClickAction::Clear);
 assert(clickAction(false,true,false,false,true,true)==ClickAction::Ignore);
 assert(clickAction(false,false,true,false,true,false)==ClickAction::Attack);
 assert(clickAction(false,false,false,true,true,false)==ClickAction::Move);
 assert(clickAction(false,false,false,true,false,false)==ClickAction::Ignore);
 assert(clickAction(false,false,false,true,true,true)==ClickAction::Ignore);
 // A friendly hit with no confirmed native selection preserves the child cohort.
 assert(clickAction(false,false,false,false,true,false)==ClickAction::Ignore);
 // The visual hint must derive from the same admission decision as the click.
 assert(cursorDefinition(clickAction(true,true,false,false,false,false))==17);
 assert(cursorDefinition(clickAction(false,false,false,true,true,false))==18);
 assert(cursorDefinition(clickAction(false,false,true,false,true,false))==20);
 assert(cursorDefinition(clickAction(false,false,true,false,false,false))==-1);
 assert(cursorDefinition(clickAction(false,true,false,false,true,false))==-1);
 assert(cursorDefinition(clickAction(false,false,false,true,true,true))==-1);
 // A confirmed rejection uses stock NoMove; absent selection, unknown
 // observations and friendly selection surfaces must leave native art alone.
 assert(cursorDefinition(ClickAction::Ignore,true,true,true)==19);
 assert(cursorDefinition(ClickAction::Ignore,true,true,false)==-1);
 assert(cursorDefinition(ClickAction::Ignore,false,true,true)==-1);
 assert(cursorDefinition(ClickAction::Clear,true,false,true)==-1);
 assert(cursorDefinition(ClickAction::Attack,true,true,false)==20);
 Identity a{1,2,3,4,5,6,7,Kind::CarrierAircraft};
 Observation o{};o.identity=a;o.available=o.eligible=o.sessionAllowed=true;
 // A parent may leave a conflicting queued order while the current mission
 // still points to the requested target. A queue entry is not execution.
 assert(missionMatches(1,-1,1,true)&&missionMatches(1,1,1,true));
 assert(!missionMatches(2,1,1,true)&&missionPending(2,1,1,true));
 assert(!missionMatches(1,2,1,true)&&!missionPending(1,2,1,true));
 assert(!missionMatches(2,-1,2,false));
 {
  Lease retry;Observation v=o;
  assert(retry.begin(a,Intent::Attack,42,0x1234,10));
  assert(retry.observe(v,10)==Decision::Submit);retry.submitted();
  v.pending=true;
  for(int f=11;f<=14;++f){
   assert(retry.observe(v,f)==Decision::Wait&&!retry.everMatched);
   assert(retry.observe(v,f)==Decision::Wait);
  }
  v.pending=false;v.matching=true;
  assert(retry.observe(v,15)==Decision::Wait&&retry.everMatched);
  v.matching=false;assert(retry.observe(v,16)==Decision::Submit);retry.submitted();
  v.available=false;assert(retry.observe(v,17)==Decision::Wait);
  v.available=true;v.eligible=false;v.temporarilyInactive=true;
  assert(retry.observe(v,17)==Decision::Wait);
  v.eligible=true;v.temporarilyInactive=false;
  assert(retry.observe(v,18)==Decision::Submit);
  v.identity.manual++;assert(retry.observe(v,19)==Decision::Release&&retry.reason==ReleaseReason::Manual);
 }
 // A conflicting queued parent order does not prove the current Attack
 // has stopped. Never restart its firing animation while it still executes.
 {
  Lease firing;Observation v=o;
  assert(firing.begin(a,Intent::Attack,42,0x1234,20));
  assert(firing.observe(v,20)==Decision::Submit);firing.submitted();
  v.executingAttack=true;v.matching=false;v.pending=false;
  assert(firing.observe(v,21)==Decision::Wait&&firing.everMatched);
  assert(firing.observe(v,22)==Decision::Wait&&firing.sends==1);
  v.executingAttack=false;
  assert(firing.observe(v,23)==Decision::Submit);
 }
 // An executing Attack survives a brief range crossing and an unreadable
 // observation. Sustained distance still resumes pursuit, then hands back
 // immediately when the target enters firing range again.
 {
  Lease firing;Observation v=o;
  assert(firing.begin(a,Intent::Attack,42,0x1234,50));
  assert(firing.observe(v,50)==Decision::Submit);firing.submitted();
  v.executingAttack=true;v.pursuitCell=1001;
  assert(firing.observe(v,51)==Decision::Wait);
  assert(firing.observe(v,51)==Decision::Wait);
  v.available=false;assert(firing.observe(v,52)==Decision::Wait);
  v.available=true;
  for(unsigned i=0;i<Lease::PursuitConfirmations-1;++i)
   assert(firing.observe(v,53+int(i))==Decision::Wait&&!firing.pursuitCell);
  const int pursueAt=52+int(Lease::PursuitConfirmations);
  assert(firing.observe(v,pursueAt)==Decision::Submit&&firing.pursuitCell==1001);
  firing.submitted();
  v.pursuitCell=0;
  assert(firing.observe(v,pursueAt+1)==Decision::Wait&&!firing.pursuitCell);
 }
 // A toolbar-only selection cannot have issued a native click. Even an
 // identical parent-assigned mission must not suppress the explicit order.
 {
  Lease independent;Observation v=o;v.matching=true;
  assert(independent.begin(a,Intent::Attack,42,0x1234,30));
  assert(independent.observe(v,30)==Decision::Submit&&!independent.everMatched);
  independent.submitted();
  assert(independent.observe(v,31)==Decision::Wait&&independent.everMatched);
  v.matching=false;v.pending=true;
  assert(independent.begin(a,Intent::Move,1001,0,40));
  assert(independent.observe(v,40)==Decision::Submit&&!independent.everMatched);
  independent.submitted();
  for(int f=41;f<41+Lease::PendingFrames;++f)
   assert(independent.observe(v,f)==Decision::Wait&&!independent.everMatched);
  assert(independent.observe(v,41+Lease::PendingFrames)==Decision::Submit);
 }
 // An Attack that begins during pursuit gets time to execute against the
 // same target, even while the range hint still points to the pursuit cell.
 {
  Lease chase;Observation v=o;v.pursuitCell=1001;
  assert(chase.begin(a,Intent::Attack,42,0x1234,150));
  assert(chase.observe(v,150)==Decision::Submit);chase.submitted();
  v.executingAttack=true;
  assert(chase.observe(v,151)==Decision::Wait&&chase.pursuitCell==1001);
  assert(chase.observe(v,152)==Decision::Wait&&chase.sends==1);
  v.pursuitCell=0;
  assert(chase.observe(v,153)==Decision::Wait&&chase.pursuitCell==0&&chase.target==42);
 }
 Lease l;
 assert(l.begin(a,Intent::Move,1001,0,90,true));
 o.matching=true;assert(l.observe(o,90)==Decision::Wait&&l.sends==0);
 o.matching=false;assert(l.observe(o,91)==Decision::Submit);l.clear();
 assert(l.begin(a,Intent::Attack,42,0x1234,92,true));
 assert(l.observe(o,92)==Decision::Submit);l.clear();
 assert(l.begin(a,Intent::Move,1001,0,100));
 assert(l.observe(o,100)==Decision::Submit);l.submitted();
 assert(l.observe(o,100)==Decision::Wait);
 assert(l.observe(o,101)==Decision::Submit);l.submitted();
 o.matching=true;assert(l.observe(o,102)==Decision::Wait);
 o.matching=false;assert(l.observe(o,103)==Decision::Submit);
 l.clear();assert(l.begin(a,Intent::Attack,42,0x1234,200));
 assert(l.observe(o,200)==Decision::Submit);l.submitted();
 assert(l.observe(o,201)==Decision::Submit);l.submitted();
 o.matching=true;assert(l.observe(o,202)==Decision::Wait);
 o.matching=false;assert(l.observe(o,203)==Decision::Submit);l.submitted();
 o.available=false;assert(l.observe(o,204)==Decision::Wait);
 o.available=true;assert(l.observe(o,204)==Decision::Submit);l.submitted();
 o.hasAmmo=false;assert(l.observe(o,205)==Decision::Wait&&l.active());o.hasAmmo=true;
 assert(l.observe(o,206)==Decision::Submit);
 // The original attack target survives Move -> Attack, repeated parent
 // overwrites, and natural rearm. No second click or new lease is needed.
 {
  Lease chase;Observation v=o;v.pursuitCell=1001;
  assert(chase.begin(a,Intent::Attack,42,0x1234,220));
  assert(chase.observe(v,220)==Decision::Submit&&chase.pursuitCell==1001&&chase.target==42);
  chase.submitted();
  for(int f=221;f<=220+PursuitCellHoldFrames;++f){
   v.pursuitCell=stablePursuitCell(chase.pursuitCell,1002,chase.pursuitCellAt,f);
   assert(chase.observe(v,f)==Decision::Submit);
   chase.submitted();
  }
  assert(chase.pursuitCell==1002&&chase.pursuitCellAt==220+PursuitCellHoldFrames);
  v.pursuitCell=0;v.matching=false;
  const int attackAt=221+PursuitCellHoldFrames;
  assert(chase.observe(v,attackAt)==Decision::Submit&&!chase.pursuitCell&&chase.target==42);
  chase.submitted();v.matching=true;
  assert(chase.observe(v,attackAt+1)==Decision::Wait);
  v.matching=false;
  const int due=attackAt+2;
  assert(chase.observe(v,due)==Decision::Submit);chase.submitted();
  v.hasAmmo=false;assert(chase.observe(v,due+1)==Decision::Wait&&chase.active());
  v.hasAmmo=true;
  assert(chase.observe(v,due+2)==Decision::Submit&&chase.target==42);
  v.targetValid=false;
  assert(chase.observe(v,due+3)==Decision::Release&&chase.reason==ReleaseReason::Target);
 }
 // A long, continuously observed rearm survives the old attack deadline;
 // a new target order can also wait while the same aircraft is docked.
 {
  Lease rearm;Observation v{};v.identity=a;v.available=v.eligible=v.sessionAllowed=true;
  assert(rearm.begin(a,Intent::Attack,42,0x1234,100));
  assert(rearm.observe(v,100)==Decision::Submit);rearm.submitted();
  v.hasAmmo=false;
  for(int f=101;f<1500;++f)assert(rearm.observe(v,f)==Decision::Wait);
  v.eligible=false;v.temporarilyInactive=true;
  for(int f=1500;f<2000;++f)assert(rearm.observe(v,f)==Decision::Wait);
  v.eligible=true;v.temporarilyInactive=false;v.hasAmmo=true;
  assert(rearm.observe(v,2000)==Decision::Submit&&rearm.target==42);rearm.submitted();
  v.hasAmmo=false;
  for(int f=2001;f<2001+Lease::MaxRearmFrames;++f)assert(rearm.observe(v,f)==Decision::Wait);
  assert(rearm.observe(v,2001+Lease::MaxRearmFrames)==Decision::Release);
  Lease docked;v.eligible=false;v.temporarilyInactive=true;
  assert(docked.begin(a,Intent::Attack,43,0x2345,10000));
  assert(docked.observe(v,10000)==Decision::Wait);
  v.identity.manual++;assert(docked.observe(v,10001)==Decision::Release&&docked.reason==ReleaseReason::Manual);
 }
 // Target absence is distinct from actor rearm. Unknown never sends;
 // positively observed destruction retires even a docked aircraft's task.
 {
  Lease task;Observation v{};v.identity=a;v.available=v.eligible=v.sessionAllowed=true;
  assert(task.begin(a,Intent::Attack,42,0x1234,100));
  assert(task.observe(v,100)==Decision::Submit);task.submitted();
  v.targetAvailable=false;
  assert(task.observe(v,101)==Decision::Wait&&task.lastProgressFrame==100);
  v.hasAmmo=false;assert(task.observe(v,102)==Decision::Wait&&task.lastProgressFrame==102);
  v.hasAmmo=true;assert(task.observe(v,103)==Decision::Wait);
  v.targetAvailable=true;assert(task.observe(v,104)==Decision::Submit);task.submitted();
  v.temporarilyInactive=true;v.eligible=false;v.targetValid=false;
  assert(task.observe(v,105)==Decision::Release&&task.reason==ReleaseReason::Target);
 }
 // A verified attack remains valid across repeated successful sorties and
 // past both original cumulative limits; an unobserved retry storm still ends.
 {
  Lease sustained;Observation v{};v.identity=a;v.available=v.eligible=v.sessionAllowed=true;
  assert(sustained.begin(a,Intent::Attack,42,0x1234,3000));
  for(int f=3000;f<6000;++f){
   v.matching=(f%2)!=0;
   const auto decision=sustained.observe(v,f);
   if(!v.matching){
    assert(decision==Decision::Submit);sustained.submitted();
   }else assert(decision==Decision::Wait);
  }
  assert(sustained.active()&&sustained.sends>Lease::MaxSends&&sustained.lastProgressFrame==5999);
  v.matching=false;
  const int deadline=5999+Lease::MaxDurationFrames;
  for(int f=6000;f<deadline;++f){
   assert(sustained.observe(v,f)==Decision::Submit);sustained.submitted();
  }
  assert(sustained.observe(v,deadline)==Decision::Release&&sustained.reason==ReleaseReason::Deadline);
  Lease missing;assert(missing.begin(a,Intent::Attack,42,0x1234,7000));
  assert(missing.observe(v,7000)==Decision::Submit);missing.submitted();
  v.matching=true;assert(missing.observe(v,7100)==Decision::Wait);
  v.available=false;assert(missing.observe(v,7100+Lease::MaxDurationFrames-1)==Decision::Wait);
  assert(missing.observe(v,7100+Lease::MaxDurationFrames)==Decision::Release&&missing.reason==ReleaseReason::Deadline);
 }
 l.clear();assert(l.begin(a,Intent::Move,1001,0,290));
 o.hasAmmo=false;assert(l.observe(o,290)==Decision::Submit);o.hasAmmo=true;l.clear();
 assert(l.begin(a,Intent::Move,1001,0,300));
 for(int frame=300;frame<300+Lease::MaxSends;++frame){
  assert(l.observe(o,frame)==Decision::Submit);l.submitted();
 }
 assert(l.observe(o,300+Lease::MaxSends)==Decision::Release);
 l.clear();assert(l.begin(a,Intent::Move,1001,0,600));
 assert(l.observe(o,600+Lease::MaxDurationFrames)==Decision::Release);
 l.clear();assert(l.begin(a,Intent::Move,1001,0,700));
 o.identity.parentId++;assert(l.observe(o,700)==Decision::Release);
 o.identity=a;o.sessionAllowed=false;assert(l.observe(o,701)==Decision::Release);
 auto revised=a;revised.manual++;assert(a.sameSelection(revised)&&!a.same(revised));
 Selection selection;Tasks tasks;
 for(int i=0;i<Capacity;++i){auto b=a;b.id=uint32_t(i+1);b.pointer=uint32_t(0x10000+4*i);assert(selection.add(b));assert(!selection.add(b));assert(tasks.begin(b,Intent::Move,1001,0,800));}
 assert(selection.count==Capacity&&tasks.count==Capacity);
 selection.refresh([](Identity v){v.manual++;return v;});assert(selection.count==Capacity&&selection.items[0].manual==a.manual+1);
 Selection check;check.add(a);check.refresh([](Identity v){v.parentId++;return v;});assert(!check.count);
 Selection one;assert(one.add(selection.items[0]));selection.merge(one,true);assert(selection.count==Capacity-1);selection.merge(one,false);assert(selection.count==Capacity);selection.merge(one,false);assert(selection.count==Capacity);
 selection.clear();assert(!selection.count&&tasks.count==Capacity);
 unsigned seen[Capacity]{};
 auto visit=[&](int index,Lease&){++seen[index];return true;};
 for(int frame=800;frame<808;++frame){
  tasks.service(frame,visit);tasks.service(frame,visit);
  assert(tasks.attempts==FrameAttempts);
 }
 for(unsigned n:seen)assert(n==1);
 auto b=a;b.id=1;b.pointer=0x10000;
 assert(tasks.begin(b,Intent::Attack,42,0x1234,808)&&tasks.count==Capacity);
 assert(tasks.slots[0].intent==Intent::Attack);
 tasks.release(0);assert(tasks.count==Capacity-1);tasks.release(0);assert(tasks.count==Capacity-1);
 tasks.clear();assert(!tasks.count&&tasks.attemptFrame==-1);
 // Runtime may wake several times within one logic frame. No-send work
 // must not repeatedly read the same cohort before the frame advances.
 assert(tasks.begin(a,Intent::Attack,42,0x1234,900));
 int observed=0;auto idleVisit=[&](int,Lease&){++observed;return false;};
 for(int n=0;n<10;++n)tasks.service(900,idleVisit);
 assert(observed==1&&tasks.visited==Capacity);
 tasks.service(901,idleVisit);assert(observed==2);
}

