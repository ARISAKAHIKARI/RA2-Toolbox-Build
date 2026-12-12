#include "middle_input_host.h"
#include "native_viewport_host.h"
#include "formation_quick.h"
#include "../../shared/source/latest_worker.h"
#include "formation_engine.h"
#include "preview_overlay_draw.h"
#include "../../external_reader/source/shared_scene.h"
#include "../../external_reader/source/render_profile.h"
namespace formationhost {
using Assets=external::cameraassets::Context<external::ReadSession>;
using Engine=formationengine::Renderer<external::ReadSession,Assets>;
struct Request {uint32_t pid,match,tick;external::Projection projection;std::shared_ptr<const formation::Preview> preview;external::presentation::Selection selection;nativeviewhost::Transform transform;};
struct Frame {uint32_t pid,match,tick;worldframe::Token sourceFrame;external::Projection projection;std::shared_ptr<const formation::Preview> preview;std::vector<Engine::Visual> visuals;int missing=0;external::presentation::Selection selection;std::shared_ptr<const external::voxel::Image>composite;nativeviewhost::Transform transform;};
static external::ReadSession reader;static Assets assets(reader);static Engine engine(reader,assets);
static asyncwork::Latest<Request,Frame> worker([](const Request&r)->std::shared_ptr<const Frame>{
 if(engine.process!=r.pid||engine.epoch!=r.match){engine.reset();reader.close();engine.process=r.pid;engine.epoch=r.match;}
 reader.forbidRemoteReads();if(!reader.open(r.pid))return {};reader.begin();
 // Formation art consumes the same sealed visual facts and destination-cell lighting as cameras.
 external::radar::FrameScope scope(reader,r.match,{},worldframe::Resources|worldframe::Visual);if(!scope)return {};const auto source=reader.worldFrameToken();
 auto projection=r.projection;projection.zScale=r.preview->zScale;
 engine.requirePublishedFacts=true;
 static external::presentation::Profile applied;static bool have=false;if(!have||applied!=r.selection.profile){engine.reset();applied=r.selection.profile;have=true;}external::xbrzadapter::gpuPresentation(r.selection.profile.gpu);external::presentation::apply(r.selection.profile,assets,projection.width,projection.height,projection.width,projection.height);assets.beginPresentation();
 engine.update(*r.preview,projection);auto out=std::make_shared<Frame>();out->pid=r.pid;out->match=r.match;out->sourceFrame=source;out->tick=r.tick;out->projection=projection;out->preview=r.preview;out->visuals=engine.visuals;out->missing=engine.missing;out->selection=r.selection;out->transform=r.transform;out->composite=engine.compose(r.selection.profile.precision!=0,unsigned(r.selection.profile.scale));
 static DWORD diagnosticAt=0;const DWORD now=GetTickCount();
 if(!diagnosticAt||DWORD(now-diagnosticAt)>=1000){
  diagnosticAt=now;critical(L"formation-model-health units="+std::to_wstring(r.preview->count)+L" visuals="+std::to_wstring(out->visuals.size())+L" missing="+std::to_wstring(out->missing)+L" complete="+std::to_wstring(reader.worldFrameComplete()));
  const auto misses=reader.drainDisplayMisses();if(!misses.empty())critical(L"display-miss-detail consumer=formation format=address/bytes/count/status/requirement"+misses);
 }
 if(!reader.worldFrameComplete()){engine.retryIncompleteModels();return {};}
 // A speculative heading may need a page outside the displayed pose.
 // That read cannot invalidate an already complete visible result.
 if(!r.preview->dragging)engine.warmHeadings();
 return out;
});
static std::shared_ptr<const Frame> frame;
// Keep only one prior visual result for a subsequent gesture. The current
// slot geometry and full actor identity are still required when drawing.
static std::shared_ptr<const Frame> warmFrame;
static std::shared_ptr<const formation::Preview> geometry;
static uint32_t geometryPid=0,lastRequestAt=0,lastRequestRevision=0;
static long geometrySeq=0;
static const void*geometryMapping=nullptr;
static nativeviewhost::Transform lastRequestTransform;
static bool visible(){return shared&&geometry&&geometryMapping==shared&&geometryPid==pid&&geometry->match==commandMatch();}
static void clearPreview(){
 if(frame||geometry){if(frame&&frame->pid==pid&&frame->match==commandMatch())warmFrame=frame;frame.reset();geometry.reset();worker.invalidate();}
 if(warmFrame&&(warmFrame->pid!=pid||warmFrame->match!=commandMatch()||DWORD(GetTickCount()-warmFrame->tick)>15000))warmFrame.reset();
 geometryPid=lastRequestAt=lastRequestRevision=0;geometrySeq=0;geometryMapping=nullptr;
}
static void observe(){
 if(!shared||!enabled||!extra.formationEnabled||snap.chat||!foregroundGame()){clearPreview();return;}
 // Geometry has its own seqlock and does not depend on a complete resource
 // sample. A concurrent publication is not an inactive gesture.
 const long seq=shared->formationSeq;
 if((seq&1)||(visible()&&geometrySeq==seq))return;
 if(!geometry&&!shared->formationPreview.active)return;
 auto preview=std::make_shared<formation::Preview>();
 MemoryBarrier();*preview=shared->formationPreview;MemoryBarrier();
 if(seq!=shared->formationSeq)return;
 if(!preview->active||!preview->match||preview->match!=commandMatch()||preview->count<0||preview->count>formation::Maximum){
  if(geometry)critical(L"formation-geometry end revision="+std::to_wstring(preview->revision)+L" active="+std::to_wstring(preview->active)+L" match="+std::to_wstring(preview->match));
  clearPreview();return;
 }
 if(!geometry||preview->dragging!=geometry->dragging||preview->count!=geometry->count){
  int facts=0,slots=0;for(int n=0;n<preview->count;++n){facts+=preview->units[n].renderFacts!=0;slots+=preview->slots[n].valid!=0;}
  critical(L"formation-geometry active revision="+std::to_wstring(preview->revision)+L" units="+std::to_wstring(preview->count)+L" renderFacts="+std::to_wstring(facts)+L" slots="+std::to_wstring(slots)+L" dragging="+std::to_wstring(preview->dragging));
 }
 if(!visible()){worker.invalidate();frame.reset();lastRequestAt=0;}
 geometry=std::move(preview);geometryPid=pid;geometrySeq=seq;geometryMapping=shared;
}
static void updateImages(const external::Projection&projection,const nativeviewhost::Transform&transform){
 auto selection=external::presentation::settings().get();
 if(!frame&&warmFrame&&warmFrame->pid==pid&&warmFrame->match==commandMatch()&&
    warmFrame->transform==transform&&warmFrame->selection.revision==selection.revision)frame=warmFrame;
 if(frame&&(frame->pid!=pid||frame->match!=commandMatch()||frame->transform!=transform||frame->selection.revision!=selection.revision))frame.reset();
 auto next=worker.get();
 if(next&&next->pid==pid&&next->match==commandMatch()&&next->transform==transform&&next->selection.revision==selection.revision&&next!=frame){
  if(!next->visuals.empty()||!frame||frame->visuals.empty())frame=std::move(next);
 }
 // Keep matching successful images for the lifetime of the gesture. For a
 // newer geometry revision never show old positions; draw the current slots.
 const DWORD now=GetTickCount();
 const bool changed=!lastRequestAt||lastRequestRevision!=geometry->revision||lastRequestTransform!=transform;
 if(lastRequestAt&&DWORD(now-lastRequestAt)<(changed?16u:100u))return;
 Request request{pid,commandMatch(),now,projection,geometry,selection,transform};
 lastRequestAt=now;lastRequestRevision=geometry->revision;lastRequestTransform=transform;worker.submit(std::move(request));
}
struct Drawing {std::shared_ptr<const Frame> frame;std::shared_ptr<const formation::Preview> geometry;bool active=false;int mouse=0,cameraX=0,cameraY=0,width=0,height=0;std::wstring quickHint;nativeviewhost::Transform transform;bool awaitingSlots=false;};
static Drawing drawing(const nativeviewhost::Transform&transform,int cameraX,int cameraY,int width,int height){
 if(!visible())return {};
 external::Projection projection{cameraX,cameraY,transform.active?transform.logical.w:width,transform.active?transform.logical.h:height,geometry->zScale};
 const bool slotsReady=std::any_of(geometry->slots,geometry->slots+geometry->count,
  [](const formation::Slot&slot){return slot.valid!=0;});
 if(slotsReady)updateImages(projection,transform);
 return {slotsReady?frame:nullptr,geometry,true,int(extra.formationMouse),cameraX,cameraY,projection.width,projection.height,
  runtimeGestureDescription(moorders::QuickFormation),transform,geometry->count>0&&!slotsReady};
}
static bool sameDrawing(const Drawing&a,const Drawing&b){
 return a.frame==b.frame&&a.geometry==b.geometry&&a.active==b.active&&a.mouse==b.mouse&&
  a.cameraX==b.cameraX&&a.cameraY==b.cameraY&&a.width==b.width&&a.height==b.height&&a.quickHint==b.quickHint&&a.transform==b.transform;
}
// Show the selected actors at their captured locations while Runtime
// is still resolving the destination slots.
template<class Mark>static void markerPositions(const Drawing&d,Mark mark){
 external::Projection projection{d.cameraX,d.cameraY,d.width,d.height,d.geometry->zScale};
 for(int n=0;n<d.geometry->count;++n){
  const auto&s=d.geometry->slots[n];const auto&u=d.geometry->units[n];
  if(d.awaitingSlots?u.pointer<0x10000||!u.id:!s.valid)continue;
  int x=0,y=0;
  if(external::project(projection,d.awaitingSlots?u.x:s.x,d.awaitingSlots?u.y:s.y,d.awaitingSlots?u.z:s.z,x,y))mark(x,y);
 }
}
template<class Include>static void bounds(const Drawing&d,Include include){
 if(!d.active||!d.geometry)return;
 include(18,44,640,24);
 const bool exact=d.frame&&d.frame->preview==d.geometry;
 if(exact&&d.frame->composite){auto b=previewoverlay::bounds(*d.frame->composite,d.frame->projection,d.transform,d.cameraX,d.cameraY);if(b)include(b.x,b.y,b.w,b.h);}
 float paddingX=8,paddingY=6;
 if(d.frame&&(!exact||!d.frame->composite))for(const auto&v:d.frame->visuals)if(v.image){
  const auto&i=*v.image;const int scale=std::max(1,i.rasterScale);
  paddingX=std::max(paddingX,float(std::max(std::abs(i.x),std::abs(i.x+i.width)))/scale+2);
  paddingY=std::max(paddingY,float(std::max(std::abs(i.y),std::abs(i.y+i.height)))/scale+2);
 }
 markerPositions(d,[&](int x,int y){
  float left=x-paddingX,top=y-paddingY,right=x+paddingX,bottom=y+paddingY;
  if(nativeviewhost::localPoint(d.transform,left,top)&&nativeviewhost::localPoint(d.transform,right,bottom))include(left,top,right-left,bottom-top);
 });
}
static void draw(Graphics&g,const Drawing&d){
 if(!d.active||!d.geometry)return;
 const bool exact=d.frame&&d.frame->preview==d.geometry;
 if(exact&&d.frame->composite)previewoverlay::draw(g,*d.frame->composite,d.frame->projection,d.transform,d.cameraX,d.cameraY);
 // The asynchronous asset frame may lag a fast drag. Reuse only the same
 // actor's immutable sprite, never its previous screen position. This runs
 // on the existing raster worker, not on the game or UI thread.
 // Exact geometry can also lack a composite (allocation, clipping, or
 // an incomplete render). Draw its available individual images instead.
 if(d.frame&&(!exact||!d.frame->composite)){
  std::unordered_map<uint32_t,const Engine::Visual*> cached;
  for(const auto&v:d.frame->visuals)if(v.image&&v.unitIndex>=0&&v.unitIndex<d.frame->preview->count)
   cached.emplace(d.frame->preview->units[v.unitIndex].id,&v);
  external::Projection projection{d.cameraX,d.cameraY,d.width,d.height,d.geometry->zScale};
  std::unordered_map<const external::voxel::Image*,external::voxel::Image> materialized;
  std::vector<uint32_t> pixels;
  for(int n=0;n<d.geometry->count;++n){
   const auto&u=d.geometry->units[n];const auto&s=d.geometry->slots[n];auto found=cached.find(u.id);
   if(!s.valid||found==cached.end())continue;const auto&v=*found->second;
   const auto&prior=d.frame->preview->units[v.unitIndex];if(prior.pointer!=u.pointer||prior.type!=u.type)continue;
   int x=0,y=0;if(!external::project(projection,s.x,s.y,s.z,x,y))continue;
   const auto*image=v.image.get();
   // A GPU pose can carry geometry without CPU pixels. Materialize it
   // once per shared sprite before drawing it at the newer slot.
   if(image->gpuRaster){
    auto entry=materialized.try_emplace(image);
    if(entry.second&&!external::gpuvoxel::materialize(*image,entry.first->second))entry.first->second={};
    image=&entry.first->second;
   }
   if(image->width<1||image->height<1||image->pixels.size()!=size_t(image->width)*image->height)continue;
   // Image pixels are at native raster scale, anchors are logical pixels.
   const int scale=std::max(1,image->rasterScale);
   float l=float(x)+float(image->x)/scale,t=float(y)+float(image->y)/scale;
   float right=l+float(image->width)/scale,bottom=t+float(image->height)/scale;
   if(!nativeviewhost::localPoint(d.transform,l,t)||!nativeviewhost::localPoint(d.transform,right,bottom))continue;
   external::camera::previewPixels(*image,v.light,Engine::PreviewOpacity,pixels);
   Bitmap bitmap(image->width,image->height,image->width*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(pixels.data()));
   auto saved=g.Save();if(d.transform.active){const auto area=d.transform.physical;g.SetClip(RectF(float(area.x),float(area.y),float(area.w),float(area.h)),CombineModeIntersect);}
   g.DrawImage(&bitmap,RectF(l,t,right-l,bottom-t),0.f,0.f,float(image->width),float(image->height),UnitPixel,nullptr);g.Restore(saved);
  }
 }
 // Model loading is optional. A current formation remains visible using its
 // own slots even if every resource frame failed or the render is behind.
 if(!exact||!d.frame->composite||d.frame->missing){
  Pen edge(d.awaitingSlots?Color(215,255,218,152):Color(200,165,225,255),1.5f);auto saved=g.Save();
  if(d.transform.active){const auto area=d.transform.physical;g.SetClip(RectF(float(area.x),float(area.y),float(area.w),float(area.h)),CombineModeIntersect);}
  markerPositions(d,[&](int sx,int sy){
   float x=float(sx),y=float(sy);
   if(nativeviewhost::localPoint(d.transform,x,y))g.DrawEllipse(&edge,x-6.f,y-3.f,12.f,6.f);
  });
  g.Restore(saved);
 }
 const wchar_t*names[]={L"矩形横队",L"分散横队",L"圆形聚集",L"扇形",L"正方形聚集",L"空心框聚集"};bool quick=d.geometry->shape==formation::quick::Shape;
 std::wstring text=L"队形 · "+std::wstring(quick?L"快速占位":names[std::clamp(d.geometry->shape,0,formation::Shapes-1)])+(quick?L" · "+d.quickHint+L" 点按聚集 / 拖线排位 · Esc 取消":d.mouse==1?L" · 左拖排列 / 左击提交预览 · Esc 取消":L" · 右拖排列 / 右击提交预览 · Esc 取消");
 if(d.awaitingSlots)text+=L" · 等待目标格";
 drawText(g,text,18,44,12,Color(230,220,244,255));
}
// Temporary visibility loss keeps the warm same-world preview. Detach
// must also release the reader, native art/pose caches and old-world pins.
static void retireSession(){
 clearPreview();warmFrame.reset();
 worker.retire([]{engine.reset();reader.close();assets.retire();engine.process=engine.epoch=0;});
}
static void shutdown(){worker.shutdown();frame.reset();warmFrame.reset();geometry.reset();}
}
static bool formationHotkey(WORD key){
 static uint32_t revision=0;if(revision!=settingsRevision){formationTap.clear();revision=settingsRevision;}
 if(!shared||!extra.formationEnabled||!shared->formationPreview.active){formationTap.clear();return false;}
 uint32_t normalized=keygesture::physical(key);if((extra.formationHold&255)==VK_MENU)normalized&=~(4u<<8);if((extra.formationHold&255)==VK_CONTROL)normalized&=~(2u<<8);if((extra.formationHold&255)==VK_SHIFT)normalized&=~(1u<<8);
 bool single=false,twice=false;for(auto k:extra.formationKeys)if(auto binding=formation::shapeKey(k);binding&&keygesture::physical(binding)==normalized){single|=!(binding&keygesture::Double);twice|=(binding&keygesture::Double)!=0;}
 if(single||twice){if(twice){if(!formationTap.press(normalized,GetTickCount(),commandMatch(),350))return true;normalized|=0x8000;}if(shared->formationKey==shared->formationKeyAck){shared->formationKeyCode=normalized;MemoryBarrier();InterlockedIncrement((volatile LONG*)&shared->formationKey);wakeGame();}return true;}formationTap.clear();return false;
}
