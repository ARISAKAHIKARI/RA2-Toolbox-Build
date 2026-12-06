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
namespace external {namespace displayaudit {
enum class Reason:unsigned {Missing,Unreadable,OptionalMissing,OptionalUnreadable,ResourceMissing,BlockedRemote,Unbound,Invalid,Count};
inline const wchar_t*name(Reason r){
 static constexpr const wchar_t* names[]={L"world-missing",L"world-unreadable",L"optional-missing",L"optional-unreadable",L"resource-missing",L"blocked-remote",L"unbound",L"invalid"};
 return names[unsigned(r)];
}
using Key=std::tuple<std::wstring,uint32_t,uint32_t,Reason,uint32_t,size_t,std::string,unsigned>;
struct Window{
 std::map<Key,uint64_t> rows;
 uint64_t overflow=0;
 static constexpr size_t Limit=65536;
 void record(Key key,uint64_t n=1){
  auto at=rows.find(key);
  if(at!=rows.end()){at->second+=n;return;}
  if(rows.size()>=Limit){overflow+=n;return;}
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
    L" reason="+name(reason)+L" at="+hex+L" bytes="+std::to_wstring(n)+L" count="+std::to_wstring(row.second)+
    L" site="+std::wstring(file.begin(),file.end())+L":"+std::to_wstring(line));
  }
 }
};
inline Collector&collector(){static auto*c=new Collector;return *c;}
class Session{
 Window local_;std::wstring consumer_=L"shared-host";uint32_t last_=0;
 static std::string file(readfallback::Location where){
  if(!where.file)return {};
  std::string name=where.file;const auto pos=name.find_last_of("/\\");return pos==name.npos?name:name.substr(pos+1);
 }
public:
 ~Session(){flush();}
 void consumer(const wchar_t*name){if(consumer_!=name){flush();consumer_=name;}}
 void record(uint32_t pid,uint32_t match,Reason why,uint32_t at,size_t n,readfallback::Location where={}){
  local_.record({consumer_,pid,match,why,at,n,file(where),where.line});
 }
 void flush(){collector().merge(local_);}
 void poll(uint32_t now){if(uint32_t(now-last_)>=1000){last_=now;flush();}}
};
}}
