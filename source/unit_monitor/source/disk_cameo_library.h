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
 std::wstring root;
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
struct Request {std::wstring root;uint64_t serial=0;std::shared_ptr<const Library> prior;};
inline std::wstring widen(const std::string&s){return {s.begin(),s.end()};}
inline bool sameRoot(const std::wstring&a,const std::wstring&b){return CompareStringOrdinal(a.c_str(),int(a.size()),b.c_str(),int(b.size()),TRUE)==CSTR_EQUAL;}
inline std::wstring headerHex(const std::vector<uint8_t>&b){
 static const wchar_t digits[]=L"0123456789ABCDEF";std::wstring out;
 for(size_t i=0;i<std::min<size_t>(32,b.size());++i){out+=digits[b[i]>>4];out+=digits[b[i]&15];}return out;
}
// Pure installation scan. No game process handle, match or production state.
inline std::shared_ptr<const Library> build(const Request&r){
 SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
 using namespace external::assets;
 auto result=std::make_shared<Library>();result->root=r.root;result->serial=r.serial;
 if(r.prior&&sameRoot(r.prior->root,r.root))*result=*r.prior;
 result->serial=r.serial;result->mapped=result->missing=result->unmapped=0;
 DiskReader reader{r.root+L"game.exe"};Files disk;disk.update(reader,1,1,true);
 CameoCatalog catalog;catalog.updatePinned([&](const char*n){return disk.pin(n);},disk.revision());
 std::set<std::string> ids;
 for(const char*n:{"RULES.INI","RULESMD.INI"}){
  auto bytes=disk.pin(n);if(!bytes)continue;ArtINI ini;
  if(!ini.parsePinned(bytes))continue;
  for(const char*section:{"BuildingTypes","InfantryTypes","VehicleTypes","AircraftTypes"})
   for(const auto&id:ini.sectionValues(section))if(safe(id))ids.insert(name(id));
 }
 std::vector<uint8_t> palette;
 const bool paletteReady=disk.loadValidated("CAMEO.PAL",palette,validCameoAsset);
 unsigned reported=0;
 if(!ids.empty()){
  std::map<std::string,std::shared_ptr<const Image>> attempted;
  for(const auto&id:ids){
   const auto candidates=catalog.presentationCandidates(id,"","",true);
   if(candidates.empty()){++result->unmapped;continue;}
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
 result->ready=(paletteReady||(result->mapped>0&&!result->missing))&&catalog.ready()&&!ids.empty()&&disk.verified();
 autolog::write(L"disk-cameo-library root="+r.root+L" archives="+std::to_wstring(disk.count())+L" verified="+std::to_wstring(disk.verified())+L" catalog="+std::to_wstring(catalog.ready())+L" palette="+std::to_wstring(paletteReady)+L" paletteLocations="+disk.diagnosticLocations("CAMEO.PAL")+L" ids="+std::to_wstring(ids.size())+L" mapped="+std::to_wstring(result->mapped)+L" readyIcons="+std::to_wstring(result->types.size())+L" missing="+std::to_wstring(result->missing)+L" unmapped="+std::to_wstring(result->unmapped)+L" forbiddenReads="+std::to_wstring(reader.forbidden));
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
  if(!requestedAt_||((!current||!current->ready)&&DWORD(now-requestedAt_)>=15000)){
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
