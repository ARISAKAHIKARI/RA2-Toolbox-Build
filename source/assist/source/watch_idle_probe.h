#pragma once
#include <cstdint>
namespace watchhost {
// An enabled automatic search with no manual track and no displayed target
// is a probe, not a frame renderer. Wait for a new sealed scene; if no
// source can be verified, retry at normal observation cadence. Active
// cameras and user control changes never use this admission limit.
class IdleProbe {
 uint32_t match_=0,control_=0,at_=0;bool valid_=false;
public:
 void reset(){valid_=false;}
 template<class SameSource>bool due(uint32_t match,uint32_t control,uint32_t now,bool idle,SameSource sameSource){
  if(!idle){reset();return true;}
  const bool same=valid_&&match_==match&&control_==control;
  if(same&&uint32_t(now-at_)<16)return false;
  valid_=true;match_=match;control_=control;at_=now;
  // Query the shared scene descriptor only at this inexpensive idle
  // observation cadence, not at every 170/500Hz information tick.
  return !same||!sameSource();
 }
};
}
