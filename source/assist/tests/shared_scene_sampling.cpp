#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../../external_reader/source/shared_scene.h"
#include "../../shared/source/world_frame_display_capture.h"
#include "../../shared/source/world_frame_artwork_capture.h"
#include <set>
#include "../source/watch_current_anchor.h"
#include <cassert>
#include <cstdio>
#include <thread>

namespace {
using namespace external;
constexpr uint32_t Cells=0x100000,Cell=0x200000,House=0x300000,Tile=0x400000;
constexpr uint32_t Body=0x600000,Type=0x610000,BodyList=0x620000;
constexpr size_t Edge=33*512+32;
std::vector<uint8_t> memory(0x1000000);
template<class T>void put(uint32_t p,const T&value){std::memcpy(memory.data()+p,&value,sizeof value);}
void setup(){
 std::fill(memory.begin(),memory.end(),0);
 radar::Geometry g{64,64,59,69,120,114,1.f,Cells,House,512*512,{64,64,2,2,60,56},120,114};
 put(radar::Map+0xF4,g.width);put(radar::Map+0xF8,g.height);put(radar::Map+0xFC,g.bounds.left);put(radar::Map+0x100,g.bounds.top);
 put(radar::Map+0x104,g.bounds.columns);put(radar::Map+0x108,g.bounds.rows);put(radar::Map+0x13C,g.cells);put(radar::Map+0x140,g.count);
 put(radar::Map+0x1488,g.factor);put(radar::Map+0x1490,g.offsetX);put(radar::Map+0x1498,g.offsetY);put(radar::Map+0x14A4,g.rw);put(radar::Map+0x14A8,g.rh);
 put(radar::Map+0x1240,g.rawWidth);put(radar::Map+0x1244,g.rawHeight);put(0xA83D4C,House);put(0xA8E9A0,uint8_t(1));put(0xA8E378,uint8_t(1));
 put(0xA8ED2C,0x500000u);put(0xA8ED30,1);put(0xA8ED38,1);put(0x500000,Tile);put(Tile+0x2F0,1);
 put(Cells+Edge*4,Cell);put(Cell+0x24,int16_t(32));put(Cell+0x26,int16_t(33));put(Cell+0x11B,int8_t(2));
 put(Cell+0xEC,2);put(Cell+0x44,-1);put(Cell+0x48,-1);put(Cell+0x12C,uint8_t(0x10));put(Cell+0x140,uint8_t(1));
 put(0xA8EC7C,BodyList);put(0xA8EC80,1);put(0xA8EC88,1);put(BodyList,Body);
 put(Body,0x7F5C70u);put(Body+0x10,7u);put(Body+0x6C,100);put(Body+0x74,uint8_t(1));put(Body+0x90,uint8_t(1));
 put(Body+0x6C4,Type);put(Body+0x21C,House);put(Body+0x9C,32*256);put(Body+0xA0,33*256);put(Body+0x94,2);
 put(House+22265,std::array<uint8_t,3>{{60,120,240}});
}
worldframe::Token token(uint32_t serial,int frame,uint32_t tick,uint32_t omittedPage=0,uint32_t failedPage=0){
 put(0xA8ED84,frame);auto out=std::make_shared<worldframe::Snapshot>();
 worldframe::Key key;key.pid=1;key.owner=2;key.match=3;key.serial=serial;key.frame=frame;key.tick=tick;
 key.scenario=0x700000;key.cells=Cells;key.house=House;key.cellCount=512*512;key.session=0;out->reset(key);
 auto raw=[&](uint32_t p,void*dest,size_t n){if((p&~4095u)==failedPage||uint64_t(p)+n>memory.size())return false;std::memcpy(dest,memory.data()+p,n);return true;};
 for(uint32_t p=0x10000;p<memory.size();p+=worldframe::PageSize)if(p!=omittedPage){const bool ok=out->prefetch(raw,p,worldframe::PageSize);assert(ok==(p!=failedPage));}
 assert(out->seal());return out;
}
struct Reader {
 worldframe::Token current,latest,staticArt;bool complete=true;size_t reads=0,liveReads=0;uint32_t demand=worldframe::Base;
 std::set<std::pair<uint32_t,size_t>> missing;
 explicit Reader(worldframe::Token sample):current(sample),latest(std::move(sample)){}
 bool read(uint32_t p,void*out,size_t n){++reads;if(!worldframe::range(p,n))return false;
  const bool art=staticArt&&current&&staticArt->key.sameWorld(current->key)&&worldframe::artwork::staticTable(p,n);
  const bool ok=art?staticArt->read(p,out,n):current&&current->read(p,out,n);if(!ok){complete=false;missing.emplace(p,n);}return ok;
 }
 bool readOptional(uint32_t p,void*out,size_t n){++reads;if(!worldframe::range(p,n))return false;
  const bool ok=current&&current->read(p,out,n);if(!ok&&(!current||!current->observed(p,n))){complete=false;missing.emplace(p,n);}return ok;
 }
 bool readFresh(uint32_t p,void*out,size_t n){return read(p,out,n);}
 bool readLive(uint32_t,void*,size_t){++liveReads;return false;}
 bool worldFrameComplete()const{return complete;}
 void markWorldIncomplete(){complete=false;}
 uint32_t worldDemand()const{return demand;}
 void setWorldDemand(uint32_t bits){demand=bits|worldframe::Base;}
 worldframe::Token worldFrameToken()const{return current;}
 bool beginWorldFrame(uint32_t match,worldframe::Token sample={}){current=sample?std::move(sample):latest;complete=true;return current&&current->key.match==match;}
 void endWorldFrame(){current.reset();}
 void prefetch(const std::vector<uint32_t>&,size_t){}
};
auto acquire(radar::SharedSceneProvider<Reader>&provider,Reader&r,radar::SceneConsumer consumer,uint32_t now,bool particles=false,bool lasers=false){
 return provider.acquire(r,1,3,1,now,consumer,true,particles,lasers);
}
}
int main(){
 using namespace external;
 // Drive the actual consumer with the exact sparse producer graph, never
 // the artificial all-address snapshot used by the remaining unit tests.
 setup();put(0xA8B230,0x700000u);put(0xA8ED84,10);
 worldframe::Key boundary;boundary.pid=1;boundary.owner=2;boundary.match=3;
 boundary.frame=10;boundary.tick=100;boundary.scenario=0x700000;boundary.cells=Cells;
 boundary.house=House;boundary.cellCount=512*512;boundary.session=0;
 auto producer=std::make_unique<worldframe::DisplayCapture>();
 auto raw=[](uint32_t at,void*out,size_t n){if(uint64_t(at)+n>memory.size())return false;std::memcpy(out,memory.data()+at,n);return true;};
 const auto*captured=producer->capture(boundary,worldframe::Visual|worldframe::Passengers,raw,[]{return 100u;},[]{return true;});
 assert(captured);
 auto sparse=std::make_shared<worldframe::Snapshot>();
 assert(sparse->import(captured->key,captured->counters,captured->pages.data(),captured->pages.size()));
 producer.reset();
 radar::SceneBank contractBank;radar::SharedSceneProvider<Reader>contractProvider(contractBank);Reader contract(sparse);
 // Static lookup tables now travel in the separately published artwork bank.
 // Pin a separate immutable fixture payload, rather than adding those bytes
 // back into each dynamic frame or silently reading live memory on a miss.
 auto staticArt=std::make_shared<worldframe::Snapshot>();staticArt->reset(sparse->key);
 for(const auto&table:worldframe::artwork::StaticTables)assert(staticArt->prefetch(raw,table.address,table.bytes));
 assert(staticArt->seal());contract.staticArt=staticArt;
 auto observed=acquire(contractProvider,contract,radar::SceneConsumer::Watch,100,true,true);
 for(const auto&m:contract.missing)std::fprintf(stderr,"Scene producer contract missing %08X/%zu\n",m.first,m.second);
 assert(observed&&contract.complete&&contract.liveReads==0&&observed->markerScanValid&&observed->markers.size()==1);
 assert(observed->terrain&&observed->terrain->art[Edge].cell==Cell&&observed->posesPrepared);
 std::puts("PASS sparse Runtime graph -> shared Scene consumer (no Host fill)");
 setup();auto first=token(1,10,100);
 radar::SceneBank bank;radar::SharedSceneProvider<Reader>provider(bank);
 std::array<Reader,3>readers{{Reader(first),Reader(first),Reader(first)}};
 std::array<std::shared_ptr<const radar::Frame>,3>frames;
 std::array<std::thread,3>threads;
 for(unsigned i=0;i<3;++i)threads[i]=std::thread([&,i]{frames[i]=acquire(provider,readers[i],radar::SceneConsumer(i),100);});
 for(auto&t:threads)t.join();
 for(unsigned i=0;i<3;++i){assert(frames[i]&&frames[i]==frames[0]);assert(readers[i].liveReads==0);}
 assert(provider.statistics().attempts==1&&provider.statistics().captures==1&&provider.statistics().reused==2);
 assert(provider.statistics().contextReads==1&&provider.statistics().contextReused==2);
 radar::SceneBank effectBank;radar::SharedSceneProvider<Reader>effects(effectBank);Reader effectA(first),effectB(first);
 auto effectBase=acquire(effects,effectA,radar::SceneConsumer::Main,100);
 assert(effectBase&&!acquire(effects,effectB,radar::SceneConsumer::Watch,101,true,false));
 assert(effects.statistics().attempts==1&&effects.statistics().sameTokenDeferred==1&&effects.statistics().contextReused==1);
 const auto&frame=*frames[0];assert(frame.sourceFrame==first&&frame.tick==100&&frame.frame==10&&frame.posesPrepared);
 assert(frame.terrain->wholeWorld&&frame.terrain->geo.projectionAdjusted&&frame.terrain->art[Edge].cell==Cell&&frame.terrain->art[Edge].sourceColor);
 assert(frame.markers.size()==1&&frame.markers[0].object==Body&&frame.markers[0].x==32*256&&frame.markers[0].y==33*256);
 // Live movement after capture cannot leak into any view or its camera anchor.
 // Model a real destination Cell; current-world visibility deliberately
 // rejects a Techno pointing into an absent or mismatched Cell.
 constexpr uint32_t destinationCell=Cell+0x1000;
 put(Cells+(41*512+40)*4,destinationCell);put(destinationCell+0x24,int16_t(40));put(destinationCell+0x26,int16_t(41));
 put(destinationCell+0xEC,2);put(destinationCell+0x44,-1);put(destinationCell+0x48,-1);
 put(destinationCell+0x12C,uint8_t(0x10));put(destinationCell+0x140,uint8_t(1));
 put(Body+0x9C,40*256);put(Body+0xA0,41*256);
 std::array<watch::Anchor,3>anchors{};anchors[0].located=true;anchors[0].target={Body,7};anchors[0].x=40*256;anchors[0].y=41*256;anchors[0].kind=2;
 assert(watchscene::sampledAnchors(frame,anchors)&&anchors[0].located&&anchors[0].x==frame.markers[0].x&&anchors[0].y==frame.markers[0].y);
 anchors[0].target.id=8;assert(watchscene::sampledAnchors(frame,anchors)&&!anchors[0].located);
 // A newer pinned publication must be prepared immediately even within
 // the former 32 ms reuse window. Repeated paints of the same token reuse
 // its immutable scene, never the previous token's actor data.
 radar::SceneBank fastBank;radar::SharedSceneProvider<Reader>fastProvider(fastBank);
 Reader start(first);auto fastA=acquire(fastProvider,start,radar::SceneConsumer::Main,100);
 assert(fastA&&fastA->frame==10&&fastA->publishedTick==100);
 auto fastSource=token(88,21,111);Reader fastReader(fastSource);
 auto fastB=acquire(fastProvider,fastReader,radar::SceneConsumer::Watch,111);
 assert(fastB&&fastB!=fastA&&fastB->sourceFrame==fastSource&&fastProvider.statistics().attempts==2);
 assert(fastB->markers.size()==1&&fastB->markers[0].x==40*256&&fastB->markers[0].y==41*256);
 // An in-flight old paint retains its original source without preventing
 // a later acquisition from consuming the current publication.
 {radar::FrameScope draw(fastReader,3,fastA->sourceFrame);int x=0;
  assert(draw&&fastReader.read(Body+0x9C,&x,4)&&x==32*256);}
 assert(fastReader.current==fastSource);
 auto fastC=acquire(fastProvider,fastReader,radar::SceneConsumer::Watch,133);
 assert(fastC==fastB&&fastC->frame==21&&fastC->publishedTick==111);
 assert(fastProvider.statistics().attempts==2);
 // The source raw Runtime frame can predate the *completed* Host visual scan.
 // Publication age uses the real scan completion, not that older game tick.
 auto freshContext=radar::publicationContext([&](uint32_t p,void*out,size_t n){return fastReader.read(p,out,n);});
 freshContext.frame=fastC->frame+20;
 // Repainting a scene at t=133 cannot renew the original raw t=111 bytes.
 assert(!radar::recentMarkers(*fastC,freshContext,470));
 // A Host-derived visual observation legitimately captured at t=133 has
 // its own acquisition timestamp, independent of the producer's old tick.
 auto rescanned=*fastC;rescanned.observationTick=133;
 assert(radar::recentMarkers(rescanned,freshContext,470));
 assert(!radar::recentMarkers(rescanned,freshContext,484));
 assert(radar::recoverableScene(rescanned,freshContext,470,fastC->frame,rescanned.revealOptions,false,false,fastSource));
 assert(radar::recoverableScene(rescanned,freshContext,470,fastC->frame,rescanned.revealOptions,false,false,{}));
 assert(!radar::recoverableScene(rescanned,freshContext,484,fastC->frame,rescanned.revealOptions,false,false,{}));
 assert(!radar::recoverableScene(rescanned,freshContext,470,fastC->frame+1,rescanned.revealOptions,false,false,fastSource));
 assert(!radar::recoverableScene(rescanned,freshContext,470,fastC->frame,rescanned.revealOptions^1,false,false,fastSource));
 assert(!radar::recoverableScene(rescanned,freshContext,470,fastC->frame,rescanned.revealOptions,true,false,fastSource));
 auto replacedWorld=std::make_shared<worldframe::Snapshot>();
 auto newKey=fastSource->key;++newKey.generationLow;replacedWorld->reset(newKey);
 assert(!radar::recoverableScene(rescanned,freshContext,470,fastC->frame,rescanned.revealOptions,false,false,replacedWorld));
 auto standalone=*fastC;standalone.sourceFrame.reset();standalone.observationTick=0;standalone.tick=500;
 assert(radar::recentMarkers(standalone,freshContext,850));
 assert(!radar::recentMarkers(standalone,freshContext,851));
 assert(fastReader.liveReads==0);
 // Pause retains the acquisition timestamp; only the exact confirmed token
 // bypasses the ordinary age bound. UI projection may run at a higher cadence.
 assert(acquire(provider,readers[0],radar::SceneConsumer::Main,5100)==frames[0]);
 assert(frame.tick==100&&first->key.tick==100&&!bank.get(1,3,1,5100,true)&&bank.get(1,3,1,5100,true,first)==frames[0]);
 auto current=radar::publicationContext([&](uint32_t p,void*out,size_t n){return readers[0].read(p,out,n);});
 assert(radar::recentMarkers(frame,current,5100));++current.frame;assert(!radar::recentMarkers(frame,current,5100));
 // A late consumer can request more coverage, but must wait for the next
 // world publication rather than triggering a second scan of this one.
 assert(!acquire(provider,readers[1],radar::SceneConsumer::Minimap,5101,true,true));
 assert(provider.statistics().attempts==1&&provider.statistics().captures==1);
 put(Body+0x9C,32*256);put(Body+0xA0,33*256);auto next=token(2,11,5120);Reader nextReader(next);
 auto nextFrame=acquire(provider,nextReader,radar::SceneConsumer::Watch,5120);assert(nextFrame&&nextFrame->effectMask==3&&nextFrame->sourceFrame==next);
 assert(provider.statistics().attempts==2&&provider.statistics().captures==2&&nextReader.liveReads==0);
 // Old queued work cannot replace a newer serial or masquerade as a rewind.
 assert(!acquire(provider,readers[0],radar::SceneConsumer::Main,5130));assert(bank.get(1,3,1,5130,true,next)==nextFrame);
 auto late=std::make_shared<radar::Frame>(frame);late->observedMs=nextFrame->observedMs+1000;bank.publish(1,3,true,late);assert(bank.get(1,3,1,5130,true,next)==nextFrame);
 auto rewound=token(3,2,5140);Reader rewindReader(rewound);auto rewindFrame=acquire(provider,rewindReader,radar::SceneConsumer::Minimap,5140);assert(rewindFrame&&rewindFrame->frame==2);
 // Main disabled: Minimap is a complete producer and Watch reuses its bank.
 radar::SceneBank onlyBank;radar::SharedSceneProvider<Reader>only(onlyBank);Reader mini(first),watchReader(first);
 auto miniFrame=acquire(only,mini,radar::SceneConsumer::Minimap,100);assert(miniFrame&&acquire(only,watchReader,radar::SceneConsumer::Watch,100)==miniFrame);
 assert(only.statistics().captures==1&&only.statistics().attempts==1&&mini.liveReads+watchReader.liveReads==0);
 // Opening Watch on a paused source should upgrade a 2D minimap once.
 radar::SceneBank pausedBank;radar::SharedSceneProvider<Reader>paused(pausedBank);
 Reader diagram(first),watchLater(first);
 auto mapOnly=paused.acquire(diagram,1,3,1,100,radar::SceneConsumer::Minimap,false,false,false);
 assert(mapOnly&&mapOnly->terrain->art.empty());
 auto upgraded=acquire(paused,watchLater,radar::SceneConsumer::Watch,600);
 assert(upgraded&&!upgraded->terrain->art.empty()&&upgraded->sourceFrame==first&&upgraded->observationTick==100);
 assert(acquire(paused,watchLater,radar::SceneConsumer::Watch,601)==upgraded);
 assert(paused.statistics().attempts==2&&paused.statistics().captures==2&&diagram.liveReads+watchLater.liveReads==0);
 // Missing dynamic input is deferred without RPM fallback or a same-frame
 // retry storm. A later complete raw publication is the recovery boundary.
 radar::SceneBank failedBank;radar::SharedSceneProvider<Reader>failed(failedBank);auto missing=token(4,12,5200,Body&~4095u);Reader incomplete(missing),again(missing);
 assert(!acquire(failed,incomplete,radar::SceneConsumer::Main,5200)&&!incomplete.complete);
 assert(!acquire(failed,again,radar::SceneConsumer::Watch,5200)&&failed.statistics().attempts==1&&!failedBank.get(1,3,1,5200,true));
 auto recovered=token(5,13,5220);Reader complete(recovered);assert(acquire(failed,complete,radar::SceneConsumer::Minimap,5220));
 assert(failed.statistics().attempts==2&&failed.statistics().captures==1&&incomplete.liveReads+again.liveReads+complete.liveReads==0);
 // The optional cloak policy signature is now sampled only when actual
 // native appearance depends on it. A normal visible actor must not
 // invalidate a sealed scene because an irrelevant signature is absent.
 radar::SceneBank unusedBank;radar::SharedSceneProvider<Reader>unused(unusedBank);
 auto unusedProbe=token(6,14,5230,0x703000);Reader unusedReader(unusedProbe);
 assert(acquire(unused,unusedReader,radar::SceneConsumer::Watch,5230)&&unusedReader.complete&&unusedReader.missing.empty());
 // Exercise the policy path with a fully cloaked, non-owned, unsensed
 // actor in a real-window observation. Known failed patch-signature
 // probes retain the documented default policy; unobserved required
 // probes and failed object bytes stay incomplete.
 put(Body+0x220,2);put(0xB73550,1u);
 radar::SceneBank optionalBank;radar::SharedSceneProvider<Reader>optional(optionalBank);auto probeFailed=token(6,14,5240,0,0x703000);Reader optionalReader(probeFailed);
 assert(acquire(optional,optionalReader,radar::SceneConsumer::Watch,5240)&&optionalReader.complete);
 auto bodyFailed=token(7,15,5273,0,Body);Reader requiredReader(bodyFailed);assert(!acquire(optional,requiredReader,radar::SceneConsumer::Watch,5273)&&!requiredReader.complete);
 auto probeMissing=token(8,16,5290,0x703000);Reader missingProbe(probeMissing);assert(!acquire(optional,missingProbe,radar::SceneConsumer::Watch,5290)&&!missingProbe.complete);
 assert(missingProbe.missing.count({0x703A09,5})==1);
 assert(unusedReader.liveReads+optionalReader.liveReads+requiredReader.liveReads+missingProbe.liveReads==0);
 put(Body+0x220,0);put(0xB73550,0u);
 // Reusing a PID and the same heap addresses does not reuse the old scene
 // after either Runtime incarnation or Host connection identity changes.
 auto restarted=std::make_shared<worldframe::Snapshot>();auto identity=first->key;identity.generationLow=99;identity.connectionLow=42;identity.tick=5300;
 assert(restarted->import(identity,first->counters,first->pages.data(),first->pages.size()));Reader restartedReader(restarted);
 auto restartedFrame=acquire(provider,restartedReader,radar::SceneConsumer::Watch,5300);assert(restartedFrame&&restartedFrame->sourceFrame==restarted&&restartedFrame!=frames[0]);
 Reader nested(first);nested.markWorldIncomplete();
 {radar::FrameScope inner(nested,3,next);assert(inner&&nested.current==next&&nested.complete&&nested.demand==(worldframe::Base|worldframe::Visual|worldframe::HostVisualPassengers));}
 assert(nested.current==first&&!nested.complete&&nested.demand==worldframe::Base);
 {radar::FrameScope same(nested,3,first);assert(same&&nested.current==first&&!nested.complete);}
 assert(nested.current==first&&!nested.complete);
 Reader changedDemand(first);
 {radar::FrameScope inner(changedDemand,3,first,worldframe::Visual);assert(inner&&changedDemand.complete);changedDemand.markWorldIncomplete();}
 assert(changedDemand.current==first&&!changedDemand.complete&&changedDemand.demand==worldframe::Base);
 Reader independentFailure(first);
 {radar::FrameScope inner(independentFailure,3,next,worldframe::Visual);assert(inner&&independentFailure.complete);independentFailure.markWorldIncomplete();}
 assert(independentFailure.current==first&&independentFailure.complete&&independentFailure.demand==worldframe::Base);


 setup();auto control=token(20,17,6000);
 auto visual=[&](uint64_t revision){auto v=std::make_shared<worldframe::Snapshot>();assert(v->extendVisual(control));v->visualSerial=revision;assert(v->seal());return v;};
 auto va=visual(1),vb=visual(2);radar::SceneBank visualBank;radar::SharedSceneProvider<Reader>visualProvider(visualBank);Reader ar(va),br(vb),old(va);
 auto a=acquire(visualProvider,ar,radar::SceneConsumer::Main,6000);assert(a);
 auto b=acquire(visualProvider,br,radar::SceneConsumer::Main,6001);assert(b&&b!=a&&b->sourceFrame==vb);
 assert(!acquire(visualProvider,old,radar::SceneConsumer::Watch,6002));
 Reader parent(control);{radar::FrameScope child(parent,3,va,worldframe::Resources);assert(child);parent.markWorldIncomplete();}
 assert(parent.current==control&&parent.complete);

 // Runtime display and Host fallback serials belong to different counters.
 // Switching either way must accept a newer observation even on a paused
 // game frame. A restarted display worker may reuse its first serial.
 radar::SceneBank mixedBank;radar::SharedSceneProvider<Reader>mixed(mixedBank);
 auto observation=[&](uint32_t serial,uint32_t tick,bool independent){
  auto out=std::make_shared<worldframe::Snapshot>();auto k=control->key;
  k.serial=serial;k.tick=tick;
  if(independent)k.demand=worldframe::DisplayGraphKeyBit|worldframe::ObservationOnlyKeyBit|worldframe::Visual|worldframe::Base;
  assert(out->import(k,control->counters,control->pages.data(),control->pages.size()));
  if(independent){out->visualTick=tick;out->visualSerial=serial;}
  return out;
 };
 auto fallback=observation(500,6100,false),display=observation(1,6101,true);
 Reader fallbackReader(fallback),displayReader(display);
 auto fallbackScene=acquire(mixed,fallbackReader,radar::SceneConsumer::Main,6100);assert(fallbackScene);
 auto displayScene=acquire(mixed,displayReader,radar::SceneConsumer::Watch,6101);
 assert(displayScene&&displayScene->sourceFrame==display&&displayScene!=fallbackScene);
 assert(mixedBank.get(1,3,1,6101,true,display)==displayScene);
 auto laterContext=radar::publicationContext([&](uint32_t p,void*out,size_t n){return displayReader.read(p,out,n);});
 ++laterContext.frame;
 assert(radar::recentMarkers(*displayScene,laterContext,20000));
 assert(mixedBank.get(1,3,1,20000,true)==displayScene);
 auto different=std::make_shared<worldframe::Snapshot>();auto differentKey=display->key;++differentKey.generationLow;
 different->reset(differentKey);assert(different->seal());
 assert(!mixedBank.get(1,3,1,20000,true,different));
 assert(!acquire(mixed,fallbackReader,radar::SceneConsumer::Main,6102));
 auto displayLater=observation(1,6103,true);Reader displayLaterReader(displayLater);
 auto laterScene=acquire(mixed,displayLaterReader,radar::SceneConsumer::Main,6103);
 assert(laterScene&&laterScene->sourceFrame==displayLater&&laterScene!=displayScene);
 auto fallbackLater=observation(501,6104,false);Reader fallbackLaterReader(fallbackLater);
 auto recoveredScene=acquire(mixed,fallbackLaterReader,radar::SceneConsumer::Main,6104);
 assert(recoveredScene&&recoveredScene->sourceFrame==fallbackLater);
 assert(mixedBank.get(1,3,1,6104,true,fallbackLater)==recoveredScene);
 assert(!acquire(mixed,displayLaterReader,radar::SceneConsumer::Watch,6105));
 assert(mixed.statistics().captures==4);
 
 // A paused cold start with more than one terrain chunk must finish even
 // when the first minimap attempt was still building its diagram.
 setup();memory.resize(0x1800000);
 const mapbounds::Bounds large{160,160,0,0,160,160};
 put(radar::Map+0xF4,std::array<int,6>{{160,160,0,0,160,160}});
 unsigned placed=0;
 for(int y=1;y<512&&placed<17000;++y)for(int x=1;x<512&&placed<17000;++x){
  if(!large.legal(x,y))continue;
  const uint32_t address=0xC00000+placed*0x180;
  put(Cells+uint32_t(y*512+x)*4,address);
  put(address+0x24,std::array<int16_t,2>{{int16_t(x),int16_t(y)}});
  put(address+0x44,-1);put(address+0x48,-1);
  ++placed;
 }
 assert(placed==17000);
 auto big=token(30,22,6200);Reader bigDiagram(big),bigWatch(big);
 radar::SceneBank bigBank;radar::SharedSceneProvider<Reader>bigProvider(bigBank);
 assert(!bigProvider.acquire(bigDiagram,1,3,1,6200,radar::SceneConsumer::Minimap,false,false,false)&&bigDiagram.complete);
 assert(!acquire(bigProvider,bigWatch,radar::SceneConsumer::Watch,6201)&&bigWatch.complete);
 auto largeScene=acquire(bigProvider,bigWatch,radar::SceneConsumer::Watch,6202);
 assert(largeScene&&largeScene->sourceFrame==big&&largeScene->observationTick==6200&&largeScene->terrain->art.size()==512*512);
 assert(bigProvider.statistics().attempts==3&&bigProvider.statistics().captures==1&&bigDiagram.liveReads+bigWatch.liveReads==0);
 std::puts("PASS sealed shared scene: concurrent consumers, no live fallback, common body/camera anchor, paused diagram upgrade and large-map completion, late effects, old serial/rewind, missing-input recovery and strict/optional failures");
}
