#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <utility>
#include "../../external_reader/source/child_overlay_wire.h"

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
// Expensive ancillary child-world data is not a camera observation.
// Cache the result (including a failed observation) on the same request.
// Failed captures clear the sample and retry at <=~60 Hz even while the
// viewport itself publishes at 500 Hz. New control identity bypasses.
class ChildSample {
 external::childoverlay::Request request_{};
 external::childoverlay::Sample sample_{};
 uint32_t at_=0;bool attempted_=false;
public:
 void reset(){attempted_=false;sample_={};}
 template<class Poll>const external::childoverlay::Sample& observe(const external::childoverlay::Request&request,uint32_t now,Poll poll){
  if(!request.count){reset();return sample_;}
  if(attempted_&&request_.same(request)&&uint32_t(now-at_)<16)return sample_;
  request_=request;at_=now;attempted_=true;sample_={};
  external::childoverlay::Sample next{};
  if(poll(next)&&next.valid(request))sample_=std::move(next);
  return sample_;
 }
};

}
