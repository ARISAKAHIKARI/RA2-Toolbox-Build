#pragma once
#include "dolphin_pierce_policy.h"

// Wave endpoint lifetime policy. The engine retains the original object
// target identity; only a verified geometry consumer may use the frozen
// cell endpoint. No mission/target writes or extra FireAt calls are allowed.
// Retail WaveClass::Update_Wave (762AF0) checks owner TarCom against the
// wave target and uses target vt+58 for distance and geometry.
// Construction itself runs the first Update_Wave, so bind before that call.
namespace dolphinwave {
struct Identity {
 uint32_t pointer=0,id=0;
};
inline bool valid(Identity a){return a.pointer>=0x10000&&a.id!=0;}
inline bool same(Identity a,Identity b){return a.pointer==b.pointer&&a.id==b.id;}
struct Proof {
 Identity owner{},target{};
 uint32_t epoch=0,house=0,cellPointer=0;
 int frame=-1,slot=-1;
 dolphinpierce::Cell cell{};
 dolphinpierce::Coord endpoint{};
};
struct Observation {
 Identity wave{},owner{},target{},ownerTarget{};
 uint32_t epoch=0,house=0,cellPointer=0;
 int frame=-1,type=-1;
 bool active=false,decaying=false;
 dolphinpierce::Coord origin{},endpoint{};
};
inline bool validProof(const Proof&p){
 return valid(p.owner)&&valid(p.target)&&!same(p.owner,p.target)&&p.epoch&&p.house>=0x10000&&
  p.cellPointer>=0x10000&&p.frame>=0&&p.slot==0&&dolphinpierce::valid(p.cell)&&
  dolphinpierce::validXY(p.endpoint)&&dolphinpierce::same(dolphinpierce::cellOf(p.endpoint),p.cell);
}
inline bool matches(const Proof&p,const Observation&o){
 return o.type==0&&valid(o.wave)&&same(p.owner,o.owner)&&same(p.target,o.target)&&
  same(p.target,o.ownerTarget)&&o.epoch==p.epoch&&o.house==p.house&&
  o.frame>=p.frame&&o.cellPointer==p.cellPointer&&o.active&&!o.decaying&&
  dolphinpierce::validXY(o.origin)&&dolphinpierce::validXY(o.endpoint)&&
  dolphinpierce::same(dolphinpierce::cellOf(o.endpoint),p.cell);
}
inline bool inTrackingRange(dolphinpierce::Coord a,dolphinpierce::Coord b){
 const int64_t dz=int64_t(a.z)-b.z;
 constexpr auto limit=dolphinpierce::RetailTrackingLimit;
 return dz>=-limit&&dz<=limit&&dolphinpierce::distanceSquared(a,b)+dolphinpierce::square(dz)<=dolphinpierce::square(limit);
}
enum class Decision { Native, CellEndpoint, Retire };
class Lease {
 Proof proof_{};
 Identity wave_{};
 int lastFrame_=-1;
 bool bound_=false;
public:
 bool bound()const{return bound_;}
 void clear(){proof_={};wave_={};lastFrame_=-1;bound_=false;}
 // Synchronous constructor admission only. A stale shot, a second wave,
 // non-Sonic wave, manually aimed cell or expired target cannot inherit it.
 bool bind(const Proof&p,const Observation&o){
  if(bound_||!validProof(p)||o.frame!=p.frame||!matches(p,o)||!inTrackingRange(o.origin,o.endpoint))return false;
  proof_=p;wave_=o.wave;lastFrame_=o.frame;bound_=true;return true;
 }
 Decision update(const Observation&o,dolphinpierce::Coord&endpoint){
  if(!bound_)return Decision::Native;
  if(!same(wave_,o.wave)||o.frame<lastFrame_||!matches(proof_,o)||!inTrackingRange(o.origin,o.endpoint)){
   clear();return Decision::Retire;
  }
  lastFrame_=o.frame;endpoint=o.endpoint;
  return Decision::CellEndpoint;
 }
 bool expire(Identity wave){
  if(!bound_||!same(wave_,wave))return false;
  clear();return true;
 }
};
}
