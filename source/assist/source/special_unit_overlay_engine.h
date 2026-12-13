#pragma once
#include "formation_engine.h"
#include "special_unit_pose.h"
#include "../../external_reader/source/enemy_markers.h"
#include "../../external_reader/source/special_model_visibility.h"
#include <unordered_map>
namespace specialoverlay {
inline bool enabled(bool special,int mode){return special&&mode==1;}
inline uint64_t identity(const external::enemies::Marker&m){return (uint64_t(m.object)<<32)|m.id;}
struct Identity {uint32_t object=0,id=0,type=0,owner=0;
 bool operator<(const Identity&b)const{return std::tie(object,id,type,owner)<std::tie(b.object,b.id,b.type,b.owner);}
};
inline bool containsIdentities(const std::vector<Identity>&current,const std::vector<Identity>&drawn){
 return std::includes(current.begin(),current.end(),drawn.begin(),drawn.end());
}
class IdentityIndex {
 std::vector<Identity> identities_;
public:
 void reset(){identities_.clear();}
 void build(const external::enemies::Frame&current){
  identities_.clear();const int count=std::clamp(current.count,0,external::enemies::Maximum);identities_.reserve(count);
  for(int i=0;i<count;++i){const auto&m=current.items[i];identities_.push_back({m.object,m.id,m.type,m.owner});}
  std::sort(identities_.begin(),identities_.end());
 }
 bool contains(const std::vector<Identity>&drawn)const{return containsIdentities(identities_,drawn);}
};
inline bool stillPresent(const std::vector<Identity>&drawn,const external::enemies::Frame&current){
 IdentityIndex index;index.build(current);return index.contains(drawn);
}
template<class Reader,class Assets>class Renderer {
 using Preview=formationengine::Renderer<Reader,Assets>;
 Reader&reader_;Assets&assets_;
 struct Retained {uint32_t type=0,owner=0,tick=0;std::shared_ptr<const external::voxel::Image> image,visible;unsigned opacity=255;};
 std::unordered_map<uint64_t,Retained> retained_;
 std::unordered_map<uint64_t,specialpose::IdleClock> idle_;
 using Image=external::voxel::Image;
 using ImagePtr=std::shared_ptr<const Image>;
 struct AlphaEntry {ImagePtr image;size_t pixels=0;uint64_t used=0;};
 std::map<std::pair<ImagePtr,unsigned>,AlphaEntry> alpha_;
 size_t alphaPixels_=0;uint64_t alphaSerial_=0;
 // The native packed translucency operator expects an opaque framebuffer.
 // This additive overlay instead needs premultiplied alpha. Transform a
 // bounded cached presentation image, never the shared native material.
 static bool fade(const Image&in,Image&out,unsigned opacity){
  if(!external::gpuvoxel::materialize(in,out))return false;
  out.attachments.clear();
  out.intrinsicAlpha=true;out.nativeDepth.enabled=false;out.nativeBlend=0;out.blendSource.reset();out.sourcePalette.reset();
  for(auto&p:out.pixels){uint32_t v=0;for(int sh:{0,8,16,24})v|=((((p>>sh)&255)*opacity+127)/255)<<sh;p=v;}
  // A concealed actor must not add a second ground shadow over native pixels.
  for(const auto&part:in.attachments)if(!part.shadow){Image next;if(!fade(part,next,opacity))return false;out.attachments.push_back(std::move(next));}
  return true;
 }
 template<class Room>ImagePtr presented(const ImagePtr&image,unsigned opacity,Room room,unsigned&work){
  if(opacity==255)return image;
  const auto key=std::make_pair(image,opacity);auto old=alpha_.find(key);
  if(old!=alpha_.end()){old->second.used=++alphaSerial_;return old->second.image;}
  if(!room())return {};++work;
  constexpr size_t cap=4*1024*1024;
  if(external::camera::pixels(*image)>cap)return {};
  auto out=std::make_shared<Image>();if(!fade(*image,*out,opacity))return {};
  const size_t pixels=external::camera::pixels(*out)+external::camera::pixels(*image);if(pixels>cap)return {};
  while(!alpha_.empty()&&(alpha_.size()>=256||alphaPixels_+pixels>cap)){
   auto oldest=alpha_.begin();for(auto i=alpha_.begin();i!=alpha_.end();++i)if(i->second.used<oldest->second.used)oldest=i;
   alphaPixels_-=oldest->second.pixels;alpha_.erase(oldest);
  }
  alphaPixels_+=pixels;alpha_.emplace(key,AlphaEntry{out,pixels,++alphaSerial_});return out;
 }
 template<class Game>static void animateShip(Game&game,const formation::Unit&u,int logicFrame,external::visual::Pose&pose,specialpose::IdleClock&clock){
  if(u.kind!=2||pose.voxel||pose.sequence==1){clock={};return;}
  const auto p=u.pointer,t=u.type,loco=game.template get<uint32_t>(p+0x674);
  // YRpp ShipLocomotionClass: ILocomotion at +4, IsDriving at
  // complete object +0x63 (interface +0x5f). Require vtable and LinkedTo.
  if(loco<0x10000||loco>0xffffff90u||game.template get<uint32_t>(loco)!=0x7F2D8C||game.template get<uint32_t>(loco+8)!=p){clock={};return;}
  const bool moving=game.template get<uint8_t>(loco+0x5F)!=0;
  const int walk=game.template get<int8_t>(t+0xE5C),stand=game.template get<int>(t+0xE1C);
  const int count=!moving&&stand>0?stand:walk;
  const int start=game.template get<int>(t+(!moving&&stand>0?0xE28:0xE2C));
  const int native=game.template get<int>(p+0x538,-1);
  // TechnoTypeClass starts at 0x294 after the four 20-byte voxel cache indexes;
  // WalkRate/IdleRate are its first two int fields.
  const int idleRate=game.template get<int>(t+0x298);
  if(count<=0||count>127||native<0||start<0||start>=8192){clock={};return;}
  const int direction=game.template get<int>(t+0xE3C)==8?((unsigned(pose.rawBody)+4096)/8192+1)&7:0;
  int stage=native%count;
  if(moving){clock={};}
  else if(idleRate>0){stage=clock.sample(t,game.template get<uint32_t>(p+0x21C),native,logicFrame,idleRate,count);}
  else {clock={};if(stand>0)stage=0;}
  const int selected=start+direction*count+stage;
  if(selected>=0&&selected<8192){pose.frame=selected;pose.sequence=!moving&&stand>0?2:3;}
 }
public:
 Preview paint;std::vector<Identity> identities;uint64_t signature=0;
 Renderer(Reader&r,Assets&a):reader_(r),assets_(a),paint(r,a){}
 void reset(){paint.reset();identities.clear();retained_.clear();idle_.clear();alpha_.clear();alphaPixels_=0;alphaSerial_=0;signature=0;}
 void update(const std::vector<external::enemies::Marker>&targets,const external::Projection&projection,int logicFrame,uint32_t observer=0){
  assets_.identity(paint.process,paint.epoch);
  if(paint.assetRevision!=assets_.revision()){paint.assetRevision=assets_.revision();reset();}
  paint.visuals.clear();paint.wanted.clear();identities.clear();paint.missing=0;
  external::GameView game(paint.read);if(!observer)observer=game.template get<uint32_t>(0xA83D4C);
  external::lighting::ObjectLightContext lights;
  struct Candidate {formation::Unit unit;int sx,sy;typename Preview::ModelKey key;};std::vector<Candidate> candidates;
  candidates.reserve(targets.size());
  for(const auto&m:targets){
   const auto p=m.object;int kind=game.kind(p);
   if(kind!=m.kind||kind<0||kind>2||game.template get<uint32_t>(p+0x10)!=m.id||game.type(p,kind)!=m.type||game.template get<uint32_t>(p+0x21C)!=m.owner||
      game.template get<int>(p+0x6C)<=0||!game.template get<uint8_t>(p+0x74)||game.template get<uint8_t>(p+0x81)||!game.template get<uint8_t>(p+0x90)||
      game.template get<uint32_t>(p+0x11C)||!external::enemies::modelNeeded(paint.read,p,m.type,kind,observer,logicFrame))continue;
   const int x=game.template get<int>(p+0x9C,INT32_MIN),y=game.template get<int>(p+0xA0,INT32_MIN),z=game.template get<int>(p+0xA4,INT32_MIN);int sx,sy;
   if(x<0||y<0||x>=512*256||y>=512*256||!external::project(projection,x,y,z,sx,sy)||sx < -512||sy < -512||sx>projection.width+512||sy>projection.height+512)continue;
   formation::Unit u{m.id,p,m.type,0,m.color,x,y,z,kind};auto key=paint.modelKey(u);paint.wanted.push_back(key);candidates.push_back({u,sx,sy,key});
  }
  // Candidates are checked in the actual Scene publication as well as the
  // Tactical producer. A surfaced actor owes no palette/raster work.
  if(candidates.empty()){retained_.clear();idle_.clear();if(signature){signature=0;++paint.paintRevision;}return;}
  auto scene=external::lighting::sample(paint.read);
  for(auto&entry:paint.models){if(!entry.second.ready||!paint.needed(entry.first))continue;bool changed=false;if(!Preview::refresh(assets_,entry.second.art,changed,0)){entry.second.ready=false;entry.second.attempted=false;}else if(changed)entry.second.views.clear();}
  std::unordered_map<uint64_t,Retained> retained;std::unordered_map<uint64_t,specialpose::IdleClock> idle;const auto now=GetTickCount();
  unsigned work=0;auto start=std::chrono::steady_clock::now();auto room=[&]{return !work||(work<512&&std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<paint.decodeBudgetMs);};
  const size_t first=candidates.empty()?0:paint.decodeCursor%candidates.size();
  for(size_t scanned=0;scanned<candidates.size();++scanned){const auto index=(first+scanned)%candidates.size();const auto&v=candidates[index];const auto&u=v.unit;
   auto found=paint.models.find(v.key);if(found==paint.models.end()){if(paint.models.size()>=formation::Maximum&&!paint.evictModel()){++paint.missing;continue;}found=paint.models.emplace(v.key,typename Preview::Cached{}).first;}auto&cache=found->second;cache.used=++paint.useSerial;
   if(!cache.ready&&room()&&(!cache.attempted||int32_t(GetTickCount()-cache.retry)>=0)){++work;paint.decodeCursor=index+1;
    if(!paint.capture(u,cache)){cache.art={};if(!reader_.worldFrameComplete())cache.attempted=false;}}
   // Actual headings and animation, with the real Type/House. The instance
   // presentation below distinguishes concealed and surfaced states.
   const auto owner=std::get<1>(v.key);const uint64_t id=(uint64_t(u.pointer)<<32)|u.id;uint32_t renderedAt=now;
   std::shared_ptr<const external::voxel::Image> image;
   auto&clock=idle[id];if(auto prior=idle_.find(id);prior!=idle_.end())clock=prior->second;
   if(cache.ready&&room()){++work;paint.decodeCursor=index+1;
    auto pose=external::visual::pose(game,u.pointer,u.type,u.kind,logicFrame);
    animateShip(game,u,logicFrame,pose,clock);
    if(!Preview::shared(assets_,cache.art,pose,image,0)||!image||image->incomplete)image.reset();
   }
   const bool fresh=bool(image);auto old=retained_.find(id);
   const bool hold=old!=retained_.end()&&old->second.type==u.type&&old->second.owner==owner&&uint32_t(now-old->second.tick)<150;
   if(!image){++paint.missing;
    // Budget pressure must not alternate whole subsets on/off. Reuse only
    // the same live identity's recent pose, at its freshly sampled position.
    // A reused pose never renews this deadline, and dead/removed units never
    // enter candidates, so they cannot inherit the hold.
    if(!hold)continue;
    image=old->second.image;renderedAt=old->second.tick;
   }
   const int cloak=game.template get<int>(u.pointer+0x220),progress=game.template get<int>(u.pointer+0x224);
   int stages=0;if((cloak==1||cloak==3)&&progress>0){const auto rules=game.template get<uint32_t>(0x8871E0);if(rules>=0x10000)stages=game.template get<int>(rules+0x628);}
   const unsigned opacity=specialpose::opacity(cloak,progress,stages);
   // Decode and premultiply are one admitted actor operation. Checking the
   // wall-clock budget between them can discard every newly animated frame.
   // The conversion still uses the existing bounded image/cache limits.
   ImagePtr visible;
   if(hold&&old->second.image==image&&old->second.opacity==opacity)visible=old->second.visible;
   if(!visible)visible=presented(image,opacity,[&]{return fresh||room();},work);
   if(!visible){
    if(fresh)++paint.missing;
    // Keep only a genuinely complete prior presentation of this live actor;
    // do not renew its deadline on a failed conversion or change cloak state.
    if(!hold||old->second.opacity!=opacity||!old->second.visible)continue;
    image=old->second.image;visible=old->second.visible;renderedAt=old->second.tick;
   }
   retained.emplace(id,Retained{u.type,owner,renderedAt,image,visible,opacity});
   external::camera::Material material;
   if(u.kind==2){const int waterline=game.template get<int16_t>(u.pointer+0x3CA);
    // Same absolute waterline convention as radar_scene, converted into the
    // tactical projection's local anchor. A zero field means no clip.
    if(waterline>0)material.clipBottom=float(waterline-projection.cameraY-v.sy);}
   paint.visuals.push_back({v.sx,v.sy,visible,external::lighting::object(paint.read,u.type,std::get<1>(v.key),u.kind,u.x,u.y,u.z,scene,&lights),material});
   identities.push_back({u.pointer,u.id,u.type,owner});
  }
  retained_.swap(retained);idle_.swap(idle);std::sort(identities.begin(),identities.end());
  std::sort(paint.visuals.begin(),paint.visuals.end(),[](const auto&a,const auto&b){if(a.y!=b.y)return a.y<b.y;if(a.x!=b.x)return a.x<b.x;return std::less<const external::voxel::Image*>{}(a.image.get(),b.image.get());});
  uint64_t hash=1469598103934665603ull;auto mix=[&](uint64_t v){hash=(hash^v)*1099511628211ull;};
  for(const auto&v:paint.visuals){mix(uint32_t(v.x));mix(uint32_t(v.y));mix(uintptr_t(v.image.get()));mix(v.light.intensity);mix(uint32_t(int(v.material.clipBottom)));for(auto c:v.light.tint)mix(c);}
  if(hash!=signature){signature=hash;++paint.paintRevision;}
 }
 std::shared_ptr<const external::voxel::Image> compose(bool precision,unsigned scale){return paint.compose(precision,scale,255);}
};
}
