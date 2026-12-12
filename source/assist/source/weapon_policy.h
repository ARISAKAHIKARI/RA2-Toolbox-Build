#pragma once
#include "protocol.h"
namespace assist { namespace planner {
// Range=-2 in rules is stored in leptons (-512). Only the spawn path
// consumes this sentinel; ordinary weapons keep their previous admission.
inline bool unlimitedSpawnRange(const Weapon&w){return (w.flags&SpawnerWeapon)&&w.range==-512&&w.minimum>=0;}
inline bool validWeaponRange(const Weapon&w){return unlimitedSpawnRange(w)||(w.range>0&&w.range<65536&&w.minimum>=0&&w.minimum<=w.range);}
inline bool spawnLauncher(const Actor&a){return (a.weapons[0].flags&SpawnerWeapon)||(a.weapons[1].flags&SpawnerWeapon);}
inline bool magnetic(const Weapon& w){return (w.flags&(MagneticWeapon|LocomotorWeapon))==(MagneticWeapon|LocomotorWeapon);}
inline bool magnetron(const Actor& a){for(const auto&w:a.weapons)if(magnetic(w)&&w.range>0)return true;return false;}
inline int cooldown(const Actor&a,int frame){return remaining(a.rearmStart,a.rearmDuration,frame);}
inline bool magneticGroundTarget(const Actor& t){return t.kind==2&&!(t.flags&(Airborne|Manipulated|Organic|Protected|Transported|Cloaked|Limbo|OffMap));}
inline int weaponIndex(const Actor&s,const Actor&t){
 if(s.flags&FixedWeapon)return 0;
 if(s.flags&StagedWeapon)return (t.flags&Airborne)?1:0;
 const auto&p=s.weapons[0];const auto&q=s.weapons[1];if(!validWeaponRange(q))return 0;
 if((p.flags&LocomotorWeapon)&&t.kind==3)return 1;
 uint32_t bit=t.armor>=0&&t.armor<11?1u<<t.armor:0;
 uint32_t pm=p.selectMask?p.selectMask:p.armorMask,qm=q.selectMask?q.selectMask:q.armorMask;
 if(!(qm&bit))return 0;if(!(pm&bit))return 1;
 if((t.flags&Airborne)&&(q.flags&AirWeapon))return 1;
 return 0;
}
// Explicit orders may wait for ammo and may target positive low-verses armor.
// Automatic acquisition still applies its existing >2% effectiveness gate.
// Neither path accepts an incompatible weapon domain or special effect.
inline bool compatibleTarget(const Actor&s,const Actor&t,bool mag,bool explicitOrder=false){
 if(t.armor<0||t.armor>10||(t.flags&(Protected|Transported|Cloaked|Limbo|OffMap))||(!explicitOrder&&(s.flags&OutOfAmmo)))return false;
 const auto&w=s.weapons[weaponIndex(s,t)];
 const uint32_t mask=explicitOrder&&w.selectMask?w.selectMask:w.armorMask;
 if(!validWeaponRange(w)||!(mask&(1u<<t.armor))||(w.flags&HealingWeapon))return false;
 if((w.flags&EffectivenessKnown)&&!(w.effectiveness[t.armor]>(explicitOrder?0.f:0.02f)))return false;
 if(mag&&(!magnetic(w)||!magneticGroundTarget(t)))return false;
 if(magnetic(w)&&!magneticGroundTarget(t))return false;
 if((w.flags&MindControlWeapon)&&(t.flags&(PsionicImmune|Controlled)))return false;
 if((w.flags&PsychicWeapon)&&(t.flags&PsychicImmune))return false;
 if((w.flags&ParasiteWeapon)&&(t.kind==3||(t.flags&(ParasiteImmune|Infested|Airborne))))return false;
 if((w.flags&TemporalWeapon)&&(t.flags&TemporalImmune))return false;
 if((t.flags&TemporalTarget)&&!(w.flags&TemporalWeapon))return false;
 return (t.flags&Airborne)?(w.flags&AirWeapon)!=0:(w.flags&GroundWeapon)!=0;
}
// Attack acquisition is broader than the firing annulus. A native Attack
// mission owns approach/reposition; do not reject it merely for min/max range.
inline bool magneticAcquisition(const Actor&s,const Actor&t,int64_t distance,int padding=512){
 if(distance<0||distance>0xFFFFFFFFll||!compatibleTarget(s,t,true))return false;
 const auto&w=s.weapons[weaponIndex(s,t)];int64_t z=int64_t(s.z)-t.z,reach=int64_t(w.range)+std::clamp(padding,0,30*256);
 return std::abs(z)<=1048576&&distance+z*z<=reach*reach;
}
inline bool canTarget(const Actor&s,const Actor&t,int64_t distance,bool mag,int acquisitionPadding=0){
 if(distance<0||!compatibleTarget(s,t,mag))return false;const auto&w=s.weapons[weaponIndex(s,t)];
 if(unlimitedSpawnRange(w))return !mag;
 if(distance>0xFFFFFFFFll)return false;
 int64_t dz=(s.flags&Airborne)?0:int64_t(s.z)-t.z;if(dz< -1048576||dz>1048576)return false;distance+=dz*dz;
 int64_t range=int64_t(w.range)+((t.flags&Airborne)?s.airRangeBonus:0)+acquisitionPadding;if(range<=0||range>=65536)return false;
 return distance<=int64_t(range)*range&&distance>=int64_t(w.minimum)*w.minimum;
}
// Shared snapshot-only anti-infiltration retention proof.
inline bool defenseRetainsTarget(const Actor& source,const Actor* target){
 if(!(source.flags&PointDefense)||!(source.flags&Own)||source.kind!=3||
    !target||target->id!=source.target||target->kind!=1||
    (target->flags&(Enemy|Saboteur))!=(Enemy|Saboteur))return false;
 const int64_t dx=int64_t(source.x)-target->x,dy=int64_t(source.y)-target->y;
 if(std::abs(dx)>1048576||std::abs(dy)>1048576)return false;
 return canTarget(source,*target,dx*dx+dy*dy,false);
}
}}
