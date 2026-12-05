#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace external { namespace production {
struct Progress {
 static constexpr int Missing=-2,Idle=-1;
 uint32_t match=0,house=0,tick=0;
 std::array<int32_t,6> step{{Missing,Missing,Missing,Missing,Missing,Missing}};
 bool valid(uint32_t epoch,uint32_t owner)const{return tick&&match==epoch&&house==owner&&house>=0x10000;}
};
template<class Read> bool sampleProgress(Read read,uint32_t match,uint32_t house,uint32_t tick,Progress&out){
 if(!match||house<0x10000)return false;
 Progress next;next.match=match;next.house=house;next.tick=tick;
 constexpr uint32_t offsets[]={0x53BC,0x53CC,0x53B0,0x53B4,0x53B8,0x53AC};
 for(unsigned n=0;n<next.step.size();++n){
  uint32_t f=0,owner=0,product=0;int32_t value=0;
  if(read(house+offsets[n],&f,4)&&f>=0x10000&&read(f+0x6C,&owner,4)&&owner==house&&
     read(f+0x58,&product,4)&&read(f+0x24,&value,4))next.step[n]=product?std::clamp(value,0,54):Progress::Idle;
 }
 uint32_t verified=0;
 if(!read(0xA83D4C,&verified,4)||verified!=house)return false;
 out=next;return true;
}
}}
