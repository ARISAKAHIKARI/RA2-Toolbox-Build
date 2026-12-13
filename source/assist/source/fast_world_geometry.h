#pragma once
#include "../../shared/source/overlay_composition.h"
#include <cstring>
namespace fastworld {
using overlaycomposition::Rect;
using overlaycomposition::CameraOffset;
struct Placement {
 Rect image{},region{},hole{}; // region and hole are image-local, not world coordinates
 bool visible()const{return region.w>0&&region.h>0;}
};
inline Placement place(Rect image,Rect viewport,Rect radar,CameraOffset scale,int sourceX,int sourceY,int cameraX,int cameraY){
 using overlaycomposition::intersection;
 if(viewport.w<=0||viewport.h<=0||!scale.valid()||!overlaycomposition::translate(image,scale,sourceX,sourceY,cameraX,cameraY))return {};
 auto clipped=intersection(image,viewport);if(clipped.w<=0||clipped.h<=0)return {};
 auto hole=intersection(clipped,radar);if(hole==clipped)return {};
 clipped.x-=image.x;clipped.y-=image.y;
 if(hole.w>0&&hole.h>0){hole.x-=image.x;hole.y-=image.y;}
 return {image,clipped,hole};
}
// The ordinary renderer may draw a small band from its existing records.
// No new world sampling is implied. Until the real viewport leaves this
// coverage, pure camera movement doesn't owe a replacement raster.
inline Rect coverage(Rect clip,int margin){return {clip.x-margin,clip.y-margin,clip.w+2*margin,clip.h+2*margin};}
inline bool covers(Rect prior,Rect clip,CameraOffset scale,int sourceX,int sourceY,int cameraX,int cameraY){
 return prior.w>0&&prior.h>0&&overlaycomposition::translate(prior,scale,sourceX,sourceY,cameraX,cameraY)&&overlaycomposition::intersection(prior,clip)==clip;
}
inline bool withinTolerance(double a,double b,double tolerance){return std::abs(a-b)<=tolerance;}
template<class T>bool translatedXY(const T&a,const T&b,double dx,double dy,double tolerance){
 if(!withinTolerance(double(a.x)+dx,b.x,tolerance)||!withinTolerance(double(a.y)+dy,b.y,tolerance))return false;
 T copy;std::memcpy(&copy,&a,sizeof(T));copy.x=b.x;copy.y=b.y;
 return std::memcmp(&copy,&b,sizeof(T))==0;
}
template<class T>bool translatedLine(const T&a,const T&b,double dx,double dy,double tolerance){
 if(!withinTolerance(double(a.tx)+dx,b.tx,tolerance)||!withinTolerance(double(a.ty)+dy,b.ty,tolerance))return false;
 T copy;std::memcpy(&copy,&a,sizeof(T));copy.tx=b.tx;copy.ty=b.ty;return translatedXY(copy,b,dx,dy,tolerance);
}
template<class T,class Equal>bool translatedArray(const T*a,const T*b,int count,Equal equal){
 for(int i=0;i<count;++i)if(!equal(a[i],b[i]))return false;return true;
}
// The compositor retains the actual uploaded image. Changing the camera can
// change placement and the visible window region, never the upload decision.
// Independent content cadence: keep the last successfully uploaded source
// while the camera continues moving at the presentation cadence.
struct UploadCadence {
 uint32_t at=0;bool valid=false;
 bool due(uint32_t now)const{return !valid||uint32_t(now-at)>=33;}
 void committed(uint32_t now){at=now;valid=true;}
};
struct Displayed {
 const void* pixels=nullptr;Placement geometry{};int originX=0,originY=0;bool visible=false;
 bool upload(const void*next)const{return !pixels||pixels!=next;}
 bool recut(const Placement&next)const{return geometry.region!=next.region||geometry.hole!=next.hole;}
 // The high-rate lane samples camera state regardless of content, but
 // a truly stationary image only owes a periodic window-health check.
 bool needsWindowCheck(const Placement&next,const void*nextPixels,uint32_t now,uint32_t checkedAt,bool repair)const{
  return repair||!visible||!checkedAt||uint32_t(now-checkedAt)>=16||upload(nextPixels)||
   geometry.image!=next.image||recut(next);
 }
 bool move(const Placement&next,int x,int y)const{return !visible||geometry.image!=next.image||originX!=x||originY!=y;}
};
}
