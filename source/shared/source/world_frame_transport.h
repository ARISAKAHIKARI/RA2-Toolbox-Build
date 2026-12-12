#pragma once
#include "world_frame.h"
#include "world_frame_pool.h"
#include "immutable_payload_copy.h"
#include "world_frame_visual.h"
#include "../../external_reader/source/main_viewport.h"
#include "../../external_reader/source/factory_progress.h"
#include "../../external_reader/source/map_bounds.h"
#include "../../external_reader/source/prepared_display.h"
#include <windows.h>
#include <mutex>
#include <chrono>
#include <map>
#include <unordered_map>

namespace worldframe {
constexpr uint32_t Magic=0x57465231u,TransportVersion=22,DataMagic=0x57464440u;
constexpr LONG CommandSlots=2,DisplaySlots=3;
enum class DisplayReadState : unsigned {
 NotRequested,Ready,ChannelUnavailable,NoSlot,PublicationRace,BadHeader,WrongWorld,ProfileMismatch,
 MappingUnavailable,ImportFailed,ObservationRejected,Count
};
inline const wchar_t* displayReadName(DisplayReadState state){
 constexpr const wchar_t* names[]={L"not-requested",L"ready",L"channel-unavailable",L"no-slot",L"publication-race",
  L"bad-header",L"wrong-world",L"profile-mismatch",L"mapping-unavailable",L"import-failed",L"observation-rejected"};
 static_assert(sizeof names/sizeof names[0]==unsigned(DisplayReadState::Count));
 return names[unsigned(state)];
}

struct DataRef {uint32_t capacity=0,allocation=0;};
struct Slot {
 volatile LONG seq=0;uint32_t count=0;Key key{};Counters counters{};
 DataRef data{},baseData{};
 uint32_t dynamicCount=0,baseCount=0;
};
struct ViewportFrame {
 Key world{};
 external::mainview::View view{};
 external::display::State display{};
 external::mainview::ReadStatus status=external::mainview::ReadStatus::NotAttempted;
 external::mapbounds::Bounds bounds{};
 nativeviewportprojection::Rect radar{};
 bool radarReady=false;
 external::childoverlay::Sample children{};
 external::production::Progress productionProgress{};
 // Passive native tool cursor observations; never a click permit.
 bool offlineToolsReadable=false,offlineCursorReadable=false;
 uint8_t offlineTools[5]{};uint32_t offlineCursorState[2]{};
};
struct ViewportSlot {volatile LONG seq=0;ViewportFrame frame{};};
// Host-local view of the already published viewport slot. No wire/layout
// change, no tactical payload import, no game read or demand renewal.
struct CameraObservation {
 Key world{};external::mainview::View view{};external::display::State display{};
 external::mainview::ReadStatus status=external::mainview::ReadStatus::NotAttempted;
 nativeviewportprojection::Rect radar{};bool radarReady=false;uint64_t stamp=0;
};
enum class CameraRead {Pending,Ready,Retired};
// Independent single-writer diagnostic records; never used for admission.
enum class DisplayStage:uint32_t {Idle,Boundary,Options,Hidden,ViewportPending,Sampling,Cancelled,World,Budget,Model,Graph,Transport,Ready};
inline const wchar_t* displayStageName(DisplayStage s){
 constexpr const wchar_t*names[]={L"idle",L"boundary",L"options",L"hidden",L"viewport-pending",L"sampling",L"cancelled",L"world",L"budget",L"model",L"graph",L"transport",L"ready"};
 const auto n=uint32_t(s);return n<sizeof names/sizeof names[0]?names[n]:L"unknown";
}
struct DisplayHealth {
 uint32_t match=0,connectionLow=0,connectionHigh=0,updated=0,firstAttempt=0,lastSuccess=0;
 uint32_t attempts=0,captured=0,published=0,failures=0,consecutive=0,maxConsecutive=0,maxGapMs=0,blocked=0;
 DisplayStage stage=DisplayStage::Idle;
 uint32_t calls=0,readBytes=0,pages=0,captureMs=0,modelMs=0,publishMs=0,budgetLevel=0;
 uint32_t missingGroups=0,firstModelReadFailure=0,profile=0;
 int32_t frame=-1;
 // Scene diagnostics only; never used for admission.
 uint32_t sceneWorkMs=0,scenePeriodMs=0,artBudgetMs=0,artLoadMs=0,artVerifyMs=0;
 uint32_t artPasses=0,artOverruns=0,artMaxMs=0,artLoadTotalMs=0,artVerifyTotalMs=0;
 void finish(DisplayStage result,uint32_t now){
  stage=result;updated=now;
  if(result==DisplayStage::Ready){++published;consecutive=0;lastSuccess=now;}
  else{++failures;++consecutive;maxConsecutive=std::max(maxConsecutive,consecutive);}
 }
};
// Host-local counters, not part of the mapped transport.
struct DisplayImportStats {
 uint32_t match=0,attempts=0,accepted=0,races=0,lastUs=0,maxUs=0;
 uint64_t totalUs=0,bytes=0,baseBytes=0,deltaBytes=0,sharedPages=0,dynamicPages=0;
 uint32_t baseImports=0,baseReused=0,deltaReused=0,baseGrowths=0,deltaGrowths=0;
 uint64_t baseGrowthBytes=0,deltaGrowthBytes=0;
 uint64_t reuseHits=0,preflightRejects=0,discardedImportBytes=0,dynamicSharedPages=0,dynamicSavedBytes=0;
 uint64_t tacticalPayloadBytes=0,tacticalWriteBytes=0,tacticalReuseHits=0;
};
struct DisplayHealthSlot {volatile LONG seq=0;DisplayHealth value{};};
struct Channel {
 uint32_t magic=0,version=0,bytes=0,pid=0,owner=0;
 volatile LONG active=-1;volatile uint32_t heartbeat=0;
 volatile LONG connectionSeq=0;uint32_t connectionLow=0,connectionHigh=0;volatile uint32_t demandMask=0;
 volatile LONG observationSeq=0;Key observed{};uint32_t observedTick=0;
 volatile LONG demandSeq=0;uint32_t demandCount=0,demandRevision=0;
 volatile uint32_t publishFailures=0,publishError=0,publishSystemError=0;
 uint32_t demands[MaxPages];Slot slots[2];
 // Independently leased display capture profile. Never included in command demandMask.
 volatile uint32_t displayDemandMask=0;
 volatile LONG displayActive=-1;Slot displaySlots[DisplaySlots];
 volatile LONG tacticalActive=-1;Slot tacticalSlots[DisplaySlots];
 volatile uint32_t sceneDemandMask=0,tacticalDemandMask=0;
 volatile LONG viewportActive=-1;ViewportSlot viewportSlots[DisplaySlots];
 volatile LONG displayOptionsSeq=0;external::presentation::Options displayOptions{};
 // Single display producer announces an in-flight observation. Host never
 // waits for the producer.
 volatile LONG displayCaptureSeq=0;Key displayCapture{};
 volatile LONG tacticalCaptureSeq=0;Key tacticalCapture{};
 DisplayHealthSlot displayHealth[2];
};
// The 32-bit game maps only this small control object until a real publication
// needs payload storage. Each payload buffer grows geometrically and is reused
// only while inactive; readers own mapping handles until their copy completes.
struct DataHeader {
 uint32_t magic=0,version=0,bytes=0,capacity=0;
 uint32_t pid=0,owner=0,slot=0,allocation=0;
 uint32_t generationLow=0,generationHigh=0,connectionLow=0,connectionHigh=0;
 uint32_t tactical=0,reserved[3]{};
};
static_assert(sizeof(Channel)<128u*1024u,"small world control mapping");
static_assert(sizeof(DataHeader)==64&&sizeof(DataHeader)%alignof(Page)==0,"world data wire alignment");
static_assert(!(MaxPages&(MaxPages-1))&&sizeof(DataHeader)+size_t(MaxPages)*sizeof(Page)<0x7fffffffu,"bounded geometric data mapping");
inline bool dataCapacity(uint32_t n){return n&&n<=MaxPages&&!(n&(n-1));}
inline uint32_t grownCapacity(uint32_t needed){if(!needed||needed>MaxPages)return 0;uint32_t n=1;while(n<needed)n*=2;return n;}
inline bool displayPayloadSlot(uint32_t slot){return slot>=CommandSlots&&slot<CommandSlots+2*DisplaySlots;}
inline uint32_t sharedBaseSlot(bool tactical){return CommandSlots+2*DisplaySlots+(tactical?1u:0u);}
inline uint32_t dataBytes(uint32_t capacity,uint32_t slot=0){
 return dataCapacity(capacity)?uint32_t(sizeof(DataHeader)+size_t(capacity)*sizeof(Page)+
   (displayPayloadSlot(slot)?sizeof(external::presentation::Tactical)+sizeof(SharedPageMask):0)):0;
}
inline bool sameData(const DataRef&a,const DataRef&b){return a.capacity==b.capacity&&a.allocation==b.allocation;}
inline void appendNumber(wchar_t*out,size_t&i,uint32_t n){wchar_t digits[10];unsigned at=0;do{digits[at++]=wchar_t(L'0'+n%10);n/=10;}while(n);while(at)out[i++]=digits[--at];}
inline void name(wchar_t*out,uint32_t pid,uint32_t owner){
 const wchar_t*prefix=L"Local\\RA2WorldFrame_v022_";size_t i=0;while(*prefix)out[i++]=*prefix++;
 appendNumber(out,i,pid);out[i++]=L'_';appendNumber(out,i,owner);out[i]=0;
}
inline void notificationName(wchar_t*out,uint32_t pid,uint32_t owner,uint64_t connection){
 const wchar_t*prefix=L"Local\\RA2WorldReady_v022";size_t i=0;while(*prefix)out[i++]=*prefix++;
 for(uint32_t n:{pid,owner,uint32_t(connection),uint32_t(connection>>32)}){out[i++]=L'_';appendNumber(out,i,n);}out[i]=0;
}
inline void dataName(wchar_t*out,const Key&key,uint32_t slot,uint32_t allocation){
 const wchar_t*prefix=L"Local\\RA2WorldData_v022";size_t i=0;while(*prefix)out[i++]=*prefix++;
 for(uint32_t n:{key.pid,key.owner,key.generationLow,key.generationHigh,key.connectionLow,key.connectionHigh,slot,allocation}){out[i++]=L'_';appendNumber(out,i,n);}out[i]=0;
}
inline bool valid(const Channel*c,uint32_t pid,uint32_t owner){return c&&c->magic==Magic&&c->version==TransportVersion&&c->bytes==sizeof(Channel)&&c->pid==pid&&c->owner==owner;}
inline bool connectionMatches(const Channel*c,uint32_t low,uint32_t high){
 if(!c)return false;const LONG seq=c->connectionSeq;if(seq&1)return false;MemoryBarrier();
 const bool same=c->connectionLow==low&&c->connectionHigh==high;MemoryBarrier();return same&&seq==c->connectionSeq;
}
inline bool validData(const DataHeader*h,const Key&key,uint32_t slot,const DataRef&ref){
 return h&&ref.allocation&&dataCapacity(ref.capacity)&&h->magic==DataMagic&&h->version==TransportVersion&&
  h->bytes==dataBytes(ref.capacity,slot)&&h->capacity==ref.capacity&&h->pid==key.pid&&h->owner==key.owner&&h->slot==slot&&h->allocation==ref.allocation&&
  h->generationLow==key.generationLow&&h->generationHigh==key.generationHigh&&h->connectionLow==key.connectionLow&&h->connectionHigh==key.connectionHigh;
}
enum class PublishError:uint32_t {None,Capacity,CreateMapping,MapView,NameCollision,Identity};
class DataView {
 HANDLE mapping_=nullptr;DataHeader*view_=nullptr;
public:
 DataView()=default;~DataView(){close();}DataView(const DataView&)=delete;DataView&operator=(const DataView&)=delete;
 void close(){if(view_)UnmapViewOfFile(view_);view_=nullptr;if(mapping_)CloseHandle(mapping_);mapping_=nullptr;}
 void swap(DataView&other){std::swap(mapping_,other.mapping_);std::swap(view_,other.view_);}
 DataRef ref()const{return view_?DataRef{view_->capacity,view_->allocation}:DataRef{};}
 bool matches(const Key&key,uint32_t slot,const DataRef&ref)const{return validData(view_,key,slot,ref);}
 const Page*pages()const{return view_?reinterpret_cast<const Page*>(reinterpret_cast<const uint8_t*>(view_)+sizeof(DataHeader)):nullptr;}
 Page*pages(){return view_?reinterpret_cast<Page*>(reinterpret_cast<uint8_t*>(view_)+sizeof(DataHeader)):nullptr;}
 const external::presentation::Tactical* tactical()const{
  return view_->tactical==1?reinterpret_cast<const external::presentation::Tactical*>(pages()+view_->capacity):nullptr;
 }
 void getSharedMask(SharedPageMask&out)const{
  std::memcpy(out.data(),reinterpret_cast<const uint8_t*>(pages()+view_->capacity)+sizeof(external::presentation::Tactical),sizeof out);
 }
 void setSharedMask(const SharedPageMask&mask){
  std::memcpy(reinterpret_cast<uint8_t*>(pages()+view_->capacity)+sizeof(external::presentation::Tactical),mask.data(),sizeof mask);
 }
 void setTactical(const external::presentation::Tactical*frame){
  const bool initialized=view_->tactical==1;
  // The writer owns the inactive slot, with its sequence already odd.
  if(frame)copyChangedPayload(pages()+view_->capacity,frame,sizeof(*frame),initialized);
  view_->tactical=frame?1:0;
 }
 bool open(const Key&key,uint32_t slot,const DataRef&ref){
  if(matches(key,slot,ref))return true;
  if(!ref.allocation||!dataCapacity(ref.capacity))return false;
  DataView next;wchar_t path[160];dataName(path,key,slot,ref.allocation);
  next.mapping_=OpenFileMappingW(FILE_MAP_READ,FALSE,path);if(!next.mapping_)return false;
  next.view_=static_cast<DataHeader*>(MapViewOfFile(next.mapping_,FILE_MAP_READ,0,0,dataBytes(ref.capacity,slot)));
  if(!next.matches(key,slot,ref))return false;swap(next);return true;
 }
 PublishError create(const Key&key,uint32_t slot,uint32_t capacity){
  if(!dataCapacity(capacity))return PublishError::Capacity;
  // Shared by producer instances in this module; a name collision is never
  // permission to overwrite another still-pinned allocation.
  static volatile LONG nextAllocation=0;
  for(unsigned attempt=0;attempt<8;++attempt){
   const uint32_t allocation=uint32_t(InterlockedIncrement(&nextAllocation));if(!allocation)continue;
   wchar_t path[160];dataName(path,key,slot,allocation);DataView next;
   next.mapping_=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,dataBytes(capacity,slot),path);
   if(!next.mapping_)return PublishError::CreateMapping;
   if(GetLastError()==ERROR_ALREADY_EXISTS)continue;
   next.view_=static_cast<DataHeader*>(MapViewOfFile(next.mapping_,FILE_MAP_ALL_ACCESS,0,0,dataBytes(capacity,slot)));
   if(!next.view_)return PublishError::MapView;
   auto&h=*next.view_;h.version=TransportVersion;h.bytes=dataBytes(capacity,slot);h.capacity=capacity;h.pid=key.pid;h.owner=key.owner;h.slot=slot;h.allocation=allocation;
   h.generationLow=key.generationLow;h.generationHigh=key.generationHigh;h.connectionLow=key.connectionLow;h.connectionHigh=key.connectionHigh;
   MemoryBarrier();h.magic=DataMagic;swap(next);return PublishError::None;
  }return PublishError::NameCollision;
 }
};

