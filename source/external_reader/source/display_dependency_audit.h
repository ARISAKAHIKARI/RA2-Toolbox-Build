#pragma once
#include "read_fallback_diagnostics.h"
#include <map>
#include <mutex>
#include <tuple>
#include <vector>
#include <string>
#include <utility>
#include <cwchar>
#include <cstdint>
#include <atomic>
#include <algorithm>
#include <array>
namespace external {namespace displayaudit {
enum class Reason:unsigned {Missing,Unreadable,OptionalMissing,OptionalUnreadable,ResourceMissing,BlockedRemote,Unbound,Invalid,SupplementWorldOK,SupplementWorldFailed,SupplementResourceOK,SupplementResourceFailed,SupplementCached,SupplementDenied,SupplementCachedFailed,Count};
inline const wchar_t*name(Reason r){
 static constexpr const wchar_t* names[]={L"world-missing",L"world-unreadable",L"optional-missing",L"optional-unreadable",L"resource-missing",L"blocked-remote",L"unbound",L"invalid",L"diagnostic-world-ok",L"diagnostic-world-failed",L"diagnostic-art-ok",L"diagnostic-art-failed",L"diagnostic-cache-hit",L"diagnostic-budget-denied",L"diagnostic-cache-failed"};
 return names[unsigned(r)];
}
using Key=std::tuple<std::wstring,uint32_t,uint32_t,Reason,uint32_t,size_t,std::string,unsigned>;
// Stack sampling of actual *publication dependency* failures. This is not
// the kernel's process-wide PageFaultCount. The Host supplies its native
// capture function only when the independent verbose diagnostic is enabled.
struct StackTrace {
 uint32_t hostPid=0,thread=0;uintptr_t imageBase=0;
 unsigned depth=0;std::array<uintptr_t,16> pcs{};
};
using StackProbe=bool(*)(StackTrace&) noexcept;
inline std::atomic<StackProbe> stackProbe{nullptr};
inline void setStackProbe(StackProbe probe)noexcept{stackProbe.store(probe,std::memory_order_relaxed);}
inline bool stackReason(Reason why){return unsigned(why)<=unsigned(Reason::Invalid);}
struct StackEvidence {Key key;StackTrace trace;int32_t frame=-1;uint32_t serial=0;};
inline std::wstring stackHex(uintptr_t at){wchar_t value[2*sizeof(uintptr_t)+1]{};swprintf(value,sizeof(value)/sizeof(*value),L"%llX",(unsigned long long)at);return value;}

// Process-local, deliberately not persisted. A toggle changes the epoch so
// old diagnostic bytes cannot be consulted by another diagnostic session.
inline std::atomic<uint32_t> probeEpoch{0};
inline uint32_t diagnosticEpoch(){return probeEpoch.load(std::memory_order_acquire);}
inline bool diagnosticEnabled(){return (diagnosticEpoch()&1u)!=0;}
inline void setDiagnostic(bool on){auto prior=diagnosticEpoch();if(bool(prior&1u)!=on)probeEpoch.store(prior+1,std::memory_order_release);}
struct Evidence{
 uint64_t count=0;int32_t firstFrame=-1,lastFrame=-1;uint32_t firstSerial=0,lastSerial=0;
 void add(const Evidence&e){
  if(!count){*this=e;return;}count+=e.count;
  if(e.firstFrame>=0&&(firstFrame<0||e.firstFrame<firstFrame)){firstFrame=e.firstFrame;firstSerial=e.firstSerial;}
  if(e.lastFrame>=lastFrame){lastFrame=e.lastFrame;lastSerial=e.lastSerial;}
 }
};
struct Window{
 std::map<Key,Evidence> rows;
 std::vector<StackEvidence> stacks;
 uint64_t overflow=0,stackOverflow=0;
 static constexpr size_t Limit=65536,StackLimit=256;
 void record(Key key,Evidence n={1,-1,-1,0,0}){
  auto at=rows.find(key);
  if(at!=rows.end()){at->second.add(n);return;}
  if(rows.size()>=Limit){overflow+=n.count;return;}
  rows.emplace(std::move(key),n);
 }
};
class Collector{
 std::mutex mutex_;Window pending_;
public:
 void merge(Window&local){
  if(local.rows.empty()&&local.stacks.empty()&&!local.overflow&&!local.stackOverflow)return;
  std::lock_guard<std::mutex>lock(mutex_);
  // Transfer the map nodes themselves, not another allocation/string copy
  // for each of thousands of distinct dependency rows in a busy scene.
  while(!local.rows.empty()){
   auto it=local.rows.begin();auto existing=pending_.rows.find(it->first);
   if(existing!=pending_.rows.end()){existing->second.add(it->second);local.rows.erase(it);}
   else if(pending_.rows.size()<Window::Limit)pending_.rows.insert(local.rows.extract(it));
   else {pending_.overflow+=it->second.count;local.rows.erase(it);}
  }
  for(auto&sample:local.stacks){
   if(pending_.stacks.size()<Window::StackLimit){try{pending_.stacks.push_back(std::move(sample));}catch(...){++pending_.stackOverflow;}}
   else ++pending_.stackOverflow;
  }
  pending_.overflow+=local.overflow;pending_.stackOverflow+=local.stackOverflow;
  local.stacks.clear();local.overflow=local.stackOverflow=0;
 }
 template<class Log>void drain(Log log){
  Window now;
  {std::lock_guard<std::mutex>lock(mutex_);std::swap(now,pending_);}
  if(now.rows.empty()&&now.stacks.empty()&&!now.overflow&&!now.stackOverflow)return;
  log(L"display-dependency-summary unique="+std::to_wstring(now.rows.size())+L" overflow="+std::to_wstring(now.overflow)+
      L" sampledStacks="+std::to_wstring(now.stacks.size())+L" stackOverflow="+std::to_wstring(now.stackOverflow));
  // One entry per line: no Top-N filtering and no oversized logger line.
  for(const auto&row:now.rows){
   const auto&[consumer,pid,match,reason,at,n,file,line]=row.first;
   wchar_t hex[16];swprintf(hex,16,L"%08X",at);
   log(L"display-dependency consumer="+consumer+L" pid="+std::to_wstring(pid)+L" match="+std::to_wstring(match)+
    L" reason="+name(reason)+L" at="+hex+L" bytes="+std::to_wstring(n)+L" count="+std::to_wstring(row.second.count)+L" firstFrame="+std::to_wstring(row.second.firstFrame)+L" lastFrame="+std::to_wstring(row.second.lastFrame)+L" firstSerial="+std::to_wstring(row.second.firstSerial)+L" lastSerial="+std::to_wstring(row.second.lastSerial)+
    L" site="+std::wstring(file.begin(),file.end())+L":"+std::to_wstring(line));
  }
  for(const auto&sample:now.stacks){
   const auto&[consumer,pid,match,reason,at,n,file,line]=sample.key;
   const auto&t=sample.trace;
   std::wstring pcs;for(unsigned i=0;i<t.depth&&i<t.pcs.size();++i){if(i)pcs+=L",";pcs+=stackHex(t.pcs[i]);}
   log(L"display-dependency-stack scope=logical-miss-sample consumer="+consumer+L" pid="+std::to_wstring(pid)+
    L" match="+std::to_wstring(match)+L" reason="+name(reason)+L" at="+stackHex(at)+L" bytes="+std::to_wstring(n)+
    L" frame="+std::to_wstring(sample.frame)+L" serial="+std::to_wstring(sample.serial)+
    L" site="+std::wstring(file.begin(),file.end())+L":"+std::to_wstring(line)+L" hostPid="+std::to_wstring(t.hostPid)+
    L" tid="+std::to_wstring(t.thread)+L" hostImageBase="+stackHex(t.imageBase)+L" pc="+pcs);
  }
 }
};
inline Collector&collector(){static auto*c=new Collector;return *c;}
class Session{
 Window local_;std::wstring consumer_=L"shared-host";uint32_t last_=0;
 uint64_t stackAttempts_=0;unsigned stackTaken_=0;
 static constexpr unsigned StackWindowLimit=16;
 void sampleStack(uint32_t pid,uint32_t match,Reason why,uint32_t at,size_t n,readfallback::Location where,int32_t frame,uint32_t serial,bool repeated)noexcept{
  const auto probe=stackProbe.load(std::memory_order_relaxed);
  if(!probe||!stackReason(why))return;
  const auto attempt=stackAttempts_++;
  // First distinct failed ranges, then a sparse sample of repeated ones;
  // never unwind millions of hot misses or tie this switch to remote reads.
  if(repeated&&(attempt&511u))return;
  if(stackTaken_>=StackWindowLimit){++local_.stackOverflow;return;}
  ++stackTaken_;
  try{
   StackTrace trace{};if(!probe(trace)||!trace.depth){++local_.stackOverflow;return;}
   local_.stacks.push_back({{consumer_,pid,match,why,at,n,file(where),where.line},trace,frame,serial});
  }catch(...){++local_.stackOverflow;}
 }
 // Hot repeated misses increment their existing evidence directly, without
 // path normalization, temporary strings or tree lookup on every read.
 // std::map node addresses remain stable until flush(); reset before merge.
 struct Hot {uint32_t pid=0,match=0,at=0;size_t bytes=0;Reason reason=Reason::Count;readfallback::Location site{};Evidence* evidence=nullptr;};
 std::array<Hot,1024> hot_{};
 Hot& slot(uint32_t pid,uint32_t match,Reason why,uint32_t at,size_t n,readfallback::Location where){
  const auto h=uint64_t(at)*2654435761u^uint64_t(n)*2246822519u^uint64_t(where.line)*3266489917u^uint64_t(pid)*668265263u^uint64_t(match)*374761393u^unsigned(why)^uintptr_t(where.file);
  return hot_[(h^(h>>20))&(hot_.size()-1)];
 }
 static std::string file(readfallback::Location where){
  if(!where.file)return {};
  std::string name=where.file;const auto pos=name.find_last_of("/\\");return pos==name.npos?name:name.substr(pos+1);
 }
public:
 ~Session(){try{flush();}catch(...){} }
 void consumer(const wchar_t*name){if(consumer_!=name){flush();consumer_=name;}}
 void record(uint32_t pid,uint32_t match,Reason why,uint32_t at,size_t n,readfallback::Location where={},int32_t frame=-1,uint32_t serial=0){
  auto&h=slot(pid,match,why,at,n,where);
  const Evidence next{1,frame,frame,serial,serial};
  if(h.evidence&&h.pid==pid&&h.match==match&&h.reason==why&&h.at==at&&h.bytes==n&&h.site.file==where.file&&h.site.line==where.line){
   h.evidence->add(next);sampleStack(pid,match,why,at,n,where,frame,serial,true);return;
  }
  Key key{consumer_,pid,match,why,at,n,file(where),where.line};
  auto it=local_.rows.find(key);
  if(it==local_.rows.end()){
   if(local_.rows.size()>=Window::Limit){++local_.overflow;return;}
   it=local_.rows.emplace(std::move(key),Evidence{}).first;
  }
  it->second.add(next);h={pid,match,at,n,why,where,&it->second};
  sampleStack(pid,match,why,at,n,where,frame,serial,false);
 }
 void flush(){hot_={};stackAttempts_=stackTaken_=0;collector().merge(local_);}
 void poll(uint32_t now){if(uint32_t(now-last_)>=1000){last_=now;flush();}}
};
}}
