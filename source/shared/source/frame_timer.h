#pragma once
#include <cstdint>

namespace assist {
inline int remaining(int start,int duration,int frame){
 if(duration<=0)return 0;
 if(start==-1)return duration;
 const int64_t left=int64_t(duration)-(int64_t(frame)-start);
 return left<=0?0:left>duration?duration:int(left);
}
}
