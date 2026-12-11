#include "../source/moving_acquisition_state.h"
#include <cassert>
#include <cstdio>
using namespace movingacquisition;
int main(){
 State s;Observation a{};a.pointer=0x10000;a.id=1;a.type=0x20000;a.revision=2;a.destination=0x30000;a.cell=32031;
 const uint32_t flags=0x20000000u;
 assert(!s.observe(a,flags,10));assert(!s.observe(a,flags,10));assert(s.observe(a,flags,11));
 assert(s.due(11,flags));s.scanned(11,6);assert(!s.due(11,flags)&&!s.observe(a,flags,11));
 s.submitted(0x40000,20,11);assert(s.pending&&!s.ready);
 s.unavailable();assert(s.pending&&!s.due(11,flags));
 assert(!s.observe(a,flags,12));
 // Acknowledgement is only admitted on a subsequent frame with the same route.
 a.target=0x40000;a.targetID=20;assert(!s.observe(a,flags,12));assert(!s.owned(a));
 assert(!s.observe(a,flags,13)&&s.owned(a)&&!s.pending);
 assert(s.observe(a,flags,17)&&s.due(17,flags));
 s.scanned(17,6);s.submitted(0x50000,21,17);
 assert(!s.observe(a,flags|0x40000000u,18)&&s.pending); // no duplicate queue on option change
 a.target=0x50000;a.targetID=21;assert(s.observe(a,flags|0x40000000u,19)&&s.owned(a));
 // Manual input, morph/retype, or changed route invalidates old ownership.
 ++a.revision;assert(!s.observe(a,flags,20)&&!s.owned(a));assert(!s.observe(a,flags,21));
 a.passive=true;assert(s.observe(a,flags,22));
 a.type=0x22000;assert(!s.observe(a,flags,23));assert(!s.observe(a,flags,23));
 assert(s.observe(a,flags,24));s.scanned(24,6);s.submitted(0,0,24);
 // No response within the queue deadline: backoff, never invent ownership.
 assert(!s.observe(a,flags,143)&&s.pending);
 assert(!s.observe(a,flags,144)&&!s.pending&&!s.owned(a));
 assert(!s.observe(a,flags,173));assert(s.observe(a,flags,174));
 assert(!s.expired(773)&&s.expired(774));
 a.destination=0x32000;a.cell=33032;assert(!s.observe(a,flags,175));
 assert(!s.observe(a,flags,175));assert(s.observe(a,flags,176));
 std::puts("PASS moving acquisition: distinct frames, pending receipt, option changes, identity/manual/route changes, timeout and expiry");
}
