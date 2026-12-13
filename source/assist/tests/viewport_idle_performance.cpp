#include "../../shared/source/viewport_cadence.h"
#include "../../external_reader/source/prepared_display.h"
#include "../source/watch_idle_probe.h"
#include <cassert>
#include <cstdio>
int main(){
 using external::presentation::Options;using namespace worldframe::viewportcadence;
 Options base;assert(base.viewportRate()==60);
 for(int hz:{60,120,144,170,240,360,500}){
  auto changed=base;changed.viewportRate(hz);assert(changed.viewportRate()==hz);
  assert(changed.compatible(base)&&!(changed==base)); // no scene invalidation
  assert(period(hz).count()>0&&std::abs(period(hz).count()*hz-1000000000ll)<500);
  auto start=Clock::time_point{};assert(next(start,start,hz)==start+period(hz));
  auto slow=start+std::chrono::milliseconds(25);assert(next(start,slow,hz)==slow+std::chrono::milliseconds(1));
  changed.features|=Options::Special|Options::SpecialModels;assert(!changed.compatible(base));
 }
 Options capped;capped.viewportRate(900);assert(capped.viewportRate()==500);capped.viewportRate(5);assert(capped.viewportRate()==60);
 std::printf("PASS viewport independent 60–500 Hz, 170 Hz period %.3f ms, 240 Hz %.3f ms; rate-only graph retained; no catch-up burst\n",period(170).count()/1e6,period(240).count()/1e6);
 watchhost::IdleProbe idle;unsigned noTarget=0,active=0,descriptorChecks=0;uint32_t observedScene=UINT32_MAX;
 // 500 Hz Host ticks, 25 Hz *new* scene publications. A known empty scene
 // must not resubmit per paint; a confirmed new world/control bypasses.
 for(uint32_t t=0;t<10000;t+=2){
  const auto scene=t/40;
  if(idle.due(1,1,t,true,[&]{++descriptorChecks;return observedScene==scene;})){++noTarget;observedScene=scene;}
 }
 assert(noTarget==250&&descriptorChecks==624);
 for(uint32_t t=0;t<10000;t+=2)active+=idle.due(1,1,t,false,[]{return false;});
 assert(active==5000);
 idle.reset();assert(idle.due(1,1,100,true,[]{return true;}));
 assert(!idle.due(1,1,101,true,[]{return true;}));assert(idle.due(1,2,101,true,[]{return true;}));
 assert(idle.due(2,2,101,true,[]{return true;}));assert(idle.due(2,2,102,false,[]{return true;}));
 std::printf("PASS automatic-camera empty probe: 5000 potential jobs -> %u new-source probes, %u descriptor checks; %u active draws remain admitted\n",noTarget,descriptorChecks,active);
}
