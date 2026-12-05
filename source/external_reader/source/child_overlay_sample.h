#pragma once
#include "child_overlay_wire.h"
#include "feedback_orders.h"

namespace external { namespace childoverlay {
template<class Read> bool sample(Read read,const Request&r,const mainview::View&view,uint32_t match,Sample&out){
 using nativefeedback::range;
 if(!r.count||r.count>Capacity||r.orderedCount>Capacity||!r.revision||r.match!=match||r.house!=view.house)return false;
 uint32_t rules=0;double conditions[2]{};
 if(!read(0x8871E0,&rules,4)||!range(rules,0x1710)||!read(rules+0x1700,conditions,sizeof conditions)||
    !std::isfinite(conditions[0])||!std::isfinite(conditions[1])||conditions[1]<0||conditions[0]>1||conditions[1]>conditions[0])return false;
 Sample next{};
 next.match=match;next.house=view.house;next.revision=r.revision;next.frame=view.frame;next.zScale=projectionZScale(read);
 struct Type {uint32_t pointer;int32_t strength,delta;};
 std::array<Type,Capacity> types{};unsigned typeCount=0;
 for(unsigned n=0;n<r.count;++n){
  const auto&ref=r.selected[n];
  std::array<uint8_t,0x6C8> raw{};
  if(!ref.id||!range(ref.pointer,raw.size())||!read(ref.pointer,raw.data(),raw.size()))return false;
  auto word=[&](size_t at){uint32_t v=0;memcpy(&v,raw.data()+at,4);return v;};
  const uint32_t vtable=word(0),id=word(0x10),owner=word(0x21C);
  const bool infantry=vtable==0x7EB058;
  const int32_t hp=int32_t(word(0x6C));
  if((!infantry&&vtable!=0x7E22A4)||id!=ref.id||owner!=r.house||hp<=0||!raw[0x90])continue;
  next.members[next.memberCount++]=id;
  if(!word(infantry?0x2DC:0x2D4)||!raw[0x74]||raw[0x81]||raw[0x83])continue;
  const uint32_t pointer=word(infantry?0x6C0:0x6C4);
  auto end=types.begin()+typeCount;
  auto type=std::find_if(types.begin(),end,[&](const Type&t){return t.pointer==pointer;});
  if(type==end){
   Type facts{pointer,0,0};
   if(!range(pointer,0x3E4)||!read(pointer+0xA0,&facts.strength,4)||!read(pointer+0x3E0,&facts.delta,4))return false;
   *type=facts;++typeCount;
  }
  if(type->strength<=0||type->delta<-2048||type->delta>2048)continue;
  const double ratio=double(hp)/type->strength;
  const int maximum=infantry?8:17;
  const uint8_t filled=uint8_t(std::clamp(int(std::min(1.,ratio)*maximum),1,maximum));
  const uint8_t color=ratio<=conditions[1]?2:ratio<=conditions[0]?1:0;
  const auto endOrders=r.ordered.begin()+r.orderedCount;
  const bool ordered=std::find(r.ordered.begin(),endOrders,id)!=endOrders;
  next.units[next.count++]={id,int32_t(word(0x9C)),int32_t(word(0xA0)),int32_t(word(0xA4)),
   type->delta,uint8_t(infantry),filled,color,uint8_t(ordered)};
 }
 if(next.count&&r.target&&r.orderFrame>=0&&view.frame>=r.orderFrame&&view.frame-r.orderFrame<25){
  uint8_t enabled=0;uint32_t verified=0;
  const mainview::View world{};
  if(read(0x843108,&enabled,1)&&enabled==1&&
     (!r.targetId||(read(r.target+0x10,&verified,4)&&verified==r.targetId))&&
     nativefeedback::actionPoint(read,r.target,world,next.zScale,next.endpointX,next.endpointY))
   nativefeedback::actionColor(read,r.targetId?8:3,next.lineColor);
 }
 uint32_t house=0,scenario=0;
 if(!read(0xA83D4C,&house,4)||house!=view.house||!read(0xA8B230,&scenario,4)||scenario!=view.scenario)return false;
 out=next;return true;
}
}}
