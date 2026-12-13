#include "../../external_reader/source/cameo_catalog.h"
#include "../../unit_monitor/source/core.h"
#include "../../unit_monitor/source/cameo_reader.h"
#include <cassert>
#include <map>
#include <iostream>
using namespace external::assets;
static std::map<std::string,std::vector<uint8_t>> files;
static bool loadFile(const char* path,std::vector<uint8_t>& out){
 auto it=files.find(name(path));
 if(it==files.end())return false;
 out=it->second;return true;
}
struct Cache {
 int writes=0;
 bool restore(um::Type&,um::Snapshot&){return false;}
 void remember(const um::Type&,const um::Snapshot&){++writes;}
};
int main(){
 std::map<std::string,std::string> ini{{"RULESMD.INI","[E1]\nImage=GI\n[LONG]\nImage=LongArt\n[ALIAS]\nImage=Root\n[EMPTY]\nImage=NoIcon\n"},
 {"ARTMD.INI","[GI]\nCameo=giicon\nAltCameo=gielite.shp\n[LongArt]\nCameo=long_mod_specific_infantry_icon.shp\n[Root]\nImage=Final\n[Final]\nCameo=aliasicon.shp\n[NoIcon]\nCameo=none\n[LOOP]\nImage=LOOP\n"}};
 auto load=[&](const char*n,std::vector<uint8_t>&b){auto i=ini.find(n);if(i==ini.end())return false;b.assign(i->second.begin(),i->second.end());return true;};
 // Parse a shared immutable file once across art/Rules and cameo readers.
 {
  auto make=[](const std::string&v){return std::make_shared<const std::vector<uint8_t>>(v.begin(),v.end());};
  auto source=make("[GI]\nCameo=shared.shp\nEmpty=\n");
  ArtINI first,second;assert(first.parsePinned(source)&&second.parsePinned(source));
  assert(first.parsedPin()&&first.parsedPin()==second.parsedPin());
  std::string empty;assert(first.find("gi","empty",empty)&&empty.empty());
  auto replacement=make("[GI]\nCameo=changed.shp\n");
  assert(second.parsePinned(replacement)&&first.parsedPin()!=second.parsedPin());
  assert(first.get("GI","CAMEO")=="shared.shp"&&second.get("GI","CAMEO")=="changed.shp");
  const std::string extra="[GI]\nCameo=local.shp\n";first.parse({extra.begin(),extra.end()});
  assert(first.get("GI","CAMEO")=="local.shp"&&second.get("GI","CAMEO")=="changed.shp");
  CameoCatalog pinned;auto rules=make("[E1]\nImage=GI\n");
  pinned.updatePinned([&](const char*n)->ArchiveByteBank::Bytes{
   if(std::string(n)=="RULESMD.INI")return rules;
   if(std::string(n)=="ARTMD.INI")return source;
   return {};
  },1);
  assert(pinned.resolve("E1","","")=="SHARED.SHP");
  CameoCatalog cold;
  bool available=false;
  auto delayed=[&](const char*n)->ArchiveByteBank::Bytes{
   if(std::string(n)=="RULESMD.INI")return rules;
   if(available&&std::string(n)=="ARTMD.INI")return source;
   return {};
  };
  cold.updatePinned(delayed,9);assert(!cold.ready()&&cold.presentationCandidates("E1").empty());
  available=true;cold.updatePinned(delayed,9);
  assert(cold.ready()&&cold.resolve("E1","","")=="SHARED.SHP");
  first.clear();assert(first.get("GI","CAMEO").empty());
 }
 CameoCatalog c;c.update(load,1);
 assert(c.resolve("E1","E1","LIVEOVERRIDE")== "LIVEOVERRIDE.SHP");
 assert(c.resolve("E1","E1","")== "GIICON.SHP");
 assert(c.resolve("E1","","none").empty());
 assert(c.presentationCandidates("E1","","NONE")==std::vector<std::string>{"GIICON.SHP"});
 assert(c.presentationCandidates("EMPTY","GI","NONE")==std::vector<std::string>{"GIICON.SHP"});
 assert(c.resolve("E1","NOICON","none",false,true)=="GIICON.SHP");
 assert(c.resolve("E1","NOICON","LIVEOVERRIDE",false,true)=="GIICON.SHP");
 assert(c.resolve("EMPTY","GI","LIVEOVERRIDE",false,true).empty());
 assert(c.resolve("e1","","",true)=="GIELITE.SHP");
 assert(c.resolve("LONG","","").size()>24);
 assert(c.resolve("ALIAS","","")=="ALIASICON.SHP");
 assert(c.resolve("EMPTY","","").empty());
 assert(c.resolve("LOOP","","native")== "NATIVE.SHP");
 assert(c.resolve("UNKNOWN","","..\\private").empty());
 ini["ARTMD.INI"]="[GI]\nCameo=newicon.shp\n";c.update(load,2);assert(c.resolve("E1","","")=="NEWICON.SHP");
 // Flag 2 cameos use transparent-run RLE too. Odd-width right padding clips.
 std::vector<uint8_t> shp(40);auto put16=[&](int at,int v){shp[at]=v;shp[at+1]=v>>8;};
 put16(2,5);put16(4,1);put16(6,1);put16(12,5);put16(14,1);shp[16]=2;shp[28]=32;
 put16(32,8);shp[34]=2;shp[35]=0;shp[36]=2;shp[37]=3;shp[38]=0;shp[39]=2;
 uint8_t icon[um::IW*um::IH];assert(um::decode(shp.data(),shp.size(),icon));assert(icon[0]==2&&icon[12]==0&&icon[36]==3&&icon[48]==0);
 shp[39]=0;assert(!um::decode(shp.data(),shp.size(),icon));
 shp[39]=2;
 ini["RULESMD.INI"]="[FUTURE]\nImage=NOART\n";
 ini["ARTMD.INI"]="[FUTURE]\nCameo=FUTUREICON\n";
 c.update(load,3);
 files["FUTUREICON.SHP"]=shp;
 files["CAMEO.PAL"]=std::vector<uint8_t>(768,12);
 // Expansion None and missing SHP must not hide a usable base-file icon.
 ini["RULES.INI"]="[FUTURE]\nImage=BASEART\n";ini["ART.INI"]="[BASEART]\nCameo=FUTUREICON\n";
 ini["RULESMD.INI"]="[FUTURE]\nImage=MODART\n";ini["ARTMD.INI"]="[MODART]\nCameo=NONE\n[FUTURE]\nCameo=MISSING\n";
 c.update(load,4);assert(um::firstDecodableCameo(c.presentationCandidates("FUTURE","","NONE",true),loadFile)=="FUTUREICON.SHP");
 // Same-name lower-priority YR INIs: the platform only describes its own
 // faction. A foreign type must resolve without a native cameo or pointer.
 {
  CameoCatalog layered;layered.update(load,40);
  auto bytes=[](const std::string&v){return std::make_shared<const std::vector<uint8_t>>(v.begin(),v.end());};
  layered.addPresentationMetadata(true,bytes("[YURI_FORECAST]\nImage=YURI_ART\n"));
  layered.addPresentationMetadata(false,bytes("[YURI_ART]\nCameo=FUTUREICON\n"));
  assert(um::firstDecodableCameo(layered.presentationCandidates("YURI_FORECAST","","NONE",true),loadFile)=="FUTUREICON.SHP");
  layered.update(load,41);
  assert(layered.presentationCandidates("YURI_FORECAST","","NONE",true).empty());
 }
 auto blank=shp;blank[34]=0;blank[35]=1;blank[36]=0;blank[37]=2;blank[38]=0;blank[39]=2;
 files["BLANK.SHP"]=blank;std::fill(std::begin(icon),std::end(icon),42);assert(!um::decode(blank.data(),blank.size(),icon)&&icon[0]==42);
 assert(um::firstDecodableCameo({"NONE.SHP","BLANK.SHP","FUTUREICON.SHP"},loadFile)=="FUTUREICON.SHP");
 ini["RULESMD.INI"]="[FUTURE]\nImage=NOART\n";ini["ARTMD.INI"]="[FUTURE]\nCameo=FUTUREICON\n";c.update(load,5);
 unsigned nativeReads=0;
 const auto unavailable=[&](uint32_t,void*,size_t){++nativeReads;return false;};
 const auto resolve=[&](um::Type&t){
  const auto file=c.resolve(t.id,"",t.cameo);
  std::memcpy(t.cameo,file.c_str(),file.size()+1);
 };
 um::Type future{};
 std::strcpy(future.id,"FUTURE");
 static um::Snapshot palette{};
 uint8_t buffer[256]{};
 Cache cache;
 assert(um::readCameoWithMetadata(unavailable,resolve,cache,future,palette,buffer,sizeof buffer,loadFile));
 assert(!nativeReads&&cache.writes==1&&future.icon[0]==2&&palette.palette[2]==0xff303030);
 future.ptr=0x400000;
 for(const auto* overrideName:{"UNAVAILABLE","MALFORMED"}){
  files["MALFORMED.SHP"]={1,2,3};
  std::strcpy(future.cameo,overrideName);
  assert(um::readCameoWithMetadata(unavailable,resolve,cache,future,palette,buffer,sizeof buffer,loadFile));
  assert(!nativeReads&&std::string(future.cameo)=="FUTUREICON.SHP");
 }
 future.ptr=0;std::strcpy(future.cameo,"NONE");
 assert(!um::readCameoWithMetadata(unavailable,resolve,cache,future,palette,buffer,sizeof buffer,loadFile));
 assert(!nativeReads&&cache.writes==3);
 c.live([](bool rules,const std::string&,const std::string& key,std::string& out){
  if(!rules&&key=="CAMEO"){out.clear();return true;}
  return false;
 });
 const auto resolveForecast=[&](um::Type&t){
  const auto file=c.resolve(t.id,"NOART",t.cameo,false,true);
  std::memcpy(t.cameo,file.c_str(),file.size()+1);
 };
 assert(um::readCameoWithMetadata(unavailable,resolveForecast,cache,future,palette,buffer,sizeof buffer,loadFile));
 assert(cache.writes==4&&!nativeReads&&std::string(future.cameo)=="FUTUREICON.SHP"&&future.icon[0]==2);
 std::cout<<"PASS Rules Image -> Art Cameo/AltCameo, aliases, explicit none, flag-2 RLE, and forecasts with unavailable native cameo names or pointers\n";
}
