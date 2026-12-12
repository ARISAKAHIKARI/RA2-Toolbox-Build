#pragma once
#include "../../external_reader/source/watch_slots.h"
#include "../../external_reader/source/radar_scene.h"
#include "../../external_reader/source/radar_publication.h"
#include "../../external_reader/source/shared_scene.h"
#include "../../external_reader/source/scene_poses.h"
#include "../../external_reader/source/feedback_scene.h"
#include "../../external_reader/source/material_motion.h"
#include "watch_read_view.h"
#include "watch_observation.h"
#include "watch_current_anchor.h"
#include <chrono>
#include <optional>
#include "watch_presentation.h"
namespace watchscene {
// A tracking camera is a viewport of the common immutable world, rendered by
// the SAME scene compositor as the main view. Only camera lifetime/navigation
// queries remain live. One shared provider owns sampling even with main off.
template<class Reader,class Assets>class Renderer {
 using Read=ReadView<Reader>;
 Reader&reader_;Assets&assets_;Read read_;
 external::radar::SceneRenderer<Assets> preparer_;
 std::array<external::worldscene::Pipeline,3> scenes_;
 uint32_t controls_=0;bool haveControls_=false;int sourceFrame_=-1;bool reveal_=false;
 worldframe::Token automaticSource_;
 // Avoid repeating expensive scene preparation for the same immutable source.
 // New publications, resource progress and changed controls bypass the gate.
 std::weak_ptr<const external::radar::Frame> preparedSource_;
 uint64_t preparedProgress_=0,preparedFiles_=0;uint32_t preparedControls_=0;
 std::array<std::array<int,2>,3> preparedSizes_{};double preparedAt_=0;
 bool preparedFailed_=false,preparedDanger_=false,preparedSuppressed_=false;
 template<class A>static auto resourceProgress(A&a,int)->decltype(uint64_t(a.resourceProgress())){return a.resourceProgress();}
 template<class A>static uint64_t resourceProgress(A&,long){return 0;}
 template<class A>static auto fileRevision(A&a,int)->decltype(uint64_t(a.files.revision())){return a.files.revision();}
 template<class A>static uint64_t fileRevision(A&,long){return 0;}
 external::presentation::Profile profile_;Observation motion_;
 external::radar::Frame motionScratch_;
 static double clock(){return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();}
public:
 static constexpr int Width=external::watch::NativeViewWidth,Height=external::watch::NativeViewHeight;
 struct View {external::watch::Frame frame;external::watch::Box box;bool shown=false;std::shared_ptr<const external::radar::Scene> scene;};
 std::array<View,3> views;external::watch::Track tracks[3];external::watch::Target automatic;
 bool autoSuppressed=false,revealMap=false,danger=false;int width=800,height=600;uint32_t process=0,epoch=0,sourceTick=0;
 bool sharedSource=false,gpuAttempted=false,gpuUsed=false;
 struct Timings {double sample=0,prepare=0,total=0;std::array<double,3>draw{};std::array<bool,3>attempted{},reused{};bool prepared=false,sampled=false,prepareComplete=false,sameSource=false,duplicateDeferred=false,failureDeferred=false,automaticRetired=false;std::array<bool,3>drawComplete{};
  enum Failure {None,FrameUnavailable,SceneUnavailable,SceneStale,TerrainUnavailable,AnchorUnavailable,PrepareFailed,DrawFailed,SourceIncomplete,DangerIncomplete,FailureCount};Failure failure=None;} timings;
 std::array<std::array<int,2>,3> outputSizes{{{{320,256}},{{320,256}},{{320,256}}}};
 Renderer(Reader&r,Assets&a):reader_(r),assets_(a),read_{&r}{}
 void reset(){motion_.reset();motionScratch_={};preparer_.reset();automaticSource_.reset();preparedSource_.reset();sourceFrame_=-1;haveControls_=false;automatic={};autoSuppressed=false;for(auto&t:tracks)t={};for(auto&v:views)v={};for(auto&s:scenes_)s.reset();}
 void features(const external::presentation::Profile&p){if(p!=profile_){preparedSource_.reset();preparer_.reset();for(auto&s:scenes_)s.reset();for(auto&v:views)v.scene.reset();sourceFrame_=-1;profile_=p;}}
 void syncTracks(uint32_t revision,const std::array<external::watch::Track,3>&next,bool suppressed){if(haveControls_&&controls_==revision)return;std::copy(next.begin(),next.end(),tracks);autoSuppressed=suppressed;controls_=revision;haveControls_=true;automaticSource_.reset();}
 bool update(uint32_t now){
  timings={};sharedSource=gpuAttempted=gpuUsed=false;auto failed=[&](typename Timings::Failure reason){timings.failure=reason;return false;};const double started=clock();struct Total {double start;Timings&out;~Total(){out.total=watchpresentation::now()-start;if(!out.sampled)out.sample=out.total;}} total{started,timings};
  const auto empty=[&]{for(auto&v:views)v={};sourceTick=now;return true;};
  bool wanted=false;for(const auto&t:tracks)wanted|=bool(t);
  if(!wanted&&(!danger||autoSuppressed)){automatic={};automaticSource_.reset();return empty();}
  auto fresh=[this](uint32_t p,void*out,size_t n){return reader_.read(p,out,n);};
  const auto recent=[&](const external::radar::Frame&frame){
   return external::radar::recentMarkers(frame,external::radar::publicationContext(fresh),now+uint32_t(clock()-started));
  };
  const auto recoverScene=[&]()->std::shared_ptr<const external::radar::Frame>{
   const auto source=external::radar::sourceFrame(reader_);
   auto bank=external::radar::sceneBank().get(process,epoch,revealMap,now,true,source);
   return bank&&bank->sourceFrame&&bank->frame>=sourceFrame_&&bank->revealOptions==profile_.revealUnits&&
    (!source||bank->sourceFrame->key.sameWorld(source->key))&&
    external::radar::supportsEffects(*bank,profile_.particles,profile_.lasers)?bank:nullptr;
  };
  // Cargo classification reads weapon/type metadata as well as passenger
  // links. Request both groups in the sealed Scene token before scanning.
  const uint32_t demand=worldframe::Visual|worldframe::HostVisualPassengers|
   ((wanted||(danger&&!autoSuppressed))?uint32_t(worldframe::HostVisualCombat):0u);
  external::radar::FrameScope worldScope(reader_,epoch,{},demand);
  std::shared_ptr<const external::radar::Frame> bank;
  std::optional<external::radar::FrameScope<Reader>> recoveryScope;
  if(!worldScope){
   bank=recoverScene();
   if(!bank)return failed(Timings::FrameUnavailable);
   recoveryScope.emplace(reader_,epoch,bank->sourceFrame,demand);
   if(!*recoveryScope)return failed(Timings::FrameUnavailable);
  }
  auto proof=[&](uint32_t p,void*out,size_t n){return external::radar::completeFrame(reader_)&&fresh(p,out,n);};
  bool manual=false;int autoSlot=-1;
  std::array<external::watch::Target,3> excluded{};
  for(int i=0;i<3;++i){auto&t=tracks[i];external::watch::follow(read_,t,proof);manual|=bool(t);excluded[i]=t.target;if(!t&&autoSlot<0)autoSlot=i;}
  const auto priorAutomatic=automatic;
  if(autoSlot>=0&&danger&&!autoSuppressed){
   const auto source=external::radar::sourceFrame(reader_);
   if(!source||source!=automaticSource_){
    external::watch::Target next;
    // Optional reads remain inside this sealed snapshot; failure to classify
    // one carrier does not invalidate the independent manual camera.
    auto optional=[&](uint32_t p,void*out,size_t n){return read_.optional(p,out,n);};
    bool retainPrior=false;
    if(external::watch::chooseDanger(optional,automatic,next,excluded.data(),excluded.size(),&retainPrior)){
     automatic=next;automaticSource_=source;
    }else{
     timings.failure=Timings::DangerIncomplete;
     // Retain a previous enemy only while its cargo, not its ownership,
     // is unknown. A captured/allied/dead/unknown-owner target must close
     // even if an unrelated carrier or roster page is missing.
     if(retainPrior&&!manual)return false;
     automatic={};automaticSource_.reset();
    }
   }
  }else{automatic={};automaticSource_.reset();}
  if(priorAutomatic&&!(priorAutomatic==automatic)){
   // The worker publishes this retirement independently of scene drawing.
   // Do not accidentally close a new explicit manual pin of the same unit.
   for(int i=0;i<3;++i)if(views[i].frame.focus==priorAutomatic&&(!tracks[i]||!(tracks[i].target==priorAutomatic))){
    views[i]={};timings.automaticRetired=true;
   }
   preparedSource_.reset();
  }
  if(!manual&&!automatic)return empty();
  if(!bank){
   bank=external::radar::sharedScene(reader_,process,epoch,revealMap,now,external::radar::SceneConsumer::Watch,true,profile_.particles,profile_.lasers);
   if(!bank)bank=recoverScene();
  }
  if(!bank)return failed(Timings::SceneUnavailable);
  external::radar::FrameScope sceneScope(reader_,epoch,bank->sourceFrame,demand);
  if(!sceneScope)return failed(Timings::FrameUnavailable);
  if(!recent(*bank))return failed(Timings::SceneStale);
  sharedSource=true;
  if(reveal_!=revealMap||bank->frame<sourceFrame_){preparedSource_.reset();motion_.reset();preparer_.reset();sourceFrame_=-1;for(auto&s:scenes_)s.reset();for(auto&v:views)v.scene.reset();}reveal_=revealMap;
  sourceFrame_=bank->frame;
  assets_.identity(process,epoch);
  const uint64_t progress=resourceProgress(assets_,0),files=fileRevision(assets_,0);
  timings.sameSource=bool(bank->sourceFrame)&&preparedSource_.lock()==bank;
  if(timings.sameSource&&progress&&progress==preparedProgress_&&files==preparedFiles_&&controls_==preparedControls_&&
     outputSizes==preparedSizes_&&danger==preparedDanger_&&autoSuppressed==preparedSuppressed_){
   const double age=clock()-preparedAt_;
   if(preparedFailed_&&age<250.){timings.failureDeferred=true;return false;}
   if(!preparedFailed_&&age<1000./60.){timings.duplicateDeferred=true;return false;}
  }
  motion_.observe(bank,clock());auto&data=motionScratch_;motion_.sampleLatestInto(data,clock(),profile_.motion,profile_.detail!=0);if(!data.terrain)return failed(Timings::TerrainUnavailable);
  std::array<external::watch::Anchor,3> centers;
  for(int i=0;i<3;++i){auto target=tracks[i]?tracks[i].target:i==autoSlot?automatic:external::watch::Target{};if(!target&&!tracks[i].fixed)continue;
   auto prior=views[i].frame.center;if(tracks[i]&&tracks[i].located)prior={tracks[i].spatial,tracks[i].x,tracks[i].y,tracks[i].z,true,tracks[i].spatialKind,tracks[i].discoveryFrame,tracks[i].searched,tracks[i].discoveryCursor,tracks[i].garrison};
   bool readable=true;auto checked=[&](uint32_t p,void*out,size_t n){const bool ok=read_(p,out,n);readable&=ok;return ok;};
   centers[i]=tracks[i].fixed?prior:external::watch::anchor(checked,target,prior);
   if((!readable||!centers[i].located)&&(tracks[i].transition.armed||tracks[i].transition.fallbackEligible)&&prior.located){
    // A freed/unreadable source is Unknown, not a death/succession permit.
    // Keep that identity pending while drawing the CURRENT world at its last
    // verified point; currentAnchors must not dereference the missing source.
    centers[i]=prior;centers[i].target={};
   }else if(!readable)centers[i].located=false;
  }
  if(data.sourceFrame){if(!sampledAnchors(data,centers))return failed(Timings::AnchorUnavailable);}
  else if(!currentAnchors(data,centers,fresh,profile_.detail!=0))return failed(Timings::AnchorUnavailable);
  sourceTick=bank->observationTick?bank->observationTick:bank->tick;data.tick=now;
  int rasterW=1,rasterH=1;for(const auto&size:outputSizes){rasterW=std::max(rasterW,size[0]);rasterH=std::max(rasterH,size[1]);}
  external::xbrzadapter::gpuPresentation(profile_.gpu);external::presentation::apply(profile_,assets_,Width,Height,rasterW,rasterH);
  const double zscale=external::projectionZScale(read_);
  timings.sample=clock()-started;timings.sampled=true;
  // Retain the common world coordinate system while preparing only terrain
  // and actors which can contribute to one of the visible camera crops.
  external::radar::SceneRegion coverage;
  for(const auto&center:centers)if(center.located){
   double cx=(int64_t(center.x)-center.y)*30./256,cy=(int64_t(center.x)+center.y)*15./256-external::screenHeight(center.z,zscale)+external::camera::anchorY(center.kind);
   if(!data.terrain->geo.bounds.clampCamera(cx,cy,Width,Height))continue;
   const double x=cx-Width/2+data.terrain->geo.offsetX*30.,y=cy-Height/2-data.terrain->geo.offsetY*15.;
   if(!coverage.active)coverage={x,y,Width,Height,true};
   else{const double right=std::max(coverage.x+coverage.width,x+Width),bottom=std::max(coverage.y+coverage.height,y+Height);coverage.x=std::min(coverage.x,x);coverage.y=std::min(coverage.y,y);coverage.width=right-coverage.x;coverage.height=bottom-coverage.y;}
  }
  gpuAttempted=gpuUsed=false;std::shared_ptr<const external::worldscene::Snapshot> world;std::unique_ptr<external::worldscene::InstanceOrder> ordered;bool prepared=false;
  for(int i=0;i<3;++i){auto&v=views[i];auto target=tracks[i]?tracks[i].target:i==autoSlot?automatic:external::watch::Target{};
   if(!(target==v.frame.focus))v={};v.shown=bool(target)||bool(tracks[i]);if(!v.shown)continue;
   auto center=centers[i];if(!center.located)continue;
   auto next=v.frame;
   next.focus=target;next.center=center;next.bounds=data.terrain->geo.bounds;next.zScale=zscale;next.reveal=revealMap;
   double cx=(int64_t(center.x)-center.y)*30./256,cy=(int64_t(center.x)+center.y)*15./256-external::screenHeight(center.z,zscale)+external::camera::anchorY(center.kind);
   if(!next.bounds.clampCamera(cx,cy,Width,Height))continue;next.cameraX=cx;next.cameraY=cy;next.cameraReady=true;
   next.passengers.clear();next.dangerous=bool(automatic)&&target==automatic;
   if(tracks[i]&&target){auto optional=[&](uint32_t p,void*out,size_t n){return read_.optional(p,out,n);};external::passengers::contents(optional,target.pointer,next.passengers,next.dangerous);}
   // Prepare the shared visible area once for all three cameras. Each camera
   // records the same pass sequence at its own current position; following a
   // fast target never translates pixels or invalidates native terrain pages.
   if(!prepared){prepared=true;timings.prepared=true;const double prepareAt=clock();preparer_.features(profile_);preparer_.guideEnabled(false,controls_);preparer_.prepareWorld(true,true);preparer_.outputSized(true);
    auto ready=preparer_.render(data,Width,Height,read_,assets_,coverage,unsigned(profile_.scale),profile_.detail!=0,true,profile_.precision!=0,true,4.);
    if(ready)world=preparer_.preparedWorld();timings.prepareComplete=bool(world);if(!world)timings.failure=Timings::PrepareFailed;if(world)ordered=std::make_unique<external::worldscene::InstanceOrder>(world);timings.prepare=clock()-prepareAt;
    preparedSource_=bank;preparedProgress_=progress;preparedFiles_=files;preparedControls_=controls_;preparedSizes_=outputSizes;
    preparedAt_=clock();preparedFailed_=!world;preparedDanger_=danger;preparedSuppressed_=autoSuppressed;
   }
   external::mainview::View camera{0x10000,data.terrain->geo.house,0x10000,data.frame,int(cx)-Width/2,int(cy)-Height/2,Width,Height,0,0,Width,Height};
   // Camera span stays 640x512 game pixels. Only its physical raster follows
   // the largest visible host panel, shared by primary and secondary displays.
   const double drawAt=clock();timings.attempted[i]=bool(world);auto scene=world?scenes_[i].draw(world,camera,outputSizes[i][0],outputSizes[i][1],read_,nullptr,0,ordered.get()):nullptr;timings.draw[i]=clock()-drawAt;timings.reused[i]=bool(scene)&&scenes_[i].reused();timings.drawComplete[i]=bool(scene);if(world&&!scene)timings.failure=Timings::DrawFailed;
   gpuAttempted|=external::xbrzadapter::gpuAttempted();gpuUsed|=external::xbrzadapter::gpuUsed();
   if(scene){next.cameraX=camera.cameraX+Width/2;next.cameraY=camera.cameraY+Height/2;v.scene=std::move(scene);v.frame=std::move(next);}
  }
  bool visible[3]{};external::watch::Box boxes[3]{};for(int i=0;i<3;++i)visible[i]=views[i].shown;external::watch::arrange(visible,width,height,boxes);for(int i=0;i<3;++i)views[i].box=boxes[i];
  return external::radar::completeFrame(reader_)?true:failed(Timings::SourceIncomplete);
 }
 void drawView(Graphics&g,const View&v){if(!v.shown||!v.scene||v.scene->pixels.empty())return;Bitmap bm(v.scene->width,v.scene->height,v.scene->width*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(const_cast<uint32_t*>(v.scene->pixels.data())));g.DrawImage(&bm,RectF(0,0,float(Width),float(Height)),0.f,0.f,float(v.scene->width),float(v.scene->height),UnitPixel,nullptr);
  Pen border(Color(255,v.frame.dangerous?255:105,v.frame.dangerous?167:195,v.frame.dangerous?62:225),6.f);g.DrawRectangle(&border,3.f,3.f,float(Width-6),float(Height-6));
 }
};
}

