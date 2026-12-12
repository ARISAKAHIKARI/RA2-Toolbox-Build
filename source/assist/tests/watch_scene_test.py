"""Execute the shared tracking-camera compositor with synthetic memory/assets.
Uses the production SceneRenderer/source bank; tests GPU setting propagation,
not a Windows display or a physical GPU driver.
"""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[2]
prefix=(root/'assist/tests/watch_host.cpp').read_text().split('int main(){',1)[0]
prefix=prefix.replace('struct Backend {','''#include "../../external_reader/source/render_profile.h"
struct Backend {
 bool requestedGPU=false,voxelLight=true,spriteLight=true;int detail=0,precision=0,resolutions=0;
 struct Files {bool load(const char*,std::vector<uint8_t>&){return false;}}files;
 void presentationGPU(bool value){requestedGPU=value;}bool presentationGPU()const{return false;}
 void presentationDetail(int value){detail=value;}void presentationColorPrecision(bool value){precision=value;}
 void presentationPalette(external::pixelupgrade::PaletteRange){}void presentationResolution(int,int,int,int){++resolutions;}
 void presentationLighting(bool v,bool s){voxelLight=v;spriteLight=s;}
 using Palette=std::array<uint32_t,256>;
 bool convertPalette(uint32_t,Palette&){return false;}
 bool spritePalette(uint32_t,const std::string&,bool,uint32_t,Palette&){return false;}
 bool particlePalette(Palette&){return false;}
 bool debrisPalette(uint32_t,Palette&){return false;}
 std::vector<std::string> spriteNames(uint32_t,uint32_t,bool){return {};}
 int resourceFrames(uint32_t,uint32_t,bool){return 0;}
 bool resourceSprite(uint32_t,uint32_t,const Palette&,int,external::voxel::Image&,bool,bool){return false;}
 bool overlayDepthShape(external::voxel::Image&,unsigned,bool){return false;}
''')
prefix=prefix.replace('return gameassets::palette(b,p);','p.fill(0xffffffff);return true;')
prefix+='\n#include "../source/watch_scene.h"\n'
scenario=r'''
int main(){
 auto put=[](uint32_t p,auto value){memcpy(memory.data()+p,&value,sizeof value);};
 put(0xA8E378,uint8_t(1));put(0xA8E9A0,uint8_t(1));put(0xA8ED84,100);put(0xA83D4C,0x180000u);
 constexpr uint32_t cells=0x200000;put(external::radar::Map+0x13C,cells);put(external::radar::Map+0x140,512*512);
 put(external::radar::Map+0xF4,64);put(external::radar::Map+0xF8,128);put(external::radar::Map+0x104,64);put(external::radar::Map+0x108,128);
 put(external::radar::Map+0x1240,256);put(external::radar::Map+0x1244,256);put(external::radar::Map+0x1490,128);put(external::radar::Map+0x1498,128);put(external::radar::Map+0x1488,1.f);put(external::radar::Map+0x14A4,256);put(external::radar::Map+0x14A8,256);
 uint32_t object=0x10000,type=0x800000;put(object,0x7F5C70u);put(object+0x10,2u);put(object+0x6C,100);put(object+0x74,uint8_t(1));put(object+0x90,uint8_t(1));put(object+0x6C4,type);put(object+0x21C,0x180000u);put(object+0x9C,64*256+128);put(object+0xA0,64*256+128);
 constexpr int center=64*512+64;constexpr uint32_t cell=0x400000;
 put(cells+center*4,cell);put(cell+0x24,std::array<int16_t,2>{64,64});put(cell+0x104,65536u);
 auto terrain=std::make_shared<external::radar::Terrain>();terrain->geo={64,128,128,128,256,256,1,cells,0x180000,512*512,{64,128,0,0,64,128},256,256};terrain->reveal=true;terrain->art.resize(512*512);terrain->colors.resize(512*512);terrain->art[center].type=1;terrain->art[center].cell=cell;terrain->colors[center]=0xabcdef;
 external::radar::Frame data;data.terrain=terrain;data.frame=100;data.tick=clockValue;data.markerScanValid=true;data.posesPrepared=true;
 external::radar::Marker marker;marker.object=object;marker.id=2;marker.type=type;marker.owner=0x180000;marker.kind=2;marker.x=marker.y=64*256+128;data.markers.push_back(marker);
 auto source=std::make_shared<const external::radar::Frame>(data);external::radar::sceneBank().publish(pid,1,true,source);
 watchscene::Renderer<decltype(externalReader),Backend> camera(externalReader,backend);camera.process=pid;camera.epoch=1;camera.revealMap=true;camera.autoSuppressed=true;camera.tracks[0].target={object,2};
 camera.outputSizes[0]={640,512};
 external::presentation::Profile profile;profile.gpu=true;profile.detail=1;profile.precision=1;profile.voxelLighting=false;profile.spriteLighting=false;camera.features(profile);
 // No world-object vector exists in memory. Reaching a complete scene proves
 // that the preferred path consumed the bank instead of resampling actors.
 for(int i=0;i<80&&!camera.views[0].scene;++i)assert(camera.update(clockValue));
 assert(camera.sharedSource&&camera.sourceTick==source->tick&&camera.views[0].scene&&camera.views[0].scene->pixels.size()==640*512);
 assert(camera.views[0].frame.focus.pointer==object&&backend.requestedGPU&&!backend.voxelLight&&!backend.spriteLight&&backend.detail==1&&backend.precision==1&&backend.resolutions>0);
 // A manual camera temporarily takes the slot. Once the pin is gone,
 // an engineer in the local Flak Track must NOT produce an automatic viewport.
 camera.tracks[0]={};camera.danger=true;camera.autoSuppressed=false;
 put(0xA8EC7C,0x190000u);put(0xA8EC80,1);put(0xA8EC88,1);put(0x190000,object);
 assert(camera.update(clockValue)&&!camera.views[0].shown&&!camera.timings.prepared);
 constexpr uint32_t engineer=0x17000,engineerType=0x803000;
 put(object+0x114,1);put(object+0x118,engineer);
 put(engineer,0x7EB058u);put(engineer+0x6C,100);put(engineer+0x11C,object);put(engineer+0x6C0,engineerType);
 put(engineerType+0xEC3,uint8_t(1));
 assert(camera.update(clockValue)&&!camera.views[0].shown&&!camera.automatic);
 constexpr uint32_t enemyHouse=0x1A0000;put(enemyHouse+0x30,1);put(object+0x21C,enemyHouse);
 data.markers[0].owner=enemyHouse;source=std::make_shared<const external::radar::Frame>(data);
 external::radar::sceneBank().publish(pid,1,true,source);
 for(int i=0;i<80&&!camera.views[0].scene;++i)assert(camera.update(clockValue));
 assert(camera.views[0].shown&&camera.views[0].frame.focus.pointer==object&&camera.views[0].frame.dangerous&&camera.views[0].scene);
 const auto followed=camera.views[0].scene;
 blockedAddress=engineerType+0xEC3;
 assert(!camera.update(clockValue)&&camera.views[0].scene==followed&&camera.views[0].frame.dangerous);
 blockedAddress=0;
 // The source stamp is never renewed by rendering, even while paused.
 assert(camera.update(clockValue+99)&&camera.sourceTick==source->tick);assert(!camera.update(clockValue+501));
 // A different house/match cannot reuse the cached source or its image.
 put(0xA83D4C,0x198000u);assert(!camera.update(clockValue));put(0xA83D4C,0x180000u);
 // Ownership is positively known to be local even while another enemy
 // cargo record is absent. Retire the old automatic view immediately.
 constexpr uint32_t other=0x1B0000;
 put(other,0x7F5C70u);put(other+0x10,3u);put(other+0x6C,100);put(other+0x74,uint8_t(1));put(other+0x90,uint8_t(1));
 put(other+0x21C,enemyHouse);put(0xA8EC80,2);put(0xA8EC88,2);put(0x190004,other);
 put(object+0x21C,0x180000u);blockedAddress=other+0x114;
 assert(camera.update(clockValue)&&!camera.views[0].shown&&!camera.automatic&&camera.timings.automaticRetired);
 blockedAddress=0;
 put(object+0x114,0);put(object+0x118,0u);
 assert(camera.update(clockValue)&&!camera.views[0].shown&&!camera.timings.prepared);camera.reset();assert(!camera.views[0].scene);
 std::cout<<"PASS shared watch scene, enemy-only carrier acquisition, own/unknown-owner retirement, missing enemy cargo-page retention, removal without scene preparation, source age, world separation and GPU/lighting/detail propagation\n";
}
'''
with tempfile.TemporaryDirectory(dir=root/'assist/tests') as folder:
 cpp=Path(folder)/'watch-scene.cpp';exe=Path(folder)/'watch-scene';cpp.write_text(prefix+scenario)
 subprocess.run(['g++','-std=c++17','-O1','-UNDEBUG','-pthread','-I'+str(root/'assist/tests'),str(cpp),str(root/'third_party/xbrz/xbrz.cpp'),'-ldl','-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
