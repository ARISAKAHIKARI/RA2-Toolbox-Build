#pragma once
#include "core.h"
#include <array>
#include <map>
#include <string>
#include <tuple>
namespace um {
// Owned by one presentation worker. Cache pixels, not game pages. The
// caller supplies the verified resource revision and world identity.
class DecodedCameos {
 using Key=std::tuple<int,uint32_t,std::string,bool>;
 struct Entry {std::array<uint32_t,IW*IH> pixels{};uint32_t attempt=0;bool ready=false;};
 std::map<Key,Entry> entries_;
 uint64_t connection_=0,revision_=0;uint32_t match_=0;
public:
 void identity(uint64_t connection,uint32_t match,uint64_t revision){
  if(connection_!=connection||match_!=match||revision_!=revision){
   entries_.clear();connection_=connection;match_=match;revision_=revision;
  }
 }
 template<class Load>const std::array<uint32_t,IW*IH>* get(int category,uint32_t pointer,const std::string&id,bool forecast,uint32_t now,Load load){
  const Key key{category,pointer,id,forecast};auto found=entries_.find(key);
  if(found!=entries_.end()){
   if(found->second.ready)return &found->second.pixels;
   if(uint32_t(now-found->second.attempt)<1000)return nullptr;
  }else{
   if(entries_.size()>=512)entries_.erase(entries_.begin());
   found=entries_.try_emplace(key).first;
  }
  auto&e=found->second;e.attempt=now;e.ready=load(e.pixels)&&visibleArgb(e.pixels);
  return e.ready?&e.pixels:nullptr;
 }
};
}
