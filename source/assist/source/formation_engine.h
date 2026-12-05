#pragma once
#include "../../external_reader/source/voxel_preview.h"
#include "../../external_reader/source/scene_lighting.h"
#include "../../external_reader/source/camera_raster.h"
#include "../../external_reader/source/viewport_canvas.h"
#include "../../external_reader/source/native_image_bank.h"
#include <array>
#include <chrono>
#include <iterator>
#include <map>
#include <tuple>
#include <functional>
#include <memory>
namespace formationengine {
template<class Reader,class Assets>class Renderer {
public:
 Reader&reader;Assets&assets;std::function<bool(uint32_t,void*,size_t)> read;
 Renderer(Reader&r,Assets&a):reader(r),assets(a),read([&r](uint32_t p,void*out,size_t n){return r.readFresh(p,out,n);}){}
 bool requirePublishedFacts=false;
 uint32_t paintRevision=0,composedRevision=0;bool compositePrecision=false;unsigned compositeScale=0,compositeOpacity=0;std::shared_ptr<const external::voxel::Image>composed;
 size_t decodeCursor=0;double decodeBudgetMs=4.;external::camera::NativeCanvas blank;external::camera::ViewportCanvas compositor;std::vector<uint32_t>transparent;int compositeX=0,compositeY=0;
 template<class A>static auto capturePreview(A&a,uint32_t p,uint32_t t,uint32_t id,typename A::ActorArt&out,int)->decltype(a.capturePreviewActor(p,t,id,out),bool()){return a.capturePreviewActor(p,t,id,out);}
 template<class A>static bool capturePreview(A&a,uint32_t p,uint32_t t,uint32_t id,typename A::ActorArt&out,long){return a.captureActor(p,t,id,out);}
 template<class A>static auto partial(const A&a,int)->decltype(bool(a.previewPartial)){return a.previewPartial;}
 template<class A>static bool partial(const A&,long){return false;}
 template<class A>static auto previewShared(A&a,const typename A::ActorArt&art,const external::visual::Pose&pose,std::shared_ptr<const external::voxel::Image>&out,int)->decltype(a.renderPreviewActor(art,pose,out),bool()){return a.renderPreviewActor(art,pose,out);}
 template<class A>static bool previewShared(A&a,const typename A::ActorArt&art,const external::visual::Pose&pose,std::shared_ptr<const external::voxel::Image>&out,long){return shared(a,art,pose,out,0);}
 template<class A>static auto shared(A&a,const typename A::ActorArt&art,const external::visual::Pose&pose,std::shared_ptr<const external::voxel::Image>&out,int)->decltype(a.renderSharedActor(art,pose,out),bool()){return a.renderSharedActor(art,pose,out);}
 template<class A>static bool shared(A&a,const typename A::ActorArt&art,const external::visual::Pose&pose,std::shared_ptr<const external::voxel::Image>&out,long){external::voxel::Image image;if(!a.renderActor(art,pose,image))return false;out=std::make_shared<const external::voxel::Image>(std::move(image));return true;}
 template<class A>static auto refresh(A&a,typename A::ActorArt&art,bool&changed,int)->decltype(a.refreshActorPalette(art,changed),bool()){return a.refreshActorPalette(art,changed);}
 template<class A>static bool refresh(A&,typename A::ActorArt&,bool&changed,long){changed=false;return true;}


struct Cached {typename Assets::ActorArt art;bool attempted=false,ready=false;uint32_t retry=0;uint64_t used=0,viewUsed[32]{};std::map<int,std::shared_ptr<const external::voxel::Image>> views;};
struct Visual {int x,y;std::shared_ptr<const external::voxel::Image> image;external::lighting::State light;external::camera::Material material{};int unitIndex=-1;};
using ModelKey=std::tuple<uint32_t,uint32_t,int>;
std::map<ModelKey,Cached> models;
formation::Preview preview;std::vector<Visual> visuals;
std::vector<ModelKey> wanted;std::map<ModelKey,int> warmKinds;uint64_t useSerial=0;int wantedFacing=0;
uint32_t epoch=0,process=0,revision=0,sampledAt=0;uint64_t visualSignature=0;int missing=0;
external::lighting::State sceneLight;
uint64_t assetRevision=0;
static constexpr unsigned PreviewOpacity=124;
uint32_t word(uint32_t p){uint32_t v=0;read(p,&v,4);return v;}
void reset(){models.clear();visuals.clear();warmKinds.clear();preview={};missing=0;decodeCursor=0;blank={};compositor.reset();transparent.clear();composed.reset();++revision;}
bool needed(const ModelKey&key){return std::find(wanted.begin(),wanted.end(),key)!=wanted.end();}
 // Missing sealed-resource pages are a transient observation failure, not
 // evidence that the model asset is absent. Keep successful models and
 // headings, but permit the failed wanted models on the next publication.
 void retryIncompleteModels(){
  for(auto&entry:models)if(!entry.second.ready&&entry.second.attempted&&needed(entry.first)){
   entry.second.attempted=false;entry.second.retry=0;
  }
 }
bool evictModel(){auto oldest=models.end();for(auto it=models.begin();it!=models.end();++it)if(!needed(it->first)&&(oldest==models.end()||it->second.used<oldest->second.used))oldest=it;if(oldest==models.end())return false;models.erase(oldest);++revision;return true;}
size_t imageBytes(){size_t n=0;for(const auto&e:models)for(const auto&v:e.second.views)n+=external::nativeimages::bytes(*v.second);return n;}
bool roomForImage(size_t cost){const size_t budget=external::nativeimages::formationBudget();if(cost>budget)return false;
 while(imageBytes()>budget-cost){Cached*owner=nullptr;int angle=-1;uint64_t oldest=UINT64_MAX;for(auto&e:models)for(const auto&v:e.second.views)if(!(needed(e.first)&&v.first==wantedFacing)&&e.second.viewUsed[v.first]<oldest){owner=&e.second;angle=v.first;oldest=owner->viewUsed[angle];}if(owner){owner->views.erase(angle);++revision;}else if(!evictModel())return false;}return true;}
ModelKey modelKey(const formation::Unit&u){
 if(u.renderFacts)return {u.type,u.renderOwner,u.renderVariant};
 int variant=-1;
 if(int(word(u.type+0x808))>0&&!uint8_t(word(u.type+0xCD5))){int n=int(word(u.pointer+0x124));if(n>=0&&n<18)variant=n;}
 return {u.type,word(u.pointer+0x21C),variant};
}
bool capture(const formation::Unit&u,Cached&cache){
 cache={};cache.used=++useSerial;cache.attempted=true;cache.retry=GetTickCount()+2000;assets.identity(process,epoch);
 if(!capturePreview(assets,u.pointer,u.type,u.id,cache.art,0))return false;
 for(;;){size_t faces=0;for(const auto&e:models)faces+=e.second.art.model.faces.size();if(faces<=400000)break;if(!evictModel()){cache.art={};return false;}}
 cache.ready=true;return true;
}
void update(const formation::Preview&next,const external::Projection&projection){
 assets.identity(process,epoch);if(assetRevision!=assets.revision()){assetRevision=assets.revision();reset();}
 auto light=external::lighting::sample(read);if(light!=sceneLight){sceneLight=light;++revision;}
 // Input may stand still indefinitely; validity is anchored by the live shared
 // context, not a timer that would make stationary previews disappear.
 visuals.clear();missing=0;wanted.clear();warmKinds.clear();preview=next;
 int facing=int(std::lround(next.facing*32/(2*formation::Pi)))&31;wantedFacing=facing;int work=0;auto started=std::chrono::steady_clock::now();auto room=[&]{return work==0||(work<512&&std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()<decodeBudgetMs);};
 // Prewarming and drawing consume the same immutable observation.
 struct Placement {ModelKey key;int x=0,y=0;bool ready=false;};
 std::array<Placement,formation::Maximum> placements{};
 for(int n=0;n<next.count;++n){
  const auto&s=next.slots[n];auto&placement=placements[n];
  if(!s.valid||!external::project(projection,s.x,s.y,s.z,placement.x,placement.y))continue;
  const auto&unit=next.units[n];
  if(!unit.id||(requirePublishedFacts?!unit.renderFacts:word(unit.pointer+0x10)!=unit.id)){++missing;continue;}
  placement.key=modelKey(unit);placement.ready=true;
  if(!needed(placement.key))wanted.push_back(placement.key);
 }
 // Inactive model entries retain their immutable poses. Only visible
 // models need live palette validation, once per update.
 for(auto&entry:models)if(needed(entry.first)&&entry.second.ready){bool changed=false;if(!refresh(assets,entry.second.art,changed,0)){entry.second.ready=false;entry.second.attempted=false;entry.second.views.clear();}else if(changed){entry.second.views.clear();++revision;}}
 roomForImage(0);
  const size_t start=next.count?decodeCursor%next.count:0;
  external::lighting::ObjectLightContext objectLights;
 for(int scanned=0;scanned<next.count;++scanned){
  const int n=int((start+scanned)%next.count);const auto&placement=placements[n];if(!placement.ready)continue;
  const auto&u=next.units[n];const auto&s=next.slots[n];const auto&key=placement.key;
  const int x=placement.x,y=placement.y;warmKinds.emplace(key,u.kind);
  auto found=models.find(key);if(found==models.end()){if(models.size()>=formation::Maximum&&!evictModel()){++missing;continue;}found=models.emplace(key,Cached{}).first;}auto&c=found->second;c.used=++useSerial;
  if(!c.ready&&room()&&(!c.attempted||int32_t(GetTickCount()-c.retry)>=0)){++work;decodeCursor=size_t(n)+1;if(!capture(u,c))c.art={};++revision;}
  if(c.ready&&partial(c.art,0)&&room()&&int32_t(GetTickCount()-c.retry)>=0){
   ++work;decodeCursor=size_t(n)+1;c.retry=GetTickCount()+2000;
   Cached recovered;
   if(capture(u,recovered)&&!partial(recovered.art,0)){c=std::move(recovered);++revision;}
  }
  if(!c.ready){++missing;continue;}
  auto it=c.views.find(facing);if(it==c.views.end()&&room()){++work;decodeCursor=size_t(n)+1;std::shared_ptr<const external::voxel::Image>rendered;external::GameView game(read);
   external::visual::Pose pose;pose.body=pose.turret=uint8_t(external::visual::previewBody(facing));pose.frame=external::visual::previewFrame(game,u.type,u.kind,facing);
   if(previewShared(assets,c.art,pose,rendered,0)&&rendered&&!rendered->incomplete){
    // Keep up to all 32 headings; the shared pixel budget owns eviction.
    if(!roomForImage(external::nativeimages::bytes(*rendered))){
     // An oversized active pose remains drawable without retaining it.
     visuals.push_back({x,y,rendered,external::lighting::object(read,u.type,std::get<1>(key),u.kind,s.x,s.y,s.z,sceneLight,&objectLights),{},n});continue;
    }
    it=c.views.emplace(facing,std::move(rendered)).first;++revision;
   }
  }
  if(it==c.views.end()){
   if(c.views.empty()){++missing;continue;}
   // A busy or incomplete pose can reuse the nearest finished heading for
   // this same model. Its placement still comes from the current slots.
   auto after=c.views.lower_bound(facing);if(after==c.views.end())after=c.views.begin();
   auto before=std::prev(after==c.views.begin()?c.views.end():after);
   it=((after->first-facing+32)&31)<=((facing-before->first+32)&31)?after:before;
  }
  auto image=it->second;c.viewUsed[it->first]=++useSerial;
   visuals.push_back({x,y,image,external::lighting::object(read,u.type,std::get<1>(key),u.kind,s.x,s.y,s.z,sceneLight,&objectLights),{},n});
 }
 std::sort(visuals.begin(),visuals.end(),[](const Visual&a,const Visual&b){if(a.y!=b.y)return a.y<b.y;if(a.x!=b.x)return a.x<b.x;return std::less<const external::voxel::Image*>{}(a.image.get(),b.image.get());});
 uint64_t hash=(uint64_t(revision)<<32)^uint64_t(facing+1)*1099511628211ull^uint64_t(next.shape+1)*16777619ull^missing;for(const auto&v:visuals){hash=(hash^uint32_t(v.x))*1099511628211ull;hash=(hash^uint32_t(v.y))*1099511628211ull;hash=(hash^uintptr_t(v.image.get()))*1099511628211ull;hash=(hash^uint32_t(v.light.intensity))*1099511628211ull;for(int c:v.light.tint)hash=(hash^uint32_t(c))*1099511628211ull;}if(hash!=visualSignature){visualSignature=hash;++paintRevision;}
}
// Prewarm nearby missing headings incrementally, only after the current
// visible formation is ready. Never turn this into an unbounded 32-way job.
void warmHeadings(unsigned limit=2){
 if(missing||!preview.count||external::nativeimages::pressureActive.load(std::memory_order_relaxed))return;
 const auto start=std::chrono::steady_clock::now();unsigned done=0;
 for(int distance=1;distance<=16&&done<limit;++distance)for(int sign:{1,-1}){
  const int facing=(wantedFacing+32+sign*distance)&31;
  for(const auto&entry:warmKinds){
   if(done>=limit||(done&&std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()>=2.))return;
   auto it=models.find(entry.first);if(it==models.end()||!it->second.ready||it->second.views.count(facing))continue;
   auto&c=it->second;external::GameView game(read);external::visual::Pose pose;
   pose.body=pose.turret=uint8_t(external::visual::previewBody(facing));pose.frame=external::visual::previewFrame(game,std::get<0>(entry.first),entry.second,facing);
   // Speculative headings may fill free capacity, but may not evict
   // useful cached headings and then regenerate them on the next pass.
   const size_t budget=external::nativeimages::formationBudget(),used=imageBytes();
   if(used>=budget)return;
   auto current=c.views.find(wantedFacing);
   if(current!=c.views.end()&&external::nativeimages::bytes(*current->second)>budget-used)continue;
   std::shared_ptr<const external::voxel::Image>image;++done;
   if(previewShared(assets,c.art,pose,image,0)&&image&&!image->incomplete&&external::nativeimages::bytes(*image)<=budget-used){
    c.views.emplace(facing,std::move(image));c.viewUsed[facing]=++useSerial;
   }
  }
 }
}
std::shared_ptr<const external::voxel::Image> compose(bool precision,unsigned scale,unsigned opacity=PreviewOpacity){
 opacity=std::min(opacity,255u);
 if(visuals.empty()){composed.reset();return {};}if(composed&&composedRevision==paintRevision&&compositePrecision==precision&&compositeScale==scale&&compositeOpacity==opacity)return composed;int left=INT32_MAX,top=INT32_MAX,right=INT32_MIN,bottom=INT32_MIN;for(const auto&v:visuals){int sample=std::max(1,v.image->rasterScale);left=std::min(left,v.x+v.image->x/sample-8);top=std::min(top,v.y+v.image->y/sample-8);right=std::max(right,v.x+(v.image->x+v.image->width)/sample+8);bottom=std::max(bottom,v.y+(v.image->y+v.image->height)/sample+8);}int w=right-left,h=bottom-top;if(w<1||h<1||w>8192||h>8192||uint64_t(w)*h>16*1024*1024)return {};
 if(blank.width()!=w||blank.height()!=h){if(!blank.reset(w,h))return {};transparent.assign(size_t(w)*h,0);compositor.reset();}auto mode=precision?external::colorprecision::Mode::SmoothRGB:external::colorprecision::Mode::NativeSteps;if(!compositor.prepare(blank,transparent,w,h,0,0,w,h,1,mode,scale))return {};
 for(const auto&v:visuals)compositor.blit(*v.image,float(v.x-left),float(v.y-top),1,1,float(v.y),v.light,1,0,v.image,{},v.material);auto image=std::make_shared<external::voxel::Image>();if(!compositor.finish(image->pixels,true))return {};image->width=w;image->height=h;image->x=left;image->y=top;image->intrinsicAlpha=true;if(opacity<255)for(auto&pixel:image->pixels){uint32_t next=0;for(int shift:{0,8,16,24})next|=((((pixel>>shift)&255)*opacity+127)/255)<<shift;pixel=next;}composed=image;composedRevision=paintRevision;compositePrecision=precision;compositeScale=scale;compositeOpacity=opacity;return image;
}

};
}
