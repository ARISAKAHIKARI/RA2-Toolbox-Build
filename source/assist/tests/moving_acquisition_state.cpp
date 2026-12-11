#include "../source/moving_acquisition_state.h"
#include <cassert>
#include <cstdio>
int main(){
 using namespace movingacquisition;
 Observation o{};o.pointer=0x10000;o.id=10;o.revision=1;o.destination=0x20000;o.cell=12020;
 State s;
 assert(!s.observe(o,1,10));assert(s.observe(o,1,11));
 s.nextScan=18;assert(!s.observe(o,1,12));assert(s.observe(o,2,12)); // setting invalidates deadline
 o.target=0x30000;o.targetID=30;o.passive=false;
 assert(!s.observe(o,2,13)); // unknown/manual target
 o.passive=true;assert(s.observe(o,2,14));
 s.submitted(0x40000,40,14);
 assert(!s.observe(o,2,15));assert(s.pending);
 o.target=0x40000;o.targetID=40;o.passive=false;
 assert(s.observe(o,2,16));assert(s.owned(o)&&!s.pending);
 o.revision++;assert(!s.observe(o,2,17));assert(!s.owned(o));
 assert(!s.observe(o,2,18)); // no transfer just because a manual revision advanced
 o.target=0;o.targetID=0;assert(s.observe(o,2,19));
 s.submitted(0x50000,50,19);
 assert(!s.observe(o,2,138));assert(s.pending);
 assert(!s.observe(o,2,139));assert(!s.pending);
 assert(!s.observe(o,2,168));assert(s.observe(o,2,169));
 s.submitted(0x50000,50,169);
 o.cell++;assert(!s.observe(o,2,170));assert(!s.pending);
 assert(s.observe(o,2,171));
 o.pointer=0x60000;assert(!s.observe(o,2,172));assert(!s.owned(o));
 assert(!s.observe(o,2,1)); // frame reset
 std::puts("PASS actual moving acquisition state: route, revision, pending target and retry");
}
