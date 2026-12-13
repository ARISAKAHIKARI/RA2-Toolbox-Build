#include "../../external_reader/source/cooperative_reader.h"
#include "../../external_reader/source/tactical_sampler.h"
#include "../../shared/source/world_frame.h"
#include <cassert>
#include <vector>
#include <cstring>
#include <iostream>
struct Memory{std::vector<unsigned char> bytes=std::vector<unsigned char>(0xC00000);uint32_t reads=0,worldScans=0,superScans=0;template<class T>void put(uint32_t p,T x){memcpy(bytes.data()+p,&x,sizeof x);}void vec(uint32_t p,uint32_t a,std::initializer_list<uint32_t> items){put(p+4,a);put<int>(p+8,items.size());put<int>(p+16,items.size());for(auto x:items){put(a,x);a+=4;}}bool read(uint32_t a,void*out,size_t n){++reads;if(a==0xA8EC78+4)++worldScans;if(a==0x400000+0x254+4)++superScans;if(a<0x10000||uint64_t(a)+n>bytes.size())return false;memcpy(out,bytes.data()+a,n);return true;}};
struct Read{Memory*m;bool operator()(uint32_t a,void*out,size_t n)const{return m->read(a,out,n);}};
struct SealedRead {
 Memory*memory;worldframe::Snapshot*source;bool*complete;
 bool operator()(uint32_t at,void*out,size_t n)const{bool ok=source->read(at,out,n);if(!ok)*complete=false;return ok;}
 bool live(uint32_t at,void*out,size_t n)const{return memory->read(at,out,n);}
};
struct IsolatedRead {
 Memory*memory;uint32_t*missing;bool*complete;
 bool operator()(uint32_t a,void*out,size_t n)const{
  const bool ok=(!*missing||a!=*missing)&&memory->read(a,out,n);
  if(!ok)*complete=false;return ok;
 }
 bool live(uint32_t a,void*out,size_t n)const{return memory->read(a,out,n);}
 template<class Work>bool isolatedVisual(Work work)const{
  bool prior=*complete;*complete=true;bool ok=work()&&*complete;*complete=prior;return ok;
 }
};
int main(){using namespace assist;Memory m;Read read{&m};constexpr uint32_t house=0x400000,tactical=0x450000,type=0x300000,unit=0x200000,temporal=0x500000;
 m.put<uint8_t>(0xA8E9A0,1);m.put<uint8_t>(0xA8E378,1);m.put<int>(0xA8ED84,100);m.put(0xA83D4C,house);m.put(0x887324,tactical);m.put<int>(0x8A00A4,1920);m.put<int>(0x8A00A8,1080);m.put<int>(tactical+0xB0,-320);m.put<int>(tactical+0xB4,800);m.put<double>(0xB0CD48,.0866025403784);m.vec(0xA80228,0x110000,{house});m.vec(0xA8EC78,0x110100,{unit});m.vec(0xA8B218,0x110200,{type});m.vec(0xA8ECB8,0x110300,{unit});
 m.put<int>(type+0x634,1);m.put<uint32_t>(type+0x6CC,1);m.put<int>(type+0x5E0,5);m.put(unit,uint32_t(0x7F5C70));m.put<uint32_t>(unit+0x10,1);m.put(unit+0x6C4,type);m.put(unit+0x21C,house);m.put<int>(unit+0x6C,100);for(int off:{0x74,0x90,0x83})m.put<uint8_t>(unit+off,1);m.put<int>(unit+0x9C,10240);m.put<int>(unit+0xA0,10240);m.put<int>(unit+0x18C,50);m.put<int>(unit+0x194,150);m.put<uint8_t>(house+22265,80);m.put<uint8_t>(house+22266,180);m.put<uint8_t>(house+22267,240);
 m.put(unit+0x278,temporal);m.put(temporal+0x28,unit);m.put<int>(temporal+0x48,1000);m.put<int>(temporal+0x4C,20);m.put(temporal+0x44,temporal);

 constexpr uint32_t enemy=0x410000,country=0x420000,spy=0x220000,spyType=0x330000;
 m.put(enemy+0x30,1);m.put(enemy+0x34,country);m.put(house+0x5788,0u);m.vec(0xA80228,0x110000,{house,enemy});
 m.put(unit+0x21C,enemy);m.put(enemy+22265,uint8_t(50));
 external::TacticalSampler<Read> sampler(read);
 auto count=[&](bool only=true,uint32_t serial=0){sampler.sample(100,0,true,0,serial,only);return sampler.enemyMarkers().count;};
 assert(count()==0);assert(count(false)==1);assert(count()==0);
 m.put(unit+0x220,2);assert(count()==1);m.put(unit+0x220,0);assert(count()==0);
 m.put(unit+0x1D8,uint8_t(1));assert(count()==1);m.put(unit+0x1D8,uint8_t(0));
 std::memcpy(m.bytes.data()+type+0x24,"MGTK",5);assert(count()==1); // Moving, undisguised vanilla Mirage.
 std::memcpy(m.bytes.data()+type+0x24,"HTNK",5);assert(count()==0);
 m.put(spy,uint32_t(0x7EB058));m.put(spy+0x6C0,spyType);m.put(spy+0x10,44u);m.put(spy+0x21C,enemy);
 m.put(spy+0x6C,100);m.put(spy+0x74,uint8_t(1));m.put(spy+0x90,uint8_t(1));m.put(spy+0x9C,10240);m.put(spy+0xA0,10240);
 m.put(spyType+0xEBE,uint8_t(1));m.put(spy+0x51C,house);m.vec(0xA8EC78,0x110100,{unit,spy});
 assert(count()==1&&sampler.enemyMarkers().items[0].owner==enemy); // Disguise house never changes allegiance.
 m.put(spy+0x1D8,uint8_t(1));assert(count()==1);
 m.put(house+0x5788,2u);assert(count()==0);m.put(house+0x5788,0u);assert(count()==1);
 m.put(spy+0x21C,house);assert(count()==0);m.put(spy+0x21C,enemy);
 m.put(country+0x1A6,uint8_t(1));assert(count()==0);m.put(country+0x1A6,uint8_t(0));assert(count()==1);
 m.put(spy+0x11C,unit);assert(count()==0);m.put(spy+0x11C,0u);
 m.put(spy+0x6C,0);assert(count()==0);m.put(spy+0x6C,100);
 m.put(spyType+0xC9A,uint8_t(1));assert(count()==0);m.put(spyType+0xC9A,uint8_t(0));
 assert(count()==1);assert(count(false)==2);
 // Different immutable publication, same logic frame: membership must refresh.
 assert(count(true,10)==1);m.put(unit+0x220,2);assert(count(true,11)==2);
 m.put(unit+0x220,0);assert(count(true,12)==1);
 sampler.sample(100,0,false,0,13,true);assert(sampler.enemyMarkers().count==0);
 // Independent channels share one roster traversal, including same-frame publications.
 for(bool general:{false,true})for(bool special:{false,true}){
  m.worldScans=0;sampler.sample(101,0,general,0,20+general*2+special,false,special);
  assert(sampler.enemyMarkers().count==(general?2:0));assert(sampler.specialEnemyMarkers().count==(special?1:0));assert(m.worldScans==1);
 }
 auto stable=sampler.state();sampler.commitSample();
 const auto normal=sampler.enemyMarkers().items[0],specific=sampler.specialEnemyMarkers().items[0];
 sampler.rebaseCamera(stable.cameraX+7,stable.cameraY+11);
 assert(sampler.enemyMarkers().items[0].x==normal.x-7&&sampler.specialEnemyMarkers().items[0].x==specific.x-7);
 assert(sampler.enemyMarkers().items[0].y==normal.y-11&&sampler.specialEnemyMarkers().items[0].y==specific.y-11);
 sampler.invalidateSample(&stable);assert(sampler.enemyMarkers().count==2&&sampler.specialEnemyMarkers().count==1);
 assert(sampler.enemyMarkers().items[0].x==normal.x&&sampler.specialEnemyMarkers().items[0].x==specific.x);
 sampler.rebaseCamera(stable.cameraX+7,stable.cameraY+11);
 auto moved=sampler.state();sampler.commitAircraftSample();
 sampler.invalidateSample(&moved);
 assert(sampler.enemyMarkers().items[0].x==normal.x-7&&sampler.specialEnemyMarkers().items[0].y==specific.y-11);
 sampler.invalidateSample(&moved);
 assert(sampler.enemyMarkers().items[0].x==normal.x-7&&sampler.specialEnemyMarkers().items[0].y==specific.y-11);
 sampler.invalidateSample(&stable);
 m.put(unit+0x220,2);m.worldScans=0;sampler.sample(102,0,true,0,30,false,true);
 assert(m.worldScans==1&&sampler.enemyMarkers().count==2&&sampler.specialEnemyMarkers().count==2);
 m.put(unit+0x220,0);sampler.sample(103,0,true,0,31,false,true);assert(sampler.specialEnemyMarkers().count==1);
 sampler.invalidateSample();assert(!sampler.enemyMarkers().count&&!sampler.specialEnemyMarkers().count);
 sampler.sample(104,0,false,0,32,false,true);assert(!sampler.enemyMarkers().count&&sampler.specialEnemyMarkers().count==1);
 m.put<uint8_t>(0xA8E378,0);sampler.sample(105,0,true,0,33,false,true);assert(!sampler.enemyMarkers().count&&!sampler.specialEnemyMarkers().count);
 m.put<uint8_t>(0xA8E378,1);sampler.sample(106,0,true,0,34,false,true);assert(sampler.enemyMarkers().count==2&&sampler.specialEnemyMarkers().count==1);
 // Model mode is independent of the text classifier and shares the one
 // production roster scan. New serials in the SAME logic frame must
 // revoke models immediately when native appearance becomes real.
 {
  constexpr uint32_t cells=0x700000,cell=0x760000,tree=0x770000,items=0x110600;
  m.put(0xB73550,0x123400u);m.put(0x87F7E8+0x13C,cells);m.put(0x87F7E8+0x140,512*512);
  m.put(cells+(40*512+40)*4,cell);m.put(cell+0x24,int16_t(40));m.put(cell+0x26,int16_t(40));
  m.put(tree,0x7F5180u);m.vec(0xA8E318,items,{tree});
  std::memcpy(m.bytes.data()+type+0x24,"MGTK",5);m.put(spy+0x1D8,uint8_t(0));
  sampler.specialModelMode(true);
  auto model=[&](uint32_t serial,int expected){
   m.worldScans=0;sampler.sample(200,0,true,0,serial,false,true);
   assert(m.worldScans==1&&sampler.enemyMarkers().count==2&&sampler.specialEnemyMarkers().count==expected);
  };
  model(60,0);m.put(unit+0x1D8,uint8_t(1));m.put(unit+0x518,tree);m.put(unit+0x51C,enemy);model(61,1);
  m.put(cell+0xAC,uint16_t(1));model(62,0);
  m.put(unit+0x1D8,uint8_t(0));m.put(cell+0xAC,uint16_t(0));m.put(unit+0x220,2);model(63,1);
  m.put(cell+0x7C,uint16_t(1));model(64,0);
  m.put(cell+0x7C,uint16_t(0));m.put(unit+0x220,0);model(65,0);
  // Same source serial, toggling back to text still rebuilds membership.
  sampler.specialModelMode(false);model(65,2);
  std::memcpy(m.bytes.data()+type+0x24,"HTNK",5);m.put(spy+0x1D8,uint8_t(1));
  m.put(0x87F7E8+0x13C,0u);m.put(0x87F7E8+0x140,0);
  std::cout<<"PASS Tactical native model roster: moving Mirage/surfaced/detected absent; tree/concealed present; same-frame transition and text mode independent\n";
 }
 sampler.reset();assert(!sampler.enemyMarkers().count&&!sampler.specialEnemyMarkers().count);
 // Per-feature failure injection, still exactly one shared roster traversal.
 {
  m.put(unit+0x21C,house);m.put(unit+0x83,uint8_t(1));m.put(spy+0x21C,enemy);
  m.put<int>(0xA8ED84,110);
  uint32_t missing=0;bool complete=true;
  external::TacticalSampler<IsolatedRead> split({&m,&missing,&complete});
  split.worldEpoch(77);split.unitPanelEnabled(true);
  auto sample=[&](uint32_t tick,int frame,uint32_t flags=0,bool readSuperweapons=true){
   m.put<int>(0xA8ED84,frame);m.worldScans=m.superScans=0;complete=true;
   split.sample(tick,flags,true,0,uint32_t(frame),false,true,true,true,readSuperweapons);
   assert(complete&&m.worldScans==1);split.commitSample();
  };
  sample(200,110);
  assert(split.selectionPanelCurrent()&&split.selectionPanel().selected==1);
  assert(split.enemyMarkers().count==1&&split.ownedMarkers().count==1);
  missing=unit+0x2FC;sample(210,111);
  assert(!split.selectionPanelCurrent()&&split.selectionPanel().frame==110);
  assert(split.enemyMarkersCurrent()&&split.enemyMarkers().frame==111);
  assert(split.ownedMarkersCurrent()&&split.ownedMarkers().frame==111);
  missing=spy+0x9C;sample(220,112);
  assert(split.selectionPanelCurrent()&&split.selectionPanel().frame==112);
  assert(!split.enemyMarkersCurrent()&&split.enemyMarkers().tick==210);
  assert(split.ownedMarkersCurrent()&&split.ownedMarkers().frame==112);
  sample(461,113);assert(!split.enemyMarkersCurrent()&&!split.enemyMarkers().tick&&!split.enemyMarkers().count);
  missing=0;sample(470,114);assert(split.enemyMarkersCurrent()&&split.enemyMarkers().frame==114&&split.enemyMarkers().count==1);
  assert(split.specialEnemyMarkersCurrent()&&split.specialEnemyMarkers().count==1);
  missing=spyType+0xC9A;sample(480,115);
  assert(split.enemyMarkersCurrent()&&split.enemyMarkers().frame==115&&split.enemyMarkers().count==1);
  assert(!split.specialEnemyMarkersCurrent()&&split.specialEnemyMarkers().frame==114&&split.specialEnemyMarkers().tick==470);
  missing=0;sample(490,116);assert(split.specialEnemyMarkersCurrent()&&split.specialEnemyMarkers().frame==116);
  // A missing crate cell must not invalidate the unit and selection layers.
  constexpr uint32_t cells=0x700000,cell=0x760000,overlay=0x770000;
  constexpr uint32_t crate=0x87F7E8+344,cellSlot=cells+(40*512+40)*4;
  m.put(0x87F7E8+316,cells);m.put<int>(0x87F7E8+320,512*512);m.put(cellSlot,cell);
  m.put<int>(crate,110);m.put<int>(crate+8,200);m.put<int16_t>(crate+12,40);m.put<int16_t>(crate+14,40);
  m.vec(0xA83D80,0x110400,{overlay});m.put<uint8_t>(overlay+0x2AA,1);
  sample(500,117,Crates);assert(split.state().crateCount==1);
  const auto originalCrate=split.state().crates[0];
  m.put<int>(tactical+0xB0,-313);missing=cell+0x44;sample(510,118,Crates);
  assert(split.enemyMarkersCurrent()&&split.enemyMarkers().frame==118&&split.selectionPanelCurrent());
  assert(split.state().crateCount==1&&split.state().crates[0].x==originalCrate.x-7);
  assert(split.crateDisplayCurrent(749)&&!split.crateDisplayCurrent(750));
  missing=0x89E7C0;sample(520,118,Crates);assert(split.state().crateCount==1);
  assert(!split.crateDisplayCurrent(750));
  sample(750,119,Crates);assert(split.state().crateCount==0&&split.enemyMarkers().frame==119);
  missing=0;sample(760,120,Crates);assert(split.state().crateCount==1);
  m.put<uint32_t>(cellSlot,0);sample(770,121,Crates);assert(split.state().crateCount==0);
  m.put(cellSlot,cell);sample(780,122,Crates);assert(split.state().crateCount==1);
  split.worldEpoch(78);missing=cell+0x44;sample(790,123,Crates);
  assert(!split.state().crateCount&&split.enemyMarkers().match==78);
  // Read-only can enumerate verified supers. A gap affects just that list.
  constexpr uint32_t super=0x780000,superType=0x790000;
  m.vec(house+0x254,0x110500,{super});m.put(super+0x2C,house);
  m.put<uint8_t>(super+0x6D,1);m.put(super+0x28,superType);
  std::memcpy(m.bytes.data()+superType+0x24,"TESTSW",7);
  missing=0;sample(800,124);assert(m.superScans==1&&split.state().swCount==1);
  missing=super+0x2C;sample(810,125);
  assert(m.superScans==1&&!split.state().swCount&&split.enemyMarkers().frame==125&&split.selectionPanelCurrent());
  missing=0;sample(820,126);assert(split.state().swCount==1);
  // The same logic frame can switch to or from Runtime ownership.
  sample(830,126,0,false);assert(!m.superScans&&!split.state().swCount);
  sample(840,126);assert(m.superScans==1&&split.state().swCount==1);
 }
 std::cout<<"PASS independent switch matrix, shared roster, publication membership, both-channel rollback/rebase/menu/reset; special-only markers and isolated crate/superweapon gaps, same-frame ownership changes\n";
}
