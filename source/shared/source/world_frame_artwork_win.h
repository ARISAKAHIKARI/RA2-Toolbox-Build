#pragma once
#include "world_frame_artwork_capture.h"
#include <windows.h>
#include <cwchar>
#include <string>
#include <map>
#include <iterator>
#include <memory>
#include <vector>

namespace worldframe { namespace artwork {
// One directory per world, append-only metadata generations and independently
// mapped payload shards. Runtime is the only writer; replacement publishes
// a new metadata generation and only the changed shard. Pinned readers keep
// their own handles to previous immutable payloads.
constexpr uint32_t Capacity=64u*1024u*1024u,MaxEntries=131072,MaxReports=131072,Magic=0x41525438;
constexpr uint32_t ShardCapacity=uint32_t(MaxArt),ShardCount=16;
static_assert(ShardCapacity>=MaxArt&&uint64_t(ShardCapacity)*ShardCount<=0xffffffffu,"artwork shard offset encoding");
struct Entry {uint32_t address,bytes,offset,domain=0;uint32_t contentRevision=0,contentId=0;};
struct ReportEvent {Report report;uint32_t revision;};
struct Progress {
 uint32_t revision=0,pending=0,entries=0,bytes=0;
 std::array<uint32_t,KindCount> discovered{},ready{},failed{};
};
struct Directory {Key world;volatile LONG revision;uint32_t magic;volatile LONG reportCount,reportOverflow,progressSeq;Progress progress;ReportEvent reports[MaxReports];};
struct Header {
 Key world;uint32_t revision,magic,used,inventory,layout;
 volatile LONG count;
 uint32_t shardGeneration[ShardCount],shardUsed[ShardCount];
 Entry entries[MaxEntries];
};
inline std::wstring mappingName(const Key&k){
 wchar_t name[256];
 swprintf(name,256,L"Local\\RA2Toolbox.Art8.%08X.%08X.%08X.%08X.%08X.%08X.%08X.%08X.%08X.%08X.%08X.%08X",
  k.pid,k.owner,k.match,k.scenario,k.cells,k.house,k.cellCount,uint32_t(k.session),k.generationLow,k.generationHigh,k.connectionLow,k.connectionHigh);
 return name;
}
inline std::wstring dataName(const Key&k,uint32_t revision){return mappingName(k)+L"."+std::to_wstring(revision);}
inline std::wstring shardName(const Key&key,uint32_t generation,uint32_t shard){
 return dataName(key,generation)+L".s"+std::to_wstring(shard);
}
class ShardView {
 HANDLE handle_=nullptr;uint8_t*bytes_=nullptr;uint32_t generation_=0;
public:
 ShardView()=default;ShardView(const ShardView&)=delete;ShardView&operator=(const ShardView&)=delete;
 ~ShardView(){close();}
 void close(){if(bytes_)UnmapViewOfFile(bytes_);if(handle_)CloseHandle(handle_);bytes_=nullptr;handle_=nullptr;generation_=0;}
 void swap(ShardView&other){std::swap(handle_,other.handle_);std::swap(bytes_,other.bytes_);std::swap(generation_,other.generation_);}
 uint8_t* data()const{return bytes_;}
 bool matches(uint32_t generation)const{return bytes_&&generation&&generation_==generation;}
 bool open(const Key&key,uint32_t generation,uint32_t shard){
  if(matches(generation))return true;if(!generation||shard>=ShardCount)return false;
  ShardView next;next.handle_=OpenFileMappingW(FILE_MAP_READ,FALSE,shardName(key,generation,shard).c_str());if(!next.handle_)return false;
  next.bytes_=static_cast<uint8_t*>(MapViewOfFile(next.handle_,FILE_MAP_READ,0,0,ShardCapacity));if(!next.bytes_)return false;
  next.generation_=generation;swap(next);return true;
 }
 bool create(const Key&key,uint32_t generation,uint32_t shard){
  if(!generation||shard>=ShardCount)return false;
  ShardView next;next.handle_=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,ShardCapacity,shardName(key,generation,shard).c_str());
  if(!next.handle_||GetLastError()==ERROR_ALREADY_EXISTS)return false;
  next.bytes_=static_cast<uint8_t*>(MapViewOfFile(next.handle_,FILE_MAP_ALL_ACCESS,0,0,ShardCapacity));if(!next.bytes_)return false;
  next.generation_=generation;swap(next);return true;
 }
};
class Mapping {
protected:
 HANDLE directoryHandle_=nullptr,handle_=nullptr;Directory*directory_=nullptr;Header*head_=nullptr;Key key_{};
 std::map<uint32_t,Entry> index_;
 uint32_t seen_=0,reported_=0,revision_=0;
 std::array<ShardView,ShardCount> shards_;
 static uint32_t shardOf(const Entry&e){return e.offset/ShardCapacity;}
 static uint32_t shardOffset(const Entry&e){return e.offset%ShardCapacity;}
 bool validExtent(const Entry&e)const{
  const uint32_t shard=shardOf(e),offset=shardOffset(e);
  return head_&&shard<ShardCount&&range(e.address,e.bytes)&&e.bytes<=ShardCapacity-offset&&
   head_->shardGeneration[shard]&&head_->shardUsed[shard]<=ShardCapacity&&offset+e.bytes<=head_->shardUsed[shard];
 }
 const uint8_t* entryData(const Entry&e){
  if(!validExtent(e))return nullptr;
  const uint32_t shard=shardOf(e);
  if(!shards_[shard].open(key_,head_->shardGeneration[shard],shard))return nullptr;
  return shards_[shard].data()+shardOffset(e);
 }
 static uint64_t end(const Entry&e){return uint64_t(e.address)+e.bytes;}
 // Retain only maximal intervals. Their right endpoints are strictly
 // increasing, so an absent address is one logarithmic lookup, never
 // a backward scan through thousands of unrelated resource entries.
 void insertCoverage(const Entry&e){
  auto it=index_.lower_bound(e.address);
  if(it!=index_.begin()&&end(std::prev(it)->second)>=end(e))return;
  if(it!=index_.end()&&it->first==e.address&&end(it->second)>=end(e))return;
  while(it!=index_.end()&&end(it->second)<=end(e))it=index_.erase(it);
  index_.emplace_hint(it,e.address,e);
 }
 void sync(){
  if(!head_)return;const LONG n=head_->count;MemoryBarrier();
  if(n<0||uint32_t(n)>MaxEntries)return;
  for(;seen_<uint32_t(n);++seen_){
   const Entry e=head_->entries[seen_];
   if(!validExtent(e))continue;
   // Pin every shard represented by the published prefix, including one
   // not yet requested by this reader. Missing mappings fail closed.
   const uint32_t shard=shardOf(e);shards_[shard].open(key_,head_->shardGeneration[shard],shard);
   insertCoverage(e);
  }
 }
 const Entry* covering(uint32_t p,size_t n)const{
  auto it=index_.upper_bound(p);
  if(it==index_.begin())return nullptr;
  const auto&e=std::prev(it)->second;return uint64_t(p)+n<=end(e)?&e:nullptr;
 }
 void closeData(){
  for(auto&shard:shards_)shard.close();
  if(head_)UnmapViewOfFile(head_);if(handle_)CloseHandle(handle_);
  head_=nullptr;handle_=nullptr;seen_=revision_=0;index_.clear();
 }
 bool openData(uint32_t revision,DWORD access){
  if(head_&&revision_==revision)return true;
  if(!revision)return false;
  const auto name=dataName(key_,revision);
  HANDLE handle=OpenFileMappingW(access,FALSE,name.c_str());if(!handle)return false;
  auto*head=static_cast<Header*>(MapViewOfFile(handle,access,0,0,sizeof(Header)));
  if(!head||head->magic!=Magic||head->revision!=revision||!head->inventory||!head->layout||!head->world.sameWorld(key_)){
   if(head)UnmapViewOfFile(head);CloseHandle(handle);return false;
  }
  const LONG count=head->count;MemoryBarrier();
  if(count<0||uint32_t(count)>MaxEntries){UnmapViewOfFile(head);CloseHandle(handle);return false;}
  // A local repair keeps the append-only metadata identity and existing
  // offsets. No need to rebuild the interval index or reopen stable shards.
  const bool sameInventory=head_&&head_->inventory==head->inventory&&head_->layout==head->layout&&seen_<=uint32_t(count);
  if(!sameInventory){index_.clear();seen_=0;}
  for(uint32_t i=0;i<ShardCount;++i)
   if(!shards_[i].matches(head->shardGeneration[i]))shards_[i].close();
  if(head_)UnmapViewOfFile(head_);if(handle_)CloseHandle(handle_);
  handle_=handle;head_=head;revision_=revision;
  // Pin all advertised payload mappings at the scope boundary. A failure
  // cannot authorize stale bytes: entryData checks each exact shard ID.
  for(uint32_t i=0;i<ShardCount;++i)if(head_->shardGeneration[i])
   shards_[i].open(key_,head_->shardGeneration[i],i);
  sync();return true;
 }
 uint32_t advertised()const{
  if(!directory_)return 0;const auto value=uint32_t(directory_->revision);MemoryBarrier();return value;
 }
public:
 Mapping()=default;Mapping(const Mapping&)=delete;Mapping&operator=(const Mapping&)=delete;
 ~Mapping(){close();}
 void close(){
  closeData();if(directory_)UnmapViewOfFile(directory_);if(directoryHandle_)CloseHandle(directoryHandle_);
  directory_=nullptr;directoryHandle_=nullptr;key_={};reported_=0;
 }
 uint32_t revision()const{return revision_;}
};
class Reader:public Mapping {
 Key tried_{};uint32_t retryAt_=0;
 // Direct-mapped negative coverage cache. Only exact requests in the same
 // published content revision/count are reusable; collisions are misses.
 // A new extent or world immediately makes old negative evidence unusable.
 struct Missing {uint64_t stamp=0;uint32_t address=0,bytes=0;bool string=false;};
 std::array<Missing,4096> missing_{};
 Missing& missSlot(uint32_t p,size_t n,bool string){
  const uint32_t h=(p*2654435761u)^(uint32_t(n)*2246822519u)^(string?3266489917u:0u);
  return missing_[(h^(h>>16))&(missing_.size()-1)];
 }
 bool missing(uint32_t p,size_t n,bool string,uint64_t stamp){
  const auto&e=missSlot(p,n,string);return stamp&&e.stamp==stamp&&e.address==p&&e.bytes==n&&e.string==string;
 }
 void rememberMissing(uint32_t p,size_t n,bool string,uint64_t stamp){
  if(stamp&&stamp==contentStamp())missSlot(p,n,string)={stamp,p,uint32_t(n),string};
 }
public:
 void close(){Mapping::close();missing_={};}
 // Pin once at a scope boundary. readPinned never changes generations.
 bool pin(const Key&key){
  if(!key.pid||!key.match)return false;
  if(!directory_||!key_.sameWorld(key)){
   const auto now=GetTickCount();if(tried_.sameWorld(key)&&int32_t(now-retryAt_)<0)return false;
   tried_=key;retryAt_=now+50;close();
   directoryHandle_=OpenFileMappingW(FILE_MAP_READ,FALSE,mappingName(key).c_str());
   if(!directoryHandle_)return false;
   directory_=static_cast<Directory*>(MapViewOfFile(directoryHandle_,FILE_MAP_READ,0,0,sizeof(Directory)));
   if(!directory_||directory_->magic!=Magic||!directory_->world.sameWorld(key)){close();return false;}
   key_=key;
  }
  const uint32_t current=advertised();
  if(!openData(current,FILE_MAP_READ)){closeData();return false;}
  return true;
 }
 // A leaf-only repair changes the content revision, not archive/INI inventory.
 uint32_t inventoryRevision()const{return head_?head_->inventory:0;}
 // Exact extent identity survives relocation/compaction, but changes on
 // any content replacement or new admission. Never identifies a missing range.
 uint64_t extentVersion(const Key&key,uint32_t address,size_t bytes,uint32_t*start=nullptr,uint32_t*length=nullptr){
  if(!head_||!key_.sameWorld(key)||!range(address,bytes))return 0;
  sync();const auto*e=covering(address,bytes);
  if(!e||!entryData(*e))return 0;
  if(start)*start=e->address;if(length)*length=e->bytes;
  return (uint64_t(e->contentRevision)<<32)|e->contentId;
 }
 uint64_t contentStamp()const{if(!head_)return 0;const auto count=uint32_t(head_->count);MemoryBarrier();return (uint64_t(revision_)<<32)|count;}
 bool coversPinned(const Key&key,uint32_t p,size_t n){
  if(!head_||!key_.sameWorld(key)||!range(p,n))return false;
  const auto stamp=contentStamp();if(seen_!=uint32_t(stamp))sync();
  if(missing(p,n,false,stamp))return false;
  if(const auto*e=covering(p,n))return entryData(*e)!=nullptr;
  sync();if(const auto*e=covering(p,n))return entryData(*e)!=nullptr;
  rememberMissing(p,n,false,stamp);return false;
 }
 bool readPinned(const Key&key,uint32_t p,void*out,size_t n){
  if(!head_||!key_.sameWorld(key)||!out||!range(p,n))return false;
  const auto stamp=contentStamp();if(seen_!=uint32_t(stamp))sync();
  if(missing(p,n,false,stamp))return false;
  const auto*e=covering(p,n);if(!e){sync();e=covering(p,n);if(!e){rememberMissing(p,n,false,stamp);return false;}}
  const auto*bytes=entryData(*e);if(!bytes)return false;
  std::memcpy(out,bytes+(p-e->address),n);return true;
 }
 // Strings are published through their terminator, not as padded 64-byte
 // buffers. Never interpret bytes after the published extent.
 bool stringPinned(const Key&key,uint32_t p,size_t limit,std::string&out){
  out.clear();if(!head_||!key_.sameWorld(key)||!limit||limit>8192||!range(p,1))return false;
  bool mappingUnavailable=false;
  auto lookup=[&](){
   const auto*e=covering(p,1);if(!e)return false;
   const size_t count=std::min(limit,size_t(end(*e)-p));
   const auto*bytes=entryData(*e);if(!bytes){mappingUnavailable=true;return false;}
   const auto*first=reinterpret_cast<const char*>(bytes+(p-e->address));
   const auto*last=static_cast<const char*>(std::memchr(first,0,count));
   if(!last)return false;out.assign(first,size_t(last-first));return true;
  };
  const auto stamp=contentStamp();if(seen_!=uint32_t(stamp))sync();
  if(missing(p,limit,true,stamp))return false;
  if(lookup())return true;
  // A previously published prefix is not proof of a complete string.
  // Check newly appended extents in this generation, without re-pinning.
  const auto prior=seen_;sync();if(seen_!=prior&&lookup())return true;
  if(!mappingUnavailable)rememberMissing(p,limit,true,stamp);return false;
 }
 bool read(const Key&key,uint32_t p,void*out,size_t n){return pin(key)&&readPinned(key,p,out,n);}
 template<class Log>void drainReports(const Key&key,Log log){
  pin(key);if(!directory_||!key_.sameWorld(key))return;
  const LONG n=directory_->reportCount;MemoryBarrier();
  if(n<0||uint32_t(n)>MaxReports)return;
  for(;reported_<uint32_t(n);++reported_){const auto&e=directory_->reports[reported_];log(e.report,e.revision);}
 }
 uint32_t reportOverflow()const{return directory_?uint32_t(directory_->reportOverflow):0;}
 bool progress(Progress&out)const{if(!directory_)return false;const LONG before=directory_->progressSeq;if(before&1)return false;MemoryBarrier();out=directory_->progress;MemoryBarrier();return before==directory_->progressSeq&&out.revision==advertised();}
};
class Writer:public Mapping {
 uint32_t validationIndex_=0,validationOffset_=0,completedAudits_=0,lastAuditAt_=0;
 bool auditCooling_=false;
 // In-place modifications have no reliable loader event on all supported
 // engines. Keep a complete audit, but do not start another unchanged
 // inventory sweep on every scene tick. Match the existing metadata poll.
 static constexpr uint32_t AuditIdleMs=5000;
 // Verification-only page reads, private to this worker and this pass.
 // The bank still stores exactly the admitted resource extents, never
 // neighbouring heap bytes. A failed page read falls back to the original
 // exact extent, so unrelated inaccessible bytes cannot invalidate art.
 struct VerifyPage {uint32_t address=0;bool valid=false;std::array<uint8_t,4096> bytes;};
 using VerifyPages=std::array<VerifyPage,32>;
 std::unique_ptr<VerifyPages> validationPages_;
 // Reuse verification and duplicate-sibling scratch rather than touching
 // large stack/new allocations on every pass.
 std::unique_ptr<std::array<uint8_t,64*1024>> validationBytes_;
 std::vector<uint8_t> siblingCheck_;
 CaptureScratch repairScratch_;
 // Only explicitly marked independent payloads qualify for local repair.
 // The parent capture must still prove all other dependencies unchanged.
 Root activeRoot_{KindCount,0,0};
 // Sticky alias evidence prevents a domain withdrawal from breaking a
 // consumer of a shared or overlapping extent. Reset only on a new bank.
 uint32_t sharedDomains_=0;
 void markShared(uint32_t a,uint32_t b){if(a!=b)sharedDomains_|=(1u<<a)|(1u<<b);}
 void observeDomain(const Entry&e){
  auto it=index_.lower_bound(e.address);
  if(it!=index_.begin()){const auto&prior=std::prev(it)->second;if(end(prior)>e.address)markShared(prior.domain,e.domain);}
  for(;it!=index_.end()&&uint64_t(it->first)<end(e);++it)markShared(it->second.domain,e.domain);
 }
 std::map<uint32_t,Root> leafOwners_; // immutable data offset -> capture root
 static bool sameRoot(const Root&a,const Root&b){return !(a<b)&&!(b<a);}
 struct Patch {Entry entry;std::vector<uint8_t> bytes;};
 std::vector<Patch> siblings_;
 std::vector<std::pair<uint32_t,uint32_t>> occupied_;
 bool independent(const Entry&e)const{
  const auto selected=index_.find(e.address);
  if(selected==index_.end()||selected->second.offset!=e.offset||selected->second.bytes!=e.bytes)return false;
  if(selected!=index_.begin()&&end(std::prev(selected)->second)>e.address)return false;
  const auto after=std::next(selected);
  return after==index_.end()||uint64_t(after->first)>=end(e);
 }
 struct Replacement {
  Writer& owner;Entry expected{};std::vector<uint8_t>& bytes;
  bool found=false,resizeAllowed=false;
  Root root{KindCount,0,0};
  template<class Read>bool capture(Read read,uint32_t p,size_t n){
   if(!range(p,n)||n>MaxArt)return false;
   const auto*e=owner.covering(p,n);if(!e)return false;
   const auto*prior=owner.entryData(*e);if(!prior)return false;
   std::array<uint8_t,4096> scratch;
   for(size_t off=0;off<n;){const size_t len=std::min(scratch.size(),n-off);
    if(!read(p+uint32_t(off),scratch.data(),len)||std::memcmp(scratch.data(),prior+(p-e->address)+off,len))return false;
    off+=len;
   }
   return true;
  }
  template<class Read>bool captureLeaf(Read read,uint32_t p,size_t n){
   if(p!=expected.address){
    const auto*e=owner.covering(p,n);
    if(!e||e->address!=p||e->bytes!=n||!owner.independent(*e))return capture(read,p,n);
    const auto it=owner.leafOwners_.find(e->offset);
    if(it==owner.leafOwners_.end()||!Writer::sameRoot(it->second,root))return capture(read,p,n);
    // Only payloads with the same verified root can join the transaction.
    // Repeated references must agree; unrelated/shared leaves stay proofs.
    for(const auto&patch:owner.siblings_)if(patch.entry.offset==e->offset){
     auto&check=owner.siblingCheck_;check.resize(n);return read(p,check.data(),n)&&check==patch.bytes;
    }
    Patch patch{*e,{}};patch.bytes.resize(n);
    if(!read(p,patch.bytes.data(),n))return false;
    const auto*prior=owner.entryData(*e);if(!prior)return false;
    if(std::memcmp(prior,patch.bytes.data(),n))owner.siblings_.push_back(std::move(patch));
    return true;
   }
   if(found||(!resizeAllowed&&n!=expected.bytes)||!range(p,n)||n>MaxArt)return false;
   bytes.resize(n);found=read(p,bytes.data(),n);return found;
  }
 };
 std::vector<uint8_t> replacement_;

