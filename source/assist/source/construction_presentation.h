#pragma once
#include "construction_catalog.h"
#include "construction_native_observation.h"
#include "construction_queue_wire.h"
#include "sidebar_policy.h"

namespace assist { namespace construction {
inline int encodeReservationType(int kind,int index){return kind==7?index:(kind<<16)|index;}
enum class Forecast : uint8_t { Unknown, No, Yes };

struct PresentationType {
 uint32_t pointer=0;
 int32_t kind=0,index=0;
 bool naval=false;
 Technology technology{};
};
struct PresentationInput {
 QueueView queue{};
 uint32_t scenario=0,preference=0,technology=0;
 uint64_t catalogue=0;
 bool foreground=false,choices=false;
 int count=0;
 std::array<PresentationType,ChoiceCapacity> types{};
};
struct PresentationResult {
 uint32_t match=0,house=0,scenario=0,revision=0,tick=0,preference=0,technology=0;
 uint64_t catalogue=0;
 NativeObservation native{};
 BadgeView badges{};
 ChoiceView choices{};
 bool choicesAvailable=false,forecastSampled=false,forecastComplete=false;
 std::array<Forecast,ChoiceCapacity> forecast{};
};

template<class Read> bool reservationWorld(Read read,uint32_t house,uint32_t scenario){
 uint32_t currentHouse=0,currentScenario=0;
 return scenario>=0x10000&&read(0xA83D4C,&currentHouse,4)&&currentHouse==house&&
  read(0xA8B230,&currentScenario,4)&&currentScenario==scenario;
}

template<class Read> bool forecastProduct(Read read,const QueueView&queue,int tab,bool&busy){
 uint32_t factory=0,house=0,product=0,id=0;
 const auto expected=queue.products[tab];
 const uint32_t offset=tab?0x53CC:0x53BC;
 if(!read(queue.house+offset,&factory,4))return false;
 busy=false;
 if(!factory)return !expected;
 if(factory<0x10000||!read(factory+0x6C,&house,4)||house!=queue.house||
    !read(factory+0x58,&product,4)||product!=expected)return false;
 if(!product)return true;
 int state=-1;
 if(!read(product+0x10,&id,4)||id!=queue.identities[tab]||!read(factory+0x24,&state,4))return false;
 busy=state==54;
 return true;
}

template<class Catalogue,class Read> bool loadReservationForecast(Catalogue&catalogue,Read read,const PresentationInput&input){
 const auto&queue=input.queue;
 std::vector<int> future;
 for(int tab=0;tab<2;++tab)if(const uint32_t product=queue.products[tab]){
  uint32_t type=0;int index=-1;uint8_t limbo=0,onMap=0,alive=0;
  if(!read(product+0x81,&limbo,1)||!read(product+0x74,&onMap,1)||!read(product+0x90,&alive,1))return false;
  if(!limbo&&onMap&&alive)continue;
  if(!read(product+0x520,&type,4)||type<0x10000||!read(type+0xDF8,&index,4))return false;
  if(index>=0)future.push_back(index);
 }
 if(!catalogue.load(queue.house,future))return false;
 int at[2]{};
 for(int pass=0;pass<2*Capacity;++pass){
  bool progress=false;
  for(int tab=0;tab<2;++tab){
   const auto&book=queue.books[tab];
   if(at[tab]>=book.count)continue;
   const auto it=std::find_if(input.types.begin(),input.types.begin()+input.count,[&](const PresentationType&t){
    return t.kind==7&&t.index==book.items[at[tab]];
   });
   if(it!=input.types.begin()+input.count&&catalogue.append(it->index,it->technology)){
    ++at[tab];progress=true;
   }
  }
  if(!progress)break;
 }
 return true;
}

inline int nativeReservationRank(const NativeObservation&native,int tab,const PresentationType&type){
 const auto&strip=native.tabs[tab];
 for(int i=0;i<strip.count;++i){
  const auto&item=strip.items[i];
  if(item.index==type.index&&sidebarpolicy::canonicalKind(item.kind)==type.kind)return i;
 }
 return strip.count;
}

template<class Read> void sampleReservationBadges(Read read,const PresentationInput&input,const NativeObservation&native,BadgeView&result){
 const auto&queue=input.queue;
 BadgeView next{};next.match=queue.match;next.house=queue.house;next.tick=native.tick;next.queueRevision=queue.revision;
 NativeIdentity identity{};
 const auto state=sampleNativeView(read,next.native,identity);
 if(state==NativeRead::Unavailable||identity.tab!=native.tab)return;
 if(state==NativeRead::Ready){
  next.visible=1;
  const auto&book=queue.books[next.native.tab];
  for(int n=0;n<next.native.count;++n){
   const auto&cell=next.native.cells[n];uint32_t mask=0;
   for(int i=0;i<book.count&&i<Capacity;++i)if(book.items[i]==cell.index)mask|=1u<<i;
   if(mask)next.badges[next.count++]={cell.x,cell.y+cell.h-16,cell.w,16,mask};
  }
 }
 result=next;
}

template<class Read> PresentationResult sampleReservationPresentation(Read read,const PresentationInput&input,uint32_t now){
 const auto&queue=input.queue;
 PresentationResult result{};
 if(!queue.valid(queue.match)||!reservationWorld(read,queue.house,input.scenario))return result;
 result.match=queue.match;result.house=queue.house;result.scenario=input.scenario;
 result.revision=queue.revision;result.tick=now;result.catalogue=input.catalogue;
 result.preference=input.preference;result.technology=input.technology;
 if(input.foreground&&observeNativeSidebar(read,queue.match,queue.house,now,result.native))
  sampleReservationBadges(read,input,result.native,result.badges);
 if(input.choices&&input.count>0&&input.count<=ChoiceCapacity){
  result.forecastSampled=true;
  bool busy[2]{};
  const bool factories=forecastProduct(read,queue,0,busy[0])&&forecastProduct(read,queue,1,busy[1]);
  bool complete=true,allReads=true;
  auto checked=[&](uint32_t address,void*out,size_t bytes){
   const bool ok=read(address,out,bytes);complete&=ok;allReads&=ok;return ok;
  };
  Catalogue<decltype(checked)> catalogue(checked,true);
  const bool ready=factories&&loadReservationForecast(catalogue,checked,input)&&complete;
  const bool nativeReady=result.native.valid(queue.match,queue.house);
  struct Ranked {ChoiceEntry choice;int rank;bool requiresForecast;};
  std::vector<Ranked> choices;
  if(nativeReady)choices.reserve(size_t(input.count));
  for(int i=0;i<input.count;++i){
   const auto&type=input.types[i];if(type.pointer<0x10000)continue;
   int tab=-1;
   if(type.kind==7){
    int category=-1;if(!read(type.pointer+0xE08,&category,4))continue;
    tab=category==5?1:0;
   }else if(type.kind==16)tab=2;
   else if(type.kind==3||type.kind==40)tab=3;
   else continue;
   const int index=encodeReservationType(type.kind,type.index);
   const auto&book=queue.books[tab];
   const auto end=book.items.begin()+book.count;
   const bool queued=std::find(book.items.begin(),end,index)!=end;
   if(!input.foreground&&!queued)continue;
   const int rank=nativeReady?nativeReservationRank(result.native,tab,type):0;
   const bool native=nativeReady&&rank<result.native.tabs[tab].count;
   bool future=false;
   if(ready&&(!native||queued)){
    complete=true;
    const bool possible=catalogue.possible(type.pointer,type.kind,type.naval,true,type.technology);
    future=possible&&!catalogue.possible(type.pointer,type.kind,type.naval,false,type.technology);
    if(complete)result.forecast[i]=possible?Forecast::Yes:Forecast::No;
    else future=false;
   }
   if(nativeReady&&showReservationChoice(tab,native,queued,future,tab<2&&busy[tab],input.preference!=0))
    choices.push_back({{index,tab,i,type.pointer,native?0u:1u},rank,!queued&&!native});
  }
  // A long forecast may span simulation frames. Recheck mutable factory
  // identity and the world instead of requiring the original logic frame.
  bool currentBusy[2]{};
  const bool sameFactories=factories&&forecastProduct(read,queue,0,currentBusy[0])&&
   forecastProduct(read,queue,1,currentBusy[1])&&currentBusy[0]==busy[0]&&currentBusy[1]==busy[1];
  result.forecastComplete=ready&&allReads&&sameFactories;
  if(!result.forecastComplete){
   result.forecast.fill(Forecast::Unknown);
   choices.erase(std::remove_if(choices.begin(),choices.end(),[](const Ranked&choice){
    return choice.requiresForecast;
   }),choices.end());
  }
  if(nativeReady){
   std::stable_sort(choices.begin(),choices.end(),[](const Ranked&a,const Ranked&b){
    return a.choice.tab<b.choice.tab||(a.choice.tab==b.choice.tab&&a.rank<b.rank);
   });
   auto&view=result.choices;
   view.match=queue.match;view.house=queue.house;view.tick=now;view.queueRevision=queue.revision;
   view.showNativeUnits=input.preference;view.count=int32_t(choices.size());
   for(int n=0;n<view.count;++n)view.items[n]=choices[n].choice;
   result.choicesAvailable=true;
  }
 }
 if(!reservationWorld(read,queue.house,input.scenario))return {};
 return result;
}
}}
