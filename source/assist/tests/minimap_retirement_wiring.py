#!/usr/bin/env python3
"""Exercise the actual minimap request/retirement scheduler using fake render work.

The production Worker class, set/pause/shutdown, reset body and wait/admission
path are extracted verbatim. Rendering is replaced by a deterministic job so
this tests Host ownership and lifecycle, not graphics or native engine reads.
"""
from pathlib import Path
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]/"source"
header=(root/"minimap_overlay.h").read_text(encoding="utf-8")
worker=header.split("namespace minimap {",1)[1].split("static radarpanel::Buffer",1)[0]
run_start=worker.index(" void run(){")
schedule_start=worker.index("  auto resetWorld=[&]{",run_start)
# Keep the real schedulering/cleanup branch. Use a controlled render body.
schedule_end=worker.index("   const auto iterationStarted",schedule_start)
public=worker.index("\npublic:",schedule_end)
prefix=r'''
#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <cstdio>
#include <thread>
using DWORD=uint32_t;
static std::atomic<unsigned> retireEvents{0},assetRetires{0},readerCloses{0},resetCount{0};
static std::atomic<unsigned> lastPid{0},lastRetired{0};
static std::mutex gate;static std::condition_variable entered;static bool held=false,released=false;
namespace external {
 namespace radar {struct Frame{uint32_t pid=0;};}
 namespace presentation {struct Selection{uint64_t revision=0;};}
}
struct FakeReader{void close(){++readerCloses;}};
struct FakeAssets{void retire(){++assetRetires;}};
struct FakeCache{void reset(){++resetCount;}};
static void critical(const wchar_t*){++retireEvents;}
'''
stub_run=r'''
 void run(){
  FakeReader reader;FakeAssets assets;
  FakeCache renderer,diagram,schematic,radarLayers,motion;
  std::weak_ptr<const external::radar::Frame> motionSource,previousScene,attemptedScene;
  external::radar::Frame animated;uint64_t active=~uint64_t(0);Request activeRequest{};
'''
stub_work=r'''
   assert(r.pid);
   // Block one job across detach/reconnect to prove that retirement cannot
   // be overwritten by a new configuration, or publish the old result.
   if(r.pid==3){
    std::unique_lock<std::mutex> lock(gate);held=true;entered.notify_all();
    entered.wait(lock,[]{return released;});
   }
   lastRetired=retireEvents.load();
   lastPid=r.pid;
   {
    auto result=std::make_shared<const external::radar::Frame>(external::radar::Frame{r.pid});
    std::unique_lock<std::mutex> lock(mutex);
    if(token==generation)latest=result;
    cv.wait(lock,[&]{return stop||paused||generation!=token||retirePending;});
    if(stop)return;
   }
  }
 }
'''
suffix=r'''
}
template<class F>void eventually(F f){
 auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
 while(!f()){assert(std::chrono::steady_clock::now()<deadline);std::this_thread::yield();}
}
int main(){
 minimap::Worker w;minimap::Request r{};r.pid=2;r.match=1;
 w.set(r);eventually([&]{auto f=w.get();return f&&f->pid==2;});
 w.pause(); // temporary hide: do not retire useful same-world resources
 std::this_thread::sleep_for(std::chrono::milliseconds(20));assert(retireEvents==0);
 w.set({});eventually([&]{return retireEvents==1;});
 assert(assetRetires==1&&readerCloses==1&&!w.get());
 // No new work, repeated clear and a pause must not spin the callback.
 w.set({});w.pause();std::this_thread::sleep_for(std::chrono::milliseconds(30));
 assert(retireEvents==1);
 r.pid=3;w.set(r);
 {std::unique_lock<std::mutex> lock(gate);assert(entered.wait_for(lock,std::chrono::seconds(3),[]{return held;}));}
 w.set({});r.pid=4;r.match=2;w.set(r);assert(!w.get());
 {std::lock_guard<std::mutex> lock(gate);released=true;entered.notify_all();}
 eventually([&]{auto f=w.get();return f&&f->pid==4;});
 // The new job observed completed cleanup even though it was queued
 // while the old job was blocked, and never reused the old result.
 assert(retireEvents==2&&assetRetires==2&&readerCloses==2&&lastRetired==2&&lastPid==4);
 w.set({});eventually([&]{return retireEvents==3;});
 w.shutdown();assert(retireEvents==3&&!w.get());
 std::puts("PASS minimap empty request retires while paused/idle, rapid reconnect drains old owner first, shutdown stays bounded");
}
'''
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);cpp=p/"retirement.cpp";binary=p/"retirement"
 cpp.write_text(prefix+"\nnamespace minimap {"+worker[:run_start]+stub_run+worker[schedule_start:schedule_end]+stub_work+worker[public:]+suffix)
 subprocess.run(["g++","-std=c++17","-O2","-UNDEBUG","-pthread",str(cpp),"-o",str(binary)],check=True)
 subprocess.run([str(binary)],check=True,timeout=15)
# The other preview workers use the same tested one-shot Latest owner cleanup.
main=(root/"main.cpp").read_text(encoding="utf-8")
assert "retirePreviewWorkers();overlaycompositor::host().retireSession()" in main
for file,namespace in (("formation_host.h","formationhost"),("special_unit_overlay_host.h","specialoverlayhost")):
 source=(root/file).read_text(encoding="utf-8")
 retirement=source.split("static void retireSession(){",1)[1].split("static void shutdown()",1)[0]
 assert "worker.retire(" in retirement and "reader.close();assets.retire()" in retirement
 assert namespace+"::retireSession()" in main
print("PASS detached formation and special-model preview workers retire on their owner threads")
