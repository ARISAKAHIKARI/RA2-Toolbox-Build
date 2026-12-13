#pragma once
#include "construction_presentation_worker.h"
// The dispatcher is the sole owner of these books. No Host display lease,
// shared mutable vector, or external command ACK can advance their heads.
namespace reservationruntime {
using namespace assist::construction;
static Book books[4];
static uint32_t epoch=0,owner=0,revision=0,nextToken=0;
static int issuedFrame[4]={-1,-1,-1,-1},lastFrame=-1;
static PresentationWorker presentationWorker;
static QueueView publishedQueue{};
static PresentationResult forecastResult{};
static DWORD presentationAt=0,forecastRequestedAt=0;
static uint32_t choiceSerial=0,requestedRevision=0,requestedPreference=0,requestedTechnology=0;
static uint64_t requestedCatalogue=0;
static uint32_t completeChoiceRevision=0,completeChoicePreference=0,completeChoiceTechnology=0;
static uint64_t completeChoiceCatalogue=0;
static uint32_t products[4]{},identities[4]{};
static constexpr uint32_t unitOffsets[]={0x53B0,0x53B4,0x53B8,0x53AC};
static void changed(){if(!++revision)++revision;}
static void clear(int tab){books[tab]={};changed();}
static void reset(){
 for(auto&b:books)b={};
 std::fill_n(products,4,0);std::fill_n(identities,4,0);std::fill_n(issuedFrame,4,-1);
 epoch=owner=0;lastFrame=-1;presentationAt=forecastRequestedAt=0;changed();
 presentationWorker.invalidate();publishedQueue={};forecastResult={};completeChoiceRevision=0;
 if(sh){InterlockedIncrement(&sh->reserveNativeSeq);sh->reserveNative={};MemoryBarrier();InterlockedIncrement(&sh->reserveNativeSeq);
  InterlockedIncrement(&sh->reserveBadgesSeq);sh->reserveBadges={};MemoryBarrier();InterlockedIncrement(&sh->reserveBadgesSeq);
  InterlockedIncrement(&sh->reserveChoicesSeq);sh->reserveChoices={};MemoryBarrier();InterlockedIncrement(&sh->reserveChoicesSeq);
  InterlockedIncrement(&sh->reserveQueueSeq);sh->reserveQueue={};MemoryBarrier();InterlockedIncrement(&sh->reserveQueueSeq);
  InterlockedIncrement(&sh->reservePolicySeq);sh->reservePolicy={};MemoryBarrier();InterlockedIncrement(&sh->reservePolicySeq);
  sh->reserveConsumed=sh->reserveInput;sh->reserveEditResult=-4;MemoryBarrier();sh->reserveEditAck=sh->reserveEditRequest;}
}
static int slot(int index){for(int i=0;i<snap.typeCount&&i<MaxTypes;++i)if(encodeReservationType(snap.types[i].kind,snap.types[i].index)==index)return i;return -1;}
static bool factory(uint32_t offset,uint32_t&f,uint32_t&p,int&queued){
 f=p=0;queued=0;uint32_t h=0;
 if(!readLiveWorld(owner+offset,&f,4))return false;
 if(!f)return true;
 return f>=0x10000&&readLiveWorld(f+0x6C,&h,4)&&h==owner&&readLiveWorld(f+0x58,&p,4)&&
  readLiveWorld(f+0x50,&queued,4)&&queued>=0&&queued<=UnitReservationCapacity;
}
static bool observeBuildings(){
 uint32_t next[2]{},ids[2]{};
 for(int tab=0;tab<2;++tab){uint32_t f=0;int q=0;
  if(!factory(tab?0x53CC:0x53BC,f,next[tab],q))return false;
  if(next[tab]&&(next[tab]<0x10000||!readLiveWorld(next[tab]+0x10,&ids[tab],4)||!ids[tab]))return false;
 }
 if(!std::equal(next,next+2,products)||!std::equal(ids,ids+2,identities))changed();
 std::copy_n(next,2,products);std::copy_n(ids,2,identities);return true;
}
static bool unitProduction(int lane,uint32_t expected,UnitProduction&out){
 if(lane<0||lane>=4||expected<0x10000)return false;
 uint32_t f=0,p=0,items=0;UnitProduction v{};
 if(!factory(unitOffsets[lane],f,p,v.queued))return false;
 if(v.queued){uint32_t entries[UnitReservationCapacity]{};
  if(!readLiveWorld(f+0x44,&items,4)||items<0x10000||!readLiveWorld(items,entries,size_t(v.queued)*4))return false;
  v.matching=int(std::count(entries,entries+v.queued,expected));
 }
 if(p&&(p<0x10000||!readLiveWorld(p+0x10,&v.active,4)||!v.active||
    !readLiveWorld(p+(lane==0?0x6C0:0x6C4),&v.activeType,4)||v.activeType<0x10000))return false;
 out=v;return true;
}
static int lane(const Type&t){return t.kind==16?0:t.kind==40?(t.naval?2:1):t.kind==3?3:-1;}
static bool parentState(const Book&b,bool&onMap,bool&same){
 uint8_t state[0x220]{};onMap=same=false;
 if(b.source<0x10000||!readLiveWorld(b.source,state,sizeof state))return false;
 uint32_t id=0,h=0;int hp=0;memcpy(&id,state+0x10,4);memcpy(&h,state+0x21C,4);memcpy(&hp,state+0x6C,4);
 same=id==b.id&&h==owner;onMap=same&&!state[0x81]&&state[0x90]&&state[0x74]&&hp>0;return true;
}
static uint32_t presentationTechnology(){
 const bool full=(sh->flags&UnsafeTech)&&snap.techOpen;
 const bool legacy=full&&riskTechActive;
 const bool parameters=full&&techmode::parameters(techImplementation)&&techparameters::desired&&
  !techparameters::failure&&techparameters::policy.enabled&&owner==techparameters::policy.house&&
  techparameters::ready(techparameters::FullGroup);
 const bool exact=(sh->techEnhance&1u)&&sh->techEnhanceImplementation==1;
 return uint32_t(legacy)|(uint32_t(parameters)<<1)|(uint32_t(exact)<<2)|
  (uint32_t(sh->techEnhanceCompareLevel!=0)<<3);
}
static bool matchingForecast(const PresentationResult&result,uint32_t technology,DWORD now){
 return result.match==epoch&&result.house==owner&&result.revision==revision&&
  result.catalogue==catalogueHash&&result.technology==technology&&
  result.preference==uint32_t(sh->reserveShowNativeUnits!=0)&&DWORD(now-result.tick)<=750;
}
static Forecast forecast(int s,DWORD now){
 return matchingForecast(forecastResult,presentationTechnology(),now)?forecastResult.forecast[s]:Forecast::Unknown;
}
static void servicePresentation(DWORD now,bool submit){
 if(!sh||sh->stop||fault||!readonly::commands(sh)||!(sh->flags&ReserveConstruction)||
    !epoch||epoch!=match||owner!=lastHouse)return;
 const uint32_t technology=presentationTechnology();
 PresentationResult result{};
 if(presentationWorker.take(result)&&result.match==epoch&&result.house==owner&&
    result.scenario==get<uint32_t>(0xA8B230)){
  if(sh->foreground&&result.native.valid(epoch,owner)){
   InterlockedIncrement(&sh->reserveNativeSeq);sh->reserveNative=result.native;MemoryBarrier();InterlockedIncrement(&sh->reserveNativeSeq);
  }
  if(sh->foreground&&result.badges.queueRevision==revision&&result.badges.valid(epoch,owner)){
   InterlockedIncrement(&sh->reserveBadgesSeq);sh->reserveBadges=result.badges;MemoryBarrier();InterlockedIncrement(&sh->reserveBadgesSeq);
  }
  if(result.forecastSampled&&matchingForecast(result,technology,now)){
   forecastResult=result;
   const bool haveComplete=completeChoiceRevision==revision&&completeChoicePreference==result.preference&&
    completeChoiceTechnology==technology&&completeChoiceCatalogue==result.catalogue;
   if(sh->foreground&&result.choicesAvailable&&(result.forecastComplete||!haveComplete)){
    auto&view=result.choices;
    if(!++choiceSerial)++choiceSerial;
    view.revision=choiceSerial;
    if(view.valid(epoch,owner)){
     InterlockedIncrement(&sh->reserveChoicesSeq);sh->reserveChoices=view;MemoryBarrier();InterlockedIncrement(&sh->reserveChoicesSeq);
     if(result.forecastComplete){
      completeChoiceRevision=revision;completeChoicePreference=result.preference;
      completeChoiceTechnology=technology;completeChoiceCatalogue=result.catalogue;
     }
    }
   }
  }
 }
 if(!submit||publishedQueue.revision!=revision||!publishedQueue.valid(epoch))return;
 const bool foreground=sh->foreground!=0;
 bool queued=false;for(const auto&book:books)queued|=!book.items.empty();
 if(!foreground&&!queued)return;
 if(presentationAt&&DWORD(now-presentationAt)<32)return;
 const uint32_t preference=sh->reserveShowNativeUnits?1u:0u;
 const bool changedInputs=requestedRevision!=revision||requestedCatalogue!=catalogueHash||
  requestedPreference!=preference||requestedTechnology!=technology;
 const bool wantsChoices=catalogueReady&&snap.typeCount>0&&snap.typeCount<=ChoiceCapacity&&
  (changedInputs||!forecastRequestedAt||DWORD(now-forecastRequestedAt)>=(foreground?200u:500u));
 if(!foreground&&!wantsChoices)return;
 PresentationInput input{};
 input.queue=publishedQueue;input.scenario=get<uint32_t>(0xA8B230);
 input.preference=preference;input.technology=technology;input.catalogue=catalogueHash;
 input.foreground=foreground;input.choices=wantsChoices;
 if(wantsChoices){
  input.count=snap.typeCount;
  for(int n=0;n<input.count;++n){
   const auto&t=snap.types[n];const auto pointer=typePointers[n];
   const bool full=((technology&1u)&&techAllowed[n])||
    ((technology&2u)&&techparameters::fullIdentity(pointer));
   input.types[n]={pointer,t.kind,t.index,t.naval!=0,{full,(technology&4u)!=0,(technology&8u)!=0,t.index}};
  }
 }
 if(input.scenario<0x10000||!presentationWorker.submit(input))return;
 presentationAt=now;
 if(wantsChoices){
  forecastRequestedAt=now;requestedRevision=revision;requestedCatalogue=catalogueHash;
  requestedPreference=preference;requestedTechnology=technology;
 }
}
static bool nativeCameo(int tab,int kind,int index){
 const uint32_t strip=Tabs+uint32_t(tab)*3988;
 int count=0;int32_t entries[75*13]{};
 if(!readLiveWorld(strip+84,&count,4)||count<0||count>75||
    (count&&!readLiveWorld(strip+88,entries,size_t(count)*52)))return false;
 for(int n=0;n<count;++n)if(entries[n*13]==index&&canonicalKind(entries[n*13+1])==kind)return true;
 return false;
}
static int edit(const Edit&e,DWORD now,bool native=false){
 if(e.match!=epoch||e.house!=owner||e.tab<0||e.tab>3||e.index<0)return -4;
 auto&b=books[e.tab];
 if(e.operation==1){
  int s=slot(e.index);if(s<0||!typePointers[s]||typeTab(s)!=e.tab||b.stage)return -4;
  if(e.tab<2&&(e.parent!=products[e.tab]||e.parentID!=identities[e.tab]))return -4;
  if(b.source&&products[e.tab]&&b.id!=identities[e.tab])return -4;
  if(!nativeCameo(e.tab,snap.types[s].kind,snap.types[s].index)){
   if(native)return -9;
   const auto answer=forecast(s,now);
   if(answer==Forecast::Unknown)return 0; // the pending edit can use the next async observation
   if(answer==Forecast::No)return -9;
  }
  if(!b.add(e.index,e.tab<2?assist::construction::Capacity:UnitReservationCapacity))return -4;
  if(b.items.size()==1){b.match=epoch;b.house=owner;b.source=products[e.tab];b.id=identities[e.tab];}
  changed();return 1;
 }
 if(e.operation!=2||(!native&&e.revision!=revision))return -4;
 int row=e.row;
 if(native){for(row=int(b.items.size())-1;row>=0&&b.items[row]!=e.index;--row){}}
 if(row<0||row>=int(b.items.size())||b.items[row]!=e.index)return -4;
 const bool locked=b.stage&&!b.confirmationWarned;
 if(e.all){if(locked)b.items.resize(1);else clear(e.tab);}
 else if(row==0&&locked)return -4;
 else if(row==0&&b.stage){b.consume(b.source,b.id);if(b.items.empty())clear(e.tab);}
 else {b.items.erase(b.items.begin()+row);if(b.items.empty())clear(e.tab);}
 changed();return 1;
}
static void publish(DWORD now,bool observed){
 if(observed&&publishedQueue.revision!=revision){
  QueueView v{};v.match=epoch;v.house=owner;v.tick=now;v.revision=revision;
  std::copy_n(products,4,v.products.begin());std::copy_n(identities,4,v.identities.begin());
  for(int n=0;n<4;++n){const auto&b=books[n];auto&d=v.books[n];d.source=b.source;d.id=b.id;d.token=b.token;d.warned=b.confirmationWarned;d.stage=b.stage;d.count=int32_t(b.items.size());std::copy(b.items.begin(),b.items.end(),d.items.begin());}
  publishedQueue=v;InterlockedIncrement(&sh->reserveQueueSeq);sh->reserveQueue=v;MemoryBarrier();InterlockedIncrement(&sh->reserveQueueSeq);
 }
 InputPolicy p{};
 int tab=-1;readLiveWorld(0x87F7E8+0x539C,&tab,4);
 if(observed&&snap.commandStatus==1&&sh->foreground&&tab>=0&&tab<2&&products[tab]&&!books[tab].stage){
  const auto&b=books[tab];p={epoch,owner,products[tab],identities[tab],now,tab,uint32_t(assist::construction::Capacity-b.items.size())};
  p.count=int(b.items.size());std::copy(b.items.begin(),b.items.end(),p.queued);
 }
 InterlockedIncrement(&sh->reservePolicySeq);sh->reservePolicy=p;MemoryBarrier();InterlockedIncrement(&sh->reservePolicySeq);
}
static void tick(uint32_t house,int frame,DWORD now,bool hidden){
 if(!(sh->flags&ReserveConstruction)){if(epoch)reset();return;}
 if(epoch!=match||owner!=house){
  // Retire old-world books but do not drop a newly submitted same-world
  // edit: the controller first needs a valid publication before editing.
  reset();epoch=match;owner=house;
 }
 if(!simulationReady(false,hidden)||get<bool>(0xA8BC60+25))return;
 const bool observed=observeBuildings();if(!observed){publish(now,false);return;}
 servicePresentation(now,false);
 if(!hidden&&sh->reserveEditRequest!=sh->reserveEditAck){
  uint32_t serial=sh->reserveEditRequest;MemoryBarrier();auto e=sh->reserveEdit;MemoryBarrier();
  if(serial==sh->reserveEditRequest){
   const int result=DWORD(now-e.tick)<=1500?edit(e,now):-4;
   if(result){sh->reserveEditResult=result;MemoryBarrier();sh->reserveEditAck=serial;}
  }
 }
 if(!hidden&&sh->reserveInput!=sh->reserveConsumed){
  uint32_t serial=sh->reserveInput;MemoryBarrier();auto c=sh->reserveClick;MemoryBarrier();
  if(serial==sh->reserveInput){
   if(DWORD(now-c.tick)<=1500){Edit e{};e.match=c.match;e.house=c.house;e.tab=c.tab;e.index=c.index;e.operation=c.operation;e.all=c.all;e.parent=c.parent;e.parentID=c.parentID;edit(e,now,true);}
   MemoryBarrier();sh->reserveConsumed=serial;
  }
 }
 if(frame!=lastFrame){lastFrame=frame;
  for(int tab=0;tab<4;++tab){auto&b=books[tab];if(b.items.empty())continue;
   const auto p=products[tab],id=identities[tab];int s=slot(b.head());if(s<0||!typePointers[s])continue;
   const auto&t=snap.types[s];
   if(b.stage==2){
    if(tab>=2){UnitProduction current{};if(unitProduction(b.unitLane,b.unitType,current)&&current.confirms(b.unitType,b.unitBefore)){
      b.consume(0,0);if(b.items.empty())clear(tab);else changed();continue;
    }}else if(p&&id!=b.id){uint32_t type=0;int index=-1;
      if(readLiveWorld(p+0x520,&type,4)&&type>=0x10000&&readLiveWorld(type+0xDF8,&index,4)&&index==t.index){
       b.consume(p,id);if(b.items.empty())clear(tab);else changed();continue;
      }
    }
    if(!b.confirmationWarned&&DWORD(now-b.sent)>5000){b.confirmationWarned=true;changed();}
    continue; // never resubmit an accepted, unconfirmed head
   }
   if(tab<2){
    if(p&&b.source&&id!=b.id){clear(tab);continue;}
    bool onMap=!b.source,same=true;
    if(b.source){
     if(!parentState(b,onMap,same))continue;
     if(!same){clear(tab);continue;}
     if(!onMap&&p!=b.source){
      if(!b.missing)b.missing=now;else if(DWORD(now-b.missing)>=250)clear(tab);continue;
     }
    }
    if(!b.afterPlacement(frame,onMap&&!p))continue;
   }
   if(int32_t(now-b.retry)<0)continue;
   if(!nativeDependenciesReady(0x6ABC60,0x4F7870,0x5F7900)||typeTab(s)!=tab)continue;
   if(!nativeCameo(tab,t.kind,t.index)){
    if(!b.source){
     const auto answer=forecast(s,now);
     if(answer==Forecast::Yes)b.missing=0;
     else if(answer==Forecast::No){
      if(!b.missing)b.missing=forecastResult.tick;
      else if(DWORD(forecastResult.tick-b.missing)>=500)clear(tab);
     }
    }
    continue;
   }
   b.missing=0;
   if(!reservationCanBuild(typePointers[s],house)||!techFactory(typePointers[s],house))continue;
   if(tab>=2){b.unitLane=lane(t);b.unitType=typePointers[s];
    if(b.unitLane<0||issuedFrame[b.unitLane]==frame||!unitProduction(b.unitLane,b.unitType,b.unitBefore)||b.unitBefore.occupancy()>=UnitCapacity)continue;
   }else{uint32_t f=0,product=0;int count=0;if(!factory(tab?0x53CC:0x53BC,f,product,count)||product||count)continue;}
   if(!nativeProduceEvent(house,t,true,0x0E,hidden)){b.retry=now+250;continue;}
   if(!++nextToken)++nextToken;b.token=nextToken;b.stage=2;b.sent=now;changed();
   if(tab>=2)issuedFrame[b.unitLane]=frame;else watchReservedSidebar(house,t.index,tab,b.id,now);
  }
 }
 publish(now,true);
 servicePresentation(now,true);
}
}
static void resetReservationQueue(){reservationruntime::reset();}
static void publishReservationNative(DWORD now){reservationruntime::servicePresentation(now,true);}
static bool stopReservationPresentation(){return reservationruntime::presentationWorker.stop();}
static void reservationQueueTick(uint32_t house,int frame,DWORD now,bool hidden=false){reservationruntime::tick(house,frame,now,hidden);}