 bool createGeneration(const Entry*repair=nullptr,bool metadataChanged=false){
  const uint32_t prior=advertised();
  for(uint32_t step=1;step<=8;++step){
   const uint32_t next=prior+step;if(!next)continue;
   HANDLE handle=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,DWORD(sizeof(Header)),dataName(key_,next).c_str());
   if(!handle)return false;
   if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(handle);continue;}
   auto*head=static_cast<Header*>(MapViewOfFile(handle,FILE_MAP_ALL_ACCESS,0,0,sizeof(Header)));
   if(!head){CloseHandle(handle);return false;}
   head->world=key_;head->revision=next;head->used=0;head->count=0;head->inventory=repair&&!metadataChanged?head_->inventory:next;head->layout=repair?head_->layout:next;
   std::memset(head->shardGeneration,0,sizeof head->shardGeneration);
   std::memset(head->shardUsed,0,sizeof head->shardUsed);
   std::array<ShardView,ShardCount> replacements;std::array<bool,ShardCount> changed{};
   uint32_t repairedShard=0;Entry updated{};
   if(repair){
    if(!validExtent(*repair)||replacement_.empty()||replacement_.size()>MaxArt){
     UnmapViewOfFile(head);CloseHandle(handle);return false;
    }
    updated=*repair;updated.bytes=uint32_t(replacement_.size());updated.contentRevision=next;updated.contentId=validationIndex_+1;
    const uint32_t oldShard=shardOf(*repair),oldLocal=shardOffset(*repair);
    repairedShard=oldShard;uint32_t local=oldLocal;
    // Reuse holes only inside a fresh copy-on-write shard. Appending into
    // holes of the live mapping could overwrite a pinned older generation.
    // Include historical entries in occupancy, even if hidden by coverage.
    if(updated.bytes>repair->bytes){
     bool fitted=false;
     for(uint32_t attempt=0;attempt<ShardCount;++attempt){
      const uint32_t shard=(oldShard+attempt)%ShardCount;
      occupied_.clear();
      for(uint32_t i=0;i<seen_;++i){
       const auto&e=head_->entries[i];
       if(i==validationIndex_||shardOf(e)!=shard)continue;
       occupied_.emplace_back(shardOffset(e),shardOffset(e)+e.bytes);
      }
      std::sort(occupied_.begin(),occupied_.end());
      uint32_t at=0;
      for(const auto&span:occupied_){
       if(span.first>=at&&span.first-at>=updated.bytes)break;
       at=std::max(at,span.second);
      }
      if(at>ShardCapacity||updated.bytes>ShardCapacity-at)continue;
      const uint32_t high=std::max(head_->shardUsed[shard],at+updated.bytes);
      if(high-head_->shardUsed[shard]>Capacity-head_->used)continue;
      repairedShard=shard;local=at;fitted=true;break;
     }
     if(!fitted){UnmapViewOfFile(head);CloseHandle(handle);return false;}
    }
    uint32_t newHigh=local+updated.bytes;
    for(uint32_t i=0;i<seen_;++i){
     const auto&e=head_->entries[i];
     if(i!=validationIndex_&&shardOf(e)==repairedShard)newHigh=std::max(newHigh,shardOffset(e)+e.bytes);
    }
    const uint64_t newUsed=uint64_t(head_->used)-head_->shardUsed[repairedShard]+newHigh;
    if(newUsed>Capacity||
       (head_->shardGeneration[repairedShard]&&!shards_[repairedShard].matches(head_->shardGeneration[repairedShard]))||
       !replacements[repairedShard].create(key_,next,repairedShard)){
     UnmapViewOfFile(head);CloseHandle(handle);return false;
    }
    updated.offset=repairedShard*ShardCapacity+local;
    // Only the affected shard's committed prefix is copied. Old payload
    // bytes are never changed, and resized extents get a new layout ID.
    head->used=uint32_t(newUsed);head->count=LONG(seen_);
    std::memcpy(head->entries,head_->entries,size_t(seen_)*sizeof(Entry));
    std::memcpy(head->shardGeneration,head_->shardGeneration,sizeof head->shardGeneration);
    std::memcpy(head->shardUsed,head_->shardUsed,sizeof head->shardUsed);
    changed[repairedShard]=true;
    if(head->shardUsed[repairedShard])std::memcpy(replacements[repairedShard].data(),shards_[repairedShard].data(),head->shardUsed[repairedShard]);
    std::memcpy(replacements[repairedShard].data()+local,replacement_.data(),updated.bytes);
    head->shardUsed[repairedShard]=newHigh;
    head->shardGeneration[repairedShard]=next;
    for(const auto&patch:siblings_){
     const uint32_t shard=shardOf(patch.entry);
     if(!validExtent(patch.entry)||patch.bytes.size()!=patch.entry.bytes){
      UnmapViewOfFile(head);CloseHandle(handle);return false;
     }
     if(!changed[shard]){
      if(!shards_[shard].matches(head_->shardGeneration[shard])||!replacements[shard].create(key_,next,shard)){
       UnmapViewOfFile(head);CloseHandle(handle);return false;
      }
      std::memcpy(replacements[shard].data(),shards_[shard].data(),head_->shardUsed[shard]);
      changed[shard]=true;head->shardGeneration[shard]=next;
     }
     std::memcpy(replacements[shard].data()+shardOffset(patch.entry),patch.bytes.data(),patch.entry.bytes);
    }
    head->entries[validationIndex_]=updated;
    for(const auto&patch:siblings_)for(uint32_t i=0;i<seen_;++i)if(head->entries[i].offset==patch.entry.offset){
     head->entries[i].contentRevision=next;head->entries[i].contentId=i+1;break;
    }
    // Reader index entries cache versions as well as address coverage.
    head->layout=next;
   }
   MemoryBarrier();head->magic=Magic;MemoryBarrier();
   if(repair){
    UnmapViewOfFile(head_);CloseHandle(handle_);
    for(uint32_t i=0;i<ShardCount;++i)if(changed[i])shards_[i].swap(replacements[i]);
    if(updated.bytes!=repair->bytes||updated.offset!=repair->offset){
     const auto root=leafOwners_.find(repair->offset);
     if(root!=leafOwners_.end()){const Root saved=root->second;leafOwners_.erase(root);leafOwners_.emplace(updated.offset,saved);}
    }
    index_.erase(repair->address);insertCoverage(updated);
    for(const auto&patch:siblings_){const auto it=index_.find(patch.entry.address);if(it!=index_.end()){
     for(uint32_t i=0;i<seen_;++i)if(head->entries[i].offset==patch.entry.offset){it->second=head->entries[i];break;}
    }}
    ++validationIndex_;validationOffset_=0;
   }else{
    closeData();leafOwners_.clear();activeRoot_={KindCount,0,0};sharedDomains_=0;
    validationIndex_=validationOffset_=0;completedAudits_=lastAuditAt_=0;auditCooling_=false;compactTriedRevision_=compactTriedCount_=0;
   }
   head_=head;handle_=handle;revision_=next;
   InterlockedExchange(&directory_->revision,LONG(next));return true;
  }return false;
 }
 // Compact one payload shard and discard only superseded metadata entries.
 // No game reads, no pending job reset, no overwrite of published bytes.
 // All still-selectable extents (including partially overlapping ones)
 // retain their exact content and provenance.
 uint32_t compactTriedRevision_=0,compactTriedCount_=0;
 bool selected(const Entry&e)const{
  const auto it=index_.find(e.address);
  return it!=index_.end()&&it->second.offset==e.offset&&it->second.bytes==e.bytes;
 }
