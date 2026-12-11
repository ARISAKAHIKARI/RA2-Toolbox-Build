#include "../source/combat_scan_cadence.h"
#include <cassert>
#include <cstring>
#include <array>
using namespace assist::targetselection;
int main(){
 constexpr uint32_t base=0x20000;
 std::array<uint8_t,0x510> mem{};
 int32_t raw[3]={100,0,29};std::memcpy(mem.data()+0x180,raw,sizeof raw);
 uint32_t last=100;std::memcpy(mem.data()+0x4FC,&last,4);mem[0x50C]=1;
 auto read=[&](uint32_t p,void* o,size_t n){if(p<base||size_t(p-base)+n>mem.size())return false;std::memcpy(o,mem.data()+p-base,n);return true;};
 auto f=readNativeScanFacts(read,base);
 assert(f.timerKnown&&f.lastScanKnown&&f.lastScan==100&&f.passiveMarkKnown&&f.passiveMark);
 assert(!nativeTimerDue(f,128)&&nativeTimerDue(f,129));
 f.start=-1;assert(!nativeTimerDue(f,1000));f.duration=0;assert(nativeTimerDue(f,1000));
 f.start=-4;f.duration=6;assert(!nativeTimerDue(f,1)&&nativeTimerDue(f,2));
 mem[0x50C]=4;assert(!readNativeScanFacts(read,base).passiveMarkKnown);
 auto missing=readNativeScanFacts([](uint32_t,void*,size_t){return false;},base);
 assert(!missing.timerKnown&&!missing.passiveMarkKnown&&!nativeTimerDue(missing,1000));
 CadenceConfig config;
 assert(delayFor(2,config)==6&&delayFor(5,config)==6&&delayFor(3,config)==9&&delayFor(4,config)==6&&delayFor(6,config)==6);
 CadenceConfig edge;edge.retail.normal=8;edge.retail.area=3;assert(delayFor(2,edge)==2&&delayFor(3,edge)==1);
 ScanIdentity id{1,42,base,5,uint8_t(2),0};
 ScanCadence c;assert(c.due(id,100,Ownership::Idle));
 c.record(id,100,false,config);assert(!c.due(id,100,Ownership::Idle)&&c.due(id,101,Ownership::Idle));
 c.record(id,101,true,config);assert(c.delay>=6&&c.delay<=8);
 assert(!c.due(id,101+c.delay-1,Ownership::NativeAutomatic));
 assert(c.due(id,101+c.delay,Ownership::NativeAutomatic));
 assert(c.due(id,102,Ownership::ToolAutomatic,true));
 c.record(id,102,false,config);
 assert(!c.due(id,102,Ownership::ToolAutomatic,true));
 assert(c.due(id,103,Ownership::ToolAutomatic));
 c.record(id,103,true,config);
 assert(!c.due(id,104,Ownership::ToolAutomatic));
 assert(!c.due(id,200,Ownership::Manual,true));
 assert(!c.due(id,200,Ownership::Unknown,true));
 assert(!c.due(id,200,Ownership::OtherTask,true));
 auto newer=id;++newer.revision;assert(c.due(newer,102,Ownership::Idle));
 newer.source=uint8_t(3);c.record(newer,102,true,config);assert(c.delay>=9&&c.delay<=11);
 config.retail.area=12;c.record(newer,103,true,config);assert(c.delay>=3&&c.delay<=5);
 newer.source=uint8_t(6);config.advancedFrames=9;c.record(newer,104,true,config);assert(c.delay>=9&&c.delay<=11);
 newer.source=uint8_t(0);assert(!c.due(newer,200,Ownership::Idle));
 ActiveScanCadence active;newer.source=2;
 assert(active.due(newer,100,1000,100,20,1,-1));
 active.record(newer,100,1000,100,20,1,-1,true);
 assert(!active.due(newer,100,1200,100,21,1,-1));
 assert(!active.due(newer,101,1050,100,20,1,-1));
 assert(active.due(newer,102,1100,100,20,1,-1));
 assert(active.due(newer,101,1001,100,0,5,-1));
 assert(active.due(newer,101,1001,16,20,1,-1));
 active.record(newer,101,1001,100,20,1,-1,false);
 assert(!active.due(newer,101,1002,100,20,1,-1));
 assert(active.due(newer,102,1002,100,20,1,-1));
 bool seen[3]{};for(unsigned i=1;i<100;++i)seen[scanJitter(i,1,1)]=true;
 assert(seen[0]&&seen[1]&&seen[2]);
}
