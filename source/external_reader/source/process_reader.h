#pragma once
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <unordered_set>
#include <array>
#include <list>
#include <vector>
#include <algorithm>
#include <new>
#include <string>
#include <cwchar>
#include "process_connection.h"
#include "read_page_budget.h"
#include "read_fallback_diagnostics.h"
#include "display_dependency_audit.h"
#include "../../shared/source/world_frame_transport.h"
#include "../../shared/source/world_frame_artwork_win.h"
namespace external {
// Read-only handle. No allocation, injection, protection or write API for the game.
enum class RemoteReadSource : unsigned { VisualCapture, PageFill, Prefetch, Fresh, ExplicitLive, Count };
using RemoteReadCounters=readfallback::Counts;
enum class WorldBind : unsigned {NotAttempted,Ready,NoAccess,PendingDisplay,NoWorld,RetainedRejected,ProfileMismatch,HostCaptureFailed,InvalidToken};
inline const wchar_t* worldBindName(WorldBind state){
 constexpr const wchar_t* names[]={L"not-attempted",L"ready",L"no-access",L"pending-display",L"no-world",
  L"retained-rejected",L"profile-mismatch",L"host-capture-failed",L"invalid-token"};
 return names[unsigned(state)];
}
struct ReaderDiagnostics {
 readfallback::Trace readFallback;
 WorldBind lastWorldBind=WorldBind::NotAttempted;
 worldframe::DisplayReadState lastDisplayRead=worldframe::DisplayReadState::NotRequested;
 std::array<uint64_t,unsigned(worldframe::DisplayReadState::Count)> displayMisses{};

