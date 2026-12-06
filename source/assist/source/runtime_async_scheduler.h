#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace assist { namespace runtimeasync {
// One owner (game dispatcher), one worker. Registration and destruction
// happen only with the worker stopped. No game pointers, engine calls,
// Shared writes or live reads in a calculation: input and output are values.
struct Key {
 uint32_t match=0,request=0,inputRevision=0,configRevision=0;
 int32_t frame=-1;
 bool operator==(const Key& b)const noexcept{
  return match==b.match&&request==b.request&&inputRevision==b.inputRevision&&
   configRevision==b.configRevision&&frame==b.frame;
 }
};
enum class Begin {Acquired,Busy,Duplicate,Unavailable};
enum class Result {Pending,Complete,Failed,Cancelled};
struct Cancellation {
 const std::atomic<uint32_t>& current;uint32_t generation;
 bool cancelled()const noexcept{return current.load(std::memory_order_acquire)!=generation;}
};
template<size_t Capacity>class Scheduler;
class LaneBase {
 template<size_t>friend class Scheduler;
 enum State:uint32_t {Idle,Building,Queued,Running,Ready};
 std::atomic<uint32_t> state_{Idle};
 const void* owner_=nullptr;
 Key key_{},acceptedKey_{};
 uint32_t generation_=0,acceptedGeneration_=0;
 Result result_=Result::Pending;
 using Run=bool(*)(LaneBase&,const Cancellation&) noexcept;
 Run run_;
protected:
 explicit LaneBase(Run run) noexcept:run_(run){}
 ~LaneBase()=default;
public:
 LaneBase(const LaneBase&)=delete;LaneBase&operator=(const LaneBase&)=delete;
};
template<class Input,class Output>class Lane final:public LaneBase {
 template<size_t>friend class Scheduler;
 static_assert(std::is_trivially_copyable<Input>::value&&std::is_trivially_copyable<Output>::value,
  "Runtime async lanes require value snapshots; never store borrowed live memory");
 using Calculate=bool(*)(const Input&,Output&,const Cancellation&) noexcept;
 Calculate calculate_;
 Input input_{};Output output_{};
 static bool run(LaneBase& base,const Cancellation&cancel)noexcept{
  auto& lane=static_cast<Lane&>(base);
  return lane.calculate_&&lane.calculate_(lane.input_,lane.output_,cancel);
 }
public:
 explicit Lane(Calculate calculate) noexcept:LaneBase(&run),calculate_(calculate){}
};
// Fixed mailbox per feature, one running job globally. A lane cannot
// overwrite queued/running input or an unconsumed result. Different lanes
// are serviced round-robin. No per-job allocations, locks, or waits.
template<size_t Capacity=8>class Scheduler {
 static_assert(Capacity>0&&Capacity<=32,"bounded Runtime task lanes");
 static_assert(std::atomic<uint32_t>::is_always_lock_free,"game thread must not wait on atomic state");
 std::array<LaneBase*,Capacity> lanes_{};
 size_t count_=0,cursor_=0; // cursor is worker-owned while active
 std::atomic<uint32_t> generation_{1},stopping_{0};
 bool owns(const LaneBase& lane)const noexcept{return lane.owner_==this;}
 uint32_t epoch()const noexcept{return generation_.load(std::memory_order_acquire);}
 static void idle(LaneBase& lane)noexcept{lane.state_.store(LaneBase::Idle,std::memory_order_release);}
public:
 Scheduler()=default;Scheduler(const Scheduler&)=delete;Scheduler&operator=(const Scheduler&)=delete;
 // Owner only, before worker launch. Lane storage outlives the scheduler
 // and every worker access; use Runtime module-static storage on integration.
 bool attach(LaneBase& lane)noexcept{
  if(lane.owner_||count_==Capacity)return false;
  lane.owner_=this;lanes_[count_++]=&lane;return true;
 }
 bool stopping()const noexcept{return stopping_.load(std::memory_order_acquire)!=0;}
 // Owner writes a private input buffer, then submits. Never retain the
 // returned pointer after submit/abandon/stop. Frame advances alone do not
 // invalidate a running task; explicit world/config retirement does.
 template<class I,class O>Begin begin(Lane<I,O>& lane,const Key& key,I*& input)noexcept{
  input=nullptr;if(!owns(lane)||stopping()||!key.match)return Begin::Unavailable;
  const auto g=epoch();auto state=lane.state_.load(std::memory_order_acquire);
  if(state==LaneBase::Ready&&lane.generation_!=g){idle(lane);state=LaneBase::Idle;}
  if(state!=LaneBase::Idle)return Begin::Busy;
  if(lane.acceptedGeneration_==g&&lane.acceptedKey_==key)return Begin::Duplicate;
  lane.key_=key;lane.generation_=g;lane.result_=Result::Pending;
  lane.state_.store(LaneBase::Building,std::memory_order_relaxed);input=&lane.input_;return Begin::Acquired;
 }
 bool abandon(LaneBase& lane)noexcept{
  if(!owns(lane)||lane.state_.load(std::memory_order_acquire)!=LaneBase::Building)return false;
  idle(lane);return true;
 }
 bool submit(LaneBase& lane)noexcept{
  if(!owns(lane)||lane.state_.load(std::memory_order_acquire)!=LaneBase::Building)return false;
  if(stopping()||lane.generation_!=epoch()){idle(lane);return false;}
  lane.state_.store(LaneBase::Queued,std::memory_order_release);return true;
 }
 // Worker only. One bounded dispatch, no spin when there is no queued job.
 bool runOne()noexcept{
  if(stopping()||!count_)return false;
  for(size_t n=0;n<count_;++n){
   const size_t i=(cursor_+n)%count_;auto& lane=*lanes_[i];
   uint32_t expected=LaneBase::Queued;
   if(!lane.state_.compare_exchange_strong(expected,LaneBase::Running,std::memory_order_acq_rel,std::memory_order_relaxed))continue;
   cursor_=(i+1)%count_;
   const Cancellation cancel{generation_,lane.generation_};
   bool ok=false;if(!cancel.cancelled()&&!stopping())ok=lane.run_(lane,cancel);
   lane.result_=cancel.cancelled()||stopping()?Result::Cancelled:ok?Result::Complete:Result::Failed;
   lane.state_.store(LaneBase::Ready,std::memory_order_release);return true;
  }
  return false;
 }
 // Owner only. Borrow immutable output until release; callers must perform
 // their own current-object validation before accepting a proposed result.
 template<class I,class O>Result poll(Lane<I,O>& lane,const O*& output,Key* key=nullptr)const noexcept{
  output=nullptr;
  if(!owns(lane)||lane.state_.load(std::memory_order_acquire)!=LaneBase::Ready)return Result::Pending;
  if(key)*key=lane.key_;
  if(stopping()||lane.generation_!=epoch())return Result::Cancelled;
  if(lane.result_==Result::Complete)output=&lane.output_;
  return lane.result_;
 }
 bool release(LaneBase& lane,bool accepted=false)noexcept{
  if(!owns(lane)||lane.state_.load(std::memory_order_acquire)!=LaneBase::Ready)return false;
  // Deduplicate only a successfully consumed result. A failed calculation
  // or rejected proposal can be retried with the identical input key.
  if(accepted&&!stopping()&&lane.generation_==epoch()&&lane.result_==Result::Complete){
   lane.acceptedKey_=lane.key_;lane.acceptedGeneration_=lane.generation_;
  }
  idle(lane);return true;
 }
 void invalidate()noexcept{
  uint32_t next=epoch()+1;if(!next)++next;
  generation_.store(next,std::memory_order_release);
 }
 void requestStop()noexcept{
  if(!stopping_.exchange(1,std::memory_order_acq_rel))invalidate();
 }
 // Only after the worker has exited (or was never started). Owner must
 // have released all borrowed pointers. Do not call from the worker.
 void retireStopped()noexcept{
  if(!stopping())return;
  for(size_t i=0;i<count_;++i)idle(*lanes_[i]);
  cursor_=0;
 }
 // Explicit restart after retireStopped, never a hidden thread restart.
 void resumeStopped()noexcept{stopping_.store(0,std::memory_order_release);}
};
}}
