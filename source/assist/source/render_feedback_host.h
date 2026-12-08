// Included inside namespace renderupgrade, after the immutable scene worker.
// All UI feedback shares the compositor HWND. No mouse messages are consumed,
// no game calls, cursor hiding, selection writes or extra game hooks are used.
namespace feedback {
namespace nf=external::nativefeedback;
constexpr uint64_t SelectionLayer=0x52460001,CursorLayer=0x52460002,MessageLayer=0x52460010,TimerLayer=0x52460011,StatusLayer=0x52460012,RallyLayer=0x52460013,PlanningHighlightLayer=0x52460014;
static external::localui::Task<Request,external::ReadSession> localUI([]{return uint32_t(GetTickCount());});
// Cursor art is already resident in game memory. Capture the current small
// frame synchronously; waiting for an older async cursor withdrew the entire
// scene on every cursor animation/action change. The cache avoids pixel decode
// when only the mouse position changes. No scene-observation delay is added.
static nf::CursorCache cursorCache;
static nf::FoundationStencil foundationStencil;
static std::shared_ptr<const std::vector<overlaycomposition::Rect>> nativeCutouts;
static uint32_t cursorPID=0,cursorEpoch=0;
static overlaycompositor::Context selectionContext{};
static std::vector<nf::Primitive> oldPrimitives;
static std::vector<nf::Stroke> oldStrokes;
static std::shared_ptr<const std::vector<uint32_t>> selectionPixels;
static nf::Rect selectionBounds;
// Only a successfully prepared immutable scene may reuse interaction pixels.
// Legacy/live fixture readers deliberately keep their original read behavior.
static std::weak_ptr<const Frame> interactionScene;
static Request interactionRequest{};
static bool live=false,unsafeView=false,unsafeWorld=false;
static bool nativeLeaseUnsafe=false;
static void hide(){
 localUI.invalidate();
 overlaycompositor::host().replaceGroup({overlaycompositor::RenderUpgrade,SelectionLayer,CursorLayer,MessageLayer,TimerLayer,StatusLayer,RallyLayer,PlanningHighlightLayer},{});
 oldPrimitives.clear();oldStrokes.clear();selectionPixels.reset();selectionBounds={};nativeCutouts.reset();interactionScene.reset();
 cursorCache.clear();foundationStencil.clear();nativeLeaseUnsafe=false;live=false;
}
static void shutdown(){hide();localUI.shutdown();}
static bool externalCursor(){
 std::lock_guard<std::mutex>lock(overlaystack::mutex);
 for(const auto&e:overlaystack::entries)if(e.layer==overlaystack::Layer::Cursor&&e.window&&IsWindowVisible(e.window))return true;
 return false;
}
template<class F>static auto independentLasers(const F&f,int)->decltype(f.effects.independentLasers,bool()){return f.effects.independentLasers;}
template<class F>static bool independentLasers(const F&,long){return false;}
template<class F>static auto sourceFrame(const F&f,int)->decltype(f.world->state.sourceFrame){return f.world?f.world->state.sourceFrame:worldframe::Token{};}
template<class F>static worldframe::Token sourceFrame(const F&,long){return {};}
static bool update(const Request&r,const std::shared_ptr<const Frame>&scene,int left,int top,std::vector<overlaycompositor::Surface>&layers){
 struct NativeFailureGuard {
  bool hadCutouts=false,complete=false;
  ~NativeFailureGuard(){if(!complete&&(hadCutouts||(nativeCutouts&&!nativeCutouts->empty()))){unsafeView=true;nativeLeaseUnsafe=true;nativeCutouts.reset();}}
 }nativeFailure{nativeLeaseUnsafe||(nativeCutouts&&!nativeCutouts->empty())};
 // The host can retry once before deciding whether to keep its old group.
 // Keep a failed native mask unsafe through that retry, even after clearing
 // the public mask pointer. Only a complete new group restores lease safety.
 auto accept=[&](bool value){nativeFailure.complete=value;if(value)nativeLeaseUnsafe=false;return value;};
 unsafeView=unsafeWorld=false;if(!scene)return false;live=true;
 if(cursorPID!=r.pid||cursorEpoch!=r.match){cursorCache.clear();foundationStencil.clear();nativeCutouts.reset();cursorPID=r.pid;cursorEpoch=r.match;}
 if(selectionContext.token!=r.context.token||selectionContext.cameraX!=r.context.cameraX||selectionContext.cameraY!=r.context.cameraY){
  selectionPixels.reset();oldPrimitives.clear();oldStrokes.clear();nativeCutouts.reset();interactionScene.reset();
 }
 selectionContext=r.context;
 const auto source=sourceFrame(*scene,0);
 if constexpr(external::radar::HasWorldFrame<std::decay_t<decltype(externalReader)>>::value)if(!source)return false;
 external::radar::FrameScope worldScope(externalReader,r.match,source,worldframe::Resources|worldframe::HostVisualPassengers);if(!worldScope)return false;
 auto fresh=[](uint32_t p,void*out,size_t n){return externalReader.read(p,out,n);};
 external::worldui::WorldRead<std::decay_t<decltype(externalReader)>> world{&externalReader};
 worldframe::ViewportFrame viewport;
 if(!externalReader.displayViewport(r.match,viewport)||!viewport.display.visible()||!viewport.view.valid()||
    !nativeviewhost::stable(shared,viewport.view.transform)||!viewport.world.sameWorld(source->key)){
  unsafeView=unsafeWorld=true;return false;
 }
 const auto&before=viewport.view;
 if(!renderpresentation::sameProjection(before,r.view)||before.frame<r.view.frame){unsafeView=unsafeWorld=true;return false;}
 auto sampledView=r.view;if(source)sampledView.frame=source->key.frame;
 const bool reuseInteractions=source&&interactionScene.lock()==scene&&
  renderpresentation::compatible(interactionRequest,r);
 nf::Band band;std::vector<nf::Selected> selected;
 std::vector<nf::Stroke> strokes;std::vector<nf::Rect> cutouts;
 if(!reuseInteractions){
  interactionScene.reset();
  external::worldui::Read read(world,fresh);if(!read.begin(scene->objects))return false;
  if(!nf::band(fresh,r.view.tactical,band)||!nf::selected(read,scene->objects,selected)||
     !nf::actionLines(read,sampledView,r.width,r.height,strokes)||!read.stable()||
     !external::radar::completeFrame(externalReader))return false;
 }
 const bool nativeAligned=external::mainview::sameViewport(before,r.view);
 const bool placementOK=!nativeAligned||foundationStencil.capture(world,fresh,sampledView,r.width,r.height,cutouts);
 const bool nativeEffectsAligned=nativeAligned&&(!source||source->key.frame==before.frame);
 const bool effectsOK=!nativeEffectsAligned||((!r.profile.lasers||independentLasers(*scene,0)||external::nativeeffects::beams(world,sampledView,r.width,r.height,cutouts))&&
  external::nativeeffects::mergeCutouts(cutouts,r.width,r.height));
 const double sx=double(r.width)/r.view.width,sy=double(r.height)/r.view.height;
 const auto&after=before;
 // A failed native-effect mask must never retain an older transparent hole:
 // it could expose an unrelated pixel after the beam/animation has moved.
 if(!effectsOK){nativeCutouts.reset();return false;}
 if(!placementOK||!external::radar::completeFrame(externalReader))return false;
 // World feedback is projected for r.view; the band and cursor already use
 // screen coordinates. Camera motion alone does not tear either one. Native
 // placement/effect holes are different: the game pixels underneath must still be
 // at the exact camera for which those holes were captured. Omit those
 // holes during movement while keeping the independently rendered world.
 if(!cutouts.empty()&&(!external::mainview::sameViewport(before,r.view)||!external::mainview::sameViewport(before,after)||(source&&source->key.frame!=after.frame))){cutouts.clear();nativeCutouts.reset();}
 if(cutouts.empty())nativeCutouts.reset();
 else{
  bool same=nativeCutouts&&nativeCutouts->size()==cutouts.size();
  if(same)for(size_t n=0;n<cutouts.size();++n){const auto&a=(*nativeCutouts)[n];const auto&b=cutouts[n];if(a.x!=b.x||a.y!=b.y||a.w!=b.w||a.h!=b.h){same=false;break;}}
  if(!same){auto spans=std::make_shared<std::vector<overlaycomposition::Rect>>();spans->reserve(cutouts.size());for(const auto&r:cutouts)spans->push_back({r.x,r.y,r.w,r.h});nativeCutouts=std::move(spans);}
 }
 if(!reuseInteractions){
  auto primitives=nf::selectionPrimitives(selected,band,{0,0,r.width,r.height},sx,sy,scene->yellow,scene->red);
  if(primitives.empty()&&strokes.empty()){selectionPixels.reset();oldPrimitives.clear();oldStrokes.clear();}
  else if(!selectionPixels||primitives!=oldPrimitives||strokes!=oldStrokes){
   nf::Canvas canvas;if(!nf::paintInteractions(primitives,strokes,canvas,selectionBounds))return false;
   selectionPixels=std::make_shared<const std::vector<uint32_t>>(std::move(canvas.pixels));oldPrimitives=std::move(primitives);oldStrokes=std::move(strokes);
  }
  if(source){interactionScene=scene;interactionRequest=r;}
 }
 if(selectionPixels)layers.push_back({SelectionLayer,200,r.context,{left+selectionBounds.x,top+selectionBounds.y,selectionBounds.w,selectionBounds.h},true,255,selectionPixels});
 localUI.submit(r,scene->objects,source);
 if(auto ui=localUI.visible(r,GetTickCount(),source)){constexpr uint64_t ids[]={MessageLayer,TimerLayer,StatusLayer,RallyLayer,PlanningHighlightLayer};constexpr int ranks[]={220,221,210,180,205};static_assert(sizeof(ids)/sizeof(ids[0])==external::localui::LayerCount,"local UI layer mapping");for(size_t i=0;i<ui->images.size();++i){const auto&image=ui->images[i];if(image.pixels)layers.push_back({ids[i],ranks[i],r.context,{left+image.bounds.x,top+image.bounds.y,image.bounds.w,image.bounds.h},true,255,image.pixels});}}
 // Mirror only the covered portion of the original software cursor.
 CURSORINFO ci{};ci.cbSize=sizeof ci;POINT pos{};
 if(!GetCursorInfo(&ci)||!GetCursorPos(&pos)||!ScreenToClient(game,&pos)){layers.clear();return false;}
 bool sysCursor=(ci.flags&CURSOR_SHOWING)!=0;
 bool external=externalCursor();
 if(sysCursor||external||pos.x<left||pos.y<top||pos.x>=left+r.width||pos.y>=top+r.height)return accept(true);
 nf::Mouse current;if(!nf::mouse(fresh,current))return false;
 if(current.refCount<0)return accept(true);
 size_t cursorBytes=0,cursorCalls=0;
 auto cursorRead=[&](uint32_t p,void*out,size_t n){
  if(++cursorCalls>2048||n>1024*1024-cursorBytes)return false;
  cursorBytes+=n;return fresh(p,out,n);
 };
 nf::CursorFrame cursor;
 if(!cursorCache.capture(cursorRead,[&](const nf::Mouse&m,const std::array<uint32_t,256>&pal,nf::CursorImage&out){
  external::voxel::Image im;std::string reason;
  if(!external::voxel::sprite(cursorRead,m.shape,pal,im,m.frame,&reason,255))return false;
  out={im.width,im.height,im.x+im.canvasWidth/2,im.y+im.canvasHeight/2,std::move(im.pixels)};return true;
 },cursor)||!cursor.image||!current.same(cursor.mouse))return false;
 const auto&im=*cursor.image;
 const auto physical=r.view.physical();
 auto dst=nf::cursorRect(pos.x-left,pos.y-top,im.x,im.y,im.width,im.height,current.hotX,current.hotY,double(r.width)/physical.w,double(r.height)/physical.h);
 auto clip=nf::intersect(dst,{0,0,r.width,r.height});
 // A valid cursor crop can lie entirely beyond the viewport boundary.
 bool covered=!clip.valid();
 if(clip.valid()&&uint64_t(clip.w)*clip.h<=1024*1024){
  auto pixels=std::make_shared<std::vector<uint32_t>>(size_t(clip.w)*clip.h);
  for(int y=0;y<clip.h;++y)for(int x=0;x<clip.w;++x){
   const int ix=std::clamp(int(int64_t(clip.x+x-dst.x)*im.width/dst.w),0,im.width-1);
   const int iy=std::clamp(int(int64_t(clip.y+y-dst.y)*im.height/dst.h),0,im.height-1);
   (*pixels)[size_t(y)*clip.w+x]=im.pixels[size_t(iy)*im.width+ix];
  }
  layers.push_back({CursorLayer,300,r.context,{left+clip.x,top+clip.y,clip.w,clip.h},false,255,std::move(pixels)});covered=true;
 }
 // Keep the original visible until a verified replacement is ready.
 if(!covered)layers.clear();
 return accept(covered);
}
}
