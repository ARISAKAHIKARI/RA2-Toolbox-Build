#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../../external_reader/source/radar_scene.h"
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace external;
namespace {
constexpr uint32_t Scenario=0x600000,Convert=0x710000,Rows=0x720000,Cells=0x1000000;
struct Memory {
 std::vector<uint8_t> bytes=std::vector<uint8_t>(0x1600000);
 template<class T>void put(uint32_t at,const T&value){std::memcpy(bytes.data()+at,&value,sizeof value);}
 bool read(uint32_t at,void*out,size_t n)const{if(uint64_t(at)+n>bytes.size())return false;std::memcpy(out,bytes.data()+at,n);return true;}
 worldframe::Token seal(uint32_t serial,int frame=1,uint32_t match=1,uint32_t missing=0)const{
  auto out=std::make_shared<worldframe::Snapshot>();worldframe::Key key;
  key.pid=7;key.owner=9;key.match=match;key.serial=serial;key.frame=frame;key.scenario=Scenario;key.cells=0x100000;key.house=0x400000;key.cellCount=512*512;key.session=0;
  out->reset(key);auto live=[&](uint32_t at,void*dest,size_t n){return !(missing>=at&&missing<uint64_t(at)+n)&&read(at,dest,n);};
  out->prefetch(live,0x600000,0x600000);out->prefetch(live,Cells,0x500000);assert(out->seal());return out;
 }
};
struct Reader {
 worldframe::Token source;uint64_t reads=0;bool complete=true,useSealedPages=true;
 void begin(worldframe::Token next){source=std::move(next);reads=0;complete=true;}
 worldframe::Token worldFrameToken()const{return source;}
 bool worldFrameComplete()const{return source&&complete;}
 const worldframe::Page* sealedPage(uint32_t base)const{
  const auto*page=source&&useSealedPages?source->find(base):nullptr;return page&&page->full?page:nullptr;
 }
 bool read(uint32_t at,void*out,size_t n){++reads;const bool ok=source&&source->read(at,out,n);complete&=ok;return ok;}
 bool optional(uint32_t at,void*out,size_t n){++reads;const bool ok=source&&source->read(at,out,n);if(!ok&&(!source||!source->observed(at,n)))complete=false;return ok;}
};
struct Read {
 static constexpr bool SealedWorldReads=true;
 Reader*reader;
 bool operator()(uint32_t at,void*out,size_t n)const{return reader->read(at,out,n);}
 bool optional(uint32_t at,void*out,size_t n)const{return reader->optional(at,out,n);}
};
struct LiveRead {Memory*memory;bool operator()(uint32_t at,void*out,size_t n)const{return memory->read(at,out,n);}};
struct Assets {
 struct ActorArt{};uint64_t epoch=1;unsigned paletteEpoch=0;
 uint64_t revision(){return epoch;}static size_t cost(const ActorArt&){return 1;}
 bool palette(bool,std::array<uint32_t,256>&out){out.fill(0xff2266aa+paletteEpoch);return true;}
 bool tile(uint32_t,unsigned,const std::array<uint32_t,256>&p,voxel::Image&out){out.width=60;out.height=30;out.x=-30;out.y=-15;out.pixels.assign(1800,p[1]);out.indices.assign(1800,1);out.nativeDepth.enabled=true;out.nativeDepth.gradient=nativesurface::Gradient::Flat;return true;}
 bool overlay(uint32_t,uint32_t,int,voxel::Image&,bool=false){return false;}
 bool convertPalette(uint32_t,std::array<uint32_t,256>&){return false;}
 bool spritePalette(uint32_t,const std::string&,bool,uint32_t,std::array<uint32_t,256>&){return false;}
 bool particlePalette(std::array<uint32_t,256>&){return false;}
 bool debrisPalette(uint32_t,std::array<uint32_t,256>&){return false;}
 std::vector<std::string> spriteNames(uint32_t,uint32_t,bool){return {};}
 bool resourceSprite(uint32_t,uint32_t,const std::array<uint32_t,256>&,int,voxel::Image&,bool,bool){return false;}
 bool overlayDepthShape(voxel::Image&,unsigned,bool){return false;}
 int resourceFrames(uint32_t,uint32_t,bool){return 0;}
 bool shroud(bool,int,voxel::Image&out){out.width=60;out.height=30;out.x=-30;out.y=-15;out.pixels.assign(1800,0);out.indices.assign(1800,0xfe);return true;}
 void buildingPose(uint32_t,uint32_t,visual::Pose&){}
 bool captureActor(uint32_t,uint32_t,uint32_t,ActorArt&){return false;}
 bool captureAnimation(uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,ActorArt&){return false;}
 bool renderActor(const ActorArt&,const visual::Pose&,voxel::Image&){return false;}
};
using Renderer=radar::SceneRenderer<Assets>;
uint64_t hash(const radar::Scene&scene){uint64_t out=1469598103934665603ull;for(auto p:scene.pixels)out=(out^p)*1099511628211ull;return out;}
}
int main(int argc,char**argv){
 std::setvbuf(stdout,nullptr,_IONBF,0);
 const bool baseline=argc>1&&std::strcmp(argv[1],"--baseline")==0;
 Memory memory;memory.put(0xA8B230,Scenario);memory.put(Scenario+0x352C,100);memory.put(Scenario+0x3534,std::array<int,3>{{100,100,100}});
 memory.put(Convert,uint32_t(0x7E5358));memory.put(Convert+4,2);memory.put(Convert+0x16C,5);memory.put(Convert+0x170,Rows);memory.put(Convert+0x198,std::array<int,3>{{1000,1000,1000}});
 for(unsigned row=0;row<5;++row)memory.put(Rows+row*512+2,uint16_t(0xffff));
 memory.put(Rows+512+2,uint16_t(0x001f));memory.put(0xA8ED84,1);
 auto terrain=std::make_shared<radar::Terrain>();auto&g=terrain->geo;g.width=g.height=100;g.offsetX=g.offsetY=100;g.rw=g.rh=g.rawWidth=g.rawHeight=200;g.factor=1;g.cells=0x100000;g.house=0x400000;g.count=512*512;g.bounds={100,100,0,0,100,100};assert(g.valid());
 terrain->reveal=true;terrain->colors.resize(512*512);terrain->baseColors.resize(512*512);terrain->art.resize(512*512);
 unsigned count=0;std::vector<size_t>indices;
 for(int y=1;y<512&&count<10000;++y)for(int x=1;x<512&&count<10000;++x){mapbounds::TileOrigin at;if(!g.tileOrigin(x,y,0,at))continue;
  const size_t i=y*512+x;auto&c=terrain->art[i];c.cell=Cells+count*0x200;c.type=0x250000;terrain->colors[i]=terrain->baseColors[i]=0x193347;
  memory.put(c.cell+0x104,uint32_t(65536));memory.put(c.cell+0x34,Convert);memory.put(c.cell+0x10A,std::array<int16_t,3>{{1000,1000,1000}});indices.push_back(i);++count;
 }
 assert(count==10000);radar::Frame frame;frame.terrain=terrain;frame.frame=1;frame.tick=1;frame.markerScanValid=true;frame.sourceFrame=memory.seal(1);
 Reader reader;Read read{&reader};Assets assets;Renderer renderer;renderer.outputSized(true);xbrzadapter::gpuPresentation(false);
 // Exact same sealed Cell bytes need only one intensity read. Live callbacks
 // and incomplete observations must still perform the ordinary validation.
 lighting::State fallback;
 reader.begin(frame.sourceFrame);auto normal=lighting::cell(read,Cells,fallback,lighting::Layer::Terrain,false);assert(reader.reads==4&&reader.worldFrameComplete());
 reader.begin(frame.sourceFrame);auto fast=lighting::cell(read,Cells,fallback,lighting::Layer::Terrain,false,nullptr,true);assert(reader.reads==2&&fast==normal&&reader.worldFrameComplete());
 lighting::CellLightFields observed;
 assert(lighting::sealedCell(read,Cells,observed,0)&&observed.valid()&&observed.converter==Convert&&observed.intensity[1]==normal.intensity&&reader.reads==2);
 // The gap between the scale and intensity fields may not be observed.
 // A partial page must use the original narrow reads without poisoning
 // completeness or requesting padding that is unrelated to terrain light.
 auto partial=std::make_shared<worldframe::Snapshot>();partial->reset(frame.sourceFrame->key);
 auto fields=[&](uint32_t at,void*out,size_t n){return n<worldframe::PageSize&&memory.read(at,out,n);};
 assert(partial->prefetch(fields,Cells+0x104,4));assert(partial->prefetch(fields,Cells+0x34,4));assert(partial->prefetch(fields,Cells+0x10A,6));assert(partial->seal());
 assert(!partial->observed(Cells+0x108,2));reader.begin(partial);
 auto narrow=lighting::cell(read,Cells,fallback,lighting::Layer::Terrain,false,nullptr,true);
 assert(reader.reads==3&&narrow==normal&&reader.worldFrameComplete());
 // A full-page field span that straddles a page boundary remains narrow.
 const uint32_t crossing=Cells+0xEF4;memory.put(crossing+0x104,uint32_t(65536));memory.put(crossing+0x34,Convert);
 memory.put(crossing+0x10A,std::array<int16_t,3>{{1000,1000,1000}});
 reader.begin(memory.seal(25));auto across=lighting::cell(read,crossing,fallback,lighting::Layer::Terrain,false,nullptr,true);
 assert(reader.reads==3&&across==normal&&reader.worldFrameComplete());
 reader.begin(frame.sourceFrame);reader.complete=false;auto incomplete=lighting::cell(read,Cells,fallback,lighting::Layer::Terrain,false,nullptr,true);assert(reader.reads==4&&incomplete==normal&&!reader.worldFrameComplete());
 unsigned intensityReads=0;auto racing=[&](uint32_t at,void*out,size_t n){if(!memory.read(at,out,n))return false;if(at==Cells+0x10A&&n==6&&++intensityReads==2){int16_t changed[3]={1000,600,1000};std::memcpy(out,changed,sizeof changed);}return true;};
 assert(lighting::cell(racing,Cells,fallback,lighting::Layer::Terrain,false,nullptr,true)==fallback&&intensityReads==2);
 std::puts("PASS sealed full-page cell reads 4 -> 2; partial/cross-page fields stay narrow; incomplete and live changing reads retain recheck");
 auto draw=[&](radar::SceneRegion region=radar::SceneRegion{},bool highPrecision=false){reader.begin(frame.sourceFrame);++frame.tick;return renderer.render(frame,600,300,read,assets,region,1,false,true,highPrecision,true);};
 auto settle=[&](radar::SceneRegion region=radar::SceneRegion{},bool highPrecision=false){std::shared_ptr<const radar::Scene>out;for(int n=0;n<24;++n){out=draw(region,highPrecision);if(out&&renderer.materialsReady()){out=draw(region,highPrecision);assert(out);return out;}}assert(false);return out;};
 auto initial=settle();assert(reader.worldFrameComplete());const auto initialPixels=initial->pixels;
 uint64_t lightCells=0,geometry=0,readCalls=0;double terrainMs=0;
 for(int n=0;n<8;++n){auto image=draw();assert(image&&image->pixels==initialPixels&&reader.worldFrameComplete());lightCells+=renderer.stageStats().terrainLightCells;geometry+=renderer.stageStats().terrainGeometryChecks;readCalls+=reader.reads;terrainMs+=renderer.stageStats().terrainMs;}
 std::printf("sealed_whole_map: cells=10000 repeats=8 light_cells_per_draw=%llu geometry_per_draw=%llu read_calls_per_draw=%llu terrain_mean_ms=%.6f hash=%016llx\n",(unsigned long long)(lightCells/8),(unsigned long long)(geometry/8),(unsigned long long)(readCalls/8),terrainMs/8,(unsigned long long)hash(*initial));
 // The Host transport can borrow complete immutable Cell pages from a
 // common static base across distinct display observations. Verify the
 // actual SceneRenderer shortcut, not just a page-address cache.
 {
  auto base=memory.seal(100);auto sharedFrame=frame;Reader sharedReader;Read sharedRead{&sharedReader};Assets sharedAssets;Renderer sharedRenderer;sharedRenderer.outputSized(true);
  auto display=[&](uint32_t serial,const std::vector<worldframe::Page>&patch={}){
   worldframe::SharedPageMask membership{};size_t count=base->pages.size();auto key=base->key;key.serial=serial;key.frame=int(serial);
   key.demand=worldframe::DisplayGraphKeyBit|worldframe::ObservationOnlyKeyBit|worldframe::SceneKeyBit|worldframe::Visual;
   for(size_t n=0;n<count;++n){const auto address=base->pages[n].address;
    if(std::none_of(patch.begin(),patch.end(),[&](const auto&p){return p.address==address;}))membership[n/64]|=uint64_t(1)<<(n%64);
   }
   auto out=std::make_shared<worldframe::Snapshot>();
   assert(out->importDisplay(key,{},patch.data(),patch.size(),base,membership,count));return worldframe::Token(out);
  };
  auto sharedDraw=[&]{sharedReader.begin(sharedFrame.sourceFrame);++sharedFrame.tick;return sharedRenderer.render(sharedFrame,600,300,sharedRead,sharedAssets,{},1,false,true,false,true);};
  auto sharedSettle=[&]{std::shared_ptr<const radar::Scene>out;for(int i=0;i<24;++i){out=sharedDraw();if(out&&sharedRenderer.materialsReady()){auto again=sharedDraw();assert(again);return again;}}assert(false);return out;};
  sharedFrame.sourceFrame=display(101);auto first=sharedSettle();auto prior=sharedFrame.sourceFrame;
  sharedFrame.sourceFrame=display(102);sharedFrame.terrain=std::make_shared<radar::Terrain>(*terrain);auto same=sharedDraw();assert(same&&same->pixels==first->pixels&&sharedReader.worldFrameComplete());
  auto proof=sharedRenderer.stageStats();
  assert(proof.terrainPageReuses>0&&proof.terrainPageChecks==proof.terrainPageReuses&&proof.terrainSealedCells==0);
  std::printf("PASS shared immutable terrain: 10000 cells -> %zu page identity checks; no repeated per-cell lighting computation\n",proof.terrainPageChecks);
  // New snapshot owns a new Terrain and one replaced Cell page, but its
  // lighting input is unchanged. Only eight Cells on that page need work.
  auto irrelevant=*base->find(Cells);irrelevant.bytes[0]^=1;
  prior=sharedFrame.sourceFrame;sharedFrame.sourceFrame=display(103,{irrelevant});
  sharedFrame.terrain=std::make_shared<radar::Terrain>(*terrain);
  auto partiallyShared=sharedDraw();assert(partiallyShared&&partiallyShared->pixels==first->pixels&&sharedReader.worldFrameComplete());
  const auto partialStats=sharedRenderer.stageStats();
  assert(partialStats.terrainCellSkips==9992&&partialStats.terrainSealedCells==8&&partialStats.terrainPageReuses+1==partialStats.terrainPageChecks);
  std::printf("PASS new Terrain owner with one changed page: 10000 cells -> %zu rechecked, %zu skipped, exact pixels\n",partialStats.terrainSealedCells,partialStats.terrainCellSkips);
  // Palette/converter data is OUTSIDE those identical Cell pages. Change
  // only the converter's row bytes; the reuse must fail despite unchanged
  // cells, and the complete rebuilt frame must reflect new native colors.
  auto row=*base->find(Rows);uint16_t greenWord=0x07e0;
  for(unsigned n:{0u,2u})std::memcpy(row.bytes.data()+n*512+2,&greenWord,2);
  prior=sharedFrame.sourceFrame;sharedFrame.sourceFrame=display(104,{row});sharedDraw();
  assert(sharedRenderer.stageStats().terrainPageReuses==0&&sharedRenderer.stageStats().terrainLightCells>0);
  auto greenFrame=sharedSettle();assert(greenFrame->pixels!=first->pixels);
  // Changed Cell page owner must also fall back, not compare raw addresses
  // or accept an older snapshot's bytes.
  auto cell=*base->find(Cells);int16_t dark[3]={1000,600,1000};
  std::memcpy(cell.bytes.data()+0x10A,dark,sizeof dark);
  prior=sharedFrame.sourceFrame;sharedFrame.sourceFrame=display(105,{row,cell});sharedDraw();
  assert(sharedRenderer.stageStats().terrainPageReuses>0&&sharedRenderer.stageStats().terrainLightCells>0);
  auto relit=sharedSettle();assert(relit->pixels!=greenFrame->pixels&&first->pixels==initialPixels);
  std::puts("PASS changed converter row and replaced Cell page invalidate shared terrain proof; prior published frame unchanged");
 }
 // Same engine frame and converter/data addresses, but a new sealed source.
 memory.put(Rows+2,uint16_t(0x07e0));memory.put(Rows+2*512+2,uint16_t(0x07e0));frame.sourceFrame=memory.seal(2);reader.begin(frame.sourceFrame);
 lighting::State palette;lighting::converterMetadata(read,Convert,palette);assert(palette.table);
 std::printf("same_frame_new_serial_palette: expected=07e0 actual=%04x complete=%d\n",unsigned((*palette.table)[1]),reader.worldFrameComplete());
 if(baseline)return 0;
 assert(lightCells==0&&geometry==0&&(*palette.table)[1]==0x07e0);
 auto changed=settle();assert(changed->pixels!=initialPixels&&reader.worldFrameComplete());
 // Identical bytes in a fresh publication still require light verification,
 // but must not allocate or copy an unused full-map array of Paint objects.
 frame.sourceFrame=memory.seal(20);reader.useSealedPages=false;auto narrowScene=draw();const auto narrowCalls=reader.reads;
 assert(narrowScene&&narrowScene->pixels==changed->pixels&&narrowCalls>=20000&&reader.worldFrameComplete());
 reader.useSealedPages=true;
 frame.sourceFrame=memory.seal(21);auto unchanged=draw();
 assert(unchanged&&unchanged->pixels==changed->pixels&&reader.worldFrameComplete());
 assert(renderer.stageStats().terrainLightCells==0&&renderer.stageStats().terrainPreparedSlots==0&&renderer.stageStats().terrainProbeCopies==0);
 assert(renderer.stageStats().terrainSealedCells==10000&&renderer.stageStats().terrainLightReuses==10000&&reader.reads<64);
 std::printf("PASS new unchanged publication: exact pixels, 10000 reused cell lights, checked reader calls %llu -> %llu, zero probe scratch\n",(unsigned long long)narrowCalls,(unsigned long long)reader.reads);
 // A changed cell must still trigger a real rebuild, not the stable shortcut.
 memory.put(Cells+0x10A,std::array<int16_t,3>{{1000,600,1000}});
 frame.sourceFrame=memory.seal(22);draw();assert(renderer.stageStats().terrainPreparedSlots>0&&renderer.stageStats().terrainLightCells==1);
 auto relit=settle();assert(relit->pixels!=changed->pixels);memory.put(Cells+0x10A,std::array<int16_t,3>{{1000,1000,1000}});
 frame.sourceFrame=memory.seal(23);settle();
 // If a new publication changes a cell already painted in a previous chunk,
 // the last chunk must not publish a whole-map scene with stale lighting.
 Renderer interrupted;interrupted.outputSized(true);
 auto interruptedDraw=[&]{reader.begin(frame.sourceFrame);++frame.tick;return interrupted.render(frame,600,300,read,assets,{},1,false,true,false,true);};
 assert(!interruptedDraw());
 memory.put(Cells+0x10A,std::array<int16_t,3>{{1000,600,1000}});frame.sourceFrame=memory.seal(24);
 assert(!interruptedDraw()&&!interruptedDraw()&&reader.worldFrameComplete());
 std::shared_ptr<const radar::Scene> recovered;
 for(int n=0;n<12&&!recovered;++n)recovered=interruptedDraw();
 assert(recovered&&recovered->pixels==relit->pixels);
 memory.put(Cells+0x10A,std::array<int16_t,3>{{1000,1000,1000}});
 // A cached table must never supply missing bytes to another publication.
 frame.sourceFrame=memory.seal(3,1,1,Rows);reader.begin(frame.sourceFrame);palette={};lighting::converterMetadata(read,Convert,palette);assert(!palette.table&&!reader.worldFrameComplete());
 for(int n=0;n<2;++n){draw();assert(renderer.stageStats().terrainSealedCells>0&&!reader.worldFrameComplete());}
 frame.sourceFrame=memory.seal(4);changed=settle();assert(reader.worldFrameComplete());draw();assert(renderer.stageStats().terrainLightCells==0);
 // Token/world identity, terrain source, resource/palette, precision and crop
 // changes cannot inherit the prior verification, even at the same frame.
 auto requireWork=[&]{auto out=draw();assert(renderer.stageStats().terrainSealedCells>0);settle();assert(reader.worldFrameComplete());return out;};
 frame.sourceFrame=memory.seal(1,1,2);requireWork();
 auto altered=std::make_shared<radar::Terrain>(*terrain);altered->art[indices[100]].level=2;frame.terrain=altered;requireWork();
 ++assets.epoch;requireWork();++assets.paletteEpoch;requireWork();
 draw({},true);assert(renderer.stageStats().terrainLightCells>0);settle({},true);
 renderer.prepareWorld(true);renderer.outputSized(true);radar::SceneRegion crop{1800,800,600,300,true};settle(crop,true);
 // Local presentation may publish a verified crop while the normal 4096-cell
 // offscreen probe is still finishing. Only measure the completed bank.
 for(int n=0;n<4;++n)draw(crop,true);
 uint64_t cropLights=0,cropGeometry=0;for(int n=0;n<8;++n){auto ready=draw(crop,true);assert(ready&&renderer.preparedWorld()&&reader.worldFrameComplete());cropLights+=renderer.stageStats().terrainLightCells;cropGeometry+=renderer.stageStats().terrainGeometryChecks;}
 assert(cropLights==0&&cropGeometry==0);
 const auto stableCrop=draw(crop,true);assert(stableCrop);
 frame.sourceFrame=memory.seal(2,1,2);
 const auto nextCrop=draw(crop,true);
 assert(nextCrop&&nextCrop->pixels==stableCrop->pixels&&reader.worldFrameComplete());
 assert(renderer.stageStats().terrainGeometryChecks==0&&renderer.stageStats().terrainSealedCells>0);
 crop.x+=128;draw(crop,true);assert(renderer.stageStats().terrainGeometryChecks>0);
 std::printf("sealed_prepared_world: cells=10000 repeats=8 light_cells_per_draw=%llu geometry_per_draw=%llu\n",(unsigned long long)(cropLights/8),(unsigned long long)(cropGeometry/8));
 // A Frame token alone is not proof that an arbitrary callback is frozen.
 Renderer liveRenderer;Assets liveAssets;liveRenderer.outputSized(true);LiveRead live{&memory};frame.terrain=terrain;
 auto liveDraw=[&]{return liveRenderer.render(frame,600,300,live,liveAssets,{},1,false,true,false,true);};
 std::shared_ptr<const radar::Scene>liveImage;for(int n=0;n<24;++n){liveImage=liveDraw();if(liveImage&&liveRenderer.materialsReady())break;}assert(liveImage);liveDraw();assert(liveRenderer.stageStats().terrainLightCells==10000);
 memory.put(Cells+0x10A,std::array<int16_t,3>{{1000,600,1000}});liveDraw();assert(liveRenderer.stageStats().terrainLightCells>0);
 std::puts("PASS exact sealed terrain reuse; same-frame new-serial palette; missing bytes remain incomplete; match/terrain/resource/palette/precision/crop invalidation; prepared-world crop reuse; live callback revalidation");
}
