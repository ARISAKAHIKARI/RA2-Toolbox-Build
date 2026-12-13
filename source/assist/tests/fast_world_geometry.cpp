#include "../source/fast_world_geometry.h"
#include <cassert>
#include <cstdio>
#include <memory>
using namespace fastworld;
int main(){
 const Rect bitmap{80,90,120,70},clip{20,30,240,160},radar{150,30,55,65};
 const CameraOffset scale{1.5,1.25};
 auto pixels=std::make_shared<const std::vector<uint32_t>>(size_t(bitmap.w)*bitmap.h,0xffaabbccu);
 UploadCadence cadence;assert(cadence.due(0));cadence.committed(0);
 unsigned admissions=1;for(uint32_t ms=1;ms<1000;++ms)if(cadence.due(ms)){++admissions;cadence.committed(ms);}
 assert(admissions==31);cadence.committed(0xfffffff0u);assert(!cadence.due(0));assert(cadence.due(17));
 Displayed cached;unsigned uploads=0,moves=0,recuts=0;
 // Continuous motion, reversals and exact return all use the ORIGINAL
 // camera origin. No accumulation, new bitmap, or per-unit redraw is owed.
 for(int n=0;n<1000;++n){
  const int cx=100+(n%65-32),cy=-50+(n%37-18);
  const auto result=place(bitmap,clip,radar,scale,100,-50,cx,cy);
  assert(result.visible());
  assert(result.image.x==bitmap.x+int(std::round((100-cx)*scale.x)));
  assert(result.image.y==bitmap.y+int(std::round((-50-cy)*scale.y)));
  const auto drawn=overlaycomposition::intersection(result.image,clip);
  assert(result.region.x==drawn.x-result.image.x&&result.region.y==drawn.y-result.image.y);
  const auto h=overlaycomposition::intersection(drawn,radar);
  if(h.w)assert((result.hole==Rect{h.x-result.image.x,h.y-result.image.y,h.w,h.h}));
  if(cached.upload(pixels.get()))++uploads;
  if(cached.recut(result))++recuts;
  if(cached.move(result,-1920,0))++moves;
  cached={pixels.get(),result,-1920,0,true};
 }
 assert(uploads==1&&moves>900&&recuts>0);
 // Same stationary pixels/placement at 500Hz: window geometry at <=~60Hz,
 // but every real move/new upload/clip/repair bypasses the heartbeat.
 unsigned checks=0;uint32_t checkedAt=0;
 for(uint32_t t=2;t<=10000;t+=2)if(cached.needsWindowCheck(cached.geometry,pixels.get(),t,checkedAt,false)){++checks;checkedAt=t;}
 assert(checks==625);
 auto moved=cached.geometry;++moved.image.x;assert(cached.needsWindowCheck(moved,pixels.get(),checkedAt+2,checkedAt,false));
 auto clipped=cached.geometry;++clipped.hole.w;assert(cached.needsWindowCheck(clipped,pixels.get(),checkedAt+2,checkedAt,false));
 assert(cached.needsWindowCheck(cached.geometry,nullptr,checkedAt+2,checkedAt,false));
 assert(cached.needsWindowCheck(cached.geometry,pixels.get(),checkedAt+2,checkedAt,true));
 const auto start=place(bitmap,clip,{},scale,100,-50,100,-50);assert(start.image==bitmap);
 assert(!place(bitmap,clip,{},scale,100,-50,2000,-50).visible());
 assert(!place(bitmap,clip,clip,scale,100,-50,100,-50).visible());
 assert(!place(bitmap,clip,{},CameraOffset{},100,-50,100,-50).visible());
 assert(covers(coverage(clip,96),clip,scale,100,-50,160,-50));
 assert(!covers(coverage(clip,96),clip,scale,100,-50,170,-50));
 struct Marker {uint32_t id,buffs;float x,y;};Marker a{1,2,20,30},b{1,2,14,35};
 assert(translatedXY(a,b,-6,5,.001));b.buffs=4;assert(!translatedXY(a,b,-6,5,.001));
 // Full-scene mode uses the same source pixels at the committed scene
 // camera; fixed HUD and strict scene/gesture surfaces are never moved.
 using namespace overlaycomposition;
 Context source{7,100,50,9,320,240,100,-50,10},current=source;
 current.cameraX=120;current.cameraY=-42;
 Surface map{4,9,source,bitmap,true,255,pixels,clip};map.cameraOffset=scale;
 Surface resolved;assert(!valid(map,current)&&placeSource(map,current,resolved));
 assert(resolved.pixels==pixels&&resolved.clip==clip&&map.rect==bitmap);
 assert(resolved.rect.x==50&&resolved.rect.y==80&&valid(resolved,current));
 Surface fixed=map;fixed.cameraOffset={};fixed.cameraBound=false;
 assert(placeSource(fixed,current,resolved)&&resolved.rect==bitmap);
 Surface strict=map;strict.cameraOffset={};assert(!placeSource(strict,current,resolved));
 ++current.match;assert(!placeSource(map,current,resolved));--current.match;
 ++current.projection;assert(!placeSource(map,current,resolved));
 std::printf("PASS camera cache: %u uploads for %u moves, %u clip changes; overscan, content change, scene identity; 5000 stationary ticks -> 625 window checks\n",uploads,moves,recuts);
}
