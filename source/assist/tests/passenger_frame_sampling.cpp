// Production display/collector/ProcessReader/IPC with synthetic game bytes.
#define WORLD_FRAME_TEST_VISUAL_CACHE
#include "protocol.h"
#include "../../shared/source/world_frame_capture.h"
#include "../../shared/source/world_frame_catalogue.h"
#include "../../shared/source/world_frame_visual.h"
#include "../../external_reader/source/watch_view.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <climits>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <map>
#include "host_platform.h"
using namespace assist;
static external::ProcessReader externalReader;
static worldframe::Server frameServer;
static fixture::Memory memory;
static Snapshot snap{};
static Snapshot*externalData=&snap;
static uint32_t pid=fixture::GamePid,match=7,serial=0,optionFlags=0;
static bool enabled=true,unitPanelEnabled=false; // follows host display-demand toggle
static struct {bool passengerBubbles=true,dangerPassengers=false,passengerOwn=false,passengerAlways=false,passengerDangerOnly=false,enemyMarkers=false,enemySpecialOnly=false;}extra;
static uint32_t flags(){return optionFlags;}
namespace nativeviewhost {
struct Transform {bool active=false;uint32_t generation=1;struct {int w=0,h=0;}logical;};
struct Area {int x,y,w,h;};
static Area clip(const Transform&,int w,int h){return {0,0,w,h};}
static uint64_t key(const Transform&t){return t.generation;}
static bool localPoint(const Transform&,float&,float&){return true;}
}
#include "passenger_production.h"
#include "passenger_demand.h"
constexpr uint32_t Carrier=fixture::ActorA,Passenger=fixture::Passenger,CarrierType=fixture::Type;
constexpr uint32_t PassengerType=0x310100,Enemy=0x130000,PassengerName=0x700100;
static worldframe::Token token;
static void setup(){
 fixture::currentPid=fixture::HostPid;fixture::gameMemory=&memory;
 // Host VisualCache now validates live world identity against the sealed
 // control source. Seed the same standard scenario/map/session/active fields
 // as the transport fixture rather than asserting that blank game memory is
 // a valid visual observation.
 fixture::setup(memory);
 CHECK(externalReader.open(fixture::GamePid));snap.width=800;snap.height=600;snap.frame=100;snap.status=1;snap.match=match;
 memory.put(0xA83D4C,fixture::House);memory.put(0xA8B230,fixture::Scenario);memory.put(0xB0CD48,0.0866025403784);
 memory.vector(0xA8EC78,fixture::TechnoList,{Carrier});memory.vector(0xA8EB40,fixture::BuildingList,{});
 memory.vector(0xA80228,fixture::HouseList,{fixture::House,Enemy});memory.put(Enemy+0x30,1);
 memory.put(Carrier,0x7F5C70u);memory.put(Carrier+0x6C,100);memory.put(Carrier+0x74,uint8_t(1));memory.put(Carrier+0x90,uint8_t(1));memory.put(Carrier+0x10,42u);
 memory.put(Carrier+0x21C,Enemy);memory.put(Carrier+0x6C4,CarrierType);memory.put(Carrier+0x431,uint8_t(1));
 memory.put(Carrier+0x9C,1024);memory.put(Carrier+0xA0,512);memory.put(Carrier+0x114,1);memory.put(Carrier+0x118,Passenger);
 memory.put(Passenger,0x7EB058u);memory.put(Passenger+0x6C,100);memory.put(Passenger+0x11C,Carrier);memory.put(Passenger+0x6C0,PassengerType);
 // One ASCII character also has the same representation in the Linux wchar
 // test seam; no claim is made about rendering Windows UTF-16 here.
 memory.put(PassengerType+0x60,PassengerName);memory.put(PassengerName,uint16_t('G'));
 memory.put(PassengerType+0x898,fixture::Weapon);memory.put(fixture::Weapon+0x144,uint8_t(1));
 memory.put(fixture::Weapon+0xB4,2048);memory.put(fixture::Weapon+0xA0,fixture::Projectile);memory.put(fixture::Weapon+0xAC,fixture::Warhead);
}
// One actual producer capture per simulated logic frame. Consumers use the
// real shared-memory client to acquire the exact publication subsequently.
static void publish(uint32_t omittedPage=0,bool failedPage=false,uint32_t demand=0){
 CHECK(!externalReader.worldFrameActive());
 if(demand)externalReader.setWorldDemand(demand);else configureDemand();
 // Keep the lease alive without making a fresh visual capture from the
 // previous publication just before this test injects a missing page.
 const auto client=worldframe::acquireClient(externalReader.pid(),externalReader.generation());
 client->subscribe(uintptr_t(&externalReader),externalReader.worldDemand());
 fixture::currentPid=fixture::GamePid;CHECK(frameServer.wanted(fixture::HostPid,fixture::clock));
 auto key=fixture::key(++snap.frame);key.match=match;key.serial=++serial;key.tick=fixture::clock;key.demand=externalReader.worldDemand();
 // The running game advances its live frame before collecting the visual
 // extension; stale fixture frame 50 would correctly fail visualStamp().
 memory.put(0xA8ED84,snap.frame);
 key.connectionLow=uint32_t(frameServer.connection());key.connectionHigh=uint32_t(frameServer.connection()>>32);key.generationLow=77;
 worldframe::Snapshot frame;frame.reset(key);if(failedPage)memory.denied.push_back({omittedPage,4096});
 worldframe::CaptureGraph<fixture::Read> graph(frame,fixture::Read{&memory});CHECK(graph.capture(worldframe::runtimeDemand(key.demand),{}));CHECK(frame.seal());memory.denied.clear();
 worldframe::Snapshot filtered;const worldframe::Snapshot*chosen=&frame;
 if(omittedPage&&!failedPage){std::vector<worldframe::Page> pages;for(size_t i=0;i<frame.pages.size();++i)if(frame.pages[i].address!=omittedPage)pages.push_back(frame.pages[i]);CHECK(filtered.import(key,frame.counters,pages.data(),pages.size()));chosen=&filtered;}
 frameServer.observe(key);CHECK(frameServer.publish(*chosen));fixture::currentPid=fixture::HostPid;
 // The Host visual extension can legitimately repair a producer's missing
 // page by reading the same frame via its separate visual capture lane.
 // Deny the page in both captures to test a *failed* acquisition and ensure
 // that repeated failed paints never renew the 120-ms display lease.
 if(omittedPage)memory.denied.push_back({omittedPage,4096});
 CHECK(externalReader.beginWorldFrame(match));token=externalReader.worldFrameToken();externalReader.endWorldFrame();
 memory.denied.clear();
 if(omittedPage){uint32_t probe=0;CHECK(!token->read(Passenger,&probe,sizeof probe));}
 snap.match=match;snap.sampledTick=key.tick;externalData=&snap;externalReader.begin();memory.calls.clear();fixture::rpmCalls=0;
}
static void observed(){
 // A real paused Host keeps its subscription alive while the producer makes
 // an independent observation; heartbeat alone cannot authenticate the data.
 externalReader.beginWorldFrame(match,token);externalReader.endWorldFrame();
 fixture::currentPid=fixture::GamePid;frameServer.observe(token->key);fixture::currentPid=fixture::HostPid;
}
static void zeroLiveReads(){CHECK(fixture::rpmCalls==0&&memory.calls.empty());}
int main(){
 // Fast game: one display-only capture may span many logic frames in a
 // bounded wall-time window, while rollback/house/geometry remain strict.
 worldframe::VisualStamp a{},b{};a.valid=b.valid=true;a.scenario=b.scenario=10;
 a.cells=b.cells=0x180000;a.house=b.house=0x300000;
 a.count=b.count=100;a.session=b.session=2;a.bounds=b.bounds={0,0,64,64,128,128};
 a.rawWidth=b.rawWidth=128;a.rawHeight=b.rawHeight=128;
 a.frame=100;b.frame=190;
 CHECK(worldframe::coherentVisualCapture(a,b,20));
 CHECK(worldframe::coherentVisualCapture(a,b,150));
 CHECK(!worldframe::coherentVisualCapture(a,b,151));
 b.frame=99;CHECK(!worldframe::coherentVisualCapture(a,b,1));
 b.frame=190;++b.house;CHECK(!worldframe::coherentVisualCapture(a,b,1));--b.house;
 b.bounds[0]++;CHECK(!worldframe::coherentVisualCapture(a,b,1));--b.bounds[0];
 b.frame=a.frame;CHECK(worldframe::coherentVisualCapture(a,b,200));

 std::setvbuf(stdout,nullptr,_IONBF,0);
 setup();publish();
 CHECK(externalReader.worldDemand()==(worldframe::Base|worldframe::HostVisualBase|worldframe::HostVisualPassengers|worldframe::HostVisualCombat));
 CHECK(worldframe::runtimeDemand(externalReader.worldDemand())==worldframe::Base);
 auto first=passengerSample(fixture::clock,token);std::printf("first passenger paint: bubbles=%zu live_RPM=%zu\n",first.size(),fixture::rpmCalls);std::fflush(stdout);
 CHECK(first.size()==1&&first[0].id==42&&first[0].danger);zeroLiveReads();
 // A live value changes after capture. Rendering the sealed frame must retain
 // its observed position while avoiding any process read at display cadence.
 memory.put(Carrier+0x9C,8000);memory.put(PassengerType+0x60,0u);
 for(unsigned i=0;i<1000;++i){++fixture::clock;externalReader.begin();auto next=passengerSample(fixture::clock,token);CHECK(next.size()==1&&next[0].left==first[0].left);}
 zeroLiveReads();CHECK(token->key.serial==serial);
 std::puts("PASS 1000 paints of one logic frame: zero live RPM, immutable contents/position");
 memory.put(Carrier+0x9C,1024);memory.put(PassengerType+0x60,PassengerName);clearPassengerDisplay();
 fixture::clock=2000;publish();CHECK(passengerSample(2000,token).size()==1);
 fixture::clock=2020;publish(Passenger&~4095u);CHECK(passengerSample(2020,token).size()==1);zeroLiveReads();
 CHECK(passengerSample(2119,token).size()==1);CHECK(passengerSample(2120,token).empty());zeroLiveReads();
 fixture::clock=2140;publish(Passenger&~4095u,true);CHECK(passengerSample(2140,token).empty());zeroLiveReads();
 fixture::clock=2160;publish();CHECK(passengerSample(2160,token).size()==1);zeroLiveReads();
 std::puts("PASS missing/failed passenger page: no live fallback, 120ms lease never renewed, next complete frame recovers");
 CHECK(passengerSample(2161,token,false).size()==1);zeroLiveReads();
 CHECK(passengerSample(2279,token,false).size()==1);CHECK(passengerSample(2280,token,false).empty());zeroLiveReads();
 CHECK(passengerSample(2160,token).size()==1);++snap.cameraX;
 CHECK(passengerSample(2161,token,false).empty());--snap.cameraX;
 CHECK(passengerSample(2160,token).size()==1);extra.passengerAlways=true;
 CHECK(passengerSample(2161,token,false).empty());extra.passengerAlways=false;
 CHECK(passengerSample(2160,token).size()==1);extra.passengerDangerOnly=true;
 CHECK(passengerSample(2161,token,false).empty()); // old unfiltered bubble must not survive
 CHECK(passengerSample(2161,token).empty()); // the existing suicide-only fixture is excluded
 extra.passengerDangerOnly=false;
 std::puts("PASS unconfirmed world acquisition retains bubbles for 120ms without renewal; camera/options invalidate immediately");
 CHECK(passengerSample(2161,{}).empty());CHECK(passengerSample(2162,token,false).empty());zeroLiveReads();
 ++snap.frame;CHECK(passengerSample(2163,token).empty());--snap.frame;
 ++snap.match;CHECK(passengerSample(2164,token).empty());--snap.match;
 ++snap.sampledTick;CHECK(passengerSample(2165,token).empty());--snap.sampledTick;
 ++pid;CHECK(passengerSample(2166,token).empty());--pid;zeroLiveReads();
 CHECK(passengerSample(2167,token).size()==1);snap.chat=1;CHECK(passengerSample(2168,token).empty());snap.chat=0;
 enabled=false;CHECK(passengerSample(2169,token).empty());enabled=true;zeroLiveReads();
 fixture::currentPid=fixture::GamePid;frameServer.retire();fixture::currentPid=fixture::HostPid;CHECK(passengerSample(2170,token).empty());zeroLiveReads();
 std::puts("PASS no token/unconfirmed/wrong PID/match/frame/tick/retired publication/disabled/chat: closed without RPM");
 fixture::clock=2200;publish();CHECK(passengerSample(2200,token).size()==1);
 memory.put(Carrier+0x431,uint8_t(0));fixture::clock=2220;publish();CHECK(passengerSample(2220,token).empty());zeroLiveReads();
 extra.passengerBubbles=false;extra.dangerPassengers=true;fixture::clock=2240;publish();auto danger=passengerSample(2240,token);CHECK(danger.size()==1&&danger[0].danger);zeroLiveReads();
 extra.dangerPassengers=false;configureDemand();CHECK(externalReader.worldDemand()==(worldframe::Base|worldframe::HostVisualBase));CHECK(worldframe::runtimeDemand(externalReader.worldDemand())==worldframe::Base);CHECK(passengerSample(2241,token).empty());zeroLiveReads();
 optionFlags=Capacity;configureDemand();CHECK(externalReader.worldDemand()==(worldframe::Base|worldframe::HostVisualBase|worldframe::HostVisualPassengers));CHECK(worldframe::runtimeDemand(externalReader.worldDemand())==worldframe::Base);optionFlags=0;
 std::puts("PASS inspect disappearance/danger-only/shared demand routing: no rate reduction or alternate live scanner");
 // A paused, independently re-observed frame is still the same immutable
 // publication; this does not refresh its acquisition tick.
 extra.passengerBubbles=true;extra.dangerPassengers=false;memory.put(Carrier+0x431,uint8_t(1));fixture::clock=2300;publish();const auto acquired=token->key.tick;
 fixture::clock=6000;observed();CHECK(passengerSample(6000,token).size()==1&&token->key.tick==acquired);zeroLiveReads();
 fixture::clock=7001;CHECK(passengerSample(7001,token).empty());zeroLiveReads();
 std::puts("PASS paused frame independent confirmation and confirmation expiry");

 if(std::getenv("RA2_PASSENGER_MODES_TEST")){
  const auto before=fixture::checks;fixture::clock=8000;extra.passengerBubbles=true;extra.dangerPassengers=false;extra.passengerOwn=false;extra.passengerAlways=false;
  memory.put(Carrier+0x21C,fixture::House);memory.put(Carrier+0x431,uint8_t(1));publish();CHECK(passengerSample(8000,token).empty());zeroLiveReads();
  extra.passengerOwn=true;CHECK(passengerSample(8001,token).size()==1);zeroLiveReads();
  memory.put(Carrier+0x431,uint8_t(0));fixture::clock=8020;publish();CHECK(passengerSample(8020,token).empty());
  extra.passengerAlways=true;CHECK(passengerSample(8021,token).size()==1);zeroLiveReads();
  extra.passengerAlways=false;CHECK(passengerSample(8022,token).empty());extra.passengerAlways=true;extra.passengerOwn=false;CHECK(passengerSample(8023,token).empty());
  memory.put(Carrier+0x21C,Enemy);memory.put(fixture::Weapon+0x144,uint8_t(0));fixture::clock=8040;publish();auto ordinary=passengerSample(8040,token);CHECK(ordinary.size()==1&&!ordinary[0].danger);zeroLiveReads();
  extra.passengerBubbles=false;extra.dangerPassengers=true;CHECK(passengerSample(8041,token).empty());
  memory.put(fixture::Weapon+0x144,uint8_t(1));fixture::clock=8060;publish();CHECK(passengerSample(8060,token).size()==1);zeroLiveReads();
  memory.put(Carrier+0x21C,fixture::House);extra.passengerOwn=true;fixture::clock=8080;publish();CHECK(passengerSample(8080,token).size()==1);
  extra.passengerOwn=false;CHECK(passengerSample(8081,token).empty());
  extra.passengerBubbles=true;extra.dangerPassengers=false;extra.passengerOwn=true;fixture::clock=8100;publish();CHECK(passengerSample(8100,token).size()==1);
  extra.passengerOwn=false;fixture::clock=8120;publish(Passenger&~4095u);CHECK(passengerSample(8120,token).empty());zeroLiveReads();
  extra.passengerOwn=true;memory.put(Carrier+0x6C,0);fixture::clock=8140;publish();CHECK(passengerSample(8140,token).empty());
  memory.put(Carrier+0x6C,100);memory.put(Carrier+0x114,0);memory.put(Carrier+0x118,0u);fixture::clock=8160;publish();CHECK(passengerSample(8160,token).empty());zeroLiveReads();
  extra.passengerBubbles=false;extra.dangerPassengers=false;configureDemand();CHECK(externalReader.worldDemand()==(worldframe::Base|worldframe::HostVisualBase));CHECK(worldframe::runtimeDemand(externalReader.worldDemand())==worldframe::Base);CHECK(passengerSample(8161,token).empty());zeroLiveReads();
  std::printf("PASS passenger modes: %zu checks; own/hover/always/danger/options/empty/dead/lease; zero live RPM\n",fixture::checks-before);
 }
 // A stand-alone tracking camera requests Visual | HostVisualPassengers.
 // Mind-control warheads must work even with all other overlays switched off.
 constexpr uint32_t watchDemand=worldframe::Visual|worldframe::HostVisualPassengers;
 memory.put(Carrier+0x21C,fixture::House);memory.put(Carrier+0x114,1);memory.put(Carrier+0x118,Passenger);
 memory.put(fixture::Weapon+0x144,uint8_t(0));memory.put(fixture::Warhead+0x155,uint8_t(1));
 fixture::clock=8400;publish(0,false,watchDemand);
 CHECK(worldframe::runtimeDemand(watchDemand)==worldframe::Base&&token->controlSource&&!token->controlSource->find(fixture::Warhead&~4095u));
 CHECK(externalReader.beginWorldFrame(match,token));
 auto read=[](uint32_t p,void*out,size_t n){return externalReader.read(p,out,n);};
 external::watch::Target focus,expected{Carrier,42};
 CHECK(external::watch::chooseDanger(read,{},focus)&&focus==expected&&externalReader.worldFrameComplete());
 externalReader.endWorldFrame();zeroLiveReads();
 std::puts("PASS watch-only visual graph: local mind-control cargo is recognized from sealed pages without Runtime combat demand");
 std::printf("passenger frame sampling: %zu checks passed\n",fixture::checks);
}
