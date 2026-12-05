#pragma once
#include "radar_map.h"
#include <mutex>
namespace external { namespace radar {
// Independent Runtime display and Host/command publications do not share
// a serial counter. DisplayCapture may also restart its counter after idle.
struct SceneObservationOrder {
 uint32_t serial=0,tick=0;uint64_t visual=0;bool display=false;
 SceneObservationOrder()=default;
 explicit SceneObservationOrder(const worldframe::Token&token){
  if(token){serial=token->key.serial;tick=token->visualTick?token->visualTick:token->key.tick;
   visual=token->visualSerial;display=worldframe::displayGraphSource(token->key);}
 }
 bool olderThan(const SceneObservationOrder&other)const{
  if(display||other.display){
   const int32_t elapsed=int32_t(tick-other.tick);
   if(elapsed)return elapsed<0;
   if(display!=other.display)return !display; // prefer independent source on a tie
  }
  return int32_t(serial-other.serial)<0||
   (serial==other.serial&&visual&&other.visual&&visual<other.visual);
 }
 bool sameDomain(const SceneObservationOrder&other)const{return display==other.display;}
};
// One full-map immutable source bank, not a scaled minimap screenshot.
class SceneBank {
 std::mutex mutex_;uint32_t pid_=0,match_=0;bool world_=false;
 std::shared_ptr<const Frame> frame_;
public:
 void publish(uint32_t pid,uint32_t match,bool world,std::shared_ptr<const Frame>frame){
  if(!frame||!frame->terrain||(world&&frame->terrain->art.empty())||!frame->markerScanValid)return;
  // Releasing the last source can free whole-map art and marker vectors.
  // Keep that work outside the publication lock used by every view.
  std::shared_ptr<const Frame> retired;
  std::lock_guard<std::mutex>lock(mutex_);
  if(frame_&&pid_==pid&&match_==match){
   if(frame->sourceFrame&&frame_->sourceFrame&&frame->sourceFrame->key.sameWorld(frame_->sourceFrame->key)&&
      SceneObservationOrder(frame->sourceFrame).olderThan(SceneObservationOrder(frame_->sourceFrame)))return;
   // Independent view workers finish at different times. Completion order
   // cannot turn an earlier observation into the latest world source. Use
   // the shared monotonic sample clock, with wrap-safe tick fallback for
   // sources without it. Never use max(game frame): a newer observation of
   // a real rewind/load must still retire the consumer's old presentation.
   const bool precise=std::isfinite(frame->observedMs)&&frame->observedMs>0&&std::isfinite(frame_->observedMs)&&frame_->observedMs>0;
   if(precise&&frame->observedMs<frame_->observedMs)return;
   if(!precise||frame->observedMs==frame_->observedMs){
    const int32_t order=int32_t(frame->tick-frame_->tick);
    if(order<0||(order==0&&frame->frame<frame_->frame))return;
   }
  }
  pid_=pid;match_=match;world_=world;retired=std::move(frame_);frame_=std::move(frame);
 }
 std::shared_ptr<const Frame> get(uint32_t pid,uint32_t match,uint32_t reveal,uint32_t now,bool worldOnly=false,worldframe::Token source={}){
  std::lock_guard<std::mutex>lock(mutex_);
  // Pausing freezes the world publication, not its presentation clock. A
  // caller pinned to those exact bytes can keep drawing without recapture.
  const auto retained=frame_?frame_->sourceFrame:worldframe::Token{};
  const bool exact=worldframe::sameObservation(source,retained);
  // Recovery without a current token must bind the retained token before use.
  const bool published=retained&&worldframe::displayGraphSource(retained->key);
  if(published&&source&&(!retained->key.sameWorld(source->key)||retained->key.frame>source->key.frame))return {};
  return frame_&&pid_==pid&&match_==match&&frame_->terrain->reveal==bool(reveal)&&
   (published||exact||uint32_t(now-(frame_->observationTick?frame_->observationTick:frame_->tick))<=500)&&(!worldOnly||world_)?frame_:nullptr;
 }
};
inline SceneBank&sceneBank(){static SceneBank bank;return bank;}
}}
