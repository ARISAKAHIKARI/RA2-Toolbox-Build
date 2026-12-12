#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <vector>
namespace overlaystack {
// The opaque replacement scene is a background, including its shared host
// HWND. Every information/interaction window must remain above that backdrop.
enum class Layer:int {FastMap=4,RenderUpgrade=5,World=10,Statistics=20,StatisticsControl=21,UnitPanel=22,Minimap=30,Watch=40,Aircraft=50,Construction=60,Diagnostics=80,Cursor=100};
struct Entry {HWND window=nullptr;Layer layer=Layer::World;};
inline std::mutex mutex;
inline std::vector<Entry> entries;
inline bool own(HWND w){DWORD process=0;return w&&IsWindow(w)&&GetWindowThreadProcessId(w,&process)&&process==GetCurrentProcessId();}
inline bool opaque(Layer l){return l==Layer::Minimap||l==Layer::Watch||l==Layer::Construction;}
inline bool otherOwner(HWND w){DWORD thread=GetWindowThreadProcessId(w,nullptr);return thread&&thread!=GetCurrentThreadId();}
inline UINT ownerFlags(HWND w,UINT flags){return otherOwner(w)?flags|SWP_ASYNCWINDOWPOS:flags;}
inline bool anchored(HWND window,HWND anchor){
 return (GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_TOPMOST)&&
  (anchor==HWND_TOPMOST?GetTopWindow(nullptr)==window:GetWindow(window,GW_HWNDPREV)==anchor);
}
inline HWND above(HWND window,Layer layer){
 std::lock_guard<std::mutex> lock(mutex);
 entries.erase(std::remove_if(entries.begin(),entries.end(),[](const Entry&e){return !own(e.window);}),entries.end());
 auto found=std::find_if(entries.begin(),entries.end(),[&](const Entry&e){return e.window==window;});
 if(found==entries.end())entries.push_back({window,layer});else found->layer=layer;
 HWND anchor=HWND_TOPMOST;int priority=1000000;
 for(const auto&e:entries)if(e.window!=window&&IsWindowVisible(e.window)){
  int p=int(e.layer);bool higher=p>int(layer)||(p==int(layer)&&uintptr_t(e.window)>uintptr_t(window));
  if(higher&&(p<priority||(p==priority&&uintptr_t(e.window)<uintptr_t(anchor)))){priority=p;anchor=e.window;}
 }
 return anchor;
}
// A fullscreen game can promote itself above the entire group while every
// overlay retains WS_VISIBLE. Inserting behind a stale higher-layer anchor
// cannot recover that group, even when each owner repeats its usual repair.
// Check the actual desktop order and restore only the already-visible group.
inline std::atomic_flag repairing=ATOMIC_FLAG_INIT;
inline DWORD checkedAt=0;inline HWND checkedForeground=nullptr;inline bool checked=false;
inline BOOL keepAbove(HWND foreground,bool force=false,bool passive=false){
 if(!foreground||!IsWindow(foreground)||repairing.test_and_set())return TRUE;
 struct Release{~Release(){repairing.clear();}} release;
 HWND root=GetAncestor(foreground,GA_ROOT);if(root)foreground=root;
 // Passive frame submissions do not owe a desktop Z-order traversal.
 // All overlay producers share this deadline, not one timer per window.
 const DWORD now=GetTickCount();
 if(passive&&!force&&checked&&foreground==checkedForeground&&DWORD(now-checkedAt)<250)return TRUE;
 std::vector<Entry> visible;
 {std::lock_guard<std::mutex> lock(mutex);for(const auto&e:entries)if(own(e.window)&&IsWindowVisible(e.window))visible.push_back(e);}
 if(visible.empty()||std::any_of(visible.begin(),visible.end(),[&](const Entry&e){return e.window==foreground;}))return TRUE;
 std::sort(visible.begin(),visible.end(),[](const Entry&a,const Entry&b){return a.layer!=b.layer?int(a.layer)>int(b.layer):uintptr_t(a.window)>uintptr_t(b.window);});
 // Hidden/system topmost HWNDs may remain above a game which has just covered
 // our entire group. Absolute desktop-top identity cannot validate the cache.
 // Instead prove that EVERY visible member is still above this foreground.
 // A healthy contiguous group takes one hop per member; only the periodic
 // audit or an obscured/changed group needs the full desktop scan and repair.
 if(!force&&checked&&foreground==checkedForeground&&DWORD(now-checkedAt)<250&&visible.size()<=64){
  const uint64_t complete=visible.size()==64?~uint64_t(0):(uint64_t(1)<<visible.size())-1;uint64_t seen=0;int checkedWindows=0;size_t previous=visible.size();bool ordered=true;
  for(HWND w=GetWindow(foreground,GW_HWNDPREV);w&&checkedWindows++<4096;w=GetWindow(w,GW_HWNDPREV)){
   for(size_t n=0;n<visible.size();++n)if(visible[n].window==w){if(n>=previous)ordered=false;previous=n;seen|=uint64_t(1)<<n;}
   if(seen==complete){if(ordered)return TRUE;break;}
  }
 }
 checked=true;checkedAt=now;checkedForeground=foreground;
 bool behind=false,obscured=false,ordered=true;int scanned=0;size_t previous=0;bool found=false;
 for(HWND w=GetTopWindow(nullptr);w&&scanned++<4096;w=GetWindow(w,GW_HWNDNEXT)){
  if(w==foreground){behind=true;continue;}
  for(size_t n=0;n<visible.size();++n)if(visible[n].window==w){if(behind)obscured=true;if(found&&n<=previous)ordered=false;previous=n;found=true;break;}
 }
 if(!obscured&&ordered)return TRUE;
 // Keep all User32 callbacks outside the registry mutex. Real Windows rejected
 // deferred repairs even with one UI owner. Individual calls preserve the
 // same highest-to-lowest anchor chain without relying on deferred support.
 // Cross-owner User32 positioning is asynchronous. Otherwise the compositor
 // can wait for a UI owner which is itself joining the compositor at shutdown.
 // No SHOWWINDOW flag can revive a hidden panel. An asynchronously queued
 // higher anchor must finish before lower members are placed behind it; the
 // next producer iteration observes completion and continues the same chain.
 constexpr UINT flags=SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_NOSENDCHANGING;
 HWND anchor=HWND_TOPMOST;
 for(const auto&e:visible)if(own(e.window)&&IsWindowVisible(e.window)){
  if(!anchored(e.window,anchor)){
   if(!SetWindowPos(e.window,anchor,0,0,0,0,ownerFlags(e.window,flags)))return FALSE;
   if(otherOwner(e.window)&&!anchored(e.window,anchor))return TRUE;
  }
  anchor=e.window;
 }
 return TRUE;
}
inline BOOL keepAbovePassive(HWND foreground){return keepAbove(foreground,false,true);}
// Normal placement changes only the requesting owner's geometry. Visibility
// and foreground eligibility remain the caller's responsibility.
inline BOOL place(HWND window,Layer layer,int x,int y,int w,int h,UINT flags){
 if(!own(window))return FALSE;HWND anchor=above(window,layer);
 // Static panels and keepalives should not repeatedly trigger User32 position
 // callbacks or discard their painted content. Only skip a request whose real
 // geometry, visibility, topmost state and immediate layer anchor agree.
 const bool ordered=anchored(window,anchor);
 RECT current{};const bool geometry=GetWindowRect(window,&current)&&
  ((flags&SWP_NOMOVE)||(current.left==x&&current.top==y))&&
  ((flags&SWP_NOSIZE)||(current.right-current.left==w&&current.bottom-current.top==h));
 constexpr UINT ordinary=SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_NOOWNERZORDER|SWP_NOSENDCHANGING|SWP_NOCOPYBITS;
 if(!(flags&~ordinary)&&ordered&&geometry&&IsWindowVisible(window))return keepAbovePassive(GetForegroundWindow());
 // A successful foreign-owner request means queued, not synchronously applied.
 if(!SetWindowPos(window,anchor,x,y,w,h,ownerFlags(window,(flags&~SWP_NOZORDER)|SWP_NOACTIVATE|SWP_NOOWNERZORDER)))return FALSE;
 return keepAbove(GetForegroundWindow(),!ordered,true);
}
inline void forget(HWND window){
 std::lock_guard<std::mutex> lock(mutex);
 entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const Entry&e){return e.window==window;}),entries.end());
}
inline std::vector<RECT> opaqueBoxes(HWND game,int logicalW,int logicalH){
 std::vector<Entry> snapshot;{std::lock_guard<std::mutex> lock(mutex);snapshot=entries;}
 std::vector<RECT> boxes;RECT client{};POINT origin{};if(!GetClientRect(game,&client)||client.right<=0||client.bottom<=0||logicalW<=0||logicalH<=0||!ClientToScreen(game,&origin))return boxes;
 for(const auto&e:snapshot){RECT r{};if(!opaque(e.layer)||!own(e.window)||!IsWindowVisible(e.window)||!GetWindowRect(e.window,&r))continue;
  RECT b{LONG((int64_t(r.left)-origin.x)*logicalW/client.right)-1,LONG((int64_t(r.top)-origin.y)*logicalH/client.bottom)-1,
   LONG((int64_t(r.right)-origin.x)*logicalW/client.right)+1,LONG((int64_t(r.bottom)-origin.y)*logicalH/client.bottom)+1};
  b.left=std::max<LONG>(0,b.left);b.top=std::max<LONG>(0,b.top);b.right=std::min<LONG>(logicalW,b.right);b.bottom=std::min<LONG>(logicalH,b.bottom);
  if(b.right>b.left&&b.bottom>b.top)boxes.push_back(b);
 }
 return boxes;
}
}
