#pragma once
#include <stdint.h>
#include "../../shared/source/unit_mode_wire.h"
namespace assist { namespace planner {
constexpr int MaxActors=16384,MaxIntents=8192,MaxRefineries=512,MaxOrders=32,MaxWaitingCells=128,MaxCombatProbes=32768;
enum ActorFlags { Own=1,Enemy=2,Selected=4,Disabled=8,Harvester=16,Unloading=32,Transported=64,Cloaked=128,Limbo=256,OffMap=512,Airborne=1024,Manipulated=2048,Organic=4096,Protected=8192,PsionicImmune=16384,PsychicImmune=32768,FixedWeapon=65536,StagedWeapon=131072,Controlled=262144,TemporalTarget=524288,TemporalImmune=1048576,ParasiteImmune=2097152,Infested=4194304,OutOfAmmo=8388608,BurstFiring=16777216,SustainedFire=33554432,OrePaused=67108864, PointDefense=134217728, Saboteur=268435456, DropHazard=536870912, HarvesterDefending=0x40000000u, ParasiteThreat=0x80000000u };
enum WeaponFlags { GroundWeapon=1,AirWeapon=2,MagneticWeapon=4,LocomotorWeapon=8,MindControlWeapon=16,PsychicWeapon=32,TemporalWeapon=64,ParasiteWeapon=128,HealingWeapon=256,EffectivenessKnown=512, SpawnerWeapon=1024 };
struct Weapon {int range,minimum;uint32_t flags,armorMask,selectMask;int slot;float effectiveness[11]{};};
struct Actor {
 uint32_t id,type,flags,manualVersion,target,destination,destinationCell;
 int kind,x,y,z,mission,queued,cost,storageLimit,range;
 float veterancy,storage[4];uint32_t dockTypes[8],radioIDs[4];
 int armor,rearmStart,rearmDuration,airRangeBonus;uint32_t liftTarget;Weapon weapons[2];int combatFirst=-1,combatCount=0;
 // Capture-time game object pointer. Metadata only, never dereference on Host.
 uint32_t sourcePointer=0;
 // Relative to the actual supporting ground/deck; 0 is non-positive, negative values are unverified observations.
 int liftHeight=0;
};
enum IntentMode { OrdinaryMove=0,MagnetronMove=1 };
// Existing global word is a flags field; wire size and field offsets stay
// unchanged. Suspended intents are persistent but cannot generate orders.
enum IntentFlags:uint32_t {IntentGlobal=1u,IntentSuspended=2u,IntentStanceShift=2u,IntentStanceMask=7u<<IntentStanceShift,IntentEnhancedAcquisition=1u<<5,IntentAreaAnchor=1u<<6,IntentAreaManaged=1u<<7,IntentAreaReturning=1u<<8};
inline uint32_t intentStanceFlags(int stance){return unitmodes::validStance(stance)?(uint32_t(stance+1)<<IntentStanceShift):0u;}
inline int intentStance(uint32_t flags){const uint32_t value=(flags&IntentStanceMask)>>IntentStanceShift;return value>=1&&value<=4?int(value-1):int(unitmodes::Mixed);}
struct Intent {uint32_t id,cell,token,mode;uint32_t global=0;};
struct WaitingCell {uint32_t cell,occupation;int land;};
struct Refinery {uint32_t id;int cellX,cellY,dockStyleA,dockStyleB,count;WaitingCell waiting[MaxWaitingCells];};
// Negative coverage also distinguishes an unresolved source token.
constexpr int UnknownCommandObservation=-2;
enum CombatProbeFlags { InWeaponRange=1, InAcquisitionRange=2, ProbeUnknown=4, NeedsReposition=8, DetectedASWTarget=16, RetailCandidate=32, InNativeArea=64, MagneticCandidate=128, MindControlDeprioritized=256 };
struct CombatProbe {uint32_t target,flags;int slot;float effectiveness;int32_t retailScore=0;};
struct World {
 uint32_t match,tick;int frame,count,intentCount,refineryCount;uint32_t inputSerial;
 Actor actors[MaxActors];Intent intents[MaxIntents];Refinery refineries[MaxRefineries];int combatCount=0;CombatProbe combat[MaxCombatProbes];
};
inline bool validWorldCounts(int actors,int intents,int refineries){return actors>=0&&actors<=MaxActors&&intents>=0&&intents<=MaxIntents&&refineries>=0&&refineries<=MaxRefineries;}
inline bool validWorld(const World&w){if(w.combatCount<0||w.combatCount>MaxCombatProbes||w.frame<0||!validWorldCounts(w.count,w.intentCount,w.refineryCount))return false;for(int i=0;i<w.refineryCount;++i)if(w.refineries[i].count<0||w.refineries[i].count>MaxWaitingCells)return false;return true;}
// OreYield is a guarded native Move through the existing plan mailbox.
enum OrderPurpose { OreOrder=0, CombatOrder=1, OreRelease=2, MagnetronOrder=3, OreYield=4, DefenseOrder=5, MagnetronDropOrder=6, OreHarvestOrder=7 };
struct Order {
 uint32_t unit,token,target,destination;int mission,destinationTag,purpose;uint32_t refinery;uint32_t pursuit=0;
 // From the exact World used by the planner. Final native submission MUST
 // compare these with fresh live IDs; never trust them for direct reads.
 uint32_t unitPointer=0,targetPointer=0,destinationPointer=0;
};
}}
