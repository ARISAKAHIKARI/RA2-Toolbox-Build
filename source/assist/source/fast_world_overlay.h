#pragma once
#include "fast_world_geometry.h"
#include "fast_world_retained_visual.h"
#include "../../shared/source/world_frame_transport.h"
#include "../../shared/source/overlay_compositor.h"
#include "../../shared/source/overlay_dpi.h"
#include "../../shared/source/performance_thread_name_win.h"
#include "../../shared/source/overlay_visibility.h"
#include "../../shared/source/deadline_wake.h"
#include "../../shared/source/viewport_cadence.h"
#include <atomic>

namespace fastworld {
inline bool sameGeometry(const external::mainview::View&a,const external::mainview::View&b){
 return a.scenario==b.scenario&&a.house==b.house&&a.tactical==b.tactical&&a.screenW==b.screenW&&a.screenH==b.screenH&&
  a.x==b.x&&a.y==b.y&&a.width==b.width&&a.height==b.height&&a.transform==b.transform;
}
struct Config {
 HWND game=nullptr;worldframe::Key world{};external::mainview::View view{};
 int width=0,height=0;bool radarOnly=false;
 std::shared_ptr<worldframe::Client> client;int refreshHz=60;
 bool valid()const{return game&&world.match&&view.valid()&&width>0&&height>0&&client;}
 bool same(const Config&b)const{return game==b.game&&world.sameWorld(b.world)&&sameGeometry(view,b.view)&&width==b.width&&height==b.height&&radarOnly==b.radarOnly&&client==b.client;}
};
struct Raster {
 worldframe::Key world{};external::mainview::View view{};int width=0,height=0,sourceX=0,sourceY=0;
 Rect rect{},clip{};CameraOffset scale{};std::shared_ptr<const std::vector<uint32_t>> pixels;
 bool matches(const Config&c)const{return pixels&&rect.w>0&&rect.h>0&&rect.w<=8192&&rect.h<=8192&&
  uint64_t(rect.w)*rect.h<=16*1024*1024&&pixels->size()==size_t(rect.w)*rect.h&&
  world.sameWorld(c.world)&&sameGeometry(view,c.view)&&width==c.width&&height==c.height&&scale.valid();}
};
struct Statistics {uint64_t uploads=0,moves=0,clips=0,misses=0,hides=0,coalesced=0,uploadMaxUs=0,clipMaxUs=0,positionMaxUs=0,visualCommits=0,legacyFallbacks=0,hwndMoves=0,cameraPublications=0,cameraChecks=0,windowChecks=0;int refreshHz=60;uint32_t fallbackStage=0;};
// One independently scheduled, passive HWND for the native game's world
// markers. It reads only the runtime's little viewport publication. The
// asynchronous drawing worker and the unified compositor are not on this
// path; a scroll never imports a world snapshot or rebuilds a bitmap.
class Host {
 std::mutex mutex_;asyncwork::DeadlineWake wake_;std::thread thread_;
 Config config_;Raster raster_;uint64_t epoch_=0,revision_=0;bool stop_=false;
 std::atomic<uint64_t> uploads_{0},moves_{0},clips_{0},misses_{0},hides_{0},coalesced_{0},uploadMaxUs_{0},clipMaxUs_{0},positionMaxUs_{0},visualCommits_{0},legacyFallbacks_{0},hwndMoves_{0},cameraPublications_{0},cameraChecks_{0},windowChecks_{0};
 std::atomic<int> refreshHz_{60};std::atomic<uint32_t> fallbackStage_{0};
 using Clock=std::chrono::steady_clock;
 template<class F>static bool measured(std::atomic<uint64_t>&peak,F fn){
  const auto start=Clock::now();const bool ok=fn();
  const auto us=uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start).count());
  auto prior=peak.load(std::memory_order_relaxed);
  while(prior<us&&!peak.compare_exchange_weak(prior,us,std::memory_order_relaxed)){}
  return ok;
 }
 static LRESULT CALLBACK proc(HWND w,UINT m,WPARAM a,LPARAM b){
  if(m==WM_NCHITTEST)return HTTRANSPARENT;if(m==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
  if(m==WM_ERASEBKGND)return 1;return DefWindowProcW(w,m,a,b);
 }
 static bool region(HWND window,const Placement&p){
  HRGN r=CreateRectRgn(p.region.x,p.region.y,p.region.x+p.region.w,p.region.y+p.region.h);if(!r)return false;
  if(p.hole.w>0&&p.hole.h>0){HRGN h=CreateRectRgn(p.hole.x,p.hole.y,p.hole.x+p.hole.w,p.hole.y+p.hole.h);
   if(!h){DeleteObject(r);return false;}const int combined=CombineRgn(r,r,h,RGN_DIFF);DeleteObject(h);if(combined==ERROR){DeleteObject(r);return false;}}
  if(!SetWindowRgn(window,r,FALSE)){DeleteObject(r);return false;}return true;
 }
 void run(){
  performancethread::name(L"RA2 Host Fast Map");
  WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=proc;wc.lpszClassName=L"RA2FastWorldOverlay";
  RegisterClassW(&wc);
  HWND window=nullptr;
  while(!window){
   window=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TOPMOST,
    wc.lpszClassName,L"",WS_POPUP,0,0,1,1,nullptr,nullptr,wc.hInstance,nullptr);
   if(!window){std::unique_lock<std::mutex> lock(mutex_);wake_.wait_until(lock,std::chrono::steady_clock::now()+std::chrono::milliseconds(250),[&]{return stop_;});if(stop_)return;}
  }
  overlaycompositor::DIB dib;std::shared_ptr<const std::vector<uint32_t>> uploaded;
  RetainedVisual visual;bool compositionAllowed=true,compositionActive=false;Placement fixedClip{};
  Displayed shown;Raster active;UploadCadence cadence;worldframe::CameraObservation camera{};DWORD cameraAt=0;bool cameraValid=false;
  uint64_t epoch=~uint64_t(0),seen=~uint64_t(0);bool repair=false;DWORD orderAt=0,windowAt=0;
  auto hide=[&]{if(shown.visible){ShowWindow(window,SW_HIDE);shown.visible=false;++hides_;}};
  auto reset=[&]{hide();uploaded.reset();active={};cadence={};shown={};camera={};cameraAt=0;cameraValid=false;windowAt=0;dib.clear();visual.reset();fixedClip={};};
  auto fallback=[&](uint32_t stage){fallbackStage_.store(stage,std::memory_order_relaxed);++legacyFallbacks_;reset();compositionAllowed=false;compositionActive=false;
   auto style=GetWindowLongPtrW(window,GWL_EXSTYLE);SetWindowLongPtrW(window,GWL_EXSTYLE,(style&~WS_EX_NOREDIRECTIONBITMAP)|WS_EX_LAYERED);repair=true;};
  auto pump=[&]{
   MSG msg{};while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
    if(msg.message==WM_DISPLAYCHANGE||msg.message==WM_DPICHANGED)repair=true;
    TranslateMessage(&msg);DispatchMessageW(&msg);
   }
  };
  auto next=Clock::now();
  for(;;){
   Config c;Raster r;uint64_t e;
   {std::unique_lock<std::mutex> lock(mutex_);
    if(!stop_){
     if(!config_.valid()||!raster_.pixels){
      if(revision_==seen)wake_.wait_window_until(lock,Clock::time_point::max(),[&]{return stop_||revision_!=seen;},pump);
     }else if(epoch_==epoch){
      const int scheduledRate=config_.refreshHz;
      // New raster publications are coalesced until the presentation deadline.
      // Only a world/config retirement or shutdown may wake this lane early.
      wake_.wait_window_until(lock,next,[&]{return stop_||epoch_!=epoch||config_.refreshHz!=scheduledRate;},pump);
     }
    }
    if(stop_)break;seen=revision_;e=epoch_;c=config_;r=raster_;
   }
   // Geometry is independent of content even on the legacy HWND path.
   // The 30 Hz upload admission below remains unchanged; camera-only
   // SetWindowPos/visual offsets can follow the requested display rate.
   refreshHz_.store(worldframe::viewportcadence::rate(c.refreshHz),std::memory_order_relaxed);
   const auto started=Clock::now();
   next=started+worldframe::viewportcadence::period(c.refreshHz);
   // Never spin immediately through repeated over-budget compositor work.
   // Includes early-continue branches; preserve the longer fault backoff.
   struct Schedule {Clock::time_point&deadline;Clock::time_point started;int rate;
    ~Schedule(){deadline=std::max(deadline,worldframe::viewportcadence::next(started,Clock::now(),rate));}
   } schedule{next,started,c.refreshHz};
   if(e!=epoch){reset();epoch=e;}
   pump();
   if(!c.valid()||!r.matches(c)){hide();continue;}
   try{
    // A confirmed world or UI transition revokes the old raster immediately.
    // A seqlock/try-lock miss only retains the last camera for a bounded gap.
    ++cameraChecks_;worldframe::CameraObservation observed;const auto state=c.client->tryCamera(c.world,observed);const DWORD now=GetTickCount();
    if(state==worldframe::CameraRead::Retired){cameraValid=false;hide();continue;}
    if(state==worldframe::CameraRead::Ready){
     if(!observed.display.visible()||observed.status!=external::mainview::ReadStatus::Ready||!observed.view.valid()||
        !sameGeometry(c.view,observed.view)||(c.radarOnly&&!observed.radarReady)){
      cameraValid=false;hide();continue;
     }
     if(!cameraValid||camera.stamp!=observed.stamp){++cameraPublications_;camera=observed;cameraAt=now;cameraValid=true;}
    }else ++misses_;
    if(!cameraValid||DWORD(now-cameraAt)>=500||!overlayvisibility::visible()){hide();continue;}
    DWORD fg=0;GetWindowThreadProcessId(GetForegroundWindow(),&fg);
    if(fg!=c.world.pid){hide();continue;}
    Rect radar{};
    if(c.radarOnly){const auto a=camera.radar;const auto box=overlaydpi::clientBox({a.x,a.y,a.x+a.w,a.y+a.h},c.view.screenW,c.view.screenH,c.width,c.height);radar={box.left,box.top,box.right-box.left,box.bottom-box.top};}
    // Retain the exact old source origin until a new upload is admitted.
    // Content can change much faster than the game camera. Never let a
    // raster producer flood the layered-window compositor or input queue.
    const bool replacement=!active.matches(c)||active.pixels!=r.pixels;
    if(!replacement||!active.pixels||repair||cadence.due(now))active=r;
    else ++coalesced_;
    r=active;
    const auto p=place(r.rect,r.clip,radar,r.scale,r.sourceX,r.sourceY,camera.view.cameraX,camera.view.cameraY);
    if(!p.visible()){hide();continue;} // retained image may scroll back into the clip
    // Identical camera placement is cheap even at 500 Hz: keep checking
    // foreground/retirement, but only enter USER32 geometry/composition
    // on actual movement, a new image, repair, or the 16ms health check.
    if(!shown.needsWindowCheck(p,r.pixels.get(),now,windowAt,repair))continue;
    ++windowChecks_;windowAt=now;RECT client{};POINT origin{};
    if(!IsWindow(c.game)||IsIconic(c.game)||!GetClientRect(c.game,&client)||client.right!=c.width||client.bottom!=c.height||!ClientToScreen(c.game,&origin)){hide();continue;}
    // Preferred path: fixed client-sized HWND, static client-space region and
    // retained content. Only the visual offset changes on a camera-only tick.
    if(compositionAllowed){
     {std::lock_guard<std::mutex> lock(mutex_);if(stop_||epoch_!=e)continue;}
     if(!compositionActive){
      const auto style=GetWindowLongPtrW(window,GWL_EXSTYLE);
      // Keep layered + transparent for cross-process mouse passthrough;
      // NOREDIRECTIONBITMAP avoids the redundant GDI redirection surface.
      SetLastError(0);
      if(!SetWindowLongPtrW(window,GWL_EXSTYLE,style|WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOREDIRECTIONBITMAP)&&GetLastError()){fallback(1);continue;}
      compositionActive=true;
     }
     if(!visual.initialize(window)){fallback(2);continue;}
     const Rect viewport=overlaycomposition::intersection(r.clip,{0,0,c.width,c.height});
     const Placement clip{{},viewport,overlaycomposition::intersection(viewport,radar)};
     if(!clip.visible()||clip.hole==clip.region){hide();continue;}
     const bool uploadVisual=shown.upload(r.pixels.get())||repair;
     const bool translateVisual=shown.geometry.image!=p.image||uploadVisual;
     const bool clipChanged=fixedClip.region!=clip.region||fixedClip.hole!=clip.hole||repair;
     if(clipChanged){
      if(!measured(clipMaxUs_,[&]{return region(window,clip);})){fallback(3);continue;}
      fixedClip=clip;++clips_;
     }
     if(uploadVisual&&!measured(uploadMaxUs_,[&]{return visual.upload(r.rect.w,r.rect.h,r.pixels->data());})){fallback(4);continue;}
     if(translateVisual){
      if(!measured(positionMaxUs_,[&]{return visual.translate(p.image.x,p.image.y)&&visual.commit();})){fallback(5);continue;}
      ++visualCommits_;if(!uploadVisual)++moves_;
     }
     if(uploadVisual){uploaded=r.pixels;shown.pixels=uploaded.get();cadence.committed(now);++uploads_;}
     if(!shown.visible||repair||shown.originX!=origin.x||shown.originY!=origin.y){
      if(!measured(positionMaxUs_,[&]{return overlaystack::place(window,overlaystack::Layer::FastMap,origin.x,origin.y,c.width,c.height,SWP_NOACTIVATE|SWP_SHOWWINDOW)!=0;})){fallback(6);continue;}
      ++hwndMoves_;orderAt=now;
     }
     if(!orderAt||DWORD(now-orderAt)>=250){overlaystack::keepAbovePassive(GetForegroundWindow());orderAt=now;}
     shown.geometry=p;shown.originX=origin.x;shown.originY=origin.y;shown.visible=true;repair=false;
     bool retired=false;{std::lock_guard<std::mutex> lock(mutex_);retired=epoch_!=e||stop_;}if(retired)hide();
     continue;
    }
    const bool upload=shown.upload(r.pixels.get())||repair;
    const bool recut=shown.recut(p)||repair;
    const bool reposition=shown.move(p,origin.x,origin.y);
    // Never apply an old-world upload/position after a newer configuration.
    {std::lock_guard<std::mutex> lock(mutex_);if(stop_||epoch_!=e)continue;}
    POINT destination{origin.x+p.image.x,origin.y+p.image.y};
    if(upload){
     if(!dib.resize(r.rect.w,r.rect.h)){hide();continue;}
     std::memcpy(dib.bits,r.pixels->data(),r.pixels->size()*sizeof(uint32_t));
     SIZE size{r.rect.w,r.rect.h};POINT zero{};BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
     if(!measured(uploadMaxUs_,[&]{return UpdateLayeredWindow(window,nullptr,&destination,&size,dib.dc,&zero,0,&blend,ULW_ALPHA)!=0;})){repair=true;hide();continue;}
     uploaded=r.pixels;shown.pixels=uploaded.get();cadence.committed(now);++uploads_;
    }
    if(recut||!shown.visible){if(!measured(clipMaxUs_,[&]{return region(window,p);})){repair=true;hide();continue;}++clips_;}
    if(!shown.visible||repair){
     // Registration/recovery is infrequent. UpdateLayeredWindow has already
     // placed the bitmap; do not issue a second geometry change for it.
     if(!measured(positionMaxUs_,[&]{return overlaystack::place(window,overlaystack::Layer::FastMap,destination.x,destination.y,r.rect.w,r.rect.h,SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW|(upload?SWP_NOMOVE:0))!=0;})){repair=true;hide();continue;}
     ++hwndMoves_;orderAt=now;
    }else if(reposition&&!upload){
     // Camera-only translation does not touch the overlay registry, other
     // HWND owners, foreground ordering, bitmap bytes, or window size.
     if(!measured(positionMaxUs_,[&]{return SetWindowPos(window,nullptr,destination.x,destination.y,0,0,
       SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_NOSENDCHANGING)!=0;})){repair=true;hide();continue;}
     ++moves_;++hwndMoves_;
    }
    if(!orderAt||DWORD(now-orderAt)>=250){overlaystack::keepAbovePassive(GetForegroundWindow());orderAt=now;}
    shown.geometry=p;shown.originX=origin.x;shown.originY=origin.y;shown.visible=true;repair=false;
    bool retired=false;{std::lock_guard<std::mutex> lock(mutex_);retired=epoch_!=e||stop_;}if(retired)hide();
   }catch(...){reset();repair=true;next=Clock::now()+std::chrono::milliseconds(100);}
  }
  hide();visual.reset();overlaystack::forget(window);DestroyWindow(window);
 }
