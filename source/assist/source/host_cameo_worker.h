#pragma once
#include "unit_info_panel_cameos.h"
#include "../../unit_monitor/source/disk_cameo_library.h"
#include "../../external_reader/source/camera_assets.h"
#include "../../external_reader/source/shared_reader.h"
#include "../../shared/source/latest_worker.h"
#include <atomic>
#include <memory>
#include <map>

namespace hostcameo {
// HUD icons consume the same producer publication and raw artwork bank.
using ResourceReader=external::ReadSession;
struct Request {
 std::shared_ptr<const external::ProcessConnection> connection;
 uint32_t match=0,type=0,ticket=0,scenario=0,cells=0;
 std::string id; // From the current immutable tactical type metadata.
};
enum class Outcome:uint8_t { Invalid, WorldMismatch, TypeMismatch, AssetPending, DecodeFailed, Ready, Provisional, Exception };
struct Completion {uint32_t ticket=0,type=0;unitpanelcameo::Icon icon;Outcome outcome=Outcome::Invalid;uint32_t bind=0,displayRead=0;bool filesPending=false,resourceMissing=false,diskFallback=false,liveReady=false;unitpanelcameo::Attempt attempt;};
struct Diagnostics {
 uint64_t requests=0,ready=0,provisional=0,pending=0,decodeFailed=0,worldMismatch=0,invalid=0,exceptions=0,timeouts=0,identityRejected=0,resets=0,scopePending=0,palettePending=0,imagePending=0;
 // Distinguish work never dequeued (e.g. old-world cleanup spin) from
 // work actually blocked inside a decoder. Counts are worker observations,
 // not admission counts; invalidated jobs can finish without publication.
 uint64_t workerStarts=0,workerFinishes=0,workerRetirements=0;
 uint32_t workerTicket=0,lastPendingType=0,lastPendingBind=0,lastDisplayRead=0,activeTicket=0,activeAge=0,lastFailureType=0,lastTimeoutType=0;
 uint32_t lastFilesPending=0,lastResourceMissing=0,lastDiskFallback=0,lastLiveReady=0;
 unitpanelcameo::Attempt lastFailureAttempt,lastAttempt;
};
class Decoder {
 ResourceReader reader_;
 external::cameraassets::Context<ResourceReader> assets_{reader_};
 unitpanelcameo::Cache decoder_,diskDecoder_;
 external::assets::Files diskFiles_;
 external::assets::CameoCatalog diskCatalog_;
 uint64_t generation_=0;uint32_t match_=0,scenario_=0,cells_=0;
 inline static thread_local Decoder* active_=nullptr;
 static bool files(const char*name,std::vector<uint8_t>&out){
  return active_&&active_->assets_.cameoValidated(name,out,um::validCameoAsset);
 }
 static bool diskFiles(const char*name,std::vector<uint8_t>&out){
  return active_&&active_->diskFiles_.loadValidated(name,out,um::validCameoAsset);
 }
 bool world(const Request&r){
  const auto token=reader_.worldFrameToken();
  return token&&reader_.generation()==r.connection->generation&&token->key.match==r.match&&
   token->key.scenario==r.scenario&&token->key.cells==r.cells&&reader_.acceptsDisplayFrame(token);
 }
public:
 std::shared_ptr<const Completion> load(const Request&r){
  auto result=std::make_shared<Completion>();result->ticket=r.ticket;result->type=r.type;
  result->icon.retryAt=GetTickCount();
  if(!r.connection||!r.match||!r.scenario||!r.cells)return result;
  if(generation_!=r.connection->generation||match_!=r.match||scenario_!=r.scenario||cells_!=r.cells){
   retire();generation_=r.connection->generation;match_=r.match;scenario_=r.scenario;cells_=r.cells;
  }
  reader_.forbidRemoteReads();
  if(!reader_.open(r.connection->pid)||reader_.generation()!=r.connection->generation){result->outcome=Outcome::WorldMismatch;return result;}
  // Decode an installation baseline before binding the scene resource
  // publication. It uses only the ID from the verified tactical selection.
  struct Bind {Decoder*&slot;Bind(Decoder*&s,Decoder*p):slot(s){slot=p;}~Bind(){slot=nullptr;}} bind(active_,this);
  const auto library=um::diskcameos::service().request(reader_);
  if(library)if(const auto*image=library->get(r.id)){
   result->icon.argb=image->argb;result->icon.ready=true;result->icon.provisional=true;
  }
  if(!result->icon.ready){
   diskFiles_.update(reader_,r.connection->pid,r.match,true);
   diskCatalog_.updatePinned([&](const char*n){return diskFiles_.pin(n);},diskFiles_.revision());
   diskDecoder_.clear();
   diskDecoder_.loadDiskOne([&](const std::string&id){return um::firstDecodableCameo(diskCatalog_.presentationCandidates(id,"","",true),&diskFiles);},
    &diskFiles,r.id,GetTickCount(),result->icon);
  }
  auto pending=[&]{
   result->outcome=result->icon.ready?Outcome::Provisional:Outcome::AssetPending;
   unitpanelcameo::finishAttempt(result->icon,GetTickCount(),true,true);
  };
  reader_.setWorldDemand(worldframe::Resources);
  external::WorldFrameScope scope(reader_,r.match);
  result->bind=uint32_t(reader_.lastWorldBind);result->displayRead=uint32_t(reader_.lastDisplayRead);
  if(!scope){pending();return result;}
  if(!world(r)){result->outcome=Outcome::WorldMismatch;unitpanelcameo::finishAttempt(result->icon,GetTickCount(),false,false);return result;}
  assets_.identity(r.connection->pid,r.match,false);
  bool resourceMissing=false;
  // Read exact published strings without probing past their immutable extent.
  struct PublishedRead {
   ResourceReader&reader;bool&missing;
   bool operator()(uint32_t at,void*out,size_t n)const{
    const bool ok=reader.readPublishedResource(at,out,n);missing|=!ok;return ok;
   }
   bool cstring(uint32_t at,size_t limit,std::string&out)const{
    const bool ok=reader.readPublishedString(at,limit,out);missing|=!ok;return ok;
   }
  } read{reader_,resourceMissing};
  // Never let a disk-resolved filename masquerade as a positive live
  // override. The raw SHP path and a published INI/name are separate proof.
  char publishedID[24]{};
  const bool identified=read(r.type+0x24,publishedID,23)&&publishedID[0];
  if(identified&&!r.id.empty()&&external::assets::name(publishedID)!=external::assets::name(r.id)){
   result->outcome=Outcome::TypeMismatch;unitpanelcameo::finishAttempt(result->icon,GetTickCount(),false,false);return result;
  }
  if(!identified){pending();return result;}
  unitpanelcameo::Icon live;
  decoder_.clear(); // bounded worker refresh, including the palette
  const auto now=GetTickCount64();
  assets_.cameoCatalog.beginPresentation(now);
  bool diskMapping=false;
  decoder_.loadOne(read,[&](um::Type&t){
   char image[26]{};read(t.ptr+0x1F8,image,25);
   const auto candidates=assets_.cameoCatalog.publishedCandidates(assets_.files.revision()^(now/5000),t.id,image,t.cameo);
   auto file=um::firstDecodableCameo(candidates,&files);
   if(!um::pcx::filename(file)&&library)if(const auto*baseline=library->get(t.id)){
    if(um::pcx::filename(baseline->file)&&um::firstDecodableCameo({baseline->file},&files)==baseline->file){file=baseline->file;diskMapping=true;}
   }
   if(!um::pcx::filename(file)){
    auto diskNames=diskCatalog_.presentationCandidates(t.id,image,"",true);
    diskNames.erase(std::remove_if(diskNames.begin(),diskNames.end(),[](const auto&n){return !um::pcx::filename(n);}),diskNames.end());
    auto direct=um::firstDecodableCameo(diskNames,&files);if(!direct.empty()){file=std::move(direct);diskMapping=true;}
   }
   std::memset(t.cameo,0,sizeof t.cameo);if(file.size()<sizeof t.cameo)std::memcpy(t.cameo,file.data(),file.size());
  },&files,r.type,GetTickCount(),live,&result->attempt);
  if(live.ready){live.published=!diskMapping;result->icon=std::move(live);}
  const bool sameWorld=world(r);
  const bool filesPending=assets_.files.pending();
  const bool diskFallback=result->icon.ready&&!result->icon.published;
  const bool incomplete=filesPending||resourceMissing;
  const bool provisional=incomplete||diskFallback;
  result->filesPending=filesPending;result->resourceMissing=resourceMissing;
  result->diskFallback=diskFallback;result->liveReady=live.ready;
  unitpanelcameo::finishAttempt(result->icon,GetTickCount(),sameWorld,provisional);
  result->outcome=!sameWorld?Outcome::WorldMismatch:result->icon.ready?
   (provisional?Outcome::Provisional:Outcome::Ready):(incomplete?Outcome::AssetPending:Outcome::DecodeFailed);
  return result;
 }
 void retire(){assets_.retire();decoder_.clear();diskDecoder_.clear();diskFiles_.clear();diskCatalog_.clear();reader_.close();generation_=0;match_=scenario_=cells_=0;}
};
// Single shared Host service, used from the owner/UI thread. Each miss is
// a bounded value request, with one outstanding load. No read, file open,
// parse or decode in the owner or paint path. Other HUD clients can use
// request/get with the same identity instead of owning another decoder.
class Manager {
 Decoder decoder_;
 // These outlive the worker (including shutdown during destruction).
 std::atomic<uint64_t> workerStarts_{0},workerFinishes_{0},workerRetirements_{0};
 std::atomic<uint32_t> workerTicket_{0};
 asyncwork::Latest<Request,Completion> worker_{[this](const Request&r){
  workerTicket_.store(r.ticket,std::memory_order_relaxed);
  workerStarts_.fetch_add(1,std::memory_order_relaxed);
  struct Finished {Manager&self;~Finished(){
   self.workerFinishes_.fetch_add(1,std::memory_order_relaxed);
   self.workerTicket_.store(0,std::memory_order_relaxed);
  }} finished{*this};
  try{return decoder_.load(r);}
  catch(...){auto failed=std::make_shared<Completion>();failed->ticket=r.ticket;failed->type=r.type;failed->icon.retryAt=GetTickCount();failed->outcome=Outcome::Exception;return std::shared_ptr<const Completion>(failed);}
 }};
 std::map<uint32_t,unitpanelcameo::Icon> icons_;
 std::map<uint32_t,std::string> ids_;
 Diagnostics diagnostics_;
 uint64_t generation_=0;uint32_t match_=0,scenario_=0,cells_=0,serial_=0,active_=0,activeType_=0,revision_=0,started_=0;
 std::shared_ptr<const external::ProcessConnection> connection_;
 void reset(){
  active_=activeType_=0;icons_.clear();ids_.clear();++revision_;++diagnostics_.resets;
  worker_.retire([this]{workerRetirements_.fetch_add(1,std::memory_order_relaxed);decoder_.retire();});
 }
public:
 uint32_t revision()const{return revision_;}
 // Keep the producer's resource lease alive while an already scheduled
 // request waits for its first matching scene publication or decodes it.
 bool inFlightFor(uint32_t match)const{return active_&&match&&match_==match;}
 Diagnostics diagnostics()const{
  auto result=diagnostics_;result.activeTicket=active_;result.activeAge=active_?uint32_t(GetTickCount()-started_):0;
  result.workerStarts=workerStarts_.load(std::memory_order_relaxed);
  result.workerFinishes=workerFinishes_.load(std::memory_order_relaxed);
  result.workerRetirements=workerRetirements_.load(std::memory_order_relaxed);
  result.workerTicket=workerTicket_.load(std::memory_order_relaxed);return result;
 }
 void retire(){reset();connection_.reset();generation_=0;match_=scenario_=cells_=0;}
 void shutdown(){worker_.shutdown();}
 void identity(std::shared_ptr<const external::ProcessConnection> connection,uint32_t match,uint32_t scenario,uint32_t cells){
  const uint64_t generation=connection?connection->generation:0;
  if(generation!=generation_||match!=match_||scenario!=scenario_||cells!=cells_){
   reset();connection_=std::move(connection);generation_=generation;match_=match;scenario_=scenario;cells_=cells;
  }
 }
 void poll(uint32_t now){
  if(!active_)return;
  const auto result=worker_.get();
  if(result&&result->ticket==active_){
   active_=activeType_=0;
   if(icons_.size()>=256&&icons_.find(result->type)==icons_.end()){icons_.erase(icons_.begin());++revision_;}
   diagnostics_.lastFilesPending=result->filesPending;diagnostics_.lastResourceMissing=result->resourceMissing;
   diagnostics_.lastDiskFallback=result->diskFallback;diagnostics_.lastLiveReady=result->liveReady;
   switch(result->outcome){
    case Outcome::Ready:++diagnostics_.ready;break;
    case Outcome::Provisional:++diagnostics_.provisional;break;
    case Outcome::AssetPending:
     ++diagnostics_.pending;diagnostics_.lastPendingType=result->type;diagnostics_.lastPendingBind=result->bind;diagnostics_.lastDisplayRead=result->displayRead;diagnostics_.lastAttempt=result->attempt;
     if(result->attempt.stage==unitpanelcameo::AttemptStage::NotStarted)++diagnostics_.scopePending;
     else if(result->attempt.stage==unitpanelcameo::AttemptStage::Palette)++diagnostics_.palettePending;
     else ++diagnostics_.imagePending;
     break;
    case Outcome::DecodeFailed:++diagnostics_.decodeFailed;diagnostics_.lastFailureType=result->type;diagnostics_.lastFailureAttempt=result->attempt;break;
    case Outcome::WorldMismatch:++diagnostics_.worldMismatch;break;
    case Outcome::TypeMismatch:++diagnostics_.identityRejected;break;
    case Outcome::Exception:++diagnostics_.exceptions;break;
    default:++diagnostics_.invalid;break;
   }
   if(result->outcome==Outcome::TypeMismatch){
    if(icons_.erase(result->type))++revision_;
   }else if(unitpanelcameo::adoptAttempt(icons_[result->type],result->icon))++revision_;
  }else if(uint32_t(now-started_)>=15000){
   // Recover even if a worker exception prevented publication; no join.
   const uint32_t timedOut=activeType_;active_=activeType_=0;worker_.invalidate();++diagnostics_.timeouts;diagnostics_.lastTimeoutType=timedOut;
   // Back off the timed-out type instead of immediately resubmitting it at
   // the front of the visible page and starving all later icon types.
   if(timedOut){
    if(icons_.size()>=256&&icons_.find(timedOut)==icons_.end()){icons_.erase(icons_.begin());++revision_;}
    auto&icon=icons_[timedOut];icon.retryAt=now;icon.retryDelay=5000;
   }
  }
 }
 const unitpanelcameo::Icon* get(uint32_t type)const{
  const auto it=icons_.find(type);return it!=icons_.end()&&it->second.ready?&it->second:nullptr;
 }
 // Bind an observed tactical ID before scheduling/painting. A pointer
 // reused for another type invalidates pending work and retained pixels.
 void observeType(uint32_t type,std::string id){
  if(type<0x10000||type>=0x80000000u||id.empty()||id.size()>=24)return;
  id=external::assets::name(id);
  auto it=ids_.find(type);
  if(it!=ids_.end()&&it->second!=id){
   if(icons_.erase(type))++revision_;
   if(activeType_==type){active_=activeType_=0;worker_.invalidate();}
  }else if(it==ids_.end()&&ids_.size()>=512){
   if(icons_.erase(ids_.begin()->first))++revision_;ids_.erase(ids_.begin());
  }
  ids_[type]=std::move(id);
 }
 // Subscription must remain live through a decode retry's backoff.
 // Verified icons also receive a low-rate refresh for live overrides.
 bool needsResources(uint32_t type,uint32_t now)const{
  if(type<0x10000||type>=0x80000000u)return false;
  const auto it=icons_.find(type);return it==icons_.end()||!it->second.ready||it->second.provisional||uint32_t(now-it->second.retryAt)>=5000;
 }
 bool request(uint32_t type,uint32_t now){
  if(active_)return false;
  if(!connection_||!match_||!scenario_||!cells_||type<0x10000||type>=0x80000000u){++diagnostics_.identityRejected;return false;}
  const auto it=icons_.find(type);
  if(it!=icons_.end()&&!unitpanelcameo::needsAttempt(it->second,now)&&
     !(it->second.ready&&!it->second.provisional&&uint32_t(now-it->second.retryAt)>=5000))return false;
  if(!++serial_)++serial_;
  active_=serial_;activeType_=type;started_=now;
  const auto id=ids_.find(type);
  try{worker_.submit({connection_,match_,type,serial_,scenario_,cells_,id==ids_.end()?std::string{}:id->second});}
  catch(...){active_=activeType_=0;++diagnostics_.exceptions;return false;}
  ++diagnostics_.requests;return true;
 }
};
inline Manager& manager(){static Manager instance;return instance;}
}
