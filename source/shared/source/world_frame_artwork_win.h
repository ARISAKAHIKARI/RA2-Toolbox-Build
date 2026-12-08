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
// One small directory per world and immutable append-only data generations.
// Runtime is the only writer. Host pins a generation for one observation;
// retiring a generation never overwrites bytes still used by a renderer.
constexpr uint32_t Capacity=64u*1024u*1024u,MaxEntries=131072,MaxReports=131072,Magic=0x41525434;
struct Entry {uint32_t address,bytes,offset;};
struct ReportEvent {Report report;uint32_t revision;};
struct Progress {
 uint32_t revision=0,pending=0,entries=0,bytes=0;
 std::array<uint32_t,KindCount> discovered{},ready{},failed{};
};
struct Directory {Key world;volatile LONG revision;uint32_t magic;volatile LONG reportCount,reportOverflow,progressSeq;Progress progress;ReportEvent reports[MaxReports];};
// Mapping identity is separate from semantic invalidation. These versions
// remain immutable for a pinned mapping; unknown Raw spans conservatively
// affect all content domains.
struct Revisions {uint32_t scene=0,ini=0,archive=0;};
inline void changedDomain(Revisions&v,Kind kind,uint32_t revision){
 if(kind!=Font&&kind!=Strings&&kind!=WideName)v.scene=revision;
 if(kind==IniRoot||kind==IniSection||kind==IniEntries||kind==Raw)v.ini=revision;
 if(kind==ArchiveNode||kind==Name||kind==Raw)v.archive=revision;
}
struct Header {
 Key world;uint32_t revision,magic,used;Revisions revisions;
 volatile LONG count;
 Entry entries[MaxEntries];
};
inline std::wstring mappingName(const Key&k){
 wchar_t name[256];
 swprintf(name,256,L"Local\\RA2Toolbox.Art4.%08X.%08X.%08X.%08X.%08X.%08X.%08X.%08X.%08X.%08X.%08X.%08X",
  k.pid,k.owner,k.match,k.scenario,k.cells,k.house,k.cellCount,uint32_t(k.session),k.generationLow,k.generationHigh,k.connectionLow,k.connectionHigh);
 return name;
}
inline std::wstring dataName(const Key&k,uint32_t revision){return mappingName(k)+L"."+std::to_wstring(revision);}
class Mapping {
protected:
 HANDLE directoryHandle_=nullptr,handle_=nullptr;Directory*directory_=nullptr;Header*head_=nullptr;Key key_{};
 std::map<uint32_t,Entry> index_;
 uint32_t seen_=0,reported_=0,revision_=0;
 uint8_t* data()const{return reinterpret_cast<uint8_t*>(head_)+sizeof(Header);}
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
   if(!range(e.address,e.bytes)||e.offset>Capacity||e.bytes>Capacity-e.offset)continue;
   insertCoverage(e);
  }
 }
 const Entry* covering(uint32_t p,size_t n)const{
  auto it=index_.upper_bound(p);
  if(it==index_.begin())return nullptr;
  const auto&e=std::prev(it)->second;return uint64_t(p)+n<=end(e)?&e:nullptr;
 }
 void closeData(){
  if(head_)UnmapViewOfFile(head_);if(handle_)CloseHandle(handle_);
  head_=nullptr;handle_=nullptr;seen_=revision_=0;index_.clear();
 }
 bool openData(uint32_t revision,DWORD access){
  if(head_&&revision_==revision)return true;
  closeData();if(!revision)return false;
  const auto name=dataName(key_,revision);
  handle_=OpenFileMappingW(access,FALSE,name.c_str());if(!handle_)return false;
  head_=static_cast<Header*>(MapViewOfFile(handle_,access,0,0,sizeof(Header)+Capacity));
  if(!head_||head_->magic!=Magic||head_->revision!=revision||!head_->world.sameWorld(key_)){closeData();return false;}
  revision_=revision;sync();return true;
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
 Revisions revisions()const{return head_?head_->revisions:Revisions{};}
};
class Reader:public Mapping {
 Key tried_{};uint32_t retryAt_=0;
public:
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
  return openData(current,FILE_MAP_READ);
 }
 uint64_t contentStamp()const{if(!head_)return 0;const auto count=uint32_t(head_->count);MemoryBarrier();return (uint64_t(revision_)<<32)|count;}
 bool coversPinned(const Key&key,uint32_t p,size_t n){
  if(!head_||!key_.sameWorld(key)||!range(p,n))return false;
  if(covering(p,n))return true;sync();return covering(p,n)!=nullptr;
 }
 bool readPinned(const Key&key,uint32_t p,void*out,size_t n){
  if(!head_||!key_.sameWorld(key)||!out||!range(p,n))return false;
  const auto*e=covering(p,n);if(!e){sync();e=covering(p,n);if(!e)return false;}
  std::memcpy(out,data()+e->offset+(p-e->address),n);return true;
 }
 // Strings are published through their terminator, not as padded 64-byte
 // buffers. Never interpret bytes after the published extent.
 bool stringPinned(const Key&key,uint32_t p,size_t limit,std::string&out){
  out.clear();if(!head_||!key_.sameWorld(key)||!limit||limit>8192||!range(p,1))return false;
  auto lookup=[&](){
   const auto*e=covering(p,1);if(!e)return false;
   const size_t count=std::min(limit,size_t(end(*e)-p));
   const auto*first=reinterpret_cast<const char*>(data()+e->offset+(p-e->address));
   const auto*last=static_cast<const char*>(std::memchr(first,0,count));
   if(!last)return false;out.assign(first,size_t(last-first));return true;
  };
  if(lookup())return true;
  // A previously published prefix is not proof of a complete string.
  // Check newly appended extents in this generation, without re-pinning.
  const auto prior=seen_;sync();return seen_!=prior&&lookup();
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
 uint32_t validationIndex_=0,validationOffset_=0;
 // A completed sweep is maintenance, not an endless consumer of idle time.
 // No throughput quota while a sweep is active; new captures stay unrestricted.
 uint32_t validationResumeAt_=0;bool validationCooling_=false;
 bool validationRetry_=false;uint32_t validationRetryAt_=0;
 Root activeRoot_{Raw,0,0},invalidRoot_{Raw,0,0};std::vector<Root> entryRoots_;
 // Offset-keyed reverse dependencies are producer-local. An alias that
 // reused an extent without adding bytes must be repaired with its owner.
 std::map<uint32_t,std::vector<Root>> aliases_;

 // Allocate an unadvertised replacement. Existing renderer mappings stay
 // immutable and reachable until the fully populated replacement is ready.
 bool allocateGeneration(HANDLE&replacementHandle,Header*&replacement,uint32_t&revision){
  const uint32_t prior=advertised();
  for(uint32_t step=1;step<=8;++step){
   const uint32_t next=prior+step;if(!next)continue;
   HANDLE handle=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,DWORD(sizeof(Header)+Capacity),dataName(key_,next).c_str());
   if(!handle)return false;
   if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(handle);continue;}
   auto*head=static_cast<Header*>(MapViewOfFile(handle,FILE_MAP_ALL_ACCESS,0,0,sizeof(Header)+Capacity));
   if(!head){CloseHandle(handle);return false;}
   head->world=key_;head->revision=next;head->used=0;head->count=0;head->revisions={next,next,next};
   replacementHandle=handle;replacement=head;revision=next;return true;
  }return false;
 }
 void adoptGeneration(HANDLE handle,Header*head,uint32_t revision,std::vector<Root> roots,std::map<uint32_t,std::vector<Root>> aliases,uint32_t cursor=0){
  MemoryBarrier();head->magic=Magic;MemoryBarrier();
  closeData();head_=head;handle_=handle;revision_=revision;entryRoots_=std::move(roots);aliases_=std::move(aliases);
  validationIndex_=cursor;validationOffset_=0;validationCooling_=false;validationRetry_=false;
  activeRoot_=invalidRoot_={Raw,0,0};sync();
  InterlockedExchange(&directory_->revision,LONG(revision));
 }
 bool createGeneration(){
  HANDLE handle=nullptr;Header*head=nullptr;uint32_t revision=0;
  if(!allocateGeneration(handle,head,revision))return false;
  adoptGeneration(handle,head,revision,{},{});return true;
 }
