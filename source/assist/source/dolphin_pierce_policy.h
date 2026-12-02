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
// Geometry-only users/tests need not call an engine legality routine.
template<class Validate>Result choose(const Input&i,Validate validate){return choose(i,validate,[](Cell,Coord){return true;});}
}
