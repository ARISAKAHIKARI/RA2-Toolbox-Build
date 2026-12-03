#pragma once
#include "world_frame.h"
#include <bitset>

namespace worldframe {
struct AreaCellPlan {
 static constexpr int MaxCenters=257,Stride=512;
 struct Center {int16_t x=0,y=0;};
 std::array<Center,MaxCenters> centers{};
 uint32_t revision=0;
 int count=0,width=0;
};

// Current cursor first, then the drag trail in reverse order. Within each
// box retain the near-to-far order used by the area target limit.
template<class Visit>void visitAreaCells(const AreaCellPlan&plan,Visit visit){
 constexpr int stride=AreaCellPlan::Stride;
 if(plan.count<1||plan.count>AreaCellPlan::MaxCenters||plan.width<2||plan.width>16)return;
 std::bitset<stride*stride> visited;
 const int half=plan.width/2,end=plan.width-half-1;
 for(int i=0;i<plan.count;++i){
  const auto center=plan.centers[i];
  for(int radius=0;radius<=std::max(half,end);++radius){
   const int first=std::max(-half,-radius),last=std::min(end,radius);
   for(int y=first;y<=last;++y)for(int x=first;x<=last;++x){
    if(std::max(std::abs(x),std::abs(y))!=radius)continue;
    const int cx=center.x+x,cy=center.y+y;
    if(cx<=0||cy<=0||cx>=stride||cy>=stride)continue;
    const uint32_t index=uint32_t(cy*stride+cx);
    if(visited.test(index))continue;
    visited.set(index);
    if(!visit(index))return;
   }
  }
 }
}

template<class Read,class Visit>bool visitAreaOccupants(const AreaCellPlan&plan,Read read,Visit visit){
 struct Inventory {uint32_t items=0,capacity=0;} inventory;
 if(!read(0x87F924,&inventory,sizeof inventory)||!inventory.capacity||
    inventory.capacity>AreaCellPlan::Stride*AreaCellPlan::Stride||
    !range(inventory.items,size_t(inventory.capacity)*4))return false;
 bool complete=true;
 visitAreaCells(plan,[&](uint32_t index){
  if(index>=inventory.capacity)return true;
  uint32_t cell=0,pointer=0;
  if(!read(inventory.items+index*4,&cell,sizeof cell)){complete=false;return true;}
  if(cell<0x10000)return true;
  if(!range(cell,0xE8)||!read(cell+0xE4,&pointer,sizeof pointer)){complete=false;return true;}
  // A chain may include non-Techno members. Follow their links even though
  // the target consumer only accepts identities in its Techno roster.
  for(int step=0;pointer>=0x10000&&step<256;++step){
   uint32_t next=0;
   if(!range(pointer,0x34)||!read(pointer+0x30,&next,sizeof next)){complete=false;break;}
   if(!visit(pointer))return false;
   if(next==pointer)break;
   pointer=next;
  }
  return true;
 });
 return complete;
}
}
