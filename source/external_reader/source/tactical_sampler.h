#pragma once
#include "../../assist/source/protocol.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include <array>
#include <cstring>
#include <unordered_set>
#include "game_view.h"
#include "crate_observation.h"
#include "layout_probe.h"
#include "catalogue_stamp.h"
#include "display_state.h"
#include "enemy_markers.h"
#include "special_model_visibility.h"
#include "unit_status.h"
#include "projection.h"
#include "owned_marker_projection.h"
#include "../../shared/source/native_viewport_projection.h"
#include "idle_aircraft.h"
#include "unit_info_panel_model.h"
#include "prepared_display.h"
#include <unordered_map>
namespace external {
template<class Read> class TacticalSampler {
 Read read_;assist::Snapshot state_{};layout::Result probe_{};
 unitpanel::Model panel_{},publishedPanel_{};bool unitPanelEnabled_=false;uint32_t house_=0,serial_=0;int lastFrame_=-1;
 uint32_t sharedMatch_=0;
 catalogue::Dependencies catalogueDependencies_;
 uint64_t catalogueHash_=0;uint32_t catalogueAt_=0;bool catalogueReady_=false;
 int sceneFrame_=-1,sceneX_=0,sceneY_=0,sceneWidth_=0,sceneHeight_=0;uint32_t sceneFlags_=0,selectionHash_=0,sceneAt_=0;
 struct LabelSource {uint32_t object=0,id=0,type=0,owner=0;int kind=-1;bool selected=false;};
 LabelSource labelSources_[assist::MaxLabels]{};display::State display_{};
 nativeviewportprojection::Transform viewport_{},sampledViewport_{};bool viewportReady_=true;
 status::Frame statuses_{},publishedStatuses_{};uint32_t statusOptions_=0,sceneStatusOptions_=0;
 enemies::Frame enemies_{},publishedEnemies_{},specialEnemies_{},publishedSpecialEnemies_{};
 int publishedCameraX_=0,publishedCameraY_=0;
 bool sealedVisual_=false,panelCurrent_=false,sceneSuperweapons_=true,cratesComplete_=false;
 static constexpr uint32_t CrateHoldMs=250;
 uint32_t retainedCrateTick_=0,publishedRetainedCrateTick_=0;
 struct CrateDisplay {
  uint32_t match=0,house=0,tick=0;
  int frame=-1,width=0,height=0,cameraX=0,cameraY=0,count=0;
  nativeviewportprojection::Transform viewport{};
  std::array<assist::CrateMark,assist::MaxCrates> items{};
 } publishedCrates_;
 // These are independent publication gates; the common roster remains strict.
 bool panelComplete_=true,enemyComplete_=true,specialComplete_=true,ownedComplete_=true,statusComplete_=true;
 static void shiftCoordinate(int&v,int64_t delta){v=int(std::clamp(int64_t(v)-delta,int64_t(INT32_MIN),int64_t(INT32_MAX)));}
 void shiftMarkers(int64_t dx,int64_t dy){
  if(!dx&&!dy)return;
  for(auto*f:{&enemies_,&specialEnemies_})for(int i=0;i<f->count;++i){shiftCoordinate(f->items[i].x,dx);shiftCoordinate(f->items[i].y,dy);}
  for(int i=0;i<statuses_.count;++i){shiftCoordinate(statuses_.items[i].x,dx);shiftCoordinate(statuses_.items[i].y,dy);}
 }
 // Owned-only display data. Positions are camera-independent screen anchors.
 enemies::Frame owned_{},publishedOwned_{};bool sceneOwned_=false;
 std::unordered_map<uint32_t, std::array<uint16_t,40>> ownedNames_;
 bool sceneEnemies_=false,specialOnly_=false,sceneSpecialOnly_=false,collectGeneral_=false,collectSpecial_=false,sceneSpecialEnabled_=false,specialModels_=false,sceneSpecialModels_=false;
 uint32_t sceneSourceSerial_=0;int sceneEnemyWidth_=0,sceneEnemyHeight_=0;uint32_t enemyOwnerSignature_=0,sceneEnemyOwners_=0;
 struct EnemyOwner {uint32_t pointer=0,color=0;int index=-1;};
 EnemyOwner enemyOwners_[32]{};int enemyOwnerCount_=0;
 struct EnemyTypeName {uint16_t text[40]{};};std::unordered_map<uint32_t,EnemyTypeName> enemyNames_;
 uint32_t typePointers_[assist::MaxTypes]{};std::unordered_set<uint32_t> stopped_;
 // Never published: each sampler owns its independent reusable observations.
 std::vector<uint32_t> aircraftScratch_,selectionScratch_,technoScratch_,houseScratch_,superweaponScratch_;
 struct FactoryState {uint32_t pointer=0,product=0,changed=0;int progress=0,balance=0;bool seen=false;};FactoryState factories_[6],committedFactories_[6];uint32_t productionAt_=0,aircraftAt_=0;
 presentation::ProductionSample production_{},committedProduction_{};
 bool productionFailed_=false,aircraftFailed_=false;
 uint32_t idleLines_=0,pausedLines_=0,activeTabs_=0;
 aircraft::Sample aircraftSample_{},publishedAircraft_{},failedAircraftRefresh_{};std::array<uint32_t,8192>publishedAircraftIDs_{};bool aircraftChanged_=false;
 void clearAircraftCandidate(){idleAircraftTick=0;idleAircraftCount=aircraftTotal=0;aircraftSample_={};aircraftChanged_=true;}
 bool captureAircraft(uint32_t house,int frame,uint32_t now,uint32_t sourceSerial){
  clearAircraftCandidate();bool complete=true;auto checked=[&](uint32_t at,void*out,size_t n){const bool ok=read_(at,out,n);complete&=ok;return ok;};
  GameView<decltype(checked)> view(checked);auto&objects=aircraftScratch_;if(!view.vecChecked(0xA8E390,objects,8192))return false;
  aircraft::Inspect<decltype(checked)>planes{checked};
  for(uint32_t p:objects)if(planes.valid(p,house)){++aircraftTotal;if(planes.idle(p,house)){uint32_t id=0;if(checked(p+0x10,&id,4)&&id)idleAircraftIDs[idleAircraftCount++]=id;}}
  if(!complete){clearAircraftCandidate();return false;}
  std::sort(idleAircraftIDs,idleAircraftIDs+idleAircraftCount);idleAircraftTick=now;
  aircraftSample_={state_.match,now,sourceSerial,frame,idleAircraftCount,aircraftTotal};return true;
 }
 template<class R,class Work>static auto isolated(R r,Work work,int)->decltype(r.isolatedVisual(work)){return r.isolatedVisual(work);}
 template<class R,class Work>static bool isolated(R,Work work,long){return work();}
 template<class Work>void featureRead(bool&complete,Work work){
  if(sealedVisual_){const bool ok=isolated(read_,[&]{work();return true;},0);complete=complete&&ok;}
  else work();
 }
 void scanSuperweapons(uint32_t house,int frame,bool requested){
  state_.swCount=0;
  if(!requested)return;
  bool complete=true;
  featureRead(complete,[&]{
   auto&supers=superweaponScratch_;vecInto(house+0x254,supers,256);
   for(size_t i=0;i<supers.size()&&state_.swCount<assist::MaxSW;++i){
    const uint32_t p=supers[i];
    if(!p||get<uint32_t>(p+0x2C)!=house||!get<uint8_t>(p+0x6D))continue;
    const uint32_t t=get<uint32_t>(p+0x28);if(!t)continue;
    auto&d=state_.supers[state_.swCount++];d={};read_(t+0x24,d.id,23);name(t,d.name);d.index=int(i);
    d.frames=assist::remaining(get<int>(p+0x30),get<int>(p+0x38),frame);
    d.ready=!get<uint8_t>(p+0x70)&&(get<uint8_t>(t+0xE5)?get<int>(p+0x7C)!=0:get<uint8_t>(p+0x6F)!=0);
   }
  });
  if(!complete){state_.swCount=0;sceneFrame_=-1;}
 }
 void retainCrates(uint32_t now){
  const auto&old=publishedCrates_;
  state_.crateCount=0;
  if(!old.tick||old.match!=state_.match||old.house!=house_||old.frame>state_.frame||
     old.width!=state_.width||old.height!=state_.height||old.viewport!=sampledViewport_||
     uint32_t(now-old.tick)>=CrateHoldMs)return;
  state_.crateCount=old.count;
  retainedCrateTick_=old.tick;
  const int64_t dx=int64_t(state_.cameraX)-old.cameraX,dy=int64_t(state_.cameraY)-old.cameraY;
  for(int i=0;i<old.count;++i){
   auto&mark=state_.crates[i];mark=old.items[i];
   shiftCoordinate(mark.x,dx);shiftCoordinate(mark.y,dy);
  }
 }
 void commitCrates(){
  publishedRetainedCrateTick_=retainedCrateTick_;
  if(state_.status!=1||state_.renderStatus!=1){publishedCrates_={};publishedRetainedCrateTick_=0;return;}
  if(!cratesComplete_)return;
  auto&out=publishedCrates_;
  out.match=state_.match;out.house=house_;out.tick=state_.sampledTick;out.frame=state_.frame;
  out.width=state_.width;out.height=state_.height;out.viewport=sampledViewport_;
  out.cameraX=state_.cameraX;out.cameraY=state_.cameraY;out.count=state_.crateCount;
  std::copy_n(state_.crates,out.count,out.items.begin());
 }
 template<class Frame>bool canRetain(const Frame&prior,const Frame&candidate,uint32_t now)const{
  return prior.match==state_.match&&prior.house==candidate.house&&prior.width==candidate.width&&prior.height==candidate.height&&
   prior.frame<=state_.frame&&prior.tick&&uint32_t(now-prior.tick)<250;
 }
 void retainEnemyFrame(enemies::Frame&candidate,const enemies::Frame&prior,uint32_t now,bool compatible,bool rebase){
  if(!compatible||!canRetain(prior,candidate,now)){candidate.count=candidate.omitted=0;candidate.tick=0;return;}
  enemies::copyFrame(candidate,prior);
  if(rebase)for(int i=0;i<candidate.count;++i){shiftCoordinate(candidate.items[i].x,int64_t(state_.cameraX)-publishedCameraX_);shiftCoordinate(candidate.items[i].y,int64_t(state_.cameraY)-publishedCameraY_);}
 }
 void finishFeatures(uint32_t now,bool enemyCompatible,bool specialCompatible,bool ownedCompatible,bool statusCompatible){
  panelCurrent_=panelComplete_;
  if(!sealedVisual_)return;
  if(!panelComplete_){panel_=publishedPanel_.match==state_.match?publishedPanel_:unitpanel::Model{};sceneFrame_=-1;}
  if(!enemyComplete_){retainEnemyFrame(enemies_,publishedEnemies_,now,enemyCompatible,true);enemyNames_.clear();sceneFrame_=-1;}
  if(!specialComplete_){retainEnemyFrame(specialEnemies_,publishedSpecialEnemies_,now,specialCompatible,true);enemyNames_.clear();sceneFrame_=-1;}
  if(!ownedComplete_){retainEnemyFrame(owned_,publishedOwned_,now,ownedCompatible,false);ownedNames_.clear();sceneFrame_=-1;}
  if(!statusComplete_){
   if(statusCompatible&&canRetain(publishedStatuses_,statuses_,now)){statuses_=publishedStatuses_;for(int i=0;i<statuses_.count;++i){shiftCoordinate(statuses_.items[i].x,int64_t(state_.cameraX)-publishedCameraX_);shiftCoordinate(statuses_.items[i].y,int64_t(state_.cameraY)-publishedCameraY_);}}
   else{statuses_.count=0;statuses_.tick=0;}
   sceneFrame_=-1;
  }
 }
 bool tryAircraft(uint32_t house,int frame,uint32_t now,uint32_t serial){
  const bool ok=isolated(read_,[&]{return captureAircraft(house,frame,now,serial);},0);
  aircraftFailed_=!ok;
  if(!ok&&sealedVisual_){
   // Keep the last committed aircraft sample with its original timestamp.
   aircraftSample_=publishedAircraft_;idleAircraftTick=publishedAircraft_.tick;idleAircraftCount=publishedAircraft_.count;aircraftTotal=publishedAircraft_.total;
   std::copy_n(publishedAircraftIDs_.begin(),idleAircraftCount,idleAircraftIDs);aircraftChanged_=false;
  }
  return ok;
 }
 template<class R>static auto current(R r,uint32_t p,void*out,size_t n,int)->decltype(r.live(p,out,n)){return r.live(p,out,n);}
 template<class R>static bool current(R r,uint32_t p,void*out,size_t n,long){return r(p,out,n);}
 template<class T>T uiValue(uint32_t p,T fallback={}){T value{};return current(read_,p,&value,sizeof value,0)?value:fallback;}
 template<class T>T get(uint32_t a,T fallback={}){T v{};return read_(a,&v,sizeof v)?v:fallback;}
 bool vecInto(uint32_t a,std::vector<uint32_t>&out,int maximum=16384){
  const bool selected=a==0xA8ECB8; // local UI selection is independent of world capture
  const uint32_t items=selected?uiValue<uint32_t>(a+4):get<uint32_t>(a+4);
  const int cap=selected?uiValue<int>(a+8,-1):get<int>(a+8,-1);
  const int n=selected?uiValue<int>(a+16,-1):get<int>(a+16,-1);
  if(n<0||n>maximum||cap<n||cap>65536||(n&&items<0x10000)){out.clear();return false;}
  out.resize(size_t(n));
  if(n&&!(selected?current(read_,items,out.data(),out.size()*4,0):read_(items,out.data(),out.size()*4))){out.clear();return false;}
  return true;
 }
 std::vector<uint32_t> vec(uint32_t a,int maximum=16384){
  std::vector<uint32_t>out;vecInto(a,out,maximum);return out;
 }
 // The native selection list is local UI state. Read one coherent list per
 // projection instead of performing one live RPM for every owned actor.
 bool selectionSnapshot(std::vector<uint32_t>&out){
  uint32_t before[4]{},after[4]{};
  constexpr uint32_t at=0xA8ECB8+4;
  if(!current(read_,at,before,sizeof before,0))return false;
  const int cap=int(before[1]),count=int(before[3]);
  if(count<0||count>4096||cap<count||cap>65536||(count&&before[0]<0x10000))return false;
  out.resize(size_t(count));
  if(count&&!current(read_,before[0],out.data(),size_t(count)*4,0))return false;
  return current(read_,at,after,sizeof after,0)&&before[0]==after[0]&&before[1]==after[1]&&before[3]==after[3];
 }
 int kind(uint32_t p){uint32_t v=get<uint32_t>(p);return v==0x7F5C70?2:v==0x7EB058?1:v==0x7E3EBC?3:v==0x7E22A4?0:-1;}
 uint32_t type(uint32_t p,int k){return get<uint32_t>(p+(k==3?0x520:k==1?0x6C0:0x6C4));}
 void name(uint32_t type,uint16_t*out){uint32_t p=get<uint32_t>(type+0x60);uint16_t s[40]{};if(p>=0x10000&&read_(p,s,sizeof s)){std::memcpy(out,s,sizeof s);out[39]=0;}else{char id[24]{};read_(type+0x24,id,23);for(int j=0;j<23;++j)out[j]=uint8_t(id[j]);}}
 const EnemyOwner* enemyOwner(uint32_t owner)const{
  for(int i=0;i<enemyOwnerCount_;++i)if(enemyOwners_[i].pointer==owner)return &enemyOwners_[i];return nullptr;
 }
 void enemyOwners(const std::vector<uint32_t>&houses,uint32_t local){
  enemyOwnerCount_=0;enemyOwnerSignature_=2166136261u;uint32_t allies=get<uint32_t>(local+0x5788,0xffffffffu);
  for(uint32_t owner:houses){if(owner<0x10000||owner==local||enemyOwnerCount_>=32)continue;
   int index=get<int>(owner+0x30,-1);uint32_t country=get<uint32_t>(owner+0x34);
   if(index<0||index>=32||(allies&(1u<<index))||country<0x10000||get<uint8_t>(country+0x1A6,1))continue;
   uint8_t rgb[3]={255,90,90};read_(owner+22265,rgb,3);
   enemyOwners_[enemyOwnerCount_++]={owner,0xff000000u|(uint32_t(rgb[0])<<16)|(uint32_t(rgb[1])<<8)|rgb[2],index};
   enemyOwnerSignature_=(enemyOwnerSignature_^owner)*16777619u;
  }
 }
 bool refreshEnemies(const Projection&proj){
  auto refresh=[&](enemies::Frame&frame,bool special,bool models){
   for(int i=0;i<frame.count;++i){auto&m=frame.items[i];const auto*owner=enemyOwner(m.owner);
    if(!owner||kind(m.object)!=m.kind||get<uint32_t>(m.object+0x10)!=m.id||type(m.object,m.kind)!=m.type||
       get<uint32_t>(m.object+0x21C)!=m.owner||get<int>(m.object+0x6C)<=0||!get<uint8_t>(m.object+0x74)||
       get<uint8_t>(m.object+0x81)||!get<uint8_t>(m.object+0x90)||(m.kind!=3&&get<uint32_t>(m.object+0x11C,0xffffffffu)))return false;
    int x=INT32_MIN,y=INT32_MIN;m.worldX=get<int>(m.object+0x9C,INT32_MIN);m.worldY=get<int>(m.object+0xA0,INT32_MIN);
    project(proj,m.worldX,m.worldY,get<int>(m.object+0xA4,INT32_MIN),x,y);
    if(x==INT32_MIN||y==INT32_MIN||(special&&!specialEnemy(m.object,m.type,m.kind,models)))return false;
    m.x=x;m.y=y;m.color=owner->color;m.player=owner->index;
   }return true;
  };
  return (!collectGeneral_||refresh(enemies_,specialOnly_,false))&&(!collectSpecial_||refresh(specialEnemies_,true,specialModels_));
 }
 bool specialEnemy(uint32_t p,uint32_t t,int k,bool models=false){return models?enemies::modelNeeded(read_,p,t,k,house_,state_.frame):enemies::special(read_,p,t,k);}
 void addEnemy(uint32_t p,uint32_t t,int k,uint32_t owner,const Projection&proj){
  const auto*enemy=enemyOwner(owner);if(!enemy||t<0x10000)return;
  bool common=true,carried=false;
  featureRead(common,[&]{carried=k!=3&&get<uint32_t>(p+0x11C,0xffffffffu);});
  if(!common){if(collectGeneral_)enemyComplete_=false;if(collectSpecial_)specialComplete_=false;return;}
  if(carried)return;
  bool special=false,specialReady=true,model=false,modelReady=true;
  // Text filters keep their original type-classification semantics.
  // Model mode publishes ONLY actually absent/disguised native actors.
  if(specialOnly_||(collectSpecial_&&!specialModels_))featureRead(specialReady,[&]{special=specialEnemy(p,t,k);});
  if(collectSpecial_&&specialModels_)featureRead(modelReady,[&]{model=specialEnemy(p,t,k,true);});
  if(!specialReady){if(collectSpecial_&&!specialModels_)specialComplete_=false;if(collectGeneral_&&specialOnly_)enemyComplete_=false;special=false;}
  if(!modelReady){specialComplete_=false;model=false;}
  const bool general=collectGeneral_&&(!specialOnly_||special),specific=collectSpecial_&&(specialModels_?model:special);
  if(!general&&!specific)return;
  uint32_t id=0;int x=0,y=0,worldX=0,worldY=0;bool projected=false;
  featureRead(common,[&]{id=get<uint32_t>(p+0x10);if(!id)return;
   worldX=get<int>(p+0x9C,INT32_MIN);worldY=get<int>(p+0xA0,INT32_MIN);
   projected=project(proj,worldX,worldY,get<int>(p+0xA4,INT32_MIN),x,y);
  });
  if(!common){if(general)enemyComplete_=false;if(specific)specialComplete_=false;return;}
  if(!id||!projected)return;
  const bool addGeneral=general&&enemies_.count<enemies::Maximum,addSpecial=specific&&specialEnemies_.count<enemies::Maximum;
  if(general&&!addGeneral)++enemies_.omitted;if(specific&&!addSpecial)++specialEnemies_.omitted;
  if(!addGeneral&&!addSpecial)return;
  enemies::Marker mark{};mark.object=p;mark.id=id;mark.type=t;mark.owner=owner;
  mark.color=enemy->color;mark.player=enemy->index;mark.kind=k;mark.x=x;mark.y=y;mark.worldX=worldX;mark.worldY=worldY;
  auto found=enemyNames_.find(t);if(found==enemyNames_.end()){
   if(enemyNames_.size()>=1024)enemyNames_.clear();EnemyTypeName value{};
   featureRead(common,[&]{name(t,value.text);});
   if(!common){if(general)enemyComplete_=false;if(specific)specialComplete_=false;return;}
   found=enemyNames_.emplace(t,value).first;
  }std::memcpy(mark.name,found->second.text,sizeof mark.name);
  if(addGeneral)enemies_.items[enemies_.count++]=mark;
  if(addSpecial)specialEnemies_.items[specialEnemies_.count++]=mark;
 }
 void addOwned(uint32_t p,uint32_t t,int k,uint32_t owner,uint32_t house,const Projection&proj){
  if(!ownedmarkers::local(owner,house)||t<0x10000||k<0||k>3||(k!=3&&get<uint32_t>(p+0x11C,0xffffffffu)))return;
  const uint32_t id=get<uint32_t>(p+0x10);if(!id)return;
  int x=0,y=0,wx=get<int>(p+0x9C,INT32_MIN),wy=get<int>(p+0xA0,INT32_MIN);
  if(!ownedmarkers::anchor(proj,wx,wy,get<int>(p+0xA4,INT32_MIN),x,y))return;
  if(owned_.count>=enemies::Maximum){++owned_.omitted;return;}
  auto&m=owned_.items[owned_.count++];m={};m.object=p;m.id=id;m.type=t;m.owner=house;
  m.kind=k;m.worldX=wx;m.worldY=wy;m.x=x;m.y=y;
  m.color=0xffa5e6ffu;
  auto found=ownedNames_.find(t);
  if(found==ownedNames_.end()){std::array<uint16_t,40> text{};name(t,text.data());found=ownedNames_.emplace(t,text).first;}
  std::copy(found->second.begin(),found->second.end(),m.name);
 }
 void publishEnemies(uint32_t house,int frame,uint32_t now,bool enabled){
  for(auto*f:{&enemies_,&specialEnemies_}){f->match=state_.match;f->house=house;f->frame=frame;f->tick=now;}
  if(!collectGeneral_)enemies_.count=0;if(!collectSpecial_)specialEnemies_.count=0;
  if(!enabled){enemies_.count=specialEnemies_.count=0;return;}
  auto latest=[&](uint32_t at,void*out,size_t n){return current(read_,at,out,n,0);};
  int after=-1;uint32_t currentHouse=0,tactical=0;int cameraX=INT32_MIN,cameraY=INT32_MIN;uint8_t started=0;
  bool valid=latest(0xA8ED84,&after,4)&&latest(0xA83D4C,&currentHouse,4)&&latest(0xA8E9A0,&started,1)&&
   latest(0x887324,&tactical,4)&&tactical>=0x10000&&latest(tactical+0xB0,&cameraX,4)&&latest(tactical+0xB4,&cameraY,4);
  if(!valid||!started||currentHouse!=house||after<frame||(!sealedVisual_&&after-frame>2)||!display::inspect(latest).visible()){
   enemies_.count=specialEnemies_.count=statuses_.count=0;sceneFrame_=-1;
   if(sealedVisual_)state_.renderStatus=0; // reject candidate; never publish false empty
  }else{
   // Scrolling during a read is not an object/epoch change. Keep the same
   // sample and move every overlay into the latest viewport together.
   // Dropping only enemy/status data here caused visible gaps and full rescans.
   rebaseCamera(cameraX,cameraY);
  }
 }
 bool readStatus(uint32_t p,uint32_t t,int k,uint32_t owner,const Projection&proj,status::Marker&out){
  out={};out.object=p;out.id=get<uint32_t>(p+0x10);out.type=t;out.owner=owner;out.kind=k;
  if(!out.id||!status::inspect(read_,p,k,statusOptions_,out))return false;
  int wx=get<int>(p+0x9C,INT32_MIN),wy=get<int>(p+0xA0,INT32_MIN),wz=get<int>(p+0xA4,INT32_MIN);
  if(!project(proj,wx,wy,wz,out.x,out.y))return false;
  if(wx<0||wy<0||wx>=512*256||wy>=512*256)return false;
  return true;
 }
 bool refreshStatuses(const Projection&proj){
  for(int i=0;i<statuses_.count;++i){auto&mark=statuses_.items[i];uint32_t p=mark.object;
   if(kind(p)!=mark.kind||get<uint32_t>(p+0x10)!=mark.id||type(p,mark.kind)!=mark.type||
      get<int>(p+0x6C)<=0||!get<uint8_t>(p+0x74)||get<uint8_t>(p+0x81)||!get<uint8_t>(p+0x90))return false;
   status::Marker fresh{};if(!readStatus(p,mark.type,mark.kind,get<uint32_t>(p+0x21C),proj,fresh))return false;
   mark=fresh;
  }return true;
 }
 void publishStatuses(uint32_t house,int frame,uint32_t now){
  statuses_.match=state_.match;statuses_.house=house;statuses_.tick=now;statuses_.frame=frame;
  if(!statusOptions_){statuses_.count=0;return;}
  auto latest=[&](uint32_t at,void*out,size_t n){return current(read_,at,out,n,0);};
  int after=-1;uint32_t currentHouse=0,tactical=0;int cameraX=INT32_MIN,cameraY=INT32_MIN;uint8_t started=0;
  if(!latest(0xA8ED84,&after,4)||!latest(0xA83D4C,&currentHouse,4)||!latest(0xA8E9A0,&started,1)||
     !latest(0x887324,&tactical,4)||tactical<0x10000||!latest(tactical+0xB0,&cameraX,4)||!latest(tactical+0xB4,&cameraY,4)||
     !started||currentHouse!=house||after<frame||(!sealedVisual_&&(after-frame>2||cameraX!=state_.cameraX||cameraY!=state_.cameraY))||!display::inspect(latest).visible()){
   statuses_.count=0;sceneFrame_=-1;if(sealedVisual_)state_.renderStatus=0;
  }else if(sealedVisual_)rebaseCamera(cameraX,cameraY);
 }
 int frozen(uint32_t object){
  uint32_t temporal=get<uint32_t>(object+0x278);if(temporal<0x10000||get<uint32_t>(temporal+0x28)!=object)return 0;
  int remaining=get<int>(temporal+0x48);if(remaining<=0)return 0;
  uint32_t seen[52]{};int count=0;int64_t rate=0;
  // Mirrors the raw helper chain used by GetWarpPerStep; never calls it (it writes WarpPerStep).
  for(uint32_t p=temporal;p>=0x10000&&count<52;p=get<uint32_t>(p+0x44)){
   bool loop=false;for(int j=0;j<count;++j)if(seen[j]==p)loop=true;if(loop||get<uint32_t>(p+0x28)!=object)break;seen[count++]=p;
   int step=get<int>(p+0x4C);if(step>0&&step<1000000)rate+=step;
  }
  if(!rate)return 0;return int(std::min<int64_t>(1000000,(remaining+rate-1)/rate));
 }
 int passengers(uint32_t p,int cap){
  int used=0;uint32_t q=get<uint32_t>(p+0x118),seen[256]{};int count=0;
  while(q>=0x10000&&count<256){bool loop=false;for(int j=0;j<count;++j)if(seen[j]==q)loop=true;if(loop)break;seen[count++]=q;
   int qk=kind(q);if(qk<0)break;uint32_t qt=type(q,qk);double size=get<double>(qt+0x380);if(!(size>0&&size<=128))break;
   used+=int(size);q=get<uint32_t>(q+0x30);
  }return std::min(used,cap);
 }
 // The object list/type catalogue follow simulation frames. Visible positions
 // and passenger counts follow the host display clock, including same-frame
 // changes. Revalidate identity/liveness before using a cached object pointer.
 bool refreshLabels(const Projection&proj){
  for(int i=0;i<state_.labels;++i){const auto&ref=labelSources_[i];auto&l=state_.label[i];uint32_t p=ref.object;
   if(kind(p)!=ref.kind||get<uint32_t>(p+0x10)!=ref.id||type(p,ref.kind)!=ref.type||get<uint32_t>(p+0x21C)!=ref.owner||
      get<int>(p+0x6C)<=0||!get<uint8_t>(p+0x74)||get<uint8_t>(p+0x81)||!get<uint8_t>(p+0x90))return false;
   int x=INT32_MIN,y=INT32_MIN;project(proj,get<int>(p+0x9C),get<int>(p+0xA0),get<int>(p+0xA4),x,y);
   // Off-screen is not an invalid object. A camera edge must not trigger a
   // complete object-array scan at every 2 ms display sample.
   if(x==INT32_MIN||y==INT32_MIN)return false;
   l.x=x;l.y=y;
   if(l.capacity){if(get<int>(ref.type+0x5E0)!=l.capacity)return false;int used=passengers(p,l.capacity);
    if(ref.selected)state_.used+=used-l.used;l.used=used;
   }
  }return true;
 }
 bool types(){
  return catalogueDependencies_.captureProjection(read_,[&](auto tracked){
   // Build a candidate only. A missing field is not a valid zero/default
   // value and must not replace the last complete UI catalogue.
   std::vector<assist::Type> rows;rows.reserve(assist::MaxTypes);
   std::vector<uint32_t> pointers;pointers.reserve(assist::MaxTypes);
   GameView<decltype(tracked)> view(tracked);std::vector<uint32_t> list;
   const uint32_t arrays[]={0xA8B218,0xA8E348,0xA83CE0,0xA83C68};int kinds[]={3,16,40,7};
   for(int c=0;c<4;++c){
    if(!view.vecChecked(arrays[c],list,4096))return false;
    for(size_t j=0;j<list.size()&&rows.size()<assist::MaxTypes;++j){
     const auto p=list[j];if(!p)continue;
     int level=-1;uint8_t insignificant=0,spawned=0;uint32_t owners=0;
     if(!tracked(p+0x634,&level,4)||!tracked(p+0x232,&insignificant,1)||
        !tracked(p+0xD54,&spawned,1)||!tracked(p+0x6CC,&owners,4))return false;
     if(!assist::validType(level,insignificant!=0,spawned!=0,owners))continue;
     assist::Type t{};uint32_t namePointer=0;uint8_t naval=0;
     if(!tracked(p+0x24,t.id,23)||!t.id[0]||!tracked(p+0x60,&namePointer,4)||
        !tracked(p+0xCCE,&naval,1)||!tracked(p+0x610,&t.cost,sizeof t.cost))return false;
     if(namePointer>=0x10000){
      if(!tracked(namePointer,t.name,sizeof t.name))return false;
      t.name[39]=0;
     }else for(int k=0;k<23;++k)t.name[k]=uint8_t(t.id[k]);
     t.kind=kinds[c];t.index=int(j);t.naval=naval;
     rows.push_back(t);pointers.push_back(p);
    }
   }
   std::copy(rows.begin(),rows.end(),state_.types);
   std::copy(pointers.begin(),pointers.end(),typePointers_);
   state_.typeCount=int(rows.size());return true;
  });
 }
public:
 uint32_t idleProductionMask=0,pausedProductionMask=0,idleAircraftTick=0;int idleAircraftCount=0,aircraftTotal=0;uint32_t idleAircraftIDs[8192]{};int productionTabsY=168;
 int flashCount=0,flashes[4]{};
 explicit TacticalSampler(Read read):read_(read){}
 layout::Result probe()const{return probe_;}
 display::State displayState()const{return display_;}
 const enemies::Frame& enemyMarkers()const{return enemies_;}
 const enemies::Frame& ownedMarkers()const{return publishedOwned_;}
 const enemies::Frame& specialEnemyMarkers()const{return specialEnemies_;}
 const status::Frame& unitStatuses()const{return statuses_;}
 const aircraft::Sample& idleAircraftDisplay()const{return publishedAircraft_;}
 bool aircraftSelectionCurrent()const{return !aircraftFailed_;}
 uint32_t auxiliaryFailedGroups()const{return (productionFailed_?uint32_t(presentation::Tactical::Production):0u)|(aircraftFailed_?uint32_t(presentation::Tactical::Aircraft):0u);}
 bool refreshAircraft(uint32_t sourceTick,uint32_t sourceSerial){
  if(state_.status!=1||!house_)return false;
  // A missing page cannot recover in the same sealed publication. Remember
  // only failed derived attempts; a new source or full sample may try again.
  if(failedAircraftRefresh_.frame==state_.frame&&failedAircraftRefresh_.match==state_.match&&failedAircraftRefresh_.serial==sourceSerial)return false;
  if(tryAircraft(house_,state_.frame,sourceTick,sourceSerial)){failedAircraftRefresh_={};return true;}
  failedAircraftRefresh_={state_.match,sourceTick,sourceSerial,state_.frame};return false;
 }
 const nativeviewportprojection::Transform&sampledViewport()const{return sampledViewport_;}
 void viewport(const nativeviewportprojection::Transform&t,bool ready=true){if(viewport_!=t||viewportReady_!=ready)sceneFrame_=-1;viewport_=t;viewportReady_=ready;}
 void productionReminders(uint32_t enabled,uint32_t&idle,uint32_t&paused)const{idle=paused=0;for(int i=0;i<6;++i){unsigned tab=i<4?i:3;if(!(enabled&(1u<<i))||(activeTabs_&(1u<<tab)))continue;if(idleLines_&(1u<<i))idle|=1u<<tab;if(pausedLines_&(1u<<i))paused|=1u<<tab;}}
 void reset(){
  production_=committedProduction_={};productionFailed_=aircraftFailed_=false;aircraftAt_=0;
  for(auto&f:committedFactories_)f={};
  cratesComplete_=false;retainedCrateTick_=publishedRetainedCrateTick_=0;publishedCrates_={};
  panelCurrent_=false;panelComplete_=enemyComplete_=specialComplete_=ownedComplete_=statusComplete_=false;owned_=publishedOwned_={};ownedNames_.clear();sceneOwned_=false;panel_=publishedPanel_={};catalogueDependencies_.clear();idleLines_=pausedLines_=activeTabs_=0;idleProductionMask=pausedProductionMask=idleAircraftTick=0;idleAircraftCount=aircraftTotal=0;aircraftSample_=publishedAircraft_=failedAircraftRefresh_={};aircraftChanged_=false;probe_={};catalogueHash_=0;catalogueAt_=0;catalogueReady_=false;house_=serial_=0;lastFrame_=-1;state_={};sceneFrame_=-1;sceneFlags_=selectionHash_=sceneAt_=0;flashCount=0;productionAt_=0;for(auto&f:factories_)f={};stopped_.clear();enemies_=publishedEnemies_={};specialEnemies_=publishedSpecialEnemies_={};collectGeneral_=collectSpecial_=sceneSpecialEnabled_=false;statuses_=publishedStatuses_={};statusOptions_=sceneStatusOptions_=0;sceneEnemies_=false;enemyNames_.clear();enemyOwnerCount_=0;
 }
 void stopped(const std::vector<uint32_t>&ids){stopped_.clear();stopped_.insert(ids.begin(),ids.end());}
 void displayStopped(const presentation::Options&options){
  const auto end=options.stopped.begin()+std::min<size_t>(options.stoppedCount,options.stopped.size());
  if(stopped_.size()==options.stoppedCount&&std::all_of(options.stopped.begin(),end,[&](uint32_t id){return stopped_.count(id);}))return;
  stopped_.clear();stopped_.insert(options.stopped.begin(),end);sceneFrame_=-1;
 }
 const assist::Snapshot&state()const{return state_;}
 const unitpanel::Model&selectionPanel()const{return panel_;}
 bool selectionPanelCurrent()const{return panelCurrent_;}
 bool enemyMarkersCurrent()const{return enemyComplete_;}
 bool specialEnemyMarkersCurrent()const{return specialComplete_;}
 bool ownedMarkersCurrent()const{return ownedComplete_;}
 bool unitStatusesCurrent()const{return statusComplete_;}
 bool crateDisplayCurrent(uint32_t now)const{
  return !publishedRetainedCrateTick_||uint32_t(now-publishedRetainedCrateTick_)<CrateHoldMs;
 }
 void unitPanelEnabled(bool on){if(on!=unitPanelEnabled_){panelCurrent_=false;unitPanelEnabled_=on;sceneFrame_=-1;panel_=publishedPanel_={};}}
 void worldEpoch(uint32_t epoch){if(epoch!=sharedMatch_){publishedCrates_={};owned_=publishedOwned_={};ownedNames_.clear();sceneOwned_=false;catalogueDependencies_.clear();catalogueReady_=false;catalogueHash_=0;catalogueAt_=0;state_.typeCount=0;sceneFrame_=-1;productionAt_=aircraftAt_=0;production_=committedProduction_={};productionFailed_=aircraftFailed_=false;for(auto&f:committedFactories_)f={};clearAircraftCandidate();publishedAircraft_=failedAircraftRefresh_={};aircraftChanged_=false;}sharedMatch_=epoch;}
 // A derived aircraft publication is independent of tactical marker payload.
 void commitAircraftSample(){
  if(aircraftChanged_){publishedAircraft_=aircraftSample_;std::copy_n(idleAircraftIDs,idleAircraftCount,publishedAircraftIDs_.begin());aircraftChanged_=false;}
 }
 void commitSample(){if(state_.status!=1||state_.renderStatus!=1)owned_.count=0;enemies::copyFrame(publishedOwned_,owned_);publishedPanel_=panel_;enemies::copyFrame(publishedEnemies_,enemies_);enemies::copyFrame(publishedSpecialEnemies_,specialEnemies_);publishedStatuses_=statuses_;
  publishedCameraX_=state_.cameraX;publishedCameraY_=state_.cameraY;std::copy_n(factories_,6,committedFactories_);committedProduction_=production_;commitAircraftSample();commitCrates();
 }
 uint32_t completedDisplayGroups()const{
  using Frame=presentation::Tactical;
  return (enemyComplete_?Frame::Enemies:0u)|(specialComplete_?Frame::Special:0u)|
   (ownedComplete_?Frame::Owned:0u)|(panelCurrent_?Frame::Panel:0u)|(statusComplete_?Frame::Statuses:0u);
 }
 // Wire representation of a fully evaluated tactical display frame.
 void prepareDisplay(presentation::Tactical&out,const presentation::Options&options,bool candidate=false)const{
  out.options=options;out.state=state_;out.probe=probe_;out.display=display_;
  enemies::copyFrame(out.enemies,enemies_);enemies::copyFrame(out.special,specialEnemies_);
  enemies::copyFrame(out.owned,candidate?owned_:publishedOwned_);out.statuses=statuses_;out.panel=panel_;
  out.production=candidate?production_:committedProduction_;out.productionFailed=productionFailed_;out.aircraftFailed=aircraftFailed_;
  out.aircraft=candidate?aircraftSample_:publishedAircraft_;
  if(candidate)std::copy_n(idleAircraftIDs,std::clamp(out.aircraft.count,0,8192),out.aircraftIDs.begin());
  else std::copy_n(publishedAircraftIDs_.begin(),publishedAircraft_.count,out.aircraftIDs.begin());
  out.idleLines=idleLines_;out.pausedLines=pausedLines_;out.activeTabs=activeTabs_;
  out.complete=completedDisplayGroups();
 }
 void adoptDisplay(const presentation::Tactical&in){
  using Frame=presentation::Tactical;
  state_=in.state;probe_=in.probe;display_=in.display;sampledViewport_=in.options.transform;
  enemies::copyFrame(enemies_,in.enemies);enemies::copyFrame(specialEnemies_,in.special);
  enemies::copyFrame(publishedOwned_,in.owned);statuses_=in.statuses;panel_=in.panel;
  production_=committedProduction_=in.production;productionFailed_=in.productionFailed;aircraftFailed_=in.aircraftFailed;
  publishedAircraft_=in.aircraft;idleAircraftTick=in.aircraft.tick;aircraftTotal=in.aircraft.total;
  idleAircraftCount=std::clamp(in.aircraft.count,0,8192);
  std::copy_n(in.aircraftIDs.begin(),idleAircraftCount,idleAircraftIDs);
  idleLines_=in.idleLines;pausedLines_=in.pausedLines;activeTabs_=in.activeTabs;
  enemyComplete_=in.complete&Frame::Enemies;specialComplete_=in.complete&Frame::Special;
  ownedComplete_=in.complete&Frame::Owned;panelCurrent_=(in.complete&Frame::Panel)&&!(in.retained&Frame::Panel);
  statusComplete_=in.complete&Frame::Statuses;publishedRetainedCrateTick_=0;
 }
 // Preserve independently verified catalogue and committed factory/aircraft
 // history; failed candidate dynamic results must never become published.
 void discardDisplayCandidate(){
  cratesComplete_=false;panelCurrent_=false;enemyComplete_=specialComplete_=ownedComplete_=statusComplete_=false;
  enemies::copyFrame(owned_,publishedOwned_);panel_=publishedPanel_;
  enemies_.count=specialEnemies_.count=statuses_.count=0;
  sceneFrame_=-1;sceneAt_=0;productionAt_=aircraftAt_=0;
  production_=committedProduction_;production_.apply(state_,idleLines_,pausedLines_,activeTabs_,productionTabsY);
  std::copy_n(committedFactories_,6,factories_);
  enemyNames_.clear();enemyOwnerCount_=0;
  aircraftSample_=publishedAircraft_;idleAircraftTick=publishedAircraft_.tick;
  idleAircraftCount=publishedAircraft_.count;aircraftTotal=publishedAircraft_.total;
  std::copy_n(publishedAircraftIDs_.begin(),idleAircraftCount,idleAircraftIDs);aircraftChanged_=false;
 }
 void invalidateSample(const assist::Snapshot*stable=nullptr){cratesComplete_=false;panelCurrent_=false;enemyComplete_=specialComplete_=ownedComplete_=statusComplete_=false;enemies::copyFrame(owned_,publishedOwned_);panel_=publishedPanel_;sceneFrame_=-1;catalogueReady_=false;catalogueHash_=0;sceneAt_=0;productionAt_=0;for(auto&f:factories_)f={};enemyNames_.clear();enemyOwnerCount_=0;
  if(stable){state_=*stable;enemies::copyFrame(enemies_,publishedEnemies_);enemies::copyFrame(specialEnemies_,publishedSpecialEnemies_);statuses_=publishedStatuses_;
   // The stable Snapshot may already have followed a newer camera. Restore
   // marker coordinates in that same basis, not their original capture camera.
   shiftMarkers(int64_t(stable->cameraX)-publishedCameraX_,int64_t(stable->cameraY)-publishedCameraY_);
  }else enemies_.count=specialEnemies_.count=statuses_.count=0;
  if(stable&&stable->match==publishedAircraft_.match){aircraftSample_=publishedAircraft_;idleAircraftTick=publishedAircraft_.tick;idleAircraftCount=publishedAircraft_.count;aircraftTotal=publishedAircraft_.total;std::copy_n(publishedAircraftIDs_.begin(),idleAircraftCount,idleAircraftIDs);}
  else{clearAircraftCandidate();publishedAircraft_={};}aircraftChanged_=false;}
 // Live viewport read, without changing or renewing the object sample.
 bool cameraPosition(int&x,int&y){
  if(state_.status!=1||!house_)return false;
  uint32_t tactical=0,house=0;int xy[2]{};
  if(!current(read_,0xA83D4C,&house,4,0)||house!=house_||
     !current(read_,0x887324,&tactical,4,0)||tactical<0x10000||
     !current(read_,tactical+0xB0,xy,sizeof xy,0)||
     std::abs(int64_t(xy[0]))>=1000000||std::abs(int64_t(xy[1]))>=1000000)return false;
  x=xy[0];y=xy[1];return true;
 }
 bool refreshCameraPosition(){
  int x=0,y=0;
  if(!cameraPosition(x,y)||(state_.cameraX==x&&state_.cameraY==y))return false;
  rebaseCamera(x,y);return true;
 }
 void refreshCamera(uint32_t){
  if(state_.status!=1)return;
  catalogueDependencies_.maintain(read_);
  refreshCameraPosition();
 }
 void rebaseCamera(int x,int y){
  const int64_t dx=int64_t(x)-state_.cameraX,dy=int64_t(y)-state_.cameraY;
  if(!dx&&!dy)return;state_.cameraX=x;state_.cameraY=y; // Camera-only updates cannot freshen the object sample.
  for(int i=0;i<state_.labels;++i){shiftCoordinate(state_.label[i].x,dx);shiftCoordinate(state_.label[i].y,dy);}
  for(int i=0;i<state_.crateCount;++i){shiftCoordinate(state_.crates[i].x,dx);shiftCoordinate(state_.crates[i].y,dy);}
  for(int i=0;i<state_.threatCount;++i){auto&t=state_.threats[i];shiftCoordinate(t.x,dx);shiftCoordinate(t.y,dy);shiftCoordinate(t.tx,dx);shiftCoordinate(t.ty,dy);}
  shiftMarkers(dx,dy);
 }
 void specialModelMode(bool enabled){specialModels_=enabled;}
 const assist::Snapshot&sample(uint32_t now,uint32_t flags,bool enemyMarkers=false,uint32_t statusOptions=0,uint32_t sourceSerial=0,bool specialOnly=false,bool specialMarkers=false,bool ownMarkers=false,bool sealedVisual=false,bool readSuperweapons=true,bool readCatalogue=true){
  sealedVisual_=sealedVisual;cratesComplete_=false;retainedCrateTick_=0;panelCurrent_=false;panelComplete_=enemyComplete_=specialComplete_=ownedComplete_=statusComplete_=true;specialOnly_=specialOnly;collectGeneral_=enemyMarkers;collectSpecial_=specialMarkers;
  if(!ownMarkers)owned_.count=0;
  failedAircraftRefresh_={};
  auto ui=[&](uint32_t at,void*out,size_t n){return current(read_,at,out,n,0);};
  statusOptions_=statusOptions&3;state_.sampledTick=now;state_.renderStatus=0;display_=display::inspect(ui);
  sampledViewport_=viewport_;if(!viewportReady_){panel_={};state_.labels=state_.threatCount=state_.crateCount=0;enemies_.count=specialEnemies_.count=statuses_.count=0;return state_;}
  probe_=layout::inspect(ui);
  if(probe_.stage!=layout::Stage::Ready){
   panel_={};enemies_.count=specialEnemies_.count=statuses_.count=0;
   idleProductionMask=pausedProductionMask=0;clearAircraftCandidate();state_.status=0;state_.labels=state_.selected=state_.transports=state_.used=state_.capacity=0;
   state_.typeCount=state_.swCount=state_.threatCount=state_.crateCount=0;
   house_=0;catalogueReady_=false;catalogueDependencies_.clear();return state_;
  }
  uint32_t house=get<uint32_t>(0xA83D4C);int frame=get<int>(0xA8ED84,-1);
  auto&houses=houseScratch_;vecInto(0xA80228,houses,32);if(std::find(houses.begin(),houses.end(),house)==houses.end()){
   panel_={};enemies_.count=specialEnemies_.count=statuses_.count=0;
   probe_={layout::Stage::MissingLocalHouseInList,0xA80228,house};
   idleProductionMask=pausedProductionMask=0;clearAircraftCandidate();state_.status=0;state_.labels=state_.typeCount=state_.swCount=0;
   state_.threatCount=state_.crateCount=0;house_=0;catalogueReady_=false;catalogueDependencies_.clear();return state_;
  }
  bool fresh=house!=house_||frame<lastFrame_;if(fresh){publishedCrates_={};owned_=publishedOwned_={};ownedNames_.clear();sceneOwned_=false;catalogueDependencies_.clear();++serial_;house_=house;catalogueReady_=false;catalogueHash_=0;state_.typeCount=0;for(auto&f:factories_)f={};for(auto&f:committedFactories_)f={};production_=committedProduction_={};productionFailed_=aircraftFailed_=false;aircraftAt_=0;flashCount=0;productionAt_=now-100;enemies_.count=specialEnemies_.count=statuses_.count=0;enemyNames_.clear();}lastFrame_=frame;
  if(readCatalogue)catalogueDependencies_.maintain(read_);
  if(readCatalogue&&(fresh||!catalogueAt_||uint32_t(now-catalogueAt_)>=uint32_t(catalogueReady_?500:100))){
   catalogue::Stamp stamp;catalogueAt_=now;
   if(isolated(read_,[&]{return catalogueDependencies_.capture(read_,stamp);},0)){
    if(!catalogueReady_||catalogueHash_!=stamp.hash){
     catalogueReady_=isolated(read_,[&]{return types();},0);
     if(catalogueReady_){sceneFrame_=-1;catalogueHash_=stamp.hash;}
    }
   }else{
    // A failed metadata probe cannot be repaired by rewalking the same
    // unavailable source immediately. Keep the last same-epoch UI catalogue;
    // Dependencies retains discovered pages for the next bounded probe.
    catalogueReady_=false;
   }
  }
  state_.status=1;state_.renderStatus=display_.visible()?1:0;state_.frame=frame;state_.match=sharedMatch_?sharedMatch_:serial_;state_.session=get<int>(0xA8B238);state_.chat=uiValue<uint8_t>(0xA8BC60+25);state_.credits=get<int>(house+0x30C);
  Projection proj;proj.width=state_.width=uiValue<int>(0x8A00A4);proj.height=state_.height=uiValue<int>(0x8A00A8);
  if(viewport_.active){if(!nativeviewportprojection::valid(viewport_.logical)||!nativeviewportprojection::valid(viewport_.physical)){state_.renderStatus=0;return state_;}proj.width=viewport_.logical.w;proj.height=viewport_.logical.h;}
  int priorX=state_.cameraX,priorY=state_.cameraY;
  if(!cameraPosition(proj.cameraX,proj.cameraY)){state_.renderStatus=0;return state_;}
  state_.cameraX=proj.cameraX;state_.cameraY=proj.cameraY;proj.zScale=get<double>(0xB0CD48,0.0866025403784);
  const bool showEnemies=enemyMarkers&&state_.renderStatus==1,showSpecial=specialMarkers&&state_.renderStatus==1,showEnemyData=showEnemies||showSpecial;Projection enemyProj=proj;
  if(showEnemyData){bool ownersReady=true;featureRead(ownersReady,[&]{enemyOwners(houses,house);});if(!ownersReady){enemyComplete_=specialComplete_=false;}int w=uiValue<int>(0xB0CE30),h=uiValue<int>(0xB0CE34);
   if(w>0&&w<=proj.width)enemyProj.width=w;if(h>0&&h<=proj.height)enemyProj.height=h;
  }for(auto*f:{&enemies_,&specialEnemies_}){f->width=enemyProj.width;f->height=enemyProj.height;}
  if(state_.renderStatus!=1)statusOptions_=0;statuses_.width=proj.width;statuses_.height=proj.height;
  int sw=uiValue<int>(0xB0CE30),sh=uiValue<int>(0xB0CE34);if(sw>0&&sw<statuses_.width)statuses_.width=sw;if(sh>0&&sh<statuses_.height)statuses_.height=sh;
  auto&selectedObjects=selectionScratch_;
  const bool selectionReady=sealedVisual_&&selectionSnapshot(selectedObjects);
  if(!sealedVisual_)vecInto(0xA8ECB8,selectedObjects,4096);
  else if(!selectionReady){selectedObjects.clear();panelComplete_=false;}
  uint32_t selectedHash=2166136261u;for(uint32_t p:selectedObjects)selectedHash=(selectedHash^p)*16777619u;
  if(selectionReady)std::sort(selectedObjects.begin(),selectedObjects.end());
  bool cameraChanged=proj.cameraX!=sceneX_||proj.cameraY!=sceneY_;
  const bool showOwned=ownMarkers&&state_.renderStatus==1;
  const bool enemyCompatible=!fresh&&showEnemies&&sceneEnemies_&&specialOnly_==sceneSpecialOnly_;
  const bool specialCompatible=!fresh&&showSpecial&&sceneSpecialEnabled_&&specialModels_==sceneSpecialModels_;
  const bool ownedCompatible=!fresh&&showOwned&&sceneOwned_;
  const bool statusCompatible=!fresh&&statusOptions_&&statusOptions_==sceneStatusOptions_;
  bool scene=fresh||(sealedVisual_&&(!selectionReady||sourceSerial!=sceneSourceSerial_))||readSuperweapons!=sceneSuperweapons_||showOwned!=sceneOwned_||statusOptions_!=sceneStatusOptions_||showEnemies!=sceneEnemies_||showSpecial!=sceneSpecialEnabled_||specialModels_!=sceneSpecialModels_||specialOnly_!=sceneSpecialOnly_||((specialOnly_||showSpecial)&&sourceSerial!=sceneSourceSerial_)||frame!=sceneFrame_||flags!=sceneFlags_||selectedHash!=selectionHash_||proj.width!=sceneWidth_||proj.height!=sceneHeight_||(showEnemyData&&(enemyProj.width!=sceneEnemyWidth_||enemyProj.height!=sceneEnemyHeight_||enemyOwnerSignature_!=sceneEnemyOwners_))||(cameraChanged&&uint32_t(now-sceneAt_)>=16);
  if(!scene&&enemyComplete_&&specialComplete_&&(!(specialOnly_||showSpecial)||sourceSerial)&&refreshLabels(proj)&&(!statusOptions_||refreshStatuses(proj))&&(!showEnemyData||refreshEnemies(enemyProj))){
   int dx=proj.cameraX-priorX,dy=proj.cameraY-priorY;
   for(int i=0;i<state_.crateCount;++i){state_.crates[i].x-=dx;state_.crates[i].y-=dy;}
   for(int i=0;i<state_.threatCount;++i){auto&t=state_.threats[i];t.x-=dx;t.y-=dy;t.tx-=dx;t.ty-=dy;}
   publishEnemies(house,frame,now,showEnemyData);publishStatuses(house,frame,now);panelCurrent_=panelComplete_;return state_;
  }
  sceneOwned_=showOwned;owned_.count=owned_.omitted=0;ownedNames_.clear();
  owned_.match=state_.match;owned_.house=house;owned_.frame=frame;owned_.tick=now;owned_.width=statuses_.width;owned_.height=statuses_.height;
  sceneStatusOptions_=statusOptions_;statuses_.count=0;sceneAt_=now;
  sceneFrame_=frame;sceneFlags_=flags;selectionHash_=selectedHash;sceneX_=proj.cameraX;sceneY_=proj.cameraY;sceneWidth_=proj.width;sceneHeight_=proj.height;
  sceneSourceSerial_=sourceSerial;sceneSpecialOnly_=specialOnly_;sceneEnemies_=showEnemies;sceneSpecialEnabled_=showSpecial;sceneSpecialModels_=specialModels_;sceneEnemyWidth_=enemyProj.width;sceneEnemyHeight_=enemyProj.height;sceneEnemyOwners_=enemyOwnerSignature_;enemies_.count=enemies_.omitted=specialEnemies_.count=specialEnemies_.omitted=0;
  state_.labels=state_.selected=state_.transports=state_.used=state_.capacity=state_.threatCount=state_.crateCount=0;
  if(unitPanelEnabled_)panel_.reset(state_.match,frame);else panel_={};
  GameView<Read> view(read_);auto&objects=technoScratch_;vecInto(0xA8EC78,objects);uint32_t allies=get<uint32_t>(house+0x5788);
  // A valid process handle and match flag do not prove that the YR 1.001
  // object ABI applies. Report a mismatch rather than silently showing zero
  // units if a populated array has no recognizable TechnoClass vtables.
  if(objects.size()>=4){bool anyKnown=false;
   for(size_t i=0;i<objects.size()&&i<128;++i){if(objects[i]&&kind(objects[i])>=0){anyKnown=true;break;}}
   if(!anyKnown){probe_={layout::Stage::UnrecognizedUnitLayout,0xA8EC78,uint32_t(objects.size())};
    enemies_.count=specialEnemies_.count=statuses_.count=0;
    idleProductionMask=pausedProductionMask=0;clearAircraftCandidate();state_.status=0;state_.labels=state_.typeCount=state_.swCount=0;
    state_.threatCount=state_.crateCount=0;catalogueReady_=false;return state_;}
  }
  uint32_t panelCarrier=0; // captured in the existing world-object pass
  for(auto p:objects){int k=p?kind(p):-1;if(k<0||get<int>(p+0x6C)<=0||!get<uint8_t>(p+0x74)||get<uint8_t>(p+0x81)||!get<uint8_t>(p+0x90))continue;
   uint32_t owner=get<uint32_t>(p+0x21C),t=type(p,k);bool local=owner==house;uint8_t selectedFlag=0;
   if(local){
    if(selectionReady)selectedFlag=std::binary_search(selectedObjects.begin(),selectedObjects.end(),p)?1:0;
    else if(!current(read_,p+0x83,&selectedFlag,1,0))panelComplete_=false;
   }
   const bool selected=local&&selectedFlag;if(selected){
    ++state_.selected;
    if(unitPanelEnabled_&&t>=0x10000)featureRead(panelComplete_,[&]{
     auto*g=panel_.selectedType(t,k);
     panel_.selection.add({p,get<uint32_t>(p+0x10)});
     panel_.observeMission(get<int>(p+0xAC,-1),get<int>(p+0xB4,-1));
     if(g)name(t,g->name.data());
     if(panel_.selected==1){
      panelCarrier=p;
      auto&u=panel_.single;u={};u.id=get<uint32_t>(p+0x10);u.type=t;u.kind=k;
      u.health=get<int>(p+0x6C);u.strength=get<int>(t+0xA0);
      u.ammo=get<int>(p+0x2FC,-1);u.ammoMax=get<int>(t+0x684);
      float level=get<float>(p+0x150);u.level=level>=2.f?2:level>=1.f?1:0;
      u.passengers=get<int>(p+0x114);u.capacity=(k==2)?get<int>(t+0x5E0):0;
      if(g)u.name=g->name;
     }
    });
   }
   if(showOwned&&local)featureRead(ownedComplete_,[&]{addOwned(p,t,k,owner,house,proj);});
   if(showEnemyData)addEnemy(p,t,k,owner,enemyProj);
   if(statusOptions_&&statuses_.count<status::Maximum)featureRead(statusComplete_,[&]{status::Marker mark;if(readStatus(p,t,k,owner,proj,mark))statuses_.items[statuses_.count++]=mark;});
   int cap=local&&t&&k!=3&&(flags&assist::Capacity)?get<int>(t+0x5E0):0;
   bool capacity=cap>0&&cap<=1024&&(selected||(flags&assist::AllTransports));int used=0;
   if(capacity){used=passengers(p,cap);if(selected){++state_.transports;state_.used+=used;state_.capacity+=cap;}}
   if((flags&assist::Psychic)&&view.enemy(p,house)&&state_.threatCount<assist::MaxThreats){uint32_t target=get<uint32_t>(p+0x2B4);if(view.live(target)&&get<uint32_t>(target+0x21C)==house){int sx,sy,tx,ty;if(project(proj,get<int>(p+0x9C),get<int>(p+0xA0),get<int>(p+0xA4),sx,sy)&&project(proj,get<int>(target+0x9C),get<int>(target+0xA0),get<int>(target+0xA4),tx,ty))state_.threats[state_.threatCount++]={get<uint32_t>(p+0x10),get<uint32_t>(target+0x10),sx,sy,tx,ty};}}
   int iron=(flags&assist::Iron)?assist::remaining(get<int>(p+0x18C),get<int>(p+0x194),frame):0;
   int freeze=(flags&assist::Frozen)?frozen(p):0;
   uint32_t id=get<uint32_t>(p+0x10);int advanced=local&&get<int>(p+0xAC)==6?2:local&&stopped_.count(id);
   if(!capacity&&!iron&&!freeze&&!advanced)continue;int sx,sy;if(!project(proj,get<int>(p+0x9C),get<int>(p+0xA0),get<int>(p+0xA4),sx,sy)||state_.labels>=assist::MaxLabels)continue;
   uint8_t rgb[3]={255,255,255};if(owner>=0x10000)read_(owner+22265,rgb,3);uint32_t color=0xff000000u|(uint32_t(rgb[0])<<16)|(uint32_t(rgb[1])<<8)|rgb[2];
   labelSources_[state_.labels]={p,id,t,owner,k,selected};auto&l=state_.label[state_.labels++];l={id,sx,sy,used,capacity?cap:0,iron,get<int>(p+0x1C4)!=0,advanced,color,freeze};
  }
  // Read one bounded passenger chain only when exactly one OWNED transport is
  // selected. The chain is sampled under the same WorldFrameScope as the
  // selection; the paint thread never traverses game memory.
  if(unitPanelEnabled_&&panel_.selected==1&&panel_.single.kind==2&&panel_.single.capacity>0)featureRead(panelComplete_,[&]{
   const uint32_t carrier=panelCarrier;
   if(carrier){
    const int expected=get<int>(carrier+0x114,-1);
    uint32_t q=get<uint32_t>(carrier+0x118);
    if(expected<0||expected>256)panel_.passengersComplete=false;
    else{
     uint32_t visited[unitpanel::MaxPassengers]{};unsigned seen=0;
     while(q&&seen<unsigned(expected)&&seen<unitpanel::MaxPassengers){
      bool repeated=false;for(unsigned j=0;j<seen;++j)if(visited[j]==q)repeated=true;
      if(q<0x10000||repeated||get<uint32_t>(q+0x11C)!=carrier||get<int>(q+0x6C)<=0){
       panel_.passengersComplete=false;break;
      }
      int pk=kind(q);uint32_t pt=pk>=0?type(q,pk):0;
      if(pk<0||pt<0x10000){panel_.passengersComplete=false;break;}
      visited[seen++]=q;unitpanel::Unit u{};
      u.type=pt;u.kind=pk;u.id=get<uint32_t>(q+0x10);
      u.health=get<int>(q+0x6C);u.strength=get<int>(pt+0xA0);
      name(pt,u.name.data());panel_.appendPassenger(u);
      q=get<uint32_t>(q+0x30);
     }
     if(!unitpanel::validCargoCount(expected,seen,q==0))panel_.passengersComplete=false;
    }
   }else panel_.passengersComplete=false;
  });
  sceneSuperweapons_=readSuperweapons;scanSuperweapons(house,frame,readSuperweapons);
  if(!productionAt_||uint32_t(now-productionAt_)>=100){
   productionAt_=now;bool productionComplete=true;
   featureRead(productionComplete,[&]{
   idleProductionMask=pausedProductionMask=0;state_.factories=state_.busyFactories=state_.pausedFactories=state_.completedFactories=0;
   // YRpp House::Primary_ForBuildings/Defenses/Infantry/Vehicles/Ships/Aircraft.
   const uint32_t offsets[]={0x53BC,0x53CC,0x53B0,0x53B4,0x53B8,0x53AC};
   // Sidebar cameo counts and tab position are local UI state; pausing the
   // simulation must not expire them from the shared world sample.
   idleLines_=pausedLines_=activeTabs_=0;
   for(int i=0;i<6;++i){int tab=i<4?i:3;uint32_t f=get<uint32_t>(house+offsets[i]);auto&previous=factories_[i];
    if(f<0x10000||get<uint32_t>(f+0x6C)!=house){previous={};if(i<4){int n=uiValue<int>(0x87F7E8+0x1544+tab*3988+84,-1);if(n>0&&n<=75)idleLines_|=1u<<i;}continue;}
    uint32_t product=get<uint32_t>(f+0x58);int progress=get<int>(f+0x24),balance=get<int>(f+0x60);
    bool busy=product||get<int>(f+0x50)>0,complete=busy&&progress>=54;
    // +71 records who last changed suspension; Unsuspend leaves it set.
    // +70 is current suspension, +5C is the insufficient-funds hold.
    bool paused=busy&&!complete&&(get<uint8_t>(f+0x70)||get<uint8_t>(f+0x5C));
    bool same=previous.seen&&previous.pointer==f&&previous.product==product;
    bool moving=same&&(progress>previous.progress||balance<previous.balance);
    uint32_t changed=moving?now:same?previous.changed:now;
    if(moving||(!get<uint8_t>(f+0x70)&&uint32_t(now-changed)<600))paused=false;
    previous={f,product,changed,progress,balance,true};
    ++state_.factories;state_.busyFactories+=busy;state_.pausedFactories+=paused;state_.completedFactories+=complete;
    if(busy&&!paused&&!complete)activeTabs_|=1u<<tab;
    if(!busy)idleLines_|=1u<<i;else if(paused)pausedLines_|=1u<<i;
   }
   if(flags&assist::Production)productionReminders(63,idleProductionMask,pausedProductionMask);
   productionTabsY=uiValue<int>(0x87F7E8+0x1544+44,200)-32;if(productionTabsY<100||productionTabsY>state_.height-32)productionTabsY=168;
   });
   productionFailed_=!productionComplete;
   if(productionComplete)production_.capture(state_,idleLines_,pausedLines_,activeTabs_,productionTabsY);
   else{
    production_=committedProduction_.valid(state_)?committedProduction_:presentation::ProductionSample{};
    production_.apply(state_,idleLines_,pausedLines_,activeTabs_,productionTabsY);
    std::copy_n(committedFactories_,6,factories_);
    if(flags&assist::Production)productionReminders(63,idleProductionMask,pausedProductionMask);
   }
  }
  // Aircraft enumeration has its own cadence and isolated read result.
  if(!aircraftAt_||uint32_t(now-aircraftAt_)>=100){
   aircraftAt_=now;tryAircraft(house,frame,now,sourceSerial);
  }
  cratesComplete_=true;
  if(flags&assist::Crates)featureRead(cratesComplete_,[&]{
   const auto read=[&](uint32_t address,void*out,size_t bytes){return read_(address,out,bytes);};
   crates::visit(read,frame,[&](int x,int y,int z,int preview){
    int sx,sy;
    if(state_.crateCount<assist::MaxCrates&&project(proj,x*256+128,y*256+128,z,sx,sy))
     state_.crates[state_.crateCount++]={x,y,sx,sy,preview};
   });
  });
  // Missing crate fields keep their page subscriptions and may be retried
  // with the next observation. A held marker never renews its original age.
  if(!cratesComplete_){retainCrates(now);sceneFrame_=-1;}
  publishEnemies(house,frame,now,showEnemyData);publishStatuses(house,frame,now);
  finishFeatures(now,enemyCompatible,specialCompatible,ownedCompatible,statusCompatible);return state_;
 }
};
}


