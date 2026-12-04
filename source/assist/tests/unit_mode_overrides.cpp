#include "../source/unit_mode_policy.h"
#include "../source/native_magnetron_policy.h"
#include "../source/pointer_intent.h"
#include <cassert>
#include <iostream>
int main(){
 using namespace unitmodes;
 Overrides modes;
 const Identity a{0x10000,101},b{0x20000,102},reused{0x10000,103};
 PanelState panel;panel.match=9;panel.receipt=2;panel.tick=1000;assert(panel.selection.add(a));
 Cohort selected;assert(selected.add(a));
 assert(panelCohortCurrent(panel,9,selected,1299,300));
 assert(!panelCohortCurrent(panel,9,selected,1301,300)&&panelCohortCurrent(panel,9,selected,1301,550));
 assert(!panelCohortCurrent(panel,9,selected,1551,550)&&!panelCohortCurrent(panel,10,selected,1000,550));
 selected={};assert(selected.add(reused));assert(!panelCohortCurrent(panel,9,selected,1001,550));
 assert(modes.mode(a,1,1)==Mixed);
 assert(modes.set(a,1,1,Infinite)&&modes.set(b,1,1,Normal));
 assert(modes.hasInfinite()&&!modes.hasDrop());
 assert(infiniteEnabled(modes.mode(a,1,1),false));
 assert(!infiniteEnabled(modes.mode(b,1,1),true));
 assert(!dropEnabled(modes.mode(b,1,1),true));
 assert(modes.set(b,1,1,Drop)&&modes.hasDrop());
 assert(!infiniteEnabled(modes.mode(b,1,1),false)&&dropEnabled(modes.mode(b,1,1),false));
 assert(!infiniteEnabled(Drop,true)&&!infiniteEnabled(Drop,true,true));
 assert(pureDropMode(Drop,false)&&pureDropMode(Drop,true));
 assert(!pureDropMode(Infinite,true)&&!pureDropMode(Combined,true));
 assert(infiniteEnabled(Mixed,true,false)&&!infiniteEnabled(Mixed,true,true));
 assert(pureDropMode(Mixed,true)&&!pureDropMode(Mixed,false));
 assert(infiniteEnabled(Infinite,true,true)&&infiniteEnabled(Combined,true,true));
 assert(modes.mode(reused,1,1)==Mixed&&modes.mode(a,2,1)==Mixed&&modes.mode(a,1,2)==Mixed);
 modes.prune([&](const Entry&e){return e.unit.id==b.id;});
 assert(modes.size()==1&&modes.hasDrop()&&!modes.hasInfinite()&&modes.at(0).unit.id==b.id);
 assert(modes.set(b,1,1,Normal)&&!modes.hasInfinite()&&!modes.hasDrop());
 assert(modes.set(b,1,1,Combined)&&modes.hasInfinite()&&modes.hasDrop());
 assert(infiniteEnabled(Combined,false)&&dropEnabled(Combined,false,false)&&!dropEnabled(Combined,true,true));
 assert(dropEnabled(Drop,false,true)&&!dropEnabled(Infinite,true,false));
 assert(modes.set(b,1,1,Normal)&&!modes.hasInfinite()&&!modes.hasDrop());
 assert(displayMode(Mixed,true,false)==Infinite&&displayMode(Normal,true,true)==Normal);
 assert(mergeMode(Infinite,Drop,1)==Mixed&&mergeMode(Mixed,Drop,2)==Mixed);
 Overrides stances;assert(stances.set(a,1,1,AttackStance)&&stances.set(b,1,1,HarmlessStance));
 assert(stances.hasMode(AttackStance)&&stances.mode(b,1,1)==HarmlessStance&&modes.mode(b,1,1)==Normal);
 auto*state=stances.findMutable(a,1,1);assert(state);state->manual=77;state->manualWait=true;
 assert(stances.mode(a,1,1)==AttackStance&&stances.find(a,1,1)->manual==77);
 assert(stanceMission(AttackStance)==5&&stanceMission(AreaGuardStance)==11&&stanceMission(HarmlessStance)==23);
 assert(stanceIdle(5,-1,false,false)&&!stanceIdle(2,-1,false,true)&&!stanceIdle(5,29,false,false)&&!stanceIdle(25,-1,false,false));
 assert(!stanceIdle(1,-1,true,false)&&nativeStance(5,11)==AreaGuardStance);
 assert(panelAttackMayExecute(5,-1,false,false)&&panelAttackMayExecute(0,-1,false,false));
 assert(panelAttackMayExecute(11,1,false,false)&&panelAttackMayExecute(1,-1,false,false));
 assert(!panelAttackMayExecute(2,-1,false,false)&&!panelAttackMayExecute(5,2,false,false));
 assert(panelAttackMayExecute(2,-1,false,true)&&!panelAttackMayExecute(2,-1,true,true));
 assert(!panelAttackMayExecute(1,-1,true,false)&&panelAttackMayExecute(5,-1,true,false));
 assert(!panelAttackMayExecute(29,-1,false,true)&&!panelAttackMayExecute(5,29,false,true));
 assert(stanceNativeAttack(1,-1,true)&&stanceNativeAttack(1,1,true));
 assert(!stanceNativeAttack(1,-1,false)&&!stanceNativeAttack(2,-1,true)&&!stanceNativeAttack(1,29,true));
 using namespace assist::pointerinput;
 assert(observedDeselect(FollowNative,RightClick|PerFeatureMouse,true,false));
 assert(!observedDeselect(FollowNative,RightClick|PerFeatureMouse,false,false));
 assert(!observedDeselect(FollowNative,RightClick,true,true));
 assert(!observedDeselect(FollowNative,RightClick|NativeForced,true,false));
 assert(!observedDeselect(FollowNative,RightClick|Shift,true,false));
 assert(!observedDeselect(Enhanced,RightClick,true,false));
 // A guard acquisition can already be queued or executing by the time
 // the persistent magnetic controller observes the actor.
 assert(magneticStanceAcquisition(5,-1,true,false));
 assert(magneticStanceAcquisition(11,-1,true,false));
 assert(magneticStanceAcquisition(5,1,true,false));
 assert(magneticStanceAcquisition(11,1,true,false));
 assert(magneticStanceAcquisition(1,-1,true,false));
 assert(!magneticStanceAcquisition(1,-1,false,false));
 assert(!magneticStanceAcquisition(11,1,true,true));
 assert(!magneticStanceAcquisition(2,-1,true,false));
 assert(!magneticStanceAcquisition(11,29,true,false));
 assert(!magneticStanceAcquisition(23,-1,true,false));
 assert(!nativeAutomaticSource(2,-1,29,false,false)&&!nativeAutomaticSource(1,-1,29,false,false));
 assert(nativeAutomaticSource(1,-1,29,true,false)&&nativeAutomaticSource(25,-1,-1,false,false)&&nativeAutomaticSource(1,-1,-1,false,true));
 assert(!nativeAutomaticSource(1,-1,-1,false,false));
 // Combo manual ownership takes precedence over an old committed loop,
 // Guard transition, and a queued Attack/AttackMove.
 assert(!nativeAutomaticSource(1,-1,29,true,false,true));
 assert(!nativeAutomaticSource(5,-1,-1,false,false,true));
 assert(!nativeAutomaticSource(11,1,-1,false,false));
 assert(!nativeAutomaticSource(25,29,29,true,false));
 assert(!nativeAutomaticSource(2,-1,29,false,false));
 assert(nativeAutomaticSource(1,-1,29,true,false));
 assert(nativeAutomaticSource(1,-1,29,false,true,true));
 // An allocated but empty PlanningToken must not disable persistent stance.
 assert(!planningPathBlocks(0,-1,-1,-1));
 assert(planningPathBlocks(4,0,-1,-1));
 assert(planningPathBlocks(4,-1,3,1));
 assert(planningPathBlocks(1,-1,-1,-1));
 assert(planningPathBlocks(-1,-1,-1,-1));
 assert(planningPathBlocks(0,0,-1,-1));
 assert(planningPathBlocks(0,-1,1,0));
 assert(committedPatrol(4,-1,3,1));
 assert(!committedPatrol(0,-1,0,-1)&&!committedPatrol(4,0,4,0)&&!committedPatrol(4,-1,2,0));
 assert(combinedManualStillActive(1,-1,-1,false,true));
 assert(combinedManualStillActive(5,1,-1,false,false));
 assert(combinedManualStillActive(5,-1,-1,true,false));
 assert(combinedManualStillActive(2,-1,29,false,false));
 assert(combinedManualStillActive(2,-1,-1,false,true));
 assert(!combinedManualStillActive(5,-1,-1,false,true));
 assert(dropEnabled(Combined,false,nativeAutomaticSource(1,-1,29,true,false,true)));
 assert(!dropEnabled(Combined,false,nativeAutomaticSource(1,-1,29,true,false,false)));
 using R=ResumeAction;
 assert(decideNativeResume(false,true,false,false,false,false,true,false)==R::Wait);
 assert(decideNativeResume(true,true,true,false,false,false,true,false)==R::Wait);
 assert(decideNativeResume(true,true,true,false,true,false,false,false)==R::Finish);
 assert(decideNativeResume(true,true,false,false,false,false,true,false)==R::Restore);
 assert(decideNativeResume(true,true,false,false,false,true,true,false)==R::Finish);
 assert(decideNativeResume(true,true,false,true,false,false,true,false)==R::Finish);
 assert(decideNativeResume(true,true,false,false,false,false,true,true)==R::Finish);
 Cohort c,d;assert(c.add(a)&&c.add(b)&&d.add(b)&&d.add(a)&&c.same(d));
 Cohort e;assert(e.add(a)&&e.add({0x30000,103})&&!c.same(e)); // same count, different members
 assert(!d.add(a)&&!d.same(c));
 modes.clear();assert(!modes.size()&&!modes.hasInfinite()&&!modes.hasDrop());
 std::cout<<"PASS unit magnetron independence, defaults, identity, pruning, mixed selection\n";
}
