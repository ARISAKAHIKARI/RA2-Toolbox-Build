#include "../source/child_control_policy.h"
#include <cassert>
using namespace assist::childcontrol;
int main(){
 Identity a{1,2,3,4,5,6,7,Kind::CarrierAircraft};
 Observation o{};o.identity=a;o.available=o.eligible=o.sessionAllowed=true;
 Lease l;assert(l.begin(a,Intent::Move,1001,0,100));
 assert(l.observe(o,100)==Decision::Submit);l.submitted(100);
 assert(l.observe(o,100)==Decision::Wait);
 assert(l.observe(o,101)==Decision::Submit);l.submitted(101);
 o.matching=true;assert(l.observe(o,102)==Decision::Wait);
 o.matching=false;assert(l.observe(o,103)==Decision::Submit);
 l.clear();o.network=true;assert(l.begin(a,Intent::Attack,42,0x1234,200));
 assert(l.observe(o,200)==Decision::Submit);l.submitted(200);
 for(int frame=201;frame<=203;++frame)assert(l.observe(o,frame)==Decision::Wait);
 assert(l.observe(o,204)==Decision::Submit);l.submitted(204);
 o.matching=true;assert(l.observe(o,205)==Decision::Wait);
 o.matching=false;assert(l.observe(o,206)==Decision::Submit);l.submitted(206);
 o.available=false;assert(l.observe(o,210)==Decision::Wait);
 o.available=true;assert(l.observe(o,210)==Decision::Submit);
 o.hasAmmo=false;assert(l.observe(o,211)==Decision::Release);o.hasAmmo=true;
 l.clear();o.network=false;assert(l.begin(a,Intent::Move,1001,0,300));
 for(int frame=300;frame<300+Lease::MaxSends;++frame){
  assert(l.observe(o,frame)==Decision::Submit);l.submitted(frame);
 }
 assert(l.observe(o,300+Lease::MaxSends)==Decision::Release);
 l.clear();assert(l.begin(a,Intent::Move,1001,0,600));
 assert(l.observe(o,600+Lease::MaxDurationFrames)==Decision::Release);
 l.clear();assert(l.begin(a,Intent::Move,1001,0,700));
 o.identity.parentId++;assert(l.observe(o,700)==Decision::Release);
 o.identity=a;o.sessionAllowed=false;assert(l.observe(o,701)==Decision::Release);
}
