#pragma once
#include <cstdint>
#include <cstring>

// Checked *live* observation for an already admitted Ctrl+D passenger. This
// does not create a world snapshot or change the Host/Runtime compute split.
// Unknown native memory is not equivalent to Stop, carrier=0, death or Move.
namespace unloadfollowup {
enum class Knowledge : uint8_t { Unknown, Invalid, Current };
struct Observation {
 uint32_t uid=0, owner=0, carrier=0, type=0, target=0, destination=0;
 int hp=0,mission=0,queued=0,x=0,y=0;
 bool onMap=false,alive=false,limbo=false;
 bool deployer=false,engineer=false,spy=false,c4=false;
 bool live()const{return hp>0&&onMap&&!limbo&&alive;}
};
// Reader: bool read(uint32_t at, void* out, size_t bytes).
// Two small identity/status spans and a type-flag span are observed together;
// failure of any required read leaves the caller's observation untouched.
template<class Reader>
Knowledge observe(uint32_t p,uint32_t expectedID,uint32_t house,Reader read,Observation&output){
 if(p<0x10000||!expectedID)return Knowledge::Invalid;
 constexpr size_t Span=0x2B8u-0x10u;
 uint8_t raw[Span]{},flags[0xEC9-0xEBE]{};
 uint32_t vt=0,uid=0,owner=0,type=0,destination=0;
 if(!read(p,&vt,sizeof vt)||!read(p+0x10,raw,sizeof raw)||
    !read(p+0x5A4,&destination,sizeof destination)||
    !read(p+0x6C0,&type,sizeof type))return Knowledge::Unknown;
 auto get=[&](size_t offset,auto&value){std::memcpy(&value,raw+offset-0x10,sizeof value);};
 get(0x10,uid);get(0x21C,owner);
 if(vt!=0x7EB058u||uid!=expectedID||owner!=house)return Knowledge::Invalid;
 Observation next{};next.uid=uid;next.owner=owner;next.type=type;next.destination=destination;
 get(0x6C,next.hp);get(0x74,next.onMap);get(0x90,next.alive);get(0x81,next.limbo);
 get(0x11C,next.carrier);get(0xAC,next.mission);get(0xB4,next.queued);
 get(0x2B4,next.target);get(0x9C,next.x);get(0xA0,next.y);
 if(next.hp<=0)return Knowledge::Invalid;
 if(type<0x10000)return Knowledge::Invalid;
 if(!read(type+0xEBE,flags,sizeof flags))return Knowledge::Unknown;
 next.spy=flags[0];next.c4=flags[0xEC2-0xEBE];next.engineer=flags[0xEC3-0xEBE];next.deployer=flags[0xEC8-0xEBE];
 output=next;
 return Knowledge::Current;
}
inline bool unloadExit(const Observation&view,uint32_t formerCarrier,int mode,int landedFrame,int frame){
 if(view.mission!=7)return false;
 return view.destination==formerCarrier||
    (mode==0&&!view.destination&&!view.target&&frame-landedFrame<=180);
}
// A landed passenger can retain the original scatter/Enter mission after it
// has stopped. A different goal or a queued new mission is still respected.
inline bool nativeExitOrder(int mission,int queued,uint32_t target,uint32_t destination,uint32_t carrier){
 return (mission==7||mission==2||((mission==0||mission==5)&&queued==2))&&
  (queued<0||queued==2||queued==7)&&(!target||target==carrier)&&(!destination||destination==carrier);
}
// The game can give an exiting passenger a nearby cell as its Move goal.
// This is only used for a frozen Ctrl+D job with an unchanged manual token.
inline bool exitMove(int mission,int queued,uint32_t target,uint32_t destination,uint32_t carrier){
 if(nativeExitOrder(mission,queued,target,destination,carrier))return true;
 return (mission==2||((mission==0||mission==5)&&queued==2))&&
  (queued<0||queued==2)&&(!target||target==carrier);
}
struct ExitWait {
 static constexpr uint32_t StallMs=500;
 uint32_t since=0;
 int x=0,y=0;
 bool watching=false,stalled=false;
 void observe(bool exiting,int px,int py,uint32_t now){
  if(!exiting){watching=stalled=false;return;}
  if(!watching||px!=x||py!=y){
   watching=true;stalled=false;since=now;x=px;y=py;
  }else stalled=uint32_t(now-since)>=StallMs;
 }
 bool idle(int mission,int queued,int px,int py,uint32_t target,uint32_t destination,uint32_t carrier)const{
  return stalled&&px==x&&py==y&&nativeExitOrder(mission,queued,target,destination,carrier);
 }
};
struct BuildingSearch {
 static constexpr uint32_t ProbeMs=100, SettleMs=350, SearchMs=1800;
 static constexpr uint32_t CommandGraceMs=750, NoProgressMs=2500;
 uint32_t positionAt=0, settledAt=0, probedAt=0;
 int x=0,y=0;
 bool observed=false,settled=false,probed=false;
 void observe(int px,int py,bool scattering,uint32_t now){
  if(!observed||px!=x||py!=y){
   observed=true;x=px;y=py;positionAt=now;settled=false;
  }
  if(scattering&&uint32_t(now-positionAt)<SettleMs){settled=false;return;}
  if(!settled){settled=true;settledAt=now;}
 }
 bool keepSearching(uint32_t now)const{return !settled||uint32_t(now-settledAt)<SearchMs;}
 bool mayProbe(uint32_t now)const{return !probed||uint32_t(now-probedAt)>=ProbeMs;}
 void noteProbe(uint32_t now){probed=true;probedAt=now;}
 bool awaitOrder(bool approaching,uint32_t sentAt,uint32_t now)const{
  if(approaching)return uint32_t(now-sentAt)<NoProgressMs||uint32_t(now-positionAt)<NoProgressMs;
  return uint32_t(now-sentAt)<CommandGraceMs;
 }
};
} // namespace unloadfollowup
