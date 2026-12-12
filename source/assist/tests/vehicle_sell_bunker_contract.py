from pathlib import Path
import subprocess, tempfile
root=Path(__file__).resolve().parents[1]
src=(root/'source/cooperative_bridge.h').read_text()
offline=(root/'source/offline_tool_runtime.h').read_text()
helper=src.split('static bool vehicleSellOutsideBunker(',1)[1].split('static bool vehicleSellCell(',1)[0]
assert 'if(!vehicleSellOutsideBunker(p))return false;' in src.split('static bool vehicleSellCell(',1)[1]
assert 'if(!vehicleSellOutsideBunker(p))return false;' in offline.split('static bool offlineToolVehicleCell(',1)[1]
fixture=r'''
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <map>
#include <cassert>
std::map<uint32_t,uint32_t> mem;
bool readLiveWorld(uint32_t p,void* out,size_t n){
 auto at=mem.find(p);if(at==mem.end()||n>4)return false;
 memcpy(out,&at->second,n);return true;
}
static bool vehicleSellOutsideBunker('''+helper+r'''
int main(){
 const uint32_t tank=0x10000,bunker=0x20000,type=0x30000,other=0x40000;
 mem[tank+0x2E4]=0; // standing on building or approaching, not linked
 assert(vehicleSellOutsideBunker(tank));
 mem[tank+0x2E4]=bunker;mem[bunker]=0x7E3EBC;mem[bunker+0x520]=type;
 mem[type+0x16AB]=1;mem[bunker+0x2E4]=tank;
 assert(!vehicleSellOutsideBunker(tank)); // actual reciprocal occupancy
 mem[bunker+0x2E4]=other;assert(vehicleSellOutsideBunker(tank));
 mem[bunker+0x2E4]=0;assert(vehicleSellOutsideBunker(tank));
 mem[tank+0x2E4]=0;assert(vehicleSellOutsideBunker(tank)); // exited
 mem.erase(tank+0x2E4);assert(!vehicleSellOutsideBunker(tank)); // unknown
 mem[tank+0x2E4]=bunker;mem.erase(bunker+0x2E4);
 assert(!vehicleSellOutsideBunker(tank)); // unknown reciprocal state
 mem[bunker+0x2E4]=tank;mem[type+0x16AB]=0;
 assert(vehicleSellOutsideBunker(tank)); // not a bunker
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'fixture.cpp';exe=Path(d)/'fixture';p.write_text(fixture)
 subprocess.run(['g++','-std=c++17','-UNDEBUG',str(p),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
print('PASS reciprocal bunker Sell exclusion, unlinked tanks and unknown-state rejection')
