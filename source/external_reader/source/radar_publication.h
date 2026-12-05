#pragma once
#include "radar_map.h"
namespace external { namespace radar {
// Worker identity (pid/match/mode/profile) is checked by its generation. This
// predicate permits skipping a hidden diagram only while a complete real
// scene of the same world and requested size can remain on screen.
inline bool reusableRealScene(const Frame&previous,const Frame&current,int width,int height){
 return previous.terrain&&current.terrain&&previous.scene&&previous.frame<=current.frame&&
  previous.terrain->reveal==current.terrain->reveal&&previous.terrain->geo.same(current.terrain->geo)&&
  previous.scene->width==width&&previous.scene->height==height&&
  (previous.scene->gpu||previous.scene->pixels.size()==size_t(width)*height);
}
struct PublicationContext {uint32_t house=0,cells=0;int frame=-1;bool active=false;mapbounds::Bounds bounds;bool readable=false;int rawWidth=0,rawHeight=0;};
template<class Read>PublicationContext publicationContext(Read read){
 PublicationContext out;uint8_t battlefield=0;
 bool fields=read(0xA83D4C,&out.house,sizeof out.house)&&read(Map+0x13C,&out.cells,sizeof out.cells)&&
             read(0xA8ED84,&out.frame,sizeof out.frame)&&read(0xA8E9A0,&battlefield,sizeof battlefield)&&
             read(Map+0x1240,&out.rawWidth,sizeof out.rawWidth)&&read(Map+0x1244,&out.rawHeight,sizeof out.rawHeight);
 auto display=display::inspect(read);out.bounds=mapbounds::sample(read);
 out.readable=fields&&display.readable&&out.bounds.valid()&&out.rawWidth>0&&out.rawHeight>0;
 out.active=out.readable&&battlefield==1&&display.visible();return out;
}
inline bool sameWorld(const Frame&sample,const PublicationContext&current){
 return sample.terrain&&current.active&&current.house==sample.terrain->geo.house&&current.cells==sample.terrain->geo.cells&&current.frame>=sample.frame&&current.bounds.valid()&&current.bounds==sample.terrain->geo.bounds&&current.rawWidth==sample.terrain->geo.sourceWidth()&&current.rawHeight==sample.terrain->geo.sourceHeight();
}
// Check age when sampling ends, not after disk IO and CPU rasterization. A
// render taking three game ticks is still a valid completed image of this map.
inline bool freshMarkers(const Frame&sample,const PublicationContext&sampled){
 return sameWorld(sample,sampled)&&int64_t(sampled.frame)-sample.frame<=2;
}
// A producer-owned observation remains usable until world retirement.
// Standalone captures retain their existing age policy.
inline bool recentMarkers(const Frame&sample,const PublicationContext&current,uint32_t now,uint32_t maximumAge=350){
 return sample.markerScanValid&&sameWorld(sample,current)&&
  ((sample.sourceFrame&&(worldframe::displayGraphSource(sample.sourceFrame->key)||sample.frame==current.frame))||
   uint32_t(now-(sample.observationTick?sample.observationTick:sample.tick))<=maximumAge);
}
inline bool recoverableScene(const Frame&sample,const PublicationContext&current,uint32_t now,
 int previousFrame,uint8_t revealOptions,bool particles,bool lasers,const worldframe::Token&source){
 return sample.sourceFrame&&sample.frame>=previousFrame&&sample.revealOptions==revealOptions&&
  (!source||sample.sourceFrame->key.sameWorld(source->key))&&
  supportsEffects(sample,particles,lasers)&&recentMarkers(sample,current,now);
}
}}