// One client and one local immutable copy per process, shared by every Host
// reader. Long render jobs retain their exact source token while Runtime is
// already producing later frames. Neither process waits for a reader lease.
class Client {
 // Connection initialization, subscriptions and heartbeat use the short control lock.
 // A successfully opened mapping remains owned by this Client until destruction.
 // Each importer has its own lock; no bulk copy may hold the control lock.
 std::mutex mutex_,commandImportMutex_;HANDLE mapping_=nullptr;Channel*channel_=nullptr;
 std::mutex visualMutex_;VisualCache visuals_;
 std::shared_ptr<void> notification_;
 uint32_t pid_=0,owner_=0;Token latest_;uint32_t copiedSerial_=0;
 // Pool only dead publications' storage, never their shared/weak identity.
 // Full pools allocate normally; no wait for a reader or dropped publication.
 std::shared_ptr<SnapshotPool> copies_;
 std::array<DataView,CommandSlots>data_;DataRef copiedData_{};LONG copiedSlot_=-1;
 uint64_t generation_=0;
 // Display imports never displace the immutable command token or mappings.
 // Reuse large fixed-capacity tactical payload storage only after the last
 // reader has released it. Every publication still gets a fresh owner.
 class TacticalPool {
  using Payload=external::presentation::Tactical;
  std::array<std::atomic<Payload*>,3> idle_{};
  Payload* take(bool&reused){for(auto&slot:idle_)if(auto*p=slot.exchange(nullptr,std::memory_order_acquire)){reused=true;return p;}reused=false;return new Payload;}
  void give(Payload*p)noexcept{for(auto&slot:idle_){Payload*empty=nullptr;if(slot.compare_exchange_strong(empty,p,std::memory_order_release,std::memory_order_relaxed))return;}delete p;}
  struct Return {std::shared_ptr<TacticalPool> pool;void operator()(Payload*p)noexcept{auto owner=std::move(pool);owner->give(p);}};
 public:
  TacticalPool(){for(auto&slot:idle_)slot.store(nullptr,std::memory_order_relaxed);}
  ~TacticalPool(){for(auto&slot:idle_)delete slot.exchange(nullptr,std::memory_order_acquire);}
  static std::shared_ptr<Payload> acquire(std::shared_ptr<TacticalPool>pool,bool&reused){auto*p=pool->take(reused);return std::shared_ptr<Payload>(p,Return{std::move(pool)});}
 };
 struct DisplayCopy {std::mutex importMutex;Token latest;std::array<DataView,DisplaySlots>data;std::shared_ptr<SnapshotPool>copies,baseCopies;std::shared_ptr<TacticalPool> tacticalCopies;Token staticBase,dynamicAnchor;unsigned anchorUses=0;DataRef baseRef{},ref{};LONG slot=-1;DisplayImportStats stats{};Key statsWorld{};};
 DisplayCopy displayCopy_,tacticalCopy_;
 struct Lease {
  std::array<uint32_t,7>ticks{};uint32_t used=0;
  uint32_t displayAt=0,controlAt=0;
  std::array<uint32_t,17>displayTicks{},tacticalTicks{};uint32_t displayUsed=0,tacticalUsed=0;
  bool everDisplay=false,everControl=false;
 };std::unordered_map<uintptr_t,Lease>leases_;
 std::unordered_map<uint32_t,uint32_t> wanted_;uint32_t publishedAt_=0,prunedAt_=0;
 uint32_t expiryCheckedAt_=0,expiryAfter_=0;
 uint32_t demandCheckedAt_=0,demandAfter_=0;bool demandDirty_=true;
 bool wantedDirty_=false,havePublished_=false,havePruned_=false;
 void pruneRequests(uint32_t now,bool immediate=false){
  if(!immediate&&havePruned_&&uint32_t(now-prunedAt_)<2)return;
  // Successful-reader maintenance keeps the 2 ms clock. Incomplete reads
  // may need expired capacity immediately; the expiry deadline still skips
  // full-table walks when no entry can expire.
  prunedAt_=now;havePruned_=true;
  if(uint32_t(now-expiryCheckedAt_)<expiryAfter_)return;
  uint32_t next=251;
  for(auto it=wanted_.begin();it!=wanted_.end();){const uint32_t age=uint32_t(now-it->second);
   if(age>250){it=wanted_.erase(it);wantedDirty_=true;}
   else{const uint32_t remaining=251-age;if(remaining<next)next=remaining;++it;}
  }
  // Renewals only delay expiry. New entries receive 251 ms, so neither can
  // invalidate this lower bound. Unsigned elapsed time also handles wrap.
  expiryCheckedAt_=now;expiryAfter_=next;
 }
 void publishRequests(uint32_t now,bool immediate=false){
  if(!wantedDirty_||(!immediate&&havePublished_&&uint32_t(now-publishedAt_)<2))return;
  InterlockedIncrement(&channel_->demandSeq);uint32_t count=0;
  for(const auto&entry:wanted_)channel_->demands[count++]=entry.first;
  channel_->demandCount=count;++channel_->demandRevision;MemoryBarrier();InterlockedIncrement(&channel_->demandSeq);
  publishedAt_=now;havePublished_=true;wantedDirty_=false;
 }
 void refreshDemand(uint32_t now){
  // Renewals only postpone an expiry. Until the earliest possible expiry,
  // an unchanged set of requested bits cannot change the aggregate mask.
  if(!demandDirty_&&uint32_t(now-demandCheckedAt_)<demandAfter_)return;
  uint32_t combined=0,displayCombined=0,tacticalCombined=0,next=251;
  bool displayActive=false,controlActive=false;
  for(auto it=leases_.begin();it!=leases_.end();){uint32_t mask=0;
   for(unsigned bit=0;bit<it->second.ticks.size();++bit)if(it->second.used&(1u<<bit)){
    const uint32_t age=uint32_t(now-it->second.ticks[bit]);
    if(age<=250){mask|=1u<<bit;next=std::min(next,251-age);}
   }
   if(!mask)it=leases_.erase(it);
   else{
    combined|=mask;
    const auto&lease=it->second;
    if(lease.everDisplay&&uint32_t(now-lease.displayAt)<=250){
     displayActive=true;next=std::min(next,251-uint32_t(now-lease.displayAt));
     for(unsigned bit=0;bit<lease.displayTicks.size();++bit)if(lease.displayUsed&(1u<<bit)){
      const uint32_t age=uint32_t(now-lease.displayTicks[bit]);
      if(age<=250){displayCombined|=1u<<bit;next=std::min(next,251-age);}
     }
     for(unsigned bit=0;bit<lease.tacticalTicks.size();++bit)if(lease.tacticalUsed&(1u<<bit)){
      const uint32_t age=uint32_t(now-lease.tacticalTicks[bit]);
      if(age<=250){tacticalCombined|=1u<<bit;next=std::min(next,251-age);}
     }
    }
    if(lease.everControl&&uint32_t(now-lease.controlAt)<=250){
     controlActive=true;next=std::min(next,251-uint32_t(now-lease.controlAt));
    }
    ++it;
   }
  }
  // Display-only demand is intentionally independent of Runtime command demand;
  // Runtime publishes a zero-page boundary and captures the display graph separately.
  channel_->demandMask=combined|
    ((combined==Base&&displayActive&&!controlActive)?HostDisplayOnly:0u);
  channel_->sceneDemandMask=displayCombined;
  channel_->tacticalDemandMask=tacticalCombined;
  channel_->displayDemandMask=displayCombined|tacticalCombined;
  demandCheckedAt_=now;demandAfter_=next;demandDirty_=false;
 }
 void heartbeat(uint32_t now){
  channel_->heartbeat=now;refreshDemand(now);
  // Polling/another remaining reader does not renew an old visual page set.
  // Idle sweeps are bounded; successful request() calls renew individual pages.
  if(wantedDirty_||!havePruned_||uint32_t(now-prunedAt_)>250)pruneRequests(now);
  publishRequests(now);
 }
 bool open(){
  if(channel_)return valid(channel_,pid_,owner_)&&connectionMatches(channel_,uint32_t(generation_),uint32_t(generation_>>32));wchar_t path[100];name(path,pid_,owner_);
  mapping_=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,DWORD(sizeof(Channel)),path);
  if(!mapping_)return false;const bool created=GetLastError()!=ERROR_ALREADY_EXISTS;
  channel_=static_cast<Channel*>(MapViewOfFile(mapping_,FILE_MAP_ALL_ACCESS,0,0,sizeof(Channel)));
  if(channel_&&created){channel_->active=-1;channel_->displayActive=-1;channel_->tacticalActive=-1;channel_->viewportActive=-1;channel_->version=TransportVersion;channel_->bytes=sizeof(Channel);channel_->pid=pid_;channel_->owner=owner_;MemoryBarrier();channel_->magic=Magic;}
  if(!valid(channel_,pid_,owner_)){close();return false;}
  if(created||channel_->connectionLow!=uint32_t(generation_)||channel_->connectionHigh!=uint32_t(generation_>>32)){
   InterlockedIncrement(&channel_->connectionSeq);InterlockedExchange(&channel_->active,-1);InterlockedExchange(&channel_->displayActive,-1);InterlockedExchange(&channel_->tacticalActive,-1);InterlockedExchange(&channel_->viewportActive,-1);
   channel_->connectionLow=uint32_t(generation_);channel_->connectionHigh=uint32_t(generation_>>32);
   channel_->demandCount=0;channel_->demandRevision=0;channel_->demandMask=0;channel_->displayDemandMask=0;channel_->sceneDemandMask=0;channel_->tacticalDemandMask=0;
   MemoryBarrier();InterlockedIncrement(&channel_->connectionSeq);
  }
  // A fresh Client may reopen a control mapping still owned by Server after
  // the last local reader closed. Its predecessor's demands are not its own.
  InterlockedIncrement(&channel_->demandSeq);channel_->demandCount=0;++channel_->demandRevision;
  MemoryBarrier();InterlockedIncrement(&channel_->demandSeq);channel_->demandMask=0;channel_->displayDemandMask=0;channel_->sceneDemandMask=0;channel_->tacticalDemandMask=0;
  InterlockedIncrement(&channel_->displayOptionsSeq);channel_->displayOptions={};MemoryBarrier();InterlockedIncrement(&channel_->displayOptionsSeq);
  wantedDirty_=!wanted_.empty();havePublished_=havePruned_=false;expiryAfter_=0;demandDirty_=true;demandAfter_=0;return true;
 }
 void clearCopy(){latest_.reset();if(copies_)copies_->clear();copies_.reset();copiedSerial_=0;copiedSlot_=-1;copiedData_={};for(auto&view:data_)view.close();}
 static void clearDisplayCopy(DisplayCopy&copy){copy.latest.reset();copy.staticBase.reset();copy.dynamicAnchor.reset();copy.anchorUses=0;if(copy.copies)copy.copies->clear();if(copy.baseCopies)copy.baseCopies->clear();copy.copies.reset();copy.baseCopies.reset();copy.tacticalCopies.reset();copy.baseRef={};copy.slot=-1;copy.ref={};for(auto&view:copy.data)view.close();}
 void clearDisplayCopy(){clearDisplayCopy(displayCopy_);clearDisplayCopy(tacticalCopy_);}
 void close(){clearCopy();clearDisplayCopy();notification_.reset();if(channel_)UnmapViewOfFile(channel_);channel_=nullptr;if(mapping_)CloseHandle(mapping_);mapping_=nullptr;}
 bool acceptsObservedKey(const Key&key,uint32_t now)const{
  if(!valid(channel_,pid_,owner_))return false;
  for(unsigned retry=0;retry<2;++retry){
   const bool display=displayGraphSource(key);
   const volatile LONG&activeSlot=display?(tacticalDisplaySource(key)?channel_->tacticalActive:channel_->displayActive):channel_->active;
   const LONG active=activeSlot,seq=channel_->observationSeq;
   // The Host owns the immutable display copy; slot turnover is not a
   // world retirement. Native command admission remains unchanged.
   if(!display&&(active<0||active>=CommandSlots))return false;if(seq&1)continue;
   MemoryBarrier();const Key observed=channel_->observed;const uint32_t tick=channel_->observedTick;MemoryBarrier();
   // New display publication cannot revoke a locally copied token.
   if(seq!=channel_->observationSeq||(!display&&active!=activeSlot))continue;
   return connectionMatches(channel_,uint32_t(generation_),uint32_t(generation_>>32))&&tick&&(display||uint32_t(now-tick)<=1000)&&key.sameWorld(observed)&&
    key.connectionLow==uint32_t(generation_)&&key.connectionHigh==uint32_t(generation_>>32)&&
    (display||(key.frame<=observed.frame&&(uint32_t(now-key.tick)<=500||key.frame==observed.frame)));
  }return false;
 }
 bool acceptsObserved(const Token&token,uint32_t now)const{return token&&acceptsObservedKey(token->key,now);}
 bool observesViewport(const Key&world)const{
  const LONG seq=channel_->observationSeq;if(seq&1)return false;
  MemoryBarrier();const Key observed=channel_->observed;const auto tick=channel_->observedTick;MemoryBarrier();
  return tick&&seq==channel_->observationSeq&&world.sameWorld(observed)&&world.frame>=0&&
   connectionMatches(channel_,world.connectionLow,world.connectionHigh);
 }
