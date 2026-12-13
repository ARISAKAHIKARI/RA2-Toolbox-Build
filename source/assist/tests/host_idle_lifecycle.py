#!/usr/bin/env python3
"""Run production one-shot hide and paint scheduling code with fake Win32."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1] / "source"
def function(file, signature):
    src = (root / file).read_text(encoding="utf-8")
    start = src.index(signature)
    begin = src.index("{", start)
    depth = 0
    for at in range(begin, len(src)):
        if src[at] == "{":
            depth += 1
        elif src[at] == "}":
            depth -= 1
            if not depth:
                return src[start:at+1]
    raise AssertionError(signature)

stub = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <memory>
#include <vector>
using HWND=int;using LONG=long;using UINT=unsigned;
constexpr int SW_HIDE=0;static HWND ui=1,aircraftButton=2;
struct Box{};static Box aircraftButtonBox;
bool visible[4]{};unsigned hideCalls=0,posts=0;
static bool IsWindowVisible(HWND h){return visible[h];}
static void ShowWindow(HWND h,int){++hideCalls;visible[h]=false;}
static bool postOK=true;static volatile LONG framePending=0;
static constexpr UINT FrameMessage=101;
static LONG InterlockedCompareExchange(volatile LONG* p,LONG next,LONG expected){auto old=*p;if(old==expected)*p=next;return old;}
static LONG InterlockedExchange(volatile LONG* p,LONG next){auto old=*p;*p=next;return old;}
static bool PostMessageW(HWND,UINT msg,int,int){assert(msg==FrameMessage);++posts;return postOK;}

struct Clearable {unsigned clears=0;void clear(){++clears;}};
struct Worker {unsigned invalidations=0;void invalidate(){++invalidations;}};
namespace overlaycompositor {
 constexpr uint64_t RenderUpgrade=1;
 struct Host {
  unsigned groups=0,hides=0;
  void replaceGroup(const std::vector<uint64_t>&,std::initializer_list<int>){++groups;}
  void hide(uint64_t){++hides;}
 }; static Host& host(){static Host h;return h;}
}
'''
feedback = r'''
namespace feedback {
 constexpr uint64_t SelectionLayer=2,CursorLayer=3,MessageLayer=4,TimerLayer=5,StatusLayer=6,RallyLayer=7,PlanningHighlightLayer=8;
 static Worker localUI;
 static bool live=false,nativeLeaseUnsafe=false;
 static Clearable cursorCache,foundationStencil,oldPrimitives,oldStrokes;
 static std::shared_ptr<int> selectionPixels,nativeCutouts;
 static Box selectionBounds;
'''
sidebar = r'''
namespace sidebarhud {
 static Worker worker;
 static uint64_t generation=1;static int submittedFrame=-1;static unsigned submittedFlags=0;
 constexpr uint64_t Layer=24;
'''
render = r'''
namespace renderupgrade {
 static bool active=false;
 static uint64_t generation=1,imageToken=0;
 static std::vector<int> patchMasks;
 static Worker worker,samplingWorker;
 struct Lease {std::shared_ptr<int> value;unsigned resets=0;auto frame(){return value;}void reset(){value.reset();++resets;}};
 static Lease groupLease;
'''
test = r'''
int main(){
 for(int i=0;i<10000;++i){hideAircraftButton();feedback::hide();sidebarhud::stop();renderupgrade::suspendScene();postDisplayFrame();}
 assert(!hideCalls&&posts==1&&framePending==1&&feedback::localUI.invalidations==0&&sidebarhud::worker.invalidations==0&&renderupgrade::worker.invalidations==0);
 assert(!overlaycompositor::host().groups&&!overlaycompositor::host().hides);
 // One real visibility edge and a posted-paint failure/recovery.
 visible[2]=true;hideAircraftButton();hideAircraftButton();assert(hideCalls==1);
 InterlockedExchange(&framePending,0);postOK=false;postDisplayFrame();assert(framePending==0&&posts==2);
 postOK=true;postDisplayFrame();assert(posts==3&&framePending==1);
 // Real work is invalidated exactly once, and a later activation can again
 // be retired. A retained camera group cannot survive the hide.
 for(unsigned cycle=1;cycle<=2;++cycle){
  feedback::live=true;feedback::nativeCutouts=std::make_shared<int>(1);feedback::nativeLeaseUnsafe=true;
  sidebarhud::submittedFlags=1;sidebarhud::submittedFrame=1;
  renderupgrade::active=true;renderupgrade::imageToken=2;renderupgrade::groupLease.value=std::make_shared<int>(1);
  for(int i=0;i<10000;++i){renderupgrade::suspendScene();sidebarhud::stop();feedback::hide();}
  assert(!feedback::live&&!feedback::nativeCutouts&&!feedback::nativeLeaseUnsafe);
  assert(feedback::localUI.invalidations==cycle&&sidebarhud::worker.invalidations==cycle);
  assert(renderupgrade::worker.invalidations==cycle&&renderupgrade::samplingWorker.invalidations==cycle&&!renderupgrade::groupLease.frame());
  assert(overlaycompositor::host().groups==cycle);
 }
 std::puts("PASS 10000 idle passes cause zero cleanup/mutation work; posted frame coalesces; hide/re-activate retires each owner once");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    cpp = Path(tmp) / "idle.cpp"
    binary = Path(tmp) / "idle"
    cpp.write_text(stub + function("frame_clock.h", "static void postDisplayFrame()") +
        function("aircraft_indicator.h", "static void hideAircraftButton()") +
        feedback + function("render_feedback_host.h", "static void hide()") + "}\n" +
        sidebar + function("sidebar_indicator_host.h", "static void stop()") + "}\n" +
        render + function("render_upgrade_host.h", "static void suspendScene()") + "}\n" + test)
    subprocess.run(["g++", "-std=c++17", "-O2", "-UNDEBUG", str(cpp), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
main = (root / "main.cpp").read_text(encoding="utf-8")
poll = function("main.cpp", "static void pollOverlayVisibility()")
assert "postDisplayFrame();" in poll and "paint();" not in poll
assert "L\"host-control-detail\"" in main
assert "sidebarhud::retireSession();" in function("render_upgrade_host.h","static void retireSession()")
assert "sampledSource.reset()" in function("sidebar_indicator_host.h","static void retireSession()")
print("PASS control callback no longer draws synchronously; settings substage diagnostics and sidebar retirement wired")
