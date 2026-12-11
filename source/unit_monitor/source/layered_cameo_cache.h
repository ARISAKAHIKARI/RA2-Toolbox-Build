#pragma once
#include "core.h"
#include <array>
#include <map>
#include <string>
#include <utility>
#include <cstdint>
namespace um {
// Presentation only. The disk INI identity is independent of live TypeClass
// pointers and buildability. Live overrides never erase a successful image
// because one publication, filename, palette or SHP is temporarily missing.
class LayeredCameos {
public:
 using Pixels=std::array<uint32_t,IW*IH>;
 struct Result {const Pixels*pixels=nullptr;bool upgradePending=false;};
private:
 using Key=std::pair<int,std::string>;
 struct Entry {
  Pixels disk{},live{};
  uint64_t diskVersion=0,liveVersion=0,used=0;
  uint32_t diskAt=0,liveAt=0,pointer=0;
  bool diskAttempted=false,diskFresh=false,diskReady=false;
  bool liveAttempted=false,liveFresh=false,liveReady=false,forecast=false;
 };
 std::map<Key,Entry> entries_;
 uint64_t connection_=0,revision_=0,serial_=0;uint32_t match_=0;
 static constexpr size_t Capacity=2048;
 static std::string normalized(std::string id){
  for(char&c:id)if(c>='a'&&c<='z')c=char(c-'a'+'A');return id;
 }
public:
 uint64_t revision()const{return revision_;}
 void identity(uint64_t connection,uint32_t match){
  if(connection_!=connection){entries_.clear();++revision_;connection_=connection;match_=match;}
  else if(match_!=match){
   // Keep installation artwork; no live override may cross a match.
   for(auto&item:entries_){auto&e=item.second;e.liveReady=e.liveAttempted=e.liveFresh=false;e.liveVersion=0;e.pointer=0;}
   ++revision_;match_=match;
  }
 }
 template<class Disk,class Live>Result get(int category,const std::string&id,uint32_t pointer,bool forecast,
     uint64_t diskVersion,uint64_t liveVersion,uint32_t now,Disk loadDisk,Live loadLive){
  if(id.empty())return {};
  const Key key{category,normalized(id)};
  auto found=entries_.find(key);
  if(found==entries_.end()){
   if(entries_.size()>=Capacity){
    auto oldest=entries_.begin();
    for(auto i=entries_.begin();i!=entries_.end();++i)if(i->second.used<oldest->second.used)oldest=i;
    entries_.erase(oldest);++revision_;
   }
   found=entries_.try_emplace(key).first;
  }
  auto&e=found->second;e.used=++serial_;
  // Always establish/refresh the file baseline before considering live data.
  if(!e.diskAttempted||e.diskVersion!=diskVersion||(!e.diskFresh&&uint32_t(now-e.diskAt)>=5000)){
   e.diskAttempted=true;e.diskVersion=diskVersion;e.diskAt=now;
   Pixels next{};e.diskFresh=loadDisk(next);
   if(e.diskFresh){if(!e.diskReady||e.disk!=next)++revision_;e.disk=std::move(next);e.diskReady=true;}
  }
  const bool changedType=!e.liveAttempted||e.pointer!=pointer||e.forecast!=forecast;
  const bool changedPublication=e.liveVersion!=liveVersion;
  // A new type pointer or transition to buildable bypasses the retry delay.
  // Repeated misses in the same stable publication are bounded.
  if(liveVersion&&(changedType||((changedPublication||!e.liveFresh)&&uint32_t(now-e.liveAt)>=1000))){
   e.liveAttempted=true;e.pointer=pointer;e.forecast=forecast;e.liveVersion=liveVersion;e.liveAt=now;
   Pixels next{};e.liveFresh=loadLive(next,e.diskReady);
   if(e.liveFresh){if(!e.liveReady||e.live!=next)++revision_;e.live=std::move(next);e.liveReady=true;}
  }
  const bool current=liveVersion&&e.liveFresh&&e.liveVersion==liveVersion&&e.pointer==pointer&&e.forecast==forecast;
  return {e.liveReady?&e.live:e.diskReady?&e.disk:nullptr,!current};
 }
};
}
