#pragma once
#include "construction_policy.h"
#include <array>
namespace assist { namespace construction {
struct QueueBookView {
 uint32_t source=0,id=0,token=0,warned=0;
 int32_t stage=0,count=0;
 std::array<int32_t,UnitReservationCapacity> items{};
};
struct QueueView {
 uint32_t match=0,house=0,tick=0,revision=0;
 std::array<uint32_t,4> products{},identities{};
 std::array<QueueBookView,4> books{};
 bool valid(uint32_t epoch)const{
  if(!epoch||match!=epoch||house<0x10000||!tick)return false;
  for(unsigned n=0;n<books.size();++n)
   if(books[n].count<0||books[n].count>(n<2?Capacity:UnitReservationCapacity)||books[n].stage<0||books[n].stage>2)return false;
  return true;
 }
};
constexpr int ChoiceCapacity=512;
struct ChoiceEntry {
 int32_t index=0,tab=0,slot=0;
 uint32_t type=0,future=0;
};
struct ChoiceView {
 uint32_t match=0,house=0,tick=0,queueRevision=0,revision=0,showNativeUnits=0;
 int32_t count=0;
 std::array<ChoiceEntry,ChoiceCapacity> items{};
 bool valid(uint32_t epoch,uint32_t owner)const{
  if(!epoch||match!=epoch||house!=owner||house<0x10000||!tick||!revision||
     count<0||count>ChoiceCapacity||showNativeUnits>1)return false;
  for(int n=0;n<count;++n){const auto&e=items[n];
   if(e.index<0||e.tab<0||e.tab>3||e.slot<0||e.slot>=ChoiceCapacity||e.type<0x10000||e.future>1)return false;
  }
  return true;
 }
};
struct Edit {
 uint32_t match=0,house=0,tick=0,revision=0,operation=0,all=0,parent=0,parentID=0;
 int32_t tab=-1,index=-1,row=-1;
};
}}
