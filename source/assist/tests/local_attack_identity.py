"""Extract the production local-identity admission boundary. Synthetic fixture only."""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1] / "source"
production = (src / "external_orders_bridge.h").read_text()
def function(signature):
    start = production.index(signature)
    begin = production.index("{", start)
    end, depth = begin + 1, 1
    while depth:
        depth += (production[end] == "{") - (production[end] == "}")
        end += 1
    return production[start:end]

fixture = r'''
#include "execution_proof.h"
#include "planner_types.h"
#include <cassert>
#include <cstdint>
#include <cstring>
#include <map>
#include <cstdio>
using namespace assist;
using DWORD=uint32_t;
static bool strict=false,candidate=false,runtimeDirectActions=true,simReady=true,single=true;
static unsigned sampleReadDepth=0;
static uint32_t revision=0,attached=0,fail=0;
static struct {int session=0;} snap;
static bool commandRosterReady(){return strict;}
static bool candidateRosterReady(){return candidate;}
static bool simulationReady(){return simReady;}
namespace eventdelivery {bool isSingleplayer(int){return single;}}
struct Index{
 std::map<uint32_t,uint32_t> members;
 uint32_t byId(uint32_t id)const{auto at=members.find(id);return at==members.end()?0:at->second;}
 bool contains(uint32_t p)const{for(auto&[id,q]:members)if(q==p)return true;return false;}
};
static Index exact,frozen,hints,live,localPointers;
static bool localRosterProves(uint32_t p){return localPointers.contains(p);}
static struct{
 uint32_t byId(uint32_t id)const{return strict?exact.byId(id):0;}
 bool contains(uint32_t p)const{return strict&&exact.contains(p);}
 uint32_t positiveNativeHint(uint32_t id)const{return hints.byId(id);}
} worldObjects;
static struct{Index*objects=&frozen;}worldFrameCandidateRoster;
static struct{uint32_t get(uint32_t)const{return revision;}}manualVersions;
static bool readObjectIdentity(uint32_t p,uint32_t&id){if(p==fail)return false;for(auto&[i,q]:live.members)if(q==p){id=i;return true;}return false;}
static bool read(uint32_t,void*out,size_t n){if(n!=sizeof attached)return false;std::memcpy(out,&attached,n);return true;}
static executionproof::LocalPair localExecutionPair;
static uint32_t worldByID(uint32_t);
static uint32_t rawObjectID(uint32_t);
static int admitted=0;
static int admitPlannerOrder(const planner::Order&o,uint32_t,uint32_t,uint32_t,bool local){
 assert(local&&localExecutionPair.active());
 assert(worldByID(o.unit)==o.unitPointer&&worldByID(o.target)==o.targetPointer);
 assert(rawObjectID(o.unitPointer)==o.unit&&rawObjectID(o.targetPointer)==o.target);
 if(!strict){assert(!worldByID(99)&&!rawObjectID(0x50000));}
 ++admitted;return 1;
}
'''
signatures = (
    "static uint32_t worldByID(",
    "static uint32_t rawObjectID(",
    "static bool individualAttackCandidate(",
    "static int proveIndividualAttack(",
    "static int admitIndividualAttack(",
)
cases=r'''
int main(){
 constexpr uint32_t source=0x20000,target=0x40000;
 planner::Order o{};o.unit=10;o.target=20;o.unitPointer=source;o.targetPointer=target;o.mission=1;o.purpose=planner::CombatOrder;
 live.members={{10,source},{20,target},{99,0x50000}};
 hints.members=live.members;exact.members=live.members;frozen.members=live.members;
 assert(!worldByID(10)); // Quarantine is not ordinary command authority.
 assert(admitIndividualAttack(o,1,1,1)==1&&admitted==1&&!localExecutionPair.active());
 assert(!worldByID(10));
 hints.members.erase(20);assert(admitIndividualAttack(o,1,1,1)==0&&admitted==1);
 hints.members=live.members;fail=target;assert(admitIndividualAttack(o,1,1,1)==0);
 fail=0;revision=1;assert(admitIndividualAttack(o,1,1,1)==-1);revision=0;
 live.members.erase(20);live.members[21]=target;
 assert(admitIndividualAttack(o,1,1,1)==-1);live.members.erase(21);live.members[20]=target;
 candidate=true;frozen.members.erase(20);
 assert(admitIndividualAttack(o,1,1,1)==0); // Do not fill a candidate omission from stale native hints.
 frozen.members=live.members;assert(admitIndividualAttack(o,1,1,1)==1&&admitted==2);
 strict=true;exact.members.erase(20);
 assert(admitIndividualAttack(o,1,1,1)==0); // Strict data takes precedence over any fallback.
 exact.members=live.members;assert(admitIndividualAttack(o,1,1,1)==1&&admitted==3);
 strict=candidate=false;hints.members.clear();localPointers.members=live.members;runtimeDirectActions=false;
 assert(admitIndividualAttack(o,1,1,1)==1&&admitted==4);
 localPointers.members.erase(20);assert(admitIndividualAttack(o,1,1,1)==0&&admitted==4);
 localPointers.members.clear();runtimeDirectActions=true;
 strict=candidate=false;single=false;assert(admitIndividualAttack(o,1,1,1)==0);single=true;
 sampleReadDepth=1;assert(admitIndividualAttack(o,1,1,1)==0);sampleReadDepth=0;
 o.purpose=planner::MagnetronOrder;attached=target;
 assert(admitIndividualAttack(o,1,1,1)==0);attached=0;
 o.purpose=planner::CombatOrder;o.mission=2;assert(admitIndividualAttack(o,1,1,1)==0);
 assert(admitted==4&&!localExecutionPair.active());
 std::puts("PASS production local identity proof: frozen pair only; missing/changed UIDs, manual takeover, strict precedence, cohort isolation and scope retirement");
}
'''
with tempfile.TemporaryDirectory(prefix="local-identity-") as folder:
    path = Path(folder)
    cpp = path / "local.cpp"
    cpp.write_text(fixture + "\n".join(function(x) for x in signatures) + cases)
    subprocess.run(["g++", "-std=c++17", "-O2", "-UNDEBUG", "-I", str(src), str(cpp), "-o", str(path / "local")], check=True)
    subprocess.run([str(path / "local")], check=True)
