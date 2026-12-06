#pragma once
#include "unit_info_panel_cameos.h"
#include "../../external_reader/source/camera_assets.h"
#include "../../external_reader/source/process_connection.h"
#include "../../shared/source/latest_worker.h"
#include <memory>
#include <map>

namespace hostcameo {
// Immutable connection, independent of the Host control reader and world
// snapshot. Only static resource/Type metadata reads are allowed here.
// Never use this reader for an actor, selection, order or dynamic world fact.
struct ResourceReader {
 std::shared_ptr<const external::ProcessConnection> connection;
 bool readLive(uint32_t at,void*out,size_t n){
  SIZE_T got=0;
  return connection&&connection->readable&&out&&at>=0x10000&&n&&
   uint64_t(at)+n<=0x80000000ull&&
   ReadProcessMemory(connection->handle,reinterpret_cast<const void*>(uintptr_t(at)),out,n,&got)&&got==n;
 }
 bool readFresh(uint32_t at,void*out,size_t n){return readLive(at,out,n);}
 bool imagePath(wchar_t*out,DWORD*n){return connection&&QueryFullProcessImageNameW(connection->handle,0,out,n);}
 uint64_t generation()const{return connection?connection->generation:0;}
};
struct Request {
 std::shared_ptr<const external::ProcessConnection> connection;
 uint32_t match=0,type=0,ticket=0,scenario=0,cells=0;
};
enum class Outcome:uint8_t { Invalid, WorldMismatch, AssetPending, DecodeFailed, Ready, Provisional, Exception };
struct Completion {uint32_t ticket=0,type=0;unitpanelcameo::Icon icon;Outcome outcome=Outcome::Invalid;};
struct Diagnostics {uint64_t requests=0,ready=0,provisional=0,pending=0,decodeFailed=0,worldMismatch=0,invalid=0,exceptions=0,timeouts=0,identityRejected=0,resets=0;};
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
  uint32_t scenario=0,cells=0;
  return reader_.connection&&reader_.connection->alive()&&
   reader_.readLive(0xA8B230,&scenario,4)&&scenario==r.scenario&&
   reader_.readLive(0x87F924,&cells,4)&&cells==r.cells;
 }
public:
 std::shared_ptr<const Completion> load(const Request&r){
  auto result=std::make_shared<Completion>();result->ticket=r.ticket;result->type=r.type;
  result->icon.retryAt=GetTickCount();
  if(!r.connection||!r.match||!r.scenario||!r.cells)return result;
  if(generation_!=r.connection->generation||match_!=r.match){
   assets_.retire();decoder_.clear();reader_.connection=r.connection;
   generation_=r.connection->generation;match_=r.match;
  }
  if(!world(r)){result->outcome=Outcome::WorldMismatch;unitpanelcameo::finishAttempt(result->icon,GetTickCount(),false,false);return result;}
  assets_.identity(r.connection->pid,r.match,false);
  // A pending shared archive probe must not block loose-file or native SHP
  // and palette fallbacks. Keep this worker independent of the UI thread.
  // The existing file callback is a plain function pointer. Bind it only
  // within this worker invocation; no global Host asset context is borrowed.
  struct Bind {Decoder*&slot;Bind(Decoder*&s,Decoder*p):slot(s){slot=p;}~Bind(){slot=nullptr;}} bind(active_,this);
  auto read=[&](uint32_t at,void*out,size_t n){return reader_.readLive(at,out,n);};
  bool metadataPending=false;
  decoder_.loadOne(read,[&](um::Type&t){assets_.resolveCameo(t);metadataPending=!assets_.cameoCatalog.ready();},&files,r.type,GetTickCount(),result->icon);
  const bool pending=metadataPending||assets_.files.pending();
  const bool sameWorld=world(r);
  unitpanelcameo::finishAttempt(result->icon,GetTickCount(),sameWorld,pending);
  if(pending||!sameWorld)decoder_.clear(); // retry provisional palette/metadata on the worker
  result->outcome=!sameWorld?Outcome::WorldMismatch:result->icon.ready?
   (pending?Outcome::Provisional:Outcome::Ready):(pending?Outcome::AssetPending:Outcome::DecodeFailed);
  return result;
 }
 void retire(){assets_.retire();decoder_.clear();reader_.connection.reset();generation_=0;match_=0;}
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
 uint64_t generation_=0;uint32_t match_=0,scenario_=0,cells_=0,serial_=0,active_=0,revision_=0,started_=0;
 std::shared_ptr<const external::ProcessConnection> connection_;
 void reset(){
  active_=0;icons_.clear();++revision_;++diagnostics_.resets;
  worker_.retire([this]{decoder_.retire();});
 }
public:
 uint32_t revision()const{return revision_;}
 Diagnostics diagnostics()const{return diagnostics_;}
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
   active_=0;
   if(icons_.size()>=256&&icons_.find(result->type)==icons_.end()){icons_.erase(icons_.begin());++revision_;}
   switch(result->outcome){
    case Outcome::Ready:++diagnostics_.ready;break;
    case Outcome::Provisional:++diagnostics_.provisional;break;
    case Outcome::AssetPending:++diagnostics_.pending;break;
    case Outcome::DecodeFailed:++diagnostics_.decodeFailed;break;
    case Outcome::WorldMismatch:++diagnostics_.worldMismatch;break;
    case Outcome::Exception:++diagnostics_.exceptions;break;
    default:++diagnostics_.invalid;break;
   }
   if(unitpanelcameo::adoptAttempt(icons_[result->type],result->icon))++revision_;
  }else if(uint32_t(now-started_)>=15000){
   // Recover even if a worker exception prevented publication; no join.
   active_=0;worker_.invalidate();++diagnostics_.timeouts;
  }
 }
 const unitpanelcameo::Icon* get(uint32_t type)const{
  const auto it=icons_.find(type);return it!=icons_.end()&&it->second.ready?&it->second:nullptr;
 }
 bool request(uint32_t type,uint32_t now){
  if(active_)return false;
  if(!connection_||!match_||!scenario_||!cells_||type<0x10000||type>=0x80000000u){++diagnostics_.identityRejected;return false;}
  const auto it=icons_.find(type);
  if(it!=icons_.end()&&!unitpanelcameo::needsAttempt(it->second,now))return false;
  if(!++serial_)++serial_;
  active_=serial_;started_=now;
  try{worker_.submit({connection_,match_,type,serial_,scenario_,cells_});}
  catch(...){active_=0;++diagnostics_.exceptions;return false;}
  ++diagnostics_.requests;return true;
 }
};
inline Manager& manager(){static Manager instance;return instance;}
}
