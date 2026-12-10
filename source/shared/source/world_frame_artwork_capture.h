#pragma once
#include "world_frame.h"
#include <set>
#include <map>
#include <tuple>
#include <deque>
#include <vector>

namespace worldframe { namespace artwork {
enum Kind:uint32_t {Shape,Tile,Voxel,Name,Raw,WideName,Font,Strings,IniRoot,IniSection,IniEntries,ArchiveNode,VoxelRaw,ArchiveName,StringsRaw,KindCount};
inline constexpr const wchar_t* kindNames[]={L"shp",L"tmp",L"vxl-hva",L"name",L"raw",L"wide-name",L"font",L"csf",L"ini-root",L"ini-section",L"ini-entries",L"mix-index",L"vxl",L"mix-name",L"csf-table"};
static_assert(sizeof(kindNames)/sizeof(*kindNames)==KindCount);
struct Root {
 Kind kind;uint32_t address,second=0;
 bool operator<(const Root&o)const{return std::tie(kind,address,second)<std::tie(o.kind,o.address,o.second);}
};
inline bool iniRootKind(Kind k){return k==IniRoot||k==IniSection||k==IniEntries;}
constexpr uint32_t IniDomain=1,ArchiveDomain=2,StringsDomain=3;
inline uint32_t rootDomain(Kind k){return iniRootKind(k)?IniDomain:(k==ArchiveNode||k==ArchiveName)?ArchiveDomain:(k==Strings||k==StringsRaw||k==WideName)?StringsDomain:0;}
inline bool sameRoot(const Root&a,const Root&b){return a.kind==b.kind&&a.address==b.address&&a.second==b.second;}
// Worker-local exact root membership. Retain buckets across captures; a
// generation reset invalidates membership, never any resource observation.
class RootSet {
 struct Entry {Root root{};uint32_t generation=0;};
 std::vector<Entry> entries_;size_t size_=0;uint32_t generation_=1;
 static uint32_t hash(const Root&r){uint32_t h=r.address^(r.second*0x9e3779b9u)^(uint32_t(r.kind)*0x85ebca6bu);h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;return h^(h>>16);}
 size_t slot(const Root&r)const{size_t i=hash(r)&(entries_.size()-1);while(entries_[i].generation==generation_&&!sameRoot(entries_[i].root,r))i=(i+1)&(entries_.size()-1);return i;}
 void grow(){
  std::vector<Entry> next(entries_.empty()?64:entries_.size()*2);
  for(const auto&e:entries_)if(e.generation==generation_){size_t i=hash(e.root)&(next.size()-1);while(next[i].generation)i=(i+1)&(next.size()-1);next[i]=e;}
  entries_.swap(next);
 }
public:
 struct Insertion {bool second;};
 void clear(){size_=0;if(!++generation_){for(auto&e:entries_)e.generation=0;generation_=1;}}
 size_t size()const{return size_;}
 template<class Predicate>void eraseIf(Predicate remove){
  if(entries_.empty())return;
  std::vector<Entry> next(entries_.size());size_t retained=0;
  for(const auto&e:entries_)if(e.generation==generation_&&!remove(e.root)){
   size_t i=hash(e.root)&(next.size()-1);while(next[i].generation)i=(i+1)&(next.size()-1);next[i]=e;++retained;
  }
  entries_.swap(next);size_=retained;
 }
 bool count(const Root&r)const{return !entries_.empty()&&entries_[slot(r)].generation==generation_;}
 Insertion insert(const Root&r){
  if(count(r))return {false};
  if(entries_.empty()||size_>=entries_.size()/2)grow();
  entries_[slot(r)]={r,generation_};++size_;return {true};
 }
};
inline uint16_t half(const uint8_t*p){uint16_t v=0;std::memcpy(&v,p,2);return v;}
inline uint32_t word(const uint8_t*p){uint32_t v=0;std::memcpy(&v,p,4);return v;}
constexpr size_t MaxArt=8u*1024u*1024u;
// Font object/descriptor are mutable scene bindings, not bank payloads.
// Derive the actual bounded glyph spans from the current descriptor.
template<class Add>bool fontPayloads(const uint32_t(&d)[9],Add add){
 if(!d[0]||d[0]>256||!d[1]||d[1]>32||!d[2]||d[2]>128||!d[4]||d[4]>65536||
    d[5]<1+d[1]*d[2]||d[5]>8192||uint64_t(d[4])*d[5]>MaxArt||
    !range(d[6],65536*2)||!range(d[7],size_t(d[4])*d[5]))return false;
 add(Root{Raw,d[6],65536*2});add(Root{Raw,d[7],d[4]*d[5]});return true;
}
struct StaticSpan{uint32_t address,bytes;bool wave;};
inline constexpr StaticSpan StaticTables[]={{0x859094,4097*4,false},{0x8610B4,4097*4,false},{0x84F084,10241*4,false},{0x8650BC,16384*4,false},{0xB4669C,180000,true},{0xB45E68,2004,true},{0xB46648,52,true}};
inline bool staticTable(uint32_t p,size_t n){for(const auto&t:StaticTables)if(p>=t.address&&uint64_t(p)+n<=uint64_t(t.address)+t.bytes)return true;return false;}
// Only the terminal resource payload may be replaced independently. Parent
// headers, pointer directories and shared structural ranges remain proofs,
// not replacement candidates. Test banks retain their original interface.
template<class Bank,class Read>auto captureLeaf(Bank&bank,Read read,uint32_t p,size_t n,int)
 ->decltype(bank.captureLeaf(read,p,n)){return bank.captureLeaf(read,p,n);}
template<class Bank,class Read>bool captureLeaf(Bank&bank,Read read,uint32_t p,size_t n,long){return bank.capture(read,p,n);}
template<class Bank,class Read>bool captureLeaf(Bank&bank,Read read,uint32_t p,size_t n){return captureLeaf(bank,read,p,n,0);}
// Capture only the actual resource's validated byte extent. In particular,
// never copy arbitrary neighboring heap pages into the long-lived bank.
template<class Read,class Bank>bool captureName(Read read,Bank&bank,uint32_t p,size_t limit=128,unsigned width=1,bool leaf=false){
 if(!limit||limit>8192||(width!=1&&width!=2)||!range(p,width))return false;
 // Read bounded blocks, but publish exactly through the terminator.
 for(size_t off=0;off<limit;){
  uint8_t raw[64]{};size_t n=std::min({size_t(64),limit-off,size_t(4096-((p+off)&4095))});
  n-=n%width;if(!n)n=width;
  if(!range(p+uint32_t(off),n)||!read(p+uint32_t(off),raw,n)){n=width;if(!read(p+uint32_t(off),raw,n))return false;}
  for(size_t i=0;i<n;i+=width)if(!raw[i]&&(width==1||!raw[i+1]))return leaf?captureLeaf(bank,read,p,off+i+width):bank.capture(read,p,off+i+width);
  off+=n;
 }
 return false;
}
// Scratch belongs to the serial resource worker. It is never published and
// no resource holds a pointer into it after capture() returns.
struct CaptureScratch {
 std::vector<uint8_t> bytes;
 std::vector<uint32_t> words;
};
template<class Read,class Bank>bool captureShape(Read read,Bank&bank,uint32_t p,CaptureScratch*scratch=nullptr){
 uint8_t h[8]{};if(!range(p,16)||!read(p,h,sizeof h))return false;
 // File reference wrappers are mutable loader bindings. They are part of
 // the current world observation, never retained in the immutable art bank.
 if(half(h)==0xffff)return false;
 const unsigned count=half(h+6);
 if(half(h)||!half(h+2)||half(h+2)>2048||!half(h+4)||half(h+4)>2048||!count||count>8192)return false;
 const size_t directory=8+size_t(count)*24;
 std::vector<uint8_t> local;auto&headers=scratch?scratch->bytes:local;
 headers.resize(directory);if(!read(p,headers.data(),headers.size()))return false;
 if(std::memcmp(h,headers.data(),8))return false;
 // SHP offsets refer to one contiguous allocation. Determine each stored
 // frame's actual end from its row lengths (without pixel decompression).
 uint32_t lastOffset=0;for(unsigned i=0;i<count;++i){const auto*f=headers.data()+8+i*24;if(half(f+4)&&half(f+6))lastOffset=std::max(lastOffset,word(f+20));}
 size_t end=directory;
 for(unsigned i=0;i<count;++i){
  const auto*f=headers.data()+8+i*24;
  const size_t w=half(f+4),height=half(f+6);const uint32_t off=word(f+20);
  if(!off||!w||!height)continue;
  if(w>2048||height>2048||off<directory||off>=MaxArt)return false;
  size_t at=off;
  if(word(f+8)&2){
   // Only the final extent needs RLE inspection. For earlier frames, the
   // following frame offset already proves their bytes are in the blob.
   if(off<lastOffset){end=std::max(end,size_t(lastOffset));continue;}
   for(size_t row=0;row<height;++row){
    uint16_t len=0;if(at>MaxArt-2||!range(p,at+2)||!read(p+uint32_t(at),&len,2)||len<2||len>8192||len>MaxArt-at)return false;
    at+=len;
   }
  }else{if(w*height>MaxArt-at)return false;at+=w*height;}
  end=std::max(end,at);
 }
 return end<=MaxArt&&captureLeaf(bank,read,p,end);
}
template<class Read,class Bank>bool captureTile(Read read,Bank&bank,uint32_t p,unsigned sub){
 uint32_t h[4]{};if(!range(p,sizeof h)||!read(p,h,sizeof h)||!h[0]||!h[1]||h[0]>64||h[1]>64||h[2]!=60||h[3]!=30)return false;
 const size_t dir=16+size_t(h[0])*h[1]*4;
 if(!bank.capture(read,p,dir))return false;
 uint32_t frame=0;if(!read(p+16+(sub%(h[0]*h[1]))*4,&frame,4))return false;
 if(!frame)return true;
 uint8_t header[52]{};if(!read(frame,header,sizeof header))return false;
 const auto flags=word(header+36);if((flags&2)&&word(header+12)!=952)return false;
 size_t end=52+900*((flags&2)?2:1);
 if(flags&1){
  const auto w=word(header+28),h=word(header+32),offset=word(header+8),z=word(header+16);
  if(!w||!h||w>512||h>512||offset<end||offset>MaxArt||size_t(w)*h>MaxArt-offset)return false;
  end=std::max(end,size_t(offset)+size_t(w)*h);
  if((flags&2)&&z){if(z<52+1800||z>MaxArt||size_t(w)*h>MaxArt-z)return false;end=std::max(end,size_t(z)+size_t(w)*h);}
 }
 return captureLeaf(bank,read,frame,end);
}
template<class Read,class Bank>bool captureVoxel(Read read,Bank&bank,uint32_t p,uint32_t hva){
 uint32_t lib[7]{},motion[4]{};
 if(!read(p,lib,sizeof lib)||!read(hva,motion,sizeof motion)||uint8_t(lib[0])||uint8_t(motion[0])||
    !lib[1]||lib[1]>32||lib[2]!=lib[1]||!lib[3]||lib[3]>MaxArt||motion[1]!=lib[1]||
    !motion[2]||motion[2]>4096||uint64_t(motion[1])*motion[2]*48>MaxArt)return false;
 return bank.capture(read,p,sizeof lib)&&bank.capture(read,hva,sizeof motion)&&
  captureLeaf(bank,read,lib[5],size_t(lib[2])*164)&&captureLeaf(bank,read,lib[6],lib[3])&&
  captureLeaf(bank,read,motion[3],size_t(motion[1])*motion[2]*48);
}
// These are the raw native layouts used by the Host's archive, font, CSF
// and LiveINI readers. Child jobs are discovered by Runtime, never by Host
// misses. Separate jobs bound the work and collect failures independently.
template<class Read,class Bank,class Add>bool metadata(Read read,Bank&bank,const Root&r,Add add,CaptureScratch*scratch=nullptr){
 const auto cap=[&](uint32_t p,size_t n){return n&&n<=MaxArt&&range(p,n)&&bank.capture(read,p,n);};
 const auto get=[&](uint32_t p,uint32_t&v){return range(p,4)&&read(p,&v,4);};
 switch(r.kind){
 // Only producer-declared fixed byte payloads qualify for local replacement.
 // CSF tables are pointer/index topology and retain domain invalidation.
 case Raw:return r.second&&r.second<=MaxArt&&range(r.address,r.second)&&captureLeaf(bank,read,r.address,r.second);
 case StringsRaw:return cap(r.address,r.second);
 case ArchiveName:return captureName(read,bank,r.address,r.second?r.second:1024);
 case WideName:return captureName(read,bank,r.address,r.second?r.second:8192,2,true);
 case Font:{
  uint32_t f=0;uint32_t d[9]{};
  if(!get(r.address+4,f)||!range(f,36)||!read(f,d,36))return false;
  return fontPayloads(d,add);
 }
 case Strings:{
  uint32_t h[4]{};if(!read(r.address,h,sizeof h)||!h[0]||h[0]>131072||!h[1]||h[1]>262144||
    !range(h[2],size_t(h[0])*40)||!range(h[3],size_t(h[1])*4))return false;
  bool ok=cap(r.address,sizeof h);
  add({StringsRaw,h[2],h[0]*40});add({StringsRaw,h[3],h[1]*4});
  // The local UI looks up these labels; dynamic message/timer text lives in
  // the world snapshot and is deliberately not retained by address.
  std::vector<uint8_t> local;auto&labels=scratch?scratch->bytes:local;labels.resize(size_t(h[0])*40);
  if(!read(h[2],labels.data(),labels.size()))return false;
  for(uint32_t j=0;j<h[0];++j){
   const auto*p=labels.data()+size_t(j)*40;char key[33]{};
   for(unsigned k=0;k<32&&p[k];++k)key[k]=char(p[k]>='a'&&p[k]<='z'?p[k]-32:p[k]);
   if(std::strcmp(key,"TXT_PRI")&&std::strcmp(key,"TXT_PRIMARY")&&std::strcmp(key,"TXT_POWER_DRAIN2")&&std::strcmp(key,"MSG:BLACKOUTTIMER"))continue;
   const uint32_t index=word(p+36);uint32_t value=0;
   if(index<h[1]&&get(h[3]+index*4,value))add({WideName,value,8192});else ok=false;
  }
  return ok;
 }
 case ArchiveNode:{
  uint32_t d[9]{};if(!read(r.address,d,sizeof d))return false;
  if(!d[1])return cap(r.address,sizeof d);
  add({ArchiveNode,d[1],0});add({ArchiveName,d[3],1024});
  // The decoded MIX directory belongs to this node. Its table may change
  // in place without a loader topology change; keep the node as proof.
  if(!cap(r.address,sizeof d))return false;
  return !d[5]||d[5]>65535||captureLeaf(bank,read,d[8],size_t(d[5])*12);
 }
 case IniRoot:
 case IniSection:{
  const bool root=r.kind==IniRoot;uint32_t h[3]{},name=0,vt=0;
  if(root&&(!get(r.address,vt)||vt!=0x7E1AF4))return false;
  const auto at=r.address+(root?0x28u:0x2Cu);
  if(!read(at,h,sizeof h)||h[1]>16384||h[2]<h[1]||h[2]>65536||(!root&&!get(r.address+0xC,name)))return false;
  // Publish section names and tables alongside their parent, not behind
  // tens of thousands of independent INI value jobs.
  bool ok=cap(r.address,root?0x34:0x38);
  if(!root)ok=captureName(read,bank,name,128)&&ok;
  if(!h[1])return ok;
  if(!range(h[0],size_t(h[1])*8))return false;
  std::vector<uint32_t> local;auto&table=scratch?scratch->words:local;table.resize(size_t(h[1])*2);if(!read(h[0],table.data(),table.size()*4))return false;
  ok=cap(h[0],size_t(h[1])*8)&&ok;
  if(root){for(size_t i=1;i<table.size();i+=2)add({IniSection,table[i],0});}
  else for(uint32_t first=0;first<h[1];first+=8)add({IniEntries,h[0]+first*8,std::min(8u,h[1]-first)});
  return ok;
 }
 case IniEntries:{
  if(!r.second||r.second>16)return false;
  std::array<uint32_t,32> table{};if(!read(r.address,table.data(),size_t(r.second)*8))return false;
  bool ok=true;
  for(unsigned i=0;i<r.second;++i){
   const auto p=table[i*2+1];uint32_t kv[2]{};
   if(!range(p,0x14)||!read(p+0xC,kv,8)){ok=false;continue;}
   ok=cap(p+0xC,8)&&ok;
   // Capture the complete key/value dependency in this bounded batch.
   // Retry only the batch; immutable extents already in the bank are reused.
   const bool keyReady=captureName(read,bank,kv[0],128);
   const bool valueReady=captureName(read,bank,kv[1],4096,1,true);
   ok=keyReady&&valueReady&&ok;
  }
  return ok;
 }
 case VoxelRaw:{
  uint32_t d[7]{};if(!read(r.address,d,sizeof d)||uint8_t(d[0])||!d[1]||d[1]>32||d[2]!=d[1]||!d[3]||d[3]>MaxArt)return false;
  return cap(r.address,sizeof d)&&captureLeaf(bank,read,d[5],size_t(d[2])*164)&&captureLeaf(bank,read,d[6],d[3]);
 }
 default:return false;
 }
}
enum class Result:uint32_t {Ready,Retry,Failed,InventoryFull,Repaired,ValidationRetired,LocalInvalidated,IniDomainInvalidated,ArchiveDomainInvalidated,StringsDomainInvalidated,SlowJob};
struct Report {Root root;Result result;uint32_t attempts,failedAddress,failedBytes;};
// Give an in-progress inventory audit a reserved slice even while the root
// queue never empties. A deferred mismatch owns the next full repair slice.
inline uint64_t verificationSlice(uint64_t budgetUs,bool pendingLoads,bool repairPending){
 return repairPending||!pendingLoads?budgetUs:std::min(budgetUs,std::max<uint64_t>(250,budgetUs/3));
}
class Pending {
 CaptureScratch scratch_;
 Key world_{};RootSet known_;std::vector<Root> lastRoots_;struct Job{Root root;unsigned failures=0;uint32_t retryAt=0;};std::array<std::deque<Job>,3> queues_;
 // Two fixed retry delays per lane; each FIFO is ordered by its enqueue
 // clock even across uint32 tick wrap. Cooling jobs never enter ready scans.
 std::array<std::array<std::deque<Job>,2>,3> cooling_;
 static bool due(const Job&j,uint32_t now){return int32_t(now-j.retryAt)>=0;}
 template<class Continue>void promote(uint32_t now,Continue more){
  for(unsigned i=0;i<cooling_.size();++i)for(auto&q:cooling_[i]){
   while(!q.empty()&&due(q.front(),now)&&more()){queues_[i].push_back(q.front());q.pop_front();}
  }
 }
 unsigned turn_=0;
 // Terminal failures of still-observed scene roots are recoverable. A
 // native loader may not have materialized the payload during initial discovery.
 std::map<Root,uint32_t> failedRoots_;
 uint32_t lastRecoveryAt_=0;bool recoveryStarted_=false;
 static constexpr uint32_t RecoveryIntervalMs=5000;
 // Optional provenance sink used by the real publication bank. Lightweight
 // test banks and other consumers need not implement root tracking.
 template<class Bank>static auto captureRoot(Bank&bank,Root r,int)->decltype(bank.setCaptureRoot(r),void()){bank.setCaptureRoot(r);}
 template<class Bank>static void captureRoot(Bank&,Root,long){}
 static unsigned lane(Kind k){return k==IniEntries?2u:k==IniSection?1u:0u;}
 // 8:4:4 weighted schedule, with unused capacity borrowed by ready lanes.
 static constexpr unsigned schedule_[4]={0,1,0,2};
 std::deque<Job>& select(){const unsigned wanted=schedule_[turn_++%4];if(!queues_[wanted].empty())return queues_[wanted];for(auto&q:queues_)if(!q.empty())return q;return queues_[0];}
 uint32_t dropped_=0;
 std::array<uint32_t,KindCount> discoveredByKind_{},readyByKind_{},failedByKind_{};
 void add(Root r){
  if(r.address<0x10000||r.address>=0x80000000u)return;
  if(known_.count(r))return;
  if(known_.size()>=131072){++dropped_;return;}
  known_.insert(r);++discoveredByKind_[unsigned(r.kind)];queues_[lane(r.kind)].push_back({r,0,0});
 }
public:
 void reset(){world_={};known_.clear();lastRoots_.clear();failedRoots_.clear();lastRecoveryAt_=0;recoveryStarted_=false;for(auto&q:queues_)q.clear();for(auto&lane:cooling_)for(auto&q:lane)q.clear();turn_=0;dropped_=0;discoveredByKind_={};readyByKind_={};failedByKind_={};}
 // INI topology changed: rediscover current root pointers, never retry
 // obsolete sections/entries. Other queued resources retain their state.
 void restartDomain(const Key&key,const std::vector<Root>&roots,uint32_t domain){
  if(!domain)return;
  if(!world_.sameWorld(key)){collect(key,roots);return;}
  known_.eraseIf([&](const Root&r){return rootDomain(r.kind)==domain;});
  for(auto i=failedRoots_.begin();i!=failedRoots_.end();)if(rootDomain(i->first.kind)==domain)i=failedRoots_.erase(i);else ++i;
  const auto removeDomain=[&](auto&q){q.erase(std::remove_if(q.begin(),q.end(),[&](const Job&job){return rootDomain(job.root.kind)==domain;}),q.end());};
  for(auto&q:queues_)removeDomain(q);for(auto&lane:cooling_)for(auto&q:lane)removeDomain(q);
  for(unsigned k=0;k<KindCount;++k)if(rootDomain(Kind(k))==domain){discoveredByKind_[k]=readyByKind_[k]=failedByKind_[k]=0;}
  lastRoots_.clear();collect(key,roots);
 }
 void restartIni(const Key&key,const std::vector<Root>&roots){restartDomain(key,roots,IniDomain);}
 // An admitted independent root lost its payload. Retry just that root,
 // without throwing away the discovery set or unrelated queued work.
 void retryRoot(Root r){
  if(!known_.count(r)){add(r);return;}
  auto&q=queues_[lane(r.kind)];
  for(auto&job:q)if(sameRoot(job.root,r)){job.failures=0;job.retryAt=0;return;}
  for(auto&delayed:cooling_[lane(r.kind)])for(auto i=delayed.begin();i!=delayed.end();++i)if(sameRoot(i->root,r)){
   delayed.erase(i);q.push_back({r,0,0});return;
  }
  if(failedRoots_.erase(r)){auto&failed=failedByKind_[unsigned(r.kind)];if(failed)--failed;}
  else{auto&ready=readyByKind_[unsigned(r.kind)];if(ready)--ready;}
  q.push_back({r,0,0});
 }
 void collect(const Key&key,const std::vector<Root>&roots){
  if(!world_.sameWorld(key)){reset();world_=key;}
  // Repeated scene publications frequently rediscover the exact same root
  // list. No repeated inventory lookup or queue admission is needed.
  if(lastRoots_.size()==roots.size()&&std::equal(roots.begin(),roots.end(),lastRoots_.begin(),sameRoot))return;
  for(const auto&r:roots)add(r);
  lastRoots_=roots;
 }
 // Requeue only failed roots still referenced by the newest scene. Never
 // resurrect stale heap addresses or reset successful unrelated resources.
 void recoverObserved(uint32_t now){
  if(failedRoots_.empty()||(recoveryStarted_&&uint32_t(now-lastRecoveryAt_)<RecoveryIntervalMs))return;
  recoveryStarted_=true;lastRecoveryAt_=now;
  for(const auto&r:lastRoots_){
   auto it=failedRoots_.find(r);if(it==failedRoots_.end()||uint32_t(now-it->second)<RecoveryIntervalMs)continue;
   retryRoot(r);
  }
 }
 // Visit the queued inventory at most once per pass so delayed retries
 // cannot spin. There is no fixed task count: the caller supplies its
 // remaining Scene time budget, checked between complete resource jobs.
 template<class Read,class Bank,class Clock,class Notify,class Continue>void workUntil(Read read,Bank&bank,Clock clock,Notify notify,Continue more){
  recoverObserved(clock());
  promote(clock(),more);
  const auto max=readyCount();
  for(size_t i=0;i<max&&readyCount()&&more();++i){
   auto&q=select();Job job=q.front();q.pop_front();const Root r=job.root;const auto jobAt=clock();
   uint32_t failedAt=0,failedBytes=0;
   auto checked=[&](uint32_t at,void*out,size_t n){
    const bool ok=read(at,out,n);if(!ok&&!failedAt){failedAt=at;failedBytes=uint32_t(n);}return ok;
   };
   bool ok=false;
   captureRoot(bank,r,0);
   switch(r.kind){
    case Shape:ok=captureShape(checked,bank,r.address,&scratch_);break;
    case Tile:ok=captureTile(checked,bank,r.address,r.second);break;
    case Voxel:ok=captureVoxel(checked,bank,r.address,r.second);break;
    case Name:ok=captureName(checked,bank,r.address,r.second?r.second:128);break;
    default:ok=metadata(checked,bank,r,[&](Root child){add(child);},&scratch_);break;
   }
   captureRoot(bank,{KindCount,0,0},0);
   const uint32_t jobMs=uint32_t(clock()-jobAt);
   // Large immutable loads are atomic. Record the exact root and duration
   // instead of hiding its cost in a scene-wide average. No false read miss.
   if(jobMs>=8)notify(Report{r,Result::SlowJob,job.failures+1,0,jobMs});
   if(ok){++readyByKind_[unsigned(r.kind)];notify(Report{r,Result::Ready,job.failures+1,0,0});continue;}
   ++job.failures;notify(Report{r,job.failures<3?Result::Retry:Result::Failed,job.failures,failedAt,failedBytes});
   if(job.failures<3){job.retryAt=clock()+500*job.failures;cooling_[lane(r.kind)][job.failures-1].push_back(job);}else{++failedByKind_[unsigned(r.kind)];failedRoots_[r]=clock();}
  }
  if(dropped_){notify(Report{{Raw,0,0},Result::InventoryFull,dropped_,0,0});dropped_=0;}
 }
 template<class Read,class Bank,class Clock,class Notify>void work(Read read,Bank&bank,Clock clock,Notify notify){
  const auto start=clock();workUntil(read,bank,clock,notify,[&]{return uint32_t(clock()-start)<4;});
 }
 template<class Read,class Bank,class Clock>void work(Read read,Bank&bank,Clock clock){work(read,bank,clock,[](const Report&){});}
 size_t readyCount()const{return queues_[0].size()+queues_[1].size()+queues_[2].size();}
 bool runnable(uint32_t now)const{
  if(readyCount())return true;for(const auto&lane:cooling_)for(const auto&q:lane)if(!q.empty()&&due(q.front(),now))return true;return false;
 }
 size_t pending()const{return pending(0)+pending(1)+pending(2);}
 size_t pending(unsigned lane)const{return lane<queues_.size()?queues_[lane].size()+cooling_[lane][0].size()+cooling_[lane][1].size():0;}
 size_t discovered()const{return known_.size();}
 const auto&discoveredByKind()const{return discoveredByKind_;}
 const auto&readyByKind()const{return readyByKind_;}
 const auto&failedByKind()const{return failedByKind_;}
};
}}
