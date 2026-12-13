#pragma once
#include "gpu_voxel.h"
#include <map>
#include <list>
#include <mutex>
#include <tuple>
#include <type_traits>
#include <atomic>
#include <array>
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
// Only call for a fully captured, non-building pure SHP. Keep world,
// type, exact palette, fingerprint, frame, variant and vehicle turret.
inline void canonicalCapturedShp(Key&key,int kind){
 if(kind==3)return;
 key.values[2]=0;key.values[7]=0;key.values[8]=0;key.values[22]=0;
 key.values[14]=0;key.values[15]=0;
 if(kind!=2)key.values[16]=0;
}
inline size_t bytes(const voxel::Image&i){size_t n=sizeof i+i.pixels.capacity()*4+i.depth.capacity()*4+i.indices.capacity()+i.nativeShape.capacity()*sizeof(int32_t)+i.nativeShapeCoverage.capacity();
 // TMP second-shape/coverage and immutable packed-source/palette owners are
 // real storage too. Shared owners are conservatively charged per image.
 if(i.sourcePalette)n+=sizeof(*i.sourcePalette)+i.sourcePalette->capacity()*sizeof(uint32_t);
 if(i.blendSource)n+=sizeof(*i.blendSource)+i.blendSource->capacity()*sizeof(uint32_t);
 n+=(i.attachments.capacity()-i.attachments.size())*sizeof(voxel::Image);
 if(i.gpuRaster)n+=sizeof(gpuvoxel::Prepared)+i.gpuRaster->triangles.capacity()*sizeof(gpuvoxel::Triangle);for(const auto&a:i.attachments)n+=bytes(a);return n;}
// 0 = unclassified, 1..9 = actor kind 0..8, 10 = voxel/mixed actor.
constexpr unsigned MaterialClasses=11;
inline unsigned materialClass(int kind,bool voxel){return voxel?10u:kind>=0&&kind<=8?unsigned(kind+1):0u;}
struct MaterialStats{uint64_t hits=0,misses=0,insertions=0,evictions=0,evictedBytes=0,resident=0;};
template<class KeyType>class BasicBank {
 using Recency=std::list<const KeyType*>;
 struct Entry {std::shared_ptr<const voxel::Image>image;size_t bytes;typename Recency::iterator recent;bool protectedEntry=false;unsigned category=0;};
 std::mutex mutex_;std::map<KeyType,Entry>entries_;Recency probation_,protected_;
 size_t bytes_=0,protectedBytes_=0,budget_;
 std::array<MaterialStats,MaterialClasses> materials_{};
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
  retired.push_back(std::move(e.image));
  if(e.protectedEntry)protectedBytes_-=cost;
  auto&material=materials_[e.category];material.resident-=cost;++material.evictions;material.evictedBytes+=cost;
  bytes_-=cost;queue.pop_front();entries_.erase(old);
  if(pressure){++trimmed_;trimmedBytes_+=cost;}else{++evictions_;evictedBytes_+=cost;}
  return cost;
 }
public:
 explicit BasicBank(size_t budget=rendermemory::SharedImages):budget_(budget){}
 std::shared_ptr<const voxel::Image>get(const KeyType&key,unsigned category=0){std::lock_guard<std::mutex>lock(mutex_);auto at=entries_.find(key);if(at==entries_.end()){++misses_;++materials_[category<MaterialClasses?category:0].misses;return {};}touch(at->second);++hits_;++materials_[at->second.category].hits;return at->second.image;}
 std::shared_ptr<const voxel::Image>put(KeyType key,std::shared_ptr<const voxel::Image>image,unsigned category=0){
  if(!image||image->incomplete)return image;size_t cost=bytes(*image)+sizeof(Entry)+sizeof(KeyType)+7*sizeof(void*);
  std::vector<std::shared_ptr<const voxel::Image>> retired;
  std::lock_guard<std::mutex>lock(mutex_);
  // Two render workers can miss and finish the same immutable material
  // concurrently. Return the existing canonical owner to both workers.
  if(auto existing=entries_.find(key);existing!=entries_.end())return existing->second.image;
  if(cost>budget_||bytes_>budget_){++rejected_;return image;}
  // A one-time insert cannot displace protected material while eligible
  // probationary entries remain. Admit new material into probation only.
  while(!entries_.empty()&&cost>budget_-bytes_)retire(retired,false);
  if(category>=MaterialClasses)category=0;
  auto inserted=entries_.emplace(std::move(key),Entry{std::move(image),cost,{},false,category}).first;
  try{probation_.push_back(&inserted->first);}catch(...){entries_.erase(inserted);throw;}
  inserted->second.recent=std::prev(probation_.end());bytes_+=cost;++insertions_;materials_[category].resident+=cost;++materials_[category].insertions;return inserted->second.image;
 }
 std::array<MaterialStats,MaterialClasses> materialStats(){std::lock_guard<std::mutex>lock(mutex_);return materials_;}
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
 struct Stats{size_t resident,entries;uint64_t hits,misses,insertions,evictions,evictedBytes,trimmed,trimmedBytes,rejected;size_t protectedBytes,protectedEntries;uint64_t promotions,demotions,protectedHits,probationHits;};
 Stats stats(){std::lock_guard<std::mutex>lock(mutex_);return {bytes_,entries_.size(),hits_,misses_,insertions_,evictions_,evictedBytes_,trimmed_,trimmedBytes_,rejected_,protectedBytes_,protected_.size(),promotions_,demotions_,protectedHits_,probationHits_};}
};
using Bank=BasicBank<Key>;
inline Bank&bank(){static Bank value;return value;}
inline std::atomic<bool> pressureActive{false};
inline size_t formationBudget(){return pressureActive.load(std::memory_order_relaxed)?rendermemory::PressuredFormationImages:rendermemory::FormationImages;}
}}

