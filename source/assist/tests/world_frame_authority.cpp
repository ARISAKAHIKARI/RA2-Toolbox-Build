#define WORLD_FRAME_PLATFORM_FIXTURE
#define WORLD_FRAME_FIXTURE_ONLY
#include "world_frame_core.cpp"
namespace authority {
using namespace fixture;
void run(){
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
 display.key=newer;display.key.serial=90;
 display.key.demand=worldframe::DisplayGraphKeyBit|worldframe::ObservationOnlyKeyBit|worldframe::Base|worldframe::Resources;
 const LONG commandSlot=channel()->active;
 CHECK(!control.publish(display));CHECK(!displayWriter.publish(frame));CHECK(displayWriter.publish(display));
 CHECK(channel()->active==commandSlot&&channel()->displayActive>=0);
 currentPid=HostPid;auto visual=client->acquireDisplay(7,worldframe::Resources,&displayStatus);
 CHECK(displayStatus==Display::Ready&&visual&&visual->key.serial==90&&visual->pages.size()==2&&client->accepts(visual));
 CHECK(client->acquire(7)==third);
 CHECK(!client->acquireDisplay(7,worldframe::Visual,&displayStatus)&&displayStatus==Display::ProfileMismatch);
 CHECK(!client->acquireDisplay(8,worldframe::Resources,&displayStatus)&&displayStatus==Display::WrongWorld);
 CHECK(!client->acquireDisplay(7,worldframe::Base,&displayStatus)&&displayStatus==Display::NotRequested);
 CHECK(client->acquireDisplay(7,worldframe::Resources)==visual);
 fixture::clock+=151;CHECK(!client->acquireDisplay(7,worldframe::Resources,&displayStatus)&&displayStatus==Display::Expired&&!client->accepts(visual));
 CHECK(client->acquire(7)==third);fixture::clock=2000;
 currentPid=GamePid;displayWriter.disconnect();CHECK(channel()->observedTick==2000&&channel()->active==commandSlot);
 currentPid=HostPid;
 // Retirement uses tick zero, including the first 500 ms after boot/wrap.
 fixture::clock=100;channel()->observedTick=0;CHECK(!client->unchanged(third,100)&&!client->accepts(third)&&!client->acquire(7));
 currentPid=GamePid;control.disconnect();currentPid=HostPid;CHECK(!client->acquire(7));
 {
  namespace trace=external::readfallback;
  Memory memory;gameMemory=&memory;memory.partialPages.insert(0x12000);
  external::ProcessReader reader;CHECK(reader.open(GamePid));
  uint32_t field=0;
  const auto before=reader.totalRemoteCalls;
  {
   trace::Scope display(reader.readFallback,trace::Site::RenderHandoff);
   CHECK(reader.readFresh(0x12000,&field,sizeof field));
   {trace::Scope minimap(reader.readFallback,trace::Site::Minimap);
    CHECK(reader.read(0x12000,&field,sizeof field));}
   memory.denied.emplace_back(0x12000,sizeof field);
   CHECK(!reader.readLive(0x12000,&field,sizeof field));
  }
  CHECK(reader.readFallback.site==trace::Site::Unattributed&&reader.totalRemoteCalls-before==4);
  const auto line=trace::summarize(reader.readFallback.totals,{});
  CHECK(line.find(L"render-handoff/no-world-scope=1/4/0")!=std::wstring::npos);
  CHECK(line.find(L"minimap/page-cache-fallback=1/4/0")!=std::wstring::npos);
  CHECK(line.find(L"render-handoff/explicit-live=1/4/1")!=std::wstring::npos);
  CHECK(trace::summarize(reader.readFallback.totals,reader.readFallback.totals).empty());
  gameMemory=nullptr;
 }
 std::puts("PASS fallbacks: display slot reasons, actual remote call attribution, nested scopes and window deltas");
 std::puts("PASS publication authority: independent writer, late commit after retirement rejected while fresh, old generation rejected, worker disconnect preserves game-owned observations and current frame");
}
}
int main(){authority::run();}
