"""Exercise Runtime-owned reservation FIFO and the Host's immutable wire consumer.
Only native reads/events, the async worker scheduling, and Win32 painting are modeled.
"""
from pathlib import Path
import os, subprocess, tempfile

root = Path(__file__).resolve().parents[2]
src = root / 'assist/source'
host = (src / 'construction_host.h').read_text()
assert 'else if(pointer>=0x10000)' in host
assert 'uint32_t pointer=choice!=choices.end()?choice->type:0;' in host
assert 'read(pointer+0x24,publishedID,23)' in host
host = '\n'.join(line for line in host.splitlines() if not line.startswith('#include'))
a = host.index('static external::ReadSession paintReader;')
b = host.index('static void service()', a)
host = host[:a] + '''static int proc=0;
static void resetPaint(){paintReady=false;}
static void requestPaint(){paintReady=true;paintedLayout=layout;}
static void pumpPaint(){}
static bool panelInputReady(){return paintReady&&panelObservationReady;}
''' + host[b:]
runtime = (src / 'construction_runtime_queue.h').read_text()
runtime = '\n'.join(line for line in runtime.splitlines() if not line.startswith('#'))
prefix = r'''
#include "protocol.h"
#include "construction_presentation.h"
#include "native_hotkeys.h"
#include "panel_placement.h"
#include "technology_mode_policy.h"
#include "../../shared/source/overlay_display_lease.h"
#include "../../shared/source/overlay_visibility.h"
#include "../../external_reader/source/main_viewport.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <filesystem>
#include <memory>
#include <map>
#include <set>
using namespace assist;
using DWORD=uint32_t;using LONG=long;using HWND=void*;using HFONT=void*;
struct RECT{long left=0,top=0,right=0,bottom=0;};struct POINT{long x=0,y=0;};
namespace gameinput{struct PointerPress{DWORD tick=0,match=0;int width=0,height=0;POINT point{};};}
struct WNDCLASSW{void*hInstance;int lpfnWndProc;const wchar_t*lpszClassName;void*hCursor;};
constexpr int SW_HIDE=0,FALSE=0,FW_NORMAL=0,DEFAULT_CHARSET=0,OUT_DEFAULT_PRECIS=0,CLIP_DEFAULT_PRECIS=0,CLEARTYPE_QUALITY=0,DEFAULT_PITCH=0,IDC_HAND=0,WS_EX_TOOLWINDOW=0,WS_EX_NOACTIVATE=0,WS_EX_TOPMOST=0,WS_EX_LAYERED=0x80000,LWA_ALPHA=2,WS_POPUP=0,SWP_NOACTIVATE=1,SWP_SHOWWINDOW=2,SWP_NOOWNERZORDER=4,SWP_NOCOPYBITS=8,SWP_NOZORDER=16;
static HWND game=(void*)2,HWND_TOPMOST=nullptr;
static DWORD now=1000,pid=1,match=1;
static constexpr uint32_t H=0x500000,P=0x700000,F=0x710000,T=0x600000,I=0x620000,S=0x530000;
static uint32_t lastHouse=H,typePointers[MaxTypes]{};static bool techAllowed[MaxTypes]{};
static uint64_t catalogueHash=1;static bool catalogueReady=true,fault=false,focused=true,fresh=true,enabled=true,dependency=true,canBuild=true,eventAccept=true,viewportReady=true;
static int events=0,soundRequests=0,wakes=0,constructionScalePercent=100,panelAlpha=0;
static std::wstring root=L"/tmp",message;
static std::unique_ptr<Shared> storage(new Shared{});static Shared*sh=storage.get(),*shared=storage.get();
static Snapshot snap{};
static struct{bool constructionQueue=true,constructionShowNativeUnits=false;}extra;
static std::map<uint32_t,uint8_t> memory;static uint32_t failedAddress=0;
template<class V>static void put(uint32_t p,V v){auto*b=reinterpret_cast<const uint8_t*>(&v);for(size_t i=0;i<sizeof v;++i)memory[p+i]=b[i];}
static bool readLiveWorld(uint32_t p,void*out,size_t n){if(failedAddress&&p<=failedAddress&&uint64_t(p)+n>failedAddress)return false;auto*b=static_cast<uint8_t*>(out);for(size_t i=0;i<n;++i){auto it=memory.find(p+i);b[i]=it==memory.end()?0:it->second;}return true;}
template<class V>static V get(uint32_t p){V v{};readLiveWorld(p,&v,sizeof v);return v;}
static void MemoryBarrier(){}static long InterlockedIncrement(volatile long*p){return ++*p;}
static bool simulationReady(bool,bool){return true;}static bool nativeDependenciesReady(uint32_t,uint32_t,uint32_t){return dependency;}
static bool reservationCanBuild(uint32_t,uint32_t){return canBuild;}static bool techFactory(uint32_t,uint32_t){return true;}
static bool nativeProduceEvent(uint32_t,const Type&,bool,int,bool){if(!eventAccept)return false;++events;return true;}
static void watchReservedSidebar(uint32_t,int,int,uint32_t,DWORD){}
static int typeTab(int s){return snap.types[s].kind==7?0:snap.types[s].kind==16?2:3;}
static int canonicalKind(int k){return sidebarpolicy::canonicalKind(k);}
static bool riskTechActive=false;static int techImplementation=0;static constexpr uint32_t Tabs=0x87F7E8+0x1544;
namespace techparameters{static bool desired=false,failure=false;static struct {uint32_t house=0;bool enabled=false;}policy;constexpr int FullGroup=1;static bool ready(int){return false;}static bool fullIdentity(uint32_t){return false;}}
namespace assist::construction {
// The test drives the worker result explicitly. Forecast correctness is also
// tested by the real sampleReservationPresentation fixture below.
class PresentationWorker {public:void invalidate(){} bool take(PresentationResult&){return false;} bool submit(const PresentationInput&){return true;}bool stop(){return true;}};
struct PanelBuffer{void clear(){}};
}
namespace worldframe{struct ViewportFrame{external::mainview::View view{};external::display::State display{};};}
namespace nativeviewhost{static bool stable(Shared*,const nativeviewportprojection::Transform&){return true;}}
static struct {bool displayViewport(uint32_t epoch,worldframe::ViewportFrame&f){if(!viewportReady||epoch!=match)return false;f.view.scenario=S;f.view.house=H;f.view.tactical=F;f.view.frame=1;f.view.screenW=2560;f.view.screenH=1440;f.view.width=2300;f.view.height=1440;f.display={true,1,0,0};return true;}bool imagePath(wchar_t*,DWORD*){return false;}} externalReader;
namespace um{struct IconCache{void open(const wchar_t*,const std::filesystem::path&){}};static IconCache& sharedIconCache(){static IconCache c;return c;}}
namespace nativekeyhost{static nativekeys::Bindings bindings{};static uint8_t keys[256]{};static const nativekeys::Bindings&current(){return bindings;}static void down(uint8_t(&out)[256]){memcpy(out,keys,256);}}
static DWORD GetTickCount(){return now;}static bool foregroundGame(){return focused;}static bool commandFresh(DWORD){return fresh;}static uint32_t commandMatch(){return match;}
static void wakeGame(){++wakes;}static void notify(const std::wstring&s){message=s;}static void critical(const std::wstring&){}static void requestReservationSound(){++soundRequests;}
static bool IsWindowVisible(HWND){return true;}static bool GetWindowRect(HWND,RECT*){return false;}static void ShowWindow(HWND,int){}static bool GetClientRect(HWND,RECT*r){*r={0,0,3840,2160};return true;}static bool ClientToScreen(HWND,POINT*){return true;}
static void*GetModuleHandleW(void*){return nullptr;}static void*LoadCursorW(void*,int){return nullptr;}static void RegisterClassW(WNDCLASSW*){}
template<class...V>static HWND CreateWindowExW(V...){return (void*)3;}template<class...V>static HFONT CreateFontW(V...){return (void*)4;}
static bool SetLayeredWindowAttributes(HWND,int,int alpha,int){panelAlpha=alpha;return true;}static void DeleteObject(void*){}static void DestroyWindow(void*){}
namespace overlaystack {enum class Layer{Construction};template<class...V>static void place(V...) {}}
static struct{void shutdown(){}}paintWorker;
'''
suffix = r'''
using namespace assist::construction;
static void sidebar(int tab,int kind,int index){auto p=0x87F7E8+0x1544+tab*3988;put(p+84,1);put(p+88,index);put(p+92,kind);}
static void factory(uint32_t offset,uint32_t f,uint32_t p,int queued=0){put(H+offset,f);put(f+0x6C,H);put(f+0x58,p);put(f+0x50,queued);}
static void tick(bool advance=true){static int frame=0;now+=110;if(advance)++frame;reservationruntime::tick(H,frame,now,false);}
static void present(int tab=0){auto&v=sh->reserveNative;v={};v.match=match;v.house=H;v.tick=now;v.frame=1;v.tab=tab;v.tabs[tab].count=1;v.tabs[tab].items[0]={0,tab==2?16:7};sh->reserveNativeSeq+=2;
 auto&c=sh->reserveChoices;c={};c.match=match;c.house=H;c.tick=now;c.revision=sh->reserveChoicesSeq+2;c.queueRevision=sh->reserveQueue.revision;c.count=1;c.items[0]={tab==2?encodeReservationType(16,0):0,tab,tab==2?1:0,tab==2?I:T,0};sh->reserveChoicesSeq+=2;
 now+=110;buildreserve::service();}
static void setup(){++match;now+=1000;memory.clear();failedAddress=0;events=wakes=soundRequests=0;fresh=focused=enabled=dependency=canBuild=eventAccept=viewportReady=true;extra={};snap.chat=0;snap.width=2560;snap.height=1440;snap.commandStatus=1;
 reservationruntime::reset();buildreserve::reset();sh->flags=ReserveConstruction;sh->foreground=1;sh->stop=0;sh->reserveEditRequest=sh->reserveEditAck=0;sh->reserveInput=sh->reserveConsumed=0;
 snap.typeCount=2;snap.types[0].kind=7;snap.types[0].index=0;snap.types[1].kind=16;snap.types[1].index=0;typePointers[0]=T;typePointers[1]=I;
 put(0xA83D4C,H);put(0xA8B230,S);put(0x87F7E8+0x539C,0);factory(0x53BC,F,P);put(P+0x10,100u);put(P+0x21C,H);put(P+0x74,uint8_t(1));put(P+0x81,uint8_t(1));put(P+0x90,uint8_t(1));put(P+0x520,T);put(T+0xDF8,0);sidebar(0,7,0);sidebar(2,16,0);tick();present();present();}
int main(){
 setup();using namespace buildreserve;
 assert(geometryReady&&current[0]==P&&currentID[0]==100&&choices.size()==1&&!choicesIncomplete&&panelAlpha==PanelOpacity);
 const auto c=choices[0];reserveChoice(c,P,999);assert(wakes==0);reserveChoice(c,P,100);assert(wakes==1&&books[0].items.empty()&&sh->reserveEditRequest!=sh->reserveEditAck);
 reserveChoice(c,P,100);assert(wakes==1); // single mailbox, no speculative FIFO mutation
 tick();assert(reservationruntime::books[0].items.size()==1&&books[0].items.empty());present();assert(books[0].items.size()==1&&soundRequests==1);
 auto stale=sh->reserveChoices;sh->reserveChoices.queueRevision--;refreshChoices();assert(choicesIncomplete);reserveChoice(c,P,100);assert(wakes==1);sh->reserveChoices=stale;refreshChoices();assert(!choicesIncomplete);
 fresh=false;removeVisibleRow(0,0);assert(wakes==1);fresh=true;removeVisibleRow(0,0);assert(wakes==2&&books[0].items.size()==1);tick();present();assert(books[0].items.empty()&&soundRequests==2);
 sh->reserveQueueSeq++;assert(!observeRuntimeQueue()&&current[0]==P);sh->reserveQueueSeq++;
 viewportReady=false;now+=110;service();assert(geometryReady&&!panelObservationReady&&!usable());viewportReady=true;present();assert(panelObservationReady);
 setup();reserveChoice(choices[0],P,100);tick();present();
 // Published badge hit-testing is independent of live sidebar reads.
 auto&badge=sh->reserveBadges;badge={};badge.match=match;badge.house=H;badge.tick=now;badge.queueRevision=queueRevision;badge.visible=1;badge.native.tab=0;badge.native.width=2560;badge.native.height=1440;badge.native.count=1;badge.native.cells[0]={0,2400,220,60,48};badge.count=1;badge.badges[0]={2400,252,60,20,1};sh->reserveBadgesSeq+=2;
 gameinput::PointerPress press{now,match,3840,2160,{3630,360}};assert(nativePointer(press));assert(nativeBadges().size()==1);badge.queueRevision--;assert(!nativePointer(press)&&nativeBadges().empty());
 // Actual Runtime edit admission: duplicates, parent identity, stale revision,
 // FIFO cancellation and capacity are controlled in the game lane.
 setup();Edit e{};e.match=match;e.house=H;e.operation=1;e.tab=0;e.index=0;e.parent=P;e.parentID=100;
 for(int n=0;n<assist::construction::Capacity;++n)assert(reservationruntime::edit(e,now)==1);assert(reservationruntime::edit(e,now)==-4);
 auto&b=reservationruntime::books[0];assert(b.items.size()==assist::construction::Capacity);e.operation=2;e.row=1;e.revision=reservationruntime::revision-1;assert(reservationruntime::edit(e,now)==-4);e.revision=reservationruntime::revision;assert(reservationruntime::edit(e,now)==1&&b.items.size()==assist::construction::Capacity-1);
 e.all=1;e.revision=reservationruntime::revision;assert(reservationruntime::edit(e,now)==1&&b.items.empty());
 // One accepted head, no repeat before native confirmation; native factory
 // occupancy and type confirmation, not a Host ACK, advance the Runtime FIFO.
 setup();put(H+0x53BC,0u);tick();e={};e.match=match;e.house=H;e.operation=1;e.tab=2;e.index=encodeReservationType(16,0);
 for(int n=0;n<UnitReservationCapacity;++n)assert(reservationruntime::edit(e,now)==1);assert(reservationruntime::edit(e,now)==-4);
 factory(0x53B0,F+0x1000,0);tick();auto&u=reservationruntime::books[2];assert(events==1&&u.stage==2);tick(false);tick();assert(events==1&&u.items.size()==UnitReservationCapacity);
 factory(0x53B0,F+0x1000,P);put(P+0x6C0,I);tick();assert(u.items.size()==UnitReservationCapacity-1&&u.stage==0);
 // A full factory must not submit another event.
 factory(0x53B0,F+0x1000,P,29);put(F+0x1000+0x44,0x910000u);for(int n=0;n<29;++n)put(0x910000+n*4,I);tick();assert(events==1);
 ++match;tick();assert(reservationruntime::books[2].items.empty());
 Layout l;for(int pct:{50,75,100,125,150,200,250})for(auto sizes:std::vector<std::array<int,4>>{{2560,1440,3840,2160},{1920,1080,1920,1080},{640,480,640,480}})for(int q=0;q<=5;++q)for(int n:{0,1,5,12,50}){assert(l.set(sizes[0],sizes[1],sizes[2],sizes[3],pct));l.content(q,n);assert(l.left()+l.width()<=sizes[2]&&l.top()+l.height()<=sizes[3]);for(int k=0;k<q;++k)assert(l.queueAt(l.x(10),l.pointY(StackTop+k*StackStep+9),q)==k);}
 std::cout<<"PASS: Runtime FIFO ownership, typed native confirmation, capacity, revision guards, Host immutable publications, edit mailbox, display hold, badge identity and layout\n";
}
'''
with tempfile.TemporaryDirectory() as tmp:
    cpp = Path(tmp) / 'host.cpp'; exe = Path(tmp) / 'host'
    cpp.write_text(prefix + runtime + host + suffix)
    subprocess.run(['g++','-std=c++17','-O0','-g','-fsanitize=address,undefined','-I'+str(src),str(cpp),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
    for name in ('construction_presentation','construction_choice_filter','construction_cameo_index'):
        subprocess.run(['g++','-std=c++17','-O1','-UNDEBUG',str(root/'assist/tests'/f'{name}.cpp'),'-o',str(exe)],check=True)
        subprocess.run([str(exe)],check=True)
