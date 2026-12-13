#ifdef NDEBUG
#undef NDEBUG
#endif
#ifndef MATERIAL_RENDERER_HEADER
#define MATERIAL_RENDERER_HEADER "../../external_reader/source/radar_scene.h"
#endif
#include MATERIAL_RENDERER_HEADER
#include <cassert>
#include <cstdio>
using namespace external;
struct Assets {
 struct ActorArt {bool pure=true;};
 unsigned captures=0,renders=0;bool pure=true;uint64_t epoch=1;
 static size_t cost(const ActorArt&){return sizeof(ActorArt);}
 static bool pureShapePose(const ActorArt&a){return a.pure;}
 uint64_t revision(){return epoch;}
 bool palette(bool,std::array<uint32_t,256>&p){p.fill(0xffffffff);return true;}
 bool tile(uint32_t,unsigned,const std::array<uint32_t,256>&,voxel::Image&i){i.width=60;i.height=30;i.x=-30;i.y=-15;i.pixels.assign(1800,0xff888888);return true;}
 bool overlay(uint32_t,uint32_t,int,voxel::Image&,bool=false){return false;}
 bool shroud(bool,int,voxel::Image&){return false;}
 bool convertPalette(uint32_t,std::array<uint32_t,256>&){return false;}
 bool spritePalette(uint32_t,const std::string&,bool,uint32_t,std::array<uint32_t,256>&){return false;}
 bool particlePalette(std::array<uint32_t,256>&){return false;}
 bool debrisPalette(uint32_t,std::array<uint32_t,256>&){return false;}
 std::vector<std::string> spriteNames(uint32_t,uint32_t,bool){return {};}
 bool resourceSprite(uint32_t,uint32_t,const std::array<uint32_t,256>&,int,voxel::Image&,bool,bool){return false;}
 bool overlayDepthShape(voxel::Image&,unsigned,bool){return false;}
 int resourceFrames(uint32_t,uint32_t,bool){return 0;}

 bool captureActor(uint32_t,uint32_t,uint32_t,ActorArt&a){++captures;a.pure=pure;return true;}
 bool captureAnimation(uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,ActorArt&){return false;}
 void buildingPose(uint32_t,uint32_t,visual::Pose&){}
 bool renderActor(const ActorArt&a,const visual::Pose&p,voxel::Image&i){
  ++renders;i.width=i.height=60;i.x=i.y=-30;i.writeDepth=false;
  uint32_t color=0xff000000u|(uint32_t(p.frame+1)<<16)|(uint32_t(p.turretFrame+1)<<8)|uint32_t(p.buildingFlags+2);
  if(!a.pure)color^=uint32_t(p.bodyFine&255);
  i.pixels.assign(3600,color);return true;
 }
};
int main(){
 auto terrain=std::make_shared<radar::Terrain>();terrain->geo={64,64,64,64,128,128,1,0x10000,0x20000,512*512,{64,64,0,0,64,64},128,128};
 terrain->colors.resize(512*512);terrain->art.resize(512*512);terrain->reveal=true;
 terrain->colors[64*512+64]=0xa03020;terrain->art[64*512+64].type=1;
 radar::Frame frame;frame.terrain=terrain;frame.tick=100;frame.frame=1;frame.markerScanValid=frame.posesPrepared=true;
 radar::Marker m;m.u=m.v=.5;m.x=m.y=64*256+128;m.object=0x10000;m.type=0x20000;m.id=1;m.kind=2;m.pose.frame=5;m.pose.turretFrame=6;frame.markers={m};
 auto read=[](uint32_t,void*,size_t){return false;};
 Assets a;radar::SceneRenderer<Assets> renderer;renderer.outputSized(true);xbrzadapter::gpuPresentation(false);
 auto render=[&]{++frame.frame;frame.tick+=50;auto out=renderer.render(frame,128,64,read,a,{},1,false,true,false,true);assert(out&&renderer.objectCoverage().second==1);return out;};
 auto first=render();auto original=renderer.exactImage(frame.markers.front());
 assert(original&&a.renders==1&&a.captures==1);
 for(int n=1;n<=256;++n){auto&p=frame.markers.front().pose;p.body=uint8_t(n%32);p.turret=uint8_t((n+9)%32);p.bodyFine=n%256;p.turretFine=(n+17)%256;p.rawBarrel=uint16_t(n*13);p.gunFrame=n;p.hvaBody=n;p.hvaTurret=n+1;p.recoil[0]=float(n);auto out=render();
  assert(out->pixels==first->pixels);
#ifndef BASELINE_RENDERER
  assert(renderer.exactImage(frame.markers.front())==original);
#endif
 }
#ifdef BASELINE_RENDERER
 assert(a.renders==257&&a.captures==1);
 std::printf("PASS baseline: %u rasterizations across 256 irrelevant pose changes, exact pixels unchanged\n",a.renders);
 return 0;
#endif
 assert(a.renders==1&&a.captures==1);
 // Real material inputs must still produce distinct images. The exact
 // source remains retained for published frames while the cache changes.
 ++frame.markers[0].pose.frame;auto changed=render();assert(changed->pixels!=first->pixels&&a.renders==2);
 ++frame.markers[0].pose.turretFrame;auto turret=render();assert(turret->pixels!=changed->pixels&&a.renders==3);
 ++frame.markers[0].pose.buildingFlags;auto flags=render();assert(flags->pixels!=turret->pixels&&a.renders==4);
 ++frame.markers[0].pose.doorFrame;render();assert(a.renders==5);
 ++frame.markers[0].pose.variant;render();assert(a.renders==6&&a.captures==2);
 // Asset revision/type changes drop the pure-SHP proof. A new capture
 // identifying geometry (including a building gun) keeps full pose keys.
 ++a.epoch;a.pure=false;frame.markers[0].pose.bodyFine=7;
 auto geometry=render();++frame.markers[0].pose.bodyFine;auto turn=render();
 assert(turn->pixels!=geometry->pixels&&a.renders==8);
 assert(original->pixels.front()==0xff060702u);
 std::puts("PASS actual SceneRenderer: 256 irrelevant SHP pose changes -> one raster; body/turret frame, components and variant remain distinct; geometry pose changes still render");
}
