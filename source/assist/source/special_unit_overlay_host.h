#pragma once
#include "special_unit_overlay_engine.h"
#include "special_unit_visibility.h"
namespace specialoverlayhost {
using Assets=external::cameraassets::Context<external::ReadSession>;
using Engine=specialoverlay::Renderer<external::ReadSession,Assets>;
struct Request {uint32_t pid,match;worldframe::Token source;external::Projection projection;std::vector<external::enemies::Marker> targets;external::presentation::Selection selection;nativeviewhost::Transform transform;};
struct Frame {uint32_t pid=0,match=0,tick=0;worldframe::Token source;external::Projection projection;std::vector<specialoverlay::Identity> identities;external::presentation::Selection selection;nativeviewhost::Transform transform;std::shared_ptr<const external::voxel::Image> composite;int missing=0;};
static external::ReadSession reader;static Assets assets(reader);static Engine engine(reader,assets);static specialoverlay::Visibility visibility;
static asyncwork::Latest<Request,Frame>worker([](const Request&r)->std::shared_ptr<const Frame>{
 if(engine.paint.process!=r.pid||engine.paint.epoch!=r.match){engine.reset();visibility.reset();reader.close();engine.paint.process=r.pid;engine.paint.epoch=r.match;}
 reader.forbidRemoteReads();if(!reader.open(r.pid))return {};// Tactical markers identify the candidates; draw only from the independently
 // published scene graph. Never bind a tactical token as a material source.
 reader.setWorldDemand(worldframe::Visual|worldframe::Resources|worldframe::HostVisualCombat);reader.begin();
 external::WorldFrameScope scope(reader,r.match);if(!scope)return {};
 const auto scene=reader.worldFrameToken();if(!r.source||!scene||!scene->key.sameWorld(r.source->key))return {};
 static external::presentation::Profile applied;static bool have=false;if(!have||applied!=r.selection.profile){engine.reset();applied=r.selection.profile;have=true;}
 auto projection=r.projection;projection.zScale=external::projectionZScale(external::SharedReadView{&reader});
 external::xbrzadapter::gpuPresentation(r.selection.profile.gpu);external::presentation::apply(r.selection.profile,assets,projection.width,projection.height,projection.width,projection.height);assets.beginPresentation();
 engine.update(r.targets,projection,scene->key.frame,scene->key.house);auto composite=engine.compose(r.selection.profile.precision!=0,unsigned(r.selection.profile.scale));
 if(composite&&!visibility.apply([&](uint32_t p,void*out,size_t n){return reader.readFresh(p,out,n);},assets,projection,r.selection.profile.overlayShroudOpacity,composite))return {};
 if(!scope.complete())return {};
 auto out=std::make_shared<Frame>();out->pid=r.pid;out->match=r.match;out->tick=GetTickCount();out->source=r.source;out->projection=projection;out->identities=engine.identities;out->selection=r.selection;out->transform=r.transform;out->composite=std::move(composite);out->missing=engine.paint.missing;return out;
});
static std::shared_ptr<const Frame>frame;
static specialoverlay::IdentityIndex admitted;static std::weak_ptr<const worldframe::Snapshot> admissionSource;
static uint32_t lastConfirmed=0,submittedAt=0;static worldframe::Token submittedSource;static int submittedX=0,submittedY=0;static uint64_t submittedSettings=0;
static bool active(){return specialoverlay::enabled(extra.enemySpecialOnly,extra.enemySpecialMode);}
static void clear(){if(!submittedSource&&!frame&&!lastConfirmed)return;worker.invalidate();submittedSource.reset();admitted.reset();admissionSource.reset();lastConfirmed=0;if(frame){frame.reset();++paintRevision;}}
static bool rosterReady(const worldframe::Token&source,const external::enemies::Frame&markers){
 return active()&&foregroundGame()&&!snap.chat&&externalSourceConfirmed&&source&&externalData&&source->key.pid==pid&&source->key.match==commandMatch()&&
  source->tacticalDisplay&&(source->tacticalDisplay->options.features&external::presentation::Options::SpecialModels)&&
  (source->tacticalDisplay->complete&external::presentation::Tactical::Special)&&
  !(source->tacticalDisplay->retained&external::presentation::Tactical::Special)&&
  externalSampler.specialEnemyMarkersCurrent()&&markers.match==source->key.match&&markers.house==source->key.house&&
  markers.frame==externalData->frame&&markers.count>0&&markers.count<=external::enemies::Maximum;
}
static void indexRoster(const worldframe::Token&source,const external::enemies::Frame&markers){
 if(admissionSource.lock()!=source){admitted.build(markers);admissionSource=source;}
}
// The independent map HWND can run even while the ordinary Host paint
// returns early (information HOLD). It must also revoke previously
// submitted model pixels when a fresh roster no longer admits them.
static bool confirmed(const std::vector<specialoverlay::Identity>&ids){
 if(ids.empty())return true;
 const auto source=externalWorldSource;const auto&markers=externalSampler.specialEnemyMarkers();
 if(!frame||!lastConfirmed||uint32_t(GetTickCount()-lastConfirmed)>=250||!rosterReady(source,markers)||
    !frame->source->key.sameWorld(source->key)||frame->selection.revision!=external::presentation::settings().get().revision)return false;
 indexRoster(source,markers);return admitted.contains(ids);
}
static void update(const nativeviewhost::Transform&transform){
 const auto source=externalWorldSource;const auto&markers=externalSampler.specialEnemyMarkers();
 if(!rosterReady(source,markers)){clear();return;}
 const auto now=GetTickCount();const auto selection=external::presentation::settings().get();
 if(frame&&(!frame->source->key.sameWorld(source->key)||frame->transform!=transform||frame->selection.revision!=selection.revision)){clear();}
 lastConfirmed=now;indexRoster(source,markers);
 if(frame&&!admitted.contains(frame->identities)){frame.reset();++paintRevision;}
 auto next=worker.get();
 if(next&&next!=frame&&next->pid==pid&&next->match==source->key.match&&next->source->key.sameWorld(source->key)&&next->source->key.frame<=source->key.frame&&
    next->transform==transform&&next->selection.revision==selection.revision&&admitted.contains(next->identities)){
  // A partial decode round must not replace a still-valid complete image
  // with a smaller/empty result. Existing identity/world/age checks continue
  // to remove stale or no-longer-admitted actors and bound the hold.
  const bool losesActors=frame&&frame->composite&&next->missing>0&&(!next->composite||next->identities.size()<frame->identities.size());
  if(!losesActors){const bool changed=!frame||frame->composite!=next->composite||frame->projection.cameraX!=next->projection.cameraX||frame->projection.cameraY!=next->projection.cameraY;
   frame=std::move(next);if(changed)++paintRevision;}
 }
 const bool same=submittedSource==source&&submittedX==snap.cameraX&&submittedY==snap.cameraY&&submittedSettings==selection.revision;
 // Cached materials may finish over several bounded decode rounds. A warm
 // stationary publication needs no repeated worker job or composite upload.
 // Ready materials alone do not prove composition succeeded. Retry a failed
 // image on the same paused frame; genuinely empty/cull-only results stay idle.
 // The retained special raster already contains admitted actors within
 // the renderer's 512px margin. Modest camera-only movement reuses its
 // pixels; the ordinary scene/source change still refreshes poses/art.
 if(submittedSource==source&&submittedSettings==selection.revision&&frame&&frame->source==source&&frame->missing==0&&
    (frame->composite||frame->identities.empty())&&std::abs(int64_t(frame->projection.cameraX)-snap.cameraX)<=96&&
    std::abs(int64_t(frame->projection.cameraY)-snap.cameraY)<=96)return;
 if(same&&uint32_t(now-submittedAt)<16)return;
 submittedAt=now;submittedSource=source;submittedX=snap.cameraX;submittedY=snap.cameraY;submittedSettings=selection.revision;
 Request request{pid,source->key.match,source,{snap.cameraX,snap.cameraY,transform.active?transform.logical.w:snap.width,transform.active?transform.logical.h:snap.height},
  std::vector<external::enemies::Marker>(markers.items,markers.items+std::clamp(markers.count,0,external::enemies::Maximum)),selection,transform};worker.submit(std::move(request));
}
struct Drawing {std::shared_ptr<const Frame> frame;int cameraX=0,cameraY=0;previewoverlay::Bounds bounds;};
static Drawing drawing(){if(!active()||!frame||!frame->composite||!lastConfirmed||uint32_t(GetTickCount()-lastConfirmed)>=250)return {};auto bounds=previewoverlay::bounds(*frame->composite,frame->projection,frame->transform,snap.cameraX,snap.cameraY);return {frame,snap.cameraX,snap.cameraY,bounds};}
static void draw(Graphics&g,const Drawing&d,bool clip=true){if(d.frame&&d.frame->composite)previewoverlay::draw(g,*d.frame->composite,d.frame->projection,d.frame->transform,d.cameraX,d.cameraY,clip);}
// No new request is guaranteed after detachment. Retire on the owner
// thread instead of leaving the scene reader and decoded models pinned.
static void retireSession(){
 clear();
 worker.retire([]{engine.reset();visibility.reset();reader.close();assets.retire();engine.paint.process=engine.paint.epoch=0;});
}
static void shutdown(){worker.shutdown();}
}
