#include "panel_placement.h"
#include "construction_queue_wire.h"
#include "native_cameos.h"

#include "construction_buffer.h"
#include "../../unit_monitor/source/icon_cache.h"
#include "../../unit_monitor/source/cameo_reader.h"
#include "../../unit_monitor/source/layered_cameo_cache.h"
// Host owns only an immutable copy of the Runtime FIFO for display.
namespace buildreserve {
struct Choice {int slot=0,index=0,tab=0;uint32_t type=0;bool future=false;};
static uint32_t queueRevision=0,choiceRevision=0;
static construction::Book books[4];static std::vector<Choice> choices;static HWND window;
static uint32_t current[4],currentID[4],lastPID=0,house,refreshed=0;static int choicesTab=-1;
static uint32_t choicesMatch=0,choicesHouse=0;static bool choicesIncomplete=false;
static int nativeSidebarCount[4]={-1,-1,-1,-1};
static int activeTab=-1,selectedTab=-1,lastNativeTab=-1,scroll=0,hoverChoice=-1,hoverQueue=-1;static um::IconCache& icons=um::sharedIconCache();static construction::Layout layout;
static int badgeTab=-1;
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
static int absKind(int index){return index<65536?7:index>>16;}
static int typeIndex(int index){return index&65535;}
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
static void hide(){geometryReady=panelObservationReady=false;panelObservedAt=0;badgeTab=-1;resetPaint();if(window&&IsWindowVisible(window))ShowWindow(window,SW_HIDE);}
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
static void reset(){for(int tab=0;tab<4;++tab){books[tab]={};current[tab]=currentID[tab]=0;}choices.clear();choicesTab=-1;choicesIncomplete=false;choiceRevision=0;
 for(auto&count:nativeSidebarCount)count=-1;
 activeTab=selectedTab=lastNativeTab=-1;refreshed=0;queueRevision=0;hide();}
static int typeSlot(int index){for(int i=0;i<snap.typeCount;++i)if(snap.types[i].kind==absKind(index)&&snap.types[i].index==typeIndex(index))return i;return -1;}
static std::wstring nameOf(int index){int slot=typeSlot(index);return slot>=0?std::wstring((const wchar_t*)snap.types[slot].name):L"未知类型";}
// Old delivery receipts can occur during teardown; the Runtime FIFO never
// uses the Host command mailbox for production.
static void result(int,int,uint32_t,uint32_t){}
static void collectChoices(){
 if(choicesMatch!=commandMatch()||choicesHouse!=house||choicesTab!=activeTab){
  choices.clear();choiceRevision=0;
  choicesMatch=commandMatch();choicesHouse=house;choicesTab=activeTab;
 }
 choicesIncomplete=true;
 if(!shared||activeTab<0||activeTab>3)return;
 const long seq=shared->reserveChoicesSeq;if(!seq||(seq&1))return;
 construction::ChoiceView view{};MemoryBarrier();view=shared->reserveChoices;MemoryBarrier();
 if(seq!=shared->reserveChoicesSeq||!view.valid(commandMatch(),house)||
    view.queueRevision!=queueRevision||view.showNativeUnits!=uint32_t(extra.constructionShowNativeUnits!=0))return;
 if(choiceRevision!=view.revision||choicesTab!=activeTab){
  std::vector<Choice> next;
  for(int n=0;n<view.count;++n){const auto&c=view.items[n];if(c.tab==activeTab)next.push_back({c.slot,c.index,c.tab,c.type,c.future!=0});}
  choices=std::move(next);choiceRevision=view.revision;
 }
 choicesTab=activeTab;choicesMatch=view.match;choicesHouse=view.house;choicesIncomplete=false;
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
static overlaydisplay::State reservationDisplay(worldframe::ViewportFrame* published=nullptr){
 if(!extra.constructionQueue||!enabled||!foregroundGame()||snap.chat)return overlaydisplay::State::Hidden;
 const auto match=commandMatch();
 worldframe::ViewportFrame frame{};
 if(!match||!externalReader.displayViewport(match,frame)||!frame.display.readable)return overlaydisplay::State::Hold;
 if(!frame.display.visible())return overlaydisplay::State::Hidden;
 if(!frame.view.valid()||frame.view.house!=house||!nativeviewhost::stable(shared,frame.view.transform))
  return overlaydisplay::State::Hold;
 if(published)*published=frame;
 return overlaydisplay::State::Ready;
}
static bool displayReady(){return reservationDisplay()==overlaydisplay::State::Ready;}
static void refreshChoices(){
 collectChoices();layout.content(activeTab>=0&&activeTab<4?int(books[activeTab].items.size()):0,int(choices.size()));
 int maximum=std::max(0,(int(choices.size())+1)/2-layout.rows)*2;scroll=std::clamp(scroll,0,maximum);
}
static bool usable(){return displayReady()&&commandFresh(GetTickCount());}
static bool sendEdit(construction::Edit edit){
 if(!usable()||!shared||shared->reserveEditRequest!=shared->reserveEditAck)return false;
 edit.match=commandMatch();edit.house=house;edit.tick=GetTickCount();edit.revision=queueRevision;
 shared->reserveEdit=edit;MemoryBarrier();InterlockedIncrement((volatile LONG*)&shared->reserveEditRequest);wakeGame();return true;
}
static void reserveChoice(Choice c,uint32_t parent,uint32_t parentId){
 if(choicesIncomplete||!usable()||activeTab<0||activeTab>3||c.tab!=activeTab||
    books[activeTab].match!=commandMatch()||books[activeTab].house!=house||
    parent!=current[activeTab]||parentId!=currentID[activeTab])return;
 construction::Edit e{};e.operation=1;e.tab=c.tab;e.index=c.index;e.parent=parent;e.parentID=parentId;
 if(!sendEdit(e))notify(L"预定请求尚未确认，请稍后重试。");
}
static bool badgeObservation(construction::BadgeView&view){
 if(!shared)return false;const long seq=shared->reserveBadgesSeq;if(!seq||(seq&1))return false;
 MemoryBarrier();view=shared->reserveBadges;MemoryBarrier();
 return seq==shared->reserveBadgesSeq&&view.valid(commandMatch(),house)&&view.queueRevision==queueRevision;
}
// The Runtime resolves the row against the exact published queue revision.
static void removeItem(int tab,int item,bool all=false){
 if(!usable()||tab<0||tab>3||books[tab].match!=commandMatch()||books[tab].house!=house||
    item<0||item>=int(books[tab].items.size()))return;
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
 // Input exclusion may not reuse stale geometry; Runtime also performs
 // native click admission against its live sidebar independently.
 construction::BadgeView view{};construction::NativeObservation obs{};
 if(!badgeObservation(view)||!view.visible||uint32_t(GetTickCount()-view.tick)>100||
    !nativeObservation(obs)||obs.tab!=view.native.tab||
    view.native.width!=snap.width||view.native.height!=snap.height)return false;
 RECT client{};if(!GetClientRect(game,&client)||client.right!=e.width||client.bottom!=e.height||e.width<1||e.height<1)return false;
 const int x=int(int64_t(e.point.x)*view.native.width/e.width),y=int(int64_t(e.point.y)*view.native.height/e.height);
 return view.native.hit(x,y)>=0;
}
static int nativeBadgeTab(){return badgeTab;}
static std::vector<construction::NativeBadge> nativeBadges(){
 badgeTab=-1;
 if(!displayReady()||(books[0].items.empty()&&books[1].items.empty()))return {};
 construction::BadgeView view{};construction::NativeObservation obs{};
 if(!badgeObservation(view)||!view.visible||!nativeObservation(obs)||obs.tab!=view.native.tab||
    view.native.width!=snap.width||view.native.height!=snap.height)return {};
 badgeTab=view.native.tab;
 return {view.badges.begin(),view.badges.begin()+view.count};
}
static external::ReadSession paintReader;static external::cameraassets::Context<external::ReadSession> paintAssets(paintReader);
static external::assets::Files paintDiskFiles;
static external::assets::CameoCatalog paintDiskCatalog;
static std::shared_ptr<const um::diskcameos::Library> paintDiskLibrary;
static um::LayeredCameos decodedPanelIcons;
static bool loadDiskPanelAsset(const char*n,std::vector<uint8_t>&b){return paintDiskFiles.loadValidated(n,b,um::validCameoAsset);}
static bool loadPublishedPanelAsset(const char*n,std::vector<uint8_t>&b){
 return paintAssets.files.loadValidated(n,b,um::validCameoAsset)||paintDiskFiles.loadValidated(n,b,um::validCameoAsset);
}
static int panelIconCategory(const assist::Type&t){return t.kind==16?0:t.kind==40?1:t.kind==3?2:3;}
static std::string panelIconID(const assist::Type&t){return std::string(t.id,std::find(t.id,t.id+sizeof t.id,'\0'));}
static bool decodePanelFile(const std::string&name,um::Type&t,um::AssetLoad load){
 if(name.empty())return false;
 if(name.size()>=sizeof t.cameo)return false;
 std::memset(t.cameo,0,sizeof t.cameo);std::memcpy(t.cameo,name.data(),name.size());
 return um::readCameoFile(t,load);
}
struct PaintRequest {uint32_t pid,match,tick,house,parent,parentId;int activeTab,scroll,hoverChoice,hoverQueue,width,height;construction::Layout layout;construction::Book book;std::vector<Choice> choices;std::map<int,assist::Type> types;std::map<int,uint32_t> pointers;LOGFONTW font{};std::vector<uint8_t> visual,input;};
struct Painted {PaintRequest request;std::vector<uint32_t> pixels;bool incomplete=false,provisional=false;};
static um::LayeredCameos::Result preparePanelIcon(assist::Type&t,uint32_t pointer,uint32_t now,bool published,uint64_t liveRevision){
 struct PublishedRead {
  bool operator()(uint32_t at,void*out,size_t size)const{return paintReader.readPublishedResource(at,out,size);}
  bool cstring(uint32_t at,size_t limit,std::string&out)const{return paintReader.readPublishedString(at,limit,out);}
 } read;
 std::string id=panelIconID(t);bool identityChanged=false;
 auto typeString=[&](uint32_t at,size_t limit,std::string&out){return read.cstring(at,limit,out);};
 // The queue can outlive the current visible ChoiceView. Recover its pointer
 // from the published type table, never from an unverified local index map.
 if(published&&pointer<0x10000&&t.index>=0&&t.index<4096){
  const uint32_t table=t.kind==3?0xA8B218:t.kind==16?0xA8E348:t.kind==40?0xA83CE0:t.kind==7?0xA83C68:0;
  uint32_t items=0;int count=0;
  if(table&&read(table+4,&items,4)&&read(table+16,&count,4)&&items>=0x10000&&items<0x80000000u-16384&&count>t.index&&count<=4096)
   read(items+uint32_t(t.index)*4,&pointer,4);
 }
 // A queued/future ChoiceView pointer is authoritative even if its catalogue
 // slot has rolled out of the current Host snapshot. Recover the ID from the
 // immutable Resources publication instead of silently dropping its icon.
 if(published&&pointer>=0x10000&&pointer<0x80000000u-1780){
  std::string publishedID;
  const bool verified=typeString(pointer+0x24,24,publishedID)&&um::validCameoName(publishedID);
  if(verified&&external::assets::name(publishedID)!=external::assets::name(id)){
   id=external::assets::name(publishedID);
   std::memset(t.id,0,sizeof t.id);
   std::memcpy(t.id,id.data(),std::min(id.size(),sizeof t.id-1));
   identityChanged=true;
  }
 }
 if(id.empty())return {};
 if(!t.name[0]){
  const size_t count=std::min(id.size(),sizeof t.name/sizeof t.name[0]-1);
  for(size_t i=0;i<count;++i)t.name[i]=static_cast<uint16_t>(static_cast<unsigned char>(id[i]));
  identityChanged|=count!=0;
 }
 const int category=panelIconCategory(t);
 const auto noRead=[](uint32_t,void*,size_t){return false;};
 auto disk=[&](auto&pixels){
  if(paintDiskLibrary)if(const auto*image=paintDiskLibrary->get(id)){pixels=image->argb;return true;}
  um::Type type{};static thread_local um::Snapshot palette{};
  palette.paletteReady=0;
  const auto candidates=paintDiskCatalog.presentationCandidates(id,"","",true);
  bool ok=false;for(const auto&name:candidates)if(decodePanelFile(name,type,loadDiskPanelAsset)){ok=true;break;}
  if(!ok)return false;
  if(um::directColor(type))return um::cameoArgb(type,nullptr,pixels);
  if(!um::readCameoPalette(noRead,palette,loadDiskPanelAsset))return false;
  return um::cameoArgb(type,palette.palette,pixels);
 };
 auto live=[&](auto&pixels){
  um::Type type{};type.ptr=pointer;type.category=category;
  std::memcpy(type.id,t.id,sizeof type.id);type.id[sizeof type.id-1]=0;
  std::string publishedID;
  if(!typeString(pointer+0x24,24,publishedID)||external::assets::name(publishedID)!=external::assets::name(id))return false;
  // A newly allocated future type may publish a name before its SHP is
  // loaded. Resolve that name, then the published Rules/Art chain, then
  // the published SHP reference/bytes. Never ask the game to load a sprite.
  std::string native,image;
  typeString(pointer+1750,24,native);
  typeString(pointer+0x1F8,25,image);
  paintAssets.cameoCatalog.beginPresentation(now);
  const uint64_t generation=paintAssets.files.revision()^(uint64_t(now)/5000);
  bool ok=false;
  const auto liveNames=paintAssets.cameoCatalog.publishedCandidates(generation,id,image,native);
  const auto diskNames=paintDiskCatalog.presentationCandidates(id,image,"",false);
  // A verified PCX override is independent of whether the native SHP has
  // already loaded. Try published PCX, then installed PCX, then SHP.
  for(bool direct:{true,false}){
   for(const auto*names:{&liveNames,&diskNames}){
    for(const auto&name:*names)if(um::pcx::filename(name)==direct&&decodePanelFile(name,type,loadPublishedPanelAsset)){ok=true;break;}
    if(ok)break;
   }
   if(ok)break;
  }
  static thread_local uint8_t buffer[32+256*1024];
  if(!ok)ok=um::readCameoReferenceFile(read,type,loadPublishedPanelAsset)||
   um::readCameo(read,[](uint32_t){return 0u;},type,buffer,sizeof buffer);
  static thread_local um::Snapshot palette{};palette.paletteReady=0;
  if(!ok)return false;
  if(um::directColor(type))return um::cameoArgb(type,nullptr,pixels);
  if(!um::readCameoPalette(read,palette,loadPublishedPanelAsset))return false;
  return um::cameoArgb(type,palette.palette,pixels);
 };
 auto result=decodedPanelIcons.prepare(category,pointer,id,now,paintDiskFiles.revision()^(paintDiskLibrary?paintDiskLibrary->serial*0x9e3779b97f4a7c15ull:0),liveRevision,published,disk,live);
 result.changed=result.changed||identityChanged;
 return result;
}
struct PanelPainter {
 const PaintRequest&request;const std::map<int,assist::Type>&types;construction::Layout layout;bool&incomplete;
RECT rect(int x,int y,int r,int bottom){return {layout.x(x),layout.pointY(y),layout.x(r),layout.pointY(bottom)};}
void paintIcon(HDC dc,int index,int x,int y,bool gray){
 auto found=types.find(index);if(found==types.end())return;const auto&t=found->second;
 const auto*ready=decodedPanelIcons.get(panelIconCategory(t),panelIconID(t));
 RECT icon=rect(x,y,x+60,y+48);
 if(ready){uint32_t pixels[60*48];for(int i=0;i<60*48;++i){uint32_t color=(*ready)[i];if(gray){unsigned value=(((color>>16)&255)*3+((color>>8)&255)*6+(color&255))/10;color=(value<<16)|(value<<8)|value;}pixels[i]=color&0xFFFFFF;}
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
 paintReader.forbidRemoteReads();if(!paintReader.open(request.pid))return {};paintReader.begin();
 paintReader.setWorldDemand(worldframe::Resources);
 external::WorldFrameScope source(paintReader,request.match);
 // First layer is disk-only: no WorldFrame or published archive list gate.
 const uint64_t connection=paintReader.generation();
 decodedPanelIcons.identity(connection,request.match);
 paintDiskLibrary=um::diskcameos::service().request(paintReader);
 paintDiskFiles.update(paintReader,request.pid,request.match,true);
 paintDiskCatalog.updatePinned([](const char*n){return paintDiskFiles.pin(n);},paintDiskFiles.revision());
 // The shared catalogue also retains base Rules/Art candidates.
 const bool published=bool(source)&&bool(paintReader.worldFrameToken());
 if(published)paintAssets.identity(request.pid,request.match,false);
 const uint64_t liveRevision=published?(paintAssets.files.revision()^
  (uint64_t(paintReader.publishedResourceInventory())<<32)^paintReader.publishedResourceRevision()):0;
 auto resolvedTypes=request.types;
 bool changed=false,missing=false,provisional=false;
 std::wstring missingTypes;
 for(auto&entry:resolvedTypes){
  const auto pointer=request.pointers.find(entry.first);
  const uint32_t typePointer=pointer==request.pointers.end()?0:pointer->second;
  auto result=preparePanelIcon(entry.second,typePointer,request.tick,published,liveRevision);
  changed|=result.changed;missing|=!result.pixels;provisional|=result.provisional;
  if(!result.pixels){const auto id=panelIconID(entry.second);const auto candidates=paintDiskCatalog.presentationCandidates(id,"","",true);
   missingTypes+=L" "+std::to_wstring(entry.first)+L":"+std::wstring(id.begin(),id.end())+L"/"+std::to_wstring(typePointer);for(const auto&file:candidates)missingTypes+=L"/"+std::wstring(file.begin(),file.end());}
 }
 static uint32_t loggedMatch=0,loggedAt=0;static std::wstring loggedMissing;
 if(loggedMatch!=request.match||missingTypes!=loggedMissing||(!missingTypes.empty()&&uint32_t(request.tick-loggedAt)>=10000)){
  if(!missingTypes.empty()||!loggedMissing.empty()){
   // Stage evidence only on throttled missing reports, never in the paint loop.
   std::wstring stages;
   auto pal=paintDiskFiles.pin("CAMEO.PAL");
   stages+=L" palette="+std::wstring(!pal?L"missing":um::validCameoAsset("CAMEO.PAL",*pal)?L"valid":L"invalid");
   for(const auto&entry:resolvedTypes){
    const auto id=panelIconID(entry.second);
    if(id.empty()||decodedPanelIcons.get(panelIconCategory(entry.second),id))continue;
    if(stages.size()>2048)break;
    for(const auto&file:paintDiskCatalog.presentationCandidates(id,"","",true)){
     auto bytes=paintDiskFiles.pin(file);
     stages+=L" "+std::wstring(file.begin(),file.end())+L":"+(bytes?std::to_wstring(bytes->size()):L"0")+
      L"/"+std::wstring(!bytes?L"missing":um::validCameoAsset(file,*bytes)?L"valid":L"decode-failed");
    }
   }
   critical(L"reservation-cameo-health match="+std::to_wstring(request.match)+L" published="+std::to_wstring(published)+L" diskReady="+std::to_wstring(paintDiskCatalog.ready())+L" missing(index:ID/pointer/candidates)="+missingTypes+L" diskStages="+stages);
  }
  loggedMatch=request.match;loggedAt=request.tick;loggedMissing=std::move(missingTypes);
 }
 // Periodic checks of published metadata do not repaint an unchanged panel.
 static std::shared_ptr<const Painted> previousFrame;
 static uint64_t previousConnection=0,previousIconRevision=0;
 if(previousFrame&&previousConnection==connection&&previousFrame->request.pid==request.pid&&
    previousFrame->request.match==request.match&&previousFrame->request.house==request.house&&
    previousFrame->request.visual==request.visual&&!changed&&previousIconRevision==decodedPanelIcons.revision()&&
    previousFrame->incomplete==missing&&previousFrame->provisional==provisional)return previousFrame;
 // This worker paints only immutable Host-selected choices, names and icon
 // assets. It never authorizes production. A missing WorldFrame must not
 // block painting newly available technology or a changed reservation FIFO.
 int width=request.width,height=request.height;if(width<1||height<1||uint64_t(width)*height>4*1024*1024)return {};
 auto out=std::make_shared<Painted>();out->request=request;out->request.types=resolvedTypes;out->incomplete=missing;out->provisional=provisional;out->pixels.resize(size_t(width)*height);
 BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
 void*bits=nullptr;HDC dc=CreateCompatibleDC(nullptr);HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);if(!dc||!bitmap){if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);return {};}
 auto old=SelectObject(dc,bitmap);if(!old||old==HGDI_ERROR){DeleteObject(bitmap);DeleteDC(dc);return {};}
 HFONT font=CreateFontIndirectW(&request.font);if(!font){SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);return {};}RECT client{0,0,width,height};auto layout=request.layout;const auto&choices=request.choices;int activeTab=request.activeTab,scroll=request.scroll,hoverChoice=request.hoverChoice,hoverQueue=request.hoverQueue;
 PanelPainter painter{request,resolvedTypes,layout,out->incomplete};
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
  for(int n=scroll;n<int(choices.size())&&n<scroll+layout.rows*2;++n){const auto&c=choices[n];auto found=resolvedTypes.find(c.index);if(found==resolvedTypes.end())continue;
   const auto&t=found->second;int x=(n-scroll)%2*72+6,y=(n-scroll)/2*66+layout.headerHeight();
   painter.panelBox(dc,painter.rect(x-3,y-1,x+63,y+65),n==hoverChoice?RGB(63,71,51):RGB(38,44,34),n==hoverChoice?RGB(179,193,130):RGB(91,102,76));
   painter.paintIcon(dc,c.index,x,y,c.future);
   RECT name=painter.rect(x-3,y+48,x+63,y+64);SetTextColor(dc,c.future?RGB(143,150,123):RGB(226,231,200));DrawTextW(dc,(const wchar_t*)t.name,-1,&name,DT_CENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
   std::wstring numbers;int occurrences=0;for(int i=0;i<int(b.items.size());++i)if(b.items[i]==c.index){++occurrences;if(activeTab<2){if(!numbers.empty())numbers+=L" ";numbers+=std::to_wstring(i+1);}}
   if((activeTab>=2||occurrences>construction::VisibleCapacity)&&occurrences)numbers=L"×"+std::to_wstring(occurrences);
   if(!numbers.empty()){RECT badge=painter.rect(x,y+30,x+60,y+48);HBRUSH tag=CreateSolidBrush(RGB(77,88,55));FillRect(dc,&badge,tag);DeleteObject(tag);SetTextColor(dc,RGB(228,238,185));DrawTextW(dc,numbers.c_str(),-1,&badge,DT_CENTER|DT_VCENTER|DT_SINGLELINE);}
  }SelectObject(dc,previous);const bool ready=GdiFlush()!=FALSE;
 if(ready)memcpy(out->pixels.data(),bits,out->pixels.size()*4);SelectObject(dc,old);DeleteObject(font);DeleteObject(bitmap);DeleteDC(dc);
 if(!ready)return {};
 previousFrame=out;previousConnection=connection;previousIconRevision=decodedPanelIcons.revision();return out;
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
 PaintRequest request{pid,commandMatch(),GetTickCount(),house,current[activeTab],currentID[activeTab],activeTab,scroll,hoverChoice,hoverQueue,layout.width(),layout.height(),layout,books[activeTab],choices,{},{},{},{},{}};
 GetObjectW(panelFont?panelFont:font,sizeof request.font,&request.font);
 auto add=[&](int index){
  const int slot=typeSlot(index);
  const auto choice=std::find_if(choices.begin(),choices.end(),[&](const Choice&c){return c.index==index;});
  uint32_t pointer=choice!=choices.end()?choice->type:0;
  if(slot>=0)request.types[index]=snap.types[slot];
  else {
   assist::Type placeholder{};placeholder.kind=index<65536?7:(index>>16);placeholder.index=index&0xffff;
   request.types[index]=placeholder;
  }
  if(request.types.find(index)!=request.types.end())request.pointers[index]=pointer;
 };
 for(int i=request.book.visibleStart();i<int(request.book.items.size());++i)add(request.book.items[i]);
 for(int n=scroll;n<int(choices.size())&&n<scroll+layout.rows*2;++n)add(choices[n].index);
 auto bytes=[&](const void*at,size_t n){const auto*b=static_cast<const uint8_t*>(at);request.input.insert(request.input.end(),b,b+n);};
 auto value=[&](const auto&v){bytes(&v,sizeof v);};
 for(int n:{request.activeTab,request.scroll,request.width,request.height,layout.gameWidth,layout.gameHeight,layout.clientWidth,layout.clientHeight,layout.scalePercent,layout.rows,layout.queueCount,layout.choiceCount})value(n);
 value(layout.zoom);value(request.parent);value(request.parentId);value(request.book.stage);value(request.book.items.size());for(int n:request.book.items)value(n);
 value(request.choices.size());for(const auto&c:request.choices){value(c.slot);value(c.index);value(c.tab);value(c.type);value(c.future);}
 for(const auto&item:request.types){value(item.first);const auto&t=item.second;bytes(t.id,sizeof t.id);bytes(t.name,sizeof t.name);value(t.kind);value(t.index);value(t.naval);value(request.pointers.at(item.first));}
 request.visual=request.input;auto visual=[&](const void*at,size_t n){const auto*b=static_cast<const uint8_t*>(at);request.visual.insert(request.visual.end(),b,b+n);};
 visual(&request.font,sizeof request.font);visual(&request.hoverChoice,sizeof request.hoverChoice);visual(&request.hoverQueue,sizeof request.hoverQueue);
 return request;
}
static void requestPaint(){
 if(!geometryReady||!window||activeTab<0||activeTab>3||!displayReady())return;
 if((paintedFrame&&!samePaintWorld(paintedFrame->request))||(requestedPaint&&!samePaintWorld(*requestedPaint))){resetPaint();ShowWindow(window,SW_HIDE);}
 if(choicesTab!=activeTab||choicesMatch!=commandMatch()||choicesHouse!=house)return;
 // Read-only panel composition can proceed from the already verified Host
 // choices even while an unrelated command snapshot is being rebuilt.
 // The Runtime's queue/choice identity is the source of truth.
 auto request=std::make_shared<PaintRequest>(capturePaint());
 if(!samePaintWorld(*request))return;
 // Keep the resource producer alive while a visible panel awaits its icons.
 // This is a subscription only, not a Host memory read.
 if(!paintedFrame||paintedFrame->incomplete||paintedFrame->provisional||paintedFrame->request.visual!=request->visual)
  externalReader.subscribeDisplay(worldframe::Resources);
 if(requestedPaint&&samePaintWorld(*requestedPaint)&&requestedPaint->visual==request->visual){
  // Failed/missing icons retry without making the ordinary stable panel a
  // permanent 10Hz raster job. A failed worker gets the same bounded retry.
  const bool complete=paintedFrame&&paintedFrame->request.visual==request->visual&&!paintedFrame->incomplete;
  // Verified images remain visible. Recheck metadata at a low rate, but
  // the worker reuses the same raster if no icon or geometry changed.
  const uint32_t interval=complete&&!paintedFrame->provisional?5000u:1000u;
  if(uint32_t(request->tick-requestedAt)<interval)return;
  if(complete&&!paintedFrame->provisional)externalReader.subscribeDisplay(worldframe::Resources);
 }
 requestedAt=request->tick;requestedPaint=request;paintWorker.submit(*request);
}
static bool panelInputReady(){
 RECT client{};return panelObservationReady&&displayReady()&&paintReady&&paintedFrame&&requestedPaint&&choicesTab==activeTab&&
  paintedFrame->request.activeTab==activeTab&&requestedPaint->activeTab==activeTab&&samePaintWorld(paintedFrame->request)&&
  paintedFrame->request.input==requestedPaint->input&&GetClientRect(window,&client)&&
  client.right-client.left==paintedFrame->request.width&&client.bottom-client.top==paintedFrame->request.height;
}
static void pumpPaint(){
 if(!geometryReady||!window||!requestedPaint||!displayReady())return;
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
   refreshed=0;return 0;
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
   if(n>=0&&n<int(shown.choices.size()))reserveChoice(shown.choices[n],shown.parent,shown.parentId);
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
 static bool previous[4]{};static bool wasEnabled=false;
 // An inactive panel has no native hotkey or sidebar observation demand.
 // On activation, establish the current key baseline without a fake edge.
 if(!extra.constructionQueue){wasEnabled=false;reset();return;}
 if(geometryReady&&!displayReady())suspendPanelObservation(L"display-not-ready");
 pumpPaint();
 // Observe every active service tick before the slower catalogue refresh.
 uint8_t keys[256]{};nativekeyhost::down(keys);int requested=-1;
 const auto&bindings=nativekeyhost::current();
 const bool keyReady=usable();
 for(int tab=0;tab<4;++tab){bool down=bindings.held(nativekeys::Command(tab),keys);if(wasEnabled&&keyReady&&down&&!previous[tab])requested=tab;previous[tab]=down;}
 wasEnabled=true;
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
 if(lastPID!=pid){reset();lastPID=pid;wchar_t image[32768]{};DWORD length=32768;if(externalReader.imagePath(image,&length))icons.open(image,std::filesystem::path(root)/L"cache"/L"icons");}
 const auto oldRevision=queueRevision;const bool buildingsReady=observeRuntimeQueue();
 if(!buildingsReady){suspendPanelObservation(L"runtime-queue-unavailable");return;}
 if(oldRevision!=queueRevision)refreshed=0;
 static uint32_t editAck=0;static const void*editMapping=nullptr;
 if(editMapping!=shared){editMapping=shared;editAck=shared->reserveEditAck;}
 if(editAck!=shared->reserveEditAck){editAck=shared->reserveEditAck;if(shared->reserveEditResult>0)requestReservationSound();else notify(L"预定请求已拒绝，队列未改变。");refreshed=0;}
 worldframe::ViewportFrame viewport{};
 const auto display=reservationDisplay(&viewport);
 if(display==overlaydisplay::State::Hidden){hide();return;}
 if(display!=overlaydisplay::State::Ready){suspendPanelObservation(L"viewport-unavailable");return;}
 if(refreshed&&uint32_t(now-refreshed)<(choicesIncomplete?32u:100u))return;refreshed=now;
 // A hidden overlay closes only the Host presentation; Runtime owns the FIFO.
 if(!overlayvisibility::visible()){hide();return;}
 const int observedTab=selectedTab>=0?selectedTab:nativeTab;
 if(observedTab<0||observedTab>3){suspendPanelObservation(L"tab-unavailable");return;}
 activeTab=observedTab;
 bool context=current[0]||current[1];for(const auto&b:books)context=context||!b.items.empty();
 if(!context&&activeTab>=2){construction::NativeObservation latest{};if(!nativeObservation(latest)){suspendPanelObservation(L"sidebar-count-unavailable");return;}context=latest.tabs[activeTab].count>0;}
 if(!context){hide();return;}

 RECT client{};POINT origin{};const int width=viewport.view.screenW,height=viewport.view.screenH;
 if(!GetClientRect(game,&client)||!ClientToScreen(game,&origin)||!layout.set(width,height,int(client.right-client.left),int(client.bottom-client.top),constructionScalePercent)){suspendPanelObservation(L"geometry-unavailable");return;}
 refreshChoices(); // Keep the panel while the last reserved product is still in production.
 static int oldW=0,oldH=0,oldCW=0,oldCH=0,oldScale=0;
 if(width!=oldW||height!=oldH||layout.clientWidth!=oldCW||layout.clientHeight!=oldCH||oldScale!=constructionScalePercent){oldW=width;oldH=height;oldCW=layout.clientWidth;oldCH=layout.clientHeight;oldScale=constructionScalePercent;
  critical(L"Construction geometry: game="+std::to_wstring(width)+L"x"+std::to_wstring(height)+L" client="+std::to_wstring(oldCW)+L"x"+std::to_wstring(oldCH)+L" panel="+std::to_wstring(layout.width())+L"x"+std::to_wstring(layout.height())+L" scale="+std::to_wstring(oldScale));
 }
 int desired=std::max(8,layout.y(13));if(!panelFont||fontHeight!=desired){HFONT next=CreateFontW(-desired,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");if(next){if(panelFont)DeleteObject(panelFont);panelFont=next;fontHeight=desired;}}
 if(!window){WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.lpfnWndProc=proc;cls.lpszClassName=L"RA2ConstructionReserve110";cls.hCursor=LoadCursorW(nullptr,IDC_HAND);RegisterClassW(&cls);window=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TOPMOST|WS_EX_LAYERED,cls.lpszClassName,L"建筑预定",WS_POPUP,0,0,layout.width(),layout.height(),nullptr,nullptr,cls.hInstance,nullptr);if(window)SetLayeredWindowAttributes(window,0,construction::PanelOpacity,LWA_ALPHA);}
 if(window){
  // Tabs and queued entries use the current FIFO even while prediction is pending.
  geometryReady=panelObservationReady=true;panelObservedAt=now;requestPaint();pumpPaint();resizePanel();
 }
}
static void destroy(){paintWorker.shutdown();if(window)DestroyWindow(window);window=nullptr;panelBuffer.clear();panelSpare.clear();if(panelFont)DeleteObject(panelFont);panelFont=nullptr;fontHeight=0;reset();}
}

