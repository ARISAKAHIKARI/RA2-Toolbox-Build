#pragma once
#include "protocol.h"
// Decision-only policy. Visual flags never need the game thread to capture
// a full unit graph when the Host has its own independent read-only VisualCache.
// Do not confuse this with permission to execute commands from Host samples.
namespace assist { namespace capturepolicy {
constexpr uint32_t PassiveVisualFlags=
 Capacity|Iron|Production|AllTransports|Psychic|Crates|TextPanel|Frozen;
// These preferences use the native placement/sidebar paths or Host input.
// A pending command still goes through the dispatcher admission checks.
constexpr uint32_t LocalDispatchFlags=BuildAnywhere|ReserveConstruction|DiskPrimary|SellDrained|SellVehicles;
// The permission bit has no graph reader. An actual RevealMap request
// still goes through DirectInput::Graph and all existing command checks.
constexpr uint32_t NativeDirectFlags=PassiveVisualFlags|LocalDispatchFlags|ExperimentalReveal|AutoRepair|RepairUnrepairable|AdvancedInput|MagnetronInput|NativeOrders|CustomCS|SmartUnloadOrders|EjectAssist|AdvancedEnter|AircraftSpread|AutoOreReturn|AntiTheft|AirWaypoints|NativeAirWaypoints;
// Diagnostics only: which requirements excluded the zero-page native lane.
// The mask describes the last graph request, not proof a new graph was built.
enum GraphBlocker : uint32_t {
 TrackingGraph=1u<<0,HostPlanner=1u<<1,AreaDiscovery=1u<<2,DirectSell=1u<<3,
 PrivateQueue=1u<<4,TechState=1u<<5,PendingResult=1u<<6,DueCatalogue=1u<<7,
 CommandWorker=1u<<8,LegacyDisplay=1u<<9,UnknownFlags=1u<<10,PointerGraph=1u<<11,
 PendingMailbox=1u<<12,GraphCommand=1u<<13,RepairResult=1u<<14,MixedCompute=1u<<15,
 HostGraph=1u<<16,LocalPageDemand=1u<<17
};
constexpr uint32_t graphBlock(bool blocked,GraphBlocker reason){return blocked?uint32_t(reason):0u;}
inline bool pointerNeedsGraph(uint32_t flags,uint32_t request,uint32_t ack){
 return request!=ack&&(flags&(DiskPrimary|SellDrained|SellVehicles));
}
inline bool needsNativeFlagWork(uint32_t flags,bool externalDisplay){
 // A non-external legacy renderer still draws these overlays in the injected
 // Runtime, so keep its original conservative capture admission.
 return (flags & ~(externalDisplay?PassiveVisualFlags:0u))!=0;
}
inline bool passengerGraphNeeded(uint32_t flags,bool externalDisplay,int command=None){
 // Capacity is purely a visual request with Host display. Passenger event
 // producers and automatic actions are NOT passive; keep their snapshots.
 constexpr uint32_t actions=AutoOreReturn|AdvancedEnter|AircraftSpread|EjectAssist|SmartUnloadOrders;
 return command==AutoBoard||command==SmartUnload||(flags&(actions|(externalDisplay?0u:Capacity)))!=0;
}
static_assert((PassiveVisualFlags&(AutoRepair|EjectAssist|AutoOreReturn|AdvancedInput|UnsafeTech|AntiTheft))==0,
              "Command feature must never be classified as a Host visual-only flag");
}}
