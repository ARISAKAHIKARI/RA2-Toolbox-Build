#pragma once
#include "../../assist/source/protocol.h"
#include "../../shared/source/native_viewport_projection.h"
#include "display_state.h"
#include "enemy_markers.h"
#include "idle_aircraft.h"
#include "layout_probe.h"
#include "passenger_bubbles.h"
#include "unit_info_panel_model.h"
#include "unit_status.h"
#include <array>
#include <type_traits>

namespace external::presentation {
// The Host requests presentation options. Both processes build this fixed
// layout without addresses into local memory or architecture-sized fields.
struct Options {
 enum : uint32_t {Enemies=1,Special=2,Owned=4,Panel=8,ReadSuperweapons=16,ViewportReady=32,InspectCargo=64,WarnCargo=128,OwnCargo=256,AllCargo=512,DangerousCargo=1024};
 uint32_t flags=0,status=0,features=0;
 nativeviewportprojection::Transform transform{};
 uint32_t stoppedCount=0;
 std::array<uint32_t,assist::MaxLabels> stopped{};
 bool compatible(const Options&b)const{
  return flags==b.flags&&status==b.status&&features==b.features&&transform==b.transform;
 }
 bool operator==(const Options&b)const{
  return compatible(b)&&stoppedCount==b.stoppedCount&&stoppedCount<=stopped.size()&&
   std::equal(stopped.begin(),stopped.begin()+stoppedCount,b.stopped.begin());
 }
};
struct Cargo {
 static constexpr size_t Maximum=256,VisibleGroups=10;
 struct Bubble {
  uint32_t id=0,color=0;int x=0,y=0;
  uint32_t groupCount=0;
  bool dangerous=false;
  std::array<passengers::Group,VisibleGroups> groups{};
 };
 uint32_t count=0;
 std::array<Bubble,Maximum> bubbles{};
};
struct Tactical {
 enum : uint32_t {Enemies=1,Special=2,Owned=4,Panel=8,Statuses=16,Passengers=32};
 Options options{};
 assist::Snapshot state{};
 enemies::Frame enemies{},special{},owned{};
 status::Frame statuses{};
 unitpanel::Model panel{};
 Cargo cargo{};
 aircraft::Sample aircraft{};
 std::array<uint32_t,8192> aircraftIDs{};
 layout::Result probe{};
 display::State display{};
 uint32_t complete=0,idleLines=0,pausedLines=0,activeTabs=0;
 uint32_t required()const{
  return ((options.features&Options::Enemies)?Enemies:0u)|
   ((options.features&Options::Special)?Special:0u)|
   ((options.features&Options::Owned)?Owned:0u)|
   ((options.features&Options::Panel)?Panel:0u)|
   (options.status?Statuses:0u)|
   ((options.features&(Options::InspectCargo|Options::WarnCargo))?Passengers:0u);
 }
 bool ready()const{
  return state.status==1&&state.renderStatus==1&&(complete&required())==required()&&
   cargo.count<=cargo.bubbles.size();
 }
};
static_assert(std::is_trivially_copyable_v<Tactical>);
}
