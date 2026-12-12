#include "../../external_reader/source/cameo_catalog.h"
#include <cassert>
#include <iostream>
using namespace external::assets;
struct Memory {
 std::vector<uint8_t>b=std::vector<uint8_t>(0x900000);size_t reads=0;
 bool operator()(uint32_t p,void*out,size_t n){++reads;if(uint64_t(p)+n>b.size())return false;memcpy(out,b.data()+p,n);return true;}
 void put(uint32_t p,uint32_t v){memcpy(b.data()+p,&v,4);}
 void text(uint32_t p,const std::string&s){assert(p+s.size()+1<=b.size());memcpy(b.data()+p,s.c_str(),s.size()+1);}
 void index(uint32_t at,uint32_t table,int count){put(at,table);put(at+4,count);put(at+8,count);}
 void ini(uint32_t root,const std::string&section,const std::string&key,const std::string&value){
  put(root,0x7E1AF4);index(root+0x28,0x14000,1);put(0x14004,0x13000);
  put(0x1300C,0x16000);text(0x16000,section);index(0x1302C,0x1A000,1);put(0x1A004,0x15000);
  put(0x1500C,0x16100);put(0x15010,0x16200);text(0x16100,key);text(0x16200,value);
 }
};
int main(){
 Memory m;auto read=[&](uint32_t p,void*out,size_t n){return m(p,out,n);};LiveINI ini;std::string out;
 m.ini(0x12000,"GI","Cameo"," liveicon.shp ");
 assert(ini.get(read,0x12000,1,"gi","cameo",out)&&out=="liveicon.shp");
 auto before=m.reads;assert(ini.get(read,0x12000,1,"GI","CAMEO",out)&&m.reads-before<10);
 m.text(0x16200,"updated.shp");assert(ini.get(read,0x12000,2,"GI","Cameo",out)&&out=="updated.shp");
 m.text(0x16200,"");assert(ini.get(read,0x12000,3,"GI","Cameo",out)&&out.empty());
 assert(!ini.get(read,0x12000,3,"GI","Missing",out));assert(!ini.get(read,0x12000,3,"Other","Cameo",out));
 m.put(0x12000,0);assert(!ini.get(read,0x12000,3,"GI","Cameo",out)); // invalid root even with warm cache
 m.ini(0x12000,"GI","Cameo","good");m.put(0x1202C,16385);assert(!ini.get(read,0x12000,4,"GI","Cameo",out));
 m.ini(0x12000,"GI","Cameo","good");m.put(0x12030,0);assert(!ini.get(read,0x12000,5,"GI","Cameo",out));
 m.ini(0x12000,"GI","Cameo","good");m.put(0x14004,0xFFFFFFF0);assert(!ini.get(read,0x12000,6,"GI","Cameo",out));
 m.ini(0x12000,"GI","Cameo",std::string(4096,'x'));assert(!ini.get(read,0x12000,7,"GI","Cameo",out));
 m.ini(0x12000,"GI","Cameo","good");int roots=0;
 auto race=[&](uint32_t p,void*out,size_t n){if(p==0x12028&&++roots==3)m.put(0x1202C,0);return m(p,out,n);};
 assert(!ini.get(race,0x12000,8,"GI","Cameo",out));
 m.ini(0x12000,"GI","Cameo","good");int keys=0;
 auto keyRace=[&](uint32_t p,void*out,size_t n){if(p==0x1302C&&++keys==2)m.put(0x13030,0);return m(p,out,n);};
 ini.clear();assert(!ini.get(keyRace,0x12000,9,"GI","Cameo",out));
 // Unreadable/truncated strings and missing keys fall back; explicit blanks do not.
 m.ini(0x12000,"GI","Cameo","");EffectiveINI<decltype(read)> effective(read,0x12000);
 std::string disk="[GI]\nCameo=disk.shp\nPalette=custom\n";effective.parse({disk.begin(),disk.end()});effective.generation(10);
 assert(effective.get("GI","Cameo").empty());assert(effective.get("GI","Palette")=="custom");
 m.put(0x12000,0);assert(effective.get("GI","Cameo")=="disk.shp");
 m.ini(0x12000,"GI","Cameo","actual.shp");m.put(LiveINI::RulesPointer,0x12000);
 EffectiveINI<decltype(read)> rules(read,LiveINI::RulesPointer,true);rules.generation(11);assert(rules.get("GI","Cameo")=="actual.shp");
 m.put(LiveINI::RulesPointer,0xFFFFFFF0);assert(rules.get("GI","Cameo").empty());
 // Both icon consumers use this same resolver. Native per-type overrides take
 // precedence over a live global INI, which need not contain map modifications.
 m.ini(LiveINI::ArtObject,"GI","Cameo","ingame.shp");m.put(LiveINI::RulesPointer,0);
 RuntimeCameos<decltype(read)> icons(read);std::map<std::string,std::string> files{{"RULESMD.INI","[E1]\nImage=GI\n"},{"ARTMD.INI","[GI]\nCameo=ondisk.shp\n"}};
 auto load=[&](const char*n,std::vector<uint8_t>&bytes){auto i=files.find(n);if(i==files.end())return false;bytes.assign(i->second.begin(),i->second.end());return true;};
 assert(icons.resolve(load,1,12,"E1","","")=="INGAME.SHP");
 assert(icons.resolve(load,1,12,"E1","","mapoverride.shp")=="MAPOVERRIDE.SHP");
 assert(icons.resolve(load,1,12,"E1","","none").empty());
 m.text(0x16200,"");assert(icons.resolve(load,1,13,"E1","","").empty());
 m.text(0x16200,"none");assert(icons.resolve(load,1,14,"E1","","").empty());
 m.put(LiveINI::ArtObject,0);assert(icons.resolve(load,1,14,"E1","","")=="ONDISK.SHP");
 // HUD icon lookup is explicitly opted into the bounded retry policy.
 // A bad trailing section must not rebuild the entire live index per icon.
 m.ini(LiveINI::ArtObject,"GI","Cameo","ready.shp");m.put(LiveINI::RulesPointer,0);
 m.put(0x887180+0x2C,2);m.put(0x887180+0x30,2);m.put(0x1400C,0x17000);
 m.put(0x1700C,0); // unreadable section name during cold bootstrap
 RuntimeCameos<decltype(read)> hud(read);
 hud.beginPresentation(1000);
 assert(hud.resolve(load,1,20,"E1","","")=="ONDISK.SHP");
 auto initial=hud.indexDiagnostics();assert(initial.builds==1&&initial.failures==1);
 for(unsigned n=1;n<10;++n){hud.beginPresentation(1000+n*10);assert(hud.resolve(load,1,20,"E1","","")=="ONDISK.SHP");}
 auto held=hud.indexDiagnostics();assert(held.builds==1&&held.failures==1&&held.failureReuses>0);
 m.put(0x1700C,0x17500);m.text(0x17500,"OTHER");
 hud.beginPresentation(1249);assert(hud.resolve(load,1,20,"E1","","")=="ONDISK.SHP");
 hud.beginPresentation(1250);assert(hud.resolve(load,1,20,"E1","","")=="READY.SHP");
 assert(hud.indexDiagnostics().builds==2);
 hud.clear();m.text(0x16200,"newmatch.shp");hud.beginPresentation(1251);
 assert(hud.resolve(load,1,20,"E1","","")=="NEWMATCH.SHP");
 // A key string ending at a readable allocation boundary still works.
 m.ini(0x12000,"GI","Cameo","edge");m.put(0x15010,uint32_t(m.b.size()-5));m.text(uint32_t(m.b.size()-5),"edge");
 assert(ini.get(read,0x12000,15,"GI","Cameo",out)&&out=="edge");
 // Sealed publications share the section key directory across different
 // lookups. Incomplete directories are never presented as negative keys.
 struct PublishedRead {
  Memory* memory;uint64_t* stamp;uint32_t* blocked;unsigned* keyReads;std::shared_ptr<const void>*owner=nullptr;
  std::shared_ptr<const void> sealedResourceEpoch()const{return owner?*owner:nullptr;}
  uint64_t progress()const{return *stamp;}
  bool operator()(uint32_t p,void*out,size_t n)const{
   if(p==0x1500C||p==0x1510C)++*keyReads;
   if(*blocked>=p&&uint64_t(*blocked)<uint64_t(p)+n)return false;
   return (*memory)(p,out,n);
  }
 };
 m.ini(0x12000,"GI","Cameo","first");m.index(0x1302C,0x1A000,2);
 m.put(0x1A00C,0x15100);m.put(0x1510C,0x16300);m.put(0x15110,0x16400);
 m.text(0x16300,"Palette");m.text(0x16400,"second");
 uint64_t stamp=1;uint32_t blocked=0;unsigned keyReads=0;
 PublishedRead sealed{&m,&stamp,&blocked,&keyReads};LiveINI indexed;
 assert(indexed.get(sealed,0x12000,1,"GI","Cameo",out)&&out=="first"&&keyReads==2);
 assert(indexed.get(sealed,0x12000,1,"GI","Palette",out)&&out=="second"&&keyReads==2);
 assert(!indexed.get(sealed,0x12000,1,"GI","Missing",out)&&keyReads==2);
 ++stamp;blocked=0x1510C;indexed.clear();keyReads=0;
 assert(!indexed.get(sealed,0x12000,1,"GI","Cameo",out)&&keyReads==2);
 assert(!indexed.get(sealed,0x12000,1,"GI","Palette",out)&&keyReads==2);
 ++stamp;blocked=0;
 assert(indexed.get(sealed,0x12000,1,"GI","Palette",out)&&out=="second"&&keyReads==4);
 // Duplicate names only poison the ambiguous section, not thousands of
 // unique names. The queried duplicate must never choose first/last entry.
 m.ini(0x12000,"GI","Cameo","unique");m.index(0x12028,0x14000,3);
 m.put(0x1400C,0x17000);m.put(0x1700C,0x17500);m.text(0x17500,"Other");
 m.put(0x14014,0x17100);m.put(0x1710C,0x17600);m.text(0x17600,"oThEr");
 m.index(0x1702C,0x1B000,1);m.put(0x1B004,0x17200);m.put(0x1720C,0x17580);m.put(0x17210,0x17680);m.text(0x17580,"Cameo");m.text(0x17680,"ambiguous-first");
 m.index(0x1712C,0x1C000,1);m.put(0x1C004,0x17300);m.put(0x1730C,0x17580);m.put(0x17310,0x17780);m.text(0x17780,"ambiguous-second");
 LiveINI duplicates;duplicates.beginPresentation(100,250);
 assert(duplicates.get(read,0x12000,2,"GI","Cameo",out)&&out=="unique");
 assert(!duplicates.get(read,0x12000,2,"OTHER","Cameo",out)&&out.empty());
 auto dd=duplicates.indexDiagnostics();assert(dd.builds==1&&dd.failures==0&&dd.ambiguousSections==1);
 // Same sealed token + same resource content: one real failure, then
 // thousands of lookups can reuse it without rereading the root header.
 std::shared_ptr<const void> owner=std::make_shared<const int>(1);
 sealed.owner=&owner;LiveINI failed;failed.beginPresentation(100,250);++stamp;
 blocked=0x1710C;assert(!failed.get(sealed,0x12000,2,"GI","Cameo",out));
 const auto failedReads=m.reads;
 for(int i=0;i<10000;++i)assert(!failed.get(sealed,0x12000,2,"GI","Cameo",out));
 auto fd=failed.indexDiagnostics();assert(m.reads==failedReads&&fd.sectionFailures==1&&fd.fastFailureReuses==10000);
 // The same artwork stamp can be paired with a NEW world token. Retry
 // the outstanding section if that publication now supplies it.
 owner=std::make_shared<const int>(2);blocked=0;
 assert(failed.get(sealed,0x12000,2,"GI","Cameo",out)&&out=="unique");
 assert(failed.indexDiagnostics().builds==2);
 // Invalid root failure is similarly bounded, but new resource stamp,
 // generation or presentation must allow a genuine recheck.
 LiveINI rootFailure;rootFailure.beginPresentation(100,250);
 blocked=0x12000;assert(!rootFailure.get(sealed,0x12000,2,"GI","Cameo",out));
 auto failedRootReads=m.reads;
 for(int i=0;i<1000;++i)assert(!rootFailure.get(sealed,0x12000,2,"GI","Cameo",out));
 assert(m.reads==failedRootReads&&rootFailure.indexDiagnostics().rootFailures==1);
 ++stamp;blocked=0;assert(rootFailure.get(sealed,0x12000,2,"GI","Cameo",out));
 std::cout<<"PASS 10000 sealed index failure lookups and 1000 root failure lookups without repeated reads; new owner/stamp recovers, duplicate isolation\n";
 std::cout<<"PASS live INI case lookup, bounded reads, invalid pointers/counts, concurrent index changes, empty values, cache generations and native/live/file precedence\n";
}
