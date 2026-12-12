#include "../../unit_monitor/source/cameo_reader.h"
#include "../source/unit_info_panel_cameos.h"
#include "../../external_reader/source/cameo_catalog.h"
#include <cassert>
#include <cstdio>
#include <map>
using namespace um;
static std::vector<uint8_t> indexed(){
 std::vector<uint8_t>b(128,0);b[0]=10;b[1]=5;b[2]=1;b[3]=8;b[8]=2;b[65]=1;b[66]=4;
 // Three visible pixels, one padding byte. Escape index 193 using RLE.
 b.insert(b.end(),{0,1,0xc1,193,0});b.push_back(12);
 const size_t pal=b.size();b.resize(pal+768,0);
 b[pal+0]=11;b[pal+1]=22;b[pal+2]=33;
 b[pal+3]=255;b[pal+4]=128;b[pal+5]=1;
 b[pal+193*3+2]=255;return b;
}
static std::vector<uint8_t> truecolor(){
 std::vector<uint8_t>b(128,0);b[0]=10;b[1]=5;b[2]=1;b[3]=8;b[8]=1;b[9]=0;b[65]=3;b[66]=2;
 // Two pixels in planar R/G/B order.
 b.insert(b.end(),{10,0xc1,200,20,30,40,50});return b;
}
static bool load(const char*n,std::vector<uint8_t>&b){
 const auto name=external::assets::name(n);
 if(name=="ONE.PCX"){b=indexed();return true;}
 if(name=="TWO.PCX"){b=truecolor();return true;}
 if(name=="BROKEN.PCX"){b={10,1,1,8};return true;}
 return false;
}
int main(){
 auto a=indexed(),b=truecolor();
 auto image=pcx::decode(a);assert(image&&image->width==3&&image->height==1);
 assert(image->argb[0]==0xff0b1621&&image->argb[1]==0xffff8001&&image->argb[2]==0xff0000ff);
 auto rgb=pcx::decode(b);assert(rgb&&rgb->width==2&&rgb->height==1&&rgb->argb[0]==0xff0a1428&&rgb->argb[1]==0xffc81e32);
 auto malformed=a;malformed.pop_back();assert(!pcx::decode(malformed));
 malformed=b;malformed[128]=0xc0;assert(!pcx::decode(malformed));
 malformed=b;malformed[66]=1;assert(!pcx::decode(malformed));
 malformed=b;malformed.resize(130);assert(!pcx::decode(malformed));
 assert(validCameoAsset("oNe.PcX",a)&&!validCameoAsset("broken.pcx",{10,1,1,8}));
 Type t{};std::strcpy(t.cameo,"oNe.PcX");
 assert(readCameoFile(t,load)&&directColor(t)&&iconAvailable(t));
 auto token=pcxID(t);assert(token&&token==pcx::bank().load(a));
 auto retained=pcxImage(t);assert(retained&&retained->width==3);
 std::array<uint32_t,IW*IH> pixels{};
 assert(cameoArgb(t,nullptr,pixels)&&pixels[0]==0xff0b1621&&pixels[IW-1]==0xff0000ff);
 assert(firstDecodableCameo({"BROKEN.PCX","TWO.PCX"},load)=="TWO.PCX");
 assert(!validCameoName("NONE.PCX"));
 unitpanelcameo::Cache hud;unitpanelcameo::Icon icon;
 assert(hud.loadDiskOne([](const std::string&){return std::string("TWO.PCX");},load,"GI",1000,icon));
 assert(icon.ready&&icon.argb[0]==0xff0a1428); // no CAMEO.PAL at all
 external::assets::CameoCatalog catalog;
 std::map<std::string,std::string> ini{{"RULESMD.INI","[E1]\nImage=GI\n"},{"ARTMD.INI","[GI]\nCameo=GIICON\nCameoPCX=oNe.PcX\nAltCameoPCX=two.pcx\n"}};
 catalog.update([&](const char*n,std::vector<uint8_t>&out){auto it=ini.find(n);if(it==ini.end())return false;out.assign(it->second.begin(),it->second.end());return true;},1);
 auto names=catalog.presentationCandidates("E1","GI","NATIVE.SHP");
 assert(names.size()==3&&names[0]=="ONE.PCX"&&names[1]=="NATIVE.SHP"&&names[2]=="GIICON.SHP");
 assert(catalog.resolve("E1","GI","NATIVE.SHP")=="ONE.PCX");
 assert(catalog.resolve("E1","GI","NATIVE.SHP",true)=="TWO.PCX");
 std::puts("PASS PCX indexed and RGB, native dimensions, RLE/padding, malformed input, opaque index zero, shared decode, palette-independent HUD and Ares mapping");
}
