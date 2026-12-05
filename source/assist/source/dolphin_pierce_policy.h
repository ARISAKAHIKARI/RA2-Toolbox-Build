#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// Pure candidate selection for retail Sonic waves. No game writes, target
// replacement, orders or executable patches. Native caller must supply actual
// FLH, live object coordinates, and a cell/range/fire-error validator.
// Reference: VERA20k src/sim/wave.rs, UpdateCells @ 0x007610F0:
// active geometry samples at binary32 0.05, until front + half a step.
// The visible polygon is NOT a damage footprint.
namespace dolphinpierce {
constexpr int CellSize=256, MapCells=512, RetailTrackingLimit=2172;
struct Cell {int x=-1,y=-1;};
struct Coord {int x=0,y=0,z=0;};
inline bool same(Cell a,Cell b){return a.x==b.x&&a.y==b.y;}
inline bool valid(Cell c){return c.x>=0&&c.y>=0&&c.x<MapCells&&c.y<MapCells;}
inline bool validXY(Coord c){return c.x>=0&&c.y>=0&&c.x<MapCells*CellSize&&c.y<MapCells*CellSize;}
inline Cell cellOf(Coord c){return {c.x/CellSize,c.y/CellSize};}
inline int64_t square(int64_t a){return a*a;}
inline int64_t distanceSquared(Coord a,Coord b){return square(int64_t(a.x)-b.x)+square(int64_t(a.y)-b.y);}
inline int64_t dot(Coord from,Coord a,Coord b){return (int64_t(a.x)-from.x)*(int64_t(b.x)-from.x)+(int64_t(a.y)-from.y)*(int64_t(b.y)-from.y);}
inline bool activePathHits(Coord muzzle,Coord endpoint,Cell victim){
 if(!validXY(muzzle)||!validXY(endpoint)||!valid(victim)||same(cellOf(muzzle),victim))return false;
 const double step=double(0.05f);
 for(double t=step;t<=1.0+step*0.5;t+=step){
  const Coord sample{int((1.0-t)*muzzle.x+t*endpoint.x),int((1.0-t)*muzzle.y+t*endpoint.y),0};
  if(validXY(sample)&&same(cellOf(sample),victim))return true;
 }
 return false;
}
struct Input {
 Coord origin{},muzzle{},target{};
 int range=0,minimum=0;
};
struct Result {Cell cell{};Coord endpoint{};int64_t forward=0;bool found=false;};
// Validator: (Cell, Coord& actualEndpoint) -> bool. It must reject dummy
// cells, invalid terrain, incompatible weapon and any non-stationary fire.
// Coordinates must be the native Cell GetTargetCoords, not inferred from UI.
template<class Validate,class FireCheck>Result choose(const Input&i,Validate validate,FireCheck fireCheck){
 Result result{};
 if(!validXY(i.origin)||!validXY(i.muzzle)||!validXY(i.target)||i.range<=0||i.minimum<0||i.minimum>i.range)return result;
 const int range=std::min(i.range,RetailTrackingLimit);
 if(i.minimum>range||distanceSquared(i.origin,i.target)>square(range))return result;
 const Cell victim=cellOf(i.target);
 const int64_t dx=int64_t(i.target.x)-i.muzzle.x,dy=int64_t(i.target.y)-i.muzzle.y;
 const int64_t d2=square(dx)+square(dy);
 if(!d2||same(cellOf(i.muzzle),victim))return result;
 // The tracking cap bounds this strip to a small fixed number of cells.
 // Walk the dominant axis from the target to the edge, considering the
 // centreline cell and its immediate neighbours. No whole-map enumeration.
 const bool xMajor=std::abs(dx)>=std::abs(dy);
 const int64_t major=xMajor?dx:dy,minor=xMajor?dy:dx;
 const int sign=major>0?1:-1;
 const int majorStart=xMajor?victim.x:victim.y;
 const int originMajor=xMajor?i.origin.x:i.origin.y;
 const int majorEnd=std::clamp((originMajor+sign*range)/CellSize,0,MapCells-1);
 const int minorStart=xMajor?i.muzzle.y:i.muzzle.x,majorMuzzle=xMajor?i.muzzle.x:i.muzzle.y;
 int64_t bestCross=0;
 for(int a=majorStart;sign*(majorEnd-a)>=0;a+=sign){
  const double projected=minorStart+(double(a*CellSize+CellSize/2-majorMuzzle)*minor)/major;
  const int b=int(std::floor(projected/CellSize));
  for(int offset=-1;offset<=1;++offset){
   Cell candidate=xMajor?Cell{a,b+offset}:Cell{b+offset,a};
   if(!valid(candidate)||same(candidate,victim))continue;
   Coord centre{candidate.x*CellSize+CellSize/2,candidate.y*CellSize+CellSize/2,i.target.z};
   if(dot(i.muzzle,i.target,centre)<=d2)continue;
   // Cheap bound before calling native validation; allow actual cell
   // coordinate to differ from centre and let the callback decide range.
   if(distanceSquared(i.origin,centre)>square(int64_t(range)+CellSize))continue;
   Coord endpoint{};
   if(!validate(candidate,endpoint)||!validXY(endpoint)||!same(cellOf(endpoint),candidate))continue;
   const auto forward=dot(i.muzzle,i.target,endpoint);
   if(forward<=d2||forward<=0||distanceSquared(i.origin,endpoint)>square(range)||distanceSquared(i.origin,endpoint)<square(i.minimum))continue;
   // Native tracking also has a 3D cap independent of WeaponType.Range.
   const int64_t dz=int64_t(endpoint.z)-i.origin.z;
   if(dz>RetailTrackingLimit||dz<-RetailTrackingLimit||distanceSquared(i.origin,endpoint)+square(dz)>square(RetailTrackingLimit))continue;
   if(!activePathHits(i.muzzle,endpoint,victim))continue;
   const int64_t cross=std::abs(dx*(int64_t(endpoint.y)-i.muzzle.y)-dy*(int64_t(endpoint.x)-i.muzzle.x));
   if(!result.found||forward>result.forward||(forward==result.forward&&(cross<bestCross||
       (cross==bestCross&&(candidate.x<result.cell.x||(candidate.x==result.cell.x&&candidate.y<result.cell.y)))))){
    if(!fireCheck(candidate,endpoint))continue;
    result={candidate,endpoint,forward,true};bestCross=cross;
   }
  }
 }
 return result;
}
// Forward mode uses the stationary primary hull direction, not an enemy
// coordinate, a screen direction, or a remembered destination. The native
// 16-bit compass is 0=N, 0x4000=E, 0x8000=S, 0xC000=W (VERA20k).
// Only a narrow strip around the ray is sampled (<= 30 cells at retail cap).
template<class Validate,class FireCheck>Result chooseForward(Coord origin,Coord muzzle,uint16_t facing,int weaponRange,int minimum,Validate validate,FireCheck fireCheck){
 Result result{};
 if(!validXY(origin)||!validXY(muzzle)||weaponRange<=0||minimum<0)return result;
 const int range=std::min(weaponRange,RetailTrackingLimit);
 if(minimum>range)return result;
 const double angle=double(facing)*(6.2831853071795864769/65536.0);
 const double dx=std::sin(angle),dy=-std::cos(angle);
 const bool xMajor=std::abs(dx)>=std::abs(dy);
 const double major=xMajor?dx:dy,minor=xMajor?dy:dx;
 const int sign=major>0?1:-1;
 const int m=xMajor?muzzle.x:muzzle.y,n=xMajor?muzzle.y:muzzle.x;
 const int om=xMajor?origin.x:origin.y;
 const int first=m/CellSize,last=std::clamp((om+sign*range)/CellSize,0,MapCells-1);
 double best=-1,bestCross=0;
 for(int a=first;sign*(last-a)>=0;a+=sign){
  const double projected=n+(a*CellSize+CellSize/2-m)*minor/major;
  const int b=int(std::floor(projected/CellSize));
  for(int off=-1;off<=1;++off){
   const Cell c=xMajor?Cell{a,b+off}:Cell{b+off,a};
   if(!valid(c)||same(c,cellOf(origin))||same(c,cellOf(muzzle)))continue;
   const Coord centre{c.x*CellSize+CellSize/2,c.y*CellSize+CellSize/2,0};
   if(distanceSquared(origin,centre)>square(int64_t(range)+CellSize))continue;
   Coord endpoint{};
   if(!validate(c,endpoint)||!validXY(endpoint)||!same(cellOf(endpoint),c))continue;
   const auto r2=distanceSquared(origin,endpoint);
   const int64_t z=int64_t(endpoint.z)-origin.z;
   if(r2<square(minimum)||r2>square(range)||std::abs(z)>RetailTrackingLimit||r2+square(z)>square(RetailTrackingLimit))continue;
   const double vx=double(endpoint.x)-muzzle.x,vy=double(endpoint.y)-muzzle.y;
   const double along=vx*dx+vy*dy,cross=std::abs(vx*dy-vy*dx);
   // Prefer forward reach, then smallest deviation. A cell centre may not
   // lie exactly on the ray, but never choose a distinctly sideways cell.
   if(along<=0||cross>CellSize*0.707106782||cross>along*0.414213563)continue;
   if(along<best-1e-7||(std::abs(along-best)<=1e-7&&cross>=bestCross))continue;
   if(!fireCheck(c,endpoint))continue;
   best=along;bestCross=cross;result={c,endpoint,int64_t(along),true};
  }
 }
 return result;
}
// Stationarity requires no active or queued locomotion mission and no
// destination. A caller must additionally observe unchanged coordinates.
inline bool forwardStationary(int mission,int queued,uint32_t destination){
 const auto passive=[](int m){return m==0||m==1||m==5||m==11||m==13||m==23;};
 return !destination&&passive(mission)&&(queued==-1||passive(queued));
}
// Geometry-only users/tests need not call an engine legality routine.
template<class Validate>Result choose(const Input&i,Validate validate){return choose(i,validate,[](Cell,Coord){return true;});}
}
