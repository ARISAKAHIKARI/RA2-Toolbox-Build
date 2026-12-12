#pragma once
#include "world_frame_artwork_capture.h"
#include "world_frame.h"
#include "world_frame_recovery.h"
#include "world_frame_page_sort.h"
#include "world_frame_area.h"
#include "../../external_reader/source/catalogue_stamp.h"
#include "../../external_reader/source/crate_observation.h"
#include "../../external_reader/source/map_bounds.h"
#include <limits>
#include <unordered_map>
#include <unordered_set>

namespace worldframe {
// Producer-local decoded metadata. Keep game rule decisions on the dispatcher.
struct CatalogueRow {
 external::catalogue::TypeProbe probe{};
 uint32_t table=0;int index=0,cost=0;uint8_t naval=0;uint16_t name[40]{};
};
using CatalogueRows=std::vector<CatalogueRow>;
inline void stampTypeCatalogue(Snapshot& snapshot,bool isolated=false,CatalogueRows* rows=nullptr){
 if(rows)rows->clear();
 external::catalogue::Stamp stamp;
 const auto read=[&](uint32_t address,void*out,size_t bytes){return snapshot.read(address,out,bytes);};
 uint64_t projection=1469598103934665603ull;bool projectionComplete=true;
 const bool stamped=snapshot.sealed()&&!snapshot.overflow()&&external::catalogue::captureVisit(read,stamp,
  [&](uint32_t table,int index,const external::catalogue::TypeProbe&probe){
   if(!isolated||!projectionComplete)return;
   const auto type=probe.pointer;uint32_t name=0,cost=0,vtable=0;uint8_t naval=0;
   projectionComplete=read(type,&vtable,4)&&read(type+0x60,&name,4)&&read(type+0x610,&cost,4)&&read(type+0xCCE,&naval,1);
   auto mix=[&](uint32_t value){projection=(projection^value)*1099511628211ull;};
   mix(vtable);mix(name);mix(cost);mix(naval);
   if(!projectionComplete)return;
   CatalogueRow row{};row.probe=probe;row.table=table;row.index=index;row.naval=naval;std::memcpy(&row.cost,&cost,4);
   if(name>=0x10000)for(unsigned n=0;n<39;++n){
    uint16_t unit=0;if(!read(name+n*2,&unit,2)){mix(0x10000);break;}
    mix(unit);if(!unit)break;
    row.name[n]=unit;
   }
   if(!row.name[0])for(unsigned n=0;n<23&&probe.id[n];++n)row.name[n]=uint8_t(probe.id[n]);
   if(rows)rows->push_back(row);
  });
 const bool complete=stamped&&projectionComplete;
 if(rows&&!complete)rows->clear();
 snapshot.catalogue={complete?(isolated?stamp.hash^projection:stamp.hash):0,true,complete,isolated};
}
struct SceneGeometry {
 std::array<int,6> bounds{};int width=0,height=0;bool readable=false;
 bool same(const SceneGeometry&other)const{
  return readable&&other.readable&&bounds==other.bounds&&width==other.width&&height==other.height;
 }
};
template<class Read>SceneGeometry sceneGeometry(Read read){
 SceneGeometry geometry;
 geometry.readable=read(0x87F7E8+0xF4,geometry.bounds.data(),sizeof geometry.bounds)&&
  read(0x87F7E8+0x1240,&geometry.width,sizeof geometry.width)&&
  read(0x87F7E8+0x1244,&geometry.height,sizeof geometry.height)&&geometry.width>0&&geometry.height>0;
 return geometry;
}
// Capture membership is temporary, but the game-thread allocator is shared
// with the engine. Reusing flat buckets avoids allocating and freeing one
// unordered_set node per object on every logic frame. Generations clear only
// membership, never preserve observations or skip the next frame's live read.
class CaptureSet {
 struct Entry {uint32_t address,generation;};
 Entry*entries_=nullptr;size_t size_=0,capacity_=0;uint32_t generation_=1;bool failed_=false;PageAllocator allocator_;
 static size_t hash(uint32_t address){address^=address>>16;address*=0x7feb352du;address^=address>>15;address*=0x846ca68bu;return address^(address>>16);}
 size_t slot(uint32_t address)const{size_t i=hash(address)&(capacity_-1);while(entries_[i].generation==generation_&&entries_[i].address!=address)i=(i+1)&(capacity_-1);return i;}
 bool grow(){
  if(capacity_>(std::numeric_limits<size_t>::max)()/2/sizeof(Entry)){failed_=true;return false;}
  const size_t next=capacity_?capacity_*2:32;auto*replacement=static_cast<Entry*>(allocator_.allocate(next*sizeof(Entry),allocator_.context));
  if(!replacement){failed_=true;return false;}
  for(size_t i=0;i<next;++i)::new(static_cast<void*>(replacement+i))Entry{};
  for(size_t i=0;i<capacity_;++i)if(entries_[i].generation==generation_){size_t at=hash(entries_[i].address)&(next-1);while(replacement[at].generation)at=(at+1)&(next-1);replacement[at]={entries_[i].address,generation_};}
  if(entries_)allocator_.release(entries_,allocator_.context);entries_=replacement;capacity_=next;return true;
 }
public:
 struct Insertion {bool second;};
 explicit CaptureSet(PageAllocator allocator={})noexcept:allocator_(allocator.allocate&&allocator.release?allocator:PageAllocator{}){}
 ~CaptureSet(){if(entries_)allocator_.release(entries_,allocator_.context);}
 CaptureSet(const CaptureSet&)=delete;CaptureSet&operator=(const CaptureSet&)=delete;
 bool valid()const{return !failed_;}size_t capacity()const{return capacity_;}
 void clear(){size_=0;failed_=false;if(!++generation_){for(size_t i=0;i<capacity_;++i)entries_[i].generation=0;generation_=1;}}
 bool count(uint32_t address)const{return capacity_&&entries_[slot(address)].generation==generation_;}
 Insertion insert(uint32_t address){
  if(failed_)return {false};
  size_t at=capacity_?slot(address):0;
  if(capacity_&&entries_[at].generation==generation_)return {false};
  // Reuse the first lookup unless a real growth changes the bucket mask.
  if(!capacity_||size_>=capacity_/2){if(!grow())return {false};at=slot(address);}
  entries_[at]={address,generation_};++size_;return {true};
 }
};
// Recently missed exact consumer field, not stale data. The acquisition
// boundary can fill this range before broad page subscriptions. A caller may
// store its last observed tick to bound the hint's lifetime.
struct CaptureScratch {
 CaptureSet actors,types,small,houses;
 std::vector<uint32_t>queue,list,docks,warmPages,warmSortScratch,technoRoster,blockPages,displayCells,displayCellPages;
 // Cache addresses and topology only, never mutable Cell bytes.
 Key displayTopologyWorld{};
 external::mapbounds::Bounds displayTopologyBounds{};
 std::vector<uint32_t> displayTopology,displayCellIndices;
 uint64_t displayTopologyBuilds=0;
 struct TileDependencies {
  uint32_t shape=0,subtileCount=0;
  std::array<uint64_t,64> subtiles{}; // 64x64 maximum shape
 };
 std::unordered_map<uint32_t,TileDependencies> displayTiles;
 CaptureSet sceneConverters,sceneSchemes,artReferences,artTypes,buildingArtTypes,voxelSites;
 std::vector<artwork::Root> artworkRoots;
 artwork::RootSet uniqueArtworkRoots;
 std::vector<uint32_t> displayTileTypes,displayOverlayTypes,displaySmudgeTypes;
 // Exact per-observation dependency sets. No per-Cell material array
 // and no sort of repeated tile/subtile pairs.
 std::vector<std::pair<uint32_t,uint8_t>> displayTilePairs;
 artwork::RootSet displayTileSeen;
 std::vector<uint32_t> displayShapeTypes,displayEffects,schemeScratch;
 CaptureSet displayShapeSeen,displayEffectSeen;
 std::vector<uint32_t> displayMaterialPages;
 CaptureSet displayMaterialSeen;
 Key technoKey{};uint32_t technoItems=0;int technoCount=-1;
 // A saved roster is only a pointer LIST, never a native command grant.
 // Match every source identity dimension before reusing its bytes.
 const uint32_t* capturedTechnoRoster(const Key&key,uint32_t items,int count)const{
  if(count<0||count>16384||count!=technoCount||items!=technoItems||
     !technoKey.sameFrame(key)||technoKey.serial!=key.serial||
     technoKey.tick!=key.tick||technoRoster.size()!=size_t(count))return nullptr;
  return technoRoster.data();
 }
 // Retained worker-owned buffer: enough to read 32 contiguous actor pages
 // with one OS call. No allocation, sort, or page scan on game callbacks.
 std::array<uint8_t,32*PageSize>pageScratch{};
 explicit CaptureScratch(PageAllocator allocator={}):actors(allocator),types(allocator),small(allocator),houses(allocator),sceneConverters(allocator),sceneSchemes(allocator),artReferences(allocator),artTypes(allocator),buildingArtTypes(allocator),voxelSites(allocator),displayShapeSeen(allocator),displayEffectSeen(allocator),displayMaterialSeen(allocator){}
 void reset(){actors.clear();types.clear();small.clear();houses.clear();displayTiles.clear();sceneConverters.clear();sceneSchemes.clear();artReferences.clear();artTypes.clear();buildingArtTypes.clear();voxelSites.clear();displayMaterialSeen.clear();displayShapeSeen.clear();displayEffectSeen.clear();displayTileSeen.clear();displayTilePairs.clear();displayShapeTypes.clear();displayEffects.clear();schemeScratch.clear();artworkRoots.clear();uniqueArtworkRoots.clear();queue.clear();list.clear();docks.clear();warmPages.clear();warmSortScratch.clear();technoRoster.clear();technoKey={};technoItems=0;technoCount=-1;}
 bool valid()const{return actors.valid()&&types.valid()&&small.valid()&&houses.valid()&&sceneConverters.valid()&&sceneSchemes.valid()&&artReferences.valid()&&artTypes.valid()&&buildingArtTypes.valid()&&voxelSites.valid()&&displayShapeSeen.valid()&&displayEffectSeen.valid()&&displayMaterialSeen.valid();}
};
// These layouts are inherited from the supported YR readers, not new native
// entry points. Capture discovers pointer dependencies without invoking any
// engine routine or modifying the game. Per-feature projections run after seal.
template<class Read>class CaptureGraph {
 Snapshot&frame_;Read live_;
 struct ScratchDeleter{void operator()(CaptureScratch*p)const{if(p){p->~CaptureScratch();std::free(p);}}};
 std::unique_ptr<CaptureScratch,ScratchDeleter>owned_;CaptureScratch*scratch_=nullptr;
 uint32_t demand_=Base;bool failed_=false;
 bool working(){if(!failed_&&(!scratch_||!scratch_->valid())){failed_=true;++frame_.counters.overflows;}return !failed_&&!frame_.overflow();}
 template<class T>T value(uint32_t at,T fallback={}){T v{};return frame_.capture(live_,at,&v,sizeof v)?v:fallback;}
 void block(uint32_t p,size_t n){
  if(!working()||!range(p,n))return;
  // Runtime graph discovery reads several contiguous pages for large records.
  // Coalesce cold pages before the original exact-range acquisition. Failed
  // speculative runs retain the existing individual/partial-page fallback.
  // Limit this to small records; large map arrays retain their existing path.
  // Host visual graphs own their missing-page acquisition. Batch large
  // contiguous map-pointer inventories in bounded spans; do not increase
  // the native callback's original small-record limit.
  const bool hostVisual=bool(frame_.controlSource)||displayGraphSource(frame_.key);
  if(n>=2*PageSize&&n<=(hostVisual?256u:16u)*PageSize){
   auto&pages=scratch_->blockPages;pages.clear();
   for(uint32_t page=p&~uint32_t(PageSize-1);uint64_t(page)<uint64_t(p)+n;page+=PageSize)pages.push_back(page);
   frame_.prefetchPages(live_,pages,scratch_->pageScratch.data(),scratch_->pageScratch.size(),false,hostVisual?32:16);
  }
  frame_.prefetch(live_,p,n);
 }
 void enqueue(uint32_t p){
  if(!working()||p<0x10000||p>=0x80000000u)return;
  if(scratch_->queue.size()>=65536){
   // A duplicate at capacity is harmless; only a new actor overflows.
   if(!scratch_->actors.count(p)){failed_=true;++frame_.counters.overflows;}return;
  }
  // One insertion lookup also answers whether this pointer was seen.
  if(scratch_->actors.insert(p).second)scratch_->queue.push_back(p);
 }
 void auxiliary(uint32_t p,size_t n){if(working()&&p>=0x10000&&scratch_->small.insert(p).second)block(p,n);}
 bool sceneArt()const{return (demand_&Visual)&&displayGraphSource(frame_.key);}
 bool resourceArt()const{return (demand_&(Visual|Resources))&&displayGraphSource(frame_.key);}
 void artworkRoot(artwork::Kind kind,uint32_t address,uint32_t second=0){
  if(resourceArt()&&address>=0x10000&&scratch_->artworkRoots.size()<16384&&scratch_->uniqueArtworkRoots.insert({kind,address,second}).second)
   scratch_->artworkRoots.push_back({kind,address,second});
 }
 void shapeReference(uint32_t p){
  if(!resourceArt()||!range(p,16)||!scratch_->artReferences.insert(p).second)return;
  uint8_t h[16]{};if(!frame_.capture(live_,p,h,sizeof h))return;
  if(artwork::half(h)==0xffff){
   artworkRoot(artwork::Name,artwork::word(h+8));
   artworkRoot(artwork::Shape,artwork::word(h+12));
  }else if(!artwork::half(h))artworkRoot(artwork::Shape,p);
 }
 void shapeType(uint32_t p){
  if(sceneArt()&&range(p,0xA8)&&scratch_->artTypes.insert(p).second)shapeReference(value<uint32_t>(p+0xA4));
 }
 void voxelReference(uint32_t at){
  if(!sceneArt()||!scratch_->voxelSites.insert(at).second)return;
  const uint32_t vxl=value<uint32_t>(at),hva=value<uint32_t>(at+4);
  if(range(vxl,28)&&range(hva,16))artworkRoot(artwork::Voxel,vxl,hva);
 }
 void animation(uint32_t p){
  if(!working()||p<0x10000||!scratch_->small.insert(p).second)return;
  block(p,0x400);const auto animType=value<uint32_t>(p+0xC8);auxiliary(animType,0x400);shapeType(animType);enqueue(value<uint32_t>(p+0xCC));
 }
 void house(uint32_t p){
  if(!working()||p<0x10000||!scratch_->houses.insert(p).second)return;block(p,0x5800);
  auxiliary(value<uint32_t>(p+0x34),0x400);
  if((demand_&Visual)&&displayGraphSource(frame_.key))block(p+0x16054,4);
  for(uint32_t offset:{0x53ACu,0x53B0u,0x53B4u,0x53B8u,0x53BCu,0x53CCu})auxiliary(value<uint32_t>(p+offset),0x80);
 }
 void sceneConverter(uint32_t p){
  if(!range(p,0x1B4)||!scratch_->sceneConverters.insert(p).second)return;
  block(p,0x1B4);
  const auto vt=value<uint32_t>(p);if(vt!=0x7E5358&&vt!=0x7ED0A4)return;
  const int rows=value<int>(p+0x16C),bpp=value<int>(p+4);
  const auto data=value<uint32_t>(p+0x170);
  if(bpp==2&&rows>0&&rows<=256&&range(data,size_t(rows)*512))block(data,size_t(rows)*512);
  const auto row=value<uint32_t>(p+0x174);if(bpp==2&&range(row,512))block(row,512);
 }
 void sceneSchemeVector(uint32_t p){
  if(!range(p,24)||!scratch_->sceneSchemes.insert(p).second)return;
  auto&schemes=scratch_->schemeScratch;
  if(vector(p,512,schemes))for(uint32_t scheme:schemes){
   if(!range(scheme,0x314))continue;
   block(scheme,0x314);sceneConverter(value<uint32_t>(scheme+0x30C));
  }
 }
 static constexpr uint32_t CatalogueTables[]={0xA8E348u,0xA83CE0u,0xA8B218u,0xA83C68u};
 bool catalogueTypes(uint32_t table,std::vector<uint32_t>&list){
  if(!vector(table,4096,list))return false;
  for(uint32_t p:list){
   if(!range(p,0xD55))continue;
   block(p+0x24,24);block(p+0x232,1);block(p+0x634,0xBA);block(p+0xD54,1);
   if(resourceArt()&&(demand_&Resources)){
    // Future/unbuilt types need the same published name and lazy SHP root
    // as active actors. Capture just the binding, not all TypeClass bytes.
    block(p+0x1F8,25);block(p+0x6F0,4);
    shapeReference(value<uint32_t>(p+0x6F0));
   }
   if(demand_&(TypeCatalogue|HostVisualCatalogue)){
    block(p,4);block(p+0x610,4);block(p+0xCCE,1);
    auxiliary(value<uint32_t>(p+0x60),80);
   }
  }
  return true;
 }
 // Unit Monitor shares the type metadata used by the Runtime catalogue.
 void monitorStats(const std::vector<uint32_t>&houses){
  if(displayGraphSource(frame_.key)){
   for(uint32_t tab=0;tab<4;++tab){
    const uint32_t strip=0x87F7E8+0x1544+tab*3988;
    const int count=value<int>(strip+84,-1);
    if(count>0&&count<=75)block(strip+88,size_t(count)*52);
   }
  }
  constexpr uint32_t counters[]={0x5528u,0x5514u,0x553Cu,0x5500u};
  auto&list=scratch_->docks;
  for(size_t i=0;i<4;++i){
   if(!catalogueTypes(CatalogueTables[i],list))continue;
   for(uint32_t h:houses){
    if(!range(h,0x5800))continue;
    const int capacity=value<int>(h+counters[i]+8);
    const size_t count=capacity>0&&capacity<=65536?std::min(size_t(capacity),list.size()):0;
    if(count)block(value<uint32_t>(h+counters[i]+4),count*sizeof(int));
   }
  }
  for(uint32_t h:houses)if(range(h,90200))block(h+90154,40);
  if(vector(0xA8DA74u,32,list))for(uint32_t node:list)auxiliary(node,0x74);
  if(vector(0xA83E30u,1024,list))
   for(uint32_t factory:list){
    if(!range(factory,0x72))continue;
    block(factory,0x72);
    const uint32_t items=value<uint32_t>(factory+68);
    const int count=value<int>(factory+80),capacity=value<int>(factory+72);
    if(count>0&&count<=4096&&capacity>=count&&capacity<=65536)block(items,size_t(count)*4);
    block(value<uint32_t>(factory+88),0x6C8);
   }
 }
 // Collect the raw tile variation dependencies once per distinct type and
 // subtile. Selecting the actual variation (coordinate, damage, RNG table)
 // belongs to Host, not to the producer's per-Cell loop.
 template<class Reader>bool displayTileDependencies(Reader read,uint32_t t,unsigned sub){
  if(!t)return true;
  auto inserted=scratch_->displayTiles.try_emplace(t);
  auto&plan=inserted.first->second;
  if(inserted.second){
   auxiliary(t,0x400);
   int count=0;if(!read(t+0x2F0,&count,4))return false;
   uint32_t shape=0,h[4]{};
   if(!read(t+0xA4,&shape,4))return false;
   if(shape<0x10000)return working();
   if(!read(shape,h,sizeof h))return false;
   if(!h[0]||!h[1]||h[0]>64||h[1]>64)return working();
   plan.shape=shape;plan.subtileCount=h[0]*h[1];
   if(count>1&&count<=64){
   if(count>4){
    uint8_t ready=0;if(!read(0x89E7C7,&ready,1))return false;
    if(ready&&!frame_.prefetch(live_,0x89E620,64*4))return false;
   }else if(!frame_.prefetch(live_,0x81CCA8,16*4))return false;
   uint32_t next=t;
   for(int n=1;n<count;++n){
    uint32_t linked=0;if(!read(next+0x2BC,&linked,4))return false;
    if(linked<0x10000||linked==next)break;
    auxiliary(linked,0x400);next=linked;
   }
   }
  }
  if(!plan.subtileCount)return working();
  const unsigned index=sub%plan.subtileCount;
  const uint64_t bit=uint64_t(1)<<(index&63u);
  auto&known=plan.subtiles[index>>6];
  if(!(known&bit)){
   // The native foot-depth consumer needs the complete 16-byte TMP
   // dimensions and the selected frame's height/extra offset, even when
   // the tile has only one variation. Observe each possible linked shape
   // once per used subtile; artwork pixel bytes remain in the asset domain.
   uint32_t variant=t;const int count=std::clamp(value<int>(t+0x2F0),1,64);
   for(int n=0;n<count&&variant>=0x10000;++n){
    const uint32_t shape=value<uint32_t>(variant+0xA4);
    if(shape>=0x10000){
     uint32_t dims[4]{};
     if(!read(shape,dims,sizeof dims))return false;
     if(dims[0]>0&&dims[0]<=64&&dims[1]>0&&dims[1]<=64){
      uint32_t shapeFrame=0;
      if(!read(shape+16+(sub%(dims[0]*dims[1]))*4,&shapeFrame,4))return false;
      if(shapeFrame>=0x10000&&!frame_.prefetch(live_,shapeFrame,52))return false;
      artworkRoot(artwork::Tile,shape,sub%(dims[0]*dims[1]));
     }
    }
    const uint32_t next=value<uint32_t>(variant+0x2BC);
    if(next==variant)break;variant=next;
   }
   known|=bit;
  }
  return working();
 }
 // Scene consumers need real Cell records in the initial publication.
 // Reuse only the address plan after comparing the CURRENT pointer table;
 // terrain, visibility, effects and material links are read anew each time.
 bool displayTerrain(){
  const auto read=[&](uint32_t at,void*out,size_t n){return frame_.capture(live_,at,out,n);};
  const auto bounds=external::mapbounds::sample(read);
  if(!bounds.valid())return working(); // no usable terrain geometry yet
  auto&cells=scratch_->displayCells;auto&pages=scratch_->displayCellPages;
  auto&indices=scratch_->displayCellIndices;
  cells.resize(frame_.key.cellCount);
  if(!read(frame_.key.cells,cells.data(),cells.size()*4))return false;
  if(!scratch_->displayTopologyWorld.sameWorld(frame_.key)||
     scratch_->displayTopologyBounds!=bounds||scratch_->displayTopology!=cells){
   pages.clear();indices.clear();
   for(size_t i=0;i<cells.size();++i){
    const uint32_t p=cells[i];
    if(!p||!bounds.legal(int(i%512),int(i/512)))continue;
    if(!range(p,0x148)){scratch_->displayTopologyWorld={};return false;}
    indices.push_back(uint32_t(i));
    for(uint32_t page=p&~4095u;uint64_t(page)<uint64_t(p)+0x148;page+=PageSize)pages.push_back(page);
   }
   sortUniquePageAddresses(pages,scratch_->warmSortScratch);
   scratch_->displayTopology=cells;scratch_->displayTopologyWorld=frame_.key;
   scratch_->displayTopologyBounds=bounds;++scratch_->displayTopologyBuilds;
  }
  frame_.prefetchPages(live_,pages,scratch_->pageScratch.data(),scratch_->pageScratch.size(),false,32);
  if(!working()||!frame_.prefetch(live_,0x7F4194,256))return false;
  auto&tiles=scratch_->displayTileTypes;auto&overlays=scratch_->displayOverlayTypes;auto&smudges=scratch_->displaySmudgeTypes;
  if(!vector(0xA8ED28,65536,tiles)||!vector(0xA83D80,4096,overlays)||!vector(0xA8EC18,4096,smudges))return false;
  // Resource pool fields are dependencies too. Follow the raw records,
  // without evaluating the overlay variant on the Runtime thread.
  auto&resources=scratch_->docks;
  if(!vector(0xB0F4E8,256,resources))return false;
  for(uint32_t p:resources){
   uint32_t base=0;
   if(!range(p,0xF0))continue;
   if(!read(p+0xE0,&base,4)||!frame_.prefetch(live_,p+0xE8,8))return false;
   if(base>=0x10000&&!frame_.prefetch(live_,base+0x294,4))return false;
  }
  const auto at=[](const std::vector<uint32_t>&v,int n){return n>=0&&size_t(n)<v.size()?v[size_t(n)]:0u;};
  // Separate current Cell discovery from material record acquisition. All
  // dynamic Cell bytes are still freshly captured. Only the *addresses*
  // of the distinct material records are gathered for bounded bulk reads.
  // A material page can also contain mutable records, so never import old
  // page bytes or treat a stable type pointer as proof of stable contents.
  auto&pairs=scratch_->displayTilePairs;
  auto&ts=scratch_->displayTileSeen;
  auto&shapeTypes=scratch_->displayShapeTypes;auto&effects=scratch_->displayEffects;
  auto&ss=scratch_->displayShapeSeen;auto&es=scratch_->displayEffectSeen;
  const auto shapeDependency=[&](uint32_t p){if(p&&ss.insert(p).second)shapeTypes.push_back(p);};
  auto&materialPages=scratch_->displayMaterialPages;materialPages.clear();
  auto&seen=scratch_->displayMaterialSeen;seen.clear();
  const auto warmMaterial=[&](uint32_t p){
   if(!range(p,0x400)||!seen.insert(p).second)return;
   for(uint32_t page=p&~4095u;uint64_t(page)<uint64_t(p)+0x400;page+=PageSize)
    materialPages.push_back(page);
  };
  for(uint32_t i:indices){
   const uint32_t p=cells[i];
   if(!working())return false;
   // The full-page warmup already captured these bytes in THIS observation.
   // Borrow only while extracting fields; graph expansion can move pages.
   std::array<uint8_t,0x148> fallback;
   const uint32_t offset=p&(PageSize-1);const auto*page=frame_.find(p-offset);
   const uint8_t*cell=nullptr;
   if(page&&page->full&&offset+fallback.size()<=PageSize){cell=page->bytes.data()+offset;++frame_.counters.pageHits;}
   else{if(!read(p,fallback.data(),fallback.size()))return false;cell=fallback.data();}
   int tile=-1,overlay=-1,smudge=-1;uint32_t fx=0,rubble=0,converter=0;
   std::memcpy(&converter,cell+0x34,4);
   std::memcpy(&tile,cell+0x38,4);std::memcpy(&rubble,cell+0x40,4);
   std::memcpy(&overlay,cell+0x44,4);std::memcpy(&smudge,cell+0x48,4);
   std::memcpy(&fx,cell+0xFC,4);
   const bool clearTile=tile==65535;
   const uint8_t sub=clearTile?0:cell[0x11A];
   // No borrowed page pointer is accessed after graph expansion starts.
   sceneConverter(converter);
   if(clearTile&&!read(0xAA10B0,&tile,4))return false;
   const uint32_t tileType=at(tiles,tile),overlayType=at(overlays,overlay),smudgeType=at(smudges,smudge);
   if(tileType&&ts.insert({artwork::Tile,tileType,sub}).second)pairs.emplace_back(tileType,sub);
   shapeDependency(overlayType);shapeDependency(smudgeType);shapeDependency(rubble);
   if(fx&&es.insert(fx).second)effects.push_back(fx);
   warmMaterial(tileType);warmMaterial(overlayType);warmMaterial(smudgeType);
  }
  for(uint32_t p:overlays){warmMaterial(p);shapeDependency(p);}
  sortUniquePageAddresses(materialPages,scratch_->warmSortScratch);
  frame_.prefetchPages(live_,materialPages,scratch_->pageScratch.data(),scratch_->pageScratch.size(),false,32);
  // Original exact dependency walk remains the authority, including its
  // fallback on unreadable speculative pages and per-subtile variation links.
  if(!ss.valid()||!es.valid())return false;
  for(const auto&pair:pairs)if(!displayTileDependencies(read,pair.first,pair.second))return false;
  for(uint32_t p:shapeTypes){auxiliary(p,0x400);shapeType(p);}
  for(uint32_t p:effects)auxiliary(p,60);
  return working();
 }
 void weaponDependencies(uint32_t p){
  for(unsigned slot=0;slot<18;++slot)for(uint32_t base:{0x898u,0xA94u}){
   if(!working())return;
   const uint32_t weapon=value<uint32_t>(p+base+slot*28);if(weapon<0x10000||!scratch_->small.insert(weapon).second)continue;
   block(weapon,0x200);auxiliary(value<uint32_t>(weapon+0xA0),0x400);auxiliary(value<uint32_t>(weapon+0xAC),0x200);
  }
 }
 void type(uint32_t p){
  if(!working()||p<0x10000||!scratch_->types.insert(p).second)return;block(p,0x2000);auxiliary(value<uint32_t>(p+0x60),128);
  if(demand_&Ore){auto&docks=scratch_->docks;if(vector(p+0x3E8,256,docks))for(uint32_t dock:docks)block(dock,0x2000);}
  if(sceneArt()){sceneSchemeVector(value<uint32_t>(p+0xDF0));shapeType(p);}
  if(resourceArt()&&(demand_&Resources))shapeReference(value<uint32_t>(p+0x6F0));
  if(demand_&Combat)weaponDependencies(p);
 }
 void actor(uint32_t p){
  block(p,0x800);const uint32_t vt=value<uint32_t>(p);
  const int kind=vt==0x7F5C70?2:vt==0x7EB058?1:vt==0x7E3EBC?3:vt==0x7E22A4?0:-1;
  if(kind<0)return;
  const uint32_t actorType=value<uint32_t>(p+(kind==3?0x520:kind==1?0x6C0:0x6C4));
  type(actorType);house(value<uint32_t>(p+0x21C));
  if(sceneArt()&&range(actorType,0x2000)){
   if(kind==3&&scratch_->buildingArtTypes.insert(actorType).second){for(uint32_t offset:{0xE00u,0x1518u,0x14E4u,0x14FCu,0x14ECu,0x1504u,0x150Cu,0x14F4u})shapeReference(value<uint32_t>(actorType+offset));}
   if(kind!=1){for(uint32_t offset:{0xB0u,0xB8u,0xC0u})voxelReference(actorType+offset);
    const int variant=value<int>(p+0x124,-1);if(variant>=0&&variant<18&&value<int>(actorType+0x808)>0){voxelReference(actorType+0xC8+uint32_t(variant)*8);voxelReference(actorType+0x158+uint32_t(variant)*8);}}
  }
  if((demand_&Visual)&&displayGraphSource(frame_.key)){
   if(kind==1&&actorType>=0x10000)auxiliary(value<uint32_t>(actorType+0xE3C),42*36);
   if(kind!=1&&actorType>=0x10000){
    for(uint32_t offset:{0xB4u,0xBCu})auxiliary(value<uint32_t>(actorType+offset),12);
    if(kind==2)auxiliary(value<uint32_t>(p+0x674),0x30);
   }
  }
  // Watch classifies loaded units' weapon warheads without building the
  // full combat graph or adding work to Runtime command capture.
  if((frame_.controlSource||displayGraphSource(frame_.key))&&(demand_&Passengers)&&!(demand_&Combat)&&kind!=3&&
     actorType>=0x10000&&value<uint32_t>(p+0x11C)>=0x10000)weaponDependencies(actorType);
  // A visual publication must include the native disguise as well as the
  // real type. Main-view replacement needs BOTH bounds from the same epoch.
  if((demand_&Visual)&&(kind==1||kind==2)&&value<uint8_t>(p+0x1D8)){
   const uint32_t disguise=value<uint32_t>(p+0x518),table=value<uint32_t>(disguise);
   if(table==0x7F6218||table==0x7EB610||table==0x7E2868||table==0x7E4570)type(disguise);
   else auxiliary(disguise,0x400); // TerrainType; do not read a TechnoType-sized object.
   house(value<uint32_t>(p+0x51C));
  }
  if(kind==3&&(demand_&Visual)){
   for(unsigned i=0;i<21;++i)animation(value<uint32_t>(p+0x55C+i*4));
   for(unsigned i=0;i<8;++i)animation(value<uint32_t>(p+0x5C8+i*4));
  }
  // Original passenger links and object references, including targets not in
  // the main Techno inventory. Cycles/address duplicates enter the queue once.
  if(demand_&(Passengers|Visual))for(uint32_t at:{0x30u,0x118u,0x11Cu})enqueue(value<uint32_t>(p+at));
  if(demand_&(Combat|Ore))for(uint32_t at:{0x218u,0x2ACu,0x2B4u,0x5A4u})enqueue(value<uint32_t>(p+at));
  const uint32_t radios=value<uint32_t>(p+0xE4);const int radioCount=value<int>(p+0xE8,-1);
  if((demand_&(Passengers|Ore|Combat))&&radios>=0x10000&&radioCount>0&&radioCount<=256){block(radios,size_t(radioCount)*4);for(int i=0;i<radioCount;++i)enqueue(value<uint32_t>(radios+i*4));}
  if(demand_&(Combat|Visual))for(uint32_t offset:{0x274u,0x278u}){
   uint32_t temporal=value<uint32_t>(p+offset);std::array<uint32_t,52>seen;unsigned count=0;
   while(temporal>=0x10000&&count<seen.size()){
    if(std::find(seen.begin(),seen.begin()+count,temporal)!=seen.begin()+count)break;
    seen[count++]=temporal;block(temporal,0x60);temporal=value<uint32_t>(temporal+0x44);
   }
  }
 }
public:
 CaptureGraph(Snapshot&frame,Read live,CaptureScratch&scratch):frame_(frame),live_(live),scratch_(&scratch){scratch_->reset();}
 // Standalone callers may own short-lived scratch. Runtime passes its retained
 // owner explicitly, so this allocation never runs on the production tick.
 CaptureGraph(Snapshot&frame,Read live):frame_(frame),live_(live){
  if(void*p=std::malloc(sizeof(CaptureScratch))){scratch_=::new(p)CaptureScratch;owned_.reset(scratch_);}
 }
 bool vector(uint32_t address,int limit,std::vector<uint32_t>&out,uint32_t*itemsOut=nullptr){
  struct Vector {uint32_t vt,items;int capacity;uint32_t flags;int count,step;}v{};
  out.clear();++frame_.counters.rosterCaptures;
  if(!frame_.capture(live_,address,&v,sizeof v)||v.count<0||v.count>limit||v.capacity<v.count||v.capacity>262144||(v.count&&v.items<0x10000))return false;
  out.resize(size_t(v.count));
  if(v.count&&!frame_.capture(live_,v.items,out.data(),out.size()*4))return false;
  if(itemsOut)*itemsOut=v.items; // Publish only after complete, immutable roster.
  return true;
 }
 bool captureCatalogue(){
  if(!working())return false;
  demand_=TypeCatalogue;
  block(0xA8B230,12);block(0xA8ED84,4);
  for(uint32_t table:external::catalogue::TypeTables)if(!catalogueTypes(table,scratch_->docks))return false;
  return working();
 }
 bool capture(uint32_t demand,const std::vector<uint32_t>&requests,
              const RequestedSpan*exact=nullptr,size_t exactCount=0,const AreaCellPlan&area={}){
  if(!working())return false;
  demand_=demand|Base;const bool visuals=(demand_&Visual)!=0;
  // Only a confirmed miss records exact bytes. A full-page read may fail on a
  // transient allocation boundary even when a specific field is readable.
  // Try bounded exact ranges BEFORE normal graph discovery and broad
  // page demands, so neither can mark their bytes failed first.
  // This remains the same single unsealed acquisition: no live fallback in
  // an already sealed consumer or a second capture of the game frame.
  size_t exactBytes=0,exactReads=0;
  constexpr size_t ExactBudget=RecoveryConfirmBytes,ExactMaxReads=RecoveryConfirmSpans;
  // Rotate the ring start across frames so persistent misses do not starve
  // other active fields under a strict maximum number of live calls.
  for(size_t step=0;exact&&step<exactCount&&exactReads<ExactMaxReads;++step){
   const auto&span=exact[(step+(frame_.key.serial%exactCount))%exactCount];
   if(!span.bytes||span.bytes>256||!range(span.address,span.bytes)||
      uint32_t(frame_.key.tick-span.tick)>1000||exactBytes+span.bytes>ExactBudget)continue;
   exactBytes+=span.bytes;++exactReads;
   frame_.prefetch(live_,span.address,span.bytes);
   if(!working())return false;
  }
  // Only a non-command Host display consumer, AND an explicit producer
  // admission check, may request this boundary-only read set. The external
  // VisualCache performs its own full Graph discovery on the Host thread.
  // Do not capture unit/Type/Weapon/House object graphs here: no command
  // admission can use a boundary-only sample as its full actor census.
  if(demand_==uint32_t(Base|HostDisplayOnly)){
   for(uint32_t p:{0xA80208u,0xA83CE0u,0xA8B230u,0xA8BC60u,0xA8E348u,
                   0xA8ED84u,0x8871E0u,0x887324u,0x8A00A4u,0x8B4108u,
                   0xAC1198u,0xB0CD48u})block(p,128);
   block(0x87F7E8,0x1500);
   block(frame_.key.scenario,0x1300);
   // A game-thread read-only scene has no native commands. The Host already
   // owns lazy display page subscriptions: don't pull these page ranges
   // back onto the game's producer solely to paint an overlay.
   return working();
  }
  // Global fields share pages. The local UI roster is included only for display consumers.
  for(uint32_t p:{0xA80208u,0xA83CE0u,0xA8B230u,0xA8BC60u,0xA8E348u,0xA8ED84u,0x8871E0u,0x887324u,0x8A00A4u,0x8B4108u,0xAC1198u,0xB0CD48u})block(p,128);
  block(0x87F7E8,0x1500);block(frame_.key.scenario,0x1300);house(frame_.key.house);
  // Resource consumers share the native sidebar's four cameo strips with
  // Runtime instead of faulting these pages into an independent Host scan.
  if(resourceArt()){
   // Mutable binding roots are captured in the current graph. Only the
   // referenced static byte extents enter the independently published bank.
   if(sceneArt()){const bool wave=value<uint8_t>(0xB725CC)!=0;for(const auto&t:artwork::StaticTables)if(!t.wave||wave)artworkRoot(artwork::Raw,t.address,t.bytes);}
   block(0xABEFD8,16);block(0x887048,4);block(0x887180,0x34);
   block(0x89C4D0,4);block(0xB1CF6C,16);
   artworkRoot(artwork::ArchiveNode,value<uint32_t>(0xABEFE0));
   artworkRoot(artwork::IniRoot,0x887180);
   const auto rulesIni=value<uint32_t>(0x887048);block(rulesIni,0x34);artworkRoot(artwork::IniRoot,rulesIni);
   const auto font=value<uint32_t>(0x89C4D0);block(font,0x24);
   if(range(font,0x24)){
    const auto descriptor=value<uint32_t>(font+4);uint32_t fields[9]{};
    block(descriptor,sizeof fields);
    // Rediscover current payload identity even when the font object address
    // is stable. Mutable object/descriptor bytes stay in this snapshot only.
    if(range(descriptor,sizeof fields)&&frame_.capture(live_,descriptor,fields,sizeof fields))
     artwork::fontPayloads(fields,[&](artwork::Root r){artworkRoot(r.kind,r.address,r.second);});
   }
   artworkRoot(artwork::Strings,0xB1CF6C);
   block(0x887640,4);const auto mouse=value<uint32_t>(0x887640);if(range(mouse,0x44)){
    block(mouse,0x44);block(value<uint32_t>(mouse),20);
    const auto shape=value<uint32_t>(mouse+4);shapeReference(shape);
    const auto resolved=value<uint16_t>(shape)==0xffff?value<uint32_t>(shape+12):shape;
    const auto cursorFrame=value<int>(mouse+8,-1);
    if(range(resolved,8)&&cursorFrame>=0&&cursorFrame<8192){
     block(resolved,8);block(resolved+8+uint32_t(cursorFrame)*24,24);
    }
   }
  }
  if(demand_&Resources){
   // Converter pointer and palette row must be captured deliberately, not
   // incidentally by a nearby global or an actor already in the roster.
   block(0x87F6B0,4);
   if(resourceArt()){
    const auto converter=value<uint32_t>(0x87F6B0);
    if(range(converter,0x178)){
     block(converter+4,4);block(converter+0x174,4);
     if(value<int>(converter+4)==2)block(value<uint32_t>(converter+0x174),512);
    }
   }
   block(0x87F7E8+0x1500,0x53A0-0x1500);
   // Local building and defense factories own their current products even
   // when those products are in limbo and absent from the Techno vector.
   for(uint32_t offset:{0x53BCu,0x53CCu}){
    const uint32_t factory=value<uint32_t>(frame_.key.house+offset);
    if(!range(factory,0x70))continue;
    block(factory,0x70);
    if(value<uint32_t>(factory+0x6C)!=frame_.key.house)continue;
    const uint32_t product=value<uint32_t>(factory+0x58);
    if(range(product,0x524)){
     block(product,0x524);
     type(value<uint32_t>(product+0x520));
    }
   }
   // Record same-sample unit production evidence, including products that
   // have yet to enter the Techno roster. Queued entries are type pointers.
   for(uint32_t offset:{0x53B0u,0x53B4u,0x53B8u,0x53ACu}){
    const uint32_t factory=value<uint32_t>(frame_.key.house+offset);
    if(!range(factory,0x70))continue;
    block(factory,0x70);
    if(value<uint32_t>(factory+0x6C)!=frame_.key.house)continue;
    const int count=value<int>(factory+0x50);
    if(count>0&&count<=128)block(value<uint32_t>(factory+0x44),size_t(count)*4);
    block(value<uint32_t>(factory+0x58),0x6C8);
   }
  }
  auxiliary(value<uint32_t>(0x887324),0xD0);auxiliary(value<uint32_t>(0x8871E0),0x1000);
  if(!working())return false;auto&list=scratch_->list;
  for(uint32_t table:{0xA8EC78u,0xA8EB40u,0x8B4108u}){
   if(table==0x8B4108&&!(demand_&Ore))continue;
   uint32_t capturedItems=0;
   if(!vector(table,16384,list,table==0xA8EC78u?&capturedItems:nullptr))return false;
   if(table==0xA8EC78u){
    // Retain the exact first-stage inventory for the later game-thread
    // identity index. std::vector::swap moves ownership in O(1): no second
    // 16K-pointer copy, no extra game read, no stale bytes after reset().
    scratch_->technoRoster.swap(list);
    scratch_->technoKey=frame_.key;
    scratch_->technoItems=capturedItems;
    scratch_->technoCount=int(scratch_->technoRoster.size());
    for(uint32_t p:scratch_->technoRoster)enqueue(p);
   }else for(uint32_t p:list)enqueue(p);
  }
  if(displayGraphSource(frame_.key)&&(demand_&(HostVisualBase|Visual))){
   // Host projection uses the frozen local selection, never the live header
   // or item list. The selected pointers can include actors outside Techno.
   if(!vector(0xA8ECB8,4096,list))return false;
   for(uint32_t p:list)enqueue(p);
   block(0x886FA0,16);
  }
  if(displayGraphSource(frame_.key)&&(demand_&HostVisualBase)){
   // The tactical HUD uses only cameo counts/position, not their full
   // resource data. The aircraft census also needs its own item array.
   for(uint32_t tab=0;tab<4;++tab)block(0x87F7E8+0x1544+tab*3988+84,4);
   block(0x87F7E8+0x1544+44,4);
   block(0xB0CE30,8);
   if(vector(0xA8E390,8192,list))for(uint32_t p:list)enqueue(p);
  }
  if(displayGraphSource(frame_.key)&&(demand_&HostVisualCatalogue)){
   for(uint32_t table:CatalogueTables)catalogueTypes(table,scratch_->docks);
   if(vector(frame_.key.house+0x254,256,list))for(uint32_t p:list){
    if(!range(p,0x80))continue;
    block(p,0x80);const uint32_t t=value<uint32_t>(p+0x28);
    if(range(t,0xE6)){block(t,0xE6);auxiliary(value<uint32_t>(t+0x60),80);}
   }
  }
  // Passenger consumers also need the infantry roster, including inactive
  // loaded infantry. A missing roster leaves passenger admission unknown.
  if((demand_&Passengers)&&vector(0xA83DE8,16384,list))
   for(uint32_t p:list)enqueue(p);
  if(!vector(0xA80228,32,list))return false;for(uint32_t p:list)house(p);
  if(demand_&MonitorStats)monitorStats(list);
  else if((demand_&TypeCatalogue)||((demand_&Resources)&&resourceArt()&&!(demand_&HostVisualCatalogue)))
   for(uint32_t table:CatalogueTables)catalogueTypes(table,scratch_->docks);
  if(demand_&(Bullets|Visual)){
   if(!vector(0xA8ED40,16384,list))return false;
   for(uint32_t p:list){if(!working())return false;block(p,0x200);const auto t=value<uint32_t>(p+0xAC);auxiliary(t,0x400);shapeType(t);if(sceneArt()&&range(t,0x400)&&value<uint8_t>(t+0x236))voxelReference(t+0xB0);enqueue(value<uint32_t>(p+0xB0));enqueue(value<uint32_t>(p+0x10C));}
  }
  // The map pointer inventory is shared; mutable Cell pages are selected by
  // actual consumer demand, not an unconditional per-frame whole-map sweep.
  if((demand_&(Visual|Ore))&&frame_.key.cellCount&&frame_.key.cellCount<=512u*512u){
   block(frame_.key.cells,size_t(frame_.key.cellCount)*4);
   if(visuals&&displayGraphSource(frame_.key)&&!displayTerrain())return false;
  }
  if((demand_&HostVisualCrates)&&(frame_.controlSource||displayGraphSource(frame_.key))){
   const auto read=[&](uint32_t address,void*out,size_t bytes){return frame_.capture(live_,address,out,bytes);};
   external::crates::visit(read,value<int>(0xA8ED84,frame_.key.frame),[](int,int,int,int){});
  }
  if(demand_&Ore){
   for(uint32_t table:{0xA83CE0u,0xA83D80u,0xB0F4E8u}){
    if(!vector(table,4096,list))continue;
    for(uint32_t p:list){if(!working())return false;if(table==0xA83CE0)type(p);else block(p,0x400);
     if(table==0xB0F4E8)auxiliary(value<uint32_t>(p+0xE0),0x400);}
   }block(0x89EA40,12*9*sizeof(float));
  }
  if(visuals){
   // Scene consumers read these globals and native rendering lookup tables
   // from the sealed observation, including when no effect is currently drawn.
   // Do not leave them implicit in unrelated actor/vector page coverage.
   if(displayGraphSource(frame_.key)||frame_.controlSource){
    struct Span {uint32_t address;size_t bytes;};
    static constexpr Span sceneGlobals[]={
     {0xA9FA98,0x1C}, // sceneextras::Chrono, includes phase at A9FAB0
     {0xB73550,4},    // frozen-building observation
     {0x89C41C,0x60}, // beacon/radar frame counts and SHP references
     {0x8A0DD0,24},   // native packed colour format
     {0xA8EB78,4},    // effect detail
     {0x7EAEFC,32*4}, // infantry facing-to-sequence direction table
     {0x8192B8,21*4},{0x819310,21*4}, // building foundation dimensions
     {0x822CF8,4},{0x7E1B78,6*112}, // theatre index and descriptors
     {0x89DDC8,4},{0x87F6C8,4}, // repair effect shape and converter
     {0xABBED0,768}, // native terrain palette
     {0xB2FB58,4},{0xB41178,32*256}, // live VPL count and native light table
     {0x89E740,0x88}, // height and ramp constants
     {0x81C900,20*40}, // ramp floor coefficients
     {0xB43188,21*16},{0xB45188,21*48}, // voxel ramp transforms
     {0xAC13BC,4},{0xAA0E28,4},{0xAA10B0,4},
     {0xABDC50,0x148}, // native dummy Cell at map edges
     {0x45455B,5},{0x703A09,5}, // optional cloak policy signatures
     {0xB725CC,1}
    };
    for(const auto&span:sceneGlobals){
     block(span.address,span.bytes);
     if(!frame_.prefetch(live_,span.address,span.bytes))return false;
    }
    if(!displayGraphSource(frame_.key))for(const auto&t:artwork::StaticTables){block(t.address,t.bytes);if(!frame_.prefetch(live_,t.address,t.bytes))return false;}
    // A compatible mod may redirect the optional policy probe. Observe
    // precisely the target signature, not the entire executable image.
    for(uint32_t site:{0x45455Bu,0x703A09u}){
     std::array<uint8_t,5> branch{};
     if(!frame_.capture(live_,site,branch.data(),branch.size())||branch[0]!=0xE9)continue;
     int32_t delta=0;std::memcpy(&delta,branch.data()+1,4);
     const int64_t target=int64_t(site)+5+delta;
     if(target>=0x10000&&target<=0x7FFFFFF0)block(uint32_t(target),12);
    }
    vector(0x8B4138,65536,list); // tunnel type pointer inventory
    block(frame_.key.scenario+0x352C,20);
    const auto rules=value<uint32_t>(0x8871E0);if(rules>=0x10000)block(rules+0x1700,16);
    sceneSchemeVector(0xB054D0);
    for(uint32_t at:{0x87F6BCu,0x87F6C0u,0x87F6C4u,0x87F6C8u})sceneConverter(value<uint32_t>(at));
    if(vector(0xA8E318,4096,list))for(uint32_t p:list){auxiliary(p,0x400);shapeType(p);}
    // A mining harvester's additional OREGATH shape is independent of
    // its TypeClass SHP. Capture its current binding even before harvesting;
    // the shape reference is optional, not a mandatory scene admission gate.
    block(0xB1CF98,4); // nativeeffects::GatherShape
    for(uint32_t at:{0x89E760u,0x89E794u,0x89E790u,0x89DDBCu,0x89DDC8u,0xAC147Cu,0x89C474u,0x89C478u,0xB1CF98u})shapeReference(value<uint32_t>(at));

   }
   for(uint32_t table:{0xA8E988u,0xA8E9A8u,0xA83DC8u,0xA80208u,0x8B4190u,0xABC878u,0xB04A60u,0xA8EC38u,0xAC1678u,0x88A0F0u,0xABCB78u,0x887388u,0x8B3D10u,0xB04DA8u,0x8A0E88u}){
    if(!vector(table,65536,list))continue;
    for(uint32_t p:list){if(!working())return false;block(p,0x400);
     if(table==0xA8E988){const auto t=value<uint32_t>(p+0xC8);auxiliary(t,0x400);shapeType(t);}
     if(table==0xA8E9A8)animation(p);
     if(table==0x887388){const auto t=value<uint32_t>(p+0x104);auxiliary(t,0x400);if(range(t,0x400))artworkRoot(artwork::VoxelRaw,value<uint32_t>(t+0xB0));house(value<uint32_t>(p+0x10C));}
     if(table==0x8B3D10){const int count=value<int>(p+0x6C),capacity=value<int>(p+0x64);const uint32_t items=value<uint32_t>(p+0x60);
      if(count>0&&count<=64&&capacity>=count&&capacity<=4096){block(items,size_t(count)*16);for(int i=0;i<count;++i){const auto t=value<uint32_t>(items+i*16);auxiliary(t,0x400);shapeType(t);}}}
     if(table==0xA83DC8||table==0xA80208){const auto t=value<uint32_t>(p+0xAC);auxiliary(t,0x400);shapeType(t);if(table==0xA83DC8&&range(t,0x318)){
      const auto system=value<uint32_t>(p+0x124);block(system,0x100);const auto colors=value<uint32_t>(t+0x2BC);const int count=value<int>(t+0x2C8);if(count>=2&&count<=4096&&range(colors,size_t(count)*4)){block(colors,size_t(count)*4);for(int i=0;i<count;++i)block(value<uint32_t>(colors+i*4),3);}
     }}
     if(table==0xA8EC38){const int count=value<int>(p+0x148);if(count>=3&&count<=6)block(value<uint32_t>(p+0x14C),size_t(count)*8);}
    }
   }
   for(uint32_t layer=0;layer<5;++layer)if(vector(0x8A0360+layer*24,65536,list))for(uint32_t p:list)enqueue(p);
   block(0x89C3B0,96);for(unsigned i=0;i<24;++i)auxiliary(value<uint32_t>(0x89C3B0+i*4),0x114);
  }
  // The published roster already identifies the next actor ranges. Warm
  // adjacent, unobserved pages in bounded reads instead of one OS call per
  // actor page. A failed speculative span leaves the original partial reads
  // untouched; pointer-followed actors still use the normal discovery path.
  auto&warm=scratch_->warmPages;
  for(uint32_t p:scratch_->queue)if(range(p,0x800))
   for(uint32_t page=p&~4095u;uint64_t(page)<uint64_t(p)+0x800;page+=PageSize)warm.push_back(page);
  sortUniquePageAddresses(warm,scratch_->warmSortScratch);
  frame_.prefetchPages(live_,warm,scratch_->pageScratch.data(),scratch_->pageScratch.size(),false,32);
  for(size_t i=0;i<scratch_->queue.size();++i){if(!working())return false;actor(scratch_->queue[i]);}
  if((demand_&AreaCells)&&area.revision){
   const auto read=[&](uint32_t at,void*out,size_t bytes){return frame_.capture(live_,at,out,bytes);};
   visitAreaOccupants(area,read,[](uint32_t){return true;});
   frame_.areaRevision=area.revision;
  }
  if(!working())return false;
  // Required Host pages keep tighter 16-page fault isolation.
  frame_.prefetchPages(live_,requests,scratch_->pageScratch.data(),scratch_->pageScratch.size(),true,16);
  return working();
 }
};
}