public:
 ~Host(){shutdown();}
 void configure(Config c){
  std::lock_guard<std::mutex> lock(mutex_);if(stop_)return;
  if(config_.same(c)){
   if(config_.refreshHz!=c.refreshHz){config_.refreshHz=c.refreshHz;++revision_;wake_.notify_one();}
   return;
  }
  config_=std::move(c);raster_={};++epoch_;++revision_;wake_.notify_one();
 }
 void publish(Raster r){
  std::lock_guard<std::mutex> lock(mutex_);if(stop_||!config_.valid()||!r.matches(config_))return;
  if(raster_.pixels==r.pixels&&raster_.rect==r.rect&&raster_.clip==r.clip&&raster_.sourceX==r.sourceX&&raster_.sourceY==r.sourceY&&raster_.scale==r.scale)return;
  raster_=std::move(r);++revision_;if(!thread_.joinable())thread_=std::thread([this]{run();});wake_.notify_one();
 }
 void hide(){std::lock_guard<std::mutex> lock(mutex_);if(!config_.game&&!raster_.pixels)return;config_={};raster_={};++epoch_;++revision_;wake_.notify_one();}
 Statistics stats()const{return {uploads_.load(),moves_.load(),clips_.load(),misses_.load(),hides_.load(),coalesced_.load(),uploadMaxUs_.load(),clipMaxUs_.load(),positionMaxUs_.load(),visualCommits_.load(),legacyFallbacks_.load(),hwndMoves_.load(),cameraPublications_.load(),cameraChecks_.load(),windowChecks_.load(),refreshHz_.load(),fallbackStage_.load()};}
 void shutdown(){{std::lock_guard<std::mutex> lock(mutex_);stop_=true;config_={};raster_={};++epoch_;++revision_;wake_.notify_one();}if(thread_.joinable())thread_.join();}
};
inline Host& host(){static Host h;return h;}
}
