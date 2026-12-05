#!/usr/bin/env python3
"""Execute the real paint entry gate with controlled read/Win32 boundaries.

This checks dispatch and legacy-panel admission, not live Windows rendering.
"""
from pathlib import Path
import argparse
import subprocess
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument('--source', type=Path,
                    default=Path(__file__).resolve().parents[1] / 'source/main.cpp')
args = parser.parse_args()
text = args.source.read_text('utf-8')
begin = text.index('static void paint(){')
end = text.index(' {static worldpresentation::ContextRevision prior;', begin)
paint = text[begin:end] + '\n ++legacyContinued;\n}\n'
lease_begin = text.index('static overlaydisplay::ReadLease informationDisplayLease;')
lease = text[lease_begin:text.index('#include "construction_host.h"', lease_begin)]
world_begin = text.index('namespace worldrender {')
hold_start = text.find('static bool presentedMatches(', world_begin)
if hold_start < 0:
    hold_start = text.index('static bool retainPresented(', world_begin)
hold = text[hold_start:text.index('static void present(', hold_start)]
source_root = Path(__file__).resolve().parents[2]
fixture = r'''
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <string>
#include "shared/source/overlay_display_lease.h"
#include "shared/source/overlay_group.h"
#include "shared/source/native_viewport_projection.h"
#include "assist/source/world_presentation.h"
#include "external_reader/source/read_fallback_diagnostics.h"
namespace readtrace=external::readfallback;
using DWORD=uint32_t;
struct RECT {int left=0,top=0,right=0,bottom=0;};
struct POINT {int x=0,y=0;};
struct SIZE {int w=0,h=0;};
struct BLENDFUNCTION {int op,flags,opacity,format;};
constexpr int AC_SRC_OVER=0,AC_SRC_ALPHA=1,ULW_ALPHA=2,FALSE=0;
constexpr int SWP_NOMOVE=1,SWP_NOSIZE=2,SWP_NOACTIVATE=4,SWP_SHOWWINDOW=8;
namespace external { namespace display {
struct State {bool readable=false;uint8_t tactical=0;int specialDialog=0,dialogCount=0;
 bool visible()const{return readable&&tactical==1&&!specialDialog&&!dialogCount;}};
static State current;static unsigned probes=0;
template<class Read>State inspectLive(Read){++probes;return current;}
}}
static bool enabled=true,foreground=true;
static uint32_t pid=77,match=8,clockNow=1000;
static bool foregroundGame(){return foreground;}
static bool secondaryDisplayAvailable(){return false;}
static uint32_t displayMatch(){return match;}
static int game=1,legacyContinued=0,updates=0,stops=0,informationStatus=1;
static int overlay=2,worldHides=0,informationSamples=0,touches=0,sidebarTouches=0;
static int panelHides=0,panelMisses=0,legacyUploads=0,minimapUpdates=0,watchUpdates=0;
static bool externalProjectionHeld=false,legacyVisible=false,renderUpgradeEnabled=false;
static int liveCameraX=0,liveCameraY=0;
static POINT legacyDestination{},legacySource{};
static SIZE legacySize{};
static uint32_t panelMagnetronReceipt=0,panelMagnetronMatch=0;
static struct {unsigned previousPid=0,previousMatch=0,observed=0,holdDrop=0;int x=0,y=0;bool valid=false;} cameraDiagnostics;
static struct {int paints=0,uploads=0;} displayCounters;
static void logCameraDiagnostics(DWORD){}
static void critical(const std::wstring&){}
namespace pipelineperf {
struct Window {Window(const wchar_t*,std::initializer_list<const wchar_t*>){}};
struct Scope {Scope(Window&,int,void(*)(const std::wstring&)=nullptr){}};
}
namespace overlayvisibility {static bool visible(){return true;}}
namespace unitpanelhost {static struct {void hide(){++panelHides;}void miss(uint32_t){++panelMisses;}}panel;}
namespace formationoverlay {static void hide(){}static bool update(){return false;}}
namespace formationhost {static void observe(){}}
namespace watchhost {static void suspend(){}static void update(DWORD){++watchUpdates;}}
namespace sidebaroverlay {static constexpr uint64_t Layer=2;}
namespace nativeviewhost {
 using Transform=nativeviewportprojection::Transform;
 struct PaintView {};
 static bool sampleTransform(void*,Transform&out){out={};return true;}
 static uint64_t key(const Transform&){return 0;}
 static nativeviewportprojection::Rect clip(const Transform&,int w,int h){return {0,0,w,h};}
}
struct Shared {int sidebarStatus=0;};
static Shared*shared=nullptr;
static struct {bool sidebarEnabled=false;int sidebarMode=0;} extra;
static uint32_t paintRevision=0;
static struct {void projection(uint32_t){}} motion,statusMotion,enemyMotion;
static struct {
 nativeviewhost::Transform sampledViewport()const{return {};}
 bool cameraPosition(int&x,int&y){x=liveCameraX;y=liveCameraY;return true;}
} externalSampler;
static external::display::State received;
struct {int renderStatus=1,width=1024,height=768,cameraX=0,cameraY=0;uint32_t match=8;bool chat=false;} snap;
struct {readtrace::Trace readFallback;bool readFresh(uint32_t,void*,size_t){return true;}} externalReader;
struct {void suspend(){}void submitted(bool){}} overlayRecovery;
struct {
 void*dc=nullptr,*bits=nullptr;
 std::vector<uint32_t> data;
 bool resize(int w,int h){data.resize(size_t(w)*h);bits=data.data();return true;}
} surface;
static bool IsWindowVisible(int){return legacyVisible;}
static bool UpdateLayeredWindow(int,void*,const POINT*origin,const SIZE*size,void*,const POINT*source,int,const BLENDFUNCTION*,int){
 ++legacyUploads;legacyDestination=*origin;legacySize=*size;legacySource=*source;return true;
}
namespace overlaystack {
enum class Layer {World};
static void place(int,Layer,int,int,int,int,int){legacyVisible=true;}
}
static DWORD GetTickCount(){return clockNow;}
static DWORD sampleRenderClock(Shared*){return clockNow;}
static bool secondaryDisplayRequested(){return false;}
static void sampleExternal(DWORD,const external::display::State* observed){if(!observed)std::abort();++informationSamples;snap.renderStatus=informationStatus;}
static bool GetClientRect(int,RECT*r){*r={0,0,1024,768};return true;}
static bool ClientToScreen(int,POINT*p){*p={10,20};return true;}
namespace renderupgrade {
static overlaycomposition::Context informationContext;
static void stop(){++stops;}
static void update(POINT,const RECT&,const external::display::State&s,nativeviewhost::PaintView&){++updates;received=s;}
// Compile the pre-fix entry too, so its failure is an actual missed dispatch.
static void update(POINT,const RECT&,bool visible){++updates;received={true,uint8_t(visible),0,0};}
}
namespace overlaycompositor {
using overlaycomposition::Context;
using overlaycomposition::Surface;
constexpr uint64_t World=1;
struct Host {
 Context context;
 Surface world;
 int commits=0,publishes=0;
 Context capture(uintptr_t window,uint32_t pid){return context.window==window&&context.pid==pid?context:Context{};}
 bool touch(uint64_t id,uintptr_t,uint32_t){
  if(id!=World){++sidebarTouches;return true;}
  if(!overlaycomposition::valid(world,context))return false;
  ++touches;return true;
 }
 bool publish(Surface next){
  if(overlaycomposition::valid(next,context)){++publishes;world=std::move(next);}
  return true;
 }
 bool replaceGroupAt(const Context&next,const std::vector<uint64_t>&ids,std::vector<Surface>layers){
  if(next.token!=context.token||!overlaycomposition::groupValid(ids,layers,next))return false;
  ++commits;context=next;world=std::move(layers.front());return true;
 }
 void hide(uint64_t){world={};}
};
static Host&host(){static Host h;return h;}
}
namespace worldrender {
struct Frame {
 uint32_t pid=0,match=0,tick=0;
 int w=80,h=60,clientW=1024,clientH=768;
 std::vector<uint32_t> pixels=std::vector<uint32_t>(w*h,0xff0000ff);
 overlaycompositor::Context context;
 POINT relative{30,30};
 uint64_t projection=0;
 worldpresentation::ScrollGeometry scroll;
};
static std::shared_ptr<const Frame> displayed,legacyPixels;
static int displayedCameraX=0,displayedCameraY=0;
static overlaycomposition::Rect legacyBounds{};
static void recordPresented(const std::shared_ptr<const Frame>&){}
static void invalidate(){overlaycompositor::host().hide(overlaycompositor::World);displayed.reset();legacyPixels.reset();}
}
namespace minimap {static void hide(){}static void hidePrimary(){}
static void update(POINT,const RECT&,const external::display::State&s,const nativeviewhost::Transform&,nativeviewhost::PaintView&){if(!s.visible())std::abort();++minimapUpdates;}}
namespace watchwindows {static void hide(){}static void hidePrimary(){}static void update(POINT,const RECT&,bool){}}
static void hideEmptyUnitPanel(){}
static bool unitPanelDisplayConfirmedEmpty(DWORD){return false;}
static void hideWorldOverlay(){++worldHides;legacyVisible=false;overlaycompositor::host().hide(overlaycompositor::World);}
static void hideSidebarOverlay(){}
static void hideAircraftButton(){}
static void hideConstruction(){}
static void clearPassengerDisplay(){}
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
'''
cases = r'''
using external::display::current;
using overlaycomposition::Rect;
static void ready(DWORD tick){
 clockNow=tick;informationStatus=1;current={true,1,0,0};externalProjectionHeld=false;snap.match=match;paint();
}
static void setFrame(bool unified,bool scroll){
 auto&compositor=overlaycompositor::host();
 compositor.context=unified?overlaycompositor::Context{17,uintptr_t(game),pid,match,1024,768}:overlaycompositor::Context{};
 renderupgrade::informationContext=compositor.context;
 auto frame=std::make_shared<worldrender::Frame>();frame->pid=pid;frame->match=snap.match;frame->tick=clockNow;
 frame->context=compositor.context;
 if(scroll)frame->scroll={{10,20,120,95},1.25,1.5};
 worldrender::displayed=frame;worldrender::displayedCameraX=worldrender::displayedCameraY=0;
 compositor.world={overlaycompositor::World,10,compositor.context,{30,30,80,60},true,255,
                   std::shared_ptr<const std::vector<uint32_t>>(frame,&frame->pixels)};
 legacyVisible=!unified;liveCameraX=liveCameraY=0;
}
int main(){
 ready(1000);CHECK(updates==1&&stops==0&&legacyContinued==1);
 const auto initialHides=worldHides;
 setFrame(true,false);
 // Failed information keeps existing pixels and disables panel controls.
 informationStatus=0;clockNow+=15;panelMagnetronReceipt=9;paint();
 CHECK(updates==2&&legacyContinued==1&&worldHides==initialHides&&touches==1&&panelMisses==1&&!panelMagnetronReceipt);
 current={false,0,0,0};clockNow+=15;paint();
 CHECK(updates==3&&!received.readable&&legacyContinued==1&&touches==2);
 clockNow=1549;paint();CHECK(touches==3);
 clockNow=1550;paint();CHECK(worldHides==initialHides+1&&!worldrender::displayed);
 ready(1600);setFrame(true,false);current={true,1,1,0};++clockNow;paint();
 CHECK(worldHides==initialHides+2&&!worldrender::displayed);
 // A verified sample cannot authorize a new connection, match, extent, or input context.
 ready(1700);informationStatus=0;++pid;++clockNow;paint();CHECK(worldHides==initialHides+3);
 ready(1710);informationStatus=0;++match;++clockNow;paint();CHECK(worldHides==initialHides+4);
 ready(1720);informationStatus=0;++snap.width;++clockNow;paint();CHECK(worldHides==initialHides+5);
 ready(1730);informationStatus=0;foreground=false;++clockNow;paint();CHECK(worldHides==initialHides+6);
 foreground=true;ready(1740);informationStatus=0;snap.chat=true;++clockNow;paint();CHECK(worldHides==initialHides+7);snap.chat=false;
 ready(0xfffffff0u);informationStatus=0;clockNow=533;paint();CHECK(worldHides==initialHides+7);
 clockNow=534;paint();CHECK(worldHides==initialHides+8);
 int samples=informationSamples;enabled=false;++clockNow;paint();CHECK(informationSamples==samples&&worldHides==initialHides+9);
 // Hotkeys, lanes, hover and input share a good 8ms observation.
 enabled=foreground=true;snap.renderStatus=1;current={true,1,0,0};clockNow=2000;
 unsigned probes=external::display::probes;
 CHECK(constructionDisplayFresh()&&external::display::probes==probes+1);
 for(int n=0;n<100;++n)CHECK(constructionDisplayVisible()&&constructionDisplayFresh());
 CHECK(external::display::probes==probes+1);
 clockNow+=7;CHECK(constructionDisplayFresh()&&external::display::probes==probes+1);
 clockNow++;CHECK(constructionDisplayFresh()&&external::display::probes==probes+2);
 ++match;CHECK(constructionDisplayFresh()&&external::display::probes==probes+3);
 snap.renderStatus=0;CHECK(!constructionDisplayFresh()&&constructionDisplayVisible());
 const DWORD lastReady=clockNow;
 current={false,0,0,0};clockNow=lastReady+549;CHECK(!constructionDisplayFresh()&&constructionDisplayVisible());
 clockNow=lastReady+550;CHECK(!constructionDisplayVisible());
 snap.renderStatus=1;current={true,1,0,0};clockNow++;CHECK(constructionDisplayFresh());
 current={true,1,1,0};RECT client{0,0,1024,768};
 CHECK(passiveDisplayState(current,client)==overlaydisplay::State::Hidden&&!constructionDisplayVisible());
 auto&compositor=overlaycompositor::host();
 ready(3000);setFrame(true,true);
 auto pixels=compositor.world.pixels;
 renderupgrade::informationContext.cameraX=30;renderupgrade::informationContext.cameraY=-8;
 const int hidden=worldHides,sideTouches=sidebarTouches;
 const auto legacyAdmitted=legacyContinued;
 const int priorMap=minimapUpdates,priorWatch=watchUpdates;
 externalProjectionHeld=true;clockNow+=20;paint();
 CHECK(minimapUpdates==priorMap+1&&watchUpdates==priorWatch+1);
 CHECK(compositor.commits==1&&compositor.context.cameraX==30&&compositor.context.cameraY==-8);
 CHECK((compositor.world.rect==Rect{-8,42,80,60})&&compositor.world.clip==worldrender::displayed->scroll.clip);
 CHECK(compositor.world.pixels==pixels&&legacyContinued==legacyAdmitted&&sidebarTouches==sideTouches+1&&worldHides==hidden);
 // Repeated translation measures displacement and age from the original image.
 renderupgrade::informationContext.cameraX=20;clockNow+=20;paint();
 CHECK(compositor.commits==2&&compositor.world.rect.x==5&&compositor.world.pixels==pixels);
 renderupgrade::informationContext.cameraX=25;clockNow=3120;paint();CHECK(!compositor.world.pixels&&worldHides==hidden+1);
 // Fixed-position HUD shares the grace at a stationary camera and is never translated.
 ready(3200);setFrame(true,false);
 renderupgrade::informationContext.cameraX=25;externalProjectionHeld=true;++clockNow;paint();
 CHECK(!compositor.world.pixels&&worldHides==hidden+2&&compositor.commits==2);
 // The HD scene dominates the HUD camera when its completed image lags the requested view.
 ready(3300);setFrame(true,true);renderUpgradeEnabled=true;
 compositor.context.cameraX=20;renderupgrade::informationContext.cameraX=40;
 externalProjectionHeld=true;++clockNow;paint();
 CHECK(compositor.publishes==1&&compositor.world.context.cameraX==20&&compositor.world.rect.x==5);
 renderUpgradeEnabled=false;
 // Legacy bitmap presentation moves and crops the same buffer instead of repainting.
 ready(3400);setFrame(false,true);liveCameraX=30;liveCameraY=-8;
 externalProjectionHeld=true;++clockNow;paint();
 CHECK(legacyUploads==1&&legacyVisible&&legacySource.x==18&&legacySource.y==0);
 CHECK(legacyDestination.x==20&&legacyDestination.y==62&&legacySize.w==62&&legacySize.h==60);
 // A different compositor identity rejects even fresh old-world pixels.
 ready(3500);setFrame(true,true);++compositor.context.token;renderupgrade::informationContext=compositor.context;
 externalProjectionHeld=true;++clockNow;paint();CHECK(!compositor.world.pixels&&compositor.commits==2);
 const int hiddenMap=minimapUpdates,hiddenWatch=watchUpdates;
 current={true,1,1,0};++clockNow;paint();
 CHECK(minimapUpdates==hiddenMap&&watchUpdates==hiddenWatch);
 std::puts("PASS paint gate: independent map/watch consumers, display-only grace, same-pixel scrolling, viewport crop, fixed HUD, HD camera, legacy fallback, and stale context rejection");
}
'''

with tempfile.TemporaryDirectory(prefix='render-presentation-gate-') as tmp:
    root = Path(tmp)
    cpp, exe = root / 'gate.cpp', root / 'gate'
    cpp.write_text(fixture + lease + 'namespace worldrender {\n' + hold + '\n}\n' + paint + cases, 'utf-8')
    subprocess.run(['g++', '-std=c++17', '-O2', '-I', str(source_root), str(cpp), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
