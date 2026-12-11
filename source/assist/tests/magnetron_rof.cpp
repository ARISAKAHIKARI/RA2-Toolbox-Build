#include "fixtures/magnetic_threat_fixture.h"
#include <cassert>
#include <iostream>
#include <memory>
using namespace assist;using namespace assist::planner;
int main(){
 auto wp=std::make_unique<World>();auto&w=*wp;Planner p;
 w.match=1;w.frame=1;w.count=3;w.intentCount=1;
 auto&a=w.actors[0];a.id=10;a.kind=2;a.flags=Own;a.x=a.y=5000;a.range=2048;a.rearmStart=0;a.mission=1;
 a.weapons[0]={2048,0,GroundWeapon|MagneticWeapon|LocomotorWeapon,0x7ff};
 w.intents[0]={10,30030,0,MagnetronMove};
 for(int i=1;i<3;i++){auto&t=w.actors[i];t.id=20+i;t.kind=2;t.flags=Enemy;t.x=5500;t.y=5050;t.cost=i==1?200:100;}
 auto step=[&](){return magneticfixture::step(p,w,MagnetronInput,200,300,90);};
 auto order=step();assert(order.size()==1&&order[0].target==21);p.accepted(order[0],w.frame);a.target=21;
 // A timer transition alone is not proof of a successful magnetic lift.
 ++w.frame;a.rearmDuration=40;assert(step().empty());
 ++w.frame;a.rearmStart=3;assert(step().empty());
 a.liftTarget=21;w.actors[1].flags|=Manipulated;a.liftHeight=0;
 ++w.frame;assert(step().empty());
 // The observed raised victim permits rotation while the engine owns ROF.
 a.liftHeight=1;++w.frame;order=step();assert(order.size()==1&&order[0].target==22);
 p.accepted(order[0],w.frame);a.target=22;
 a.liftTarget=0;a.liftHeight=0;w.actors[1].flags=Enemy;a.rearmStart=-1;
 ++w.frame;assert(step().empty());
 a.liftTarget=22;a.liftHeight=1;w.actors[2].flags|=Manipulated;
 ++w.frame;order=step();assert(order.size()==1&&order[0].target==21);
 p.accepted(order[0],w.frame);a.target=21;
 // A same-admission-frame attachment is visible in the next observation.
 a.liftTarget=21;a.liftHeight=1;w.actors[1].flags|=Manipulated;w.actors[2].flags=Enemy;
 a.rearmStart=w.frame;++w.frame;
 order=step();assert(order.size()==1&&order[0].target==22);
 // A lone eligible target is released, then reacquired once the victim is
 // positively available. Neither rearm timer nor the old target is cleared.
 p.reset();w.frame=100;w.count=2;a.rearmStart=0;a.target=a.liftTarget=0;a.liftHeight=0;
 a.mission=5;w.actors[1].flags=Enemy;
 order=step();assert(order.size()==1&&order[0].target==21);p.accepted(order[0],w.frame);
 a.target=21;a.mission=1;a.rearmStart=100;++w.frame;assert(step().empty());
 a.liftTarget=21;a.liftHeight=0;w.actors[1].flags|=Manipulated;++w.frame;assert(step().empty());
 a.liftHeight=1;++w.frame;order=step();assert(order.size()==1&&order[0].mission==5&&!order[0].target);
 p.accepted(order[0],w.frame);a.target=a.liftTarget=0;a.liftHeight=0;a.mission=5;w.actors[1].flags=Enemy;
 ++w.frame;order=step();assert(order.size()==1&&order[0].mission==1&&order[0].target==21);
 assert(a.rearmStart==100&&a.rearmDuration==40);
 std::cout<<"PASS: pending shot, physical lift despite native rearm, same-frame attachment and single-target fallback\n";
}
