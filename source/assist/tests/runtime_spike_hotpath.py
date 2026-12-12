"""Exercise the actual order-index and bounded pending-plan source functions.

No game process, native offsets or game rules are simulated. Tests assert
preservation of lookup identity, order, deferral, rejection and attempt budget.
"""
from pathlib import Path
import subprocess
import tempfile

src=Path(__file__).resolve().parents[1]/"source"
def function(text,signature):
    begin=text.index(signature)
    pos=text.index("{",begin)+1
    depth=1
    while depth:
        depth+=(text[pos]=="{")-(text[pos]=="}"); pos+=1
    return text[begin:pos]

native=(src/"native_orders_bridge.h").read_text()
planner=(src/"runtime_planner_bridge.h").read_text()
assert native.count(" refreshAdvancedIndex();")==2
assert "advancedIndexDirty=true;" in function(native,"static void removeOrder(int i){")
assert "advancedIndexDirty=false;" in function(native,"static void clearNativeOrders(bool retireHooks){")
assert "advancedIndexDirty=false;nativeCount=0;" in native
host=function((src/"main.cpp").read_text(),"static void featureDiagnostic(DWORD now){")
assert host.index("runtimeSpikeDiagnostic(now);")<host.index("if(!diagEnabled)")
bridge=(src/"bridge.cpp").read_text()
dispatch=function(bridge,"static void dispatchFromTrigger(dispatchrouter::Trigger trigger,DWORD now,const MSG* message){")
assert dispatch.index("runtimeSpikeTimings.begin()")<dispatch.index("GuardedAssistTick()")<dispatch.index("runtimeSpikeWindows.record(")
assert "runtimeSpikeTimings.finish();" in dispatch

prefix=r'''
#include "object_index.h"
#include "autoload.h"
#include <cassert>
#include <cstdio>
#include <vector>
#include <stdint.h>
using namespace assist;
using DWORD=uint32_t;
struct NativeOrder { uint32_t p=0,id=0; bool global=false; };
static NativeOrder nativeOrders[8192];
static int nativeCount;
static ObjectIndex advancedObjects;
static bool advancedIndexDirty;
template<class T> static T get(uint32_t p){return T((p-0x10-0x10000)/0x200+1);}
static void addOrder(uint32_t id){
 uint32_t p=0x10000+(id-1)*0x200;
 nativeOrders[nativeCount++]={p,id,false};advancedObjects.add(p,id,uint32_t(nativeCount));
}
'''
index_source='\n'.join(function(native,signature) for signature in (
 "static int orderIndex(uint32_t p){",
 "static void removeOrder(int i){",
 "static void refreshAdvancedIndex(){"))
pending_prefix=r'''
namespace planner {
 constexpr unsigned MaxOrders=32;
 enum Purpose{CombatOrder=1,DefenseOrder=2,MagnetronOrder=3,Other=4};
 struct Order {uint32_t unit=0,unitPointer=0;int purpose=0,mission=1;uint32_t token=0;};
 struct World{uint32_t match=7,tick=1000;int frame=10;};
}
static planner::World planningWorld;
static std::vector<planner::Order> runtimePlanOrders;
static unsigned match=7,runtimePlanPublication=1,planningWorldPublication=1;
static struct {int session=0;bool chat=false;} snap;
namespace eventdelivery{static bool isSingleplayer(int){return true;}}
namespace freshness{enum {Tactical};static bool valid(unsigned,unsigned,unsigned,int,DWORD,int,int){return true;}}
namespace compute{
 enum Family{Advanced,Defense,MagnetronGlobal,Magnetron};
 static bool inside(unsigned mask,Family f){return mask&(1u<<f);}
}
static struct{unsigned computeApplied=15;} sharedData;
static auto*sh=&sharedData;
static std::vector<uint32_t> accepted,rejected,attempted,trace;
static unsigned roomCalls,limit;
static struct {
 void accepted(const planner::Order&o,int){::accepted.push_back(o.unit);}
 void rejected(const planner::Order&o,int){::rejected.push_back(o.unit);}
} runtimePlanner;
static bool individualAttackCandidate(const planner::Order&o){return o.mission==1&&o.unit&&o.purpose!=planner::Other;}
static bool planningRoom(int){++roomCalls;return attempted.size()<limit;}
static bool outgoingRoom(){return true;}
static int admitIndividualAttack(const planner::Order&o,uint32_t,unsigned,unsigned){
 attempted.push_back(o.unit);return o.unit==3?0:o.unit==6?-1:1;
}
static void runtimePlannerTraceOrder(uint32_t,const planner::Order&o,int){trace.push_back(o.unit);}
'''
tests=r'''
int main(){
 for(unsigned id=1;id<=4096;++id)addOrder(id);
 auto epoch=advancedObjects.epoch;
 for(unsigned n=0;n<120;++n){refreshAdvancedIndex();refreshAdvancedIndex();}
 assert(advancedObjects.epoch==epoch);
 assert(orderIndex(nativeOrders[0].p)==0&&orderIndex(nativeOrders[4095].p)==4095);
 const auto removed=nativeOrders[5].p,moved=nativeOrders[nativeCount-1].p;
 removeOrder(5);
 assert(advancedIndexDirty&&orderIndex(removed)==-1&&orderIndex(moved)==5);
 refreshAdvancedIndex();assert(advancedObjects.epoch==epoch+1&&!advancedIndexDirty);
 assert(!advancedObjects.byId(6)&&orderIndex(moved)==5);
 addOrder(4097);refreshAdvancedIndex();assert(advancedObjects.epoch==epoch+1&&orderIndex(nativeOrders[nativeCount-1].p)==4095);
 while(nativeCount)removeOrder(nativeCount-1);
 refreshAdvancedIndex();assert(!advancedIndexDirty&&!advancedObjects.byId(1));
 std::puts("PASS 120 unchanged order frames rebuild zero times; removal, swap, append and full retirement preserve identity");

 auto make=[](uint32_t id,int purpose=planner::CombatOrder,int mission=1){
  return planner::Order{id,0x10000+(id-1)*0x200,purpose,mission,0};};
 // Earlier unresolved same-UID proposal blocks a later attempt. One retry
 // defers, one rejects, two succeed, and the untouched suffix preserves order.
 runtimePlanOrders={make(1,planner::Other,2),make(1),make(2),make(3),
                    make(4),make(6),make(5),make(3),make(7)};
 limit=4;
 runtimePendingAttackTick(1,10,1000);
 assert((attempted==std::vector<uint32_t>{2,3,4,6}));
 assert((accepted==std::vector<uint32_t>{2,4})&&(rejected==std::vector<uint32_t>{6}));
 assert(trace==attempted&&roomCalls==5);
 const unsigned expected[]={1,1,3,5,3,7};
 // Original untouched suffix is 5,3,7; prefix is two blocked 1's and deferred 3.
 assert(runtimePlanOrders.size()==sizeof(expected)/sizeof(expected[0]));
 for(unsigned i=0;i<runtimePlanOrders.size();++i)assert(runtimePlanOrders[i].unit==expected[i]);
 std::puts("PASS pending attack quota keeps deferred predecessors, exact order, acceptance and rejection");
}
'''
with tempfile.TemporaryDirectory() as directory:
    cpp=Path(directory)/"hotpath.cpp"; exe=Path(directory)/"hotpath"
    cpp.write_text(prefix+index_source+pending_prefix+function(planner,"static void runtimePendingAttackTick(")+tests)
    subprocess.run(["g++","-std=c++17","-O2","-UNDEBUG","-fsanitize=undefined","-fno-sanitize-recover=all","-I",str(src),str(cpp),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
