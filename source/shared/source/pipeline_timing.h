#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <initializer_list>
#include <iomanip>
#include <sstream>
#include <string>
namespace pipelineperf {
using Clock=std::chrono::steady_clock;
using Sink=void(*)(const std::wstring&);
struct ResourceSample {uint64_t cpu100ns=0;uint32_t faults=0,thread=0;bool cpuValid=false,faultValid=false;};
using ResourceProbe=ResourceSample(*)() noexcept;
inline std::atomic<ResourceProbe> resourceProbe{nullptr};
inline void setResourceProbe(ResourceProbe probe)noexcept{resourceProbe.store(probe,std::memory_order_relaxed);}
// Fault count is process-wide and may overlap other sampled stages/threads.
// CPU time is measured on the actual thread executing the scope.
inline double milliseconds(Clock::duration value){return std::chrono::duration<double,std::milli>(value).count();}
// Each instance belongs to one worker/UI thread. Aggregate in place; formatting
// and logging happen at most once per five seconds, including failed attempts.
class Window {
 struct Slot {const wchar_t*name=nullptr;uint64_t count=0;double sum=0,max=0;
  uint64_t probeAttempts=0,cpuSamples=0,faultSamples=0,cpu100ns=0,faults=0;uint32_t thread=0;};
 std::array<Slot,16> slots_{};const wchar_t*name_;Clock::time_point since_=Clock::now(),attemptAt_=since_;uint64_t failedReports_=0;
public:
 Window(const wchar_t*name,std::initializer_list<const wchar_t*>stages):name_(name){size_t i=0;for(auto stage:stages)if(i<slots_.size())slots_[i++].name=stage;}
 void add(unsigned index,double ms)noexcept{if(index>=slots_.size())return;auto&s=slots_[index];++s.count;s.sum+=ms;s.max=std::max(s.max,ms);}
 ResourceProbe beginResource(unsigned index,ResourceSample&before)noexcept{
  if(index>=slots_.size())return nullptr;
  auto probe=resourceProbe.load(std::memory_order_relaxed);
  if(!probe||((slots_[index].probeAttempts++)&127u))return nullptr;
  before=probe();return probe;
 }
 void endResource(unsigned index,const ResourceSample&before,const ResourceSample&after)noexcept{
  if(index>=slots_.size()||!before.thread||before.thread!=after.thread)return;
  auto&s=slots_[index];s.thread=after.thread;
  if(before.cpuValid&&after.cpuValid&&after.cpu100ns>=before.cpu100ns){++s.cpuSamples;s.cpu100ns+=after.cpu100ns-before.cpu100ns;}
  if(before.faultValid&&after.faultValid){++s.faultSamples;s.faults+=uint32_t(after.faults-before.faults);}
 }
 void report(Sink sink)noexcept{
  const auto now=Clock::now();if(!sink||now-attemptAt_<std::chrono::seconds(5))return;
  attemptAt_=now;
  // Diagnostics can allocate or call an unavailable logger. Never let them
  // escape a Scope destructor, especially while another exception unwinds.
  // Keep aggregates until a successful write; failures only defer the retry.
  try{
   std::wostringstream text;text<<L"pipeline "<<name_<<L" window_ms="<<std::fixed<<std::setprecision(2)<<milliseconds(now-since_);
   for(const auto&s:slots_)if(s.name)text<<L" "<<s.name<<L"[n="<<s.count<<L",mean_ms="<<(s.count?s.sum/s.count:0.)<<L",max_ms="<<s.max<<L"]";
   for(const auto&s:slots_)if(s.name&&(s.cpuSamples||s.faultSamples))
    text<<L" "<<s.name<<L"_resources[tid="<<s.thread<<L",cpu_samples="<<s.cpuSamples
        <<L",cpu_ms="<<double(s.cpu100ns)/10000.0<<L",fault_samples="<<s.faultSamples
        <<L",process_fault_delta="<<s.faults<<L"]";
   if(failedReports_)text<<L" log_failures="<<failedReports_;
   sink(text.str());
   for(auto&s:slots_){s.count=0;s.sum=s.max=0.;s.cpuSamples=s.faultSamples=s.cpu100ns=s.faults=0;}since_=now;
  }catch(...){++failedReports_;}
 }
};
class Scope {
 Window&window_;unsigned index_;Sink sink_;Clock::time_point started_=Clock::now();bool done_=false;ResourceSample before_{};ResourceProbe probe_=nullptr;
public:
 Scope(Window&window,unsigned index,Sink sink=nullptr):window_(window),index_(index),sink_(sink){probe_=window_.beginResource(index_,before_);}
 Scope(const Scope&)=delete;Scope&operator=(const Scope&)=delete;
 void finish()noexcept{if(done_)return;done_=true;if(probe_)window_.endResource(index_,before_,probe_());window_.add(index_,milliseconds(Clock::now()-started_));if(sink_)window_.report(sink_);}
 ~Scope()noexcept{finish();}
};
}
