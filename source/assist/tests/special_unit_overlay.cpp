#include "../source/formation.h"
#include "../../external_reader/source/projection.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <vector>
using namespace assist;
static uint32_t tick=1000;static uint32_t GetTickCount(){return tick;}
#include "../../shared/source/world_frame.h"
#include "../source/special_unit_overlay_engine.h"
struct Memory {
 std::vector<uint8_t>bytes=std::vector<uint8_t>(0xC00000);
 template<class T>void put(uint32_t p,T v){std::memcpy(bytes.data()+p,&v,sizeof v);}
 bool read(uint32_t p,void*out,size_t n){if(p<0x10000||uint64_t(p)+n>bytes.size())return false;std::memcpy(out,bytes.data()+p,n);return true;}
};
struct Reader {worldframe::Snapshot frame;bool complete=true;
 bool readFresh(uint32_t p,void*out,size_t n){const bool ok=frame.read(p,out,n);if(!ok)complete=false;return ok;}
 bool worldFrameComplete()const{return complete;}
};
struct Assets {
 struct ActorArt {external::voxel::Model model;uint32_t type=0;};
 unsigned captures=0,renders=0;std::vector<uint32_t>capturedTypes;std::vector<external::visual::Pose>poses;
 std::map<std::tuple<uint32_t,int,int>,std::shared_ptr<const external::voxel::Image>> images;
 void identity(uint32_t,uint32_t){}uint64_t revision(){return 1;}
 bool captureActor(uint32_t,uint32_t t,uint32_t,ActorArt&a){++captures;a.type=t;capturedTypes.push_back(t);return true;}
 bool renderSharedActor(const ActorArt&a,const external::visual::Pose&p,std::shared_ptr<const external::voxel::Image>&out){
  ++renders;poses.push_back(p);auto key=std::make_tuple(a.type,p.body,p.frame);auto&image=images[key];
  if(!image){auto next=std::make_shared<external::voxel::Image>();next->width=next->height=1;next->pixels={0xff804000u|uint32_t(p.body)|uint32_t(std::max(0,p.frame)&255)};image=next;}out=image;return true;
 }
};
int main(){
 Memory memory;Reader reader;Assets assets;specialoverlay::Renderer<Reader,Assets>render(reader,assets);render.paint.process=7;render.paint.epoch=1;render.paint.decodeBudgetMs=10000;
 constexpr uint32_t a=0x200000,b=0x210000,t=0x300000,spy=0x320000,owner=0x400000,observer=0x410000,tree=0x340000,cellA=0x700000,cellB=0x710000,cellC=0x720000;
 auto setup=[&](uint32_t p,uint32_t type,int kind,int cloak,int angle){
  memory.put(p,kind==1?0x7EB058u:0x7F5C70u);memory.put(p+0x10,p+1);memory.put(p+0x21C,owner);memory.put(p+(kind==1?0x6C0:0x6C4),type);
  memory.put(p+0x6C,100);memory.put(p+0x74,uint8_t(1));memory.put(p+0x90,uint8_t(1));memory.put(p+0x220,cloak);
  memory.put(p+0x9C,1024);memory.put(p+0xA0,512);memory.put(p+0x388,uint16_t(angle));
 };
 setup(a,t,2,2,16384);setup(b,spy,1,0,32768);memory.put(spy+0xEBE,uint8_t(1));
 memory.put(0xA83D4C,observer);memory.put(observer+0x30,0);memory.put(owner+0x30,1);memory.put(0xB73550,0x123400u);
 memory.put(0x87F7E8+0x13C,0x100000u);memory.put(0x87F7E8+0x140,512*512);
 auto cell=[&](int x,int y,uint32_t at){memory.put(0x100000+(y*512+x)*4,at);memory.put(at+0x24,int16_t(x));memory.put(at+0x26,int16_t(y));};
 cell(4,2,cellA);cell(8,2,cellB);cell(6,2,cellC);memory.put(t,0x7F6218u);
 memory.put(0xA8E318+4,0x600100u);memory.put(0xA8E318+8,1);memory.put(0xA8E318+16,1);memory.put(0x600100,tree);memory.put(tree,0x7F5180u);
 // Give the two one-pixel actors distinct screen positions. At equal depth
 // and identical coordinates the compositor correctly rejects the second
 // pixel, so an opaque spy could be hidden by the concealed naval actor.
 memory.put(b+0x9C,2048);
 memory.put(b+0x1D8,uint8_t(1));memory.put(b+0x518,t);memory.put(b+0x51C,0xDEADBEEFu);
 memory.put(spy+0xE3C,0x500000u);memory.put(0x500004,1);memory.put(0x500008,1);
 for(unsigned i=0;i<32;++i)memory.put(0x7EAEFC+i*4,int(i/4));
 std::vector<external::enemies::Marker>targets(2);
 targets[0].object=a;targets[0].id=a+1;targets[0].type=t;targets[0].owner=owner;targets[0].kind=2;
 targets[1].object=b;targets[1].id=b+1;targets[1].type=spy;targets[1].owner=owner;targets[1].kind=1;
 auto seal=[&](uint32_t omit=0){++tick;worldframe::Key key{};key.frame=tick;reader.frame.reset(key);auto read=[&](uint32_t p,void*out,size_t n){return memory.read(p,out,n);};
  for(uint32_t p=0x10000;p<memory.bytes.size();p+=4096)if(p!=omit)assert(reader.frame.prefetch(read,p,4096));assert(reader.frame.seal());reader.complete=true;};
 external::Projection projection{0,0,800,600};
 seal();render.update(targets,projection,tick);assert(reader.complete&&render.paint.visuals.size()==2&&render.identities.size()==2);
 assert(assets.capturedTypes[0]==t&&assets.capturedTypes[1]==spy);assert(assets.poses[0].body==8&&assets.poses[1].body==16);
 auto image=render.compose(false,1);assert(image);bool opaque=false,concealed=false;for(auto p:image->pixels){opaque|=(p>>24)==255;concealed|=(p>>24)==128;}assert(opaque&&concealed);
 for(const auto&v:render.paint.visuals){const auto at=size_t(v.y-image->y)*image->width+size_t(v.x-image->x);assert(at<image->pixels.size());assert((image->pixels[at]>>24)==(v.x==60?128u:255u));}
 assert(render.compose(false,1)==image);auto ghost=render.paint.compose(false,1);unsigned alpha=0;for(auto p:ghost->pixels)alpha=std::max(alpha,p>>24);assert(alpha==124);assert(render.compose(false,1)!=ghost);
 std::puts("PASS true unit Type/owner, independent headings, additive pixels, native formation opacity unchanged");
 render.paint.decodeBudgetMs=-1;seal();render.update(targets,projection,tick);assert(reader.complete&&render.identities.size()==2&&render.paint.missing==1);
 tick+=151;seal();render.update(targets,projection,tick);assert(render.identities.size()==1);
 render.paint.decodeBudgetMs=10000;seal();render.update(targets,projection,tick);assert(render.identities.size()==2);
 std::puts("PASS bounded decode reuses recent same-identity pose without alternating visibility or extending expiry");
 memory.put(a+0x9C,1536);seal();const int x=render.paint.visuals[0].x;render.update(targets,projection,tick);assert(reader.complete);bool moved=false;for(const auto&v:render.paint.visuals)moved|=v.x==x+60;assert(moved);
 memory.put(a+0x6C,0);seal();render.update(targets,projection,tick);assert(render.identities.size()==1&&render.identities[0].object==b);
 memory.put(a+0x6C,100);memory.put(a+0x11C,0x220000u);seal();render.update(targets,projection,tick);assert(render.identities.size()==1);
 memory.put(a+0x11C,0u);memory.put(a+0x10,999u);seal();render.update(targets,projection,tick);assert(render.identities.size()==1);
 memory.put(a+0x10,a+1);memory.put(t+0xC9A,uint8_t(1));seal();render.update(targets,projection,tick);assert(render.identities.size()==1);
 memory.put(t+0xC9A,uint8_t(0));memory.put(a+0x220,0);std::memcpy(memory.bytes.data()+t+0x24,"MGTK",5);seal();render.update(targets,projection,tick);assert(render.identities.size()==1);
 // A Mirage's type and active flag alone are insufficient; native tree
 // appearance admits the overlay, detection/blink and actual tank do not.
 memory.put(a+0x1D8,uint8_t(1));memory.put(a+0x518,tree);memory.put(a+0x51C,owner);
 seal();render.update(targets,projection,tick);assert(reader.complete&&render.identities.size()==2);
 memory.put(cellC+0xAC,uint16_t(1));seal();render.update(targets,projection,tick);assert(render.identities.size()==1);
 memory.put(cellC+0xAC,uint16_t(0));memory.put(a+0x1EC,int(tick));memory.put(a+0x1F4,100);seal();render.update(targets,projection,tick);assert(render.identities.size()==1);
 memory.put(a+0x1F4,0);seal();render.update(targets,projection,tick);assert(render.identities.size()==2);
 std::puts("PASS current position/death/passenger/identity/Invisible; only actual undetected Mirage tree admits model");
 memory.put(a+0x9C,100000);seal();render.update(targets,projection,tick);assert(render.identities.size()==1);memory.put(a+0x9C,1536);
 seal(t&~4095u);render.update(targets,projection,tick);assert(!reader.complete);
 seal();render.update(targets,projection,tick);assert(reader.complete&&render.identities.size()==2);
 auto current=std::make_unique<external::enemies::Frame>();current->count=2;std::copy(targets.begin(),targets.end(),current->items);
 assert(specialoverlay::stillPresent(render.identities,*current));++current->items[0].owner;assert(!specialoverlay::stillPresent(render.identities,*current));--current->items[0].owner;++current->items[0].type;assert(!specialoverlay::stillPresent(render.identities,*current));
 assert(specialoverlay::enabled(true,1)&&!specialoverlay::enabled(false,1)&&!specialoverlay::enabled(true,0));
 std::puts("PASS viewport culling, real missing-page rejection/recovery, removal/type/owner validation and independent special-toggle mode admission");
 // A naval SHP with a stationary native counter must still animate at its
 // configured IdleRate, advancing by simulation frames rather than wall time.
 constexpr uint32_t ship=0x600000;
 memory.put(a+0x1D8,uint8_t(0));memory.put(a+0x674,ship);memory.put(ship,0x7F2D8Cu);memory.put(ship+8,a);
 memory.put(a+0x6C0,-1);memory.put(a+0x220,2);memory.put(a+0x538,0);
 memory.put(t+0xE3C,8);memory.put(t+0xE5C,int8_t(6));memory.put(t+0x298,8);
 render.reset();std::vector<external::enemies::Marker>only{targets[0]};
 seal();const int initial=tick;render.update(only,projection,initial);
 assert(render.paint.visuals.size()==1);auto firstPose=assets.poses.back().frame;
 auto firstImage=render.paint.visuals[0].image;assert((firstImage->pixels[0]>>24)==128);
 assert((assets.images.at(std::make_tuple(t,int(assets.poses.back().body),firstPose))->pixels[0]>>24)==255);
 auto firstComposite=render.compose(false,1);assert(firstComposite);
 seal();render.update(only,projection,initial);assert(assets.poses.back().frame==firstPose&&render.paint.visuals[0].image==firstImage);
 seal();render.update(only,projection,initial+8);assert(assets.poses.back().frame==firstPose+1&&render.paint.visuals[0].image!=firstImage);
 // A new, uncached pose must finish alpha conversion even when the decode
 // admission used up its entire time slice. Keep the actor visible.
 render.paint.decodeBudgetMs=-1;memory.put(a+0x538,3);seal();render.update(only,projection,initial+9);
 assert(assets.poses.back().frame==firstPose+3&&render.paint.visuals.size()==1&&render.identities.size()==1&&render.paint.missing==0);
 assert((render.paint.visuals[0].image->pixels[0]>>24)==128&&render.paint.visuals[0].image!=firstImage);
 render.paint.decodeBudgetMs=10000;
 memory.put(a+0x220,3);memory.put(a+0x224,0);seal();render.update(only,projection,initial+10);assert(render.paint.visuals.empty()&&render.identities.empty()&&!render.compose(false,1));
 memory.put(a+0x220,2);memory.put(cellC+0x7C,uint16_t(1));seal();render.update(only,projection,initial+10);assert(render.paint.visuals.empty());
 memory.put(cellC+0x7C,uint16_t(0));seal();render.update(only,projection,initial+10);assert(render.paint.visuals.size()==1);
 memory.put(b+0x1D8,uint8_t(0));seal();render.update(targets,projection,initial+10);assert(std::none_of(render.identities.begin(),render.identities.end(),[&](auto&i){return i.object==b;}));
 memory.put(a+0x3CA,int16_t(100));seal();auto revision=render.paint.paintRevision;render.update(only,projection,initial+10);
 assert(render.paint.visuals[0].material.clipBottom==100-render.paint.visuals[0].y&&render.paint.paintRevision!=revision);
 memory.put(ship+0x5F,uint8_t(1));memory.put(t+0xE1C,2);memory.put(t+0xE28,64);seal();render.update(only,projection,initial+11);assert(assets.poses.back().sequence==3&&assets.poses.back().frame==firstPose+3);
 memory.put(ship+0x5F,uint8_t(0));seal();render.update(only,projection,initial+12);assert(assets.poses.back().sequence==2&&assets.poses.back().frame>=64);
 assert(specialpose::opacity(0,0,16)==255&&specialpose::opacity(1,1,16)==191&&specialpose::opacity(2,16,16)==128&&specialpose::opacity(3,0,16)==255);
 std::puts("PASS stationary naval SHP animation, simulation pause, native counter resync, moving/standing bank, cloak alpha and waterline invalidation");
 // Clearing does not mutate already published immutable image bytes.
 auto saved=render.compose(false,1);auto pixels=saved->pixels;render.reset();assert(render.paint.visuals.empty()&&saved->pixels==pixels);
}
