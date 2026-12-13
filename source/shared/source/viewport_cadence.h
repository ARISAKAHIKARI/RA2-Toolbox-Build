#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>

namespace worldframe::viewportcadence {
using Clock=std::chrono::steady_clock;
inline int rate(int requested){return std::clamp(requested,60,500);}
inline std::chrono::nanoseconds period(int requested){
 return std::chrono::nanoseconds((1000000000ll+rate(requested)/2)/rate(requested));
}
// Each observation is independently scheduled. Slow work never produces a
// catch-up burst, and a stopped/idle producer can still sleep on its event.
inline Clock::time_point next(Clock::time_point started,Clock::time_point finished,int requested){
 return std::max(started+period(requested),finished+std::chrono::milliseconds(1));
}
}
