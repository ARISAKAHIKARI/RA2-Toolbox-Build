#define WORLD_FRAME_PLATFORM_FIXTURE
#define WORLD_FRAME_FIXTURE_ONLY
#include "world_frame_core.cpp"
#include "../../external_reader/source/shared_reader.h"
#include "../source/world_capture_admission.h"
namespace authority {
using namespace fixture;
void run(){
 {
  using namespace assist::capturepolicy;
  CHECK(backgroundGraphOnly(true,HostGraph,false,false));
  CHECK(!backgroundGraphOnly(true,HostGraph|TechState,false,false));
  CHECK(!backgroundGraphOnly(true,HostGraph,true,false));
  CHECK(!backgroundGraphOnly(true,HostGraph,false,true));
  CHECK(!backgroundGraphOnly(false,HostGraph,false,false));
  BackgroundGraphRetry retry;CHECK(!retry.defer(7,1,2,3,100));
  retry.record(7,1,2,3,100,false);CHECK(retry.defer(7,1,2,3,115));
  CHECK(!retry.defer(7,1,2,3,116));CHECK(!retry.defer(8,1,2,3,101));
  CHECK(!retry.defer(7,2,2,3,101));CHECK(!retry.defer(7,1,3,3,101));CHECK(!retry.defer(7,1,2,4,101));
  retry.record(7,1,2,3,116,false);CHECK(retry.delay==32&&retry.defer(7,1,2,3,147));
  retry.record(7,1,2,3,148,false);retry.record(7,1,2,3,212,false);CHECK(retry.delay==64);
  retry.record(7,1,2,3,276,true);CHECK(!retry.defer(7,1,2,3,277));
  retry.record(7,1,2,3,0xfffffff8u,false);CHECK(retry.defer(7,1,2,3,2));CHECK(!retry.defer(7,1,2,3,8));
 }

 // The independently published reservation facts must distinguish a
 // successful empty tab from a failed read; no partial observation escapes.
 {
  using assist::construction::NativeObservation;
  constexpr uint32_t owner=0x1100000;
  int tab=1,frame=42,counts[4]={1,0,1,0};uint32_t liveOwner=owner;
  bool fail=false,advance=false;
  auto read=[&](uint32_t at,void*out,size_t size){
   if(at==0xA83D4C&&size==4){memcpy(out,&liveOwner,4);return true;}
   if(at==0xA8ED84&&size==4){memcpy(out,&frame,4);if(advance)++frame;return true;}
   if(at==0x87F7E8+0x539C&&size==4){memcpy(out,&tab,4);return true;}
   for(unsigned n=0;n<4;++n){
    const uint32_t strip=0x87F7E8+0x1544+n*3988;
    if(at==strip+84&&size==4){memcpy(out,&counts[n],4);return true;}
    if(at==strip+88&&size==52){if(fail&&n==2)return false;
     int32_t cameo[13]{};cameo[0]=int32_t(n+8);cameo[1]=n==2?16:7;memcpy(out,cameo,size);return true;}
   }
   return false;
  };
  NativeObservation observation{};
  CHECK(assist::construction::observeNativeSidebar(read,7,owner,100,observation));
  CHECK(observation.valid(7,owner)&&observation.tab==1&&observation.tabs[1].count==0&&observation.tabs[2].items[0].kind==16);
  CHECK(!observation.valid(8,owner)&&!observation.valid(7,owner+4));
  fail=true;CHECK(!assist::construction::observeNativeSidebar(read,7,owner,200,observation)&&observation.tick==100);
  fail=false;advance=true;CHECK(!assist::construction::observeNativeSidebar(read,7,owner,200,observation)&&observation.tick==100);
  advance=false;counts[0]=76;CHECK(!assist::construction::observeNativeSidebar(read,7,owner,200,observation)&&observation.tick==100);
  counts[0]=0;counts[2]=0;CHECK(assist::construction::observeNativeSidebar(read,7,owner,300,observation)&&observation.tick==300&&observation.tabs[0].count==0);
 }
 currentPid=HostPid;fixture::clock=2000;auto client=worldframe::acquireClient(GamePid,1);client->subscribe(1,worldframe::Base);
 currentPid=GamePid;worldframe::Server control;CHECK(control.wanted(HostPid,fixture::clock));worldframe::Server writer(worldframe::Server::Role::PublicationOnly);CHECK(writer.wanted(HostPid,fixture::clock));
 worldframe::Snapshot frame;fillPages(frame,4,1,1);control.observe(frame.key);CHECK(writer.observes(frame.key));CHECK(writer.publish(frame));currentPid=HostPid;auto first=client->acquire(7);CHECK(first);
 currentPid=GamePid;fillPages(frame,4,2,1);control.observe(frame.key);unsigned boundaries=0;
 // Force retirement at the final cancellation check, just before commit.
 CHECK(writer.publish(frame,[&]{if(++boundaries==3)control.retire();return true;}));CHECK(boundaries==3&&channel()->active>=0&&channel()->observedTick==0);
 currentPid=HostPid;CHECK(!client->acquire(7)&&!client->accepts(first));
 currentPid=GamePid;auto newer=frame.key;++newer.generationLow;control.observe(newer);CHECK(!writer.observes(frame.key));
 currentPid=HostPid;CHECK(!client->acquire(7));
 currentPid=GamePid;frame.key=newer;frame.key.serial=3;CHECK(writer.publish(frame,[&]{return writer.observes(frame.key);}));const auto observationSeq=channel()->observationSeq;
 currentPid=HostPid;auto third=client->acquire(7);CHECK(third&&third->key.serial==3);currentPid=GamePid;
 writer.disconnect();CHECK(channel()->observationSeq==observationSeq&&channel()->observedTick==2000&&channel()->active>=0);
 currentPid=HostPid;CHECK(client->acquire(7)==third);
 // Independent display slots cannot overwrite command bytes or provenance.
 client->subscribe(2,worldframe::Resources);
 using Display=worldframe::DisplayReadState;
 Display displayStatus=Display::NotRequested;
 CHECK(!client->acquireDisplay(7,worldframe::Resources,&displayStatus)&&displayStatus==Display::NoSlot);
 currentPid=GamePid;worldframe::Server displayWriter(worldframe::Server::Role::DisplayPublicationOnly);
 CHECK(displayWriter.wanted(HostPid,fixture::clock));
 worldframe::Snapshot display;fillPages(display,2,3,1,newer.generationLow);
 display.key=newer;display.key.serial=90;display.key.frame+=3;
 CHECK(displayWriter.observes(display.key)&&!control.observes(display.key));
 display.key.demand=worldframe::DisplayGraphKeyBit|worldframe::ObservationOnlyKeyBit|worldframe::Base|worldframe::Resources;
 const LONG commandSlot=channel()->active;
 CHECK(!control.publish(display));CHECK(!displayWriter.publish(frame));
 auto prepared=std::make_unique<external::presentation::Tactical>();
 using Options=external::presentation::Options;
 using Tactical=external::presentation::Tactical;
 prepared->options.features=Options::Enemies|Options::Panel|Options::InspectCargo;
 prepared->state.status=prepared->state.renderStatus=1;prepared->state.match=7;prepared->state.frame=10;prepared->state.sampledTick=100;prepared->state.cameraX=42;
 prepared->enemies.match=7;prepared->enemies.frame=10;prepared->enemies.tick=100;
 prepared->panel.match=7;prepared->panel.frame=10;
 prepared->complete=Tactical::Enemies|Tactical::Panel;
 CHECK(!displayWriter.publish(display,[]{return true;},prepared.get()));
 prepared->finishCargo(true,nullptr);
 prepared->enemies.count=1;prepared->enemies.items[0].id=41;
 prepared->panel.selected=1;prepared->panel.single.id=42;
 prepared->cargo.count=1;prepared->cargo.bubbles[0].groupCount=1;
 prepared->cargo.bubbles[0].groups[0].count=43;
 // Explicitly absent cargo can never be confused with a successful empty
 // group. A held group keeps the original observation stamp.
 {auto trial=std::make_unique<Tactical>(*prepared);
  trial->state.frame=10;trial->state.sampledTick=100;trial->state.cameraX=42;
  trial->finishCargo(true,nullptr);CHECK(trial->ready()&&trial->cargo.tick==100);
  auto old=std::make_unique<external::presentation::Cargo>(trial->cargo);
  trial->state.frame=11;trial->state.sampledTick=200;trial->state.cameraX=55;
  trial->cargo.count=0;trial->finishCargo(false,old.get());
  CHECK(trial->ready()&&trial->retained==Tactical::Passengers&&trial->cargo.count==1&&trial->cargo.frame==10&&trial->cargo.tick==100&&trial->cargo.cameraX==42);
  trial->finishCargo(false,nullptr);CHECK(trial->ready()&&trial->unavailable==Tactical::Passengers&&!(trial->complete&Tactical::Passengers)&&!trial->cargo.count);
  trial->complete&=~uint32_t(Tactical::Panel);CHECK(!trial->ready());
  trial->finishGroups(nullptr);CHECK(trial->ready()&&(trial->unavailable&Tactical::Panel));
  auto accepted=std::make_unique<Tactical>(*prepared);accepted->state.match=7;accepted->state.frame=10;accepted->state.cameraX=42;
  accepted->enemies.match=7;accepted->enemies.frame=10;accepted->enemies.tick=100;accepted->enemies.items[0].x=50;
  accepted->panel.match=7;accepted->panel.frame=10;
  trial->state.match=7;trial->state.frame=11;trial->state.cameraX=55;
  trial->complete&=~uint32_t(Tactical::Enemies|Tactical::Panel);trial->unavailable=0;trial->retained=0;
  trial->finishCargo(true,nullptr);trial->finishGroups(accepted.get());
  CHECK(trial->ready()&&(trial->retained&Tactical::Panel)&&(trial->retained&Tactical::Enemies));
  CHECK(trial->panel.frame==10&&trial->enemies.frame==10&&trial->enemies.tick==100&&trial->enemies.items[0].x==37);
  trial->state.sampledTick=100;trial->state.factories=4;trial->state.busyFactories=2;
  trial->production.capture(trial->state,3,0,1,168);
  trial->aircraft={7,100,12,11,1,2};
  trial->finishAuxiliary();CHECK(trial->ready()&&(trial->complete&Tactical::Production)&&(trial->complete&Tactical::Aircraft)&&!(trial->retained&Tactical::Production));
  trial->state.sampledTick=200;trial->state.frame=12;trial->productionFailed=trial->aircraftFailed=true;
  trial->finishAuxiliary();CHECK(trial->ready()&&(trial->retained&Tactical::Production)&&(trial->retained&Tactical::Aircraft)&&trial->production.tick==100&&trial->aircraft.tick==100);
  trial->production={};trial->aircraft={};trial->finishAuxiliary();CHECK(trial->ready()&&(trial->unavailable&Tactical::Production)&&(trial->unavailable&Tactical::Aircraft)&&!trial->state.factories);
  // Rally is a complete, same-frame presentation group: empty is distinct
  // from unavailable; old coordinates are never borrowed into a new frame.
  trial->options.features|=external::presentation::Options::AirportRally;
  CHECK(!trial->ready());
  trial->rally={7,200,12,1,10,20,30,40};trial->finishAuxiliary();
  CHECK(trial->ready()&&(trial->complete&Tactical::Rally)&&trial->rally.present&&trial->rally.tx==30);
  trial->rally.present=0;trial->finishAuxiliary();CHECK(trial->ready()&&(trial->complete&Tactical::Rally)&&!trial->rally.present);
  trial->rally.present=1;++trial->state.frame;trial->finishAuxiliary();
  CHECK(trial->ready()&&(trial->unavailable&Tactical::Rally)&&!(trial->complete&Tactical::Rally)&&!trial->rally.present);
  trial->rally={8,200,13,1,10,20,30,40};trial->finishAuxiliary();
  CHECK(trial->ready()&&(trial->unavailable&Tactical::Rally)&&!trial->rally.present);
  trial->options.features&=~uint32_t(external::presentation::Options::AirportRally);trial->finishAuxiliary();
  CHECK(trial->ready()&&!(trial->unavailable&Tactical::Rally)&&!(trial->complete&Tactical::Rally));
  trial->options.features|=external::presentation::Options::SuperweaponPanel;
  CHECK(!trial->ready());
  trial->superweapons.match=7;trial->superweapons.tick=200;trial->superweapons.frame=13;
  trial->superweapons.screenW=2560;trial->superweapons.screenH=1440;trial->superweapons.mapRight=2400;
  trial->finishAuxiliary();CHECK(trial->ready()&&(trial->complete&Tactical::Superweapons)&&!trial->superweapons.count);
  trial->superweapons.count=257;trial->finishAuxiliary();CHECK(trial->ready()&&(trial->unavailable&Tactical::Superweapons)&&!trial->superweapons.count);
 }
 CHECK(displayWriter.publish(display,[]{return true;},prepared.get()));
 CHECK(channel()->active==commandSlot&&channel()->displayActive>=0);
 currentPid=HostPid;auto visual=client->acquireDisplay(7,worldframe::Resources,&displayStatus);
 CHECK(displayStatus==Display::Ready&&visual&&visual->key.serial==90&&visual->pageCount()==2&&client->accepts(visual));
 CHECK(visual->key.frame>newer.frame&&!client->displayRetired(visual));
 CHECK(client->acquire(7)==third);
 CHECK(!client->acquireDisplay(7,worldframe::Visual,&displayStatus)&&displayStatus==Display::ProfileMismatch);
 CHECK(!client->acquireDisplay(8,worldframe::Resources,&displayStatus)&&displayStatus==Display::WrongWorld);
 CHECK(!client->acquireDisplay(7,worldframe::Base,&displayStatus)&&displayStatus==Display::NotRequested);
 CHECK(client->acquireDisplay(7,worldframe::Resources)==visual);
 CHECK(visual->tacticalDisplay&&visual->tacticalDisplay->state.cameraX==42);
 // Exclusive Snapshot moves must transfer the prepared display with its key.
 {worldframe::Snapshot a,b;a.key=visual->key;a.tacticalDisplay=visual->tacticalDisplay;
  b.key=third->key;a.swap(b);
  CHECK(!a.tacticalDisplay&&b.tacticalDisplay==visual->tacticalDisplay&&b.key.serial==90);
  b.swap(a);CHECK(a.tacticalDisplay==visual->tacticalDisplay&&!b.tacticalDisplay&&a.key.serial==90);}
 fixture::clock+=3000;
 CHECK(client->acquireDisplay(7,worldframe::Resources)==visual&&client->accepts(visual));
 CHECK(!client->acquire(7)&&!client->accepts(third));
 client->subscribe(2,worldframe::Resources);
 external::presentation::Options viewportOptions{};
 client->configureDisplay(viewportOptions);
 const auto priorOptions=viewportOptions;
 viewportOptions.children.match=newer.match;viewportOptions.children.house=newer.house;
 viewportOptions.children.revision=1;viewportOptions.children.count=1;
 viewportOptions.children.selected[0]={33,0xA0000};
 CHECK(viewportOptions==priorOptions); // tactical graph reuse does not depend on this group
 client->configureDisplay(viewportOptions);
 worldframe::ViewportFrame viewport;viewport.world=newer;viewport.world.frame+=3;viewport.view.cameraX=111;
 currentPid=GamePid;control.observe(newer);
 worldframe::Server viewportWriter(worldframe::Server::Role::ViewportPublicationOnly);
 CHECK(viewportWriter.wanted(HostPid,fixture::clock));
 external::presentation::Options received{};
 CHECK(viewportWriter.displayOptions(received)&&received.children.same(viewportOptions.children));
 CHECK(received.children.selected[0].id==33&&received.children.selected[0].pointer==0xA0000);
 viewport.children.match=newer.match;viewport.children.house=newer.house;viewport.children.revision=1;
 viewport.children.frame=viewport.world.frame;viewport.children.memberCount=viewport.children.count=1;
 viewport.children.members[0]=33;viewport.children.units[0].id=33;
 CHECK(viewportWriter.publishViewport(viewport));
 auto backward=viewport;--backward.world.frame;CHECK(!viewportWriter.publishViewport(backward));
 currentPid=HostPid;worldframe::ViewportFrame viewportCopy;
 CHECK(client->acquireViewport(7,viewportCopy)&&viewportCopy.view.cameraX==111);
 CHECK(viewportCopy.children.valid(viewportOptions.children)&&viewportCopy.children.units[0].id==33);
 currentPid=GamePid;const LONG initialSlot=channel()->displayActive;
 for(int i=1;i<=6;++i){
  fillPages(display,2,3,1,newer.generationLow);
  display.key=newer;display.key.serial=90+i;display.key.frame+=3;
  display.key.demand=worldframe::DisplayGraphKeyBit|worldframe::ObservationOnlyKeyBit|worldframe::Base|worldframe::Resources;
  prepared->state.cameraX=42+i;viewport.view.cameraX=111+i;
  prepared->enemies.items[0].id=41+i;prepared->panel.single.id=42+i;
  prepared->cargo.bubbles[0].groups[0].count=43+i;
  CHECK(displayWriter.publish(display,[]{return true;},prepared.get()));
  --display.key.frame;CHECK(!displayWriter.publish(display,[]{return true;},prepared.get()));++display.key.frame;
  CHECK(viewportWriter.publishViewport(viewport));
  CHECK(channel()->displayActive==(initialSlot+i)%worldframe::DisplaySlots);
 }
 currentPid=HostPid;
 uint32_t pinnedValue=0;
 CHECK(visual->pageCount()==2&&visual->read(0x10000000,&pinnedValue,4)&&pinnedValue==0x03030303u);
 CHECK(visual->key.serial==90&&visual->tacticalDisplay->state.cameraX==42&&viewportCopy.view.cameraX==111);
 auto latest=client->acquireDisplay(7,worldframe::Resources);
 CHECK(latest&&latest->key.serial==96&&latest->tacticalDisplay->state.cameraX==48);
 CHECK(client->accepts(visual)&&!client->displayRetired(visual));
 fixture::clock+=10000;
 CHECK(client->accepts(visual)&&!client->displayRetired(visual));
 CHECK(latest->tacticalDisplay->enemies.items[0].id==47&&latest->tacticalDisplay->panel.single.id==48&&
       latest->tacticalDisplay->cargo.bubbles[0].groups[0].count==49);
 CHECK(visual->tacticalDisplay->enemies.items[0].id==41&&visual->tacticalDisplay->panel.single.id==42&&
       visual->tacticalDisplay->cargo.bubbles[0].groups[0].count==43);
 CHECK(client->acquireViewport(7,viewportCopy)&&viewportCopy.view.cameraX==117);
 // Tactical publications have independent slots, demand leases and copies.
 client->subscribe(3,worldframe::HostVisualBase);
 currentPid=GamePid;control.observe(newer);
 worldframe::Server tacticalWriter(worldframe::Server::Role::TacticalPublicationOnly);
 CHECK(tacticalWriter.wanted(HostPid,fixture::clock));
 CHECK(tacticalWriter.displayLaneDemand()&worldframe::HostVisualBase);
 worldframe::DisplayHealth health;health.match=7;health.attempts=2;health.finish(worldframe::DisplayStage::Budget,fixture::clock);health.finish(worldframe::DisplayStage::Ready,fixture::clock);
 tacticalWriter.reportDisplayHealth(health);
 currentPid=HostPid;worldframe::DisplayHealth copyHealth;CHECK(client->displayHealth(true,copyHealth)&&copyHealth.published==1&&copyHealth.failures==1&&copyHealth.consecutive==0&&copyHealth.maxConsecutive==1);CHECK(!client->displayHealth(false,copyHealth));currentPid=GamePid;
 display.key.demand=worldframe::DisplayGraphKeyBit|worldframe::ObservationOnlyKeyBit|worldframe::TacticalLaneKeyBit|worldframe::Base|worldframe::HostVisualBase;
 display.key.serial=201;
 CHECK(!displayWriter.publish(display));CHECK(tacticalWriter.publish(display,[]{return true;},prepared.get()));
 currentPid=HostPid;auto tactical=client->acquireDisplay(7,worldframe::HostVisualBase);
 CHECK(tactical&&tactical->key.serial==201&&client->accepts(visual)&&client->accepts(tactical));
 CHECK(client->acquireDisplay(7,worldframe::Resources)==latest);
 // Pause a scene import at the payload map boundary, then consume the
 // independent tactical lane, viewport and subscription on the same client.
 // The old global import lock deadlocked at this reentrant test seam.
 client->subscribe(2,worldframe::Resources);
 currentPid=GamePid;
 fillPages(display,4,3,1,newer.generationLow);display.key=newer;display.key.serial=202;display.key.frame+=3;
 display.key.demand=worldframe::DisplayGraphKeyBit|worldframe::ObservationOnlyKeyBit|worldframe::Base|worldframe::Resources;
 CHECK(displayWriter.publish(display));
 currentPid=HostPid;
 bool independent=false;
 onConsumerMap=[&]{
  client->subscribe(3,worldframe::HostVisualBase);
  CHECK(client->acquireDisplay(7,worldframe::HostVisualBase)==tactical);
  CHECK(client->acquireViewport(7,viewportCopy));
  CHECK(client->accepts(tactical));
  independent=true;
 };
 auto nextScene=client->acquireDisplay(7,worldframe::Resources);
 CHECK(independent&&nextScene&&nextScene->key.serial==202&&client->accepts(latest));
 currentPid=GamePid;
 // A real lifecycle rewind retires the old generation even if its map
 // pointers are unchanged. No future-frame display survives that boundary.
 auto rewound=newer;--rewound.frame;++rewound.generationLow;control.observe(rewound);
 currentPid=HostPid;CHECK(!client->accepts(nextScene)&&client->displayRetired(nextScene)&&!client->acquireViewport(7,viewportCopy));
 currentPid=GamePid;tacticalWriter.disconnect();
 currentPid=GamePid;control.observe(newer);
 currentPid=GamePid;displayWriter.disconnect();CHECK(channel()->observedTick==fixture::clock&&channel()->active==commandSlot);
 currentPid=HostPid;
 // Retirement uses tick zero, including the first 500 ms after boot/wrap.
 fixture::clock=100;channel()->observedTick=0;CHECK(!client->unchanged(third,100)&&!client->accepts(third)&&!client->acquire(7));
 currentPid=GamePid;control.disconnect();currentPid=HostPid;CHECK(!client->acquire(7)&&!client->accepts(visual)&&!client->acquireViewport(7,viewportCopy));
 {
  namespace trace=external::readfallback;
  Memory memory;gameMemory=&memory;memory.partialPages.insert(0x12000);
  external::ProcessReader reader;CHECK(reader.open(GamePid));
  trace::CallSites sites;reader.readFallback.callSites=&sites;
  external::SharedReadView view{&reader};
  uint32_t field=0;
  const auto before=reader.totalRemoteCalls;
  unsigned untaggedLine=0;
  {
   trace::EventScope tick(reader.readFallback,trace::Event::ControlTick);
   untaggedLine=__LINE__+1;
   CHECK(view.fresh(0x12000,&field,sizeof field));
   trace::Scope display(reader.readFallback,trace::Site::RenderHandoff);
   CHECK(reader.readFresh(0x12000,&field,sizeof field));
   {trace::Scope minimap(reader.readFallback,trace::Site::Minimap);
    trace::EventScope notification(reader.readFallback,trace::Event::RuntimeNotify);
    reader.prefetch({0x14000,0x15000},4);
    CHECK(reader.read(0x12000,&field,sizeof field));}
   memory.denied.emplace_back(0x12000,sizeof field);
   CHECK(!reader.readLive(0x12000,&field,sizeof field));
  }
  CHECK(reader.readFallback.site==trace::Site::Unattributed&&reader.readFallback.event==trace::Event::Other&&reader.totalRemoteCalls-before==6);
  CHECK(!reader.readFresh(0,&field,sizeof field)&&reader.totalRemoteCalls-before==6);
  const auto line=trace::summarize(reader.readFallback.totals,{});
  CHECK(line.find(L"render-handoff/no-world-scope=1/4/0")!=std::wstring::npos);
  CHECK(line.find(L"minimap/page-cache-fallback=1/4/0")!=std::wstring::npos);
  CHECK(line.find(L"minimap/page-fill=1/4096/1")!=std::wstring::npos);
  CHECK(line.find(L"minimap/prefetch=1/8192/0")!=std::wstring::npos);
  CHECK(line.find(L"render-handoff/explicit-live=1/4/1")!=std::wstring::npos);
  CHECK(trace::summarize(reader.readFallback.totals,reader.readFallback.totals).empty());
  const auto breakdown=sites.summarize();
  CHECK(breakdown.find(L"calls=6 unattributedCalls=1 listedCalls=6 otherCalls=0 overflow=0/0/0")!=std::wstring::npos);
  CHECK(breakdown.find(L"control-tick/unattributed/no-world-scope/world_frame_authority.cpp:"+
   std::to_wstring(untaggedLine)+L"=1/4/0")!=std::wstring::npos);
  CHECK(breakdown.find(L"runtime-notify/minimap/page-fill/")!=std::wstring::npos);
  CHECK(breakdown.find(L"control-tick/render-handoff/explicit-live/")!=std::wstring::npos);
  sites.reset();CHECK(sites.summarize().empty());
  // Force a full probe chain. Overflow must still appear in the window
  // counts, and neither absolute build paths nor pointer values are reported.
  for(unsigned i=0;i<10;++i)sites.record({"/build/private/test.cpp",1+128*i},trace::Site::Unattributed,
   trace::Cause::NoWorldScope,trace::Event::Other,4,false);
  const auto full=sites.summarize();
  CHECK(full.find(L"calls=10 unattributedCalls=10 listedCalls=8 otherCalls=0 overflow=2/8/2")!=std::wstring::npos);
  CHECK(full.find(L"/build/private/")==std::wstring::npos&&full.find(L"/test.cpp:")!=std::wstring::npos);
  gameMemory=nullptr;
 }
 std::puts("PASS fallbacks: display slot reasons, actual remote call attribution, nested scopes and window deltas");
 std::puts("PASS publication authority: independent writer, late commit after retirement rejected while fresh, old generation rejected, worker disconnect preserves game-owned observations and current frame");
}
}
int main(){authority::run();}
