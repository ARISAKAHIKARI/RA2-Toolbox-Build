#pragma once
#include <algorithm>
#include <cstdint>
#include <memory>
#include <limits>
#include <vector>
namespace external {namespace immutableatlas {
struct Source {std::shared_ptr<const void> owner;const void* data=nullptr;size_t bytes=0;bool generated=false;uint64_t signature=0;};
struct Resident {std::weak_ptr<const void> owner;const void* address=nullptr;uint32_t offset=0,words=0;uint64_t signature=0;};
struct Plan {
 std::vector<Resident> retained;std::vector<uint32_t> offsets;std::vector<size_t> dirty;std::vector<uint8_t> dirtyFlags;uint64_t bytes=0;
 void clear(){retained.clear();offsets.clear();dirty.clear();dirtyFlags.clear();bytes=0;}
 bool changed(size_t n)const{return n<dirtyFlags.size()&&dirtyFlags[n]!=0;}
};
inline bool identical(const Resident&r,const Source&s){return r.address==s.owner.get()&&!r.owner.owner_before(s.owner)&&!s.owner.owner_before(r.owner)&&r.words==(s.bytes+3)/4&&r.signature==s.signature;}
// Address indexes are accelerators only: control-block identity, word length
// and generation signature are always checked before reusing GPU storage.
// A packed open-addressed table replaces per-source unordered_multimap nodes.
// Hundreds of thousands of repeated terrain references no longer allocate
// hash nodes on each submission; all storage is private to the caller.
class FlatIndex {
 static constexpr size_t Empty=std::numeric_limits<size_t>::max();
 std::vector<size_t> slots_;
 static size_t hash(const void*address,size_t words,uint64_t signature){
  uint64_t value=uint64_t(reinterpret_cast<uintptr_t>(address))^
   (uint64_t(words)*0x9E3779B97F4A7C15ull)^signature;
  value^=value>>33;value*=0xff51afd7ed558ccdull;value^=value>>33;
  return size_t(value);
 }
 size_t locate(const Source&s,const std::vector<Resident>&entries)const{
  size_t i=hash(s.owner.get(),(s.bytes+3)/4,s.signature)&(slots_.size()-1);
  while(slots_[i]!=Empty&&!identical(entries[slots_[i]],s))i=(i+1)&(slots_.size()-1);
  return i;
 }
public:
 bool reset(size_t count){
  if(count>std::numeric_limits<size_t>::max()/4)return false;
  size_t n=8;while(n<count*2)n*=2;slots_.assign(n,Empty);return true;
 }
 size_t find(const Source&s,const std::vector<Resident>&entries)const{return slots_[locate(s,entries)];}
 void insert(const Source&s,const std::vector<Resident>&entries,size_t n){slots_[locate(s,entries)]=n;}
 void insertResident(const Resident&r,size_t n){
  size_t i=hash(r.address,r.words,r.signature)&(slots_.size()-1);
  while(slots_[i]!=Empty)i=(i+1)&(slots_.size()-1);slots_[i]=n;
 }
 static bool found(size_t n){return n!=Empty;}
};
struct Scratch {
 struct Gap{uint64_t offset,end;};
 FlatIndex activeIndex,retainedIndex;
 std::vector<Resident> active;
 std::vector<size_t> indices,original;
 std::vector<Gap> gaps;
 std::vector<uint8_t> present,dirty,seen;
 // Drop weak owners even on a rejected packet; retain only buffer capacity.
 void begin(){active.clear();indices.clear();original.clear();gaps.clear();}
};
inline bool buildWithScratch(const std::vector<Source>&input,const std::vector<Resident>&resident,Plan&out,uint64_t maximum,Scratch&scratch){
 out.clear();scratch.begin();struct Release {Scratch&scratch;~Release(){scratch.active.clear();}} release{scratch};
 auto&active=scratch.active;auto&indices=scratch.indices;auto&original=scratch.original;
 auto&activeIndex=scratch.activeIndex;if(!activeIndex.reset(input.size()))return false;
 uint64_t total=0;indices.reserve(input.size());
 for(size_t i=0;i<input.size();++i){const auto&s=input[i];if(!s.owner||(!s.data&&!s.generated)||!s.bytes||s.bytes>maximum)return false;
  size_t n=activeIndex.find(s,active);
  if(!FlatIndex::found(n)){
   n=active.size();Resident r{s.owner,s.owner.get(),0,uint32_t((s.bytes+3)/4),s.signature};
   active.push_back(r);original.push_back(i);activeIndex.insert(s,active,n);total+=r.words;
  }
  indices.push_back(n);
 }
 if(total>maximum/4)return false;
 for(const auto&r:resident)if(!r.owner.expired())out.retained.push_back(r);
 std::sort(out.retained.begin(),out.retained.end(),[](const Resident&a,const Resident&b){return a.offset<b.offset;});
 auto&retainedIndex=scratch.retainedIndex;if(!retainedIndex.reset(out.retained.size()))return false;
 auto&gaps=scratch.gaps;uint64_t cursor=0;
 for(size_t n=0;n<out.retained.size();++n){const auto&r=out.retained[n];if(r.offset<cursor||uint64_t(r.offset)+r.words>maximum/4)return false;
  if(cursor<r.offset)gaps.push_back({cursor,r.offset});cursor=uint64_t(r.offset)+r.words;
  retainedIndex.insertResident(r,n);
 }
 if(cursor<maximum/4)gaps.push_back({cursor,maximum/4});
 // Resolve ALL current bindings before allocating any new source. Sources
 // later in painter order are still live and may not be reclaimed as holes.
 auto&present=scratch.present;auto&dirty=scratch.dirty;present.assign(active.size(),0);dirty.assign(active.size(),0);bool repack=false,reclaimed=false;
 for(size_t n=0;n<active.size();++n){const auto&s=input[original[n]];const auto found=retainedIndex.find(s,out.retained);
  if(FlatIndex::found(found)){active[n].offset=out.retained[found].offset;present[n]=true;}
 }
 for(size_t n=0;n<active.size();++n){if(present[n])continue;
  auto gap=std::find_if(gaps.begin(),gaps.end(),[&](const Scratch::Gap&g){return g.end-g.offset>=active[n].words;});
  if(gap==gaps.end()&&!reclaimed){
   // Asset caches retain owners long after their last draw. A full atlas can
   // therefore hold thousands of unused, still-alive bindings. Reclaim those
   // before repacking; moving active bindings would re-upload/rasterize them
   // all for one small new sprite. Keep current offsets and first-fit order.
   out.retained.clear();for(size_t keep=0;keep<active.size();++keep)if(present[keep]||dirty[keep])out.retained.push_back(active[keep]);
   std::sort(out.retained.begin(),out.retained.end(),[](const Resident&a,const Resident&b){return a.offset<b.offset;});
   gaps.clear();cursor=0;for(const auto&r:out.retained){if(cursor<r.offset)gaps.push_back({cursor,r.offset});cursor=uint64_t(r.offset)+r.words;}
   if(cursor<maximum/4)gaps.push_back({cursor,maximum/4});reclaimed=true;
   gap=std::find_if(gaps.begin(),gaps.end(),[&](const Scratch::Gap&g){return g.end-g.offset>=active[n].words;});
  }
  if(gap==gaps.end()){repack=true;break;}active[n].offset=uint32_t(gap->offset);gap->offset+=active[n].words;
  if(gap->offset==gap->end)gaps.erase(gap);out.retained.push_back(active[n]);dirty[n]=true;
 }
 if(repack){out.retained=active;uint32_t offset=0;for(size_t n=0;n<active.size();++n){active[n].offset=out.retained[n].offset=offset;offset+=active[n].words;dirty[n]=true;}}
 out.offsets.reserve(input.size());out.dirtyFlags.assign(input.size(),0);auto&seen=scratch.seen;seen.assign(active.size(),0);
 for(size_t i=0;i<input.size();++i){const size_t n=indices[i];out.offsets.push_back(active[n].offset);if(dirty[n]&&!seen[n]){seen[n]=true;out.dirty.push_back(i);out.dirtyFlags[i]=1;if(!input[i].generated)out.bytes+=uint64_t(active[n].words)*4;}}
 return true;
}
inline bool build(const std::vector<Source>&input,const std::vector<Resident>&resident,Plan&out,uint64_t maximum){
 Scratch scratch;return buildWithScratch(input,resident,out,maximum,scratch);
}
}}

