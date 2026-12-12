#include "../source/runtime_spikes.h"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace assist::runtimespike;
int main(){
 Timings<8> timing;
 assert(!timing.enter(2));
 timing.begin();
 assert(timing.enter(2));assert(!timing.enter(4)); // nested timing is not double counted
 timing.leave(2,10,2010);
 assert(timing.enter(2));timing.leave(2,3000,4000);
 assert(timing.enter(1));timing.leave(1,4000,8000);
 assert(timing.enter(6));timing.leave(6,8000,8100);
 Context c{};c.match=7;c.frame=42;c.tick=100;c.command=15;c.nativeTasks=120;
 auto peak=timing.peak(c,12000,1000000);
 assert(peak.totalUs==12000&&peak.unattributedUs==4900);
 assert(peak.top[0].stage==1&&peak.top[0].us==4000);
 assert(peak.top[1].stage==2&&peak.top[1].us==3000);
 assert(peak.top[2].stage==6&&peak.top[2].us==100);
 assert(peak.context.command==15&&peak.context.nativeTasks==120&&!peak.interrupted);
 assert(timing.enter(3));assert(timing.peak(c,20000,1000000).interrupted);
 timing.finish();
 assert(!timing.enter(3));timing.begin();assert(!timing.peak(c,1000,1000000).interrupted);
 assert(micros(1,0)==0&&micros(9000,1000000)==9000&&micros(UINT64_MAX,1)==UINT32_MAX);

 Windows windows;Report report{};unsigned publications=0;
 auto publish=[&](const Window&w){++publications;report.slots[w.serial%ReportSlots]=w;};
 auto record=[&](uint32_t at,uint32_t us){c.tick=at;windows.record(c,us,1000000,timing,publish);};
 record(100,3000);assert(!publications);
 record(102,4000);auto&w=report.slots[1];assert(publications==1&&w.calls==2&&w.slow4==1&&w.peak.totalUs==4000&&!w.sealed);
 timing.begin();assert(timing.enter(4));timing.leave(4,0,9000);
 c.frame=43;c.request=19;
 record(104,10000);assert(w.slow4==2&&w.slow8==1&&!w.slow16&&w.peak.top[0].stage==4&&w.peak.context.frame==43);
 record(105,6000);assert(w.peak.totalUs==10000&&w.slow4==3);
 record(106,16000);assert(w.slow4==4&&w.slow8==2&&w.slow16==1&&w.peak.totalUs==16000);
 record(800,2000);assert(w.calls==5); // fast callback updates private totals only
 record(1100,1000);assert(w.sealed&&w.calls==6&&w.observed==800);
 // New match seals independently of wall time; it cannot inherit a peak.
 c.match=8;record(1105,7000);const auto&newMatch=report.slots[3];assert(newMatch.slow4==1&&newMatch.match==8&&newMatch.peak.context.match==8);
 c.match=9;record(0xfffffff0u,8000);record(20,9000);
 auto&wrap=report.slots[4];assert(wrap.slow4==2&&wrap.peak.totalUs==9000&&!wrap.sealed);
 record(1000,1000);assert(wrap.sealed);
 // Keep the slow isolated event accessible even if no subsequent callbacks.
 windows.reset();record(2000,20000);unsigned found=0;
 for(const auto&slot:report.slots)if(slot.match==9&&slot.peak.context.tick==2000){++found;assert(!slot.sealed&&slot.slow16==1);}
 assert(found==1);
 std::puts("PASS runtime spike thresholds, exact peak context, outer-scope attribution, match/tick rollover and isolated spike");
}
