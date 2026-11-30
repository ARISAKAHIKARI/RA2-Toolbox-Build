#include "../source/unit_mode_policy.h"
#include <cassert>
#include <iostream>
int main(){
 using namespace unitmodes;
 Overrides modes;
 const Identity a{0x10000,101},b{0x20000,102},reused{0x10000,103};
 assert(modes.mode(a,1,1)==Mixed);
 assert(modes.set(a,1,1,Infinite)&&modes.set(b,1,1,Normal));
 assert(modes.hasInfinite()&&!modes.hasDrop());
 assert(infiniteEnabled(modes.mode(a,1,1),false));
 assert(!infiniteEnabled(modes.mode(b,1,1),true));
 assert(!dropEnabled(modes.mode(b,1,1),true));
 assert(modes.set(b,1,1,Drop)&&modes.hasDrop());
 assert(infiniteEnabled(modes.mode(b,1,1),false)&&dropEnabled(modes.mode(b,1,1),false));
 assert(modes.mode(reused,1,1)==Mixed&&modes.mode(a,2,1)==Mixed&&modes.mode(a,1,2)==Mixed);
 modes.prune([&](const Entry&e){return e.unit.id==b.id;});
 assert(modes.size()==1&&modes.hasDrop()&&modes.at(0).unit.id==b.id);
 assert(modes.set(b,1,1,Normal)&&!modes.hasInfinite()&&!modes.hasDrop());
 assert(modes.set(b,1,1,Combined)&&modes.hasInfinite()&&modes.hasDrop());
 assert(infiniteEnabled(Combined,false)&&dropEnabled(Combined,false,false)&&!dropEnabled(Combined,true,true));
 assert(dropEnabled(Drop,false,true)&&!dropEnabled(Infinite,true,false));
 assert(modes.set(b,1,1,Normal)&&!modes.hasInfinite()&&!modes.hasDrop());
 assert(displayMode(Mixed,true,false)==Infinite&&displayMode(Normal,true,true)==Normal);
 assert(mergeMode(Infinite,Drop,1)==Mixed&&mergeMode(Mixed,Drop,2)==Mixed);
 Cohort c,d;assert(c.add(a)&&c.add(b)&&d.add(b)&&d.add(a)&&c.same(d));
 Cohort e;assert(e.add(a)&&e.add({0x30000,103})&&!c.same(e)); // same count, different members
 assert(!d.add(a)&&!d.same(c));
 modes.clear();assert(!modes.size()&&!modes.hasInfinite()&&!modes.hasDrop());
 std::cout<<"PASS unit magnetron independence, defaults, identity, pruning, mixed selection\n";
}
