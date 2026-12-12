#pragma once
#include "gpu_voxel.h"
#include <map>
#include <list>
#include <mutex>
#include <tuple>
#include <type_traits>
#include <atomic>
#include "render_memory_budget.h"
namespace external {namespace nativeimages {
// Immutable native-pixel world materials, BEFORE viewport composition/scaling.
// Image includes its depth, shadows and pure-value GPU triangles. No reader,
// HWND, driver resource or viewport-specific cursor/selection is shared.
struct Signature {
 uint64_t a=1469598103934665603ull,b=0x9e3779b97f4a7c15ull;
 void bytes(const void*data,size_t size){auto p=static_cast<const uint8_t*>(data);for(size_t i=0;i<size;++i){a=(a^p[i])*1099511628211ull;b^=p[i]+0x9e3779b97f4a7c15ull+(b<<6)+(b>>2);}}
 template<class T>void add(const T&value){static_assert(std::is_arithmetic<T>::value,"hash scalar fields, never structure padding");bytes(&value,sizeof value);}
};
struct Key {
 std::array<uint64_t,24> values{};std::array<uint32_t,256> palette{};
 bool operator<(const Key&o)const{return std::tie(values,palette)<std::tie(o.values,o.palette);}
};
inline size_t bytes(const voxel::Image&i){size_t n=sizeof i+i.pixels.capacity()*4+i.depth.capacity()*4+i.indices.capacity()+i.nativeShape.capacity()*sizeof(int32_t)+i.nativeShapeCoverage.capacity();
 // TMP second-shape/coverage and immutable packed-source/palette owners are
 // real storage too. Shared owners are conservatively charged per image.
 if(i.sourcePalette)n+=sizeof(*i.sourcePalette)+i.sourcePalette->capacity()*sizeof(uint32_t);
 if(i.blendSource)n+=sizeof(*i.blendSource)+i.blendSource->capacity()*sizeof(uint32_t);
 n+=(i.attachments.capacity()-i.attachments.size())*sizeof(voxel::Image);
 if(i.gpuRaster)n+=sizeof(gpuvoxel::Prepared)+i.gpuRaster->triangles.capacity()*sizeof(gpuvoxel::Triangle);for(const auto&a:i.attachments)n+=bytes(a);return n;}
template<class KeyType>class BasicBank {
 using Recency=std::list<const KeyType*>;
 struct Entry {std::shared_ptr<const voxel::Image>image;size_t bytes;typename Recency::iterator recent;bool protectedEntry=false;};
 std::mutex mutex_;std::map<KeyType,Entry>entries_;Recency probation_,protected_;
 // Eviction of an image still held by a current scene does not free that
 // image. Retain a bounded NON-owning index so another view can reuse the
 // exact material without decoding/allocating the same pixels again.
 struct WeakEntry {std::weak_ptr<const voxel::Image> image;typename Recency::iterator recent;};
 std::map<KeyType,WeakEntry> weak_;Recency weakRecent_;
 const size_t weakLimit_;
 uint64_t weakHits_=0,liveRetiredBytes_=0;
 size_t bytes_=0,protectedBytes_=0,budget_;
 void eraseWeak(typename std::map<KeyType,WeakEntry>::iterator it){weakRecent_.erase(it->second.recent);weak_.erase(it);}
 void rememberWeak(const KeyType&key,const std::shared_ptr<const voxel::Image>&image,size_t cost)noexcept{
  if(image.use_count()<=1)return;
  liveRetiredBytes_+=cost;
  if(!weakLimit_)return;
  // The index is only an optimization. Allocation pressure must not veto
  // actual eviction, nor cause a strong reference to survive here.
  try{
   if(auto existing=weak_.find(key);existing!=weak_.end()){
    existing->second.image=image;weakRecent_.splice(weakRecent_.end(),weakRecent_,existing->second.recent);return;
   }
   while(weak_.size()>=weakLimit_)eraseWeak(weak_.find(*weakRecent_.front()));
   auto entry=weak_.emplace(key,WeakEntry{image,{}}).first;
   try{weakRecent_.push_back(&entry->first);}catch(...){weak_.erase(entry);return;}
   entry->second.recent=std::prev(weakRecent_.end());
  }catch(...){}
 }
 uint64_t hits_=0,misses_=0,insertions_=0,evictions_=0,evictedBytes_=0,trimmed_=0,trimmedBytes_=0,rejected_=0,promotions_=0,demotions_=0,protectedHits_=0,probationHits_=0;
 size_t protectedLimit()const{return budget_-budget_/4;}
 void demote(){
  while(protectedBytes_>protectedLimit()&&!protected_.empty()){
   auto it=entries_.find(*protected_.front());auto&e=it->second;
   probation_.splice(probation_.end(),protected_,e.recent);
   e.protectedEntry=false;protectedBytes_-=e.bytes;++demotions_;
  }
 }
 void touch(Entry&e){
  if(e.protectedEntry){protected_.splice(protected_.end(),protected_,e.recent);++protectedHits_;return;}
  ++probationHits_;
  if(e.bytes>protectedLimit()){probation_.splice(probation_.end(),probation_,e.recent);return;}
  protected_.splice(protected_.end(),probation_,e.recent);e.protectedEntry=true;protectedBytes_+=e.bytes;++promotions_;
  demote();
 }
 // Retire probationary material first. If it is exhausted, trim protected
 // material in recency order. Every live frame retains its immutable owner.
 size_t retire(std::vector<std::shared_ptr<const voxel::Image>>&retired,bool pressure){
  auto&queue=probation_.empty()?protected_:probation_;if(queue.empty())return 0;
  auto old=entries_.find(*queue.front());auto&e=old->second;const size_t cost=e.bytes;
  rememberWeak(old->first,e.image,cost);
  retired.push_back(std::move(e.image));
  if(e.protectedEntry)protectedBytes_-=cost;
  bytes_-=cost;queue.pop_front();entries_.erase(old);
  if(pressure){++trimmed_;trimmedBytes_+=cost;}else{++evictions_;evictedBytes_+=cost;}
  return cost;
 }
public:
 explicit BasicBank(size_t budget=rendermemory::SharedImages,size_t weakLimit=0):weakLimit_(weakLimit),budget_(budget){}
 std::shared_ptr<const voxel::Image>get(const KeyType&key){
  std::lock_guard<std::mutex>lock(mutex_);auto at=entries_.find(key);
  if(at!=entries_.end()){touch(at->second);++hits_;return at->second.image;}
  if(auto old=weak_.find(key);old!=weak_.end()){
   if(auto live=old->second.image.lock()){
    weakRecent_.splice(weakRecent_.end(),weakRecent_,old->second.recent);
    ++weakHits_;++hits_;return live; // no new strong bank entry or eviction
   }
   eraseWeak(old);
  }
  ++misses_;return {};
 }
 void put(KeyType key,std::shared_ptr<const voxel::Image>image){
  if(!image||image->incomplete)return;size_t cost=bytes(*image)+sizeof(Entry)+sizeof(KeyType)+7*sizeof(void*);
  std::vector<std::shared_ptr<const voxel::Image>> retired;
  std::lock_guard<std::mutex>lock(mutex_);
  if(cost>budget_||bytes_>budget_){++rejected_;return;}
  if(entries_.count(key))return;
  if(auto old=weak_.find(key);old!=weak_.end()){
   if(!old->second.image.expired())return;
   eraseWeak(old);
  }
  // A one-time insert cannot displace protected material while eligible
  // probationary entries remain. Admit new material into probation only.
  while(!entries_.empty()&&cost>budget_-bytes_)retire(retired,false);
  auto inserted=entries_.emplace(std::move(key),Entry{std::move(image),cost,{},false}).first;
  try{probation_.push_back(&inserted->first);}catch(...){entries_.erase(inserted);throw;}
  inserted->second.recent=std::prev(probation_.end());bytes_+=cost;++insertions_;
 }
 size_t limit(){std::lock_guard<std::mutex>lock(mutex_);return budget_;}
 size_t setBudget(size_t budget,size_t maxEntries=128,size_t maxBytes=32*1024*1024){
  std::vector<std::shared_ptr<const voxel::Image>> retired;size_t removed=0;
  {std::lock_guard<std::mutex>lock(mutex_);budget_=budget;
   // Trim existing probation before demoting. Do not accidentally evict a
   // newly demoted hot item before colder probationary entries.
   while(bytes_>budget_&&!entries_.empty()&&retired.size()<maxEntries&&removed<maxBytes)removed+=retire(retired,true);
   demote();
  }return removed;
 }
 struct Stats{size_t resident,entries;uint64_t hits,misses,insertions,evictions,evictedBytes,trimmed,trimmedBytes,rejected;size_t protectedBytes,protectedEntries;uint64_t promotions,demotions,protectedHits,probationHits;size_t weakEntries;uint64_t weakHits,liveRetiredBytes;};
 Stats stats(){std::lock_guard<std::mutex>lock(mutex_);return {bytes_,entries_.size(),hits_,misses_,insertions_,evictions_,evictedBytes_,trimmed_,trimmedBytes_,rejected_,protectedBytes_,protected_.size(),promotions_,demotions_,protectedHits_,probationHits_,weak_.size(),weakHits_,liveRetiredBytes_};}
};
using Bank=BasicBank<Key>;
// Large per-pose world materials benefit most; shared tile banks retain
// their previous policy. The non-owning index cannot increase pixel memory.
inline Bank&bank(){static Bank value(rendermemory::SharedImages,4096);return value;}
inline std::atomic<bool> pressureActive{false};
inline size_t formationBudget(){return pressureActive.load(std::memory_order_relaxed)?rendermemory::PressuredFormationImages:rendermemory::FormationImages;}
}}

