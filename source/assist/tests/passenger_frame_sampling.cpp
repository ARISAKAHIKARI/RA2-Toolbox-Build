// Production display/collector/ProcessReader/IPC with synthetic game bytes.
// Runtime publication is authoritative; do not enable legacy Host visual cache.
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
static worldframe::Server displayWriter(worldframe::Server::Role::TacticalPublicationOnly);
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
#include "passenger_prepare.h"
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
// Runtime captures and publishes the prepared cargo, then Host binds that exact
// immutable publication. The independent display lane never requests raw pages.
using Options=external::presentation::Options;
using Tactical=external::presentation::Tactical;
static std::unique_ptr<Tactical> prior;
static Options options(){Options o{};if(enabled&&extra.passengerBubbles)o.features|=Options::InspectCargo;if(enabled&&extra.dangerPassengers)o.features|=Options::WarnCargo;if(extra.passengerOwn)o.features|=Options::OwnCargo;if(extra.passengerAlways)o.features|=Options::AllCargo;if(extra.passengerBubbles&&extra.passengerDangerOnly)o.features|=Options::DangerousCargo;return o;}
static void publish(uint32_t deniedPage=0,bool expectComplete=true){
 CHECK(!externalReader.worldFrameActive());configureDemand();const auto o=options();
 const auto client=worldframe::acquireClient(externalReader.pid(),externalReader.generation());client->subscribe(uintptr_t(&externalReader),externalReader.worldDemand());client->configureDisplay(o);
 fixture::currentPid=fixture::GamePid;CHECK(frameServer.wanted(fixture::HostPid,fixture::clock));CHECK(displayWriter.wanted(fixture::HostPid,fixture::clock));
 auto key=fixture::key(++snap.frame);key.match=match;key.serial=++serial;key.tick=fixture::clock;key.demand=externalReader.worldDemand();key.connectionLow=uint32_t(frameServer.connection());key.connectionHigh=uint32_t(frameServer.connection()>>32);key.generationLow=77;
 memory.put(0xA8ED84,snap.frame);frameServer.observe(key);
 key.demand=worldframe::canonicalHostDemand(key.demand)|worldframe::DisplayGraphKeyBit|worldframe::ObservationOnlyKeyBit|worldframe::TacticalLaneKeyBit;
 worldframe::Snapshot frame;frame.reset(key);auto model=std::make_unique<Tactical>();model->options=o;snap.status=snap.renderStatus=1;snap.sampledTick=fixture::clock;model->state=snap;
 fixture::Read live{&memory};worldframe::TacticalReads reads;reads.bind(frame,live);if(deniedPage)memory.denied.push_back({deniedPage,4096});
 const bool complete=worldframe::prepareCargo(model->cargo,snap,o,reads,fixture::House);CHECK(complete==expectComplete);memory.denied.clear();
 model->finishCargo(complete,prior&&prior->options.compatible(o)&&(prior->complete&Tactical::Passengers)?&prior->cargo:nullptr);CHECK(model->ready());CHECK(frame.seal());CHECK(displayWriter.publish(frame,[]{return true;},model.get()));prior=std::move(model);
 fixture::currentPid=fixture::HostPid;CHECK(externalReader.beginWorldFrame(match));token=externalReader.worldFrameToken();externalReader.endWorldFrame();CHECK(token&&token->tacticalDisplay&&token->key.serial==serial);
 memory.calls.clear();fixture::rpmCalls=0;
}
static void zeroLiveReads(){CHECK(fixture::rpmCalls==0&&memory.calls.empty());}
int main(){
 std::setvbuf(stdout,nullptr,_IONBF,0);setup();publish();
 CHECK(externalReader.worldDemand()==(worldframe::Base|worldframe::HostVisualBase|worldframe::HostVisualPassengers|worldframe::HostVisualCombat));
 auto first=passengerSample(fixture::clock,token);CHECK(first.size()==1&&first[0].id==42&&first[0].danger);zeroLiveReads();
 const auto acquired=token;memory.put(Carrier+0x9C,8000);memory.put(PassengerType+0x60,0u);
 for(int i=0;i<1000;++i){++fixture::clock;auto next=passengerSample(fixture::clock,token);CHECK(next==first);}
 zeroLiveReads();CHECK(token==acquired);memory.put(Carrier+0x9C,1024);memory.put(PassengerType+0x60,PassengerName);
 fixture::clock+=100;publish();auto good=token;fixture::clock+=20;publish(Passenger&~4095u,false);CHECK(token->tacticalDisplay->retained&Tactical::Passengers);CHECK(token->tacticalDisplay->cargo.tick==good->tacticalDisplay->cargo.tick);
 CHECK(passengerSample(fixture::clock,token).size()==1);CHECK(passengerSample(fixture::clock+10000,token).size()==1);zeroLiveReads();
 ++snap.cameraX;auto moved=passengerSample(fixture::clock+10001,token);CHECK(moved.size()==1&&moved[0].anchor==first[0].anchor-1);--snap.cameraX;
 extra.passengerAlways=true;fixture::clock+=20;publish(Passenger&~4095u,false);CHECK(token->tacticalDisplay->unavailable&Tactical::Passengers);CHECK(passengerSample(fixture::clock,token).empty());zeroLiveReads();
 extra.passengerAlways=false;fixture::clock+=20;publish();CHECK(passengerSample(fixture::clock,token).size()==1);
 memory.put(Carrier+0x431,uint8_t(0));fixture::clock+=20;publish();CHECK(passengerSample(fixture::clock,token).empty());
 extra.passengerBubbles=false;extra.dangerPassengers=true;fixture::clock+=20;publish();CHECK(passengerSample(fixture::clock,token).size()==1);zeroLiveReads();
 extra.dangerPassengers=false;configureDemand();CHECK(externalReader.worldDemand()==(worldframe::Base|worldframe::HostVisualBase));CHECK(passengerSample(fixture::clock,token).empty());
 optionFlags=Capacity;configureDemand();CHECK(externalReader.worldDemand()==(worldframe::Base|worldframe::HostVisualBase|worldframe::HostVisualPassengers));optionFlags=0;
 extra.passengerBubbles=true;memory.put(Carrier+0x21C,fixture::House);memory.put(Carrier+0x431,uint8_t(1));fixture::clock+=20;publish();CHECK(passengerSample(fixture::clock,token).empty());
 extra.passengerOwn=true;fixture::clock+=20;publish();CHECK(passengerSample(fixture::clock,token).size()==1);memory.put(Carrier+0x431,uint8_t(0));fixture::clock+=20;publish();CHECK(passengerSample(fixture::clock,token).empty());
 extra.passengerAlways=true;fixture::clock+=20;publish();CHECK(passengerSample(fixture::clock,token).size()==1);zeroLiveReads();
 memory.put(Carrier+0x21C,Enemy);memory.put(fixture::Weapon+0x144,uint8_t(0));fixture::clock+=20;publish();auto ordinary=passengerSample(fixture::clock,token);CHECK(ordinary.size()==1&&!ordinary[0].danger);
 extra.passengerDangerOnly=true;fixture::clock+=20;publish();CHECK(passengerSample(fixture::clock,token).empty());
 extra.passengerDangerOnly=false;memory.put(fixture::Weapon+0x144,uint8_t(1));fixture::clock+=20;publish();CHECK(passengerSample(fixture::clock,token).size()==1);
 snap.chat=1;CHECK(passengerSample(fixture::clock,token).empty());snap.chat=0;enabled=false;CHECK(passengerSample(fixture::clock,token).empty());enabled=true;CHECK(passengerSample(fixture::clock,{}).empty());zeroLiveReads();
 memory.put(Carrier+0x114,0);memory.put(Carrier+0x118,0u);fixture::clock+=20;publish();CHECK(passengerSample(fixture::clock,token).empty());zeroLiveReads();
 // Tracking has its own native cargo recognition path: mind-control weapons
 // remain eligible without the primary passenger display or its options.
 memory.put(Carrier+0x21C,fixture::House);memory.put(Carrier+0x114,1);memory.put(Carrier+0x118,Passenger);memory.put(fixture::Weapon+0x144,uint8_t(0));memory.put(fixture::Warhead+0x155,uint8_t(1));
 external::watch::Target focus,expected{Carrier,42};CHECK(external::watch::chooseDanger(fixture::Read{&memory},{},focus)&&focus==expected);
 std::printf("PASS Runtime cargo collection, real display publication, 1000 immutable zero-RPM paints, retained stamp, option invalidation, hover/own/always/danger/empty and separate tracking: %zu checks\n",fixture::checks);
}
