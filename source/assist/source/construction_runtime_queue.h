#pragma once
#include "construction_catalog.h"
// The dispatcher is the sole owner of these books. No Host display lease,
// shared mutable vector, or external command ACK can advance their heads.
namespace reservationruntime {
using namespace assist::construction;
static Book books[4];
static uint32_t epoch=0,owner=0,revision=0,nextToken=0;
static int issuedFrame[4]={-1,-1,-1,-1},lastFrame=-1;
static DWORD lastForecast=0,lastChoicesAt=0,lastBadgeAt=0;
static uint32_t lastBadgeRevision=0;
static uint32_t choiceSerial=0,lastChoiceQueueRevision=0,lastChoicePreference=0;
static bool choicesPublished=false;
static uint32_t lastChoiceProducts[2]{},lastChoiceIdentities[2]{};
static uint32_t products[4]{},identities[4]{};
static constexpr uint32_t unitOffsets[]={0x53B0,0x53B4,0x53B8,0x53AC};
static void changed(){if(!++revision)++revision;}
static void clear(int tab){books[tab]={};changed();}
static void reset(){
 for(auto&b:books)b={};
 std::fill_n(products,4,0);std::fill_n(identities,4,0);std::fill_n(issuedFrame,4,-1);
 epoch=owner=0;lastFrame=-1;lastForecast=lastChoicesAt=lastBadgeAt=0;choicesPublished=false;changed();
 if(sh){InterlockedIncrement(&sh->reserveBadgesSeq);sh->reserveBadges={};MemoryBarrier();InterlockedIncrement(&sh->reserveBadgesSeq);
  InterlockedIncrement(&sh->reserveChoicesSeq);sh->reserveChoices={};MemoryBarrier();InterlockedIncrement(&sh->reserveChoicesSeq);
  InterlockedIncrement(&sh->reserveQueueSeq);sh->reserveQueue={};MemoryBarrier();InterlockedIncrement(&sh->reserveQueueSeq);
  InterlockedIncrement(&sh->reservePolicySeq);sh->reservePolicy={};MemoryBarrier();InterlockedIncrement(&sh->reservePolicySeq);
  sh->reserveConsumed=sh->reserveInput;sh->reserveEditResult=-4;MemoryBarrier();sh->reserveEditAck=sh->reserveEditRequest;}
}
static int encode(int kind,int index){return kind==7?index:(kind<<16)|index;}
static int slot(int index){for(int i=0;i<snap.typeCount&&i<MaxTypes;++i)if(encode(snap.types[i].kind,snap.types[i].index)==index)return i;return -1;}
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
static Technology technology(int s){
 const auto&t=snap.types[s];return {techGate(typePointers[s],owner)||techParameterReservationAllowed(typePointers[s],owner),
  sh->techEnhance&&sh->techEnhanceImplementation==1,sh->techEnhanceCompareLevel!=0,t.index};
}
// One bounded, game-thread read-only observation; one catalogue serves
// every candidate and both prerequisite chains. No native engine calls
// are made by the catalogue itself.
template<class C,class Read>static bool loadForecast(C&catalogue,Read read){
 std::vector<int> future;
 for(int tab=0;tab<2;++tab)if(products[tab]){
  uint32_t type=0;int index=-1;uint8_t limbo=0,onMap=0,alive=0;
  if(!read(products[tab]+0x81,&limbo,1)||!read(products[tab]+0x90,&onMap,1)||!read(products[tab]+0x74,&alive,1))return false;
  if(!limbo&&onMap&&alive)continue;
  if(!read(products[tab]+0x520,&type,4)||type<0x10000||!read(type+0xDF8,&index,4))return false;
  if(index>=0)future.push_back(index);
 }
 if(!catalogue.load(owner,future))return false;
 size_t at[2]{};
 for(int pass=0;pass<2*assist::construction::Capacity;++pass){bool progress=false;
  for(int tab=0;tab<2;++tab)if(at[tab]<books[tab].items.size()){
   int bslot=slot(books[tab].items[at[tab]]);
   if(bslot>=0&&catalogue.append(snap.types[bslot].index,technology(bslot))){++at[tab];progress=true;}
  }
  if(!progress)break;
 }
 return true;
}
static bool forecast(int s,bool&possible){
 bool complete=true;auto read=[&](uint32_t at,void*out,size_t n){bool ok=readLiveWorld(at,out,n);complete&=ok;return ok;};
 Catalogue<decltype(read)> catalogue(read,true);
 if(!loadForecast(catalogue,read))return false;
 const auto&t=snap.types[s];possible=catalogue.possible(typePointers[s],t.kind,t.naval!=0,true,technology(s));
 return complete;
}
static bool nativeRank(const NativeObservation&obs,int tab,int kind,int index,int&rank){
 rank=obs.tabs[tab].count;
 for(int n=0;n<rank;++n){const auto&c=obs.tabs[tab].items[n];
  if(c.index==index&&canonicalKind(c.kind)==kind){rank=n;return true;}
 }
 return false;
}
static void publishChoices(DWORD now){
 if(!catalogueReady||snap.typeCount<=0||snap.typeCount>ChoiceCapacity)return;
 const uint32_t preference=sh->reserveShowNativeUnits?1u:0u;
 const bool changedInputs=!choicesPublished||lastChoiceQueueRevision!=revision||lastChoicePreference!=preference||
  !std::equal(products,products+2,lastChoiceProducts)||!std::equal(identities,identities+2,lastChoiceIdentities);
 if(lastChoicesAt&&DWORD(now-lastChoicesAt)<(changedInputs?50u:250u))return;
 lastChoicesAt=now;
 NativeObservation obs{};
 if(!observeNativeSidebar(readLiveWorld,epoch,owner,now,obs))return;
 bool complete=true;auto read=[&](uint32_t at,void*out,size_t n){bool ok=readLiveWorld(at,out,n);complete&=ok;return ok;};
 Catalogue<decltype(read)> catalogue(read,true);
 bool attempted=false,forecastReady=false;
 bool busy[2]{};
 for(int tab=0;tab<2;++tab)if(products[tab]){
  uint32_t f=0,p=0;int count=0,state=-1;
  if(!factory(tab?0x53CC:0x53BC,f,p,count)||p!=products[tab]||!f||!read(f+0x24,&state,4))return;
  busy[tab]=state==54;
 }
 struct Ranked{ChoiceEntry entry;int rank;};
 std::vector<Ranked> choices;choices.reserve(snap.typeCount);
 for(int s=0;s<snap.typeCount;++s){
  const auto&t=snap.types[s];const uint32_t type=typePointers[s];if(type<0x10000)continue;
  int tab=-1;
  if(t.kind==7){int category=-1;if(!read(type+0xE08,&category,4))return;tab=category==5?1:0;}
  else if(t.kind==16)tab=2;else if(t.kind==3||t.kind==40)tab=3;else continue;
  const int index=encode(t.kind,t.index);int rank=0;const bool native=nativeRank(obs,tab,t.kind,t.index,rank);
  const bool queued=std::find(books[tab].items.begin(),books[tab].items.end(),index)!=books[tab].items.end();
  bool future=false;
  if(!native&&!queued){
   if(!attempted){forecastReady=loadForecast(catalogue,read);attempted=true;}
   if(!forecastReady)return;
   const auto tech=technology(s);
   future=catalogue.possible(type,t.kind,t.naval!=0,true,tech)&&!catalogue.possible(type,t.kind,t.naval!=0,false,tech);
  }
  if(showReservationChoice(tab,native,queued,future,tab<2&&busy[tab],preference!=0))
   choices.push_back({{index,tab,s,type,native?0u:1u},rank});
 }
 if(!complete)return;
 uint32_t confirmedHouse=0;int confirmedFrame=-1;
 if(!readLiveWorld(0xA83D4C,&confirmedHouse,4)||confirmedHouse!=owner||
    !readLiveWorld(0xA8ED84,&confirmedFrame,4)||confirmedFrame!=obs.frame)return;
 std::stable_sort(choices.begin(),choices.end(),[](const Ranked&a,const Ranked&b){
  return a.entry.tab<b.entry.tab||(a.entry.tab==b.entry.tab&&a.rank<b.rank);
 });
 ChoiceView out{};out.match=epoch;out.house=owner;out.tick=now;out.queueRevision=revision;
 out.showNativeUnits=preference;out.count=int32_t(choices.size());
 for(int n=0;n<out.count;++n)out.items[n]=choices[n].entry;
 if(!++choiceSerial)++choiceSerial;out.revision=choiceSerial;
 if(!out.valid(epoch,owner))return;
 InterlockedIncrement(&sh->reserveChoicesSeq);sh->reserveChoices=out;MemoryBarrier();InterlockedIncrement(&sh->reserveChoicesSeq);
 choicesPublished=true;lastChoiceQueueRevision=revision;lastChoicePreference=preference;
 std::copy_n(products,2,lastChoiceProducts);std::copy_n(identities,2,lastChoiceIdentities);
}
static int edit(const Edit&e,bool native=false){
 if(e.match!=epoch||e.house!=owner||e.tab<0||e.tab>3||e.index<0)return -4;
 auto&b=books[e.tab];
 if(e.operation==1){
  int s=slot(e.index);if(s<0||!typePointers[s]||typeTab(s)!=e.tab||b.stage)return -4;
  if(e.tab<2&&(e.parent!=products[e.tab]||e.parentID!=identities[e.tab]))return -4;
  if(b.source&&products[e.tab]&&b.id!=identities[e.tab])return -4;
  if(!hasCameo(snap.types[s].kind,snap.types[s].index)){
   bool possible=false;if(native||!forecast(s,possible)||!possible)return -9;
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
static void publishBadges(DWORD now){
 if(lastBadgeAt&&DWORD(now-lastBadgeAt)<(lastBadgeRevision==revision?32u:8u))return;
 lastBadgeAt=now;
 BadgeView next{};next.match=epoch;next.house=owner;next.tick=now;next.queueRevision=revision;
 NativeIdentity identity{};
 auto state=sampleNativeView(readLiveWorld,next.native,identity);
 if(state==NativeRead::Unavailable)return;
 if(state==NativeRead::Ready){
  next.visible=1;
  const auto&book=books[next.native.tab];
  for(int n=0;n<next.native.count;++n){const auto&c=next.native.cells[n];uint32_t mask=0;
   for(int j=0;j<int(book.items.size())&&j<32;++j)if(book.items[j]==c.index)mask|=1u<<j;
   if(mask)next.badges[next.count++]={c.x,c.y+c.h-16,c.w,16,mask};
  }
 }
 if(!next.valid(epoch,owner))return;
 InterlockedIncrement(&sh->reserveBadgesSeq);sh->reserveBadges=next;MemoryBarrier();InterlockedIncrement(&sh->reserveBadgesSeq);
 lastBadgeRevision=revision;
}
static void publish(DWORD now,bool observed){
 if(observed){
  QueueView v{};v.match=epoch;v.house=owner;v.tick=now;v.revision=revision;
  std::copy_n(products,4,v.products.begin());std::copy_n(identities,4,v.identities.begin());
  for(int n=0;n<4;++n){const auto&b=books[n];auto&d=v.books[n];d.source=b.source;d.id=b.id;d.token=b.token;d.warned=b.confirmationWarned;d.stage=b.stage;d.count=int32_t(b.items.size());std::copy(b.items.begin(),b.items.end(),d.items.begin());}
  InterlockedIncrement(&sh->reserveQueueSeq);sh->reserveQueue=v;MemoryBarrier();InterlockedIncrement(&sh->reserveQueueSeq);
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
 if(!hidden&&sh->reserveEditRequest!=sh->reserveEditAck){
  uint32_t serial=sh->reserveEditRequest;MemoryBarrier();auto e=sh->reserveEdit;MemoryBarrier();
  if(serial==sh->reserveEditRequest){
   sh->reserveEditResult=DWORD(now-e.tick)<=1500?edit(e):-4;
   MemoryBarrier();sh->reserveEditAck=serial;
  }
 }
 if(!hidden&&sh->reserveInput!=sh->reserveConsumed){
  uint32_t serial=sh->reserveInput;MemoryBarrier();auto c=sh->reserveClick;MemoryBarrier();
  if(serial==sh->reserveInput){
   if(DWORD(now-c.tick)<=1500){Edit e{};e.match=c.match;e.house=c.house;e.tab=c.tab;e.index=c.index;e.operation=c.operation;e.all=c.all;e.parent=c.parent;e.parentID=c.parentID;edit(e,true);}
   MemoryBarrier();sh->reserveConsumed=serial;
  }
 }
 if(frame!=lastFrame){lastFrame=frame;
  const bool forecastDue=!lastForecast||DWORD(now-lastForecast)>=500;if(forecastDue)lastForecast=now;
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
   if(!hasCameo(t.kind,t.index)){
    if(forecastDue&&!b.source){bool possible=false;if(forecast(s,possible)){
     if(possible)b.missing=0;else if(!b.missing)b.missing=now;else if(DWORD(now-b.missing)>=500)clear(tab);
    }}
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
 if(!hidden&&sh->foreground){publishBadges(now);publishChoices(now);}
}
}
static void resetReservationQueue(){reservationruntime::reset();}
static void reservationQueueTick(uint32_t house,int frame,DWORD now,bool hidden=false){reservationruntime::tick(house,frame,now,hidden);}
