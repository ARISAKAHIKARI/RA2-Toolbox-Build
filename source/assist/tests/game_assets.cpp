#include "../../external_reader/source/asset_decode.h"
#include <cassert>
#include <iostream>
#include <thread>
#include <atomic>
using namespace external::assets;
static void put(std::vector<uint8_t>&v,size_t p,uint32_t n){assert(p+4<=v.size());memcpy(v.data()+p,&n,4);}
static void real(std::vector<uint8_t>&v,size_t p,float n){memcpy(v.data()+p,&n,4);}
static std::vector<uint8_t> mix(std::string file,std::vector<uint8_t> data){std::vector<uint8_t>b(22+data.size());b[4]=1;put(b,6,data.size());put(b,10,hash(file));put(b,14,0);put(b,18,data.size());memcpy(b.data()+22,data.data(),data.size());return b;}
int main(){
 // Distinct Host view contexts share one immutable archive bank, but a
 // changed index or installation cannot return bytes from the old source.
 {ArchiveByteBank bank(4);using Key=ArchiveByteBank::Key;
  const Key a{L"A",1,"X.SHP"},b{L"A",2,"X.SHP"},c{L"B",1,"X.SHP"};
  auto first=std::make_shared<const std::vector<uint8_t>>(std::initializer_list<uint8_t>{1,2,3});
  assert(bank.put(a,first)==first&&bank.get(a)==first&&!bank.get(b)&&!bank.get(c));
  auto newer=std::make_shared<const std::vector<uint8_t>>(std::initializer_list<uint8_t>{4,5,6});
  assert(bank.put(b,newer)==newer&&!bank.get(a)&&bank.get(b)==newer&&(*first)[0]==1);
  assert(bank.put(b,first)==newer);
  SharedBytes pin(first);auto retained=pin;assert(pin.data()==retained.data());pin.clear();assert(pin.empty()&&retained.size()==3&&retained.data()==first->data());
  GeometryBank models(1024*1024);GeometryKey key{{first},1,1,0};unsigned decodes=0;
  auto build=[&](external::voxel::Model&m){++decodes;m.faces.resize(1);return true;};
  auto m=models.load(key,build);assert(m&&models.load(key,build)==m&&decodes==1);
  key.sx=2;assert(models.load(key,build)!=m&&decodes==2);
  key.part=1;assert(models.load(key,build)!=m&&decodes==3);
  std::atomic<unsigned> count{0};std::array<ArchiveByteBank::Bytes,8> results;
  std::vector<std::thread> threads;
  for(unsigned i=0;i<results.size();++i)threads.emplace_back([&,i]{results[i]=bank.load(c,[&](std::vector<uint8_t>&out){++count;out={9,8};return true;});});
  for(auto&t:threads)t.join();assert(count==1);for(auto&r:results)assert(r==results[0]&&(*r)[0]==9);
  unsigned attempts=0;const Key fail{L"A",3,"MISSING.SHP"};
  assert(!bank.load(fail,[&](auto&){++attempts;return false;}));
  assert(bank.load(fail,[&](auto&out){++attempts;out={7};return true;})&&attempts==2);
  unsigned reads=0;const std::string filename="EXAMPLE.SHP";std::string result;
  auto resource=[&](uint32_t at,void*out,size_t n){++reads;if(at<0x10000||at+n>0x10040)return false;char data[64]{};memcpy(data,filename.c_str(),filename.size());memcpy(out,data+at-0x10000,n);return true;};
  assert(resourceName(resource,0x10000,127,result)&&result==filename&&reads==1);
  // Exact published extents need not contain the 64 bytes after a name.
  // A legacy callback must not repeat one failing wide read per character.
  unsigned wideFailures=0,exactReads=0;
  std::string shortName="EXAMPLE.SHP";
  auto bounded=[&](uint32_t at,void*out,size_t n){
   if(at<0x10000||uint64_t(at)+n>0x10000+shortName.size()+1){if(n>1)++wideFailures;return false;}
   if(n==1)++exactReads;
   std::memcpy(out,shortName.c_str()+at-0x10000,n);return true;
  };
  assert(resourceName(bounded,0x10000,127,result)&&result==shortName);
  assert(wideFailures==1&&exactReads==shortName.size()+1);
  // A name spanning a page uses checked fragments of the same extent.
  const std::string boundary="CAMEO.SHP";const uint32_t start=0x10FFCu;
  auto crossing=[&](uint32_t at,void*out,size_t n){
   assert((at&4095u)+n<=4096);
   if(at<start||uint64_t(at)+n>start+boundary.size()+1)return false;
   std::memcpy(out,boundary.c_str()+at-start,n);return true;
  };
  assert(resourceName(crossing,start,127,result)&&result==boundary);
  auto missingTerminator=[&](uint32_t at,void*out,size_t n){
   if(at<start||uint64_t(at)+n>start+boundary.size())return false;
   std::memcpy(out,boundary.c_str()+at-start,n);return true;
  };
  assert(!resourceName(missingTerminator,start,127,result));
 }
 // CRC32 vectors cross-checked with zlib and the documented TS padding.
 assert(hash("LOCALMD.MIX")==0xfbe0d09du);assert(hash("UNITTEM.PAL")==0x63da7359u);assert(hash("ISOTEM.PAL")==0x5f9d97b9u);assert(hash("TN01.TEM")==0x967a62e6u);assert(hash("CAMEO.SHP")==0x42163d7cu);

 std::map<std::string,std::vector<uint8_t>> disk;auto read=[&](const std::string&n,uint64_t at,void*out,size_t size){auto i=disk.find(name(n));if(i==disk.end()||at+size>i->second.size())return false;memcpy(out,i->second.data()+at,size_t(size));return true;};
 disk["RA2MD.MIX"]=mix("CAMEO.SHP",{1});disk["ECACHEMD01.MIX"]=mix("CAMEO.SHP",{2});disk["EXPANDMD01.MIX"]=mix("CAMEO.SHP",{3});disk["EXPANDMD99.MIX"]=mix("LOCALMD.MIX",mix("CAMEO.SHP",{4}));
 std::vector<Slice> files;for(auto&[n,b]:disk)files.push_back({n,0,b.size()});Directory d;d.build(files,{{"LOCALMD.MIX",{}}},read);std::vector<uint8_t> bytes;assert(d.load("cameo.shp",bytes,read,0)&&bytes==std::vector<uint8_t>{4});
 // A directory build is shared by immutable owner, not copied per reader.
 {DirectoryBank bank;DirectoryBank::Key key{L"game",123};
  unsigned builds=0;auto build=[&](Directory&target){++builds;target.build(files,{},read);return true;};
  auto first=bank.acquire(key,build);auto second=bank.acquire(key,build);
  assert(first.directory&&first.directory==second.directory&&builds==1);
  auto different=bank.acquire({L"game",124},build);assert(different.directory!=first.directory&&builds==2);
  auto other=bank.acquire({L"other",123},build);assert(other.directory!=first.directory&&builds==3);
  auto incomplete=bank.acquire({L"game",125},[&](Directory&target){build(target);return false;});
  assert(incomplete.directory&&bank.acquire({L"game",125},build).directory!=incomplete.directory&&builds==5);
  std::atomic<bool> entered{false},release{false};DirectoryBank::Acquisition completed;
  std::thread worker([&]{completed=bank.acquire({L"game",126},[&](Directory&target){
   entered.store(true);while(!release.load())std::this_thread::yield();return build(target);
  });});
  while(!entered.load())std::this_thread::yield();
  auto pending=bank.acquire({L"game",126},build);assert(pending.pending&&!pending.directory);
  release.store(true);worker.join();
  assert(completed.directory&&bank.acquire({L"game",126},build).directory==completed.directory&&builds==6);
  for(uint64_t i=130;i<142;++i)assert(bank.acquire({L"game",i},build).directory);
  std::vector<uint8_t> retained;assert(first.directory->load("CAMEO.SHP",retained,read,0)&&retained==std::vector<uint8_t>{4});
  std::cout<<"PASS shared MIX directory, concurrent nonblocking acquisition, installation/revision separation and immutable pins after eviction\n";
 }
 disk["CAMEO.SHP"]={5};assert(d.load("cameo.shp",bytes,read,1)&&bytes==std::vector<uint8_t>{5});assert(!d.load("../x",bytes,read,1));
 // Native standard nested packs must load without a live node or selected
 // model having been loaded by the game's renderer.
 disk.clear();disk["RA2MD.MIX"]=mix("ISOTEMMD.MIX",mix("SLOPE01.TEM",{7}));
 disk["RA2.MIX"]=mix("CACHE.MIX",mix("HTNK.VXL",{8}));files.clear();for(auto&[n,b]:disk)files.push_back({n,0,b.size()});
 d.build(files,{},read);assert(d.load("SLOPE01.TEM",bytes,read,0)&&bytes==std::vector<uint8_t>{7});assert(d.load("HTNK.VXL",bytes,read,0)&&bytes==std::vector<uint8_t>{8});
 assert(archiveName("C:\\Games\\RA2\\ra2md.mix")=="RA2MD.MIX");assert(archiveName("../").empty());
 // An encrypted directory uses the validated live index, not resource memory.
 disk["EXPANDMD99.MIX"].assign(109,0);put(disk["EXPANDMD99.MIX"],0,0x20000);disk["EXPANDMD99.MIX"][108]=6;files.clear();files.push_back({"EXPANDMD99.MIX",0,109});
 d.build(files,{{"EXPANDMD99.MIX",{{hash("CAMEO.SHP"),0,1}}}},read);assert(d.load("CAMEO.SHP",bytes,read,0)&&bytes==std::vector<uint8_t>{6});
 d.build(files,{},read);assert(!d.load("CAMEO.SHP",bytes,read,0));d.build(files,{{"EXPANDMD99.MIX",{{hash("CAMEO.SHP"),20,1}}}},read);assert(d.count()==0);
 std::array<uint32_t,256> colors{};std::vector<uint8_t> palette(768,63);assert(pal(palette,colors)&&colors[1]==0xfffcfcfc);palette[0]=64;assert(!pal(palette,colors));
 std::vector<uint8_t> tile(20+52+1800,1);put(tile,0,1);put(tile,4,1);put(tile,8,60);put(tile,12,30);put(tile,16,20);std::fill(tile.begin()+20,tile.begin()+72,0);put(tile,32,952);external::voxel::Image image;assert(tmp(tile,0,colors,image)&&image.width==60&&image.height==30);put(tile,16,0xfffffff0);assert(!tmp(tile,0,colors,image));
 // Real on-disk VXL/HVA layouts, independent of the runtime's relocated form.
 std::vector<uint8_t> v(802+28+13+92),h(24+16+48);memcpy(v.data(),"Voxel Animation",15);put(v,20,1);put(v,24,1);put(v,28,13);memcpy(v.data()+802,"body",4);size_t body=830,tail=843;put(v,body,0);put(v,body+4,4);v[body+8]=0;v[body+9]=1;v[body+10]=1;v[body+11]=0;v[body+12]=1;
 put(v,tail,0);put(v,tail+4,4);put(v,tail+8,8);real(v,tail+12,1);for(int i=0;i<3;++i)real(v,tail+76+i*4,1);v[tail+88]=v[tail+89]=v[tail+90]=1;v[tail+91]=4;
 put(h,16,1);put(h,20,1);memcpy(h.data()+24,"body",4);for(int i=0;i<3;++i)real(h,40+i*20,1);external::voxel::Model model;assert(vxl(v,h,model)&&model.faces.size()==6);assert(external::voxel::render(model,0,colors,image));
 v[body+12]=2;model={};assert(!vxl(v,h,model));put(h,20,99);assert(!vxl(v,h,model));
 std::cout<<"PASS loose/expand/ecache/base/nested precedence; encrypted live-index compatibility disk reads, malformed extents; TMP/PAL/VXL/HVA resource decode\n";
}
