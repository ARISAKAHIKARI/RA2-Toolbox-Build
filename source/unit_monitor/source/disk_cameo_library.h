#pragma once
#include "../../external_reader/source/game_asset_files.h"
#include "../../external_reader/source/cameo_catalog.h"
#include "../../shared/source/latest_worker.h"
#include "../../shared/source/automatic_log.h"
#include "cameo_reader.h"
#include <set>
namespace um { namespace diskcameos {
struct Image {
 std::string file;
 std::array<uint8_t,IW*IH> indices{};
 uint64_t pcxToken=0;
 std::array<uint32_t,IW*IH> argb{};
};
struct Library {
 std::wstring root,resourceRoot;
 uint64_t serial=0;
 bool ready=false;
 std::map<std::string,std::shared_ptr<const Image>> types;
 std::vector<uint8_t> palette;
 unsigned mapped=0,missing=0,unmapped=0;
 const Image* get(const std::string&id)const{
  auto i=types.find(external::assets::name(id));return i==types.end()?nullptr:i->second.get();
 }
};
struct DiskReader {
 std::wstring executable;
 unsigned forbidden=0;
 uint64_t generation()const{return 1;}
 bool imagePath(wchar_t*out,DWORD*n){if(!n||executable.size()>=*n)return false;std::copy(executable.begin(),executable.end(),out);out[executable.size()]=0;*n=DWORD(executable.size());return true;}
 bool readFresh(uint32_t,void*,size_t){++forbidden;return false;}
};
struct Request {std::wstring root;uint64_t serial=0;std::shared_ptr<const Library> previous;};
inline std::wstring widen(const std::string&s){return {s.begin(),s.end()};}
inline bool sameRoot(const std::wstring&a,const std::wstring&b){return CompareStringOrdinal(a.c_str(),int(a.size()),b.c_str(),int(b.size()),TRUE)==CSTR_EQUAL;}
inline std::wstring headerHex(const std::vector<uint8_t>&b){
 static const wchar_t digits[]=L"0123456789ABCDEF";std::wstring out;
 for(size_t i=0;i<std::min<size_t>(32,b.size());++i){out+=digits[b[i]>>4];out+=digits[b[i]&15];}return out;
}
// The executable can live inside a launcher directory (e.g. HT). Search
// only its own directory and a bounded set of ancestors, never a drive or
// network-server root discovered by walking upwards. No CWD or fixed path.
inline std::vector<std::wstring> candidateRoots(std::wstring root){
 std::vector<std::wstring> out;
 auto sep=[](wchar_t c){return c==L'\\'||c==L'/';};
 if(root.empty()||!sep(root.back()))return out;
 for(unsigned i=0;i<4;++i){
  out.push_back(root);
  while(!root.empty()&&sep(root.back()))root.pop_back();
  const auto slash=root.find_last_of(L"\\/");
  if(slash==std::wstring::npos||slash==0)break;
  root.resize(slash+1);
  if(root.size()==3&&root[1]==L':')break;
  if(root.size()>2&&sep(root[0])&&sep(root[1])&&root.find_first_of(L"\\/",2)==root.size()-1)break;
 }
 return out;
}
// Ordered, independent verified MIX directories. Files keeps its own
// directory/byte-cache identity, so same-name archives at different roots
// cannot collide. A valid platform asset takes precedence over the base.
struct DiskLayers {
 using Files=external::assets::Files;
 using Bytes=external::assets::ArchiveByteBank::Bytes;
 std::vector<std::unique_ptr<Files>> layers;
 unsigned forbidden=0;
 bool add(const std::wstring&root){
  DiskReader reader{root+L"game.exe"};
  auto layer=std::make_unique<Files>();auto&disk=*layer;
  disk.update(reader,1,1,true);
  forbidden+=reader.forbidden;
  autolog::write(L"disk-cameo-root-candidate path="+root+L" archives="+std::to_wstring(disk.count())+L" verified="+std::to_wstring(disk.verified())+L" inventory="+disk.diagnosticArchiveInventory());
  if(!disk.verified())return false;
  layers.push_back(std::move(layer));return true;
 }
 Bytes pin(const std::string&nm){
  for(auto&disk:layers)if(auto b=disk->pin(nm))return b;
  return {};
 }
 template<class Valid>bool loadValidated(const std::string&nm,std::vector<uint8_t>&out,Valid valid){
  for(auto&disk:layers)if(disk->loadValidated(nm,out,valid))return true;
  return false;
 }
 size_t count()const{size_t n=0;for(const auto&disk:layers)n+=disk->count();return n;}
 bool verified()const{return !layers.empty();}
 std::wstring diagnosticLocations(const std::string&nm)const{
  std::wstring out;
  for(size_t i=0;i<layers.size();++i){
   auto at=layers[i]->diagnosticLocations(nm);if(at==L"not-indexed")continue;
   if(!out.empty())out+=L",";out+=std::to_wstring(i)+L":"+at;
  }
  return out.empty()?L"not-indexed":out;
 }
};
// Pure installation scan. No game process handle, match or production state.
inline std::shared_ptr<const Library> build(const Request&r){
 SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
 using namespace external::assets;
 auto result=std::make_shared<Library>();result->root=r.root;result->serial=r.serial;
 DiskLayers disk;CameoCatalog catalog;
 std::vector<uint8_t> palette;bool paletteReady=false;
 for(const auto&root:candidateRoots(r.root)){
  if(!disk.add(root))continue;
  result->resourceRoot=root;
  catalog.clear();catalog.updatePinned([&](const char*n){return disk.pin(n);},1);
  paletteReady=disk.loadValidated("CAMEO.PAL",palette,validCameoAsset);
  // Stop at the nearest complete resource installation. Do not import
  // more distant, unrelated installations after a usable root is found.
  // A partial platform INI and a palette do not prove the full base art exists.
  // Keep bounded verified parent layers available for positive icon fallback.
  std::vector<uint8_t> probe;
  const bool baseIcon=disk.loadValidated("GIICON.SHP",probe,validCameoAsset)||disk.loadValidated("ADOGICON.SHP",probe,validCameoAsset);
  const bool yrIcon=disk.loadValidated("INITICON.SHP",probe,validCameoAsset)||disk.loadValidated("BRUTICON.SHP",probe,validCameoAsset);
  autolog::write(L"disk-cameo-coverage root="+root+L" base="+std::to_wstring(baseIcon)+L" yr="+std::to_wstring(yrIcon)+L" language="+disk.diagnosticLocations("CAMEO.MIX")+L" langmd="+disk.diagnosticLocations("CAMEOMD.MIX"));
  if(catalog.ready()&&paletteReady&&baseIcon&&yrIcon)break;
 }
 std::set<std::string> ids;
 std::vector<CameoCatalog> localCatalogs;
 for(auto&layer:disk.layers){
  CameoCatalog local;local.updatePinned([&](const char*n){return layer->pin(n);},layer->revision());
  // Include every distinct verified INI copy, including lower-priority
  // Yuri's Revenge metadata shadowed by a platform's partial override.
  for(const char*n:{"RULESMD.INI","RULES.INI","ARTMD.INI","ART.INI"}){
   const bool rules=std::string(n).find("RULES")==0;
   for(const auto&bytes:layer->pinMetadataCopies(n)){
    local.addPresentationMetadata(rules,bytes);
    if(!rules)continue;ArtINI ini;ini.parse(*bytes);
    for(const char*section:{"BuildingTypes","InfantryTypes","VehicleTypes","AircraftTypes"})
     for(const auto&id:ini.sectionValues(section))if(safe(id))ids.insert(name(id));
   }
  }
  localCatalogs.push_back(std::move(local));
 }
 unsigned reported=0;
 if(!ids.empty()){
  std::map<std::string,std::shared_ptr<const Image>> attempted;
  for(const auto&id:ids){
   auto candidates=catalog.presentationCandidates(id,"","",true);
   // A partial override INI may omit the base Art section entirely.
   // Keep per-root positive candidates instead of treating absence as a
   // tombstone. No runtime production permission enters this lookup.
   std::set<std::string> seen(candidates.begin(),candidates.end());
   for(const auto&local:localCatalogs)
    for(auto&file:local.presentationCandidates(id,"","",true))
     if(seen.insert(file).second)candidates.push_back(std::move(file));
   if(candidates.empty()){
    if(result->unmapped<24)autolog::write(L"disk-cameo-unmapped id="+widen(id));
    ++result->unmapped;continue;
   }
   ++result->mapped;bool found=false;
   for(const auto&file:candidates){
    auto hit=attempted.find(file);
    if(hit==attempted.end()){
     std::vector<uint8_t> bytes;auto image=std::make_shared<Image>();image->file=file;
     bool ok=disk.loadValidated(file,bytes,validCameoAsset);
     if(ok&&pcx::filename(file)){
      image->pcxToken=pcx::bank().load(bytes);
      auto original=pcx::bank().get(image->pcxToken);ok=bool(original);
      if(ok)pcx::resize(*original,image->argb,IW,IH);
     }else if(ok){
      ok=paletteReady&&decodeCameoBytes(bytes,image->indices.data());
      if(ok)for(size_t i=0;i<image->indices.size();++i){const unsigned index=image->indices[i];const auto*p=palette.data()+index*3;image->argb[i]=index?0xff000000u|(uint32_t(p[0])*4<<16)|(uint32_t(p[1])*4<<8)|uint32_t(p[2])*4:0;}
     }
     hit=attempted.emplace(file,ok?std::shared_ptr<const Image>(image):nullptr).first;
     if((!ok&&reported<24)||file=="NWEPICON.SHP"){
      if(!ok)++reported;
      auto raw=disk.pin(file);
      autolog::write(L"disk-cameo-file id="+widen(id)+L" file="+widen(file)+L" valid="+std::to_wstring(ok)+L" bytes="+std::to_wstring(raw?raw->size():0)+L" locations="+disk.diagnosticLocations(file)+L" header="+(raw?headerHex(*raw):L"-"));
     }
    }
    if(hit->second){result->types[id]=hit->second;found=true;break;}
   }
   if(!found)++result->missing;
  }
  result->palette=std::move(palette);
 }
 // Do not certify a partial faction catalogue simply because its mapped
 // subset decoded. Standard types that exist in Rules must have coverage.
 bool expectedCoverage=true;
 for(const char*id:{"GI","ADOG","INIT","BRUTE"})if(ids.count(id)&&!result->get(id))expectedCoverage=false;
 result->ready=!result->types.empty()&&result->missing==0&&expectedCoverage&&catalog.ready()&&!ids.empty()&&disk.verified();
 // Preserve successful same-installation images when a later scan fails.
 if(r.previous&&sameRoot(r.previous->root,r.root)){
  for(const auto&kv:r.previous->types)result->types.emplace(kv.first,kv.second);
  if(result->palette.empty())result->palette=r.previous->palette;
 }
 autolog::write(L"disk-cameo-library root="+r.root+L" archives="+std::to_wstring(disk.count())+L" verified="+std::to_wstring(disk.verified())+L" catalog="+std::to_wstring(catalog.ready())+L" palette="+std::to_wstring(paletteReady)+L" paletteLocations="+disk.diagnosticLocations("CAMEO.PAL")+L" ids="+std::to_wstring(ids.size())+L" mapped="+std::to_wstring(result->mapped)+L" readyIcons="+std::to_wstring(result->types.size())+L" missing="+std::to_wstring(result->missing)+L" unmapped="+std::to_wstring(result->unmapped)+L" forbiddenReads="+std::to_wstring(disk.forbidden)+L" resourceRoot="+result->resourceRoot+L" layers="+std::to_wstring(disk.layers.size()));
 return result;
}
class Service {
 std::mutex mutex_;
 std::wstring root_;
 DWORD requestedAt_=0;
 uint64_t serial_=0;
 asyncwork::Latest<Request,Library> worker_{build};
public:
 std::shared_ptr<const Library> requestPath(const std::wstring&image){
  auto slash=image.find_last_of(L"\\/");
  if(slash==std::wstring::npos)return {};
  auto root=image.substr(0,slash+1);
  std::lock_guard<std::mutex> lock(mutex_);
  auto current=worker_.get();const auto now=GetTickCount();
  if(!sameRoot(root_,root)){
   root_=root;worker_.invalidate();current.reset();requestedAt_=0;
  }
  if(!requestedAt_||((!current||!current->ready)&&DWORD(now-requestedAt_)>=60000)){
   requestedAt_=now;worker_.submit({root,++serial_,current});
  }
  return current&&sameRoot(current->root,root)?current:nullptr;
 }
 template<class Reader>std::shared_ptr<const Library> request(Reader&r){
  wchar_t path[32768]{};DWORD n=32768;if(!r.imagePath(path,&n))return {};return requestPath(std::wstring(path,n));
 }
};
inline Service& service(){static Service instance;return instance;}
}}
