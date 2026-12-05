#include "panel_placement.h"
#include "construction_catalog.h"
#include "native_cameos.h"
#include "native_badge_display.h"
#include "construction_buffer.h"
#include "../../unit_monitor/source/icon_cache.h"
#include "../../unit_monitor/source/cameo_reader.h"
// Host owns only an immutable copy of the Runtime FIFO for display.
namespace buildreserve {
struct Choice {int slot=0,index=0,tab=0;uint32_t type=0;bool future=false;};
static uint32_t queueRevision=0;
static construction::Book books[4];static std::vector<Choice> choices;static HWND window;
static uint32_t current[4],currentID[4],lastPID=0,house,refreshed=0,nextToken=0;static int choicesTab=-1;
static uint32_t productionMatch=0,productionHouse=0;
static uint32_t choicesMatch=0,choicesHouse=0;static bool choicesIncomplete=false;
static int nativeSidebarCount[4]={-1,-1,-1,-1};
static int activeTab=-1,selectedTab=-1,lastNativeTab=-1,scroll=0,hoverChoice=-1,hoverQueue=-1;static um::IconCache& icons=um::sharedIconCache();static construction::Layout layout;
static construction::NativeFrame nativeFrame;static uint32_t nativeAt=0;
static construction::NativeDisplay nativeDisplay;
static HFONT panelFont;static int fontHeight=0;static bool geometryReady=false,panelObservationReady=false;
static uint32_t panelObservedAt=0;
static construction::PanelBuffer panelBuffer,panelSpare;
static construction::Layout paintedLayout;static bool paintReady=false;
static void resetPaint();static void requestPaint();static void pumpPaint();static bool panelInputReady();
static bool nativeObservation(construction::NativeObservation&out){
 if(!shared||!commandMatch())return false;
 const long seq=shared->reserveNativeSeq;if(!seq||(seq&1))return false;
 MemoryBarrier();out=shared->reserveNative;MemoryBarrier();
 return seq==shared->reserveNativeSeq&&out.valid(commandMatch(),house);
}
template<class T>static T get(uint32_t at,T fallback={}){T v{};return externalReader.readFresh(at,&v,sizeof v)?v:fallback;}
static int encode(int kind,int index){return kind==7?index:(kind<<16)|index;}
static int absKind(int index){return index<65536?7:index>>16;}
static int typeIndex(int index){return index&65535;}
static uint32_t typeArray(int index){switch(absKind(index)){case 7:return 0xA83C68;case 16:return 0xA8E348;case 40:return 0xA83CE0;case 3:return 0xA8B218;default:return 0;}}
static uint32_t typePointer(int index){uint32_t a=typeArray(index),v=get<uint32_t>(a+4);int count=get<int>(a+16,-1),i=typeIndex(index);return a&&v>=0x10000&&count>0&&count<=4096&&i<count?get<uint32_t>(v+i*4):0;}
static uint32_t factoryOffset(int index,int tab){int kind=absKind(index);return kind==3?0x53AC:kind==16?0x53B0:kind==40?(get<uint8_t>(typePointer(index)+0xCCE)?0x53B8:0x53B4):(tab?0x53CC:0x53BC);}
static void resetUnitBudgets(){}
static uint32_t factory(int tab){return get<uint32_t>(house+(tab?0x53CC:0x53BC));}
static uint32_t product(int tab){uint32_t f=factory(tab);return f>=0x10000&&get<uint32_t>(f+0x6C)==house?get<uint32_t>(f+0x58):0;}
static bool readNativeCameo(int index,int tab,bool&present){
 construction::NativeObservation observed{};if(tab<0||tab>3||!nativeObservation(observed))return false;
 const auto&t=observed.tabs[tab];present=false;
 for(int i=0;i<t.count;++i)if(t.items[i].index==typeIndex(index)&&t.items[i].kind==absKind(index)){present=true;break;}
 return true;
}
static bool nativeCameo(int index,int tab){bool present=false;return readNativeCameo(index,tab,present)&&present;}
static bool observeRuntimeQueue(){
 if(!shared||!commandMatch())return false;
 const long seq=shared->reserveQueueSeq;if(!seq||(seq&1))return false;
 construction::QueueView view{};MemoryBarrier();view=shared->reserveQueue;MemoryBarrier();
 if(seq!=shared->reserveQueueSeq||!view.valid(commandMatch()))return false;
 const bool queueChanged=house!=view.house||queueRevision!=view.revision||books[0].match!=view.match;
 house=view.house;queueRevision=view.revision;
 for(int tab=0;tab<4;++tab){
  if(queueChanged){auto&b=books[tab];const auto&v=view.books[tab];
   b={};b.match=view.match;b.house=view.house;b.source=v.source;b.id=v.id;b.token=v.token;
   b.stage=v.stage;b.confirmationWarned=v.warned!=0;
   b.items.assign(v.items.begin(),v.items.begin()+v.count);
  }
  current[tab]=view.products[tab];currentID[tab]=view.identities[tab];
 }
 return true;
}
static void queueLog(int tab,const wchar_t*reason){const auto&b=books[tab];critical(L"Construction queue: "+std::wstring(reason)+L" tab="+std::to_wstring(tab)+L" match="+std::to_wstring(b.match)+L" parent="+std::to_wstring(b.id)+L" stage="+std::to_wstring(b.stage)+L" head="+std::to_wstring(b.head())+L" count="+std::to_wstring(b.items.size()));}
static bool placed(uint32_t p){return !get<uint8_t>(p+0x81,1)&&get<uint8_t>(p+0x90)&&get<uint8_t>(p+0x74);}
static void hide(){geometryReady=panelObservationReady=false;panelObservedAt=0;nativeFrame={};nativeAt=0;nativeDisplay.clear();resetPaint();if(window)ShowWindow(window,SW_HIDE);}
static void suspendPanelObservation(const wchar_t*reason){
 panelObservationReady=false;
 // An incomplete observation is not a new world. Keep already committed
 // pixels without renewing input authorization or consulting an age limit.
 // Actual identity changes must still discard the old presentation.
 const auto match=commandMatch();
 const bool sameWorld=lastPID==pid&&match&&choicesMatch==match&&choicesHouse==house&&house;
 const bool retain=sameWorld&&geometryReady&&paintReady;
 static DWORD loggedAt=0;
 const DWORD now=GetTickCount();
 if(!loggedAt||DWORD(now-loggedAt)>=1000){
  loggedAt=now;
  critical(L"Construction observation: "+std::wstring(reason)+L" retain="+std::to_wstring(retain)+
   L" match="+std::to_wstring(match)+L" catalogueMatch="+std::to_wstring(choicesMatch)+
   L" tab="+std::to_wstring(activeTab)+L" catalogueTab="+std::to_wstring(choicesTab)+
   L" choicesIncomplete="+std::to_wstring(choicesIncomplete)+L" paintReady="+std::to_wstring(paintReady));
 }
 if(!retain&&geometryReady)hide();
}
static void cancel(int tab){auto&b=books[tab];for(int i=0;i<commandQueue.size;)if((commandQueue.slots[i].command==ProduceReserved||commandQueue.slots[i].command==ProduceDeferred)&&commandQueue.slots[i].token==b.token)commandQueue.discard(i);else ++i;b={};}
static void reset(){for(int tab=0;tab<4;++tab){cancel(tab);current[tab]=currentID[tab]=0;}resetUnitBudgets();choices.clear();choicesTab=-1;choicesIncomplete=false;
 for(auto&count:nativeSidebarCount)count=-1;
 activeTab=selectedTab=lastNativeTab=-1;refreshed=0;queueRevision=0;hide();}
static int typeSlot(int index){for(int i=0;i<snap.typeCount;++i)if(snap.types[i].kind==absKind(index)&&snap.types[i].index==typeIndex(index))return i;return -1;}
// A requested full-technology whitelist also protects a reservation while the
// Runtime is installing/restoring that mode. Only Runtime authorizes production.
static construction::Technology technologyRequested(int index,int knownSlot=-1){
 const int slot=knownSlot>=0?knownSlot:typeSlot(index);
 return {techMode&&slot>=0&&slot<snap.typeCount&&techAllowed(snap.types[slot]),
  extra.techEnhance&&extra.techEnhanceImplementation==1,extra.techEnhanceCompareLevel,typeIndex(index)};
}
static std::wstring nameOf(int index){int slot=typeSlot(index);return slot>=0?std::wstring((const wchar_t*)snap.types[slot].name):L"未知类型";}
// Old delivery receipts can occur during teardown; the Runtime FIFO never
// uses the Host command mailbox for production.
static void result(int,int,uint32_t,uint32_t){}
template<class C>static bool loadForecast(C&catalogue){
 std::vector<int> building;
 for(int tab=0;tab<2;++tab){uint32_t p=product(tab);if(p&&!placed(p)){int i=get<int>(get<uint32_t>(p+0x520)+0xDF8,-1);if(i>=0)building.push_back(i);}}
 if(!catalogue.load(house,building))return false;
 // FIFO prerequisites may cross building/defense tabs; only extend reachable
 // chains. Never count a blocked reservation as its own prerequisite.
 size_t at[2]{};for(int pass=0;pass<2*construction::Capacity;++pass){bool changed=false;
  for(int tab=0;tab<2;++tab){auto&b=books[tab];if(b.match!=commandMatch()||b.house!=house)continue;
   if(at[tab]<b.items.size()&&catalogue.append(b.items[at[tab]],technologyRequested(b.items[at[tab]]))){++at[tab];changed=true;}}
  if(!changed)break;
 }return true;
}
static void collectChoices(){
 if(choicesMatch!=commandMatch()||choicesHouse!=house||choicesTab!=activeTab){choices.clear();choicesTab=-1;}
 choicesIncomplete=true;
 if(activeTab<0||activeTab>3)return;
 externalReader.setWorldDemand(worldframe::Resources);
 external::WorldFrameScope source(externalReader,commandMatch());if(!source)return;
 if(externalReader.worldFrameToken()->key.house!=house)return;
 auto read=[](uint32_t at,void*out,size_t n){return externalReader.readFresh(at,out,n);};
 // Read the sidebar first so a forecast miss can still retire duplicate icons.
 construction::NativeObservation observed{};if(!nativeObservation(observed))return;
 const auto&nativeTab=observed.tabs[activeTab];const int count=nativeTab.count;
 // Index native cameos once; repeated O(typeCount * 75) lookups made each
 // forecast redraw more expensive than the sealed catalogue traversal.
 // Fixed 75-slot array avoids heap work during 32ms incomplete-page retries.
 std::array<uint64_t,75> nativeKeys{};
 auto nativeKey=[](int kind,int index){return (uint64_t(uint32_t(kind))<<32)|uint32_t(index);};
 for(int i=0;i<count;++i)nativeKeys[i]=nativeKey(nativeTab.items[i].kind,nativeTab.items[i].index);
 std::sort(nativeKeys.begin(),nativeKeys.begin()+count);
 auto nativeHere=[&](int kind,int index){
  return std::binary_search(nativeKeys.begin(),nativeKeys.begin()+count,nativeKey(kind,index));
 };
 if(activeTab>=2&&!extra.constructionShowNativeUnits){
  // Never suppress a user's queued reservation, even after its native cameo appears.
  const auto&book=books[activeTab];
  choices.erase(std::remove_if(choices.begin(),choices.end(),[&](const Choice&c){
   return nativeHere(absKind(c.index),typeIndex(c.index))&&
    std::find(book.items.begin(),book.items.end(),c.index)==book.items.end();
  }),choices.end());
 }
 auto previous=std::move(choices);choices.clear();
 construction::Catalogue<decltype(read)> catalogue(read,true);
 bool forecastAttempted=false,previewReady=false;auto&b=books[activeTab];
 const bool busyBuilding=activeTab<2&&product(activeTab)&&get<int>(factory(activeTab)+0x24)==54;
 for(int slot=0;slot<snap.typeCount;++slot){const auto&t=snap.types[slot];
  if((activeTab<2&&t.kind!=7)||(activeTab==2&&t.kind!=16)||(activeTab==3&&t.kind!=3&&t.kind!=40))continue;
  int index=encode(t.kind,t.index);uint32_t type=typePointer(index);if(type<0x10000)continue;
  int tab=t.kind==7?(get<int>(type+0xE08,-1)==5?1:0):t.kind==16?2:(t.kind==40||t.kind==3)?3:-1;
  if(tab!=activeTab)continue;
  const bool native=nativeHere(t.kind,t.index);
  const bool queued=std::find(b.items.begin(),b.items.end(),index)!=b.items.end();
  bool future=false;
  if(!native&&!queued){
   if(!forecastAttempted){previewReady=loadForecast(catalogue);forecastAttempted=true;}
   const auto tech=technologyRequested(index,slot);
   future=previewReady&&catalogue.possible(type,t.kind,t.naval!=0,true,tech)&&
    !catalogue.possible(type,t.kind,t.naval!=0,false,tech);
  }
  if(construction::showReservationChoice(tab,native,queued,future,busyBuilding,extra.constructionShowNativeUnits))
   choices.push_back({slot,index,tab,type,!native});
 }
 if(!source.complete()||(forecastAttempted&&!previewReady)){choices=std::move(previous);return;}
 // Preserve the engine's Cameo order, not the type catalogue order. Future
 // choices have no native rank yet; keep their stable catalogue order after
 // the known native entries. Never reorder the actual reservation FIFO.
 auto nativeRank=[&](const Choice&c){
  for(int i=0;i<count;++i)
   if(nativeTab.items[i].index==typeIndex(c.index)&&nativeTab.items[i].kind==absKind(c.index))return i;
  return count;
 };
 std::stable_sort(choices.begin(),choices.end(),[&](const Choice&a,const Choice&b){return nativeRank(a)<nativeRank(b);});
 choicesTab=activeTab;choicesMatch=commandMatch();choicesHouse=house;choicesIncomplete=false;
}
static void resizePanel(){
 if(!window||!geometryReady||!paintReady)return;POINT origin{};RECT previous{};
 if(!ClientToScreen(game,&origin))return;
 const int x=origin.x+paintedLayout.left(),y=origin.y+paintedLayout.top(),w=paintedLayout.width(),h=paintedLayout.height();
 const bool visible=IsWindowVisible(window)!=0;
 if(visible&&GetWindowRect(window,&previous)&&previous.left==x&&previous.top==y&&previous.right-previous.left==w&&previous.bottom-previous.top==h)return;
 // Do not repeatedly raise a stationary panel above sibling overlays. On a
 // resize discard copied client pixels; the back buffer supplies a full frame.
 overlaystack::place(window,overlaystack::Layer::Construction,x,y,w,h,SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_NOCOPYBITS|(visible?SWP_NOZORDER:SWP_SHOWWINDOW));
}
static assist::panelplacement::Rect occupiedRect(){
 if(!window||!geometryReady||!paintReady||!IsWindowVisible(window))return {};
 return {paintedLayout.left(),paintedLayout.top(),paintedLayout.width(),paintedLayout.height()};
}
static bool usable();
static bool displayReady(){return extra.constructionQueue&&enabled&&foregroundGame()&&constructionDisplayVisible();}
static void refreshChoices(){
 collectChoices();layout.content(activeTab>=0&&activeTab<4?int(books[activeTab].items.size()):0,int(choices.size()));
 int maximum=std::max(0,(int(choices.size())+1)/2-layout.rows)*2;scroll=std::clamp(scroll,0,maximum);
}
static bool usable(){return extra.constructionQueue&&enabled&&foregroundGame()&&snap.renderStatus==1&&!snap.chat&&commandFresh(GetTickCount())&&constructionDisplayFresh();}
static bool sendEdit(construction::Edit edit){
 if(!usable()||!shared||shared->reserveEditRequest!=shared->reserveEditAck)return false;
 edit.match=commandMatch();edit.house=house;edit.tick=GetTickCount();edit.revision=queueRevision;
 shared->reserveEdit=edit;MemoryBarrier();InterlockedIncrement((volatile LONG*)&shared->reserveEditRequest);wakeGame();return true;
}
static void reserveChoice(Choice c,bool=false,bool=false){
 if(!usable()||activeTab<0||activeTab>3||c.tab!=activeTab)return;
 construction::Edit e{};e.operation=1;e.tab=c.tab;e.index=c.index;e.parent=current[c.tab];e.parentID=currentID[c.tab];
 if(!sendEdit(e))notify(L"预定请求尚未确认，请稍后重试。");
}
static void reserve(int item){if(item>=0&&item<int(choices.size()))reserveChoice(choices[item]);}
static bool readNative(){nativeAt=GetTickCount();return construction::readNative([](uint32_t at,void*out,size_t n){return externalReader.readFresh(at,out,n);},nativeFrame);}
// The Runtime resolves the row against the exact published queue revision.
static void removeItem(int tab,int item,bool all=false){
 if(!usable()||tab<0||tab>3||item<0||item>=int(books[tab].items.size()))return;
 construction::Edit e{};e.operation=2;e.tab=tab;e.row=item;e.index=books[tab].items[item];e.all=all;
 if(!sendEdit(e))notify(L"预定请求尚未确认，请稍后重试。");
}
static void removeVisibleRow(int tab,int row,bool all=false){
 if(tab<0||tab>=4||row<0||row>=construction::VisibleCapacity)return;
 const auto&b=books[tab];const int index=b.visibleStart()+row;
 if(index>=int(b.items.size()))return;
 removeItem(tab,index,all);
}
static bool nativePointer(const gameinput::PointerPress&e){
 if(!usable()||e.match!=commandMatch()||uint32_t(GetTickCount()-e.tick)>100)return false;
 RECT client{};if(!GetClientRect(game,&client)||client.right!=e.width||client.bottom!=e.height||e.width<1||e.height<1||!readNative())return false;
 int x=int(int64_t(e.point.x)*nativeFrame.width/e.width),y=int(int64_t(e.point.y)*nativeFrame.height/e.height);
 // Native reservation and cancellation are captured only by Runtime. Polling
 // merely excludes the sidebar from enhanced ground orders, never duplicates.
 return nativeFrame.hit(x,y)>=0;
}
// Native clicks are consumed in the game process, not round-tripped.
static int nativeBadgeTab(){return nativeDisplay.tab();}
static std::vector<construction::NativeBadge> nativeBadges(){
 std::vector<construction::NativeBadge> out;
 // The passive badge layer has no content without building reservations.
 // Never probe native sidebar geometry just to produce an empty draw list.
 if((books[0].items.empty()&&books[1].items.empty())||!displayReady()){nativeDisplay.clear();return out;}
 construction::NativeObservation observation{};
 if(!nativeObservation(observation)){nativeDisplay.clear();return out;}
 if(observation.tab<0||observation.tab>1||books[observation.tab].items.empty()){nativeDisplay.clear();return out;}
 auto frame=nativeDisplay.sample([](uint32_t at,void*out,size_t n){return externalReader.readFresh(at,out,n);},
  {pid,commandMatch(),house,snap.width,snap.height},GetTickCount());
 if(!frame)return out;int tab=frame->tab;if(tab<0||tab>1)return out;auto&b=books[tab];if(b.match!=commandMatch()||b.house!=house)return out;
 for(const auto&c:frame->cells){uint32_t mask=0;for(int i=0;i<int(b.items.size())&&i<32;++i)if(b.items[i]==c.index)mask|=1u<<i;
  if(mask)out.push_back({c.x,c.y+c.h-16,c.w,16,mask});}
 return out;
}
static external::ReadSession paintReader;static external::cameraassets::Context<external::ReadSession> paintAssets(paintReader);
static bool loadPanelAsset(const char*n,std::vector<uint8_t>&b){return paintAssets.cameo(n,b);}
struct PaintRequest {uint32_t pid,match,tick,house;int activeTab,scroll,hoverChoice,hoverQueue,width,height;construction::Layout layout;construction::Book book;std::vector<Choice> choices;std::map<int,assist::Type> types;std::map<int,uint32_t> pointers;LOGFONTW font{};std::vector<uint8_t> visual,input;};
struct Painted {PaintRequest request;std::vector<uint32_t> pixels;bool incomplete=false;};
struct PanelPainter {
 const PaintRequest&request;construction::Layout layout;external::ReadSession&externalReader;external::cameraassets::Context<external::ReadSession>&assets;bool&incomplete;
RECT rect(int x,int y,int r,int bottom){return {layout.x(x),layout.pointY(y),layout.x(r),layout.pointY(bottom)};}
void paintIcon(HDC dc,int index,int x,int y,bool gray){
 auto found=request.types.find(index);if(found==request.types.end())return;const auto&t=found->second;
 const auto choice=std::find_if(request.choices.begin(),request.choices.end(),[&](const Choice&c){return c.index==index;});
 const bool forecast=choice==request.choices.end()||choice->future;
 um::Type type{};
 type.category=t.kind==16?0:t.kind==40?1:t.kind==3?2:3;
 type.ptr=request.pointers.at(index);
 memcpy(type.id,t.id,sizeof type.id);type.id[sizeof type.id-1]=0;
 auto read=[&](uint32_t at,void*out,size_t size){return externalReader.readLive(at,out,size);};
 if(type.ptr>=0x10000&&!read(type.ptr+1750,type.cameo,24))type.cameo[0]=0;
 static thread_local um::Snapshot palette{};
 static thread_local uint8_t buffer[32+256*1024];
 palette.paletteReady=0;
 const bool ready=um::readCameoWithMetadata(read,[&](um::Type& candidate){assets.resolveCameo(candidate,forecast);},
  icons,type,palette,buffer,sizeof buffer,loadPanelAsset);
 RECT icon=rect(x,y,x+60,y+48);
 if(ready){uint32_t pixels[60*48];for(int i=0;i<60*48;++i){uint32_t color=palette.palette[type.icon[i]];if(gray){unsigned value=(((color>>16)&255)*3+((color>>8)&255)*6+(color&255))/10;color=(value<<16)|(value<<8)|value;}pixels[i]=color&0xFFFFFF;}
  BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=60;info.bmiHeader.biHeight=-48;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
  SetStretchBltMode(dc,COLORONCOLOR);StretchDIBits(dc,icon.left,icon.top,icon.right-icon.left,icon.bottom-icon.top,0,0,60,48,pixels,&info,DIB_RGB_COLORS,SRCCOPY);
 }else{incomplete=true;HBRUSH empty=CreateSolidBrush(gray?RGB(35,42,50):RGB(40,61,79));FillRect(dc,&icon,empty);DeleteObject(empty);SetTextColor(dc,RGB(226,231,200));DrawTextW(dc,(const wchar_t*)t.name,-1,&icon,DT_CENTER|DT_VCENTER|DT_WORDBREAK);}
}
void panelBox(HDC dc,RECT r,COLORREF fill,COLORREF edge,int radius=4){
 HBRUSH brush=CreateSolidBrush(fill);HPEN pen=CreatePen(PS_SOLID,std::max(1,layout.x(1)),edge);
 auto oldBrush=SelectObject(dc,brush),oldPen=SelectObject(dc,pen);
 RoundRect(dc,r.left,r.top,r.right,r.bottom,layout.x(radius),layout.y(radius));
 SelectObject(dc,oldPen);SelectObject(dc,oldBrush);DeleteObject(pen);DeleteObject(brush);
}
};
static asyncwork::Latest<PaintRequest,Painted> paintWorker([](const PaintRequest&request)->std::shared_ptr<const Painted>{
 if(!paintReader.open(request.pid))return {};paintReader.begin();paintAssets.identity(request.pid,request.match);
 // This worker paints only immutable Host-selected choices, names and icon
 // assets. It never authorizes production. A missing WorldFrame must not
 // block painting newly available technology or a changed reservation FIFO.
 uint32_t observedHouse=0;
 if(!paintReader.readLive(0xA83D4C,&observedHouse,4)||observedHouse!=request.house)return {};
 int width=request.width,height=request.height;if(width<1||height<1||uint64_t(width)*height>4*1024*1024)return {};
 auto out=std::make_shared<Painted>();out->request=request;out->pixels.resize(size_t(width)*height);
 BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
 void*bits=nullptr;HDC dc=CreateCompatibleDC(nullptr);HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);if(!dc||!bitmap){if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);return {};}
 auto old=SelectObject(dc,bitmap);if(!old||old==HGDI_ERROR){DeleteObject(bitmap);DeleteDC(dc);return {};}
 HFONT font=CreateFontIndirectW(&request.font);if(!font){SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);return {};}RECT client{0,0,width,height};auto layout=request.layout;const auto&choices=request.choices;int activeTab=request.activeTab,scroll=request.scroll,hoverChoice=request.hoverChoice,hoverQueue=request.hoverQueue;
 PanelPainter painter{request,layout,paintReader,paintAssets,out->incomplete};
  HBRUSH background=CreateSolidBrush(RGB(35,39,34));FillRect(dc,&client,background);DeleteObject(background);
  painter.panelBox(dc,client,RGB(35,39,34),RGB(128,135,107),8);
  auto previous=SelectObject(dc,font);if(!previous||previous==HGDI_ERROR){SelectObject(dc,old);DeleteObject(font);DeleteObject(bitmap);DeleteDC(dc);return {};}SetBkMode(dc,TRANSPARENT);
  const wchar_t* tabs[]={L"建筑",L"防御",L"步兵",L"载具"};
  for(int tab=0;tab<4;++tab){
   RECT r=painter.rect(tab*36+2,2,(tab+1)*36-2,21);
   if(tab==activeTab)painter.panelBox(dc,r,RGB(65,72,53),RGB(166,177,131));
   SetTextColor(dc,tab==activeTab?RGB(232,236,205):RGB(155,163,135));DrawTextW(dc,tabs[tab],-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
  }
  const auto&b=request.book;
  // Keep the visible stack at five rows, even when the unit FIFO holds 30.
  // The latest reservations remain visible and its last row can be canceled.
  for(int row=0,start=b.visibleStart();row<int(b.items.size())-start;++row){int i=start+row,y=construction::StackTop+row*construction::StackStep;
   painter.panelBox(dc,painter.rect(5,y,139,y+48),row==hoverQueue?RGB(62,69,53):RGB(42,47,38),row==hoverQueue?RGB(181,193,137):RGB(107,116,87));
   painter.paintIcon(dc,b.items[i],42,y,false);RECT number=painter.rect(10,y+3,34,y+22);SetTextColor(dc,RGB(207,216,159));
   std::wstring label=std::to_wstring(i+1);DrawTextW(dc,label.c_str(),-1,&number,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
   if(i==0&&b.stage)for(int dot=0;dot<3;++dot){RECT r=painter.rect(112+dot*5,y+10,115+dot*5,y+13);HBRUSH h=CreateSolidBrush(RGB(229,186,100));FillRect(dc,&r,h);DeleteObject(h);}
  }
  if(b.items.empty()){
   painter.panelBox(dc,painter.rect(5,26,139,54),RGB(29,34,28),RGB(91,102,76));
   HPEN plus=CreatePen(PS_SOLID,std::max(1,layout.x(1)),RGB(141,152,113));auto old=SelectObject(dc,plus);
   MoveToEx(dc,layout.x(67),layout.pointY(40),nullptr);LineTo(dc,layout.x(77),layout.pointY(40));
   MoveToEx(dc,layout.x(72),layout.pointY(35),nullptr);LineTo(dc,layout.x(72),layout.pointY(45));SelectObject(dc,old);DeleteObject(plus);
  }
  if(!b.items.empty()){
   int row=std::min(int(b.items.size()),construction::VisibleCapacity)-1,y=construction::StackTop+row*construction::StackStep;
   RECT counter=painter.rect(104,y+28,138,y+46);SetTextColor(dc,b.stage?RGB(229,186,100):RGB(207,216,159));
   std::wstring label=std::to_wstring(b.items.size())+L"/"+std::to_wstring(activeTab>=2?construction::UnitReservationCapacity:construction::Capacity);DrawTextW(dc,label.c_str(),-1,&counter,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
  }else for(int i=0;i<construction::VisibleCapacity;++i){RECT dot=painter.rect(55+i*7,layout.stackBottom()+3,59+i*7,layout.stackBottom()+5);HBRUSH h=CreateSolidBrush(i<int(b.items.size())?RGB(105,196,197):RGB(47,65,82));FillRect(dc,&dot,h);DeleteObject(h);}
  for(int n=scroll;n<int(choices.size())&&n<scroll+layout.rows*2;++n){const auto&c=choices[n];auto found=request.types.find(c.index);if(found==request.types.end())continue;
   const auto&t=found->second;int x=(n-scroll)%2*72+6,y=(n-scroll)/2*66+layout.headerHeight();
   painter.panelBox(dc,painter.rect(x-3,y-1,x+63,y+65),n==hoverChoice?RGB(63,71,51):RGB(38,44,34),n==hoverChoice?RGB(179,193,130):RGB(91,102,76));
   painter.paintIcon(dc,c.index,x,y,c.future);
   RECT name=painter.rect(x-3,y+48,x+63,y+64);SetTextColor(dc,c.future?RGB(143,150,123):RGB(226,231,200));DrawTextW(dc,(const wchar_t*)t.name,-1,&name,DT_CENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
   std::wstring numbers;int occurrences=0;for(int i=0;i<int(b.items.size());++i)if(b.items[i]==c.index){++occurrences;if(activeTab<2){if(!numbers.empty())numbers+=L" ";numbers+=std::to_wstring(i+1);}}
   if((activeTab>=2||occurrences>construction::VisibleCapacity)&&occurrences)numbers=L"×"+std::to_wstring(occurrences);
   if(!numbers.empty()){RECT badge=painter.rect(x,y+30,x+60,y+48);HBRUSH tag=CreateSolidBrush(RGB(77,88,55));FillRect(dc,&badge,tag);DeleteObject(tag);SetTextColor(dc,RGB(228,238,185));DrawTextW(dc,numbers.c_str(),-1,&badge,DT_CENTER|DT_VCENTER|DT_SINGLELINE);}
  }SelectObject(dc,previous);const bool ready=GdiFlush()!=FALSE;
 if(ready)memcpy(out->pixels.data(),bits,out->pixels.size()*4);SelectObject(dc,old);DeleteObject(font);DeleteObject(bitmap);DeleteDC(dc);
 uint32_t finishedHouse=0;
 return ready&&paintReader.readLive(0xA83D4C,&finishedHouse,4)&&finishedHouse==request.house?
  out:std::shared_ptr<const Painted>{};
});
// A complete frame and its matching geometry are promoted together. Pending
// worker results never clear the visible HWND, and no active hit test can use
// a newer tab/scroll/queue than the pixels actually shown.
static std::shared_ptr<const Painted> paintedFrame;
static std::shared_ptr<const PaintRequest> requestedPaint;
static uint32_t requestedAt=0,paintRetryAt=0;
static bool samePaintWorld(const PaintRequest&r){return r.pid==pid&&r.match==commandMatch()&&r.house==house;}
static void resetPaint(){
 if(paintedFrame||requestedPaint)paintWorker.invalidate();
 paintedFrame.reset();requestedPaint.reset();requestedAt=paintRetryAt=0;paintReady=false;panelBuffer.clear();panelSpare.clear();
}
static PaintRequest capturePaint(){
 PaintRequest request{pid,commandMatch(),GetTickCount(),house,activeTab,scroll,hoverChoice,hoverQueue,layout.width(),layout.height(),layout,books[activeTab],choices,{},{},{},{},{}};
 GetObjectW(panelFont?panelFont:font,sizeof request.font,&request.font);
 auto add=[&](int index){int slot=typeSlot(index);if(slot>=0){
  const auto choice=std::find_if(choices.begin(),choices.end(),[&](const Choice&c){return c.index==index;});
  request.types[index]=snap.types[slot];request.pointers[index]=choice!=choices.end()?choice->type:0;
 }};
 for(int i=request.book.visibleStart();i<int(request.book.items.size());++i)add(request.book.items[i]);
 for(int n=scroll;n<int(choices.size())&&n<scroll+layout.rows*2;++n)add(choices[n].index);
 auto bytes=[&](const void*at,size_t n){const auto*b=static_cast<const uint8_t*>(at);request.input.insert(request.input.end(),b,b+n);};
 auto value=[&](const auto&v){bytes(&v,sizeof v);};
 for(int n:{request.activeTab,request.scroll,request.width,request.height,layout.gameWidth,layout.gameHeight,layout.clientWidth,layout.clientHeight,layout.scalePercent,layout.rows,layout.queueCount,layout.choiceCount})value(n);
 value(layout.zoom);value(request.book.stage);value(request.book.items.size());for(int n:request.book.items)value(n);
 value(request.choices.size());for(const auto&c:request.choices){value(c.slot);value(c.index);value(c.tab);value(c.type);value(c.future);}
 for(const auto&item:request.types){value(item.first);const auto&t=item.second;bytes(t.id,sizeof t.id);bytes(t.name,sizeof t.name);value(t.kind);value(t.index);value(t.naval);value(request.pointers.at(item.first));}
 request.visual=request.input;auto visual=[&](const void*at,size_t n){const auto*b=static_cast<const uint8_t*>(at);request.visual.insert(request.visual.end(),b,b+n);};
 visual(&request.font,sizeof request.font);visual(&request.hoverChoice,sizeof request.hoverChoice);visual(&request.hoverQueue,sizeof request.hoverQueue);
 return request;
}
static void requestPaint(){
 if(!geometryReady||!window||activeTab<0||activeTab>3||!constructionDisplayFresh())return;
 if((paintedFrame&&!samePaintWorld(paintedFrame->request))||(requestedPaint&&!samePaintWorld(*requestedPaint))){resetPaint();ShowWindow(window,SW_HIDE);}
 if(choicesTab!=activeTab||choicesMatch!=commandMatch()||choicesHouse!=house)return;
 // Read-only panel composition can proceed from the already verified Host
 // choices even while an unrelated command snapshot is being rebuilt.
 // Verify the live house on both sides; the UI publication also checks match.
 uint32_t owner=0,ownerAfter=0;
 if(!externalReader.readLive(0xA83D4C,&owner,4)||owner!=house)return;
 auto request=std::make_shared<PaintRequest>(capturePaint());
 if(!externalReader.readLive(0xA83D4C,&ownerAfter,4)||ownerAfter!=owner||
    request->pid!=pid||request->match!=commandMatch()||request->house!=house)return;
 if(requestedPaint&&samePaintWorld(*requestedPaint)&&requestedPaint->visual==request->visual){
  // Failed/missing icons retry without making the ordinary stable panel a
  // permanent 10Hz raster job. A failed worker gets the same bounded retry.
  const bool complete=paintedFrame&&paintedFrame->request.visual==request->visual&&!paintedFrame->incomplete;
  if(complete||uint32_t(request->tick-requestedAt)<1000)return;
 }
 requestedAt=request->tick;requestedPaint=request;paintWorker.submit(*request);
}
static bool panelInputReady(){
 RECT client{};return panelObservationReady&&constructionDisplayFresh()&&paintReady&&paintedFrame&&requestedPaint&&choicesTab==activeTab&&
  paintedFrame->request.activeTab==activeTab&&requestedPaint->activeTab==activeTab&&samePaintWorld(paintedFrame->request)&&
  paintedFrame->request.input==requestedPaint->input&&GetClientRect(window,&client)&&
  client.right-client.left==paintedFrame->request.width&&client.bottom-client.top==paintedFrame->request.height;
}
static void pumpPaint(){
 if(!geometryReady||!window||!requestedPaint||!constructionDisplayFresh())return;
 if(paintRetryAt&&int32_t(GetTickCount()-paintRetryAt)>=0){paintRetryAt=0;InvalidateRect(window,nullptr,FALSE);}
 auto completed=paintWorker.get();
 if(!completed||completed==paintedFrame||completed->request.activeTab!=activeTab||!samePaintWorld(completed->request)||completed->request.input!=requestedPaint->input||
    completed->request.width<1||completed->request.height<1||completed->pixels.size()!=size_t(completed->request.width)*completed->request.height)return;
 HDC target=GetDC(window);if(!target)return;
 HDC next=panelSpare.acquire(target,completed->request.width,completed->request.height);
 BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=completed->request.width;info.bmiHeader.biHeight=-completed->request.height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
 const bool uploaded=next&&SetDIBitsToDevice(next,0,0,completed->request.width,completed->request.height,0,0,0,completed->request.height,completed->pixels.data(),&info,DIB_RGB_COLORS)==UINT(completed->request.height)&&GdiFlush();
 ReleaseDC(window,target);if(!uploaded)return;
 panelBuffer.swap(panelSpare);paintedFrame=std::move(completed);paintedLayout=paintedFrame->request.layout;paintReady=true;
 resizePanel();InvalidateRect(window,nullptr,FALSE);
}
static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
 if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;if(msg==WM_ERASEBKGND)return 1;
 if(msg==WM_MOUSEMOVE&&geometryReady&&panelInputReady()){
  int x=short(LOWORD(lp)),y=short(HIWORD(lp));int choice=layout.choiceAt(x,y,scroll,int(choices.size()));
  int queue=activeTab>=0&&activeTab<4?layout.queueAt(x,y,int(books[activeTab].items.size())):-1;
  if(choice!=hoverChoice||queue!=hoverQueue){hoverChoice=choice;hoverQueue=queue;requestPaint();}
  TRACKMOUSEEVENT track{sizeof track,TME_LEAVE,w,0};TrackMouseEvent(&track);return 0;
 }
 if(msg==WM_MOUSELEAVE){hoverChoice=hoverQueue=-1;requestPaint();return 0;}
 if(msg==WM_MOUSEWHEEL){if(!geometryReady||!panelInputReady())return 0;int delta=short(HIWORD(wp)),maximum=std::max(0,(int(choices.size())+1)/2-layout.rows)*2;scroll=std::clamp(scroll+(delta<0?2:-2),0,maximum);requestPaint();return 0;}
 if(msg==WM_LBUTTONUP||msg==WM_RBUTTONUP){if(!geometryReady||!panelObservationReady||!usable())return 0;int x=short(LOWORD(lp)),y=short(HIWORD(lp));
  if(msg==WM_LBUTTONUP&&paintReady&&paintedFrame&&samePaintWorld(paintedFrame->request)&&
     y>=0&&y<paintedLayout.pointY(24)&&x>=0&&x<paintedLayout.width()){
   selectedTab=std::min(3,int(int64_t(x)*4/paintedLayout.width()));activeTab=selectedTab;scroll=0;hoverChoice=hoverQueue=-1;
   refreshed=0;publishReservationPolicy({});return 0;
  }
  // A left click addresses the immutable pixels the player actually sees,
  // not an unpublished layout. Queue count changes may be waiting for paint;
  // do not lose a repeated click solely because requestedPaint is newer.
  // reserveChoice revalidates the type and live parent before changing FIFO.
  if(msg==WM_LBUTTONUP){
   RECT client{};
   if(!paintReady||!paintedFrame||!samePaintWorld(paintedFrame->request)||
      paintedFrame->request.activeTab!=activeTab||!GetClientRect(window,&client)||
      client.right-client.left!=paintedFrame->request.width||
      client.bottom-client.top!=paintedFrame->request.height)return 0;
   const auto&shown=paintedFrame->request;
   const int n=paintedLayout.choiceAt(x,y,shown.scroll,int(shown.choices.size()));
   if(n>=0&&n<int(shown.choices.size()))reserveChoice(shown.choices[n]);
   return 0;
  }
  if(!panelInputReady())return 0;
  if(msg==WM_RBUTTONUP){if(activeTab<0||activeTab>3)return 0;bool all=(wp&MK_SHIFT)!=0;int slot=paintedLayout.queueAt(x,y,int(paintedFrame->request.book.items.size()));if(slot>=0){const auto&shown=paintedFrame->request.book;const auto&live=books[activeTab];if(shown.items==live.items&&shown.stage==live.stage&&shown.token==live.token)removeVisibleRow(activeTab,slot,all);}else{int n=layout.choiceAt(x,y,scroll,int(choices.size()));if(n>=0){auto&items=books[activeTab].items;for(int i=int(items.size())-1;i>=0;--i)if(items[i]==choices[n].index){removeItem(activeTab,i,all);break;}}}}
  return 0;
 }
 if(msg==WM_PAINT){PAINTSTRUCT ps{};HDC target=BeginPaint(w,&ps);
  if(geometryReady&&paintReady&&!panelBuffer.present(target))paintRetryAt=GetTickCount()+250;
  EndPaint(w,&ps);return 0;
 }
 return DefWindowProcW(w,msg,wp,lp);
}
static void service(){
 if(extra.constructionQueue&&geometryReady&&!constructionDisplayFresh())suspendPanelObservation(L"display-not-ready");
 pumpPaint();
 // Observe every service tick, before the slower catalogue refresh. Native
 // unavailable tabs may ignore the key, but the reservation tab still follows.
 static bool previous[4]{};uint8_t keys[256]{};nativekeyhost::down(keys);int requested=-1;
 const auto&bindings=nativekeyhost::current();
 for(int tab=0;tab<4;++tab){bool down=bindings.held(nativekeys::Command(tab),keys);if(extra.constructionQueue&&usable()&&down&&!previous[tab])requested=tab;previous[tab]=down;}
 construction::NativeObservation observed{};
 const bool nativeReady=displayReady()&&nativeObservation(observed);
 const int nativeTab=nativeReady?observed.tab:-1;
 if(nativeTab>=0&&nativeTab<4&&nativeTab!=lastNativeTab){lastNativeTab=nativeTab;selectedTab=-1;refreshed=0;}
 if(requested>=0){selectedTab=requested;activeTab=requested;scroll=0;refreshed=0;}
 const int watchTab=selectedTab>=0?selectedTab:nativeTab;
 if(nativeReady&&geometryReady&&watchTab>=0&&watchTab<4){
  const int count=observed.tabs[watchTab].count;
  if(count>=0&&count<=75&&nativeSidebarCount[watchTab]!=count){nativeSidebarCount[watchTab]=count;refreshed=0;}
 }
 const uint32_t now=GetTickCount();
 if(!extra.constructionQueue){reset();return;}
 if(lastPID!=pid){reset();lastPID=pid;wchar_t image[32768]{};DWORD length=32768;if(externalReader.imagePath(image,&length))icons.open(image,std::filesystem::path(root)/L"cache"/L"icons");}
 const auto oldRevision=queueRevision;const bool buildingsReady=observeRuntimeQueue();
 if(!buildingsReady){suspendPanelObservation(L"runtime-queue-unavailable");return;}
 if(oldRevision!=queueRevision)refreshed=0;
 static uint32_t editAck=0;static const void*editMapping=nullptr;
 if(editMapping!=shared){editMapping=shared;editAck=shared->reserveEditAck;}
 if(editAck!=shared->reserveEditAck){editAck=shared->reserveEditAck;if(shared->reserveEditResult>0)requestReservationSound();else notify(L"预定请求已拒绝，队列未改变。");refreshed=0;}
 if(!displayReady()){hide();return;}
 if(!constructionDisplayFresh()||snap.renderStatus!=1){suspendPanelObservation(L"display-or-render-not-ready");return;}
 if(refreshed&&uint32_t(now-refreshed)<(choicesIncomplete?32u:100u))return;refreshed=now;
 // A hidden overlay closes only the Host presentation; Runtime owns the FIFO.
 if(!overlayvisibility::visible()){hide();return;}
 const int observedTab=selectedTab>=0?selectedTab:nativeTab;
 if(observedTab<0||observedTab>3){suspendPanelObservation(L"tab-unavailable");return;}
 activeTab=observedTab;
 bool context=current[0]||current[1];for(const auto&b:books)context=context||!b.items.empty();
 if(!context&&activeTab>=2){construction::NativeObservation latest{};if(!nativeObservation(latest)){suspendPanelObservation(L"sidebar-count-unavailable");return;}context=latest.tabs[activeTab].count>0;}
 if(!context){if(!buildingsReady){suspendPanelObservation(L"factory-observation-unavailable");return;}hide();return;}

 RECT client{};POINT origin{};const int width=snap.width,height=snap.height;
 if(!GetClientRect(game,&client)||!ClientToScreen(game,&origin)||!layout.set(width,height,int(client.right-client.left),int(client.bottom-client.top),constructionScalePercent)){suspendPanelObservation(L"geometry-unavailable");return;}
 refreshChoices(); // Keep the panel while the last reserved product is still in production.
 static int oldW=0,oldH=0,oldCW=0,oldCH=0,oldScale=0;
 if(width!=oldW||height!=oldH||layout.clientWidth!=oldCW||layout.clientHeight!=oldCH||oldScale!=constructionScalePercent){oldW=width;oldH=height;oldCW=layout.clientWidth;oldCH=layout.clientHeight;oldScale=constructionScalePercent;
  critical(L"Construction geometry: game="+std::to_wstring(width)+L"x"+std::to_wstring(height)+L" client="+std::to_wstring(oldCW)+L"x"+std::to_wstring(oldCH)+L" panel="+std::to_wstring(layout.width())+L"x"+std::to_wstring(layout.height())+L" scale="+std::to_wstring(oldScale));
 }
 int desired=std::max(8,layout.y(13));if(!panelFont||fontHeight!=desired){HFONT next=CreateFontW(-desired,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");if(next){if(panelFont)DeleteObject(panelFont);panelFont=next;fontHeight=desired;}}
 if(!window){WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.lpfnWndProc=proc;cls.lpszClassName=L"RA2ConstructionReserve110";cls.hCursor=LoadCursorW(nullptr,IDC_HAND);RegisterClassW(&cls);window=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TOPMOST|WS_EX_LAYERED,cls.lpszClassName,L"建筑预定",WS_POPUP,0,0,layout.width(),layout.height(),nullptr,nullptr,cls.hInstance,nullptr);if(window)SetLayeredWindowAttributes(window,0,construction::PanelOpacity,LWA_ALPHA);}
 if(window){
  // A valid geometry does not prove that the new choice catalogue exists.
  // Keep the previous painted buffer, but do not authorize clicks on it.
  if(choicesIncomplete||choicesTab!=activeTab||choicesMatch!=commandMatch()||choicesHouse!=house){suspendPanelObservation(L"catalogue-incomplete");return;}
  geometryReady=panelObservationReady=true;panelObservedAt=now;requestPaint();pumpPaint();resizePanel();
 }
}
static void destroy(){paintWorker.shutdown();if(window)DestroyWindow(window);window=nullptr;panelBuffer.clear();panelSpare.clear();if(panelFont)DeleteObject(panelFont);panelFont=nullptr;fontHeight=0;reset();}
}

