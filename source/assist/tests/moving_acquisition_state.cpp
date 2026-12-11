#include "../source/moving_acquisition_state.h"
#include <cassert>
#include <cstdio>
using namespace movingacquisition;
static_assert(TypeBlocked==0xA0&&Held==0xAF,"reserved nonoverlapping receipt trace range");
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
 // The exact same queued Move can expose the target before the mission
 // settles. Record it, then repair only after a positive lost observation.
 State q;Observation b=a;b.revision=7;b.target=b.targetID=0;b.passive=false;b.queued=-1;
 assert(!q.observe(b,flags,100));assert(q.observe(b,flags,101));q.scanned(101,3);
 q.submitted(0x42000,82,101,12,6);
 b.queued=2;b.target=0x42000;b.targetID=82;
 assert(!q.observe(b,flags,102)&&q.owned(b)&&q.transition==Transition::TargetSeen);
 b.target=b.targetID=0;
 assert(!q.observe(b,flags,103)&&q.transition==Transition::TargetLost&&!q.pending);
 assert(!q.observe(b,flags,104));b.queued=-1;
 assert(q.observe(b,flags,105)&&q.due(105,flags));
 q.scanned(105,3);q.submitted(0x42000,82,105,12,6);
 q.unavailable();assert(q.pending);
 assert(!q.observe(b,flags,116)&&q.pending);
 assert(!q.observe(b,flags,117)&&!q.pending&&q.transition==Transition::Timeout);
 assert(!q.observe(b,flags,122));assert(q.observe(b,flags,123));
 std::puts("PASS moving acquisition: distinct frames, pending receipt, option changes, identity/manual/route changes, timeout and expiry");
}
