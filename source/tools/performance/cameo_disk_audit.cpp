// Real installation diagnostic. Uses the production Files, Rules/Art,
 // validation and SHP decoder, without attaching to any running game.
#define NOMINMAX
#include "../../external_reader/source/game_asset_files.h"
#include "../../external_reader/source/cameo_catalog.h"
#include "../../unit_monitor/source/cameo_reader.h"
#include <shellapi.h>
#include <iostream>
#include <set>
using namespace external::assets;
struct DiskReader {
 std::wstring executable;
 unsigned forbiddenReads=0;
 uint64_t generation()const{return 1;}
 bool imagePath(wchar_t*out,DWORD*n){
  if(!n||executable.size()>=*n)return false;
  std::copy(executable.begin(),executable.end(),out);out[executable.size()]=0;
  *n=DWORD(executable.size());return true;
 }
 bool readFresh(uint32_t,void*,size_t){++forbiddenReads;return false;}
};
static Files files;
static bool load(const char*n,std::vector<uint8_t>&out){return files.loadValidated(n,out,um::validCameoAsset);}
int main(){
 int count=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&count);
 if(!argv||count!=2){std::cerr<<"Usage: RA2CameoAudit.exe <game installation directory>\n";if(argv)LocalFree(argv);return 2;}
 std::wstring root=argv[1];LocalFree(argv);
 if(root.empty())return 2;if(root.back()!=L'\\'&&root.back()!=L'/')root+=L'\\';
 DiskReader reader{root+L"game.exe"};
 files.update(reader,1,1,true);
 CameoCatalog catalog;catalog.updatePinned([](const char*n){return files.pin(n);},files.revision());
 std::cout<<"archives="<<files.count()<<" verified="<<files.verified()<<" pending="<<files.pending()<<" catalogReady="<<catalog.ready()<<"\n";
 std::set<std::string> ids;
 for(const auto*n:{"RULES.INI","RULESMD.INI","ART.INI","ARTMD.INI","CAMEO.PAL"}){
  auto bytes=files.pin(n);std::cout<<n<<" bytes="<<(bytes?bytes->size():0)<<"\n";
  if(!bytes||std::string(n).find("RULES")!=0)continue;
  ArtINI ini;ini.parsePinned(bytes);
  for(const auto* section:{"BuildingTypes","InfantryTypes","VehicleTypes","AircraftTypes"})
   for(auto id:ini.sectionValues(section))if(safe(id))ids.insert(name(id));
 }
 static um::Snapshot palette{};
 const bool pal=um::readCameoPalette([&](uint32_t p,void*d,size_t n){return reader.readFresh(p,d,n);},palette,load);
 // The attempted memory fallback is deliberately counted; never allow it
 // to be mistaken for a successful offline palette.
 std::cout<<"diskPalette="<<pal<<"\n";
 unsigned ok=0,missing=0,unmapped=0;
 for(const auto&id:ids){
  const auto names=catalog.presentationCandidates(id,"","",true);
  if(names.empty()){++unmapped;std::cout<<id<<" NO_CAMEO_MAPPING\n";continue;}
  bool found=false;
  for(const auto&n:names){
   std::vector<uint8_t> bytes;
   if(!files.loadValidated(n,bytes,um::validCameoAsset)){
    auto raw=files.pin(n);std::cout<<id<<" "<<n<<" "<<(raw?"DECODE_FAILED":"FILE_MISSING")<<" bytes="<<(raw?raw->size():0)<<"\n";continue;
   }
   const bool direct=um::pcx::filename(n);const bool ready=pal||direct;
   std::cout<<id<<" "<<n<<" "<<(ready?"OK":"PALETTE_MISSING")<<" bytes="<<bytes.size()<<"\n";
   if(ready){found=true;break;}
  }
  if(found)++ok;else ++missing;
 }
 std::cout<<"SUMMARY types="<<ids.size()<<" ok="<<ok<<" missing="<<missing<<" unmapped="<<unmapped<<" forbiddenMemoryAttempts="<<reader.forbiddenReads<<"\n";
 return !catalog.ready()||missing||ids.empty()?1:0;
}
