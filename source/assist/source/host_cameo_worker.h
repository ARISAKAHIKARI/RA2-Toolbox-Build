#pragma once
#include "unit_info_panel_cameos.h"
#include "../../external_reader/source/camera_assets.h"
#include "../../external_reader/source/shared_reader.h"
#include "../../shared/source/latest_worker.h"
#include <memory>
#include <map>

namespace hostcameo {
// HUD icons consume the same producer publication and raw artwork bank.
using ResourceReader=external::ReadSession;
struct Request {
 std::shared_ptr<const external::ProcessConnection> connection;
 uint32_t match=0,type=0,ticket=0,scenario=0,cells=0;
};
enum class Outcome:uint8_t { Invalid, WorldMismatch, AssetPending, DecodeFailed, Ready, Provisional, Exception };
struct Completion {uint32_t ticket=0,type=0;unitpanelcameo::Icon icon;Outcome outcome=Outcome::Invalid;uint32_t bind=0,displayRead=0;unitpanelcameo::Attempt attempt;};
struct Diagnostics {uint64_t requests=0,ready=0,provisional=0,pending=0,decodeFailed=0,worldMismatch=0,invalid=0,exceptions=0,timeouts=0,identityRejected=0,resets=0,scopePending=0,palettePending=0,imagePending=0;uint32_t lastPendingType=0,lastPendingBind=0,lastDisplayRead=0,activeTicket=0,activeAge=0,lastFailureType=0,lastTimeoutType=0;unitpanelcameo::Attempt lastFailureAttempt;unitpanelcameo::Attempt lastAttempt;};
class Decoder {
 ResourceReader reader_;
 external::cameraassets::Context<ResourceReader> assets_{reader_};
 unitpanelcameo::Cache decoder_;
 uint64_t generation_=0;uint32_t match_=0;
 inline static thread_local Decoder* active_=nullptr;
 static bool files(const char*name,std::vector<uint8_t>&out){
  return active_&&active_->assets_.cameo(name,out);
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
  if(generation_!=r.connection->generation||match_!=r.match){
   assets_.retire();decoder_.clear();reader_.close();
   generation_=r.connection->generation;match_=r.match;
  }
  reader_.forbidRemoteReads();
  if(!reader_.open(r.connection->pid)||reader_.generation()!=r.connection->generation){result->outcome=Outcome::WorldMismatch;return result;}
  reader_.setWorldDemand(worldframe::Resources);
  external::WorldFrameScope scope(reader_,r.match);
  result->bind=uint32_t(reader_.lastWorldBind);result->displayRead=uint32_t(reader_.lastDisplayRead);
  if(!scope){result->outcome=Outcome::AssetPending;unitpanelcameo::finishAttempt(result->icon,GetTickCount(),true,true);return result;}
  if(!world(r)){result->outcome=Outcome::WorldMismatch;unitpanelcameo::finishAttempt(result->icon,GetTickCount(),false,false);return result;}
  assets_.identity(r.connection->pid,r.match,false);
  // A pending shared archive probe must not block loose-file or native SHP
  // and palette fallbacks. Keep this worker independent of the UI thread.
  // The existing file callback is a plain function pointer. Bind it only
  // within this worker invocation; no global Host asset context is borrowed.
  struct Bind {Decoder*&slot;Bind(Decoder*&s,Decoder*p):slot(s){slot=p;}~Bind(){slot=nullptr;}} bind(active_,this);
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
  bool metadataPending=false;
  decoder_.loadOne(read,[&](um::Type&t){assets_.resolveCameo(t);metadataPending=!assets_.cameoCatalog.ready();},&files,r.type,GetTickCount(),result->icon,&result->attempt);
  // A failed published resource read is an incomplete input, not a permanent
  // SHP decode failure. Do not clear a successful icon for optional misses.
  const bool pending=metadataPending||assets_.files.pending()||(!result->icon.ready&&resourceMissing);
  const bool sameWorld=world(r);
  unitpanelcameo::finishAttempt(result->icon,GetTickCount(),sameWorld,pending);
  if(pending||!sameWorld)decoder_.clear(); // retry provisional palette/metadata on the worker
  result->outcome=!sameWorld?Outcome::WorldMismatch:result->icon.ready?
   (pending?Outcome::Provisional:Outcome::Ready):(pending?Outcome::AssetPending:Outcome::DecodeFailed);
  return result;
 }
 void retire(){assets_.retire();decoder_.clear();reader_.close();generation_=0;match_=0;}
};
// Single shared Host service, used from the owner/UI thread. Each miss is
// a bounded value request, with one outstanding load. No read, file open,
// parse or decode in the owner or paint path. Other HUD clients can use
// request/get with the same identity instead of owning another decoder.
class Manager {
 Decoder decoder_;
 asyncwork::Latest<Request,Completion> worker_{[this](const Request&r){
  try{return decoder_.load(r);}
  catch(...){auto failed=std::make_shared<Completion>();failed->ticket=r.ticket;failed->type=r.type;failed->icon.retryAt=GetTickCount();failed->outcome=Outcome::Exception;return std::shared_ptr<const Completion>(failed);}
 }};
 std::map<uint32_t,unitpanelcameo::Icon> icons_;
 Diagnostics diagnostics_;
 uint64_t generation_=0;uint32_t match_=0,scenario_=0,cells_=0,serial_=0,active_=0,activeType_=0,revision_=0,started_=0;
 std::shared_ptr<const external::ProcessConnection> connection_;
 void reset(){
  active_=activeType_=0;icons_.clear();++revision_;++diagnostics_.resets;
  worker_.retire([this]{decoder_.retire();});
 }
public:
 uint32_t revision()const{return revision_;}
 // Keep the producer's resource lease alive while an already scheduled
 // request waits for its first matching scene publication or decodes it.
 bool inFlightFor(uint32_t match)const{return active_&&match&&match_==match;}
 Diagnostics diagnostics()const{auto result=diagnostics_;result.activeTicket=active_;result.activeAge=active_?uint32_t(GetTickCount()-started_):0;return result;}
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
    case Outcome::Exception:++diagnostics_.exceptions;break;
    default:++diagnostics_.invalid;break;
   }
   if(unitpanelcameo::adoptAttempt(icons_[result->type],result->icon))++revision_;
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
 // Subscription must remain live through a decode retry's backoff.
 bool needsResources(uint32_t type)const{
  if(type<0x10000||type>=0x80000000u)return false;
  const auto it=icons_.find(type);return it==icons_.end()||!it->second.ready||it->second.provisional;
 }
 bool request(uint32_t type,uint32_t now){
  if(active_)return false;
  if(!connection_||!match_||!scenario_||!cells_||type<0x10000||type>=0x80000000u){++diagnostics_.identityRejected;return false;}
  const auto it=icons_.find(type);
  if(it!=icons_.end()&&!unitpanelcameo::needsAttempt(it->second,now))return false;
  if(!++serial_)++serial_;
  active_=serial_;activeType_=type;started_=now;
  try{worker_.submit({connection_,match_,type,serial_,scenario_,cells_});}
  catch(...){active_=activeType_=0;++diagnostics_.exceptions;return false;}
  ++diagnostics_.requests;return true;
 }
};
inline Manager& manager(){static Manager instance;return instance;}
}
