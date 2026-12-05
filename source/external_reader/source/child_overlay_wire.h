#pragma once
#include "../../assist/source/pointer_intent.h"
#include <array>

namespace external { namespace childoverlay {
constexpr unsigned Capacity=assist::pointerinput::ChildSelectionCapacity;
struct Ref {
 uint32_t id=0,pointer=0;
};
struct Request {
 uint32_t match=0,house=0,revision=0,count=0;
 std::array<Ref,Capacity> selected{};
 uint32_t target=0,targetId=0,orderedCount=0;
 int32_t orderFrame=-1;
 std::array<uint32_t,Capacity> ordered{};
 bool same(const Request&other) const {
  return match==other.match&&house==other.house&&revision==other.revision&&count==other.count;
 }
};
struct Unit {
 uint32_t id=0;
 int32_t x=0,y=0,z=0,delta=0;
 uint8_t infantry=0,filled=0,color=0,order=0;
};
struct Sample {
 uint32_t match=0,house=0,revision=0,count=0,memberCount=0,lineColor=0;
 int32_t frame=-1;
 double zScale=0,endpointX=0,endpointY=0;
 std::array<uint32_t,Capacity> members{};
 std::array<Unit,Capacity> units{};
 bool valid(const Request&request)const{
  return match&&match==request.match&&house==request.house&&revision==request.revision&&
   count<=memberCount&&memberCount<=request.count&&memberCount<=Capacity&&frame>=0;
 }
};

}}
