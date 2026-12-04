#include "../source/dolphin_event_policy.h"
#include <cassert>
#include <cstdio>
using namespace dolphinevent;
static Plan plan(){
 Plan p{};p.actor={0x20000,1};p.target={0x30000,2};p.house=0x40000;p.epoch=1;p.manual=8;
 p.cellPointer=0x50000;p.cellID=20024;p.submittedFrame=100;p.resumeTarget=2;p.resumeTargetTag=0x34;return p;
}
static Observation observation(const Plan&p){
 Observation o{};o.actor=p.actor;o.house=p.house;o.epoch=p.epoch;o.manual=p.manual;o.frame=p.submittedFrame;
 o.readable=o.sourceValid=o.targetValid=o.enabled=true;o.targetPointer=p.target.pointer;o.wave=Wave::None;return o;
}
int main(){
 assert(rearmRemaining(100,90,13)==3);
 assert(rearmRemaining(100,90,10)==0);
 assert(rearmRemaining(100,-1,3)==-1);
 assert(rearmRemaining(100,101,3)==-1);
 assert(prepareWindow(4,true)&&prepareWindow(80,true)&&!prepareWindow(3,false)&&!prepareWindow(-1,true));
 assert(prepareWindow(3,true)&&prepareWindow(0,true));
 assert(cellFireAdmitted(3,3)&&cellFireAdmitted(3,80)&&!cellFireAdmitted(3,0)&&!cellFireAdmitted(8,3));
 const auto p=plan();Task t;auto o=observation(p);
 assert(t.queued(p)&&!t.queued(p));assert(t.observe(o)==Action::Wait);
 o.frame+=1000;assert(t.observe(o)==Action::Wait); // no elapsed-time fake acknowledgement
 o.targetPointer=p.cellPointer;o.stillCellAttack=true;o.cellReceipt=Receipt::Applied;
 assert(t.observe(o)==Action::Reevaluate&&t.phase()==Phase::AwaitWave);
 o.wave=Wave::Matching;++o.frame;assert(t.observe(o)==Action::Wait&&t.phase()==Phase::WaveActive);
 o.enabled=false;o.targetValid=false;assert(t.observe(o)==Action::Wait); // do not cut off active wave
 o.wave=Wave::Unknown;assert(t.observe(o)==Action::Wait);
 o.wave=Wave::None;assert(t.observe(o)==Action::StopCellAttack);
 t.restoreQueued();assert(t.observe(o)==Action::Wait);
 o.restoreReceipt=Receipt::Applied;assert(t.observe(o)==Action::Finish&&!t.active());
 o=observation(p);assert(t.queued(p));o.manual++;assert(t.observe(o)==Action::Cancel&&!t.active());
 o=observation(p);assert(t.queued(p));o.cellReceipt=Receipt::Rejected;assert(t.observe(o)==Action::Finish);
 o=observation(p);assert(t.queued(p));o.stillCellAttack=true;o.targetPointer=p.cellPointer;o.cellReceipt=Receipt::Applied;
 o.wave=Wave::Matching;assert(t.observe(o)==Action::Wait);
 o.wave=Wave::None;++o.frame;o.rearm=60;assert(t.observe(o)==Action::Reevaluate);
 assert(t.observe(o)==Action::Reevaluate);t.release();assert(t.observe(o)==Action::RestoreIntent);
 t.restoreQueued();o.restoreReceipt=Receipt::Rejected;assert(t.observe(o)==Action::RestoreIntent);
 t.restoreQueued();o.otherIntent=true;assert(t.observe(o)==Action::Cancel);
 o=observation(p);assert(t.queued(p));o.actor.id++;assert(t.observe(o)==Action::Cancel);
 o=observation(p);assert(t.queued(p));o.stillCellAttack=true;o.targetPointer=p.cellPointer;o.cellReceipt=Receipt::Applied;
 o.wave=Wave::Foreign;assert(t.observe(o)==Action::Cancel);
 auto path=p;path.plannedPath=true;assert(!t.queued(path)); // native waypoint graph not reconstructed blindly
 std::puts("PASS native cell handoff, receipt, wave lifetime, manual priority and restore policy");
}
