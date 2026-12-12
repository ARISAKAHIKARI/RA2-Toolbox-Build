#pragma once
#include "core.h"
#include <array>
#include <map>
#include <string>
#include <tuple>
namespace um {
// The installation layer is independent of the native pointer and world
// resource readiness. Live upgrades are scoped to the exact type identity.
// An unsuccessful refresh never destroys a previously decoded same-world icon.
class LayeredCameos {
public:
 using Pixels=std::array<uint32_t,IW*IH>;
 struct Result {const Pixels*pixels=nullptr;bool changed=false;bool provisional=true;};
private:
 using Key=std::pair<int,std::string>;
 struct Entry {
  Pixels disk{},live{};
  uint32_t pointer=0,diskAt=0,liveAt=0;
  uint64_t diskRevision=0,liveRevision=0;
  bool diskReady=false,liveReady=false,diskTried=false,liveTried=false,diskRefreshFailed=false;
  const Pixels* visible()const{return liveReady?&live:diskReady?&disk:nullptr;}
 };
 std::map<Key,Entry> entries_;
 uint64_t connection_=0,revision_=0;uint32_t match_=0;
public:
 void identity(uint64_t connection,uint32_t match){
  if(connection_!=connection||match_!=match){entries_.clear();++revision_;connection_=connection;match_=match;}
 }
 template<class Disk,class Live>Result prepare(int category,uint32_t pointer,const std::string&id,
  uint32_t now,uint64_t diskRevision,uint64_t liveRevision,bool published,Disk disk,Live live){
  Key key{category,id};
  auto it=entries_.find(key);
  if(it==entries_.end()){
   if(entries_.size()>=512){entries_.erase(entries_.begin());++revision_;}
   it=entries_.try_emplace(key).first;
  }
  auto&e=it->second;
  const Pixels* before=e.visible();
  // Copy only the small visible image; no resource bytes or game pages.
  Pixels previous{};const bool had=before!=nullptr;if(had)previous=*before;
  // A temporarily absent pointer is not identity-change evidence. A new
  // positive pointer invalidates only the old live layer, not the disk image.
  if(pointer&&e.pointer!=pointer){e.pointer=pointer;e.liveReady=e.liveTried=false;}
  if(!e.diskTried||e.diskRevision!=diskRevision||
     ((!e.diskReady||e.diskRefreshFailed)&&uint32_t(now-e.diskAt)>=1000)){
   e.diskTried=true;e.diskAt=now;e.diskRevision=diskRevision;
   Pixels next{};e.diskRefreshFailed=!disk(next)||!visibleArgb(next);if(!e.diskRefreshFailed){e.disk=next;e.diskReady=true;}
  }
  if(published&&pointer&&(!e.liveTried||e.liveRevision!=liveRevision||
     uint32_t(now-e.liveAt)>=(e.liveReady?5000u:1000u))){
   e.liveTried=true;e.liveAt=now;e.liveRevision=liveRevision;
   Pixels next{};if(live(next)&&visibleArgb(next)){e.live=next;e.liveReady=true;}
  }
  const auto* after=e.visible();
  const bool changed=had!=bool(after)||(had&&after&&previous!=*after);
  if(changed)++revision_;
  return {after,changed,!e.liveReady};
 }
 uint64_t revision()const{return revision_;}
 const Pixels* get(int category,const std::string&id)const{
  auto it=entries_.find({category,id});return it==entries_.end()?nullptr:it->second.visible();
 }
};
}
