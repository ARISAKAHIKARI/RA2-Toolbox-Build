#pragma once
#include <stdint.h>
namespace nativeorders {
constexpr int MaxOrders=8192, MaxPassengers=16384, WorkPerFrame=64, EventBudget=8;
inline double value(int cost,float veterancy,int veteranPercent=200,int elitePercent=300){
 if(cost<0)cost=0;
 int weight=veterancy>=2?elitePercent:veterancy>=1?veteranPercent:100;
 if(weight<100)weight=100;
 if(weight>10000)weight=10000;
 return double(cost)*weight/100.0;
}
inline bool fireEligible(int error){return error==0||error==2||error==3||error==4||error==7||error==9||error==10||error==11;}
inline int specialMission(bool engineer,bool infiltrator,bool c4,int action,bool ivan=false){
 if(ivan&&action==53)return 1; // YRpp Action::IvanBomb -> native Attack mission
 if(engineer&&(action==9||action==28))return 8;
 if(infiltrator&&action==3)return 7;
 if(c4&&action==16)return 17;
 if(c4&&action==5)return 1;
 return -1;
}
// A queued mission is not a successful attack or movement. Track the exact
// desired action separately from weapon/route progress. A matching token seen
// in a queued mission is evidence of arrival, not permission to queue again.
enum class ContinuationPhase:uint8_t {Inactive,Awaiting,Held,Renew};
struct Continuation {
 int mission=-1,sent=-1,sampled=-1;
 uint32_t target=0,cell=0;bool seen=false;
 ContinuationPhase phase=ContinuationPhase::Inactive;
 void submitted(int m,uint32_t t,uint32_t d,int frame){
  *this={};mission=m;target=t;cell=d;sent=frame;
  if(m==1||m==2)phase=ContinuationPhase::Awaiting;
 }
 bool awaiting()const{return phase==ContinuationPhase::Awaiting;}
 bool held()const{return phase==ContinuationPhase::Held;}
 bool renew()const{return phase==ContinuationPhase::Renew;}
 bool observe(int frame,int current,int queued,uint32_t liveTarget,uint32_t liveCell){
  if(phase==ContinuationPhase::Inactive||frame<=sent||frame<=sampled)return false;
  sampled=frame;const auto previous=phase;
  const bool match=mission==1?target&&target==liveTarget:cell&&cell==liveCell;
  if(match&&(current==mission||queued==mission))seen=true;
  if(queued!=-1&&(queued!=current||!match))phase=ContinuationPhase::Awaiting;
  else if(match&&current==mission)phase=ContinuationPhase::Held;
  else phase=seen||frame-sent>=12?ContinuationPhase::Renew:ContinuationPhase::Awaiting;
  return renew()&&previous!=phase;
 }
};
// One immutable area origin per actor identity/manual generation. Only a
// verified static cell or a stationary native AreaGuard with no archive is
// adopted. A moving-object archive is intentionally not converted to a cell.
struct AreaAnchor {
 uint32_t cell=0;int32_t x=0,y=0,z=0;bool managed=false,returning=false,nativeObject=false;
 bool arrived(int32_t px,int32_t py)const{return cell&&px/256==int(cell%1000)&&py/256==int(cell/1000);}
 template<class Read,class Cell,class Object>
 bool capture(uint32_t p,bool stationary,Read read,Cell mapCell,Object isObject){
  if(cell)return true;
  if(nativeObject)return false;
  uint32_t archive=0;if(!read(p+0x218,&archive,4))return false;
  int32_t nx=0,ny=0,nz=0;int cx=0,cy=0;
  if(archive){
   // A live object archive is not an immutable map cell. Preserve the
   // native follow mission for this generation even if its archive changes.
   if(isObject(archive)){nativeObject=true;return false;}
   int16_t ax=0,ay=0;
   if(!read(archive+0x24,&ax,2)||!read(archive+0x26,&ay,2))return false;
   cx=ax;cy=ay;
   if(cx<=0||cx>=512||cy<=0||cy>=512||mapCell(cx,cy)!=archive)return false;
   int8_t level=0;uint8_t slope=0;uint32_t flags=0;
   if(!read(archive+0x11B,&level,1)||!read(archive+0x11C,&slope,1)||slope||
      !read(archive+0x140,&flags,4))return false;
   nx=cx*256+128;ny=cy*256+128;nz=int32_t(level)*104+((flags&0x100)?416:0);
  }else{
   if(!stationary||!read(p+0x9C,&nx,4)||!read(p+0xA0,&ny,4)||!read(p+0xA4,&nz,4))return false;
   cx=nx/256;cy=ny/256;
   if(cx<=0||cx>=512||cy<=0||cy>=512||!mapCell(cx,cy))return false;
  }
  x=nx;y=ny;z=nz;cell=uint32_t(cy*1000+cx);return true;
 }
};
struct Progress {
 int x{},y{},since{},issued{};bool seenMove{},hold{};
 void begin(int px,int py,int frame){x=px;y=py;since=issued=frame;seenMove=false;}
 void combat(int px,int py,int frame){x=px;y=py;since=frame;}
 void update(int px,int py,int frame,int mission,int gx,int gy,int timeout){
  if(hold)return;
  int64_t dx=int64_t(px)-gx,dy=int64_t(py)-gy;
  if(dx*dx+dy*dy<=128*128){hold=true;return;}
  dx=int64_t(px)-x;dy=int64_t(py)-y;
  if(dx*dx+dy*dy>=16*16){x=px;y=py;since=frame;}
  if(mission==2)seenMove=true;
  // A native Guard/Idle interruption is NOT arrival. Keep the route alive
  // for reconciliation until physical arrival or the true no-progress limit.
  // Repeated submissions of the same leg must not restart this clock.
  if(frame-since>=timeout)hold=true;
 }
};
}
