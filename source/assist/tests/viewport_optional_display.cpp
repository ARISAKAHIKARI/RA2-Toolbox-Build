#include "../../external_reader/source/child_overlay_sample.h"
#include "../../external_reader/source/factory_progress.h"
#include <cassert>
#include <map>

struct Memory {
 std::map<uint32_t,uint8_t> bytes;
 template<class T> void set(uint32_t address,const T&value){
  const auto*data=reinterpret_cast<const uint8_t*>(&value);
  for(size_t i=0;i<sizeof value;++i)bytes[address+uint32_t(i)]=data[i];
 }
 bool read(uint32_t address,void*out,size_t size) const {
  auto*data=static_cast<uint8_t*>(out);
  for(size_t i=0;i<size;++i){
   auto p=bytes.find(address+uint32_t(i));
   if(p==bytes.end())return false;
   data[i]=p->second;
  }
  return true;
 }
};

int main(){
 using namespace external;
 constexpr uint32_t match=4,house=0x20000,scenario=0x30000,rules=0x40000;
 constexpr uint32_t plane=0x50000,slave=0x60000,type=0x70000;
 Memory memory;
 const auto read=[&](uint32_t p,void*out,size_t n){return memory.read(p,out,n);};
 memory.set(0xA83D4C,house);memory.set(0xA8B230,scenario);memory.set(0x8871E0,rules);
 const double thresholds[]={0.5,0.25};
 memory.set(rules+0x1700,thresholds);memory.set(0xB0CD48,0.4);
 for(uint32_t p:{plane,slave}){
  const uint8_t raw[0x6C8]{};memory.set(p,raw);
  memory.set<uint8_t>(p+0x74,1);memory.set<uint8_t>(p+0x90,1);
  memory.set(p+0x21C,house);memory.set(p+0x6C,25);
 }
 memory.set(plane,0x7E22A4u);memory.set(plane+0x10,20u);
 memory.set(plane+0x2D4,0x80000u);memory.set(plane+0x6C4,type);memory.set(plane+0x9C,1234);
 memory.set(type+0xA0,100);memory.set(type+0x3E0,-12);
 memory.set(slave,0x7EB058u);memory.set(slave+0x10,21u); // visible selection with an off-map member
 memory.set<uint8_t>(slave+0x81,1);
 mainview::View view{};
 view.house=house;view.scenario=scenario;view.frame=100;
 childoverlay::Request request{};
 request.house=house;request.match=match;request.revision=8;request.count=2;
 request.selected[0]={20,plane};request.selected[1]={21,slave};request.ordered[0]=20;request.orderedCount=1;
 childoverlay::Sample child{};
 assert(childoverlay::sample(read,request,view,match,child)&&child.valid(request));
 assert(child.memberCount==2&&child.count==1&&child.members[1]==21);
 assert(child.units[0].id==20&&child.units[0].delta==-12&&child.units[0].x==1234);
 assert(child.units[0].filled==4&&child.units[0].color==2&&child.units[0].order);
 assert(child.zScale==0.4);

 // A failed metadata read leaves the previous complete view intact.
 memory.bytes.erase(type+0xA0);
 ++view.frame;
 assert(!childoverlay::sample(read,request,view,match,child)&&child.frame==100);
 memory.set(type+0xA0,100);
 // Reusing the actor address for another UID removes the old bar and selection.
 memory.set(plane+0x10,99u);
 assert(childoverlay::sample(read,request,view,match,child)&&child.count==0&&child.memberCount==1);
 auto newer=request;++newer.revision;assert(!child.valid(newer));
 // A changed House or scenario invalidates an observation even after the raw reads succeed.
 memory.set(0xA8B230,scenario+4);
 assert(!childoverlay::sample(read,request,view,match,child));

 constexpr uint32_t factory=0x90000,emptyFactory=0xA0000;
 memory.set(house+0x53BC,factory);memory.set(house+0x53CC,emptyFactory);
 for(uint32_t p:{factory,emptyFactory}){memory.set(p+0x6C,house);memory.set(p+0x24,27);}
 memory.set(factory+0x58,0xB0000u);memory.set(emptyFactory+0x58,0u);
 production::Progress progress;
 assert(production::sampleProgress(read,match,house,200,progress)&&progress.valid(match,house));
 assert(progress.step[0]==27&&progress.step[1]==production::Progress::Idle&&progress.step[2]==production::Progress::Missing);
 memory.set(0xA83D4C,house+8);assert(!production::sampleProgress(read,match,house,300,progress)&&progress.tick==200);
}
