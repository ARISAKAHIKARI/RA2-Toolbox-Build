#pragma once
#include "sampler.h"
#include "../../external_reader/source/shared_reader.h"
#include "../../external_reader/source/monitor_world_source.h"
#include "../../external_reader/source/game_asset_files.h"
#include "../../external_reader/source/cameo_catalog.h"
#include <memory>

namespace um {
struct SampleRequest {uint64_t generation=0;uint32_t pid=0;uint64_t connection=0;};
struct SampleResult {
 SampleRequest request;std::shared_ptr<const Snapshot> snapshot;
 external::layout::Result probe{};DWORD readError=0,openError=0;
 worldframe::Key source{};
 bool sharedWorld=false,waitingForWorld=false;
};
// Owned exclusively by the sampling worker. Callbacks are synchronous and
// scoped to this task; neither the UI reader nor its page cache is shared.
class SamplingTask {
 std::unique_ptr<external::ReadSession> reader_;external::assets::LayeredFiles files_;external::assets::CameoCatalog diskCameos_;
 uint64_t generation_=0,connection_=0;uint32_t pid_=0,match_=0,filesCheckedAt_=0;bool filesChecked_=false;IconCache* cache_;
 worldframe::Key lastWorld_{};
 bool sharedWorld_=false;
 struct AssetReader {
  external::ReadSession& reader;bool published;
  bool imagePath(wchar_t*p,DWORD*n){return reader.imagePath(p,n);}
  uint64_t generation()const{return reader.generation()^(published?uint64_t(reader.publishedResourceInventory())*0xD6E8FEB86659FD93ull:0); }
  bool readFresh(uint32_t p,void*out,size_t n,external::readfallback::Location where=external::readfallback::Location::current()){return published?reader.readPublishedResource(p,out,n,where):reader.readLive(p,out,n,where);}
  bool cstring(uint32_t p,size_t limit,std::string&out,external::readfallback::Location where=external::readfallback::Location::current()){
   return published?reader.readPublishedString(p,limit,out,where):external::assets::resourceNameFallback([&](uint32_t at,void*dest,size_t n){return readFresh(at,dest,n,where);},p,limit,out);
  }
 };
 inline static thread_local SamplingTask* current_=nullptr;
 static bool memory(uint32_t p,void*out,size_t n,external::readfallback::Location where=external::readfallback::Location::current()){
  if(!current_)return false;auto&c=*current_;
  return c.sharedWorld_?c.reader_->readPublishedResource(p,out,n,where):c.reader_->readLive(p,out,n,where);
 }
 static bool artMemory(uint32_t p,void*out,size_t n){return memory(p,out,n);}
 static bool artString(uint32_t p,size_t limit,std::string&out){
  if(!current_)return false;
  AssetReader reader{*current_->reader_,current_->sharedWorld_};
  return reader.cstring(p,limit,out);
 }
 static bool sidebarMemory(uint32_t p,void*out,size_t n){
  auto&c=*current_;if(!c.sharedWorld_)return c.reader_->read(p,out,n);
  const auto token=c.reader_->worldFrameToken();return token&&token->read(p,out,n);
 }
 // Preserve semantic string reads and publication progress for LiveINI.
 // A plain function pointer loses both capabilities and falls back to
 // overlapping 64-byte reads when a published string is shorter.
 struct CameoReader {
  bool operator()(uint32_t p,void*out,size_t n,external::readfallback::Location where=external::readfallback::Location::current())const{return memory(p,out,n,where);}
  bool cstring(uint32_t p,size_t limit,std::string&out,external::readfallback::Location where=external::readfallback::Location::current())const{
   if(!current_)return false;
   AssetReader reader{*current_->reader_,current_->sharedWorld_};
   return reader.cstring(p,limit,out,where);
  }
  uint64_t progress()const{return current_&&current_->sharedWorld_?current_->reader_->publishedResourceProgress():0;}
 };
 external::assets::RuntimeCameos<CameoReader> cameos_{CameoReader{}};
 std::unique_ptr<Sampler<external::SharedReadView,external::NoResolve>> sampler_;
 void updateFiles(uint32_t match){
  if(match_!=match){cameos_.clear();diskCameos_.clear();files_.clear();match_=match;filesChecked_=false;}
  const auto now=GetTickCount();if(filesChecked_&&uint32_t(now-filesCheckedAt_)<250)return;
  filesChecked_=true;filesCheckedAt_=now;
  AssetReader art{*reader_,sharedWorld_};files_.update(art,*reader_,pid_,match_);
  auto&disk=files_.installation();
  diskCameos_.updatePinned([&](const char*name){return disk.pin(name);},disk.revision());
 }
 static bool load(const char*name,std::vector<uint8_t>&out){auto&c=*current_;return c.files_.load(name,out);}
 static bool loadDisk(const char*name,std::vector<uint8_t>&out){return current_->files_.installation().load(name,out);}
 static void resolveDisk(Type&t,uint32_t match){
  auto&c=*current_;c.updateFiles(match);
  auto file=c.diskCameos_.resolve(t.id,"","",false,true);
  std::memset(t.cameo,0,sizeof t.cameo);if(file.size()<sizeof t.cameo)std::memcpy(t.cameo,file.data(),file.size());
 }
 static void resolve(Type&t,uint32_t match){
  auto&c=*current_;c.updateFiles(match);
  char image[26]{};memory(t.ptr+0x1F8,image,25);
  const auto now=GetTickCount64();c.cameos_.beginPresentation(now);
  // Native metadata, when positively observed, wins; disk baseline can map
  // unmaterialized types even when native cameo is empty or None.
  const uint64_t generation=c.files_.revision()^(c.sharedWorld_?
   uint64_t(c.reader_->publishedResourceInventory())*0xD6E8FEB86659FD93ull:now/5000);
  auto file=c.cameos_.resolvePublished(generation,t.id,image,t.cameo);
  if(file.empty())file=c.diskCameos_.resolve(t.id,"","",false,true);
  memset(t.cameo,0,sizeof t.cameo);if(file.size()<sizeof t.cameo)memcpy(t.cameo,file.data(),file.size());
 }
 void reset(){sampler_.reset();files_.clear();cameos_.clear();diskCameos_.clear();reader_.reset();lastWorld_={};sharedWorld_=false;match_=0;filesChecked_=false;}
public:
 explicit SamplingTask(IconCache*cache):cache_(cache){}
 std::shared_ptr<const SampleResult> run(const SampleRequest&request){
  if(request.generation!=generation_||request.pid!=pid_||request.connection!=connection_){reset();generation_=request.generation;pid_=request.pid;connection_=request.connection;}
  if(!pid_)return {};
  auto result=std::make_shared<SampleResult>();result->request=request;
  result->sharedWorld=external::hasMonitorWorldProducer(pid_,connection_);
  if(!reader_||sharedWorld_!=result->sharedWorld){
   reset();sharedWorld_=result->sharedWorld;reader_=std::make_unique<external::ReadSession>();
   // The integrated monitor is a true publication-only consumer, even
   // during exceptions, failed scopes or accidental legacy read calls.
   if(sharedWorld_)reader_->forbidRemoteReads();
  }
  if(!reader_->open(pid_)){result->openError=reader_->lastOpenError;result->snapshot=std::make_shared<const Snapshot>();return result;}
  if(reader_->generation()!=request.connection)return {};
  struct Binding {SamplingTask*previous;Binding(SamplingTask*p):previous(current_){current_=p;}~Binding(){current_=previous;}} binding(this);
  if(!sampler_)sampler_=std::make_unique<Sampler<external::SharedReadView,external::NoResolve>>(
    external::SharedReadView{reader_.get()},external::NoResolve{},cache_,load,resolve,artMemory,sidebarMemory,loadDisk,resolveDisk,artString);
  if(sharedWorld_){
   reader_->setWorldDemand(worldframe::MonitorStats|worldframe::Resources);
   external::WorldFrameScope world(*reader_,0);
   if(!world){result->waitingForWorld=true;return result;}
   result->source=reader_->worldFrameToken()->key;
   const bool changed=lastWorld_.match&&!lastWorld_.sameWorld(result->source);
   if(changed){sampler_->reset();files_.clear();cameos_.clear();diskCameos_.clear();match_=0;filesChecked_=false;}
   lastWorld_=result->source;
   if(match_)updateFiles(match_);
   const auto&snapshot=sampler_->sample(GetTickCount(),true);
   if(world.complete()&&snapshot.status==1)result->snapshot=std::make_shared<const Snapshot>(snapshot);
   else{
    result->waitingForWorld=true;
    // Retain a valid sample on a page miss, but clear it if the source world
    // changed underneath the monitor and the new statistics are incomplete.
    if(changed)result->snapshot=std::make_shared<const Snapshot>();
   }
  }else {if(match_)updateFiles(match_);result->snapshot=std::make_shared<const Snapshot>(sampler_->sample(GetTickCount(),true));}
  result->probe=sampler_->probe();result->readError=reader_->lastReadError;return result;
 }
};
}
