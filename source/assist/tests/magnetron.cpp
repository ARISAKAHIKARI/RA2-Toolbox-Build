#include "fixtures/magnetic_threat_fixture.h"
#include <cassert>
#include <memory>
#include <iostream>
using namespace assist;using namespace assist::planner;
int main(){
 auto data=std::make_unique<World>();auto&w=*data;Planner p;w.match=1;w.frame=1;w.count=8;w.intentCount=1;
 auto&a=w.actors[0];a.id=10;a.kind=2;a.flags=Own;a.x=a.y=5000;a.range=2048;a.mission=2;a.queued=-1;a.rearmStart=-1;
 a.weapons[0]={2048,256,GroundWeapon|MagneticWeapon|LocomotorWeapon,0x7FF};w.intents[0]={10,30030,0,MagnetronMove};
 for(int i=1;i<8;++i){auto&e=w.actors[i];e.id=20+i;e.kind=2;e.flags=Enemy;e.cost=100*i;e.x=5500;e.y=5100;}
 w.actors[7].flags|=Airborne;w.actors[6].flags|=Manipulated;w.actors[5].kind=3;w.actors[4].flags|=Organic;
 w.actors[3].flags|=Protected;w.actors[2].armor=7;a.weapons[0].armorMask&=~(1u<<7);
 assert(magneticfixture::step(p,w,AdvancedInput,200,300,90).empty());++w.frame;
 auto orders=magneticfixture::step(p,w,MagnetronInput,200,300,90);assert(orders.size()==1&&orders[0].purpose==3&&orders[0].target==21);p.accepted(orders[0],w.frame);
 // A current attack has not necessarily lifted anything. Don't change/reset it
 // while its native shot is pending, even if a more valuable unit appears.
 a.target=21;w.actors[2].armor=0;++w.frame;assert(magneticfixture::step(p,w,MagnetronInput,200,300,90).empty());
 // Ownership blocks other magnets immediately, but this one must wait
 // for a strictly positive height relative to ground/deck.
 a.rearmStart=w.frame;a.rearmDuration=10;a.liftTarget=21;
 w.actors[1].flags|=Manipulated;
 ++w.frame;assert(magneticfixture::step(p,w,MagnetronInput,200,300,90).empty());
 a.liftHeight=1;++w.frame;orders=magneticfixture::step(p,w,MagnetronInput,200,300,90);assert(orders.size()==1&&orders[0].target==22);
 p.accepted(orders[0],w.frame);
 // Two magnets may attack the same ground target, no reservation.
 p.reset();w.frame=200;w.intentCount=2;w.count=9;w.actors[1].flags=Enemy;
 a.target=0;a.liftTarget=0;a.liftHeight=0;w.actors[2].flags=Protected;
 auto&second=w.actors[8];second=a;second.id=11;w.intents[1]={11,31031,0,MagnetronMove,IntentGlobal|intentStanceFlags(unitmodes::GuardStance)};w.intents[0].global=IntentGlobal|intentStanceFlags(unitmodes::GuardStance);
 orders=magneticfixture::step(p,w,MagnetronInput,200,300,90);assert(orders.size()==2&&orders[0].target==21&&orders[1].target==21);
 for(auto&o:orders)p.accepted(o,w.frame);
 a.target=second.target=21;
 ++w.frame;assert(magneticfixture::step(p,w,MagnetronInput,200,300,90).empty());
 // First magnet attaches at ground level. Only the second rotates.
 a.liftTarget=21;w.actors[1].flags|=Manipulated;w.actors[2].flags=Enemy;
 ++w.frame;orders=magneticfixture::step(p,w,MagnetronInput,200,300,90);assert(orders.size()==1&&orders[0].unit==11&&orders[0].target==22);p.accepted(orders[0],w.frame);
 // Physical lift permits the owner to rotate even while rearm is running.
 a.liftHeight=1;++w.frame;orders=magneticfixture::step(p,w,MagnetronInput,200,300,90);assert(orders.size()==1&&orders[0].unit==10&&orders[0].target==22);p.accepted(orders[0],w.frame);
 // Both magnets have the same right to the next free target.
 a.liftTarget=0;a.liftHeight=0;a.target=second.target=22;second.liftTarget=22;second.liftHeight=1;
 w.actors[1].flags=Enemy;w.actors[2].flags=Enemy|Manipulated;
 ++w.frame;orders=magneticfixture::step(p,w,MagnetronInput,200,300,90);assert(orders.size()==2&&orders[0].target==21&&orders[1].target==21);
 a.manualVersion=1;++w.frame;magneticfixture::step(p,w,MagnetronInput,200,300,90);assert(p.hasJobs());
 w.intentCount=0;++w.frame;assert(magneticfixture::step(p,w,MagnetronInput,200,300,90).empty()&&!p.hasJobs());
 a.liftTarget=0;a.liftHeight=0;w.intents[0].global=0;
 // Native Attack is allowed beyond firing range and inside minimum range.
 for(int offset:{128,2304}){
  p.reset();w.frame=300;w.count=2;w.intentCount=1;a.manualVersion=0;a.target=0;a.mission=5;a.queued=-1;a.x=a.y=5000;a.rearmStart=-1;a.rearmDuration=0;
  auto&e=w.actors[1];e.flags=Enemy;e.x=a.x+offset;e.y=a.y;
  orders=magneticfixture::step(p,w,MagnetronInput,200,300,90);assert(orders.size()==1&&orders[0].mission==1&&orders[0].target==e.id&&!orders[0].destination);p.accepted(orders[0],w.frame);
  a.target=e.id;a.mission=1;a.queued=-1;
  // Continuous motion past the old 45-frame and configured 90-frame deadlines
  // must not generate replacement orders or count an unobserved shot.
  for(int n=0;n<120;++n){++w.frame;a.x+=20;e.x+=20;assert(magneticfixture::step(p,w,MagnetronInput,200,300,90).empty());}
  assert(!p.magnetUnverified&&!p.magnetShots);
 }
 // No eligible target remains; resume the explicit route instead of idling.
 p.reset();++w.frame;w.actors[1].x=a.x+3000;orders=magneticfixture::step(p,w,MagnetronInput,200,300,90);
 assert(orders.size()==1&&orders[0].mission==2&&orders[0].destination==30030&&!orders[0].target);
 // A stationary Attack outside either boundary must leave the wait state.
 // Global mode uses the same pursuit moves, and returns to Attack on entry.
 for(int offset:{128,2304}){p.reset();w.frame=600;w.count=2;w.intentCount=1;w.intents[0].global=IntentGlobal|intentStanceFlags(unitmodes::AttackStance);
  a.x=a.y=5000;a.target=0;a.mission=5;a.queued=-1;a.destinationCell=0;a.rearmStart=-1;a.rearmDuration=0;
  auto&e=w.actors[1];e.x=a.x+offset;e.y=a.y;e.flags=Enemy;
  orders=magneticfixture::step(p,w,MagnetronInput,200,300,90);assert(orders.size()==1&&orders[0].mission==1);p.accepted(orders[0],w.frame);a.target=e.id;a.mission=1;a.queued=-1;
  for(int n=0;n<23;++n){++w.frame;assert(magneticfixture::step(p,w,MagnetronInput,200,300,90).empty());}
  ++w.frame;orders=magneticfixture::step(p,w,MagnetronInput,200,300,90);assert(orders.size()==1&&orders[0].mission==2&&orders[0].pursuit==e.id&&!orders[0].target);
  if(offset==128)assert(int(orders[0].destination%1000)*256+128<a.x);p.accepted(orders[0],w.frame);a.mission=2;a.queued=-1;a.destinationCell=orders[0].destination;
  for(int n=0;n<12;++n){++w.frame;assert(magneticfixture::step(p,w,MagnetronInput,200,300,90).empty());}
  e.x=a.x+1024;++w.frame;orders=magneticfixture::step(p,w,MagnetronInput,200,300,90);assert(orders.size()==1&&orders[0].mission==1&&orders[0].target==e.id);
 }
 // Guard may acquire only targets already inside weapon range. If the
 // target leaves range, it restores Guard instead of pursuing it.
 {
  auto guardData=std::make_unique<World>();auto&gw=*guardData;Planner guard;
  gw.match=3;gw.frame=1;gw.count=2;gw.intentCount=1;
  auto&m=gw.actors[0];m.id=10;m.kind=2;m.flags=Own;m.x=m.y=5000;m.range=2048;m.mission=5;m.queued=-1;m.rearmStart=-1;
  m.weapons[0]={2048,0,GroundWeapon|MagneticWeapon|LocomotorWeapon,0x7ff};
  auto&v=gw.actors[1];v.id=21;v.kind=2;v.flags=Enemy;v.x=15000;v.y=5000;
  gw.intents[0]={10,30030,0,MagnetronMove,IntentGlobal|intentStanceFlags(unitmodes::GuardStance)};
  auto step=[&]{return magneticfixture::step(guard,gw,MagnetronInput,200,300,90);};
  assert(step().empty()&&guard.hasJobs());
  v.x=5500;++gw.frame;auto result=step();assert(result.size()==1&&result[0].mission==1&&result[0].target==v.id);
  guard.accepted(result[0],gw.frame);m.target=v.id;m.mission=1;m.queued=-1;
  v.x=10000;++gw.frame;result=step();
  assert(result.size()==1&&result[0].mission==5&&!result[0].target&&!result[0].pursuit);
 }
 // Area Guard follows only its native target. A native Attack that is
 // already outside weapon range is restored to Area Guard; an in-range native
 // target may fire, and a completed magnetic shot restores mission 11.
 {
  auto areaData=std::make_unique<World>();auto&aw=*areaData;Planner area;
  aw.match=4;aw.frame=1;aw.count=2;aw.intentCount=1;
  auto&m=aw.actors[0];m.id=10;m.kind=2;m.flags=Own;m.x=m.y=5000;m.range=2048;m.mission=11;m.queued=-1;m.rearmStart=-1;
  m.weapons[0]={2048,0,GroundWeapon|MagneticWeapon|LocomotorWeapon,0x7ff};
  auto&v=aw.actors[1];v.id=21;v.kind=2;v.flags=Enemy;v.x=15000;v.y=5000;m.target=v.id;
  aw.intents[0]={10,30030,0,MagnetronMove,IntentGlobal|intentStanceFlags(unitmodes::AreaGuardStance)};
  auto step=[&]{return magneticfixture::step(area,aw,MagnetronInput,200,300,90);};
  assert(step().empty()&&area.hasJobs());
  m.mission=2;m.queued=-1;++aw.frame;assert(step().empty()); // native Area Guard owns the approach
  m.mission=1;m.queued=-1;++aw.frame;auto result=step();
  assert(result.size()==1&&result[0].mission==11&&!result[0].target&&!result[0].pursuit);
  area.accepted(result[0],aw.frame);
  v.x=5500;m.mission=11;m.queued=-1;
  for(int n=0;n<11;++n){++aw.frame;assert(step().empty());} // accepted Area Guard restoration grace
  ++aw.frame;result=step();
  assert(result.size()==1&&result[0].mission==1&&result[0].target==v.id);
  area.accepted(result[0],aw.frame);m.mission=1;m.queued=-1;m.target=v.id;++aw.frame;assert(step().empty());
  m.liftTarget=v.id;m.liftHeight=0;v.flags|=Manipulated;++aw.frame;assert(step().empty());
  m.liftHeight=1;++aw.frame;result=step();
  assert(result.size()==1&&result[0].mission==11&&!result[0].target&&!result[0].pursuit);
  area.accepted(result[0],aw.frame);++aw.frame;assert(step().empty());
 }
 // Area Guard may select a different proven in-area winner without waiting
 // for the native mission to select it. No target-only special case.
 {
  auto areaData=std::make_unique<World>();auto&aw=*areaData;Planner area;
  aw.match=5;aw.frame=1;aw.count=2;aw.intentCount=1;
  auto&m=aw.actors[0];m.id=10;m.kind=2;m.flags=Own;m.x=m.y=5000;m.range=2048;m.mission=11;m.queued=-1;
  m.weapons[0]={2048,0,GroundWeapon|MagneticWeapon|LocomotorWeapon,0x7ff};
  auto&v=aw.actors[1];v.id=21;v.kind=2;v.flags=Enemy;v.x=5500;v.y=5000;
  aw.intents[0]={10,30030,0,MagnetronMove,IntentGlobal|intentStanceFlags(unitmodes::AreaGuardStance)};
  auto first=magneticfixture::step(area,aw,MagnetronInput,200,300,90);
  assert(first.size()==1&&first[0].mission==1&&first[0].target==21);
 }
 // An unset/Sleep mission is not an implicit acquisition stance. Infinite
 // absorb must not turn it into Attack, Guard, or Area Guard.
 {
  auto idleData=std::make_unique<World>();auto&iw=*idleData;Planner idlePlanner;
  iw.match=6;iw.frame=1;iw.count=2;iw.intentCount=1;
  auto&m=iw.actors[0];m.id=10;m.kind=2;m.flags=Own;m.x=m.y=5000;m.range=2048;m.mission=0;m.queued=-1;m.rearmStart=-1;
  m.weapons[0]={2048,0,GroundWeapon|MagneticWeapon|LocomotorWeapon,0x7ff};
  auto&v=iw.actors[1];v.id=21;v.kind=2;v.flags=Enemy;v.x=5500;v.y=5000;
  iw.intents[0]={10,30030,0,MagnetronMove,IntentGlobal};
  assert(magneticfixture::step(idlePlanner,iw,MagnetronInput,200,300,90).empty()&&!idlePlanner.hasJobs());
 }
 // Persistent Attack selected during movement. The intent exists but is
 // suspended, then the first ready frame must acquire without a manual shot.
 {
  auto data=std::make_unique<World>();auto&sw=*data;Planner suspended;
  sw.match=7;sw.frame=1;sw.count=2;sw.intentCount=1;
  auto&m=sw.actors[0];m.id=10;m.kind=2;m.flags=Own;m.x=m.y=5000;m.range=2048;m.mission=2;m.queued=-1;
  m.weapons[0]={2048,0,GroundWeapon|MagneticWeapon|LocomotorWeapon,0x7ff};
  auto&v=sw.actors[1];v.id=21;v.kind=2;v.flags=Enemy;v.x=5500;v.y=5000;
  sw.intents[0]={10,30030,0,MagnetronMove,IntentGlobal|intentStanceFlags(unitmodes::AttackStance)|IntentSuspended};
  for(int n=0;n<20;++n){assert(magneticfixture::step(suspended,sw,MagnetronInput,200,300,90).empty());++sw.frame;}
  m.mission=5;m.queued=-1;sw.intents[0].global=IntentGlobal|intentStanceFlags(unitmodes::AttackStance);
  auto first=magneticfixture::step(suspended,sw,MagnetronInput,200,300,90);
  assert(first.size()==1&&first[0].mission==1&&first[0].target==21);
  suspended.accepted(first[0],sw.frame);
  ++sw.frame;sw.intents[0].global|=IntentSuspended;
  assert(magneticfixture::step(suspended,sw,MagnetronInput,200,300,90).empty()&&suspended.hasJobs());
 }
 // Single-target infinite rotation: no fixed avoidance after landing.
 // Exercise both explicit and global intent paths for three complete cycles.
 for(unsigned global:{0u,1u}){
  auto cycleData=std::make_unique<World>();auto&cw=*cycleData;Planner cycle;
  cw.match=1;cw.frame=1;cw.count=2;cw.intentCount=1;
  auto&m=cw.actors[0];m.id=10;m.kind=2;m.flags=Own;m.x=m.y=5000;m.range=2048;m.mission=5;m.queued=-1;m.rearmStart=-1;
  m.weapons[0]={2048,0,GroundWeapon|MagneticWeapon|LocomotorWeapon,0x7ff};
  // This rotation fixture is stationary at its explicit route goal.
  cw.intents[0]={10,19019,0,MagnetronMove,global?(IntentGlobal|intentStanceFlags(unitmodes::GuardStance)):0u};
  auto&v=cw.actors[1];v.id=21;v.kind=2;v.flags=Enemy;v.x=5500;v.y=5000;
  auto next=[&](){return magneticfixture::step(cycle,cw,MagnetronInput,200,300,90);};
  for(int repeat=0;repeat<3;++repeat){
   auto result=next();assert(result.size()==1&&result[0].mission==1&&result[0].target==v.id);
   cycle.accepted(result[0],cw.frame);m.target=v.id;m.mission=1;m.queued=-1;
   m.liftTarget=v.id;m.liftHeight=0;v.flags=Enemy|Manipulated;
   ++cw.frame;assert(next().empty());
   ++cw.frame;assert(next().empty()); // actual attachment still on the ground
   m.liftHeight=1;++cw.frame;result=next();
   assert(result.size()==1&&result[0].mission==5&&!result[0].target);
   cycle.accepted(result[0],cw.frame);
   ++cw.frame;assert(next().empty()); // queued Idle is not another shot
   m.liftTarget=0;m.liftHeight=0;m.target=0;m.mission=5;m.queued=-1;
   v.flags=Enemy|Airborne|Manipulated;++cw.frame;assert(next().empty());
   v.flags=Enemy|Airborne;++cw.frame;assert(next().empty());
   v.flags=Enemy|Manipulated;++cw.frame;assert(next().empty());
   v.flags=Enemy;++cw.frame; // first eligible observation, not 30-120 frames later
  }
  assert(cycle.magnetShots==3);
 }
 // A persistent Attack must survive a short target observation gap and wait
 // through a native cooldown longer than the configured stalled-shot budget.
 {
  auto data=std::make_unique<World>();auto&frame=*data;Planner rearming;
  frame.match=3;frame.frame=100;frame.count=2;frame.intentCount=1;
  auto&magnet=frame.actors[0];magnet.id=10;magnet.flags=Own;magnet.kind=2;
  magnet.x=magnet.y=5000;magnet.mission=5;magnet.queued=-1;magnet.range=2048;
  magnet.weapons[0]={2048,0,GroundWeapon|MagneticWeapon|LocomotorWeapon,0x7ff};
  frame.intents[0]={10,30030,0,MagnetronMove,IntentGlobal|intentStanceFlags(unitmodes::GuardStance)};
  auto&enemy=frame.actors[1];enemy.id=21;enemy.flags=Enemy;
  enemy.kind=2;enemy.x=5500;enemy.y=5000;
  auto step=[&]{return magneticfixture::step(rearming,frame,MagnetronInput,200,300,45);};
  auto first=step();assert(first.size()==1&&first[0].target==21);
  rearming.accepted(first[0],frame.frame);
  magnet.target=21;magnet.mission=1;magnet.queued=-1;magnet.rearmStart=80;magnet.rearmDuration=140;
  frame.count=1;++frame.frame;
  assert(step().empty()&&rearming.magnetUnverified==0);
  frame.count=2;
  for(++frame.frame;frame.frame<=220;++frame.frame){
   assert(step().empty()&&rearming.magnetUnverified==0);
  }
  magnet.liftTarget=21;magnet.liftHeight=1;enemy.flags|=Manipulated;
  const auto release=step();
  assert(rearming.magnetShots==1&&release.size()==1&&release[0].mission==5);
 }
 // A queued Attack can stay active without a beam ever attaching. Prefer a
 // second viable target, or clear the stale native Attack before retrying.
 for(bool alternate:{false,true}){
  auto data=std::make_unique<World>();auto&frame=*data;Planner stalled;
  frame.match=2;frame.frame=100;frame.count=alternate?3:2;frame.intentCount=1;
  auto&magnet=frame.actors[0];magnet.id=10;magnet.flags=Own;magnet.kind=2;magnet.x=magnet.y=5000;magnet.mission=5;magnet.queued=-1;magnet.range=2048;
  magnet.weapons[0]={2048,0,GroundWeapon|MagneticWeapon|LocomotorWeapon,0x7ff};frame.intents[0]={10,30030,0,MagnetronMove,IntentGlobal|intentStanceFlags(unitmodes::GuardStance)};
  for(int i=1;i<frame.count;++i){auto&enemy=frame.actors[i];enemy.id=20+i;enemy.flags=Enemy;enemy.kind=2;enemy.x=5500;enemy.y=5000;enemy.cost=1200/i;}
  auto step=[&]{return magneticfixture::step(stalled,frame,MagnetronInput,200,300,90);};
  auto result=step();assert(result.size()==1&&result[0].target==21);stalled.accepted(result[0],frame.frame);
  magnet.target=21;magnet.mission=1;magnet.queued=-1;
  magnet.rearmStart=-1;magnet.rearmDuration=140; // A stopped timer does not extend the retry budget.
  for(int i=0;i<89;++i){++frame.frame;assert(step().empty());}
  ++frame.frame;result=step();assert(result.size()==1&&stalled.magnetUnverified==1&&stalled.magnetShots==0);
  if(alternate){assert(result[0].mission==1&&result[0].target==22);continue;}
  assert(result[0].mission==5&&!result[0].target);stalled.accepted(result[0],frame.frame);
  ++frame.frame;assert(step().empty());
  ++frame.frame;magnet.target=0;magnet.mission=5;magnet.queued=-1;result=step();
  assert(result.size()==1&&result[0].mission==1&&result[0].target==21);
 }
 // Basic armor / AA / AG / minimum range checks use the selected elite profile.
 Actor src{},t{};src.weapons[0]={2048,256,GroundWeapon,1u<<3};t.armor=3;t.kind=2;
 assert(canTarget(src,t,512*512,false));assert(!canTarget(src,t,128*128,false));
 t.flags=Airborne;assert(!canTarget(src,t,512*512,false));src.weapons[1]={1024,0,AirWeapon,1u<<3};assert(canTarget(src,t,512*512,false));
 t.armor=4;assert(!canTarget(src,t,512*512,false));t.armor=11;assert(!canTarget(src,t,512*512,false));
 std::cout<<"PASS: independent magnetron intents, actual cooldown and lift, pending-shot preservation, ground/organic/armor filtering, independent acquisition, physical lift, movement resume, manual cancellation and basic weapon compatibility\n";
}