 // Lifetime totals are not reset by begin(). Distinguish Host external RPM
 // from GameRuntime's in-process worker graph and sealed-memory page hits.
 // Per-session only: never claim these represent other Host task sessions.
 uint64_t totalRemoteCalls=0,totalRemoteRequestedBytes=0,totalRemoteFailures=0,totalSealedHits=0,totalSealedPageCacheHits=0;
 std::array<RemoteReadCounters,unsigned(RemoteReadSource::Count)> remoteBySource{};
 void recordRemote(RemoteReadSource source,readfallback::Cause cause,readfallback::Location location,size_t bytes,bool ok){
  ++totalRemoteCalls;totalRemoteRequestedBytes+=bytes;totalRemoteFailures+=!ok;
  remoteBySource[unsigned(source)].add(bytes,ok);
  readFallback.record(cause,location,bytes,ok);
 }
 uint32_t reads=0,errors=0,pageHits=0,pageMisses=0,pageFallbacks=0,prefetchedPages=0,prefetchMisses=0,pageEvictions=0,pageCurrentEvictions=0,pageBudgetDenials=0,pageAllocationFailures=0,emergencyPageReads=0,pagePressureRetired=0;
 // Read-only diagnostics: do not change access rights or game memory.
 uint32_t worldMissingReads=0,worldUnreadableReads=0,worldInvalidReads=0,worldFirstMissingAddress=0,worldLastMissingAddress=0;
 // Fixed-size window histogram: diagnostic only, never requests more pages.
 struct DisplayMiss {uint32_t address=0;size_t bytes=0;uint32_t count=0;bool observed=false,optional=false;};
 std::array<DisplayMiss,128> displayMissDetail{};
 uint32_t displayMissOverflow=0;
 void recordDisplayMiss(uint32_t address,size_t bytes,bool observed,bool optional){
  const size_t h=uint64_t(address)*2654435761u^uint64_t(bytes)*2246822519u^unsigned(observed)*11u^unsigned(optional)*31u;
  for(unsigned probe=0;probe<8;++probe){
   auto&entry=displayMissDetail[((h^(h>>16))+probe)&(displayMissDetail.size()-1)];
   if(!entry.count){entry={address,bytes,1,observed,optional};return;}
   if(entry.address==address&&entry.bytes==bytes&&entry.observed==observed&&entry.optional==optional){++entry.count;return;}
  }
  ++displayMissOverflow;
 }
 std::wstring drainDisplayMisses(){
  std::wstring out;
  for(auto&entry:displayMissDetail){if(!entry.count)continue;
   wchar_t part[96];swprintf(part,96,L" %08X/%llu/%u/%ls/%ls",entry.address,(unsigned long long)entry.bytes,entry.count,entry.observed?L"unreadable":L"missing",entry.optional?L"optional":L"required");
   out+=part;entry={};
  }
  if(displayMissOverflow)out+=L" overflow="+std::to_wstring(displayMissOverflow);
  displayMissOverflow=0;return out;
 }
 DWORD lastOpenError=0,lastReadError=0,lastRegionQueryError=0;
 uint32_t lastFailedAddress=0;
 size_t lastFailedSize=0;
 SIZE_T lastBytesRead=0;
 DWORD lastRegionState=0,lastRegionProtect=0;
 bool lastRegionQueried=false;
};
// A session belongs to one sampling task/thread. Parallel tasks use separate
// sessions; only the immutable connection is shared, never cache/diagnostics.
class ProcessReader : public ReaderDiagnostics {
 worldframe::artwork::Reader artworkReader_;
 bool publicationOnly_=false;
 displayaudit::Session dependencyAudit_;
 uint32_t auditMatch_=0;
 worldframe::ResourceDependency resourceMissing_{};
 bool readSealedString(uint32_t address,size_t limit,std::string&out)const{
  out.clear();if(!worldFrame_||!limit||limit>8192||!worldframe::range(address,1))return false;
  // Try the current sealed world first, without generating speculative misses.
  std::string observed;size_t offset=0;
  while(offset<limit&&worldframe::range(address+uint32_t(offset),1)){
   const uint32_t p=address+uint32_t(offset);const size_t inPage=p&4095u;
   const auto*page=worldFrame_->find(p&~4095u);if(!page)break;
   const size_t count=std::min(limit-offset,size_t(4096-inPage));size_t n=0;
   if(page->full)n=count;
   else while(n<count&&worldframe::bit(page->valid,inPage+n))++n;
   if(!n)break;
   const auto*first=reinterpret_cast<const char*>(page->bytes.data()+inPage);
   const auto*last=static_cast<const char*>(std::memchr(first,0,n));
   if(last){observed.append(first,size_t(last-first));out.swap(observed);return true;}
   observed.append(first,n);offset+=n;if(n<count)break;
  }
  return false;
 }
 void noteResourceMissing(uint32_t address,size_t bytes,uint32_t stringLimit=0){
  if(worldFrame_)resourceMissing_={worldFrame_->key,resourceMissing_.sequence+1,artworkReader_.revision(),address,uint32_t(bytes),stringLimit};
 }
 void audit(displayaudit::Reason why,uint32_t at,size_t n,readfallback::Location where={}){
  dependencyAudit_.record(pid(),worldFrame_?worldFrame_->key.match:auditMatch_,why,at,n,where,worldFrame_?worldFrame_->key.frame:-1,worldFrame_?worldFrame_->key.serial:0);
 }
 std::shared_ptr<const ProcessConnection> connection_;
 std::shared_ptr<worldframe::Client> worldClient_;worldframe::Token worldFrame_;
 struct DiagnosticBytes {bool ok=false;std::vector<uint8_t> bytes;};
 using DiagnosticRange=std::tuple<bool,uint32_t,size_t>;
 std::map<DiagnosticRange,DiagnosticBytes> diagnosticBytes_;
 worldframe::Key diagnosticKey_{};uint32_t diagnosticEpoch_=0,diagnosticResourceRevision_=0;size_t diagnosticUsed_=0;
 std::map<uint32_t,std::string> diagnosticStrings_;size_t diagnosticStringBytes_=0;
 void clearDiagnostic(){diagnosticBytes_.clear();diagnosticStrings_.clear();diagnosticKey_={};diagnosticEpoch_=diagnosticResourceRevision_=0;diagnosticUsed_=diagnosticStringBytes_=0;}
 void prepareDiagnostic(uint32_t epoch,const worldframe::Key&key){
  const auto revision=artworkReader_.revision();
  if(diagnosticEpoch_!=epoch||!diagnosticKey_.sameWorld(key)||diagnosticResourceRevision_!=revision){
   clearDiagnostic();diagnosticEpoch_=epoch;diagnosticResourceRevision_=revision;
  }else if(diagnosticKey_.serial!=key.serial||diagnosticKey_.frame!=key.frame){
   diagnosticBytes_.clear();diagnosticUsed_=0; // dynamic/raw observations only
  }
  diagnosticKey_=key;
 }
 bool diagnosticRead(uint32_t at,void*out,size_t n,bool resource,readfallback::Location where){
  const auto epoch=displayaudit::diagnosticEpoch();
  if(!(epoch&1u)||!publicationOnly_||!worldFrame_||!worldframe::displayGraphSource(worldFrame_->key)||!canRead()||!out||!worldframe::range(at,n))return false;
  const auto&key=worldFrame_->key;
  prepareDiagnostic(epoch,key);
  const DiagnosticRange rangeKey{resource,at,n};
  const auto found=diagnosticBytes_.find(rangeKey);
  const auto success=resource?displayaudit::Reason::SupplementResourceOK:displayaudit::Reason::SupplementWorldOK;
  const auto failure=resource?displayaudit::Reason::SupplementResourceFailed:displayaudit::Reason::SupplementWorldFailed;
  if(found!=diagnosticBytes_.end()){
   audit(found->second.ok?displayaudit::Reason::SupplementCached:displayaudit::Reason::SupplementCachedFailed,at,n,where);
   if(found->second.ok&&displayaudit::diagnosticEpoch()==epoch){std::memcpy(out,found->second.bytes.data(),n);return true;}return false;
  }
  // Never issue an unbounded diagnostic scan. Every refusal is evidence.
  constexpr size_t maxBytes=32u*1024u*1024u,maxRanges=8192;
  if(n>maxBytes-diagnosticUsed_||diagnosticBytes_.size()>=maxRanges){
   audit(displayaudit::Reason::SupplementDenied,at,n,where);return false;
  }
  auto&entry=diagnosticBytes_[rangeKey];entry.bytes.resize(n);diagnosticUsed_+=n;
  SIZE_T got=0;++reads;
  entry.ok=ReadProcessMemory(connection_->handle,(void*)(uintptr_t)at,entry.bytes.data(),n,&got)&&got==n;
  recordRemote(RemoteReadSource::ExplicitLive,readfallback::Cause::ExplicitLive,where,n,entry.ok);
  audit(entry.ok?success:failure,at,n,where);
  if(!entry.ok||displayaudit::diagnosticEpoch()!=epoch)return false;
  std::memcpy(out,entry.bytes.data(),n);return true;
 }
 bool diagnosticWorldRead(uint32_t at,void*out,size_t n,readfallback::Location where){
  if(!displayaudit::diagnosticEnabled()||!publicationOnly_||!worldFrame_||!worldframe::displayGraphSource(worldFrame_->key))return false;
  if(n>32u*1024u*1024u){audit(displayaudit::Reason::SupplementDenied,at,n,where);return false;}
  // Keep every known byte of the original observation. Split only at real
  // coverage boundaries, record every missing run even if another fails.
  const auto epoch=displayaudit::diagnosticEpoch();
  std::vector<uint8_t> result(n);bool ok=true;
  for(size_t offset=0;offset<n;){
   const uint32_t p=at+uint32_t(offset),base=p&~4095u;const size_t inPage=p&4095u;
   const size_t count=std::min(n-offset,size_t(4096-inPage));const auto*page=worldFrame_->find(base);
   if(page&&page->full){std::memcpy(result.data()+offset,page->bytes.data()+inPage,count);offset+=count;continue;}
   auto known=[&](size_t i){return page&&((page->valid[(inPage+i)>>6]>>((inPage+i)&63))&1u);};
   for(size_t first=0;first<count;){
    const bool available=known(first);size_t end=first+1;while(end<count&&known(end)==available)++end;
    if(available)std::memcpy(result.data()+offset+first,page->bytes.data()+inPage+first,end-first);
    else if(!diagnosticRead(p+uint32_t(first),result.data()+offset+first,end-first,false,where))ok=false;
    first=end;
   }
   offset+=count;
  }
  if(!ok||displayaudit::diagnosticEpoch()!=epoch)return false;
  std::memcpy(out,result.data(),n);return true;
 }
 // Borrow only from the currently pinned immutable publication. A full page
 // already registered in this scope can serve subsequent narrow reads.
 const worldframe::Page* lastSealedPage_=nullptr;
 uint32_t worldDemand_=worldframe::Base;
 uint32_t worldSubscribedAt_=0;
 std::array<uint64_t,8192> worldDemandBits_{};std::vector<uint32_t> worldDemands_,worldMissingPages_;bool worldComplete_=true;
 void requestWorldPage(uint32_t page){
  if(worldFrame_&&worldframe::displayGraphSource(worldFrame_->key))return;
  const uint32_t index=page>>12;const uint64_t mask=uint64_t(1)<<(index&63);
  if(!(worldDemandBits_[index>>6]&mask)){worldDemandBits_[index>>6]|=mask;worldDemands_.push_back(page);}
 }
 const worldframe::Page* fullWorldPage(uint32_t base){
  if(lastSealedPage_&&lastSealedPage_->address==base){++totalSealedPageCacheHits;return lastSealedPage_;}
  requestWorldPage(base);
  const auto*page=worldFrame_->find(base);
  if(!page||!page->full)return nullptr;
  lastSealedPage_=page;return page;
 }
 bool frameRead(uint32_t address,void*out,size_t size,bool optional=false,readfallback::Location where={}){
  if(!out||!worldframe::range(address,size)){audit(displayaudit::Reason::Invalid,address,size,where);++errors;if(!optional){worldComplete_=false;++worldInvalidReads;}return false;}
  // Declared immutable lookup data is an explicit separate domain, never
  // a fallback for missing dynamic bytes. Pending art does not poison a scene.
  if(worldframe::displayGraphSource(worldFrame_->key)&&worldframe::artwork::staticTable(address,size)){
   if(artworkReader_.readPinned(worldFrame_->key,address,out,size))return true;
   audit(displayaudit::Reason::ResourceMissing,address,size,where);return diagnosticRead(address,out,size,true,where);
  }
  const uint32_t base=address&~4095u;const size_t offset=address&4095u;
  if(size<=worldframe::PageSize-offset){
   if(const auto*page=fullWorldPage(base)){std::memcpy(out,page->bytes.data()+offset,size);++pageHits;++totalSealedHits;return true;}
  }else{
   for(uint32_t page=base;uint64_t(page)<uint64_t(address)+size;page+=4096)requestWorldPage(page);
  }
  if(worldFrame_->read(address,out,size)){++pageHits;++totalSealedHits;return true;}
  ++errors;const bool observed=worldFrame_->observed(address,size);
  if(worldframe::displayGraphSource(worldFrame_->key)){
   recordDisplayMiss(address,size,observed,optional);
   audit(optional?(observed?displayaudit::Reason::OptionalUnreadable:displayaudit::Reason::OptionalMissing):(observed?displayaudit::Reason::Unreadable:displayaudit::Reason::Missing),address,size,where);
   if(diagnosticWorldRead(address,out,size,where))return true;
  }
  if(!optional||!observed){worldComplete_=false;if(observed)++worldUnreadableReads;else ++worldMissingReads;
   if(!worldFirstMissingAddress)worldFirstMissingAddress=address;worldLastMissingAddress=address;
   // Display misses are diagnostics, never a request for the next snapshot.
   if(worldframe::displayGraphSource(worldFrame_->key))return false;
   // Collect only the failing portions of this read, not the entire lease set.
   std::array<uint8_t,worldframe::PageSize> scratch;
   for(uint64_t at=address,end=uint64_t(address)+size;at<end;){
    const uint32_t page=uint32_t(at)&~4095u;const size_t n=size_t(std::min(end,uint64_t(page)+worldframe::PageSize)-at);
    if(!worldFrame_->read(uint32_t(at),scratch.data(),n)&&std::find(worldMissingPages_.begin(),worldMissingPages_.end(),page)==worldMissingPages_.end())worldMissingPages_.push_back(page);
    at+=n;
   }
  }return false;
 }
 using PageOrder=std::list<uint32_t>;
 struct Page {std::array<unsigned char,4096> bytes;uint64_t epoch=0;PageOrder::iterator order;};
 HANDLE query_{};std::unordered_map<uint32_t,Page> pages_;PageOrder pageOrder_;
 readpages::Budget*pageBudget_;const size_t pageLimit_;
 size_t observedPressure_=0;
 // Fixed read scratch keeps adjacent fields batched if a new session cannot
 // admit its first heap page. It is not part of the dynamic cache pool.
 Page emergency_;uint32_t emergencyAddress_=0;
 bool growthBlocked_=false,failedTrackingBlocked_=false;
 uint64_t epoch_=0;size_t pageAllocations_=0;
 // A partly unreadable page cannot fill the cache. Retry its fields directly
 // for this sample instead of repeating the failing 4 KiB read for each one.
 std::unordered_set<uint32_t> failedPages_;
 std::vector<uint32_t> prefetchPages_;
 void clearPages(){const auto count=pages_.size();pages_.clear();pageOrder_.clear();pageBudget_->release(count);emergency_.epoch=0;}
 size_t trimUnderPressure(){
  const auto pressure=pageBudget_->pressure();if(pressure==observedPressure_)return 0;observedPressure_=pressure;
  // Only this session's owner touches its containers. Keep every page used
  // in the just-finished observation and a small reusable floor (up to4MiB).
  // The ordered prefix contains only older/failed pages, so no normal hot
  // path scan or per-hit bookkeeping is needed.
  const size_t floor=std::min<size_t>(1024,pageLimit_/4);size_t retired=0;
  while(pages_.size()>floor&&!pageOrder_.empty()){
   auto found=pages_.find(pageOrder_.front());if(found->second.epoch==epoch_)break;
   pages_.erase(found);pageOrder_.pop_front();++retired;
  }
  pageBudget_->release(retired);return retired;
 }
 auto storage(uint32_t page)->decltype(pages_)::iterator{
  auto it=pages_.find(page);if(it!=pages_.end())return it;
  if(pages_.size()<pageLimit_&&!growthBlocked_){
   if(!pageBudget_->acquire()){++pageBudgetDenials;growthBlocked_=true;}
   else{
   // An unread/failed slot belongs before current pages. Only a successful
   // page fill below promotes it, including fills through prefetch().
    bool ordered=false;
    try{
     pageOrder_.push_front(page);ordered=true;it=pages_.try_emplace(page).first;
     it->second.order=pageOrder_.begin();++pageAllocations_;return it;
    }catch(const std::bad_alloc&){if(ordered)pageOrder_.pop_front();pageBudget_->release(1);++pageAllocationFailures;growthBlocked_=true;}
    catch(...){if(ordered)pageOrder_.pop_front();pageBudget_->release(1);throw;}
   }
  }
  // A shared-budget or allocation failure is retried next observation, not
  // per field. Existing map/list nodes continue to recycle without allocation.
  if(pageOrder_.empty())return pages_.end();
  auto slot=pageOrder_.begin();auto node=pages_.extract(*slot);++pageEvictions;if(node.mapped().epoch==epoch_)++pageCurrentEvictions;
  *slot=page;node.key()=page;node.mapped().epoch=0;return pages_.insert(std::move(node)).position;
 }
 void current(Page&cached){cached.epoch=epoch_;pageOrder_.splice(pageOrder_.end(),pageOrder_,cached.order);}
 const Page* cachedPage(uint32_t page,readfallback::Location location){
  auto it=pages_.find(page);if(it!=pages_.end()&&it->second.epoch==epoch_){++pageHits;return &it->second;}
  if(emergency_.epoch==epoch_&&emergencyAddress_==page){++pageHits;return &emergency_;}
  ++pageMisses;if(failedPages_.count(page))return nullptr;
  if(it==pages_.end())it=storage(page);
  const bool pooled=it!=pages_.end();auto&cached=pooled?it->second:emergency_;cached.epoch=0;SIZE_T got=0;++reads;
  if(!pooled)++emergencyPageReads;
  const bool ok=ReadProcessMemory(connection_->handle,(void*)(uintptr_t)page,cached.bytes.data(),cached.bytes.size(),&got)&&got==cached.bytes.size();
  recordRemote(RemoteReadSource::PageFill,readfallback::Cause::PageFill,location,cached.bytes.size(),ok);
  if(ok){
   if(pooled)current(cached);else{cached.epoch=epoch_;emergencyAddress_=page;}return &cached;
  }
  if(!failedTrackingBlocked_&&failedPages_.size()<readpages::SessionPages)try{failedPages_.insert(page);}catch(const std::bad_alloc&){failedTrackingBlocked_=true;}
  return nullptr;
 }
public:
 explicit ProcessReader(readpages::Budget&budget=readpages::sharedBudget(),size_t limit=readpages::SessionPages):pageBudget_(&budget),pageLimit_(std::min(limit,readpages::SessionPages)){}ProcessReader(const ProcessReader&)=delete;
 ProcessReader& operator=(const ProcessReader&)=delete;
 ~ProcessReader(){close();}
 bool open(DWORD pid,bool allowQueryOnly=false){
  if(connection_&&connection_->pid==pid&&connection_->readable&&connection_->alive()){begin();return true;}
  close();lastOpenError=lastRegionQueryError=0;
  connection_=acquireConnection(pid,true,lastOpenError);
  if(!connection_&&allowQueryOnly)connection_=acquireConnection(pid,false,lastOpenError);
  return valid();
 }
 void close(){endWorldFrame();clearDiagnostic();artworkReader_.close();worldClient_.reset();if(query_)CloseHandle(query_);query_=nullptr;connection_.reset();clearPages();begin();}
 // One-way gate: visual workers must not escape the producer boundary,
 // even on a failed scope, a legacy helper or an unexpected resource miss.
 void forbidRemoteReads(readfallback::Location site=readfallback::Location::current()){
  if(!publicationOnly_&&site.file){std::string file=site.file;const auto slash=file.find_last_of("/\\\\");if(slash!=file.npos)file.erase(0,slash+1);const std::wstring label(file.begin(),file.end());dependencyAudit_.consumer(label.c_str());}
  publicationOnly_=true;
 }
 void displayConsumer(const wchar_t*name){dependencyAudit_.consumer(name);}
 worldframe::ResourceDependency lastResourceDependency()const{return resourceMissing_;}
 bool resourceDependencyPending(const worldframe::ResourceDependency&d){
  if(!publishedResourceProgress()||!d.sequence||!worldFrame_||!worldFrame_->key.sameWorld(d.world)||d.revision!=artworkReader_.revision())return false;
  // A subsequent snapshot may supply the dependency itself. Do not block
  // such a retry, and never use the latest global frame to test an older task.
  if(d.stringLimit){std::string value;return !readSealedString(d.address,d.stringLimit,value)&&!artworkReader_.stringPinned(worldFrame_->key,d.address,d.stringLimit,value);}
  if(worldFrame_->readable(d.address,d.bytes))return false;
  return !artworkReader_.coversPinned(worldFrame_->key,d.address,d.bytes);
 }
 uint32_t publishedResourceRevision()const{return artworkReader_.revision();}
 uint32_t publishedResourceInventory()const{return artworkReader_.inventoryRevision();}
 // A resource extent identity is usable only when no sealed world page
 // can override any sub-read of it, and diagnostic fallback is disabled.
 // Match exactly the source precedence of readPublishedResource. A
 // covered sealed range is not identified by an artwork extent version.
 uint64_t publishedRangeVersion(uint32_t address,size_t bytes){
  if(!publishedResourceProgress()||worldFrame_->readable(address,bytes))return 0;
  return artworkReader_.extentVersion(worldFrame_->key,address,bytes);
 }
 uint64_t publishedExtentVersion(uint32_t address){
  if(!publishedResourceProgress())return 0;
  uint32_t start=0,length=0;
  const auto version=artworkReader_.extentVersion(worldFrame_->key,address,1,&start,&length);
  if(!version||start!=address)return 0;
  for(uint64_t p=start&~4095u;p<uint64_t(start)+length;p+=worldframe::PageSize)if(worldFrame_->find(uint32_t(p)))return 0;
  return version;
 }
 uint64_t publishedResourceProgress()const{
  if(!publicationOnly_||!worldFrame_||!worldframe::displayGraphSource(worldFrame_->key)||displayaudit::diagnosticEnabled())return 0;
  const auto stamp=artworkReader_.contentStamp();return stamp?stamp:1;
 }
 bool valid()const{return bool(connection_);}
 bool alive()const{return connection_&&connection_->alive();}
 bool canRead()const{return connection_&&connection_->readable;}
 DWORD pid()const{return connection_?connection_->pid:0;}
 uint64_t generation()const{return connection_?connection_->generation:0;}
 std::shared_ptr<const ProcessConnection> connectionIdentity()const{return connection_;}
 // Renew configured display subscriptions before any consumer's viewport,
 // geometry or raster gate. This requests a future producer publication
 // only; it neither binds a token nor fills pages on the Host.
 void subscribeDisplay(uint32_t demand){
  if(!canRead()||!worldframe::visualDemand(demand))return;
  if(!worldClient_)worldClient_=worldframe::acquireClient(pid(),generation());
  worldClient_->subscribe(uintptr_t(this),demand);
 }
 void configureDisplay(const presentation::Options&options){
  if(!canRead())return;
  if(!worldClient_)worldClient_=worldframe::acquireClient(pid(),generation());
  worldClient_->configureDisplay(options);
 }
 void serviceIdleWorld(){if(worldClient_)worldClient_->serviceIdle();}
 bool tryDisplayImportStats(bool tactical,worldframe::DisplayImportStats&out){return worldClient_&&worldClient_->tryDisplayImportStats(tactical,out);}
 bool displayProducerHealth(bool tactical,worldframe::DisplayHealth&out){return worldClient_&&worldClient_->displayHealth(tactical,out);}
  bool displayViewport(uint32_t match,worldframe::ViewportFrame&out){
  if(!canRead())return false;
  if(!worldClient_)worldClient_=worldframe::acquireClient(pid(),generation());
  return worldClient_->acquireViewport(match,out);
 }
 bool acceptsDisplayFrame(const worldframe::Token&frame){
  return frame&&worldframe::displayGraphSource(frame->key)&&worldClient_&&worldClient_->accepts(frame);
 }
 bool displayFrameRetired(const worldframe::Token&frame){
  return !frame||!worldClient_||worldClient_->displayRetired(frame);
 }
 bool beginWorldFrame(uint32_t match,worldframe::Token frame={}){
  endWorldFrame();auditMatch_=match;lastDisplayRead=worldframe::DisplayReadState::NotRequested;
  lastWorldBind=WorldBind::NoAccess;if(!canRead())return false;
  lastWorldBind=WorldBind::NoWorld;
  if(!worldClient_)worldClient_=worldframe::acquireClient(pid(),generation());
  worldClient_->subscribe(uintptr_t(this),worldDemand_);
  const bool display=worldframe::visualDemand(worldDemand_);
  if(publicationOnly_&&!display)return false;
  if(display){
   if(!frame){
    frame=worldClient_->acquireDisplay(match,worldDemand_,&lastDisplayRead);
    if(!frame){
     ++displayMisses[unsigned(lastDisplayRead)];
     if(worldClient_->displayCapturePending(match,worldDemand_))lastWorldBind=WorldBind::PendingDisplay;
     return false;
    }
   }else if(!worldframe::displayGraphSource(frame->key)||!worldClient_->accepts(frame)){
    lastWorldBind=WorldBind::RetainedRejected;return false;
   }
   if(!worldframe::displayGraphCovers(frame->key,worldDemand_)){lastWorldBind=WorldBind::ProfileMismatch;return false;}
  }else{
   if(!frame)frame=worldClient_->acquire(match);
   else if(!worldClient_->accepts(frame)){lastWorldBind=WorldBind::RetainedRejected;return false;}
   frame=worldframe::authoritative(frame);
   if(frame&&(worldframe::boundaryOnlySource(frame->key)||worldframe::displayGraphSource(frame->key)))return false;
  }
  if(!frame)return false;
  if(!frame->sealed()||frame->key.pid!=pid()||frame->key.owner!=GetCurrentProcessId()||(match&&frame->key.match!=match)){
   lastWorldBind=WorldBind::InvalidToken;return false;
  }
  lastWorldBind=WorldBind::Ready;
  worldFrame_=std::move(frame);if(!displayaudit::diagnosticEnabled())clearDiagnostic();if(worldframe::displayGraphSource(worldFrame_->key))artworkReader_.pin(worldFrame_->key);worldComplete_=true;worldSubscribedAt_=GetTickCount();return true;
 }
 bool unchangedWorldFrame(const worldframe::Token&frame,uint32_t now){
  // Full connection/liveness and demand maintenance still runs at least
  // every 50 ms, including paused games. Never extend a source timestamp.
  return worldClient_&&frame&&frame->key.pid==pid()&&
   ((uint64_t(frame->key.connectionHigh)<<32)|frame->key.connectionLow)==generation()&&
   uint32_t(now-worldSubscribedAt_)<50&&worldClient_->unchanged(worldframe::authoritative(frame),now);
 }
 bool tryVisualStatistics(worldframe::VisualCache::Statistics&out){return worldClient_&&worldClient_->tryVisualStatistics(out);}
 std::shared_ptr<void> worldPublicationSignal(){return worldClient_?worldClient_->publicationSignal():std::shared_ptr<void>{};}
 void endWorldFrame(){
  if(worldClient_&&!worldDemands_.empty()&&(!worldFrame_||!worldframe::displayGraphSource(worldFrame_->key))){
   // Only the legacy/command acquisition paths own address requests.
   if(worldFrame_&&worldFrame_->controlSource)worldClient_->requestVisualExact(worldDemands_,worldMissingPages_,worldFrame_);
  else worldClient_->request(worldDemands_,!worldComplete_);
  }
  for(uint32_t page:worldDemands_){const uint32_t index=page>>12;worldDemandBits_[index>>6]=0;}
  worldDemands_.clear();worldMissingPages_.clear();lastSealedPage_=nullptr;worldFrame_.reset();worldComplete_=true;
 }
 // Renew dependencies of a still-active derived cache without rereading or
 // certifying their values. Actual reads remain bound to the sealed token.
 void retainWorldPages(const std::vector<uint32_t>&pages){
  if(!worldFrame_||worldframe::displayGraphSource(worldFrame_->key))return;
  for(uint32_t page:pages)if(!(page&4095u)&&worldframe::range(page,worldframe::PageSize))requestWorldPage(page);
 }
 // Borrow a fully observed page from this exact scope and renew its demand.
 // Missing or partial pages still need the caller's ordinary checked reads.
 const worldframe::Page* sealedPage(uint32_t base){
  if(!worldFrame_||(base&(worldframe::PageSize-1))||!worldframe::range(base,worldframe::PageSize))return nullptr;
  return fullWorldPage(base);
 }
 bool worldFrameActive()const{return bool(worldFrame_);}
 void setWorldDemand(uint32_t demand){worldDemand_=demand|worldframe::Base;}
 uint32_t worldDemand()const{return worldDemand_;}
 // Visual-only derived work shares the same pinned bytes and dependency
 // reports, but cannot poison an unrelated consumer's completeness flag.
 template<class Work>bool isolatedVisual(Work work){
  if(!worldFrame_||!worldframe::visualDemand(worldDemand_)||
     (!worldFrame_->controlSource&&!worldframe::displayGraphSource(worldFrame_->key)))return work();
  const bool prior=worldComplete_;worldComplete_=true;
  struct Restore{bool& flag;bool prior;~Restore(){flag=prior;}} restore{worldComplete_,prior};
  const bool ok=work();return ok&&worldComplete_;
 }
 void markWorldIncomplete(){worldComplete_=false;}
 // Raw art is optional to a world observation. Its absence never triggers
 // a read of the game process or marks the dynamic world as incomplete.
 bool readPublishedResource(uint32_t address,void*out,size_t size,readfallback::Location where=readfallback::Location::current()){
  if(!out||!worldframe::range(address,size))return false;
  if(!worldFrame_||!worldframe::displayGraphSource(worldFrame_->key)){audit(displayaudit::Reason::Unbound,address,size,where);return false;}
  if(worldFrame_->read(address,out,size)||artworkReader_.readPinned(worldFrame_->key,address,out,size))return true;
  noteResourceMissing(address,size);audit(displayaudit::Reason::ResourceMissing,address,size,where);return diagnosticRead(address,out,size,true,where);
 }
 bool readPublishedString(uint32_t address,size_t limit,std::string&out,readfallback::Location where=readfallback::Location::current()){
  out.clear();if(!limit||limit>8192||!worldframe::range(address,1))return false;
  if(!worldFrame_||!worldframe::displayGraphSource(worldFrame_->key)){
   audit(displayaudit::Reason::Unbound,address,1,where);return false;
  }
  if(readSealedString(address,limit,out))return true;
  if(artworkReader_.stringPinned(worldFrame_->key,address,limit,out))return true;
  // A complete string dependency has one root and one bounded scan, rather
  // than a sequence of failed, overlapping 64-byte requests.
  noteResourceMissing(address,1,uint32_t(limit));audit(displayaudit::Reason::ResourceMissing,address,1,where);
  if(!displayaudit::diagnosticEnabled())return false;
  const auto epoch=displayaudit::diagnosticEpoch();
  prepareDiagnostic(epoch,worldFrame_->key);
  // Only complete semantic strings are retained between frames, and only
  // during this diagnostic session within the pinned artwork generation.
  // Raw pointers, dynamic fields and partial ranges remain frame-scoped.
  if(diagnosticResourceRevision_){auto cached=diagnosticStrings_.find(address);
   if(cached!=diagnosticStrings_.end()&&cached->second.size()<limit&&displayaudit::diagnosticEpoch()==epoch){
    out=cached->second;audit(displayaudit::Reason::SupplementCached,address,out.size()+1,where);return true;
   }
  }
  for(size_t done=0;done<limit;){
   const uint32_t p=address+uint32_t(done);char bytes[64]{};
   size_t count=std::min({size_t(64),limit-done,size_t(4096-(p&4095u))});
   if(!diagnosticRead(p,bytes,count,true,where)){
    // Do not retry the same oversized block once per character when a
    // short resource ends at an inaccessible boundary.
    for(size_t i=0;i<count;++i){
     if(!diagnosticRead(p+uint32_t(i),bytes+i,1,true,where)){out.clear();return false;}
     if(!bytes[i]){count=i+1;break;}
    }
   }
   const auto*last=static_cast<const char*>(std::memchr(bytes,0,count));
   if(last&&displayaudit::diagnosticEpoch()==epoch){
    out.append(bytes,size_t(last-bytes));
    if(diagnosticResourceRevision_&&diagnosticStrings_.size()<16384&&out.size()+1<=8u*1024u*1024u-diagnosticStringBytes_){
     auto inserted=diagnosticStrings_.emplace(address,out);if(inserted.second)diagnosticStringBytes_+=out.size()+1;
    }
    return true;
   }
   if(last)break;out.append(bytes,count);done+=count;
  }
  out.clear();return false;
 }
 bool worldFrameComplete()const{return worldFrame_&&worldComplete_;}
 uint32_t worldFrameSerial()const{return worldFrame_?worldFrame_->key.serial:0;}
 int worldLogicFrame()const{return worldFrame_?worldFrame_->key.frame:-1;}
 worldframe::Token worldFrameToken()const{return worldFrame_;}
 bool imagePath(wchar_t*out,DWORD*size)const{return connection_&&QueryFullProcessImageNameW(connection_->handle,0,out,size);}
 // Keep address-to-storage bindings between observations, never their old
 // values. The first access in a new epoch refills the page from the game.
 // This avoids freeing/allocating thousands of 4 KiB nodes every frame.
 void begin(){dependencyAudit_.poll(GetTickCount());worldMissingReads=worldUnreadableReads=worldInvalidReads=worldFirstMissingAddress=worldLastMissingAddress=0;const auto retired=trimUnderPressure();if(!++epoch_){clearPages();epoch_=1;}emergency_.epoch=0;growthBlocked_=failedTrackingBlocked_=false;failedPages_.clear();reads=errors=pageHits=pageMisses=pageFallbacks=prefetchedPages=prefetchMisses=pageEvictions=pageCurrentEvictions=pageBudgetDenials=pageAllocationFailures=emergencyPageReads=0;pagePressureRetired=uint32_t(retired);lastReadError=0;lastFailedAddress=0;lastFailedSize=0;lastBytesRead=0;lastRegionState=lastRegionProtect=0;lastRegionQueried=false;lastRegionQueryError=0;}
 size_t cachedPageStorage()const{return pages_.size();}
 size_t pageBufferAllocations()const{return pageAllocations_;}
 // Adjacent actor pages enter this epoch in one bounded RPM call. A failed
 // speculative span poisons no page: normal per-page/field fallback remains.
 void prefetch(const std::vector<uint32_t>&addresses,size_t span,readfallback::Location location=readfallback::Location::current()){
  if(worldFrame_||publicationOnly_)return; // Producer already owns the physical read set.
  if(!canRead()||!span||span>4096)return;auto&wanted=prefetchPages_;wanted.clear();
  const size_t count=std::min<size_t>(addresses.size(),65536);wanted.reserve(count*2);
  for(size_t index=0;index<count;++index){uint32_t p=addresses[index];if(p<0x10000||uint64_t(p)+span>0x80000000ull)continue;
   for(uint32_t page=p&~4095u;uint64_t(page)<uint64_t(p)+span;page+=4096){auto it=pages_.find(page);if(it==pages_.end()||it->second.epoch!=epoch_)wanted.push_back(page);}
  }
  std::sort(wanted.begin(),wanted.end());wanted.erase(std::unique(wanted.begin(),wanted.end()),wanted.end());
  // Bound remote work after de-duplication. Packed Cells share many pages;
  // counting their duplicate addresses used to stop half a chunk early.
  if(wanted.size()>4096)wanted.resize(4096);
  std::array<unsigned char,65536> bytes;
  for(size_t first=0;first<wanted.size();){
   if(growthBlocked_&&pages_.empty())break;
   size_t end=first+1;while(end<wanted.size()&&end-first<16&&wanted[end]==wanted[end-1]+4096)++end;
   if(growthBlocked_&&end-first>pages_.size())end=first+pages_.size();
   // Isolated pages are already optimal in the ordinary lazy reader.
   if(end-first>1){SIZE_T got=0;++reads;size_t n=(end-first)*4096;
    const bool ok=ReadProcessMemory(connection_->handle,(void*)(uintptr_t)wanted[first],bytes.data(),n,&got)&&got==n;
    recordRemote(RemoteReadSource::Prefetch,readfallback::Cause::Prefetch,location,n,ok);
    if(ok){
     for(size_t i=first;i<end;++i){auto found=storage(wanted[i]);if(found==pages_.end())continue;auto&cached=found->second;std::memcpy(cached.bytes.data(),bytes.data()+(i-first)*4096,4096);current(cached);++prefetchedPages;}
    }else ++prefetchMisses;
   }first=end;
  }
 }
 bool read(uint32_t address,void*out,size_t size,readfallback::Location location=readfallback::Location::current()){
  if(worldFrame_)return frameRead(address,out,size,false,location);
  if(publicationOnly_){audit(displayaudit::Reason::Unbound,address,size,location);return false;}
  if(!canRead()||!out||address<0x10000||!size||size>4*1024*1024||uint64_t(address)+size>0x80000000ull){
   ++errors;lastReadError=!valid()?ERROR_INVALID_HANDLE:!canRead()?ERROR_ACCESS_DENIED:ERROR_INVALID_PARAMETER;
   lastFailedAddress=address;lastFailedSize=size;lastBytesRead=0;lastRegionQueried=false;return false;
  }
  const uint32_t page=address&~4095u;
  if(size<=4096){
   if(const auto*first=cachedPage(page,location)){
    const size_t part=std::min<size_t>(size,4096-(address&4095));
    std::memcpy(out,first->bytes.data()+(address&4095),part);
    if(part==size)return true;
    // A <=4 KiB object block may straddle two prefetched pages. Copy the
    // first before looking up the next: bounded storage may evict it.
    if(const auto*second=cachedPage(page+4096,location)){
     std::memcpy(static_cast<unsigned char*>(out)+part,second->bytes.data(),size-part);return true;
    }
   }
   ++pageFallbacks;
  }
  return readLiveClassified(address,out,size,RemoteReadSource::Fresh,
    size<=4096?readfallback::Cause::PageCacheFallback:readfallback::Cause::LargeUncachedRead,location);
 }
 // Immediate dynamic fields bypass page caching. Preserve the cursor's existing
 // 32 MiB resource limit, without increasing the normal cached read limit.
 bool readFresh(uint32_t address,void*out,size_t size,readfallback::Location location=readfallback::Location::current()){
  if(worldFrame_)return frameRead(address,out,size,false,location);
  return readLiveClassified(address,out,size,RemoteReadSource::Fresh,readfallback::Cause::NoWorldScope,location);
 }
 bool readOptional(uint32_t address,void*out,size_t size,readfallback::Location location=readfallback::Location::current()){
  return worldFrame_?frameRead(address,out,size,true,location):read(address,out,size,location);
 }
 // Explicit non-sample domain: current permission/UI guards and immutable
 // resource decoders. World consumers never use this as a missing-page fallback.
 bool readLive(uint32_t address,void*out,size_t size,readfallback::Location location=readfallback::Location::current()){
  return readLiveClassified(address,out,size,RemoteReadSource::ExplicitLive,readfallback::Cause::ExplicitLive,location);
 }
private:
 bool readLiveClassified(uint32_t address,void*out,size_t size,RemoteReadSource source,readfallback::Cause cause,readfallback::Location location){
  if(publicationOnly_){audit(displayaudit::Reason::BlockedRemote,address,size,location);return false;}
  if(!canRead()||!out||address<0x10000||!size||size>32*1024*1024||uint64_t(address)+size>0x80000000ull){
   ++errors;lastReadError=!valid()?ERROR_INVALID_HANDLE:!canRead()?ERROR_ACCESS_DENIED:ERROR_INVALID_PARAMETER;
   lastFailedAddress=address;lastFailedSize=size;lastBytesRead=0;lastRegionQueried=false;return false;
  }
  SIZE_T got=0;++reads;
  BOOL success=ReadProcessMemory(connection_->handle,(void*)(uintptr_t)address,out,size,&got);
  DWORD error=success?ERROR_SUCCESS:GetLastError();
  bool ok=success&&got==size;
  recordRemote(source,cause,location,size,ok);
  if(!ok){
   ++errors;lastReadError=error?error:ERROR_PARTIAL_COPY;
   lastFailedAddress=address;lastFailedSize=size;lastBytesRead=got;
   MEMORY_BASIC_INFORMATION mbi{};
   // The region-query privilege is optional, acquired only after a failed
   // read. A denied diagnostic handle must never make VM_READ unusable.
   if(!query_&&alive()){query_=OpenProcess(PROCESS_QUERY_INFORMATION,FALSE,pid());
    if(!query_)lastRegionQueryError=GetLastError();}
   lastRegionQueried=query_&&VirtualQueryEx(query_,(void*)(uintptr_t)address,&mbi,sizeof(mbi))==sizeof(mbi);
   if(!lastRegionQueried)lastRegionQueryError=query_?GetLastError():(lastRegionQueryError?lastRegionQueryError:ERROR_ACCESS_DENIED);
   lastRegionState=lastRegionQueried?mbi.State:0;
   lastRegionProtect=lastRegionQueried?mbi.Protect:0;
  }
  return ok;
 }
public:
 template<class T>T get(uint32_t address,T fallback={}){T v{};return read(address,&v,sizeof v)?v:fallback;}
};
class WorldFrameScope {
 ProcessReader&reader_;worldframe::Token previous_;bool previousComplete_=true,bound_=false;
public:
 WorldFrameScope(ProcessReader&reader,uint32_t match,worldframe::Token token={}):reader_(reader),previous_(reader.worldFrameToken()),previousComplete_(!previous_||reader.worldFrameComplete()),bound_(reader.beginWorldFrame(match,std::move(token))){}
 ~WorldFrameScope(){
  const bool sameSource=previous_&&reader_.worldFrameToken()==previous_;
  const bool restoreComplete=previousComplete_&&(!sameSource||reader_.worldFrameComplete());
  reader_.endWorldFrame();if(previous_){const uint32_t match=previous_->key.match;reader_.beginWorldFrame(match,std::move(previous_));if(!restoreComplete)reader_.markWorldIncomplete();}
 }
 explicit operator bool()const{return bound_;}
 bool complete()const{return bound_&&reader_.worldFrameComplete();}
 WorldFrameScope(const WorldFrameScope&)=delete;WorldFrameScope&operator=(const WorldFrameScope&)=delete;
};
struct ReadView {ProcessReader*reader;bool operator()(uint32_t p,void*out,size_t n)const{return reader->read(p,out,n);}};
struct NoResolve {uint32_t operator()(uint32_t)const{return 0;}};
}

