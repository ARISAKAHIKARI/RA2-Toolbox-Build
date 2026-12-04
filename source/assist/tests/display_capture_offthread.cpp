#include "../source/world_capture_admission.h"
#include "../source/world_capture_requests.h"
#include "../source/command_sampling.h"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>
struct Leases{
 unsigned retained=0,appended=0;
 std::vector<uint32_t> last,active;
 uint32_t rejected=0;
 bool retain(uint32_t page,uint32_t){++retained;if(page==rejected)return false;
  if(std::find(active.begin(),active.end(),page)==active.end())active.push_back(page);return true;}
 void append(uint32_t,std::vector<uint32_t>&out){++appended;last=out;out.insert(out.end(),active.begin(),active.end());}
};
int main(){
 using namespace assist;
 // Reproduce a logged mixed preference mask. The permission bit must not
 // request a graph by itself, while explicit commands retain graph admission.
 constexpr uint32_t activePreferences=0x55FDEC77u;
 assert((activePreferences&~capturepolicy::NativeDirectFlags)==0);
 assert(commandsampling::directInput(RevealMap)==commandsampling::DirectInput::Graph);
 // These UI overlay switches are passive when the separate
 // Host visual sampler owns drawing; disabling that backend stays conservative.
 constexpr uint32_t visuals[]={Capacity,Iron,Production,AllTransports,Psychic,Crates,TextPanel,Frozen};
 uint32_t all=0;
 for(auto bit:visuals){
  all|=bit;
  assert(!capturepolicy::needsNativeFlagWork(bit,true));
  assert(capturepolicy::needsNativeFlagWork(bit,false));
 }
 assert(all==capturepolicy::PassiveVisualFlags);
 assert(!capturepolicy::needsNativeFlagWork(all,true));
 assert(capturepolicy::needsNativeFlagWork(all,false));
 assert(!capturepolicy::passengerGraphNeeded(Capacity|AllTransports,true));
 assert(capturepolicy::passengerGraphNeeded(Capacity,false));
 assert(capturepolicy::passengerGraphNeeded(0,true,AutoBoard));
 assert(capturepolicy::passengerGraphNeeded(0,true,SmartUnload));
 assert(!capturepolicy::passengerGraphNeeded(0,true,SelectType));
 for(uint32_t active:{AutoRepair,EjectAssist,AutoOreReturn,AdvancedInput,UnsafeTech,
                      CrateResults,AntiTheft,CustomCS,BuildAnywhere,NativeAirWaypoints}){
  assert(capturepolicy::needsNativeFlagWork(all|active,true));
 }
 for(uint32_t passenger:{EjectAssist,SmartUnloadOrders,AutoOreReturn,AdvancedEnter,AircraftSpread}){
  assert(capturepolicy::passengerGraphNeeded(passenger,true));
 }
 assert(!capturepolicy::passengerGraphNeeded(AutoRepair,true));
 assert(capturepolicy::LocalDispatchFlags==(BuildAnywhere|ReserveConstruction|DiskPrimary|SellDrained|SellVehicles));
 auto shared=std::make_unique<Shared>();
 auto& click=shared->pointer;
 click.request=click.ack=4;
 const uint32_t options=DiskPrimary|SellDrained|SellVehicles;
 assert(!capturepolicy::pointerNeedsGraph(options,click));
 click.request=5;
 for(int operation:{pointerinput::FollowNative,pointerinput::ChildBox,pointerinput::ChildOrder,pointerinput::AirWaypoint}){
  click.intent.operation=operation;
  assert(!capturepolicy::pointerNeedsGraph(options,click));
 }
 click.intent.operation=pointerinput::Enhanced;
 click.intent.bindings=pointerinput::Advanced;
 assert(!capturepolicy::pointerNeedsGraph(options,click));
 click.intent.bindings=pointerinput::Control;
 assert(capturepolicy::pointerNeedsGraph(options,click));
 assert(!capturepolicy::pointerNeedsGraph(SellVehicles,click));
 click.intent.operation=pointerinput::Sell;
 assert(capturepolicy::pointerNeedsGraph(SellVehicles,click));
 assert(!capturepolicy::pointerNeedsGraph(DiskPrimary,click));
 auto serials=capturepolicy::mailboxSerials(*shared);
 assert(!capturepolicy::mailboxDue(20,20,3,serials,serials));
 assert(capturepolicy::mailboxDue(20,20,4,serials,serials));
 assert(capturepolicy::mailboxDue(21,20,1,serials,serials));
 ++click.request;
 assert(capturepolicy::mailboxDue(20,20,1,capturepolicy::mailboxSerials(*shared),serials));
 serials=capturepolicy::mailboxSerials(*shared);
 ++click.cancelSerial;
 assert(capturepolicy::mailboxDue(20,20,1,capturepolicy::mailboxSerials(*shared),serials));
 serials=capturepolicy::mailboxSerials(*shared);
 ++shared->unloadComputed;
 assert(capturepolicy::mailboxDue(20,20,1,capturepolicy::mailboxSerials(*shared),serials));
 // A Host-only boundary consumes NO command dependency, even when hundreds
 // of thousands of subscribed display pages still live in the Host.
 std::vector<uint32_t> host,live,out;
 for(unsigned i=0;i<100000;++i)host.push_back(uint32_t(0x10000+i*4096));
 live={0x35000,0x21000,0x35000};
 Leases leases;
 capturepolicy::prepareRequestedPages(true,123,host,live,leases,out);
 assert(out.empty()&&leases.retained==0&&leases.appended==0&&live.size()==3);
 // Later user command escalates from boundary to full authoritative source.
 // All command subscriptions survive and are then included/deduplicated.
 host={0x21000,0x15000,0x21000};
 capturepolicy::prepareRequestedPages(false,140,host,live,leases,out);
 assert(leases.retained==3&&leases.appended==1&&leases.last.size()==3);
 assert((out==std::vector<uint32_t>{0x15000,0x21000,0x35000}));
 // Explicit requests cannot disappear when a bounded lease table rejects
 // a new address; existing leases still accompany the request.
 leases.rejected=0x99000;live={0x99000,0x35000};host.clear();
 std::vector<uint32_t> scratch;
 capturepolicy::prepareRequestedPages(false,141,host,live,leases,out,&scratch);
 assert((leases.last==std::vector<uint32_t>{0x99000}));
 assert((out==std::vector<uint32_t>{0x21000,0x35000,0x99000}));
 std::puts("PASS passive overlay flags use Host graph; command flags retain authority; 100k display pages bypass game-thread sort; command escalation retains requests");
}
