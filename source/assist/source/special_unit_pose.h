#pragma once
#include <algorithm>
#include <cstdint>
namespace specialpose {
// Presentation fallback is anchored to the observed animation counter and
// advances only with the published simulation frame. A native counter change
// immediately supersedes it. No wall clock, game writes, or invented movement.
struct IdleClock {
 uint32_t type=0,owner=0;int counter=-1,anchor=-1,last=-1,rate=0;
 int sample(uint32_t t,uint32_t o,int native,int frame,int idleRate,int count){
  if(native<0||frame<0||idleRate<=0||idleRate>4096||count<=1||count>127){*this={};return std::max(0,native)%std::max(1,count);}
  if(type!=t||owner!=o||counter!=native||rate!=idleRate||last<0||frame<last||int64_t(frame)-last>120){
   type=t;owner=o;counter=native;anchor=frame;rate=idleRate;
  }
  last=frame;
  return int((int64_t(native)+(int64_t(frame)-anchor)/idleRate)%count);
 }
};
inline unsigned opacity(int cloak,int progress,int stages){
 if(cloak==2)return 128;
 if((cloak!=1&&cloak!=3)||progress<=0)return 255;
 if(stages<=0)return 191;
 const auto scaled=int64_t(progress)*256/stages;
 return scaled<=63?191u:128u;
}
}
