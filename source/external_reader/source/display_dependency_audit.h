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
 uint64_t overflow=0;
 static constexpr size_t Limit=65536;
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
  if(local.rows.empty()&&!local.overflow)return;
  std::lock_guard<std::mutex>lock(mutex_);
  for(auto&row:local.rows)pending_.record(row.first,row.second);
  pending_.overflow+=local.overflow;local={};
 }
 template<class Log>void drain(Log log){
  Window now;
  {std::lock_guard<std::mutex>lock(mutex_);std::swap(now,pending_);}
  if(now.rows.empty()&&!now.overflow)return;
  log(L"display-dependency-summary unique="+std::to_wstring(now.rows.size())+L" overflow="+std::to_wstring(now.overflow));
  // One entry per line: no Top-N filtering and no oversized logger line.
  for(const auto&row:now.rows){
   const auto&[consumer,pid,match,reason,at,n,file,line]=row.first;
   wchar_t hex[16];swprintf(hex,16,L"%08X",at);
   log(L"display-dependency consumer="+consumer+L" pid="+std::to_wstring(pid)+L" match="+std::to_wstring(match)+
    L" reason="+name(reason)+L" at="+hex+L" bytes="+std::to_wstring(n)+L" count="+std::to_wstring(row.second.count)+L" firstFrame="+std::to_wstring(row.second.firstFrame)+L" lastFrame="+std::to_wstring(row.second.lastFrame)+L" firstSerial="+std::to_wstring(row.second.firstSerial)+L" lastSerial="+std::to_wstring(row.second.lastSerial)+
    L" site="+std::wstring(file.begin(),file.end())+L":"+std::to_wstring(line));
  }
 }
};
inline Collector&collector(){static auto*c=new Collector;return *c;}
class Session{
 Window local_;std::wstring consumer_=L"shared-host";uint32_t last_=0;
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
 ~Session(){flush();}
 void consumer(const wchar_t*name){if(consumer_!=name){flush();consumer_=name;}}
 void record(uint32_t pid,uint32_t match,Reason why,uint32_t at,size_t n,readfallback::Location where={},int32_t frame=-1,uint32_t serial=0){
  auto&h=slot(pid,match,why,at,n,where);
  const Evidence next{1,frame,frame,serial,serial};
  if(h.evidence&&h.pid==pid&&h.match==match&&h.reason==why&&h.at==at&&h.bytes==n&&h.site.file==where.file&&h.site.line==where.line){
   h.evidence->add(next);return;
  }
  Key key{consumer_,pid,match,why,at,n,file(where),where.line};
  auto it=local_.rows.find(key);
  if(it==local_.rows.end()){
   if(local_.rows.size()>=Window::Limit){++local_.overflow;return;}
   it=local_.rows.emplace(std::move(key),Evidence{}).first;
  }
  it->second.add(next);h={pid,match,at,n,why,where,&it->second};
 }
 void flush(){hot_={};collector().merge(local_);}
 void poll(uint32_t now){if(uint32_t(now-last_)>=1000){last_=now;flush();}}
};
}}
