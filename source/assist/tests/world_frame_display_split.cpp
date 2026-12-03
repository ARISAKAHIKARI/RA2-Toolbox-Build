// Production CaptureGraph: DisplayOnly producer is a small sealed scene
// boundary; Host VisualCache reconstructs the full non-command object graph.
// Control consumers must still receive an ordinary complete Base graph.
#define WORLD_FRAME_FIXTURE_ONLY
#include "world_frame_core.cpp"
#include <cassert>
#include <cstdio>
#include "../../shared/source/world_frame_visual.h"
#include "../../shared/source/world_frame_display_capture.h"
int main(){
 using namespace fixture;
 Memory memory;setup(memory);Read read{&memory};
 auto shallow=std::make_shared<worldframe::Snapshot>();
 auto k=key(50);k.tick=100;
 shallow->reset(k);
 worldframe::CaptureScratch scratch;
 worldframe::CaptureGraph<Read> graph(*shallow,read,scratch);
 assert(graph.capture(worldframe::Base|worldframe::HostDisplayOnly,{}));
 assert(shallow->seal());
 const auto shallowCalls=shallow->counters.calls;
 const auto shallowBytes=shallow->counters.bytes;
 const auto shallowPages=shallow->pages.size();
 int hp=-1;uint32_t actorType=0;
 assert(!shallow->read(ActorA+0x6C,&hp,sizeof hp));
 assert(!shallow->read(Type,&actorType,sizeof actorType));
 assert(shallow->read(0x87F924,&actorType,sizeof actorType)&&actorType==Cells);
 assert(shallow->read(0xA8B230,&actorType,sizeof actorType)&&actorType==Scenario);
 // The source sample has already sealed; displaying the actor must not
 // mutate those bytes or create command authority from the Host's copy.
 const auto baseSerial=shallow->key.serial;
 worldframe::VisualCache host;
 auto display=host.acquire(shallow,worldframe::Visual|worldframe::Passengers,104,read);
 assert(display&&display->sealed()&&display->controlSource==shallow);
 assert(display->read(ActorA+0x6C,&hp,sizeof hp)&&hp==100);
 assert(display->read(Type,&actorType,sizeof actorType));
 assert(!shallow->read(ActorA+0x6C,&hp,sizeof hp));
 assert(shallow->key.serial==baseSerial);
 // A steady-state visual reader already knows these three Type pages from
 // the previous observation. Warm the run before discovery. Cold discovery
 // also batches contiguous Type pages now, so both paths may cost one read.
 // No authority or bytes change.
 worldframe::VisualCache warmHost;
 const uint32_t typePage=Type&~4095u;
 warmHost.request({typePage,typePage+4096,typePage+8192},104,false);
 auto warmDisplay=warmHost.acquire(shallow,worldframe::Visual|worldframe::Passengers,104,read);
 assert(warmDisplay&&warmDisplay->controlSource==shallow);
 assert(warmDisplay->counters.calls<=display->counters.calls);
 assert(warmDisplay->counters.bytes==display->counters.bytes);
 assert(warmDisplay->pages.size()==display->pages.size());
 assert(warmDisplay->read(ActorA+0x6C,&hp,sizeof hp)&&hp==100);
 assert(warmDisplay->read(Type,&actorType,sizeof actorType));
 assert(!shallow->read(Type,&actorType,sizeof actorType));
 std::printf("PASS Host leased Type warmup: %u -> %u reads, equal bytes/pages\\n",
   display->counters.calls,warmDisplay->counters.calls);
 // Raw Base requests never enter the boundary-only lane. Command readers
 // receive their own full actor and object type data in the native sample.
 worldframe::Snapshot full;
 full.reset(k);
 worldframe::CaptureScratch fullScratch;
 worldframe::CaptureGraph<Read> fullGraph(full,read,fullScratch);
 assert(fullGraph.capture(worldframe::Base,{}));assert(full.seal());
 assert(full.read(ActorA+0x6C,&hp,sizeof hp)&&hp==100);
 assert(full.read(Type,&actorType,sizeof actorType));
 // The six contiguous pages of a cold large record should be acquired in
 // one call, not six independent RPM calls. Exact fallback stays unchanged.
 assert(memory.requests(House,6*worldframe::PageSize)>0);
 assert(shallowCalls<full.counters.calls);
 assert(shallowBytes<full.counters.bytes);
 assert(shallowPages<full.pages.size());
 // A fresh reader dependency (not an explicit request) must not force a
 // second expensive capture before the display interval has elapsed.
 worldframe::VisualCache movingHost;
 auto boundary=std::make_shared<worldframe::Snapshot>();auto boundaryKey=k;
 boundaryKey.demand=worldframe::BoundaryOnlyKeyBit;boundary->resetBoundary(boundaryKey);assert(boundary->seal());
 auto first=movingHost.acquire(boundary,worldframe::Resources,200,read);assert(first);
 constexpr uint32_t missing=0xC12000;memory.put(missing,123u);
 assert(movingHost.request({missing},201,false,first));
 memory.put(0xA8ED84,51);auto later=std::make_shared<worldframe::Snapshot>();boundaryKey.frame=51;boundaryKey.serial++;boundaryKey.tick=201;later->resetBoundary(boundaryKey);assert(later->seal());
 assert(movingHost.acquire(later,worldframe::Resources,201,read)==first);
 assert(!first->find(missing)&&movingHost.statistics.captures==1);
 auto refreshed=movingHost.acquire(later,worldframe::Resources,220,read);uint32_t value=0;
 assert(refreshed&&refreshed!=first&&refreshed->visualTick==220&&refreshed->read(missing,&value,4)&&value==123);
 assert(movingHost.statistics.captures==2);
 // Independent capture core consumes the actual local read interface. It
 // can observe across game frames but cannot retag a command sample.
 worldframe::DisplayCapture producer;uint32_t tick=230;
 const auto clock=[&]{return tick;};const auto current=[] {return true;};
 boundaryKey.tick=220;
 auto observation=producer.capture(boundaryKey,worldframe::Base|worldframe::Resources,{},read,clock,current);
 assert(observation&&observation->sealed()&&worldframe::displayGraphSource(observation->key));
 assert(worldframe::observationOnlySource(observation->key)&&!worldframe::boundaryOnlySource(observation->key));
 assert(worldframe::displayGraphCovers(observation->key,worldframe::Resources));
 assert(!worldframe::displayGraphCovers(observation->key,worldframe::Visual));
 assert(!worldframe::displayGraphCovers(observation->key,worldframe::Base));
 assert(observation->key.frame==51&&observation->key.tick==230&&observation->read(ActorA+0x6C,&hp,sizeof hp)&&hp==100);
 const auto originalSerial=observation->key.serial;
 assert(producer.reusable(boundaryKey,worldframe::Resources,329));
 assert(observation->key.tick==230&&observation->key.serial==originalSerial);
 assert(!producer.reusable(boundaryKey,worldframe::Resources,330));
 assert(!producer.reusable(boundaryKey,worldframe::Visual,255));
 auto nextFrame=boundaryKey;++nextFrame.frame;
 assert(!producer.reusable(nextFrame,worldframe::Resources,255));
 auto reconnected=boundaryKey;++reconnected.generationHigh;
 assert(!producer.reusable(reconnected,worldframe::Resources,255));
 int captures=1;
 for(tick=255;tick<630;tick+=25){
  boundaryKey.tick=tick;
  if(producer.reusable(boundaryKey,worldframe::Resources,tick))continue;
  assert(producer.capture(boundaryKey,worldframe::Resources,{},read,clock,current));++captures;
 }
 assert(captures==4);
 boundaryKey.tick=tick;
 assert(!producer.capture(boundaryKey,worldframe::Base|worldframe::Resources,{},read,clock,[]{return false;}));
 assert(producer.status==worldframe::DisplayCapture::Status::Cancelled);
 assert(!producer.reusable(boundaryKey,worldframe::Resources,tick));
 memory.put(0xA83D4C,House+0x10000);
 assert(!producer.capture(boundaryKey,worldframe::Base|worldframe::Resources,{},read,clock,current));
 assert(producer.status==worldframe::DisplayCapture::Status::InvalidWorld);
 memory.put(0xA83D4C,House);
 auto slow=[&](uint32_t at,void*out,size_t n){tick+=130;return read(at,out,n);};
 assert(!producer.capture(boundaryKey,worldframe::Base|worldframe::Resources,{},slow,clock,current));
 assert(producer.status==worldframe::DisplayCapture::Status::Budget);
 std::puts("PASS independent display capture provenance, paused reuse (4/16 captures), profile coverage, cancellation, world change and time budget");
 std::printf("PASS display/control separation: game-thread %u reads/%u bytes/%zu pages vs full %u reads/%u bytes/%zu pages; Host recovered actor and Type without mutating command source\n",
   shallowCalls,shallowBytes,shallowPages,
   full.counters.calls,full.counters.bytes,full.pages.size());
}
