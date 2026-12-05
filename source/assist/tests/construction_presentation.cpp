#include "../source/construction_presentation.h"

#include <cassert>
#include <cstring>
#include <map>

using namespace assist::construction;

struct Memory {
 std::map<uint32_t,uint8_t> bytes;
 template<class T> void put(uint32_t address,const T&value){
  const auto*data=reinterpret_cast<const uint8_t*>(&value);
  for(size_t n=0;n<sizeof value;++n)bytes[address+uint32_t(n)]=data[n];
 }
 bool read(uint32_t address,void*out,size_t size)const{
  auto*data=static_cast<uint8_t*>(out);
  for(size_t n=0;n<size;++n){
   const auto found=bytes.find(address+uint32_t(n));
   if(found==bytes.end())return false;
   data[n]=found->second;
  }
  return true;
 }
};

int main(){
 constexpr uint32_t house=0x200000,country=0x210000,rules=0x220000,scenario=0x230000;
 constexpr uint32_t buildings=0x240000,power=0x250000,barracks=0x260000,infantry=0x270000,requirements=0x280000;
 constexpr uint32_t sidebar=0x87F7E8;
 Memory memory;
 const auto read=[&](uint32_t a,void*out,size_t size){return memory.read(a,out,size);};
 memory.put(0xA83D4C,house);memory.put(0xA8B230,scenario);memory.put(0xA8ED84,12345);
 memory.put(sidebar+0x539C,2);
 for(uint32_t tab=0;tab<4;++tab)memory.put(sidebar+0x1544+tab*3988+84,tab==2?1:0);
 int32_t entry[13]={4,16};memory.put(sidebar+0x1544+2*3988+88,entry);
 memory.put(house+0x53BC,0u);memory.put(house+0x53CC,0u);
 memory.put(house+0x34,country);memory.put(0x8871E0,rules);
 memory.put(country+0xB8,0);memory.put(country+0xB4,0);memory.put(house+0x1D4,10);
 char countryName[25]{};memory.put(country+0x98,countryName);
 memory.put(0xA83C68+4,buildings);memory.put(0xA83C68+16,2);
 memory.put(buildings,power);memory.put(buildings+4,barracks);
 uint32_t emptyCounter[3]{};memory.put(house+0x5550,emptyCounter);memory.put(house+0x5500,emptyCounter);
 auto list=[&](uint32_t at,uint32_t data,int count){
  memory.put(at+4,data);memory.put(at+8,count);memory.put(at+16,count);
 };
 for(uint32_t group=0;group<6;++group)list(rules+0x358+group*28,0,0);
 for(uint32_t type:{power,barracks}){
  memory.put(type+0xE08,0);memory.put(type+0x634,1);
  memory.put(type+0x6CC,1u);memory.put(type+0xDA0,UINT32_MAX);memory.put(type+0xDA4,UINT32_MAX);
  for(uint32_t n=0;n<3;++n)memory.put<uint8_t>(type+0xD9B+n,0);
  list(type+0x654,0,0);
 }
 list(power+0x638,0,0);list(barracks+0x638,requirements,1);memory.put(requirements,0);

 PresentationInput input{};
 input.queue.match=9;input.queue.house=house;input.queue.tick=1;input.queue.revision=7;
 input.queue.books[0].count=1;input.queue.books[0].items[0]=0;
 input.scenario=scenario;input.catalogue=8;input.preference=1;input.foreground=input.choices=true;
 input.count=3;input.types[0]={power,7,0};input.types[1]={barracks,7,1};input.types[2]={infantry,16,4};
 // The logic frame may advance after the captured sidebar. The forecast
 // requires a stable world and product identity, plus an exact queue revision.
 bool capturedSidebar=false;
 const auto advancing=[&](uint32_t a,void*out,size_t size){
  const auto ok=read(a,out,size);
  if(a==country+0xB8&&!capturedSidebar){capturedSidebar=true;memory.put(0xA8ED84,12346);}
  return ok;
 };
 auto result=sampleReservationPresentation(advancing,input,100);
 assert(result.match==9&&result.revision==7&&result.native.frame==12345);
 assert(result.badges.valid(9,house)&&!result.badges.visible);
 assert(result.forecastComplete&&result.forecast[1]==Forecast::Yes);
 assert(result.choicesAvailable&&result.choices.count==3&&result.choices.items[1].future==1);

 // A missing prerequisite read preserves the native and queued rows and
 // gives the job service no negative decision about the pending dependency.
 memory.bytes.erase(requirements);
 result=sampleReservationPresentation(read,input,101);
 assert(result.native.valid(9,house)&&result.choicesAvailable&&!result.forecastComplete);
 assert(result.choices.count==2&&result.forecast[1]==Forecast::Unknown);

 // Hidden foreground presentation is independent of background FIFO forecasts.
 memory.put(requirements,0);input.foreground=false;
 result=sampleReservationPresentation(read,input,102);
 assert(!result.choicesAvailable&&!result.native.valid(9,house)&&result.forecast[0]==Forecast::Yes);
 memory.put(0xA8B230,scenario+4);
 assert(!sampleReservationPresentation(read,input,103).match);
}