public:
 bool compact(){
  if(!head_||!directory_||(!seen_&&!head_->used))return false;
  if(compactTriedRevision_==revision_&&compactTriedCount_==seen_)return false;
  compactTriedRevision_=revision_;compactTriedCount_=seen_;
  std::array<uint32_t,ShardCount> liveBytes{};uint32_t liveCount=0;
  for(uint32_t i=0;i<seen_;++i){
   const auto&e=head_->entries[i];if(!selected(e))continue;
   if(!validExtent(e))return false;
   liveBytes[shardOf(e)]+=e.bytes;++liveCount;
  }
  uint32_t target=ShardCount,waste=0;
  for(uint32_t i=0;i<ShardCount;++i){
   if(liveBytes[i]>head_->shardUsed[i])return false;
   const uint32_t gap=head_->shardUsed[i]-liveBytes[i];
   if(gap>waste){waste=gap;target=i;}
  }
  if(!waste&&liveCount==seen_)return false;
  const uint32_t prior=advertised();
  for(uint32_t step=1;step<=8;++step){
   const uint32_t next=prior+step;if(!next)continue;
   HANDLE handle=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,DWORD(sizeof(Header)),dataName(key_,next).c_str());
   if(!handle)return false;
   if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(handle);continue;}
   auto*head=static_cast<Header*>(MapViewOfFile(handle,FILE_MAP_ALL_ACCESS,0,0,sizeof(Header)));
   if(!head){CloseHandle(handle);return false;}
   ShardView packed;
   if(target<ShardCount&&liveBytes[target]&&
      (!shards_[target].matches(head_->shardGeneration[target])||!packed.create(key_,next,target))){
    UnmapViewOfFile(head);CloseHandle(handle);return false;
   }
   head->world=key_;head->revision=next;head->inventory=head_->inventory;head->layout=next;
   head->used=head_->used-waste;
   std::memcpy(head->shardGeneration,head_->shardGeneration,sizeof head->shardGeneration);
   std::memcpy(head->shardUsed,head_->shardUsed,sizeof head->shardUsed);
   uint32_t count=0,offset=0;
   std::map<uint32_t,Root> owners;
   for(uint32_t i=0;i<seen_;++i){
    auto e=head_->entries[i];if(!selected(e))continue;
    const auto owner=leafOwners_.find(e.offset);
    if(shardOf(e)==target){
     std::memcpy(packed.data()+offset,shards_[target].data()+shardOffset(e),e.bytes);
     e.offset=target*ShardCapacity+offset;offset+=e.bytes;
    }
    if(owner!=leafOwners_.end())owners.emplace(e.offset,owner->second);
    head->entries[count++]=e;
   }
   if(target<ShardCount){head->shardGeneration[target]=offset?next:0;head->shardUsed[target]=offset;}
   head->count=LONG(count);MemoryBarrier();head->magic=Magic;MemoryBarrier();
   UnmapViewOfFile(head_);CloseHandle(handle_);
   if(target<ShardCount)shards_[target].swap(packed);
   head_=head;handle_=handle;revision_=next;seen_=count;leafOwners_.swap(owners);
   index_.clear();for(uint32_t i=0;i<seen_;++i)insertCoverage(head_->entries[i]);
   validationIndex_=validationOffset_=0;
   InterlockedExchange(&directory_->revision,LONG(next));
   return true;
  }
  return false;
 }
 bool bind(const Key&key){
  if(head_&&key_.sameWorld(key))return true;
  close();key_=key;
  directoryHandle_=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Directory),mappingName(key).c_str());
  if(!directoryHandle_)return false;const bool existing=GetLastError()==ERROR_ALREADY_EXISTS;
  directory_=static_cast<Directory*>(MapViewOfFile(directoryHandle_,FILE_MAP_ALL_ACCESS,0,0,sizeof(Directory)));
  if(!directory_){close();return false;}
  if(!existing){directory_->world=key;directory_->revision=0;directory_->reportCount=0;directory_->reportOverflow=0;directory_->progressSeq=0;directory_->progress={};MemoryBarrier();directory_->magic=Magic;}
  if(directory_->magic!=Magic||!directory_->world.sameWorld(key)){close();return false;}
  // A restarted producer must not inherit pointer identities without proof.
  return createGeneration();
 }
 bool rotate(){return directory_&&createGeneration();}
 void setCaptureRoot(Root r){activeRoot_=r;}
 template<class Read>bool repairLeaf(Read read){
  if(!head_||!directory_||validationIndex_>=seen_)return false;
  const auto e=head_->entries[validationIndex_];
  const auto owner=leafOwners_.find(e.offset);
  if(owner==leafOwners_.end())return false;
  const auto selected=index_.find(e.address);
  if(selected==index_.end()||selected->second.offset!=e.offset||selected->second.bytes!=e.bytes)return false;
  // Overlapping independently addressable extents must not be left stale.
  if(selected!=index_.begin()&&end(std::prev(selected)->second)>e.address)return false;
  const auto after=std::next(selected);
  if(after!=index_.end()&&uint64_t(after->first)<end(e))return false;
  const Root root=owner->second;
  siblings_.clear();
  Replacement candidate{*this,e,replacement_,false,root.kind==Shape||root.kind==IniEntries||root.kind==WideName,root};bool complete=false;
  switch(root.kind){
   case Shape:complete=captureShape(read,candidate,root.address,&repairScratch_);break;
   case WideName:complete=captureName(read,candidate,root.address,root.second?root.second:8192,2,true);break;
   case Tile:complete=captureTile(read,candidate,root.address,root.second);break;
   case Voxel:complete=captureVoxel(read,candidate,root.address,root.second);break;
   case Raw:
    complete=root.address==e.address&&root.second==e.bytes&&metadata(read,candidate,root,[](Root){},&repairScratch_);break;
   case VoxelRaw:case ArchiveNode:complete=metadata(read,candidate,root,[](Root){},&repairScratch_);break;
   case IniEntries:
    // Value changes are local only if the parent index and every other
    // key/value reference in the batch are still exactly the same.
    complete=root.second&&root.second<=16&&candidate.capture(read,root.address,size_t(root.second)*8)&&
     metadata(read,candidate,root,[](Root){},&repairScratch_);break;
   default:return false;
  }
  if(!complete||!candidate.found)return false;
  if(replacement_.size()!=e.bytes){
   // Shrink/growth could expose superseded historical extents. Prove there
   // is no overlap with ANY other published entry before changing layout.
   const uint64_t right=uint64_t(e.address)+std::max<size_t>(e.bytes,replacement_.size());
   for(uint32_t i=0;i<seen_;++i)if(i!=validationIndex_){const auto&other=head_->entries[i];if(other.address<right&&end(other)>e.address)return false;}
  }
  const auto*prior=entryData(e);if(!prior)return false;
  if(siblings_.empty()&&replacement_.size()==e.bytes&&!std::memcmp(replacement_.data(),prior,e.bytes)){
   ++validationIndex_;validationOffset_=0;return true;
  }
  if(!createGeneration(&e,root.kind==IniEntries||root.kind==WideName||root.kind==ArchiveNode))return false;
  report({root,Result::Repaired,uint32_t(1+siblings_.size()),e.address,e.bytes});siblings_.clear();return true;
 }
 // A standalone file/string that can no longer be captured must not
 // invalidate unrelated resources. Remove its exact coverage atomically;
 // the producer can subsequently rediscover or retry this root.
 bool invalidateStandalone(Root&retry){
  if(!head_||!directory_||validationIndex_>=seen_)return false;
  const Entry e=head_->entries[validationIndex_];
  const auto owner=leafOwners_.find(e.offset);
  if(owner==leafOwners_.end()||(owner->second.kind!=Shape&&owner->second.kind!=WideName&&owner->second.kind!=Raw)||
     owner->second.address!=e.address||(owner->second.kind==Raw&&owner->second.second!=e.bytes)||!independent(e))return false;
  // Do not resurrect a superseded interval through the deletion.
  for(uint32_t i=0;i<seen_;++i)if(i!=validationIndex_){
   const auto&other=head_->entries[i];if(other.address<end(e)&&end(other)>e.address)return false;
  }
  const Root root=owner->second;
  const uint32_t prior=advertised();
  for(uint32_t step=1;step<=8;++step){
   const uint32_t next=prior+step;if(!next)continue;
   HANDLE handle=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,DWORD(sizeof(Header)),dataName(key_,next).c_str());
   if(!handle)return false;
   if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(handle);continue;}
   auto*head=static_cast<Header*>(MapViewOfFile(handle,FILE_MAP_ALL_ACCESS,0,0,sizeof(Header)));
   if(!head){CloseHandle(handle);return false;}
   head->world=key_;head->revision=next;head->inventory=root.kind==WideName?next:head_->inventory;head->layout=next;
   head->used=head_->used;head->count=LONG(seen_-1);
   std::memcpy(head->shardGeneration,head_->shardGeneration,sizeof head->shardGeneration);
   std::memcpy(head->shardUsed,head_->shardUsed,sizeof head->shardUsed);
   if(validationIndex_)std::memcpy(head->entries,head_->entries,size_t(validationIndex_)*sizeof(Entry));
   if(validationIndex_+1<seen_)std::memcpy(head->entries+validationIndex_,head_->entries+validationIndex_+1,size_t(seen_-validationIndex_-1)*sizeof(Entry));
   MemoryBarrier();head->magic=Magic;MemoryBarrier();
   UnmapViewOfFile(head_);CloseHandle(handle_);
   head_=head;handle_=handle;revision_=next;--seen_;
   index_.erase(e.address);leafOwners_.erase(e.offset);validationOffset_=0;
   InterlockedExchange(&directory_->revision,LONG(next));
   retry=root;report({root,Result::LocalInvalidated,1,e.address,e.bytes});return true;
  }
  return false;
 }
 // Withdraw the complete INI family, including old hidden extents, when
 // the tree structure changes. Preserve every unrelated shard and byte.
 // Cross-domain aliases are deliberately rejected, rather than guessed.
 bool invalidateDomain(uint32_t&domain){
  domain=0;
  if(!head_||!directory_||validationIndex_>=seen_)return false;
  const Entry failed=head_->entries[validationIndex_];
  const uint32_t target=failed.domain;
  if(!target||target>StringsDomain||(sharedDomains_&(1u<<target)))return false;
  const uint32_t prior=advertised();
  for(uint32_t step=1;step<=8;++step){
   const uint32_t next=prior+step;if(!next)continue;
   HANDLE handle=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,DWORD(sizeof(Header)),dataName(key_,next).c_str());
   if(!handle)return false;
   if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(handle);continue;}
   auto*head=static_cast<Header*>(MapViewOfFile(handle,FILE_MAP_ALL_ACCESS,0,0,sizeof(Header)));
   if(!head){CloseHandle(handle);return false;}
   head->world=key_;head->revision=next;head->inventory=next;head->layout=next;
   head->used=head_->used;
   std::memcpy(head->shardGeneration,head_->shardGeneration,sizeof head->shardGeneration);
   std::memcpy(head->shardUsed,head_->shardUsed,sizeof head->shardUsed);
   uint32_t count=0;
   for(uint32_t i=0;i<seen_;++i){
    const auto&e=head_->entries[i];
    if(e.domain==target)leafOwners_.erase(e.offset);
    else head->entries[count++]=e;
   }
   head->count=LONG(count);MemoryBarrier();head->magic=Magic;MemoryBarrier();
   UnmapViewOfFile(head_);CloseHandle(handle_);
   head_=head;handle_=handle;revision_=next;seen_=count;
   index_.clear();for(uint32_t i=0;i<seen_;++i)insertCoverage(head_->entries[i]);
   validationIndex_=validationOffset_=0;auditCooling_=false;
   InterlockedExchange(&directory_->revision,LONG(next));
   domain=target;
   const Kind kind=target==IniDomain?IniRoot:target==ArchiveDomain?ArchiveNode:Strings;
   const Result result=target==IniDomain?Result::IniDomainInvalidated:target==ArchiveDomain?Result::ArchiveDomainInvalidated:Result::StringsDomainInvalidated;
   report({{kind,failed.address,0},result,1,failed.address,failed.bytes});return true;
  }
  return false;
 }
 bool invalidateIni(){if(!head_||validationIndex_>=seen_||head_->entries[validationIndex_].domain!=IniDomain)return false;uint32_t domain=0;return invalidateDomain(domain);}
 void reportValidationRetirement(){
  if(!head_||validationIndex_>=seen_)return;
  const auto e=head_->entries[validationIndex_];
  const auto owner=leafOwners_.find(e.offset);
  const Root source=owner!=leafOwners_.end()?owner->second:Root{e.domain==IniDomain?IniRoot:e.domain==ArchiveDomain?ArchiveNode:e.domain==StringsDomain?Strings:KindCount,e.address,e.bytes};
  report({source,Result::ValidationRetired,1,e.address+validationOffset_,e.bytes-validationOffset_});
 }
 template<class Read>bool captureImpl(Read read,uint32_t p,size_t n,bool leaf){
  if(!head_||!range(p,n)||n>MaxArt)return false;
  const uint32_t domain=rootDomain(activeRoot_.kind);
  if(const auto*existing=covering(p,n)){
   markShared(existing->domain,domain);
   const auto owner=leafOwners_.find(existing->offset);
   if(owner!=leafOwners_.end()&&(!leaf||!sameRoot(owner->second,activeRoot_)))leafOwners_.erase(owner);
   return true;
  }
  if(seen_>=MaxEntries||head_->used>Capacity||n>Capacity-head_->used){
   if(!compact()||seen_>=MaxEntries||head_->used>Capacity||n>Capacity-head_->used)return false;
  }
  // First-fit packing never allocates storage for unrelated addresses.
  // Capacity is still the same 64 MiB of actual published bytes; shard
  // mappings are created lazily, with room for fragmentation.
  uint32_t shard=0;for(;shard<ShardCount;++shard)if(n<=ShardCapacity-head_->shardUsed[shard])break;
  if(shard==ShardCount){
   if(!compact())return false;
   for(shard=0;shard<ShardCount;++shard)if(n<=ShardCapacity-head_->shardUsed[shard])break;
   if(shard==ShardCount)return false;
  }
  if(!head_->shardGeneration[shard]){
   if(!shards_[shard].create(key_,revision_,shard))return false;
   head_->shardGeneration[shard]=revision_;
  }
  if(!shards_[shard].matches(head_->shardGeneration[shard]))return false;
  const uint32_t local=head_->shardUsed[shard],offset=shard*ShardCapacity+local;
  if(!read(p,shards_[shard].data()+local,n))return false;
  const Entry e{p,uint32_t(n),offset,domain,revision_,seen_+1};
  observeDomain(e);
  head_->entries[seen_]=e;head_->shardUsed[shard]+=uint32_t(n);head_->used+=uint32_t(n);MemoryBarrier();
  InterlockedExchange(&head_->count,LONG(seen_+1));
  insertCoverage(e);
  if(leaf&&activeRoot_.kind!=KindCount)leafOwners_.emplace(offset,activeRoot_);
  ++seen_;
  return true;
 }
 template<class Read>bool capture(Read read,uint32_t p,size_t n){return captureImpl(read,p,n,false);}
 template<class Read>bool captureLeaf(Read read,uint32_t p,size_t n){return captureImpl(read,p,n,true);}
 // Exact round-robin verification catches in-place reloads. Resume
 // the cursor next pass and never scan the same entry twice in one pass.
 // A mismatch requests repair or retirement; it is never patched in place.
 template<class Read,class Continue>bool validateUntil(Read read,Continue more){
  if(!head_||!seen_)return true;
  if(!validationBytes_)validationBytes_=std::make_unique<std::array<uint8_t,64*1024>>();
  auto&bytes=*validationBytes_;
  if(!validationPages_)validationPages_=std::make_unique<VerifyPages>();
  for(auto&page:*validationPages_)page.valid=false;
  while(more()&&validationIndex_<seen_){
   const auto e=head_->entries[validationIndex_];
   // The append log contains historical extents superseded by larger
   // coverage. No reader can select an extent removed from the maximal
   // interval index. Validating its obsolete bytes is both wasted work
   // and a possible false reason to retire the complete generation.
   if(!validationOffset_){
    const auto current=index_.find(e.address);
    if(current==index_.end()||current->second.offset!=e.offset||current->second.bytes!=e.bytes){
     ++validationIndex_;continue;
    }
   }
   if(validationOffset_>=e.bytes){++validationIndex_;validationOffset_=0;continue;}
   const uint32_t address=e.address+validationOffset_;
   const size_t remaining=e.bytes-validationOffset_;
   size_t n=std::min<size_t>(16*1024,remaining);
   const uint8_t*observed=bytes.data();
   if(remaining<=4096){
    const uint32_t base=address&~4095u;const unsigned offset=address&4095u;
    n=std::min(remaining,size_t(4096-offset));
    auto&cached=(*validationPages_)[(base>>12)&(validationPages_->size()-1)];
    if(!cached.valid||cached.address!=base){
     cached.address=base;cached.valid=read(base,cached.bytes.data(),cached.bytes.size());
    }
    if(cached.valid)observed=cached.bytes.data()+offset;
    else if(!read(address,bytes.data(),n))return false;
   }else if(!read(address,bytes.data(),n))return false;
   const auto*prior=entryData(e);
   if(!prior||std::memcmp(observed,prior+validationOffset_,n))return false;
   validationOffset_+=uint32_t(n);
  }
  if(validationIndex_>=seen_){validationIndex_=validationOffset_=0;++completedAudits_;}
  return true;
 }
 template<class Read,class Continue>bool validateScheduled(Read read,Continue more,uint32_t now){
  if(auditCooling_&&uint32_t(now-lastAuditAt_)<AuditIdleMs)return true;
  auditCooling_=false;
  if(!more())return true;
  const uint32_t before=completedAudits_;
  const bool ok=validateUntil(read,more);
  if(ok&&completedAudits_!=before){lastAuditAt_=GetTickCount();auditCooling_=true;}
  return ok;
 }
 bool validationDue(uint32_t now)const{return seen_&&(!auditCooling_||uint32_t(now-lastAuditAt_)>=AuditIdleMs);}
 void progress(const Pending&pending){
  if(!directory_)return;InterlockedIncrement(&directory_->progressSeq);
  directory_->progress={revision_,uint32_t(pending.pending()),entries(),bytes(),pending.discoveredByKind(),pending.readyByKind(),pending.failedByKind()};
  MemoryBarrier();InterlockedIncrement(&directory_->progressSeq);
 }
 void report(const Report&r){
  if(!directory_||r.result==Result::Ready)return;
  const LONG at=directory_->reportCount;
  if(at<0||uint32_t(at)>=MaxReports){InterlockedIncrement(&directory_->reportOverflow);return;}
  directory_->reports[at]={r,revision_};MemoryBarrier();InterlockedExchange(&directory_->reportCount,at+1);
 }
 bool contains(uint32_t p,size_t n)const{return head_&&covering(p,n);}
 uint32_t entries()const{return seen_;}
 uint32_t bytes()const{return head_?head_->used:0;}
};
}}
