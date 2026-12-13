#pragma once
#include "../../assist/source/protocol.h"
#include "../../assist/source/superweapon_sidebar_model.h"
#include "../../shared/source/native_viewport_projection.h"
#include "display_state.h"
#include "child_overlay_wire.h"
#include "enemy_markers.h"
#include "idle_aircraft.h"
#include "layout_probe.h"
#include "passenger_bubbles.h"
#include "unit_info_panel_model.h"
#include "unit_status.h"
#include <array>
#include <algorithm>
#include <type_traits>

namespace external::presentation {
// The Host requests presentation options. Both processes build this fixed
// layout without addresses into local memory or architecture-sized fields.
struct Options {
 enum : uint32_t {Enemies=1,Special=2,Owned=4,Panel=8,ReadSuperweapons=16,ViewportReady=32,InspectCargo=64,WarnCargo=128,OwnCargo=256,AllCargo=512,DangerousCargo=1024,AirportRally=2048,SuperweaponPanel=4096,OfflineToolCursor=8192,SpecialModels=16384};
 static constexpr uint32_t ViewportRateMask=0x01FF0000u;
 uint32_t flags=0,status=0,features=0;
 nativeviewportprojection::Transform transform{};
 uint32_t stoppedCount=0;
 std::array<uint32_t,assist::MaxLabels> stopped{};
 childoverlay::Request children{}; // consumed only by the independent viewport producer
 void viewportRate(int hz){features=(features&~ViewportRateMask)|(uint32_t(std::clamp(hz,60,500))<<16);}
 int viewportRate()const{const unsigned hz=(features&ViewportRateMask)>>16;return hz?int(std::clamp(hz,60u,500u)):60;}
 bool compatible(const Options&b)const{
  return flags==b.flags&&status==b.status&&((features^b.features)&~ViewportRateMask)==0&&transform==b.transform;
 }
 bool operator==(const Options&b)const{
  return compatible(b)&&features==b.features&&stoppedCount==b.stoppedCount&&stoppedCount<=stopped.size()&&
   std::equal(stopped.begin(),stopped.begin()+stoppedCount,b.stopped.begin());
 }
};
struct Cargo {
 static constexpr size_t Maximum=256,VisibleGroups=10;
 struct Bubble {
  uint32_t id=0,color=0;int x=0,y=0;
  uint32_t groupCount=0;
  bool dangerous=false;
  std::array<passengers::Group,VisibleGroups> groups{};
 };
 uint32_t count=0,tick=0;
 int32_t frame=-1,cameraX=0,cameraY=0;
 std::array<Bubble,Maximum> bubbles{};
 void stamp(const assist::Snapshot&s){tick=s.sampledTick;frame=s.frame;cameraX=s.cameraX;cameraY=s.cameraY;}
 void unavailable(){count=tick=0;frame=-1;cameraX=cameraY=0;}
};
// Independent factory observation, committed only after publication.
struct ProductionSample {
 uint32_t match=0,tick=0;int frame=-1;
 int factories=0,busy=0,paused=0,completed=0,tabsY=168;
 uint32_t idleLines=0,pausedLines=0,activeTabs=0;
 bool valid(const assist::Snapshot&s)const{return tick&&match==s.match&&frame>=0&&frame<=s.frame;}
 void capture(const assist::Snapshot&s,uint32_t idle,uint32_t stopped,uint32_t active,int y){
  match=s.match;tick=s.sampledTick;frame=s.frame;
  factories=s.factories;busy=s.busyFactories;paused=s.pausedFactories;completed=s.completedFactories;
  idleLines=idle;pausedLines=stopped;activeTabs=active;tabsY=y;
 }
 void apply(assist::Snapshot&s,uint32_t&idle,uint32_t&stopped,uint32_t&active,int&y)const{
  s.factories=factories;s.busyFactories=busy;s.pausedFactories=paused;s.completedFactories=completed;
  idle=idleLines;stopped=pausedLines;active=activeTabs;y=tabsY;
 }
};
// Camera-independent projected anchors; no game pointers cross the presentation boundary.
struct RallySample {
 uint32_t match=0,tick=0;int32_t frame=-1;uint32_t present=0;
 float x=0,y=0,tx=0,ty=0;
 bool valid(const assist::Snapshot&s)const{return tick&&match==s.match&&frame==s.frame;}
};
struct SuperweaponSample {
 uint32_t match=0,tick=0,count=0;
 int32_t frame=-1,screenW=0,screenH=0,mapRight=0;
 std::array<swsidebar::Entry,256> entries{};
 bool valid(const assist::Snapshot&s)const{
  return tick&&match==s.match&&frame==s.frame&&count<=entries.size()&&screenW>=320&&screenH>=200&&mapRight>0;
 }
};
struct Tactical {
 enum : uint32_t {Enemies=1,Special=2,Owned=4,Panel=8,Statuses=16,Passengers=32,Production=64,Aircraft=128,Rally=256,Superweapons=512};
 Options options{};
 assist::Snapshot state{};
 enemies::Frame enemies{},special{},owned{};
 status::Frame statuses{};
 unitpanel::Model panel{};
 Cargo cargo{};
 ProductionSample production{};
 RallySample rally{};
 SuperweaponSample superweapons{};
 aircraft::Sample aircraft{};
 bool productionFailed=false,aircraftFailed=false;
 std::array<uint32_t,8192> aircraftIDs{};
 layout::Result probe{};
 display::State display{};
 uint32_t complete=0,unavailable=0,retained=0,idleLines=0,pausedLines=0,activeTabs=0;
 uint32_t required()const{
  return ((options.features&Options::Enemies)?Enemies:0u)|
   ((options.features&Options::Special)?Special:0u)|
   ((options.features&Options::Owned)?Owned:0u)|
   ((options.features&Options::Panel)?Panel:0u)|
   (options.status?Statuses:0u)|
   ((options.features&(Options::InspectCargo|Options::WarnCargo))?Passengers:0u)|
   ((options.features&Options::AirportRally)?Rally:0u)|
   ((options.features&Options::SuperweaponPanel)?Superweapons:0u);
 }
 static constexpr uint32_t Groups=Enemies|Special|Owned|Panel|Statuses|Passengers|Production|Aircraft|Rally|Superweapons;
 // Each requested group is fresh, a retained complete observation, or explicitly unavailable.
 void finishCargo(bool fresh,const Cargo*prior){
  complete&=~uint32_t(Passengers);unavailable=retained=0;
  if(fresh){cargo.stamp(state);complete|=Passengers;}
  else if(prior&&prior->tick&&prior->frame>=0&&prior->frame<=state.frame){
   cargo=*prior;complete|=Passengers;retained|=Passengers;
  }else{cargo.unavailable();unavailable|=Passengers;}
 }
 // Prior is a producer-owned, successfully published payload from the
 // same world. Never renew a retained group's original frame/tick.
 void finishGroups(const Tactical*prior){
  if(prior&&(!prior->options.compatible(options)||prior->state.match!=state.match||prior->state.frame>state.frame))prior=nullptr;
  const auto retain=[&](uint32_t bit,auto&out,const auto*old,bool screen,int maximum){
   if(!(required()&bit)||(complete&bit))return;
   if(prior&&(prior->complete&bit)&&old&&old->match==state.match&&old->tick&&old->frame>=0&&old->frame<=state.frame&&old->count>=0&&old->count<=maximum){
    if constexpr(std::is_same_v<std::decay_t<decltype(out)>,enemies::Frame>)enemies::copyFrame(out,*old);
    else out=*old;
    if(screen){
     const int64_t dx=int64_t(state.cameraX)-prior->state.cameraX,dy=int64_t(state.cameraY)-prior->state.cameraY;
     for(int i=0;i<out.count;++i){
      auto&m=out.items[i];
      m.x=int(std::clamp(int64_t(m.x)-dx,int64_t(INT32_MIN),int64_t(INT32_MAX)));
      m.y=int(std::clamp(int64_t(m.y)-dy,int64_t(INT32_MIN),int64_t(INT32_MAX)));
     }
    }
    complete|=bit;retained|=bit;
   }else{out.count=0;out.tick=0;out.match=0;out.frame=-1;unavailable|=bit;}
  };
  retain(Enemies,enemies,prior?&prior->enemies:nullptr,true,enemies::Maximum);
  retain(Special,special,prior?&prior->special:nullptr,true,enemies::Maximum);
  retain(Owned,owned,prior?&prior->owned:nullptr,false,enemies::Maximum);
  retain(Statuses,statuses,prior?&prior->statuses:nullptr,true,status::Maximum);
  if((required()&Panel)&&!(complete&Panel)){
   if(prior&&(prior->complete&Panel)&&prior->panel.match==state.match&&prior->panel.frame>=0&&prior->panel.frame<=state.frame){
    panel=prior->panel;complete|=Panel;retained|=Panel;
   }else{panel={};unavailable|=Panel;}
  }
 }
 void finishAuxiliary(){
  constexpr uint32_t bits=Production|Aircraft|Rally|Superweapons;
  complete&=~bits;retained&=~bits;unavailable&=~bits;
  if(production.valid(state)){
   complete|=Production;
   if(productionFailed||production.tick!=state.sampledTick||production.frame!=state.frame)retained|=Production;
  }else{production={};int y=168;production.apply(state,idleLines,pausedLines,activeTabs,y);unavailable|=Production;}
  if(aircraft.tick&&aircraft.match==state.match&&aircraft.frame>=0&&aircraft.frame<=state.frame&&
     aircraft.count>=0&&aircraft.count<=aircraft.total&&aircraft.total<=8192){
   complete|=Aircraft;
   if(aircraftFailed||aircraft.tick!=state.sampledTick||aircraft.frame!=state.frame)retained|=Aircraft;
  }else{aircraft={};unavailable|=Aircraft;}
  if(options.features&Options::AirportRally){
   if(rally.valid(state))complete|=Rally;
   else{rally={};unavailable|=Rally;}
  }else rally={};
  if(options.features&Options::SuperweaponPanel){
   if(superweapons.valid(state))complete|=Superweapons;
   else{superweapons={};unavailable|=Superweapons;}
  }else superweapons={};
 }
 bool ready()const{
  const uint32_t need=required();
  return state.status==1&&state.renderStatus==1&&
   !(unavailable&~Groups)&&!(retained&~Groups)&&
   !(complete&unavailable)&&!(retained&~complete)&&
   ((complete|unavailable)&need)==need&&
   (!(unavailable&Passengers)||!cargo.count)&&
   (!(retained&Passengers)||(cargo.tick&&cargo.frame>=0&&cargo.frame<=state.frame))&&
   cargo.count<=cargo.bubbles.size();
 }
};
static_assert(std::is_trivially_copyable_v<Tactical>);
}