public:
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
 // Copy-on-write repair of one connected resource component. Roots sharing
 // an extent, or overlapping byte ranges, are connected. Metadata parents
 // are re-read by their original semantic jobs, which discover new children.
 // Never discard unrelated roots or reset the pending inventory.
 bool repairAffected(Pending&pending){
  if(!directory_||!head_||!invalidRoot_.address||entryRoots_.size()!=seen_||validationIndex_>=seen_)return false;
  const Root invalid=invalidRoot_;
  std::vector<uint32_t> parent(seen_),order(seen_);
  for(uint32_t i=0;i<seen_;++i)parent[i]=order[i]=i;
  const auto find=[&](uint32_t i){while(parent[i]!=i){parent[i]=parent[parent[i]];i=parent[i];}return i;};
  const auto join=[&](uint32_t a,uint32_t b){a=find(a);b=find(b);if(a!=b)parent[b]=a;};
  std::map<Root,uint32_t> owners;
  const auto link=[&](const Root&r,uint32_t i){auto inserted=owners.emplace(r,i);if(!inserted.second)join(i,inserted.first->second);};
  for(uint32_t i=0;i<seen_;++i){
   link(entryRoots_[i],i);
   const auto alias=aliases_.find(head_->entries[i].offset);
   if(alias!=aliases_.end())for(const auto&r:alias->second)link(r,i);
  }
  // Sort once and connect overlapping intervals, including partially
  // overlapping captures. Adjacent, nonoverlapping ranges are independent.
  std::sort(order.begin(),order.end(),[&](uint32_t a,uint32_t b){return head_->entries[a].address<head_->entries[b].address;});
  uint32_t furthest=order.front();uint64_t limit=end(head_->entries[furthest]);
  for(size_t n=1;n<order.size();++n){const uint32_t i=order[n];const auto&e=head_->entries[i];
   if(e.address<limit){join(furthest,i);if(end(e)>limit){furthest=i;limit=end(e);}}
   else{furthest=i;limit=end(e);}
  }
  const uint32_t affected=find(validationIndex_);
  std::vector<Root> retry;
  for(const auto&owner:owners)if(find(owner.second)==affected)retry.push_back(owner.first);
  HANDLE handle=nullptr;Header*head=nullptr;uint32_t revision=0;
  if(!allocateGeneration(handle,head,revision))return false;
  std::vector<Root> roots;roots.reserve(seen_);std::map<uint32_t,std::vector<Root>> aliases;
  uint32_t kept=0,cursor=0,used=0;
  auto*dest=reinterpret_cast<uint8_t*>(head)+sizeof(Header);
  for(uint32_t i=0;i<seen_;++i){
   if(find(i)==affected)continue;
   const auto&e=head_->entries[i];std::memcpy(dest+used,data()+e.offset,e.bytes);
   head->entries[kept++]={e.address,e.bytes,used};roots.push_back(entryRoots_[i]);
   const auto alias=aliases_.find(e.offset);if(alias!=aliases_.end())aliases.emplace(used,alias->second);
   used+=e.bytes;if(i<validationIndex_)++cursor;
  }
  for(const auto&r:retry)if(!pending.retryRoot(r)){UnmapViewOfFile(head);CloseHandle(handle);return false;}
  const uint32_t removed=seen_-kept;
  // Advance only the domains touched by the full affected component.
  head->revisions=head_->revisions;for(const auto&r:retry)changedDomain(head->revisions,r.kind,revision);
  head->used=used;head->count=LONG(kept);
  adoptGeneration(handle,head,revision,std::move(roots),std::move(aliases),cursor);
  report({invalid,Result::LocalRepair,removed,kept,used});return true;
 }
 // If allocation fails, retain the immutable prior publication and retry
 // the same changed extent later. Do not clear unrelated bytes or jobs.
 void deferRepair(){
  validationCooling_=true;validationResumeAt_=GetTickCount()+250;
  report({invalidRoot_,Result::RepairDeferred,0,0,0});
 }
 void beginRoot(const Root&r){activeRoot_=r;}
 template<class Read>bool capture(Read read,uint32_t p,size_t n){
  if(!head_||!range(p,n)||n>MaxArt)return false;
  if(const auto*covered=covering(p,n)){
   // A second root may reuse an existing interval without adding an entry.
   // Remember this hidden alias too, otherwise repairing the original root
   // could strand the sibling's already-completed job.
   const auto*first=head_->entries;const auto*last=first+seen_;
   const auto*it=std::lower_bound(first,last,covered->offset,[](const Entry&e,uint32_t offset){return e.offset<offset;});
   if(it!=last&&it->offset==covered->offset){const size_t i=size_t(it-first);if(activeRoot_.address&&!(entryRoots_[i]==activeRoot_)){auto&roots=aliases_[covered->offset];if(std::find(roots.begin(),roots.end(),activeRoot_)==roots.end())roots.push_back(activeRoot_);}}
   return true;
  }
  if(seen_>=MaxEntries||head_->used>Capacity||n>Capacity-head_->used)return false;
  const uint32_t offset=head_->used;
  if(!read(p,data()+offset,n))return false;
  const Entry e{p,uint32_t(n),offset};
  entryRoots_.push_back(activeRoot_.address?activeRoot_:Root{Raw,p,uint32_t(n)});
  head_->entries[seen_]=e;head_->used+=uint32_t(n);MemoryBarrier();
  InterlockedExchange(&head_->count,LONG(seen_+1));
  insertCoverage(e);++seen_;
  return true;
 }
 // Exact round-robin verification catches in-place reloads. Each chunk
 // is bounded, but there is no byte/call quota or polling interval. Resume
 // the cursor next pass and never scan the same entry twice in one pass.
 // A mismatch requests a component repair; published bytes are never patched in place.
 bool validationDue(uint32_t now)const{return (!validationCooling_||int32_t(now-validationResumeAt_)>=0)&&(!validationRetry_||int32_t(now-validationRetryAt_)>=0);}
 template<class Read,class Continue>bool validateUntil(Read read,Continue more){
  if(!head_||!seen_||!validationDue(GetTickCount()))return true;
  validationCooling_=false;
  std::array<uint8_t,64*1024> bytes{};
  while(more()&&validationIndex_<seen_){
   const auto e=head_->entries[validationIndex_];
   if(validationOffset_>=e.bytes){++validationIndex_;validationOffset_=0;continue;}
   const size_t n=std::min(bytes.size(),size_t(e.bytes-validationOffset_));
   const auto at=e.address+validationOffset_;
   const auto root=validationIndex_<entryRoots_.size()?entryRoots_[validationIndex_]:Root{Raw,e.address,e.bytes};
   if(!read(at,bytes.data(),n)){
    // A single failed OS read is not proof of changed content. Confirm
    // the exact same extent on a later maintenance pass, without advancing
    // the cursor or writing over the pinned generation. A persistent failure
    // still preserves the last known bytes; only proven changes request repair.
    if(!validationRetry_){validationRetry_=true;validationRetryAt_=GetTickCount()+50;report({root,Result::ValidationRetry,1,at,uint32_t(n)});return true;}
    validationRetry_=false;report({root,Result::ValidationUnreadable,2,at,uint32_t(n)});
    // No new bytes were observed. Retain the old resource and revisit on
    // the next sweep, rather than block validation of all other resources.
    ++validationIndex_;validationOffset_=0;continue;
   }
   validationRetry_=false;
   const auto*prior=data()+e.offset+validationOffset_;
   if(std::memcmp(bytes.data(),prior,n)){
    size_t diff=0;while(diff<n&&bytes[diff]==prior[diff])++diff;
    // Existing report layout: validation-change attempts packs old/new byte.
    invalidRoot_=root;report({root,Result::ValidationChanged,(uint32_t(prior[diff])<<8)|bytes[diff],at+uint32_t(diff),1});return false;
   }
   validationOffset_+=uint32_t(n);
  }
  if(validationIndex_>=seen_){validationIndex_=validationOffset_=0;validationResumeAt_=GetTickCount()+1000;validationCooling_=true;}
  return true;
 }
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