public:
 explicit Client(uint32_t pid,uint64_t generation):pid_(pid),owner_(GetCurrentProcessId()),generation_(generation){}
 ~Client(){close();}Client(const Client&)=delete;Client&operator=(const Client&)=delete;
 // Only the main observation worker waits on this auto-reset event. All
 // consumers still share immutable tokens and validate their own identities.
 // Server creates the event: old runtimes/creation failure keep the bounded
 // polling fallback instead of silently dropping to the maintenance rate.
 std::shared_ptr<void> publicationSignal(){
  std::lock_guard<std::mutex>lock(mutex_);
  if(!valid(channel_,pid_,owner_)||!connectionMatches(channel_,uint32_t(generation_),uint32_t(generation_>>32)))return {};
  if(!notification_){wchar_t path[100];notificationName(path,pid_,owner_,generation_);
   if(HANDLE event=OpenEventW(SYNCHRONIZE,FALSE,path))notification_=std::shared_ptr<void>(event,[](void*h){CloseHandle(h);});}
  return notification_;
 }
 // Cheap duplicate observation: no mapping/import, subscription scan or
 // heartbeat renewal. The caller must periodically take the ordinary path.
 // Read both publication and observation seqlocks: a retired/replaced world
 // must never be hidden merely because a retained token has the same serial.
 bool unchanged(const Token&token,uint32_t now){
  std::unique_lock<std::mutex> control(mutex_);
  if(!valid(channel_,pid_,owner_))return false;
  control.unlock(); // stable mapping; no lane lock while holding control
  if(token&&displayGraphSource(token->key)){
   if(!valid(channel_,pid_,owner_))return false;
   const bool tactical=tacticalDisplaySource(token->key);auto&copy=tactical?tacticalCopy_:displayCopy_;
   std::unique_lock<std::mutex> lane(copy.importMutex,std::try_to_lock);
   if(!lane.owns_lock())return false;
   if(token!=copy.latest)return false;
   const auto&activeSlot=tactical?channel_->tacticalActive:channel_->displayActive;
   const auto*slots=tactical?channel_->tacticalSlots:channel_->displaySlots;
   const LONG active=activeSlot;if(active<0||active>=DisplaySlots||active!=copy.slot)return false;
   const auto&s=slots[active];const LONG seq=s.seq;if(seq&1)return false;
   MemoryBarrier();const Key key=s.key;const DataRef ref=s.data;MemoryBarrier();
   return seq==s.seq&&active==activeSlot&&!std::memcmp(&key,&token->key,sizeof key)&&
    sameData(ref,copy.ref)&&acceptsObserved(token,now);
  }
  std::unique_lock<std::mutex> lane(commandImportMutex_,std::try_to_lock);
  if(!lane.owns_lock())return false;
  if(!token||token!=latest_||!valid(channel_,pid_,owner_)||!connectionMatches(channel_,uint32_t(generation_),uint32_t(generation_>>32)))return false;
  const LONG active=channel_->active;if(active<0||active>1||active!=copiedSlot_)return false;
  const auto&s=channel_->slots[active];const LONG seq=s.seq,observedSeq=channel_->observationSeq;if((seq|observedSeq)&1)return false;
  MemoryBarrier();const Key key=s.key,observed=channel_->observed;const uint32_t count=s.count,tick=channel_->observedTick;const DataRef ref=s.data;
  MemoryBarrier();
  return seq==s.seq&&observedSeq==channel_->observationSeq&&active==channel_->active&&
   !std::memcmp(&key,&token->key,sizeof(Key))&&count==token->pages.size()&&sameData(ref,copiedData_)&&
   tick&&key.sameFrame(observed)&&uint32_t(now-tick)<=500&&connectionMatches(channel_,uint32_t(generation_),uint32_t(generation_>>32));
 }
 Token acquire(uint32_t match){
  {std::lock_guard<std::mutex>control(mutex_);if(!open())return {};heartbeat(GetTickCount());}
  std::lock_guard<std::mutex>lane(commandImportMutex_);
  const uint32_t now=GetTickCount();
  for(int retry=0;retry<2;++retry){
   const LONG active=channel_->active;if(active<0||active>1){clearCopy();return {};}
   auto&s=channel_->slots[active];const LONG seq=s.seq;if(seq&1)continue;MemoryBarrier();const Key key=s.key;const uint32_t count=s.count;const DataRef ref=s.data;const Counters stats=s.counters;
   // A torn header is a retry, not evidence of a malformed publication.
   MemoryBarrier();if(seq!=s.seq||active!=channel_->active||!connectionMatches(channel_,uint32_t(generation_),uint32_t(generation_>>32)))continue;
   if(key.pid!=pid_||key.owner!=owner_||!key.match||key.frame<0||count>MaxPages||key.connectionLow!=uint32_t(generation_)||key.connectionHigh!=uint32_t(generation_>>32)||
      (count?(!dataCapacity(ref.capacity)||count>ref.capacity||!ref.allocation):(ref.capacity||ref.allocation)))return {};
   const LONG observedSeq=channel_->observationSeq;if(observedSeq&1)continue;MemoryBarrier();
   const Key observed=channel_->observed;const uint32_t tick=channel_->observedTick;MemoryBarrier();
   if(observedSeq!=channel_->observationSeq)continue;
   if(!tick||uint32_t(now-tick)>500||!key.sameWorld(observed)||key.frame>observed.frame||
      (uint32_t(now-key.tick)>500&&!key.sameFrame(observed)))return {};
   if(match&&key.match!=match)return {};
   if(latest_&&copiedSerial_==key.serial&&latest_->key.sameFrame(key)&&latest_->pages.size()==count&&copiedSlot_==active&&sameData(copiedData_,ref)){
    MemoryBarrier();if(seq==s.seq&&active==channel_->active&&connectionMatches(channel_,uint32_t(generation_),uint32_t(generation_>>32))&&acceptsObserved(latest_,now))return latest_;continue;
   }
   if(count&&!data_[active].open(key,uint32_t(active),ref))return {};
   if(!copies_)copies_=std::make_shared<SnapshotPool>();
   auto next=SnapshotPool::acquire(copies_);const bool ok=next->import(key,stats,count?data_[active].pages():nullptr,count);
   MemoryBarrier();if(seq!=s.seq||active!=channel_->active||!connectionMatches(channel_,uint32_t(generation_),uint32_t(generation_>>32)))continue;if(!ok)return {};if(!acceptsObserved(next,now))return {};
   latest_=std::move(next);copiedSerial_=key.serial;copiedSlot_=active;copiedData_=ref;return latest_;
  }
  // Only a publication race may reuse the local immutable token. Stable bad
  // headers/imports still reject above. Never advance its tick or serial.
  return latest_&&(!match||latest_->key.match==match)&&acceptsObserved(latest_,now)?latest_:Token{};
 }
 bool displayRetired(const Token&frame){
  std::lock_guard<std::mutex>lock(mutex_);if(!valid(channel_,pid_,owner_))return true;
  if(!connectionMatches(channel_,frame->key.connectionLow,frame->key.connectionHigh))return true;
  const LONG seq=channel_->observationSeq;if(seq&1)return false;
  MemoryBarrier();const auto world=channel_->observed;const auto tick=channel_->observedTick;
  MemoryBarrier();
  return seq==channel_->observationSeq&&(!tick||!frame->key.sameWorld(world));
 }
 void configureDisplay(const external::presentation::Options&options){
  std::lock_guard<std::mutex>lock(mutex_);
  if(!open())return;
  // The viewport request travels in the same wire structure but changing
  // a child selection must leave unrelated tactical graph reuse intact.
  if(channel_->displayOptions==options&&channel_->displayOptions.children.same(options.children))return;
  InterlockedIncrement(&channel_->displayOptionsSeq);channel_->displayOptions=options;
  MemoryBarrier();InterlockedIncrement(&channel_->displayOptionsSeq);
 }
 bool acquireViewport(uint32_t match,ViewportFrame&out){
  std::lock_guard<std::mutex>lock(mutex_);if(!open())return false;
  for(unsigned retry=0;retry<2;++retry){
   const LONG active=channel_->viewportActive;if(active<0||active>=DisplaySlots)return false;
   const auto&slot=channel_->viewportSlots[active];const LONG seq=slot.seq;if(seq&1)continue;
   MemoryBarrier();const auto frame=slot.frame;MemoryBarrier();if(seq!=slot.seq)continue;
   if((match&&match!=frame.world.match)||!observesViewport(frame.world))return false;
   out=frame;return true;
  }
  return false;
 }
 // The high-rate presentation thread may only read an existing mapping.
 // Busy control/import bookkeeping never stalls the cached camera layer.
 CameraRead tryCamera(const Key&expected,CameraObservation&out){
  std::unique_lock<std::mutex>lock(mutex_,std::try_to_lock);
  if(!lock.owns_lock())return CameraRead::Pending;
  if(!valid(channel_,pid_,owner_)||!connectionMatches(channel_,uint32_t(generation_),uint32_t(generation_>>32)))return CameraRead::Retired;
  const LONG observedSeq=channel_->observationSeq;if(observedSeq&1)return CameraRead::Pending;
  MemoryBarrier();const Key observed=channel_->observed;const auto tick=channel_->observedTick;MemoryBarrier();
  if(observedSeq!=channel_->observationSeq)return CameraRead::Pending;
  if(!tick||!expected.sameWorld(observed))return CameraRead::Retired;
  for(unsigned retry=0;retry<2;++retry){
   const LONG active=channel_->viewportActive;
   if(active<0||active>=DisplaySlots)return CameraRead::Pending;
   const auto&slot=channel_->viewportSlots[active];const LONG seq=slot.seq;if(!seq||(seq&1))continue;
   MemoryBarrier();CameraObservation next;
   next.world=slot.frame.world;next.view=slot.frame.view;next.display=slot.frame.display;next.status=slot.frame.status;
   next.radar=slot.frame.radar;next.radarReady=slot.frame.radarReady;MemoryBarrier();
   if(seq!=slot.seq||active!=channel_->viewportActive)continue;
   if(!expected.sameWorld(next.world)||!observesViewport(next.world))return CameraRead::Pending;
   next.stamp=(uint64_t(active+1)<<32)|uint32_t(seq);out=next;return CameraRead::Ready;
  }
  return CameraRead::Pending;
 }
 // Import into private storage before exposing a frame to a consumer.
 Token acquireDisplay(uint32_t match,uint32_t demand,DisplayReadState*status=nullptr){
  const auto report=[&](DisplayReadState value){if(status)*status=value;};
  if(!visualDemand(demand)){report(DisplayReadState::NotRequested);return {};}
  {std::lock_guard<std::mutex>control(mutex_);if(!open()){report(DisplayReadState::ChannelUnavailable);return {};}heartbeat(GetTickCount());}
  const bool tactical=tacticalDisplayDemand(demand);
  auto&copy=tactical?tacticalCopy_:displayCopy_;
  std::lock_guard<std::mutex>lane(copy.importMutex);
  const uint32_t now=GetTickCount();
  auto&activeSlot=tactical?channel_->tacticalActive:channel_->displayActive;
  const auto*slots=tactical?channel_->tacticalSlots:channel_->displaySlots;
  const uint32_t slotOffset=CommandSlots+(tactical?DisplaySlots:0);
  DisplayReadState failure=DisplayReadState::PublicationRace;
  for(unsigned retry=0;retry<2;++retry){
   const LONG active=activeSlot;
   if(active<0||active>=DisplaySlots){clearDisplayCopy(copy);report(DisplayReadState::NoSlot);return {};}
   const auto&s=slots[active];const LONG seq=s.seq;if(seq&1)continue;
   MemoryBarrier();const Key key=s.key;const uint32_t count=s.count,dynamicCount=s.dynamicCount,baseCount=s.baseCount;const DataRef ref=s.data,baseRef=s.baseData;const Counters stats=s.counters;
   MemoryBarrier();if(seq!=s.seq||active!=activeSlot)continue;
   if(key.pid!=pid_||key.owner!=owner_||!key.match||(match&&key.match!=match)||
      key.connectionLow!=uint32_t(generation_)||key.connectionHigh!=uint32_t(generation_>>32)){
    report(DisplayReadState::WrongWorld);return {};
   }
   if(key.frame<0||!count||count>MaxPages||dynamicCount>count||!dataCapacity(ref.capacity)||dynamicCount>ref.capacity||!ref.allocation||
      (baseCount?(!dataCapacity(baseRef.capacity)||baseCount>baseRef.capacity||!baseRef.allocation||count-dynamicCount>baseCount):(dynamicCount!=count||baseRef.capacity||baseRef.allocation))){
    report(DisplayReadState::BadHeader);return {};
   }
   if(tacticalDisplaySource(key)!=tactical||!displayGraphCovers(key,demand)){report(DisplayReadState::ProfileMismatch);return {};}
   if(copy.latest&&copy.slot==active&&sameData(copy.ref,ref)&&
      !std::memcmp(&copy.latest->key,&key,sizeof key)&&copy.latest->pageCount()==count){
    if(seq==s.seq&&active==activeSlot){
     if(acceptsObserved(copy.latest,now)){++copy.stats.reuseHits;report(DisplayReadState::Ready);return copy.latest;}
     failure=DisplayReadState::ObservationRejected;
    }
    continue;
   }
   // Reject a retired world before mapping and copying its pages.
   // The complete observation proof is still repeated after import.
   if(!acceptsObservedKey(key,now)){
    ++copy.stats.preflightRejects;failure=DisplayReadState::ObservationRejected;continue;
   }
   if(!copy.data[active].open(key,uint32_t(active)+slotOffset,ref)){report(DisplayReadState::MappingUnavailable);return {};}
   if(!copy.copies)copy.copies=std::make_shared<SnapshotPool>();
   if(!copy.statsWorld.sameWorld(key)){copy.stats={};copy.stats.match=key.match;copy.statsWorld=key;}
   const uint64_t bytesBefore=copy.stats.bytes;
   const auto importAt=std::chrono::steady_clock::now();
   ++copy.stats.attempts;copy.stats.bytes+=uint64_t(dynamicCount)*sizeof(Page);
   copy.stats.deltaBytes+=uint64_t(dynamicCount)*sizeof(Page);copy.stats.dynamicPages+=dynamicCount;copy.stats.sharedPages+=count-dynamicCount;
   bool deltaReused=false;auto next=SnapshotPool::acquire(copy.copies,&deltaReused);copy.stats.deltaReused+=deltaReused;
   const auto deltaCapacity=next->pages.capacity();bool ok=false;
   Token anchor;
   if(baseCount&&copy.dynamicAnchor&&copy.dynamicAnchor->key.sameWorld(key)&&copy.anchorUses<32)anchor=copy.dynamicAnchor;
   if(baseCount){
    if(!copy.staticBase||!copy.staticBase->key.sameWorld(key)||!sameData(copy.baseRef,baseRef)||copy.staticBase->pages.size()!=baseCount){
     DataView source;
     if(!source.open(key,sharedBaseSlot(tactical),baseRef)){report(DisplayReadState::MappingUnavailable);return {};}
     if(!copy.baseCopies)copy.baseCopies=std::make_shared<SnapshotPool>();
     bool baseReused=false;auto base=SnapshotPool::acquire(copy.baseCopies,&baseReused);copy.stats.baseReused+=baseReused;
     const auto baseCapacity=base->pages.capacity();
     copy.stats.bytes+=uint64_t(baseCount)*sizeof(Page);copy.stats.baseBytes+=uint64_t(baseCount)*sizeof(Page);++copy.stats.baseImports;
     const bool baseOk=base->import(key,Counters{},source.pages(),baseCount);
     if(base->pages.capacity()>baseCapacity){++copy.stats.baseGrowths;copy.stats.baseGrowthBytes+=uint64_t(base->pages.capacity())*sizeof(Page);}
     if(!baseOk){report(DisplayReadState::ImportFailed);return {};}
     copy.staticBase=std::move(base);copy.baseRef=baseRef;
    }
    SharedPageMask mask{};copy.data[active].getSharedMask(mask);copy.stats.bytes+=sizeof mask;
    ok=next->importDisplay(key,stats,copy.data[active].pages(),dynamicCount,copy.staticBase,mask,count,anchor);
   }else ok=next->import(key,stats,copy.data[active].pages(),count);
   const uint64_t saved=ok?uint64_t(next->dynamicSharedCount())*sizeof(Page):0;
   copy.stats.bytes-=saved;copy.stats.deltaBytes-=saved;
   if(next->pages.capacity()>deltaCapacity){++copy.stats.deltaGrowths;copy.stats.deltaGrowthBytes+=uint64_t(next->pages.capacity())*sizeof(Page);}
   // Do not copy a large tactical payload after the graph already failed.
   MemoryBarrier();
   if(seq!=s.seq){++copy.stats.races;copy.stats.discardedImportBytes+=copy.stats.bytes-bytesBefore;continue;}
   if(!ok){copy.stats.discardedImportBytes+=copy.stats.bytes-bytesBefore;report(DisplayReadState::ImportFailed);return {};}
   if(!acceptsObservedKey(key,GetTickCount())){copy.stats.discardedImportBytes+=copy.stats.bytes-bytesBefore;report(DisplayReadState::ObservationRejected);return {};}
   if(const auto*prepared=copy.data[active].tactical()){
    // An identical presentation payload can share its immutable owner.
    // Check only within the same world, and accept the result only after
    // the existing transport seqlock proves the entire import stable.
    const auto prior=copy.latest&&copy.latest->key.sameWorld(key)?copy.latest->tacticalDisplay:nullptr;
    copy.stats.tacticalPayloadBytes+=sizeof(*prepared);
    if(prior&&!std::memcmp(prior.get(),prepared,sizeof(*prepared))){
     next->tacticalDisplay=prior;++copy.stats.tacticalReuseHits;
    }else{
     if(!copy.tacticalCopies)copy.tacticalCopies=std::make_shared<TacticalPool>();
     bool recycled=false;auto local=TacticalPool::acquire(copy.tacticalCopies,recycled);
     const auto written=copyChangedPayload(local.get(),prepared,sizeof(*local),recycled);
     copy.stats.bytes+=written;copy.stats.tacticalWriteBytes+=written;
     next->tacticalDisplay=std::move(local);
    }
   }
   const auto importUs=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-importAt).count();
   copy.stats.lastUs=uint32_t(importUs);copy.stats.maxUs=std::max(copy.stats.maxUs,copy.stats.lastUs);copy.stats.totalUs+=uint64_t(importUs);
   MemoryBarrier();if(seq!=s.seq){++copy.stats.races;copy.stats.discardedImportBytes+=copy.stats.bytes-bytesBefore;continue;}
   if(!acceptsObserved(next,GetTickCount())){copy.stats.discardedImportBytes+=copy.stats.bytes-bytesBefore;report(DisplayReadState::ObservationRejected);return {};}
   next->visualFrame=key.frame;next->visualTick=key.tick;next->visualSerial=key.serial;
   // Replace the anchor only on an accepted full local delta. Never grow a
   // reference chain: an inefficient anchor is retired for the next import.
   if(baseCount){
    copy.stats.dynamicSharedPages+=next->dynamicSharedCount();copy.stats.dynamicSavedBytes+=saved;
    if(!next->dynamicSharedCount()){copy.dynamicAnchor=next;copy.anchorUses=0;}
    else if(next->dynamicSharedCount()*4<dynamicCount){copy.dynamicAnchor.reset();copy.anchorUses=0;}
    else ++copy.anchorUses;
   }else{copy.dynamicAnchor.reset();copy.anchorUses=0;}
   copy.latest=std::move(next);copy.slot=active;copy.ref=ref;++copy.stats.accepted;
   report(DisplayReadState::Ready);return copy.latest;
  }
  auto fallback=copy.latest&&(!match||copy.latest->key.match==match)&&displayGraphCovers(copy.latest->key,demand)&&acceptsObserved(copy.latest,now)?copy.latest:Token{};
  report(fallback?DisplayReadState::Ready:failure);
  return fallback;
 }
 bool tryDisplayImportStats(bool tactical,DisplayImportStats&out){
  auto&copy=tactical?tacticalCopy_:displayCopy_;
  std::unique_lock<std::mutex>lock(copy.importMutex,std::try_to_lock);
  if(!lock||!copy.stats.attempts)return false;
  out=copy.stats;return true;
 }
 bool displayHealth(bool tactical,DisplayHealth&out){
   std::lock_guard<std::mutex>lock(mutex_);if(!valid(channel_,pid_,owner_))return false;
   const auto&slot=channel_->displayHealth[tactical?1:0];const LONG seq=slot.seq;if(seq&1)return false;
   MemoryBarrier();const auto value=slot.value;MemoryBarrier();
   if(seq!=slot.seq||!value.updated||!connectionMatches(channel_,value.connectionLow,value.connectionHigh)||
      value.connectionLow!=uint32_t(generation_)||value.connectionHigh!=uint32_t(generation_>>32))return false;
   out=value;return true;
  }
  bool displayCapturePending(uint32_t match,uint32_t demand){
  if(!visualDemand(demand))return false;
  std::lock_guard<std::mutex>lock(mutex_);if(!open())return false;
  const uint32_t now=GetTickCount();
  const bool tactical=tacticalDisplayDemand(demand);
  const auto&captureSeq=tactical?channel_->tacticalCaptureSeq:channel_->displayCaptureSeq;
  const LONG seq=captureSeq,observedSeq=channel_->observationSeq;
  if((seq|observedSeq)&1)return false;
  MemoryBarrier();const Key capture=tactical?channel_->tacticalCapture:channel_->displayCapture,observed=channel_->observed;
  const uint32_t observedTick=channel_->observedTick;MemoryBarrier();
  return seq==captureSeq&&observedSeq==channel_->observationSeq&&
   capture.match&&(!match||capture.match==match)&&capture.sameWorld(observed)&&
   capture.frame<=observed.frame&&observedTick&&uint32_t(now-observedTick)<=250&&
   uint32_t(now-capture.tick)<=150&&displayGraphCovers(capture,demand)&&
   connectionMatches(channel_,uint32_t(generation_),uint32_t(generation_>>32));
 }
 bool accepts(const Token&token){
  std::lock_guard<std::mutex>lock(mutex_);const auto source=authoritative(token);return source&&open()&&acceptsObserved(source,GetTickCount());
 }
 template<class Live>Token visual(const Token&source,uint32_t demand,Live live){
  std::lock_guard<std::mutex>lock(visualMutex_);return visuals_.acquire(source,demand,GetTickCount(),live);
 }
 // Diagnostics never wait for another Host task's capture.
 bool tryVisualStatistics(VisualCache::Statistics&out){
  std::unique_lock<std::mutex>lock(visualMutex_,std::try_to_lock);
  if(!lock.owns_lock())return false;
  out=visuals_.statistics;return true;
 }
 void requestVisual(const std::vector<uint32_t>&pages,bool retry,const Token&reported={}){
  std::lock_guard<std::mutex>lock(visualMutex_);visuals_.request(pages,GetTickCount(),retry,reported);
 }
 void requestVisualExact(const std::vector<uint32_t>&pages,const std::vector<uint32_t>&missing,const Token&reported){
  std::lock_guard<std::mutex>lock(visualMutex_);visuals_.request(pages,GetTickCount(),!missing.empty(),reported,&missing);
 }
 // Idle Host control ticks must age out old display subscriptions even
 // when every renderer has stopped acquiring snapshots.
 void serviceIdle(){std::lock_guard<std::mutex>lock(mutex_);if(channel_&&open())heartbeat(GetTickCount());}
 void subscribe(uintptr_t reader,uint32_t demand){
  const bool display=visualDemand(demand);
  const uint32_t displayProfile=display?canonicalHostDemand(demand):0;
  const bool tactical=tacticalDisplayDemand(demand);
  demand=runtimeDemand(demand);
  std::lock_guard<std::mutex>lock(mutex_);if(!open())return;const uint32_t now=GetTickCount();
  if((demand|Base)&~uint32_t(channel_->demandMask))demandDirty_=true;
  auto&lease=leases_[reader];lease.used|=demand|Base;
  for(unsigned bit=0;bit<lease.ticks.size();++bit)if((demand|Base)&(1u<<bit))lease.ticks[bit]=now;
  // A previously active command lease may have aged out while its reader
  // continued subscribing display data. Resuming command mode must revoke
  // HostDisplayOnly IMMEDIATELY, even when everControl was already true.
  if(!display&&(channel_->demandMask&HostDisplayOnly))demandDirty_=true;
  if(display){
   if(!lease.everDisplay||(displayProfile&~uint32_t(tactical?channel_->tacticalDemandMask:channel_->sceneDemandMask)))demandDirty_=true;
   lease.everDisplay=true;lease.displayAt=now;
   auto&used=tactical?lease.tacticalUsed:lease.displayUsed;
   auto&ticks=tactical?lease.tacticalTicks:lease.displayTicks;
   used|=displayProfile;
   for(unsigned bit=0;bit<ticks.size();++bit)if(displayProfile&(1u<<bit))ticks[bit]=now;
  }else{
   if(!lease.everControl)demandDirty_=true;
   lease.everControl=true;lease.controlAt=now;
  }
  heartbeat(now);
 }
 void request(const std::vector<uint32_t>&pages,bool incomplete=false){
  std::lock_guard<std::mutex>lock(mutex_);if(!open())return;const uint32_t now=GetTickCount();channel_->heartbeat=now;refreshDemand(now);
  // Missing or newly used ranges become a demand for the NEXT capture. A
  // consumer must not quietly supplement the sealed frame through RPM.
  // Retire expired keys before admitting replacements at the capacity limit.
  pruneRequests(now,incomplete);
  for(uint32_t p:pages)if(!(p&4095u)&&range(p,PageSize)){
   auto found=wanted_.find(p);if(found!=wanted_.end())found->second=now;
   else if(wanted_.size()<MaxPages){wanted_.emplace(p,now);wantedDirty_=true;}
  }
  // Unchanged membership only renews local leases; do not copy the entire
  // list or make Server allocate another vector on every high-rate read pass.
  // A failed reader may not run again until the next sample/cached sweep.
  // Its new dependency must not wait for an unscheduled 2 ms flush. Unchanged
  // membership still renews leases without a list copy or revision increment.
  publishRequests(now,incomplete);
 }
};
inline std::shared_ptr<Client>acquireClient(uint32_t pid,uint64_t generation){
 static std::mutex mutex;static std::map<std::pair<uint32_t,uint64_t>,std::weak_ptr<Client>>clients;
 std::lock_guard<std::mutex>lock(mutex);auto&weak=clients[{pid,generation}];auto client=weak.lock();if(!client){client=std::make_shared<Client>(pid,generation);weak=client;}return client;
}

