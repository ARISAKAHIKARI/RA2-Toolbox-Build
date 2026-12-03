#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "../../shared/source/frame_timer.h"

namespace external { namespace crates {
// Both the unsealed producer and the sealed projector follow this traversal.
// Read the cells of active crate records and the overlay types they reference.
template<class Read,class Visit>
void visit(Read read,int frame,Visit emit){
 constexpr uint32_t map=0x87F7E8;
 constexpr uint32_t overlayTypes=0xA83D80;
 constexpr uint64_t addressLimit=0x80000000ull;
 constexpr int stride=512,slots=256;
 const auto value=[&](uint32_t at,auto fallback){
  decltype(fallback) result{};
  return read(at,&result,sizeof result)?result:fallback;
 };
 const uint32_t cells=value(map+316,uint32_t{});
 const int capacity=value(map+320,0);
 if(cells<0x10000||capacity<=0||capacity>stride*stride||uint64_t(cells)+capacity*4>addressLimit)return;
 uint32_t overlayItems=0;
 int overlayCount=0;
 for(int i=0;i<slots;++i){
  const uint32_t record=map+344+i*16;
  const int x=value(record+12,int16_t{}),y=value(record+14,int16_t{});
  if(x<=0||y<=0||x>=stride||y>=stride||y*stride+x>=capacity)continue;
  if(!assist::remaining(value(record,0),value(record+8,0),frame))continue;
  const uint32_t cell=value(cells+(y*stride+x)*4,uint32_t{});
  if(cell<0x10000||uint64_t(cell)+0x11F>addressLimit)continue;
  const int overlay=value(cell+0x44,-1);
  if(overlay<0)continue;
  if(!overlayItems){
   overlayItems=value(overlayTypes+4,uint32_t{});
   const int allocated=value(overlayTypes+8,-1);
   overlayCount=value(overlayTypes+16,-1);
   if(overlayItems<0x10000||overlayCount<=0||overlayCount>4096||allocated<overlayCount||allocated>65536||
      uint64_t(overlayItems)+overlayCount*4>addressLimit)return;
  }
  if(overlay>=overlayCount)continue;
  const uint32_t type=value(overlayItems+overlay*4,uint32_t{});
  if(type<0x10000||uint64_t(type)+0x2AB>addressLimit||!value(type+0x2AA,uint8_t{}))continue;

  const int level=value(cell+0x11B,int8_t{});
  const int height=value(0x89E7C0,104);
  int z=level*(height>0&&height<=1024?height:104);
  const int slope=value(cell+0x11C,uint8_t{});
  if(slope>0&&slope<=19&&(value(0x89E770,uint8_t{})&7)==7){
   const uint32_t ramp=0x81C900+(slope-1)*40;
   const double scale=value(0x89E740,0.0);
   const double extra=128*(value(ramp,0.0)+value(ramp+8,0.0))*scale+
     value(ramp+16,0.0)+value(ramp+32,0.0);
   const double maximum=value(ramp+24,0.0);
   if(std::isfinite(extra)&&maximum>=0&&maximum<=4096)z+=int(std::clamp(extra,0.0,maximum));
  }
  const int preview=value(cell+0x11E,uint8_t{});
  emit(x,y,z,preview<19?preview:-1);
 }
}
}}
