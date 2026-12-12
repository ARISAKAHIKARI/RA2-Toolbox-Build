// Production CaptureGraph: DisplayOnly producer is a small sealed scene
// boundary; Host VisualCache reconstructs the full non-command object graph.
// Control consumers must still receive an ordinary complete Base graph.
#define WORLD_FRAME_FIXTURE_ONLY
#include "world_frame_core.cpp"
#include <cassert>
#include <map>
#include <cstdio>
#include "../../shared/source/world_frame_visual.h"
#include "../../shared/source/world_frame_display_capture.h"

static void plannedCrates(){
 using namespace fixture;
 constexpr uint32_t cell=0x740100,expiredCell=0x741100,overlayType=0x742100;
 constexpr uint32_t record=0x87F7E8+344,height=0x89E7C0;
 constexpr uint32_t overlayItems=0x743000;
 constexpr int overlayIndex=1024;
 constexpr uint32_t request=worldframe::HostVisualBase|worldframe::HostVisualCrates;
 Memory memory;
 setup(memory);
 auto k=key();
 k.cellCount=512*512;
 memory.put(0x87F928,k.cellCount);
 memory.put(record,40);
 memory.put(record+8,100);
 memory.put(record+12,int16_t(40));
 memory.put(record+14,int16_t(40));
 memory.put(Cells+(40*512+40)*4,cell);
 memory.put(record+16,0);
 memory.put(record+24,25);
 memory.put(record+28,int16_t(22));
 memory.put(record+30,int16_t(44));
 memory.put(Cells+(44*512+22)*4,expiredCell);
 memory.vector(0xA83D80,overlayItems,{});
 memory.put(0xA83D88,overlayIndex+1);
 memory.put(0xA83D90,overlayIndex+1);
 memory.put(overlayItems+overlayIndex*4,overlayType);
 memory.put(overlayType+0x2AA,uint8_t(1));
 memory.put(cell+0x44,overlayIndex);
 memory.put(cell+0x11B,int8_t(2));
 memory.put(cell+0x11C,uint8_t(1));
 memory.put(cell+0x11E,uint8_t(4));
 memory.put(height,120);
 memory.put(0x89E770,uint8_t(7));
 memory.put(0x89E740,0.25);
 memory.put(0x81C900,1.0);
 memory.put(0x81C900+24,64.0);
 Read live{&memory};
 auto verify=[&](const worldframe::Snapshot& observation){
  int count=0;
  const auto read=[&](uint32_t at,void*out,size_t n){
   const bool ok=observation.read(at,out,n);assert(ok);return ok;
  };
  external::crates::visit(read,observation.key.frame,[&](int x,int y,int z,int preview){
   assert(x==40&&y==40&&z==272&&preview==4);++count;
  });
  assert(count==1);
  assert(!observation.find(expiredCell&~4095u));
  assert(!observation.find((Cells+(44*512+22)*4)&~4095u));
  assert(!observation.find(overlayItems));
 };
 worldframe::DisplayCapture worker;
 const auto clock=[] {return 104u;};
 const auto current=[] {return true;};
 const auto* base=worker.capture(k,worldframe::Base,live,clock,current);
 assert(base&&!base->find(height&~4095u)&&!worldframe::displayGraphCovers(base->key,request));
 const auto* crates=worker.capture(k,worldframe::canonicalHostDemand(request),live,clock,current);
 assert(crates&&worldframe::displayGraphCovers(crates->key,request));
 verify(*crates);
 auto boundary=std::make_shared<worldframe::Snapshot>();
 k.demand=worldframe::BoundaryOnlyKeyBit;
 boundary->resetBoundary(k);assert(boundary->seal());
 worldframe::VisualCache host;
 const auto fallback=host.acquire(boundary,request,104,live);
 assert(fallback&&fallback->controlSource==boundary);
 verify(*fallback);
 std::puts("PASS first display graph contains active crate, overlay type, height and ramp; expired crate cell remains unobserved");
}
static void batchedTerrainMaterials(){
 using namespace fixture;
 Memory mem;setup(mem);auto k=key();k.cellCount=512*8;
 mem.put(0x87F928,k.cellCount);
 mem.put(0x87F7E8+0xF4,std::array<int,6>{4,4,0,0,4,4});
 constexpr uint32_t cell=0xC12000,tile=0xC30000,overlay=0xC31000,smudge=0xC32000;
 mem.put(Cells+(3*512+4)*4,cell);
 mem.put(cell+0x38,0);mem.put(cell+0x44,0);mem.put(cell+0x48,0);
 mem.vector(0xA8ED28,0xC40000,{tile});
 mem.vector(0xA83D80,0xC41000,{overlay});
 mem.vector(0xA8EC18,0xC42000,{smudge});
 mem.put(tile+0x2F0,1);mem.put(overlay+0x2AA,uint8_t(1));mem.put(smudge+0x24,"SMUDGE");
 worldframe::DisplayCapture worker;
 const auto capture=[&]{return worker.capture(k,worldframe::Base|worldframe::Visual,Read{&mem},[]{return 104u;},[]{return true;});};
 auto* frame=capture();uint8_t value=0;
 assert(frame&&frame->read(overlay+0x2AA,&value,1)&&value==1);
 assert(mem.requests(tile,3*worldframe::PageSize)==1);
 assert(mem.requests(overlay,worldframe::PageSize)==0&&mem.requests(smudge,worldframe::PageSize)==0);
 // A stable material address is not cached content: changes in the same
 // game frame must be present in the next acquisition.
 mem.put(overlay+0x2AA,uint8_t(7));mem.calls.clear();
 frame=capture();assert(frame&&frame->read(overlay+0x2AA,&value,1)&&value==7);
 assert(mem.requests(tile,3*worldframe::PageSize)==1&&worker.terrainPlanBuilds()==1);
 // Speculative batch failure must not discard readable exact records.
 mem.partialPages.insert(overlay);mem.calls.clear();
 frame=capture();assert(frame&&frame->read(overlay+0x2AA,&value,1)&&value==7);
 assert(mem.requests(tile,3*worldframe::PageSize)==1);
 std::puts("PASS display terrain material batch, same-frame freshness and partial-page fallback");
}
static void plannedDisplayUI(){
 using namespace fixture;
 Memory memory;setup(memory);
 constexpr uint32_t selection=0x740000,aircraft=0x750000;
 memory.vector(0xA8ECB8,selection,{ActorA});
 memory.vector(0xA8E390,aircraft,{ActorB});
 constexpr uint32_t tabCount=0x87F7E8+0x1544+3*3988+84;
 memory.put(tabCount,17);
 const auto clock=[] {return 104u;};
 const auto current=[] {return true;};
 worldframe::DisplayCapture worker;
 const auto* base=worker.capture(key(),worldframe::Base,Read{&memory},clock,current);
 assert(base&&!base->find(selection)&&!base->find(aircraft));
 const auto* display=worker.capture(key(),worldframe::Base|worldframe::HostVisualBase,Read{&memory},clock,current);
 assert(display);
 uint32_t selected=0,plane=0;
 int count=0;
 assert(display->read(selection,&selected,4)&&selected==ActorA);
 assert(display->read(aircraft,&plane,4)&&plane==ActorB);
 assert(display->read(tabCount,&count,4)&&count==17);
 std::puts("PASS first tactical publication contains selection, aircraft and cameo dependencies without Host recovery");
}
static void sceneGlobalCoverage(){
 using namespace fixture;
 Memory mem;setup(mem);auto k=key();
 mem.put(0xA9FAB0,2);
 mem.put(0xB2FB58,uint32_t(32));mem.put(0xB41178+8191,uint8_t(197));
 mem.put(0x859094,0.5f);
 mem.put(0x8650BC+16383*4,uint32_t(1234));
 // Exact addresses reported by the subsequent real-game failure.
 mem.put(0x7EAF1C,7);mem.put(0x7EAF5C,3);
 std::array<uint8_t,5> jump{{0xE9,0,0,0,0}};
 constexpr uint32_t cloakTarget=0x720100;
 int32_t delta=int32_t(cloakTarget-0x45455B-5);std::memcpy(jump.data()+1,&delta,4);
 mem.put(0x45455B,jump);
 mem.put(cloakTarget,uint32_t(0x3D4C158B));
 constexpr uint32_t sequence=0x740100,infantryType=0x760100,loco=0x780100;
 mem.put(InactiveInfantry+0x6C0,infantryType);mem.put(infantryType+0xE3C,sequence);
 mem.put(sequence+41*36+8,9);
 mem.put(ActorA+0x674,loco);mem.put(loco+0x18,3);
 mem.put(0x8871E0,uint32_t(0x790100));mem.put(0x790100+0x1700,0.5);
 mem.put(House+0x16054,4);
 worldframe::DisplayCapture producer;
 const auto capture=[&]{return producer.capture(k,worldframe::Base|worldframe::Visual|worldframe::Passengers,Read{&mem},[]{return 104u;},[]{return true;});};
 const auto* frame=capture();assert(frame&&frame->sealed());
 int phase=0;float first=0;uint32_t last=0;
 assert(frame->read(0xA9FAB0,&phase,4)&&phase==2);
 assert(!frame->observed(0x859094,4097*4));
 assert(!frame->observed(0x8650BC,16384*4));
 const auto& roots=producer.artworkRoots();
 for(const auto& t:worldframe::artwork::StaticTables)if(!t.wave)assert(std::find_if(roots.begin(),roots.end(),[&](const auto&r){return r.kind==worldframe::artwork::Raw&&r.address==t.address&&r.second==t.bytes;})!=roots.end());
 uint32_t vplCount=0;uint8_t vplLast=0;
 assert(frame->read(0xB2FB58,&vplCount,4)&&vplCount==32);
 assert(frame->observed(0xB41178,8192)&&frame->read(0xB41178+8191,&vplLast,1)&&vplLast==197);
 assert(!frame->observed(0x8610B4,4097*4)&&!frame->observed(0x84F084,10241*4));
 assert(!frame->observed(0xB4669C,180000)&&!frame->observed(0xB45E68,2004));
 assert(frame->observed(0x45455B,5)&&frame->observed(cloakTarget,12));
 assert(frame->observed(0x7EAEFC,32*4)&&frame->read(0x7EAF1C,&phase,4)&&phase==7);
 assert(frame->read(0x7EAF5C,&phase,4)&&phase==3);
 assert(frame->observed(sequence,42*36));
 assert(frame->observed(loco,0x30)&&frame->observed(0x790100+0x1700,16));
 assert(frame->read(House+0x16054,&phase,4)&&phase==4);

 // A missing required range must not be advertised as a complete Scene.
 mem.denied.push_back({0x859094,4});
 assert(capture()&&producer.status==worldframe::DisplayCapture::Status::Ready);
 mem.denied.push_back({0xA9FAB0,4});
 assert(!capture()&&producer.status==worldframe::DisplayCapture::Status::Incomplete);
 std::puts("PASS Scene static table separation and required dynamic byte rejection");
}
namespace {
struct ArtFixtureBank {
 std::map<uint32_t,std::vector<uint8_t>> entries;
 bool contains(uint32_t p,size_t n)const{auto i=entries.find(p);return i!=entries.end()&&i->second.size()>=n;}
 template<class Read>bool capture(Read read,uint32_t p,size_t n){
  if(contains(p,n))return true;
  std::vector<uint8_t> bytes(n);if(!read(p,bytes.data(),n))return false;
  entries[p]=std::move(bytes);return true;
 }
};
void rawArtworkOnce(){
 using namespace worldframe::artwork;
 constexpr uint32_t address=0xC10000;
 std::array<uint8_t,36> shp{};shp[2]=2;shp[4]=2;shp[6]=1;shp[12]=2;shp[14]=2;shp[28]=32;shp[35]=91;
 unsigned calls=0;auto read=[&](uint32_t p,void*out,size_t n){++calls;if(p<address||uint64_t(p)+n>uint64_t(address)+shp.size())return false;std::memcpy(out,shp.data()+p-address,n);return true;};
 Pending pending;ArtFixtureBank bank;auto key=fixture::key();std::vector<Root> roots{{Shape,address,0}};
 pending.collect(key,roots);pending.work(read,bank,[]{return 100u;});
 assert(!pending.pending()&&bank.contains(address,36)&&bank.entries.at(address)[35]==91);
 const auto first=calls;
 for(unsigned i=0;i<120;++i){pending.collect(key,roots);pending.work(read,bank,[]{return 100u;});}
 assert(calls==first);
 std::puts("PASS Runtime raw artwork captures exact SHP extent once and does not recapture for repeated frames");
}
}
static void plannedCameoBindings(){
 using namespace fixture;
 Memory memory;setup(memory);auto k=key();
 constexpr uint32_t future=0x740100,list=0x750000,ref=0x760100,name=0x780100;
 constexpr uint32_t converter=0x790100,palette=0x7A0100;
 memory.vector(0xA8E348,list,{future});
 memory.put(future+0x24,"FUTURE");memory.put(future+0x1F8,"FUTUREART");
 memory.put(future+0x6D6,"FUTUREICON");memory.put(future+0x6F0,ref);
 memory.put(ref,uint16_t(0xffff));memory.put(ref+8,name);
 memory.put(0x87F6B0,converter);memory.put(converter+4,2);memory.put(converter+0x174,palette);
 memory.put(palette+510,uint16_t(0x1234));
 // Force narrow dependency collection instead of accidental full-page coverage.
 memory.partialPages.insert(future&~4095u);
 worldframe::DisplayCapture worker;
 const auto capture=[&](uint32_t profile){return worker.capture(k,profile,Read{&memory},[]{return 104u;},[]{return true;});};
 const auto*stats=capture(worldframe::Base|worldframe::MonitorStats|worldframe::Resources);
 assert(stats);char id[7]{},image[10]{},cameo[11]{};uint32_t shape=0;uint16_t color=0;
 assert(stats->read(future+0x24,id,sizeof id)&&std::string(id)=="FUTURE");
 assert(stats->read(future+0x1F8,image,sizeof image)&&std::string(image)=="FUTUREART");
 assert(stats->read(future+0x6D6,cameo,sizeof cameo)&&std::string(cameo)=="FUTUREICON");
 assert(stats->read(future+0x6F0,&shape,4)&&shape==ref);
 assert(stats->read(palette+510,&color,2)&&color==0x1234);
 assert(std::any_of(worker.artworkRoots().begin(),worker.artworkRoots().end(),[&](const auto&r){return r.kind==worldframe::artwork::Name&&r.address==name;}));
 const auto*base=capture(worldframe::Base);assert(base&&!base->read(future+0x6F0,&shape,4));
 std::puts("PASS producer captures future type ID/image/cameo/reference and exact palette row only in asset profiles");
}
static void gatherArtworkBinding(){
 using namespace fixture;
 using namespace worldframe::artwork;
 Memory mem;setup(mem);auto k=key();
 constexpr uint32_t binding=0xB1CF98,wrapper=0xC71000,shape=0xC83000,replacement=0xC95000,name=0xCA7000;
 mem.put(binding,wrapper);mem.put(wrapper,uint16_t(0xffff));mem.put(wrapper+8,name);
 mem.put(wrapper+12,shape);mem.put(name,"OREGATH.SHP");
 for(auto p:{shape,replacement}){
  mem.put(p,uint16_t(0));mem.put(p+2,uint16_t(1));mem.put(p+4,uint16_t(1));mem.put(p+6,uint16_t(1));
  mem.put(p+8+4,uint16_t(1));mem.put(p+8+6,uint16_t(1));mem.put(p+8+20,uint32_t(32));mem.put(p+32,uint8_t(7));
 }
 worldframe::DisplayCapture producer;
 const auto capture=[&]{return producer.capture(k,worldframe::Base|worldframe::Visual,Read{&mem},[]{return 104u;},[]{return true;});};
 const auto has=[&](Kind kind,uint32_t address){
  const auto&roots=producer.artworkRoots();return std::count_if(roots.begin(),roots.end(),[&](const auto&r){return r.kind==kind&&r.address==address;})==1;
 };
 const auto* frame=capture();uint32_t actual=0;
 assert(frame&&frame->read(binding,&actual,4)&&actual==wrapper);
 assert(frame->read(wrapper+12,&actual,4)&&actual==shape&&has(Shape,shape)&&has(Name,name));
 // The raw leaf is published by the artwork worker, not embedded in every
 // dynamic graph. A rebind at the same frame must discover the new root.
 assert(!frame->readable(shape,8));
 mem.put(wrapper+12,replacement);
 frame=capture();assert(frame&&frame->read(wrapper+12,&actual,4)&&actual==replacement&&has(Shape,replacement)&&!has(Shape,shape));
 mem.put(binding,shape);
 frame=capture();assert(frame&&has(Shape,shape)&&!has(Shape,replacement));
 mem.put(binding,0u);frame=capture();assert(frame&&!has(Shape,shape)&&!has(Shape,replacement));
 std::puts("PASS OREGATH producer dependency for direct/reference/rebound/absent SHP; no Host supplementation");
}
int main(){gatherArtworkBinding();plannedCameoBindings();
 rawArtworkOnce();
 sceneGlobalCoverage();
 plannedCrates();
 plannedDisplayUI();
 batchedTerrainMaterials();
 {using namespace fixture;
  Memory mem;setup(mem);auto k=key();k.cellCount=512*8;
  mem.put(0x87F928,k.cellCount);
  const std::array<int,6> bounds{4,4,0,0,4,4};mem.put(0x87F7E8+0xF4,bounds);
  constexpr uint32_t cell=0xC12000,unused=0xC14000;
  mem.put(Cells+(3*512+4)*4,cell);mem.put(Cells,unused);
  mem.put(cell+0xEC,5);mem.put(cell+0x38,-1);mem.put(cell+0x44,-1);mem.put(cell+0x48,-1);
  worldframe::DisplayCapture worker;const auto clock=[] {return 104u;};
  const auto* frame=worker.capture(k,worldframe::Base|worldframe::Visual,Read{&mem},clock,[]{return true;});
  int land=0;assert(frame&&frame->read(cell+0xEC,&land,4)&&land==5&&!frame->find(unused));
  assert(frame->find(0x7F4000)&&worker.terrainPlanBuilds()==1);
  // Same topology does not mean same data. Refresh all dynamic Cell bytes.
  mem.put(cell+0xEC,8);mem.put(cell+0x12C,uint8_t(0x10));
  frame=worker.capture(k,worldframe::Base|worldframe::Visual,Read{&mem},clock,[]{return true;});
  uint8_t fog=0;assert(frame&&frame->read(cell+0xEC,&land,4)&&land==8&&frame->read(cell+0x12C,&fog,1)&&fog==0x10);
  assert(worker.terrainPlanBuilds()==1);
  constexpr uint32_t replacement=0xC16000;
  mem.put(Cells+(3*512+4)*4,replacement);mem.put(replacement+0xEC,9);
  mem.put(replacement+0x38,-1);mem.put(replacement+0x44,-1);mem.put(replacement+0x48,-1);
  frame=worker.capture(k,worldframe::Base|worldframe::Visual,Read{&mem},clock,[]{return true;});
  assert(frame&&frame->read(replacement+0xEC,&land,4)&&land==9&&!frame->find(cell)&&worker.terrainPlanBuilds()==2);
 }
 // A precise model dependency is obtained during the FIRST acquisition,
 // even when the containing page cannot be read as a whole.
 {using namespace fixture;
  Memory mem;setup(mem);constexpr uint32_t page=0xC12000,field=page+64;
  mem.put(field,123u);mem.partialPages.insert(page);
  worldframe::DisplayCapture worker;auto k=key();const auto clock=[] {return 104u;};
  const auto current=[] {return true;};uint32_t value=0;unsigned models=0;
  const auto build=[&](worldframe::Snapshot&building,const auto&live){
   ++models;assert(!building.sealed());
   uint32_t a=0,b=0;
   return building.capture(live,field,&a,4)&&building.capture(live,field,&b,4)&&a==123&&b==a;
  };
  const auto* first=worker.capturePrepared(k,worldframe::Base,Read{&mem},clock,current,build);
  assert(first&&first->sealed()&&first->read(field,&value,4)&&value==123);
  assert(models==1&&mem.requests(field,4)==1);
  unsigned optionalAttempts=0;
  const auto optional=[&](worldframe::Snapshot&,const auto&read){
   uint8_t byte=0;
   for(unsigned i=0;i<100;++i)if(read(field,&byte,1))++optionalAttempts;
  };
  const auto* bounded=worker.capturePrepared(k,worldframe::Base,Read{&mem},clock,current,build,false,optional);
  assert(bounded&&bounded->sealed()&&bounded->read(field,&value,4)&&value==123);
  assert(optionalAttempts==64&&worker.status==worldframe::DisplayCapture::Status::Ready);
  assert(!worker.capturePrepared(k,worldframe::Base,Read{&mem},clock,current,
   [](worldframe::Snapshot&,const auto&){return false;}));
  assert(worker.status==worldframe::DisplayCapture::Status::Incomplete);
 }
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
 auto observation=producer.capture(boundaryKey,worldframe::Base|worldframe::Resources,read,clock,current);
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
  assert(producer.capture(boundaryKey,worldframe::Resources,read,clock,current));++captures;
 }
 assert(captures==4);
 boundaryKey.tick=tick;
 assert(!producer.capture(boundaryKey,worldframe::Base|worldframe::Resources,read,clock,[]{return false;}));
 assert(producer.status==worldframe::DisplayCapture::Status::Cancelled);
 assert(!producer.reusable(boundaryKey,worldframe::Resources,tick));
 memory.put(0xA83D4C,House+0x10000);
 assert(!producer.capture(boundaryKey,worldframe::Base|worldframe::Resources,read,clock,current));
 assert(producer.status==worldframe::DisplayCapture::Status::InvalidWorld);
 memory.put(0xA83D4C,House);
 auto slow=[&](uint32_t at,void*out,size_t n){tick+=130;return read(at,out,n);};
 assert(!producer.capture(boundaryKey,worldframe::Base|worldframe::Resources,slow,clock,current));
 assert(producer.status==worldframe::DisplayCapture::Status::Budget);
 assert(producer.budgetLevel()==1&&producer.durationLimit()==240);
 boundaryKey.tick=tick;bool delayed=false;
 auto moderatelySlow=[&](uint32_t at,void*out,size_t n){if(!delayed){tick+=130;delayed=true;}return read(at,out,n);};
 assert(producer.capture(boundaryKey,worldframe::Base|worldframe::Resources,moderatelySlow,clock,current));
 assert(producer.budgetLevel()==1);
 for(unsigned i=0;i<8;++i){boundaryKey.tick=tick;assert(producer.capture(boundaryKey,worldframe::Base|worldframe::Resources,read,clock,current));}
 assert(producer.budgetLevel()==0);
 std::puts("PASS independent display capture provenance, paused reuse (4/16 captures), profile coverage, cancellation, world change and time budget");
 std::printf("PASS display/control separation: game-thread %u reads/%u bytes/%zu pages vs full %u reads/%u bytes/%zu pages; Host recovered actor and Type without mutating command source\n",
   shallowCalls,shallowBytes,shallowPages,
   full.counters.calls,full.counters.bytes,full.pages.size());
}