class Server {
public:
 enum class Role {Control,PublicationOnly,DisplayPublicationOnly,ViewportPublicationOnly,TacticalPublicationOnly};
private:
 Role role_=Role::Control;
 bool tacticalRole()const{return role_==Role::TacticalPublicationOnly;}
 bool displayRole()const{return role_==Role::DisplayPublicationOnly||tacticalRole();}
 HANDLE mapping_=nullptr;Channel*channel_=nullptr;uint32_t owner_=0,openAt_=0;
 HANDLE notification_=nullptr;uint32_t notificationAttempt_=0;bool notificationTried_=false;
 std::array<DataView,DisplaySlots>data_;
 // The base is immutable for its world. Every new observation proves exact
 // byte equality before referencing a page; changed or absent pages never
 // borrow base bytes. This works even when a page mixes static/dynamic fields.
 std::shared_ptr<DataView> staticData_;
 // Each published slot owns its base mapping independently. Rebasing
 // cannot revoke a still-readable descriptor in another transport slot.
 std::array<std::shared_ptr<DataView>,DisplaySlots> slotBases_{};
 Key staticWorld_{},streakWorld_{};uint32_t staticCount_=0,stableDebt_=0;
 // A page must stay byte-identical for this many consecutive observations
 // before it can pay for rebasing. Alternating transient pages cannot pool
 // their two-frame matches into an artificial long-term benefit.
 static constexpr unsigned StableObservations=32;
 std::vector<uint32_t> staticIndex_,changedPages_,priorDynamicIndex_;
 std::vector<uint8_t> priorStreak_,nextStreak_;
 SharedPageMask sharedMask_{};
 void clearStatic(){staticData_.reset();for(auto&base:slotBases_)base.reset();staticWorld_={};streakWorld_={};staticCount_=stableDebt_=0;staticIndex_.clear();changedPages_.clear();priorDynamicIndex_.clear();priorStreak_.clear();nextStreak_.clear();}
 template<class Frame>bool installShared(const Frame&frame){
  auto next=std::make_shared<DataView>();
  const uint32_t count=uint32_t(frame.pages.size());
  if(next->create(frame.key,sharedBaseSlot(tacticalRole()),grownCapacity(count))!=PublishError::None)return false;
  std::memcpy(next->pages(),frame.pages.data(),size_t(count)*sizeof(Page));
  staticIndex_.assign(IndexSize,0);
  for(uint32_t i=0;i<count;++i){uint32_t at=bucket(frame.pages.data()[i].address);while(staticIndex_[at])at=(at+1)&(IndexSize-1);staticIndex_[at]=i+1;}
  staticData_=std::move(next);staticCount_=count;staticWorld_=frame.key;stableDebt_=0;streakWorld_={};priorStreak_.clear();nextStreak_.clear();
  return true;
 }
 template<class Frame>bool prepareShared(const Frame&frame,const Slot*prior,const DataView*priorData){
  if(!staticData_||!staticCount_||!staticWorld_.sameWorld(frame.key)){
   if(!installShared(frame))return false;
  }
  sharedMask_.fill(0);changedPages_.clear();
  for(uint32_t i=0;i<frame.pages.size();++i){
   const auto&p=frame.pages.data()[i];uint32_t at=bucket(p.address);bool shared=false;
   while(staticIndex_[at]){const uint32_t n=staticIndex_[at]-1;const auto&base=staticData_->pages()[n];
    if(base.address==p.address){if(!std::memcmp(&base,&p,sizeof(Page))){sharedMask_[n/64]|=uint64_t(1)<<(n%64);shared=true;}break;}
    at=(at+1)&(IndexSize-1);
   }
   if(!shared)changedPages_.push_back(i);
  }
  // Only sustained identical delta pages accrue copy-cost credit. Bind the
  // streak vector to the actual prior published descriptor: failed or raced
  // publication attempts must never extend a streak.
  uint32_t stable=0;nextStreak_.assign(changedPages_.size(),1);
  const bool contiguous=prior&&priorData&&!(prior->seq&1)&&prior->key.sameWorld(frame.key)&&
     sameData(prior->baseData,staticData_->ref())&&prior->dynamicCount&&
     prior->dynamicCount<=prior->data.capacity&&priorStreak_.size()==prior->dynamicCount&&
     !std::memcmp(&prior->key,&streakWorld_,sizeof(Key));
  if(contiguous&&!changedPages_.empty()){
   priorDynamicIndex_.assign(IndexSize,0);
   for(uint32_t i=0;i<prior->dynamicCount;++i){uint32_t at=bucket(priorData->pages()[i].address);while(priorDynamicIndex_[at])at=(at+1)&(IndexSize-1);priorDynamicIndex_[at]=i+1;}
   for(size_t j=0;j<changedPages_.size();++j){const auto&p=frame.pages.data()[changedPages_[j]];uint32_t at=bucket(p.address);
    while(priorDynamicIndex_[at]){const auto n=priorDynamicIndex_[at]-1;const auto&old=priorData->pages()[n];
     if(old.address==p.address){if(!std::memcmp(&old,&p,sizeof(Page))){nextStreak_[j]=uint8_t(std::min(StableObservations,unsigned(priorStreak_[n])+1));stable+=nextStreak_[j]==StableObservations;}break;}at=(at+1)&(IndexSize-1);}
   }
  }
  else stableDebt_=0;
  priorStreak_.swap(nextStreak_);streakWorld_=frame.key;
  const uint32_t count=uint32_t(frame.pages.size());
  stableDebt_=stable?std::min(count,stableDebt_+stable):0;
  if(stableDebt_>=count&&installShared(frame)){
   sharedMask_.fill(0);for(uint32_t i=0;i<count;++i)sharedMask_[i/64]|=uint64_t(1)<<(i%64);
   changedPages_.clear();
  }
  return true;
 }
 std::vector<uint32_t>requests_,requestScratch_;uint32_t requestRevision_=0;
 uint64_t connection_=0;
 bool clientAlive(uint32_t now)const{return channel_&&connectionMatches(channel_,uint32_t(connection_),uint32_t(connection_>>32))&&uint32_t(now-channel_->heartbeat)<=1000;}
 bool needed(uint32_t now){
  if(clientAlive(now))return true;
  requests_.clear();requestRevision_=0;
  if(channel_&&connectionMatches(channel_,uint32_t(connection_),uint32_t(connection_>>32))&&(channel_->active>=0||channel_->displayActive>=0||channel_->tacticalActive>=0))retire();
  return false;
 }
 void closeNotification(){if(notification_)CloseHandle(notification_);notification_=nullptr;notificationTried_=false;}
 void signal(){if(notification_)SetEvent(notification_);}
 void close(){closeNotification();clearStatic();for(auto&view:data_)view.close();if(channel_)UnmapViewOfFile(channel_);channel_=nullptr;if(mapping_)CloseHandle(mapping_);mapping_=nullptr;owner_=0;connection_=0;requests_.clear();requestRevision_=0;}
 void failed(PublishError error){if(channel_){channel_->publishError=uint32_t(error);channel_->publishSystemError=(error==PublishError::CreateMapping||error==PublishError::MapView)?GetLastError():0;++channel_->publishFailures;}}
public:
 explicit Server(Role role=Role::Control):role_(role){}
 ~Server(){disconnect();}
 bool wanted(uint32_t owner,uint32_t now){
  if(owner_!=owner){retire();close();openAt_=0;owner_=owner;}
  if(!owner)return false;
  if(!channel_&&(!openAt_||uint32_t(now-openAt_)>=100)){
   openAt_=now;wchar_t path[100];name(path,GetCurrentProcessId(),owner);
   mapping_=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,path);
   if(mapping_)channel_=static_cast<Channel*>(MapViewOfFile(mapping_,FILE_MAP_ALL_ACCESS,0,0,sizeof(Channel)));
   if(!valid(channel_,GetCurrentProcessId(),owner)){close();owner_=owner;}
  }
  if(!channel_)return false;
  const LONG seq=channel_->connectionSeq;if(seq&1)return false;MemoryBarrier();const uint64_t connection=uint64_t(channel_->connectionHigh)<<32|channel_->connectionLow;MemoryBarrier();if(seq!=channel_->connectionSeq)return false;
  if(connection!=connection_){retire();closeNotification();connection_=connection;requests_.clear();requestRevision_=0;}
  if(!notification_&&(!notificationTried_||uint32_t(now-notificationAttempt_)>=1000)){
   notificationTried_=true;notificationAttempt_=now;wchar_t path[100];notificationName(path,GetCurrentProcessId(),owner_,connection_);
   notification_=CreateEventW(nullptr,FALSE,FALSE,path);
  }
  return needed(now);
 }
 const std::vector<uint32_t>&requests(){
  if(!needed(GetTickCount()))return requests_;
  const LONG seq=channel_->demandSeq;if(seq&1)return requests_;MemoryBarrier();
  const uint32_t count=channel_->demandCount,revision=channel_->demandRevision;
  if(revision==requestRevision_||count>MaxPages)return requests_;
  // Reuse the previous accepted buffer as staging on the next revision.
  // A torn/invalid descriptor must never modify the accepted request list.
  requestScratch_.resize(count);if(count)std::memcpy(requestScratch_.data(),channel_->demands,size_t(count)*4);
  MemoryBarrier();if(seq!=channel_->demandSeq)return requests_;
  for(uint32_t page:requestScratch_)if((page&4095u)||!range(page,PageSize))return requests_;
  requests_.swap(requestScratch_);requestRevision_=revision;return requests_;
 }
 uint32_t demandRevision()const{return requestRevision_;}
 // A paused world can receive a new page request while its last exact
 // sample is still usable. Check the descriptor without importing its pages.
 uint32_t requestedRevision()const{
  if(!channel_)return requestRevision_;
  const LONG seq=channel_->demandSeq;if(seq&1)return requestRevision_;
  MemoryBarrier();const uint32_t revision=channel_->demandRevision;MemoryBarrier();
  return seq==channel_->demandSeq?revision:requestRevision_;
 }
 bool hasPublication()const{const LONG active=channel_?channel_->active:-1;return active>=0&&active<2;}
 uint32_t demandMask()const{return clientAlive(GetTickCount())?uint32_t(channel_->demandMask):0;}
 uint32_t displayDemandMask()const{return clientAlive(GetTickCount())?uint32_t(channel_->displayDemandMask):0;}
 void reportDisplayHealth(DisplayHealth value){
   if(!displayRole()||!channel_||!connectionMatches(channel_,uint32_t(connection_),uint32_t(connection_>>32)))return;
   value.connectionLow=uint32_t(connection_);value.connectionHigh=uint32_t(connection_>>32);
   auto&slot=channel_->displayHealth[tacticalRole()?1:0];InterlockedIncrement(&slot.seq);slot.value=value;MemoryBarrier();InterlockedIncrement(&slot.seq);
  }
  uint32_t displayLaneDemand()const{return clientAlive(GetTickCount())?uint32_t(tacticalRole()?channel_->tacticalDemandMask:channel_->sceneDemandMask):0;}
 uint64_t connection()const{return connection_;}
 // The display thread reads only the latest game-owned identity descriptor.
 // Refresh request time from the observation heartbeat, not the old
 // publication's tick. The capture records its own actual sample time.
 bool displayOptions(external::presentation::Options&out)const{
  if(!channel_)return false;
  const LONG seq=channel_->displayOptionsSeq;if(seq&1)return false;
  MemoryBarrier();const auto value=channel_->displayOptions;MemoryBarrier();
  if(seq!=channel_->displayOptionsSeq)return false;
  out=value;return true;
 }
 bool viewportHidden(const Key&world)const{
  if(!channel_)return false;
  const LONG active=channel_->viewportActive;
  if(active<0||active>=DisplaySlots)return false;
  const auto&slot=channel_->viewportSlots[active];
  const LONG seq=slot.seq;if(seq&1)return false;
  MemoryBarrier();const auto key=slot.frame.world;const auto display=slot.frame.display;MemoryBarrier();
  return seq==slot.seq&&key.sameWorld(world)&&display.readable&&!display.visible();
 }
 bool publishViewport(const ViewportFrame&frame){
  const auto&key=frame.world;
  if(role_!=Role::ViewportPublicationOnly||!displayDemandMask()||!observes(key)||
     !connectionMatches(channel_,key.connectionLow,key.connectionHigh))return false;
  const LONG active=channel_->viewportActive;
  if(active>=0&&active<DisplaySlots){const auto&prior=channel_->viewportSlots[active].frame.world;
   if(prior.sameWorld(key)&&key.frame<prior.frame)return false;}
  const LONG next=(active+1)%DisplaySlots;
  auto&slot=channel_->viewportSlots[next];
  InterlockedIncrement(&slot.seq);slot.frame=frame;MemoryBarrier();InterlockedIncrement(&slot.seq);
  if(!observes(key)||!connectionMatches(channel_,key.connectionLow,key.connectionHigh))return false;
  InterlockedExchange(&channel_->viewportActive,next);return true;
 }
 // Announce only an actual capture attempt, not an idle worker heartbeat.
 // Readers can report that a new display publication is being captured.
 void announceDisplayCapture(Key key,uint32_t profile){
  if(!displayRole()||!clientAlive(GetTickCount())||
     !profile||!observes(key)||!connectionMatches(channel_,key.connectionLow,key.connectionHigh))return;
  key.tick=GetTickCount();key.demand=DisplayGraphKeyBit|ObservationOnlyKeyBit|(tacticalRole()?TacticalLaneKeyBit:0u)|(profile|Base);
  auto&seq=tacticalRole()?channel_->tacticalCaptureSeq:channel_->displayCaptureSeq;
  auto&capture=tacticalRole()?channel_->tacticalCapture:channel_->displayCapture;
  InterlockedIncrement(&seq);capture=key;
  MemoryBarrier();InterlockedIncrement(&seq);
 }
 void clearDisplayCapture(){
  if(!displayRole()||!channel_||
     !connectionMatches(channel_,uint32_t(connection_),uint32_t(connection_>>32)))return;
  auto&seq=tacticalRole()?channel_->tacticalCaptureSeq:channel_->displayCaptureSeq;
  auto&capture=tacticalRole()?channel_->tacticalCapture:channel_->displayCapture;
  InterlockedIncrement(&seq);capture={};
  MemoryBarrier();InterlockedIncrement(&seq);
 }
 bool observedBoundary(Key&out,uint32_t now)const{
  if(!clientAlive(now))return false;
  const LONG seq=channel_->observationSeq;if(seq&1)return false;
  MemoryBarrier();const Key key=channel_->observed;const uint32_t tick=channel_->observedTick;MemoryBarrier();
  if(seq!=channel_->observationSeq||!tick||uint32_t(now-tick)>250||
     key.pid!=GetCurrentProcessId()||key.owner!=owner_||!key.match||key.frame<0||
     key.connectionLow!=uint32_t(connection_)||key.connectionHigh!=uint32_t(connection_>>32)||
     !connectionMatches(channel_,key.connectionLow,key.connectionHigh))return false;
  out=key;out.tick=tick;return true;
 }
 bool observes(const Key&key)const{
  if(!channel_)return false;const LONG seq=channel_->observationSeq;if(seq&1)return false;MemoryBarrier();
  const Key observed=channel_->observed;const uint32_t tick=channel_->observedTick;MemoryBarrier();
  // Observational producers validate the live frame at both capture bookends.
  // A control callback may register an older frame; only its epoch is
  // authoritative for display. Native command publication stays strict.
  const bool observational=displayRole()||role_==Role::ViewportPublicationOnly;
  return seq==channel_->observationSeq&&tick&&uint32_t(GetTickCount()-tick)<=1000&&key.sameWorld(observed)&&key.frame>=0&&(observational||key.frame<=observed.frame);
 }
 void observe(const Key&key,bool coalesceDisplayBoundary=false){
  const uint32_t now=GetTickCount();if(role_!=Role::Control||!needed(now))return;
  // Passive display metadata needs a heartbeat, not a new write on every
  // high-refresh callback. World/frame changes and retired slots bypass this.
  if(coalesceDisplayBoundary&&hasPublication()&&channel_->observedTick&&
     !(channel_->observationSeq&1)&&channel_->observed.sameFrame(key)&&
     uint32_t(now-channel_->observedTick)<16)return;
  InterlockedIncrement(&channel_->observationSeq);channel_->observed=key;channel_->observedTick=now;MemoryBarrier();InterlockedIncrement(&channel_->observationSeq);
 }
 template<class Frame>bool published(const Frame&frame)const{
  if(!channel_||!connectionMatches(channel_,frame.key.connectionLow,frame.key.connectionHigh))return false;
  const bool display=displayRole();if((display!=displayGraphSource(frame.key)||tacticalRole()!=tacticalDisplaySource(frame.key)))return false;
  const volatile LONG&activeSlot=display?(tacticalRole()?channel_->tacticalActive:channel_->displayActive):channel_->active;
  const LONG active=activeSlot;if(active<0||active>=(display?DisplaySlots:CommandSlots))return false;const auto&slot=display?(tacticalRole()?channel_->tacticalSlots:channel_->displaySlots)[active]:channel_->slots[active];const LONG seq=slot.seq;if(seq&1)return false;
  MemoryBarrier();const bool same=slot.count==frame.pages.size()&&!std::memcmp(&slot.key,&frame.key,sizeof(Key));MemoryBarrier();
  return same&&seq==slot.seq&&active==activeSlot&&connectionMatches(channel_,frame.key.connectionLow,frame.key.connectionHigh);
 }
 template<class Frame>bool publish(const Frame&frame){return publish(frame,[]{return true;});}
 template<class Frame,class Current>bool publish(const Frame&frame,Current current,const external::presentation::Tactical*tactical=nullptr){
  if(!current())return false;
  if(!needed(GetTickCount()))return false;
  const bool display=displayRole();
  if(frame.controlSource||(display!=displayGraphSource(frame.key)||tacticalRole()!=tacticalDisplaySource(frame.key))||(tactical&&(!display||!tactical->ready()))){failed(PublishError::Identity);return false;}
  if(display&&(!observationOnlySource(frame.key)||boundaryOnlySource(frame.key)||!frame.pages.size()||!(tacticalRole()?displayLaneDemand():displayDemandMask())||!observes(frame.key)))return false;
  if(!frame.sealed()||frame.overflow()||frame.pages.size()>MaxPages){failed(PublishError::Capacity);return false;}
  if(frame.key.pid!=GetCurrentProcessId()||frame.key.owner!=owner_||!connectionMatches(channel_,frame.key.connectionLow,frame.key.connectionHigh)){failed(PublishError::Identity);return false;}
  // Same-frame wakeups may need to recover an expired transport, but an
  // already exported immutable sample must never be recopied on each wake.
  volatile LONG&activeSlot=display?(tacticalRole()?channel_->tacticalActive:channel_->displayActive):channel_->active;
  auto*slots=display?(tacticalRole()?channel_->tacticalSlots:channel_->displaySlots):channel_->slots;
  const uint32_t slotOffset=display?CommandSlots+(tacticalRole()?DisplaySlots:0):0;
  const LONG slotCount=display?DisplaySlots:CommandSlots;
  const LONG active=activeSlot;
  if(active>=0&&active<slotCount){const auto&current=slots[active];
   // Never replace a newer completed observation with a backwards sample.
   if(display&&!(current.seq&1)&&current.key.sameWorld(frame.key)&&frame.key.frame<current.key.frame)return false;
   if(!(current.seq&1)&&current.count==frame.pages.size()&&!std::memcmp(&current.key,&frame.key,sizeof(Key))&&
      (current.count?data_[active].matches(frame.key,uint32_t(active)+slotOffset,current.data):(!current.data.capacity&&!current.data.allocation)))return true;
  }
  const LONG slot=(active+1)%slotCount;auto&out=slots[slot];
  const uint32_t count=uint32_t(frame.pages.size());DataView next;bool replace=false;
  const bool split=display&&prepareShared(frame,active>=0&&active<slotCount?&slots[active]:nullptr,active>=0&&active<slotCount?&data_[active]:nullptr);
  const uint32_t dynamicCount=split?uint32_t(changedPages_.size()):count;
  const uint32_t required=display?std::max(1u,dynamicCount):count;
  if(required){
   const DataRef current=data_[slot].ref();replace=current.capacity<required||!data_[slot].matches(frame.key,uint32_t(slot)+slotOffset,current);
   if(replace){const auto error=next.create(frame.key,uint32_t(slot)+slotOffset,grownCapacity(required));if(error!=PublishError::None){failed(error);return false;}}
  }
  // Allocation failure above leaves both the active descriptor and its pages
  // untouched. No published sample receives an invented newer timestamp.
  if(!current())return false;
  // Reuse only bytes in this writer's inactive, initialized slot. The
  // descriptor and mapping identity establish the initialized prefix;
  // never compare an unused tail or bytes in a replacement allocation.
  const uint32_t initialized=display&&!replace&&!(out.seq&1)&&out.key.sameWorld(frame.key)&&
    data_[slot].matches(frame.key,uint32_t(slot)+slotOffset,out.data)&&
    out.dynamicCount<=out.data.capacity?out.dynamicCount:0;
  InterlockedIncrement(&out.seq);if(replace)data_[slot].swap(next);
  if(required){
   if(display){
    auto*dst=data_[slot].pages();
    for(uint32_t i=0;i<dynamicCount;++i){
     const auto*src=frame.pages.data()+(split?changedPages_[i]:i);
     copyChangedRecord(dst+i,src,sizeof(Page),i<initialized);
    }
   }else if(count)std::memcpy(data_[slot].pages(),frame.pages.data(),size_t(count)*sizeof(Page));
   if(display){data_[slot].setTactical(tactical);if(split)data_[slot].setSharedMask(sharedMask_);}
  }
  out.key=frame.key;out.counters=frame.counters;out.count=count;out.data=required?data_[slot].ref():DataRef{};
  out.dynamicCount=dynamicCount;out.baseCount=split?staticCount_:0;out.baseData=split?staticData_->ref():DataRef{};
  if(display)slotBases_[slot]=split?staticData_:nullptr;
  MemoryBarrier();InterlockedIncrement(&out.seq);
  if(!current())return false;
  if(!connectionMatches(channel_,frame.key.connectionLow,frame.key.connectionHigh)){failed(PublishError::Identity);return false;}
  if(display&&(!observes(frame.key)||!(tacticalRole()?displayLaneDemand():displayDemandMask())))return false;
  channel_->publishError=uint32_t(PublishError::None);channel_->publishSystemError=0;InterlockedExchange(&activeSlot,slot);signal();return true;
 }
 void retire(){if(channel_&&role_==Role::Control){const LONG active=InterlockedExchange(&channel_->active,-1);const LONG display=InterlockedExchange(&channel_->displayActive,-1);InterlockedExchange(&channel_->tacticalActive,-1);InterlockedExchange(&channel_->viewportActive,-1);InterlockedIncrement(&channel_->observationSeq);channel_->observedTick=0;MemoryBarrier();InterlockedIncrement(&channel_->observationSeq);if(active>=0||display>=0)signal();}clearStatic();for(auto&view:data_)view.close();}
 void disconnect(){clearDisplayCapture();retire();close();openAt_=0;}
};
}
