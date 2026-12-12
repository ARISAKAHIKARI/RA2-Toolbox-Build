"""Real raw-combat reads and production pair collector in a controlled memory image.

Compares batched capture with the original per-pair collector when --baseline is
provided, otherwise with the unchanged live probe path. Counts are raw field
reads/collections; they are not Windows, game-frame-time or multiplayer evidence.
"""
from pathlib import Path
import argparse
import subprocess
import tempfile


def function(text, signature):
    start = text.index(signature)
    brace = text.index("{", start)
    end, depth = brace + 1, 1
    while depth:
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[start:end]


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--baseline", type=Path)
args = parser.parse_args()
root = Path(__file__).resolve().parents[1] / "source"
probe = (root / "combat_probe_bridge.h").read_text()
collector = probe[:probe.index("static bool advancedTargetInRange(")]
if args.baseline:
    old = args.baseline.read_text()
    legacy = function(old, "static planner::CombatProbe probeCombatPair(") + "\n" + function(old, "static void collectCombatProbes(")
    legacy = legacy.replace("probeCombatPair", "legacyProbeCombatPair").replace("collectCombatProbes", "legacyCollectCombatProbes")
else:
    legacy = function(probe, "static void collectCombatProbes(").replace("collectCombatProbes", "legacyCollectCombatProbes").replace(",&batch,n,rawOnly,true,source,&scanRange,&scanPoint,sourceZone,movementZone,false,magnetic)", ",nullptr,-1,rawOnly,true,source,&scanRange,&scanPoint,sourceZone,movementZone,false,magnetic)").replace(",&batch,n,rawOnly)", ",nullptr,-1,rawOnly)").replace(",&batch,n)", ",nullptr,-1)")
raw = (root / "raw_combat.h").read_text()
raw = raw.replace("static planner::Weapon rawWeaponFresh(uint32_t weapon){", "static planner::Weapon rawWeaponFresh(uint32_t weapon){++freshWeapons;")
raw = raw.replace("planner::Actor& a,bool weapons,bool cached=false){", "planner::Actor& a,bool weapons,bool cached=false){if(sourcePointers.count(p))++sourceSamples;else ++targetSamples;")
code = r'''
#include "protocol.h"
#include "native_orders.h"
#include "target_selection_policy.h"
#include "combat_query_policy.h"
#include "unit_mode_policy.h"
#include "combat_scan_cadence.h"
#include <cassert>
#include <iostream>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>
#include <unordered_map>
#include <unordered_set>
using namespace assist;
static std::vector<unsigned char> memory(0xB00000);
static uint32_t nextAddress=0x20000,match=1,lastHouse=1;
static uint64_t reads,sourceSamples,targetSamples,freshWeapons,nativeCalls;
static struct{uint32_t nativeCombatQueries=0,advancedRangeCells=4,advancedScanHz=10,longRangeASW=0,computeApplied=0,plannerTracking=0,advancedPriority=0,veteranPercent=200,elitePercent=300;}shared;
static auto*sh=&shared;
static bool runtimeDirectActions=false;
static int sampleReadDepth=0;
static unitmodes::Overrides unitASWOverrides;
static int unitStanceMode(uint32_t){return unitmodes::Mixed;}
template<class T>static T get(uint32_t at){++reads;assert(at+sizeof(T)<=memory.size());T v;std::memcpy(&v,memory.data()+at,sizeof v);return v;}
static bool readLiveWorld(uint32_t at,void*out,size_t n){++reads;if(uint64_t(at)+n>memory.size())return false;std::memcpy(out,memory.data()+at,n);return true;}
static uint32_t blockedAt=0;static unsigned blockedReads=0;
static bool read(uint32_t at,void*out,size_t n){
 if(blockedAt&&at<=blockedAt&&uint64_t(at)+n>blockedAt){++reads;++blockedReads;return false;}
 return readLiveWorld(at,out,n);
}
template<class T>static void put(uint32_t at,T v){assert(at+sizeof(T)<=memory.size());std::memcpy(memory.data()+at,&v,sizeof v);}
static uint32_t alloc(){auto p=nextAddress;nextAddress+=0x2000;assert(nextAddress<0xA00000);return p;}
static int kind(uint32_t p){uint32_t v=get<uint32_t>(p);return v==0x7F5C70?2:v==0x7EB058?1:v==0x7E3EBC?3:v==0x7E22A4?0:-1;}
static uint32_t typeOf(uint32_t p,int k){return k>=0?get<uint32_t>(p+(k==3?0x520:k==1?0x6C0:0x6C4)):0;}
static uint32_t rawObjectID(uint32_t p){return p>=0x10000?get<uint32_t>(p+0x10):0;}
static bool featureTypeAllowed(featuretypes::Feature,uint32_t){return true;}
static std::unordered_map<uint32_t,uint32_t> objects;static std::unordered_set<uint32_t> sourcePointers;static std::unordered_map<int,uint32_t> mapCells;static int mapHits=0,cellRosterHits=0;
struct Roster {bool contains(uint32_t p)const{++cellRosterHits;auto at=objects.find(rawObjectID(p));return at!=objects.end()&&at->second==p;}} worldObjects;
static std::vector<uint32_t> sources,targets;
static uint32_t toggleNativeTarget,mutationType,mutationTarget,mutationWeapon;static int nativeStatus=1;
static uint32_t worldByID(uint32_t id){
 auto it=objects.find(id);if(it==objects.end()||get<uint32_t>(it->second+0x10)!=id)return 0;
 if(id==toggleNativeTarget)sh->nativeCombatQueries=1;
 return it->second;
}
struct NativeOrder{int mode=planner::OrdinaryMove;bool panelSuspended=false,global=true,attacking=false,enhancedAcquisition=false;int stance=unitmodes::AttackStance;uint32_t token=1;targetselection::ScanCadence emptyScan{};targetselection::ActiveScanCadence activeScan{};nativeorders::AreaAnchor area{};};static NativeOrder nativeOrders[128];
static int orderIndex(uint32_t p){for(unsigned n=0;n<sources.size();++n)if(sources[n]==p)return int(n);return -1;}
static bool burstOwns(uint32_t){return false;}
static bool dodgeOwns(uint32_t){return false;}
static bool live(uint32_t p){return worldObjects.contains(p);}
static bool own(uint32_t p,uint32_t h){return h==lastHouse&&live(p)&&sourcePointers.count(p);}
static bool nativeEnemy(uint32_t p,uint32_t h){return h==lastHouse&&live(p)&&!sourcePointers.count(p);}
static uint32_t readMapCell(int x,int y){auto i=mapCells.find(y*512+x);if(i==mapCells.end())return 0;++mapHits;return i->second;}
static bool badCellRead=false;
static bool readMapCellChecked(int x,int y,uint32_t&cell){cell=readMapCell(x,y);return !badCellRead;}
static int zoneAnswer=1,zoneCalls=0;static bool zoneDifferent=false;static bool nativeDependencyReady(uint32_t address){return address==0x56D230;}
template<class T,class... Args>static T call(uint32_t address,Args...){if(address==0x56D230)return T(zoneAnswer+(zoneDifferent&&(zoneCalls++!=0)?1:0));assert(false);return {};}
@RAW@
extern "C" int GuardedObjectAir(unsigned p,int*out){*out=rawObjectAirborne(p,kind(p));return 1;}
extern "C" int GuardedCombatWeapon(unsigned p,unsigned q,unsigned*w,int*slot,int*close,int*air){
 ++nativeCalls;
 if(mutationType){put<uint32_t>(mutationType+0x898,mutationWeapon);sh->nativeCombatQueries=0;}
 if(mutationTarget){put<int>(mutationTarget+0xA4,700);put<bool>(mutationTarget+0x134,true);sh->nativeCombatQueries=0;}
 *w=rawWeapon(typeOf(p,kind(p)),get<float>(p+0x150),0);*slot=0;*close=1;*air=rawObjectAirborne(q,kind(q));return nativeStatus;
}
#include "combat_query_bridge.h"
@COLLECTOR@
@LEGACY@
static void check(bool value,const char*why){if(!value){std::fprintf(stderr,"FAIL %s\n",why);std::exit(1);}}
static uint32_t weapon(int range=4096,bool air=false,bool ground=true){
 auto w=alloc(),projectile=alloc(),warhead=alloc();
 put<int>(w+0xB4,range);put<int>(w+0xB8,64);put<uint32_t>(w+0xA0,projectile);put<uint32_t>(w+0xAC,warhead);
 put<bool>(projectile+0x2A4,air);put<bool>(projectile+0x2A5,ground);
 for(int n=0;n<11;++n)put<double>(warhead+0xA0+n*8,1.);
 return w;
}
static uint32_t object(uint32_t type,int k,uint32_t id,int x,int y){
 auto p=alloc();const uint32_t vt[]={0x7E22A4,0x7EB058,0x7F5C70,0x7E3EBC};put<uint32_t>(p,vt[k]);
 put<uint32_t>(p+0x10,id);put<uint32_t>(p+0x21C,0x30000);put<uint32_t>(p+(k==3?0x520:k==1?0x6C0:0x6C4),type);
 put<int>(p+0x9C,x);put<int>(p+0xA0,y);put<int>(p+0xA4,0);put<int>(p+0x2FC,10);put<int>(p+0x6C,100);put<int>(p+0x70,100);put<bool>(p+0x74,true);put<bool>(p+0x90,true);put<bool>(p+0x3D5,true);put<int>(p+0xAC,0);put<int>(p+0x110,0);put<bool>(p+0x513,false);
 objects[id]=p;return p;
}
static planner::Actor actor(uint32_t p,bool source){
 if(source)sourcePointers.insert(p);planner::Actor a{};a.id=get<uint32_t>(p+0x10);a.type=typeOf(p,kind(p));a.x=get<int>(p+0x9C);a.y=get<int>(p+0xA0);
 a.sourcePointer=p;a.flags=source?planner::Own:planner::Enemy;rawCombatInfo(p,a.type,kind(p),a,source,true);return a;
}
static void build(planner::World&w,int ns,int nt,int variant){
 memory.assign(memory.size(),0);nextAddress=0x20000;objects.clear();sourcePointers.clear();mapCells.clear();mapHits=cellRosterHits=0;sources.clear();targets.clear();sh->nativeCombatQueries=0;put<int>(0x30000+0x30,1);put<int>(0x30000+0x5600,-1);put<int>(0xA8B238,1);
 toggleNativeTarget=mutationType=mutationTarget=mutationWeapon=0;nativeStatus=1;std::memset(weaponCache,0,sizeof weaponCache);w={};w.match=++match;w.frame=100;put<int>(0xA8ED84,100);
 auto primary=weapon(),secondary=weapon(5000,true,true),elite=weapon(3000,true,true);
 auto primaryWH=get<uint32_t>(primary+0xAC),secondaryWH=get<uint32_t>(secondary+0xAC);
 if(variant==1){put<double>(primaryWH+0xA0+4*8,0.);put<double>(secondaryWH+0xA0+5*8,0.);}
 if(variant==2){put<bool>(primary+0x15C,true);put<bool>(primaryWH+0x15B,true);}
 if(variant==3)put<bool>(primaryWH+0x155,true);
 if(variant==4)put<bool>(primaryWH+0x159,true);
 if(variant==5)put<bool>(primaryWH+0x15A,true);
 if(variant==6)put<bool>(primaryWH+0x178,true);
 std::vector<std::pair<int,int>> targetCells;for(int r=9;r<=15&&targetCells.size()<size_t(nt);++r){for(int d=-r;d<=r&&targetCells.size()<size_t(nt);++d){targetCells.push_back({32+d,32-r});if(targetCells.size()<size_t(nt))targetCells.push_back({32+d,32+r});}for(int e=1-r;e<r&&targetCells.size()<size_t(nt);++e){targetCells.push_back({32-r,32+e});if(targetCells.size()<size_t(nt))targetCells.push_back({32+r,32+e});}}
  for(int n=0;n<ns;++n){
  auto type=alloc();put<bool>(type+0x231,true);put<bool>(type+0x232,false);put<bool>(type+0xD31,false);put<int>(type+0x68,100);put<int>(type+0x394,0);put<int>(type+0x5B8,0);put<int>(type+0x604,0);put<int>(type+0x670,10);put<double>(type+0x2C0,0.0);put<double>(type+0x2C8,1.0);put<double>(type+0x2D0,1.0);put<double>(type+0x2D8,1.0);put<double>(type+0x2E0,1.0);put<double>(type+0x2E8,-10.0);put<bool>(type+0xEC3,false);put<bool>(type+0xEC6,false);put<bool>(type+0xC94,false);put<bool>(type+0x1701,false);put<bool>(type+0xD3A,true);put<bool>(type+0xD38,true);
  put<int>(type+0x68C,256);put<uint32_t>(type+0x898,primary);put<uint32_t>(type+0x898+28,secondary);
  put<uint32_t>(type+0xA94,elite);put<uint32_t>(type+0xA94+28,secondary);
  const int k=(variant==7)?n%4:2;auto p=object(type,k,100+n,8192+n*32,8192);
  if(variant==8){put<bool>(type+0xCD5,true);put<int>(p+0x140,2);put<uint32_t>(type+0x898+4*28,primary);put<uint32_t>(type+0x898+5*28,secondary);}
  if(variant==9){put<int>(type+0x808,1);put<int>(p+0x138,1);}
  if(variant==10)put<float>(p+0x150,2.0f);
  if(variant==11){put<int>(type+0x684,2);put<int>(p+0x2FC,0);}
  if(variant==12){put<bool>(type+0x6AC,true);put<int>(type+0x6A8,1);put<bool>(p+0x6E0,true);}
  sources.push_back(p);w.actors[w.count++]=actor(p,true);
 }
 for(int n=0;n<nt;++n){
  auto type=alloc();put<bool>(type+0x231,true);put<bool>(type+0x232,false);put<bool>(type+0xD31,false);put<int>(type+0x68,100);put<int>(type+0x394,0);put<int>(type+0x5B8,0);put<int>(type+0x604,0);put<int>(type+0x670,10);put<double>(type+0x2C0,0.0);put<double>(type+0x2C8,1.0);put<double>(type+0x2D0,1.0);put<double>(type+0x2D8,1.0);put<double>(type+0x2E0,1.0);put<double>(type+0x2E8,-10.0);put<bool>(type+0xC94,false);put<bool>(type+0x1701,false);put<bool>(type+0xD3A,n%3!=0);put<bool>(type+0xD38,n%3!=1);put<int>(type+0x9C,n%11);
  put<bool>(type+0xD35,n%4==0);put<bool>(type+0xD36,n%4==1);put<bool>(type+0xD97,n%5==0);
  const auto cell=targetCells[size_t(n)%targetCells.size()];auto p=object(type,n%4,1000+n,cell.first*256+128,cell.second*256+128);put<int>(p+0xA4,(n%3)*128);auto cellPtr=alloc();put<uint32_t>(cellPtr+0xE4,p);mapCells[cell.second*512+cell.first]=cellPtr;
  if(n%4==2)put<bool>(p+0x134,true);
  targets.push_back(p);w.actors[w.count++]=actor(p,false);
 }
 // A fresh selector and the published/cache-backed compatibility view are
 // intentionally different. Reusing World.weapons would choose the wrong slot.
 if(variant==13)for(int n=0;n<11;++n)put<double>(primaryWH+0xA0+n*8,0.);
 if(variant==14)put<bool>(sources[0]+0x1C8,true);
 if(variant==15)put<uint32_t>(targets[0]+0x10,0xdeadbeef);
 if(variant==16){put<int>(primary+0xB4,32);put<int>(primary+0xB8,64);}
}
struct Counts{uint64_t read,source,target,fresh,native;};
static Counts counts(){return {reads,sourceSamples,targetSamples,freshWeapons,nativeCalls};}
static void zeroCounts(){reads=sourceSamples=targetSamples=freshWeapons=nativeCalls=0;}
static void equal(const planner::World&a,const planner::World&b){
 check(a.combatCount==b.combatCount,"probe count differs");
 check(std::memcmp(a.combat,b.combat,size_t(a.combatCount)*sizeof(a.combat[0]))==0,"probe flags, selected slot or effectiveness differs");
 for(int n=0;n<a.count;++n)check(std::memcmp(&a.actors[n],&b.actors[n],sizeof(a.actors[n]))==0,"published Actor/probe coverage differs");
}
static void landTargetGateTests(){
 memory.assign(memory.size(),0);nextAddress=0x20000;mapCells.clear();
 const uint32_t q=alloc(),cell=alloc();
 put<bool>(q+0x74,true);put<bool>(q+0x8C,false);
 put<int>(q+0x9C,32*256+128);put<int>(q+0xA0,32*256+128);put<int>(q+0xA4,0);
 put<int8_t>(cell+0x11B,0);put<uint8_t>(cell+0x11C,0);put<uint8_t>(cell+0xEC,0);
 mapCells[32*512+32]=cell;
 check(retailLandTargetGate(q,0)==targetselection::retail::Gate::Pass,"LandTargeting other than 2 is inapplicable");
 check(retailLandTargetGate(q,2)==targetselection::retail::Gate::Fail,"LandTargeting=2 rejects low-flying candidate on clear land");
 put<uint8_t>(cell+0xEC,2);
 check(retailLandTargetGate(q,2)==targetselection::retail::Gate::Pass,"LandTargeting=2 admits low-flying candidate on water");
 put<uint8_t>(cell+0xEC,6);
 check(retailLandTargetGate(q,2)==targetselection::retail::Gate::Fail,"Beach is land, not water");
 put<uint8_t>(cell+0xEC,0);put<uint8_t>(cell+0x11C,1);
 check(retailLandTargetGate(q,2)==targetselection::retail::Gate::Unknown,"unsupported slope never defaults to pass");
 put<uint8_t>(cell+0x11C,0);put<bool>(q+0x74,false);
 check(retailLandTargetGate(q,2)==targetselection::retail::Gate::Pass,"unmarked target is not low-flying");
 put<bool>(q+0x74,true);put<int>(q+0xA4,208);
 check(retailLandTargetGate(q,2)==targetselection::retail::Gate::Pass,"high-flying target bypasses floor gate");
 put<int>(q+0xA4,0);put<bool>(q+0x8C,true);put<uint8_t>(cell+0xEC,2);
 check(retailLandTargetGate(q,2)==targetselection::retail::Gate::Pass,"bridge deck height is subtracted before floor test");
 put<uint8_t>(cell+0xEC,0);
 check(retailLandTargetGate(q,2)==targetselection::retail::Gate::Fail,"low target on bridge still uses underlying land type");
 mapCells.clear();
 check(retailLandTargetGate(q,2)==targetselection::retail::Gate::Unknown,"missing candidate cell remains unknown");
}
static void threatAdmissionReadTests(){
 using targetselection::retail::Evaluation;
 using targetselection::retail::Threat;
 auto w=std::make_unique<planner::World>();build(*w,1,4,0);
 const auto p=sources[0],q=targets[1],st=typeOf(p,kind(p)),tt=typeOf(q,kind(q));
 auto actor=w->actors[0],victim=w->actors[2];
 planner::Actor selected=actor;
 selected.flags|=planner::FixedWeapon;
 planner::CombatProbe proof{};proof.slot=0;proof.effectiveness=1;
 proof.flags=planner::InWeaponRange|planner::InAcquisitionRange;
 const RetailScanRange range{0,16,false,true};
 const RetailPoint point{actor.x,actor.y,actor.z,true};
 auto evalFull=[&](CombatProbeBatch*batch=nullptr,int index=-1){
  Evaluation e{};
  if(!retailThreatEvaluation(p,q,actor,victim,selected,proof,false,e,RetailProbeGuard,range,point,-1,-1,batch,index))return Evaluation{};
  return e;
 };
 auto eval=[&](){return evalFull().threat;};
 auto blocked=[&](uint32_t at){blockedAt=at;blockedReads=0;};
 auto unblocked=[&](){blockedAt=0;};
 sh->advancedPriority=0;put<int>(0xA8B238,3);put<int>(q+0xAC,5);
 check(eval()==Threat::Accepted,"reference candidate accepted");
 blocked(st+0x2C8);
 put<int>(q+0xAC,23);
 check(eval()==Threat::Rejected&&blockedReads==0,"known NoThreat must not read unrelated scoring coefficients");
 put<int>(q+0xAC,5);
 check(eval()==Threat::Unknown&&blockedReads>0,"eligible candidate with missing score stays unknown");
 unblocked();
 blocked(q+0x3D5);
 check(eval()==Threat::Unknown,"missing playfield evidence must not clear a current target");
 put<int>(q+0xAC,23);
 check(eval()==Threat::Rejected,"known independent rejection dominates an unknown playfield");
 put<int>(q+0xAC,5);unblocked();
 put<bool>(q+0x513,true);
 blocked(st+0x2C8);
 check(eval()==Threat::Rejected&&blockedReads==0,"disabled disguise option rejects without scoring reads");
 unblocked();
 blocked(q+0x513);
 check(eval()==Threat::Unknown&&blockedReads>0,"missing disguise evidence stays unknown without detector or option");
 blocked(q+0x513);put<bool>(st+0xD31,true);
 check(eval()==Threat::Accepted&&blockedReads==0,"native detector needs no disguise byte");
 put<bool>(st+0xD31,false);
 sh->advancedPriority=targetselection::TargetDisguisedUnitsFlag;blocked(q+0x513);
 check(eval()==Threat::Accepted&&blockedReads==0,"explicit option is independent of disguise-byte reads");
 blocked(st+0xD31);
 check(eval()==Threat::Accepted&&blockedReads==0,"explicit option needs no detector field");
 unblocked();
 put<bool>(tt+0x231,false);
 check(eval()==Threat::Rejected,"explicit option cannot bypass LegalTarget");
 put<bool>(tt+0x231,true);put<bool>(q+0x513,false);sh->advancedPriority=0;
 const uint32_t controller=targets[0],enemyHouse=alloc();
 put<int>(enemyHouse+0x30,2);put<uint32_t>(q+0x21C,enemyHouse);put<uint32_t>(controller+0x21C,enemyHouse);
 const auto original=evalFull();check(original.threat==Threat::Accepted,"baseline score before mind control");
 put<uint32_t>(q+0x2C0,controller);put<uint8_t>(q+0x2C4,1);
 blocked(q+0x2C4);check(evalFull().score==original.score&&blockedReads==0,"disabled mind control option adds no checked reads");unblocked();
 sh->advancedPriority=targetselection::DeprioritizeMindControlledFlag;
 auto low=evalFull();check(low.threat==Threat::Accepted&&low.score==1&&low.deprioritized,"hostile unit control ranks at minimum");
 CombatProbeTargetSample controlSamples[2]{};
  CombatProbeBatch controlBatch{controlSamples};
  check(evalFull(&controlBatch,0).deprioritized,"first batched accepted target samples controller");
  blocked(q+0x2C4);
  check(evalFull(&controlBatch,0).deprioritized&&blockedReads==0,"same target reuses checked control evidence");
  controlBatch.invalidate();
  check(evalFull(&controlBatch,0).threat==Threat::Unknown&&blockedReads>0,"native callback invalidation cannot reuse old control evidence");
  unblocked();
  check(evalFull(&controlBatch,0).deprioritized,"failed observation does not poison cache");
  put<uint32_t>(q+0x2C0,p);
  controlBatch.invalidate();
  check(!evalFull(&controlBatch,0).deprioritized,"new epoch observes friendly controller");
  check(!evalFull().deprioritized,"friendly controller does not demote");
 put<uint32_t>(q+0x2C0,0);put<uint8_t>(q+0x2C4,0);put<uint32_t>(q+0x2CC,enemyHouse);
 check(evalFull().score==original.score&&!evalFull().deprioritized,"house-only permanent control retains original score");
 blocked(q+0x2C4);check(eval()==Threat::Unknown,"missing enabled control evidence is unknown");unblocked();
 put<uint32_t>(q+0x2C0,controller);put<uint8_t>(q+0x2C4,1);put<bool>(tt+0x231,false);
 check(eval()==Threat::Rejected,"temporary control cannot bypass admission");
 put<bool>(tt+0x231,true);put<uint32_t>(q+0x2C0,0);put<uint8_t>(q+0x2C4,0);put<uint32_t>(q+0x2CC,0);sh->advancedPriority=0;
 std::puts("PASS actual retail gate: known rejection before scoring, checked missing facts, independent disguise policy");
}
int main(){
 threatAdmissionReadTests();
 landTargetGateTests();std::puts("PASS LandTargeting=2 floor/water/bridge/slope tri-state gate");
 // Moving actor is already four cells east of the original area center.
 // The hard radius must use the same ArchiveTarget coordinate as ring walk
 // and threat scoring, not silently translate the area with the actor.
 {
  using targetselection::retail::Gate;
  const uint32_t p=alloc(),q=alloc();
  const RetailPoint anchor{8192,8192,0,true};
  const RetailScanRange radius{1024,4,true,true};
  put<int>(p+0x9C,8192+1024);put<int>(p+0xA0,8192);put<int>(p+0xA4,0);
  put<int>(q+0x9C,8192+1536);put<int>(q+0xA0,8192);put<int>(q+0xA4,0);
  planner::Actor victim{};planner::CombatProbe proof{};
  check(retailScanRangeGate(p,q,victim,proof,RetailProbeAreaGuard,radius,anchor)==Gate::Fail,
        "moving AreaGuard expanded beyond its anchor");
  put<int>(q+0x9C,8192-768);
  check(retailScanRangeGate(p,q,victim,proof,RetailProbeAreaGuard,radius,anchor)==Gate::Pass,
        "moving AreaGuard discarded a target inside the original area");
  check(retailScanRangeGate(p,q,victim,proof,RetailProbeAreaGuard,radius,RetailPoint{})==Gate::Unknown,
        "missing AreaGuard anchor became a valid radius");
  std::puts("PASS AreaGuard hard radius uses original anchor");
 }
 auto input=std::make_unique<planner::World>(),legacy=std::make_unique<planner::World>(),batched=std::make_unique<planner::World>();
 static WeaponCacheEntry cacheBefore[1024];
 for(int variant=0;variant<=16;++variant){
  build(*input,6,12,variant);*legacy=*input;*batched=*input;std::memcpy(cacheBefore,weaponCache,sizeof weaponCache);
  zeroCounts();legacyCollectCombatProbes(*legacy);auto before=counts();std::memcpy(weaponCache,cacheBefore,sizeof weaponCache);
  zeroCounts();collectCombatProbes(*batched);auto after=counts();
  if(variant==15){
   check(!batched->combatCount,"unverifiable target must invalidate the source's partial probe list");
   for(int n=0;n<6;++n)check(batched->actors[n].combatFirst==-1,"incomplete source must not publish empty coverage");
  }else equal(*legacy,*batched);
  check(after.source<=6&&after.target<=12,"raw Actor capture repeated within one batch");
  if(variant==0){if(!(before.source==36&&before.target==72&&after.source==6&&after.target==6))std::cerr<<"sample-counts before="<<before.source<<"/"<<before.target<<" after="<<after.source<<"/"<<after.target<<" mapHits="<<mapHits<<" rosterHits="<<cellRosterHits<<"\n";check(before.source==36&&before.target==72&&after.source==6&&after.target==6,"source/target sample counts for the actual retail scan candidates");}
  // A second publication must reacquire changed fields, including during the
  // same logic frame. No object sample is retained across collector calls.
  put<int>(targets[0]+0xA4,8000);*legacy=*input;*batched=*input;
  std::memcpy(weaponCache,cacheBefore,sizeof weaponCache);legacyCollectCombatProbes(*legacy);
  std::memcpy(weaponCache,cacheBefore,sizeof weaponCache);collectCombatProbes(*batched);if(variant!=15)equal(*legacy,*batched);
 }
 std::puts("PASS 17 raw selector branches, stale metadata cache and recapture on every publication");
 build(*input,1,4,0);nativeOrders[0].global=false;sh->advancedPriority=0;
 // The synthetic actors have zero cost. Zero is a valid custom rank, not
 // the native score's sentinel for a rejected target.
 collectCombatProbes(*input,true);
 check(input->combatCount==1&&(input->combat[0].flags&planner::RetailCandidate),"zero-cost accepted candidate was discarded by custom rank");
 nativeOrders[0].global=true;
 std::puts("PASS Runtime advanced custom comparator retains a legal zero-value target");
 build(*input,1,2,0);
 const int cx=get<int>(targets[1]+0x9C)/256,cy=get<int>(targets[1]+0xA0)/256;
 const auto cell=mapCells[cy*512+cx];
 put<uint32_t>(cell+0x140,0x100);put<uint32_t>(cell+0xE8,0);
 auto offered=retailCellOffer(cx,cy,lastHouse);
 check(offered.known&&offered.id==get<uint32_t>(targets[1]+0x10),"empty upper list hid ground occupant on bridge cell");
 put<uint32_t>(cell+0xE8,targets[0]);offered=retailCellOffer(cx,cy,lastHouse);
 check(offered.known&&offered.id==get<uint32_t>(targets[0]+0x10),"nonempty upper list did not retain native precedence");
 put<uint32_t>(cell+0xE8,1);check(!retailCellOffer(cx,cy,lastHouse).known,"invalid upper list became an empty cell");
 badCellRead=true;check(!retailCellOffer(cx,cy,lastHouse).known,"unreadable cell directory cannot certify an empty ring");badCellRead=false;
 std::puts("PASS native cell offer: upper-list precedence, empty-upper ground fallback and unreadable cells");
 build(*input,128,256,0);*legacy=*input;*batched=*input;std::memcpy(cacheBefore,weaponCache,sizeof weaponCache);
 zeroCounts();legacyCollectCombatProbes(*legacy);auto before=counts();std::memcpy(weaponCache,cacheBefore,sizeof weaponCache);
 zeroCounts();collectCombatProbes(*batched);auto after=counts();equal(*legacy,*batched);
 if(!(before.source==19200&&before.target==35502&&after.source==128&&after.target==161))std::cerr<<"full-budget before="<<before.source<<"/"<<before.target<<" after="<<after.source<<"/"<<after.target<<"\n";check(before.source==19200&&before.target==35502&&after.source==128&&after.target==161,"full pair-budget sample count");
 std::printf("PASS 128 sources x 256 targets: Actor captures %llu+%llu -> %llu+%llu; fresh Weapon reads %llu -> %llu; field reads %llu -> %llu\n",
  (unsigned long long)before.source,(unsigned long long)before.target,(unsigned long long)after.source,(unsigned long long)after.target,
  (unsigned long long)before.fresh,(unsigned long long)after.fresh,(unsigned long long)before.read,(unsigned long long)after.read);
 // Far ground enemies do not participate in an air/ring scan and must
 // not reserve pair budget for every source. Keep the same near candidates.
 *legacy=*input;
 for(int n=legacy->count;n<planner::MaxActors;++n){
  planner::Actor far{};far.id=20000u+uint32_t(n);far.flags=planner::Enemy;
  far.x=far.y=480*256;far.combatFirst=-1;legacy->actors[legacy->count++]=far;
 }
 std::memcpy(weaponCache,cacheBefore,sizeof weaponCache);
 collectCombatProbes(*legacy);
 check(legacy->combatCount==batched->combatCount,"unoffered far roster entries consumed near-target probe budget");
 for(int n=0;n<128;++n)check(legacy->actors[n].combatFirst>=0,"near source starved by far roster count");
 std::puts("PASS sparse 16K actor publication uses actual offered-candidate budget");

 // A dense full-ring scan exceeds the per-pass query budget. No partial
 // winner may be published, and the interrupted source is retried first.
 build(*input,128,300,0);sh->advancedPriority=targetselection::DisableEarlyStopFlag;
 *legacy=*input;collectCombatProbes(*legacy);
 int interrupted=0;
 while(interrupted<128&&legacy->actors[interrupted].combatFirst>=0)++interrupted;
 if(!(interrupted>0&&interrupted<128))std::fprintf(stderr,"dense interrupted index %d\n",interrupted);
 check(interrupted>0&&interrupted<128,"dense scan must hit actual pair budget");
 check(legacy->actors[interrupted].combatFirst==-1,"budget interruption must not look like a completed empty scan");
 *batched=*input;++batched->frame;put<int>(0xA8ED84,batched->frame);
 collectCombatProbes(*batched);
 check(batched->actors[interrupted].combatFirst==0,"round-robin retry must begin with the interrupted source");
 sh->advancedPriority=0;
 std::puts("PASS dense pair-budget exhaustion retains source-atomic retry position");
 // Confirm the actual collector, not just the pure gate, observes the
 // preference identically in each supported game mode.
 for(int mode:{0,3,4,5}){
  build(*input,1,4,0);
  put<int>(0xA8B238,mode);
  for(auto q:targets){put<bool>(q+0x513,true);put<uint8_t>(q+0x41B,1);}
  sh->advancedPriority=0;*legacy=*input;collectCombatProbes(*legacy);
  check(!legacy->combatCount&&legacy->actors[0].combatFirst>=0,"disabled disguise preference produces complete empty scan");
  sh->advancedPriority=targetselection::TargetDisguisedUnitsFlag;*batched=*input;collectCombatProbes(*batched);
  check(batched->combatCount==1&&(batched->combat[0].flags&planner::RetailCandidate),"enabled disguise preference admits winner in every supported mode");
 }
 sh->advancedPriority=0;
 std::puts("PASS capture disguise preference in campaign, skirmish and both supported network modes");
 for(int status: {-1,0,1}){
  build(*input,3,4,0);sh->nativeCombatQueries=1;nativeStatus=status;*legacy=*input;*batched=*input;
  zeroCounts();legacyCollectCombatProbes(*legacy);auto old=counts();zeroCounts();collectCombatProbes(*batched);auto now=counts();equal(*legacy,*batched);
  check(old.native==now.native&&now.source==0&&now.target==(status==1?6:0),"native selector only needs reverse-weapon samples after it accepts a candidate");
 }
 std::puts("PASS native experimental calls, zero/fault status and source-atomic coverage");
 build(*input,3,4,0);sh->nativeCombatQueries=1;*batched=*input;zeroCounts();collectCombatProbes(*batched,true);
 check(nativeCalls==0&&sourceSamples==3&&targetSamples==2,"explicit pure capture scans only the airborne pre-pass before native early-stop");
 std::puts("PASS explicit raw collector stays pure while native configuration is enabled");
 for(int targetChange=0;targetChange<2;++targetChange){
  build(*input,3,4,0);toggleNativeTarget=get<uint32_t>(targets[targetChange?3:1]+0x10);
  if(targetChange)mutationTarget=targets[0];else{mutationType=typeOf(sources[0],kind(sources[0]));mutationWeapon=weapon(1800,true,true);}
  auto memoryBefore=memory;*legacy=*input;*batched=*input;std::memcpy(cacheBefore,weaponCache,sizeof weaponCache);
  legacyCollectCombatProbes(*legacy);memory=memoryBefore;sh->nativeCombatQueries=0;std::memcpy(weaponCache,cacheBefore,sizeof weaponCache);
  collectCombatProbes(*batched);equal(*legacy,*batched);
 }
 std::puts("PASS raw/native/raw transition discards source and target samples after native call");
 build(*input,1,2,0);zeroCounts();for(int n=0;n<2;++n)probeCombatPair(sources[0],targets[n],input->actors[0],input->actors[n+1],0);
 check(sourceSamples==2&&targetSamples==2,"standalone live probe must keep immediate collection");
 std::puts("PASS standalone live admission probe remains uncached");
 // A permanent flyer can be a Unit with no cached Air layer or falling bits.
 build(*input,1,4,2);auto q=targets[2],qt=typeOf(q,2);auto p=sources[0];
 put<bool>(q+0x134,false);put<int>(q+0x94,2);put<bool>(qt+0xD6A,true);
 put<int>(qt+0x9C,0);put<bool>(qt+0xD97,false);put<int>(q+0xA4,0);
 auto a=actor(p,true),b=actor(q,false);check(b.flags&planner::Airborne,"BalloonHover remains airborne even on a stale ground layer");
 a.flags|=planner::FixedWeapon;check(!planner::compatibleTarget(a,b,true),"magnetron must reject BalloonHover");
 check(!planner::compatibleTarget(a,b,false),"ground-only weapon must reject BalloonHover");
 put<bool>(qt+0xD6A,false);put<bool>(qt+0xD94,true);b=actor(q,false);
 check(!(b.flags&planner::Airborne),"grounded JumpJet alone is not airborne");
 check(planner::compatibleTarget(a,b,true),"ground vehicle remains eligible for magnetic acquisition");
 put<int>(q+0x94,3);b=actor(q,false);check(!planner::compatibleTarget(a,b,true),"air layer transition must invalidate magnetic target");
 std::puts("PASS permanent flyer, grounded jumpjet, airborne transition and magnetic target exclusion");
 // Run the real magnetic acquisition branch, not a manufactured probe list.
 build(*input,1,8,2);p=sources[0];q=targets[2];const auto q2=targets[6];
 mapCells.clear();
 for(int i=0;i<2;++i){
  const auto victim=i?q2:q;const auto type=typeOf(victim,2);
  put<bool>(victim+0x134,false);put<int>(victim+0x94,2);put<int>(victim+0xA4,0);
  put<bool>(type+0xD97,false);put<int>(victim+0xAC,5);
  put<int>(victim+0x9C,(33+i)*256+128);put<int>(victim+0xA0,32*256+128);
  const auto c=alloc();put<uint32_t>(c+0xE4,victim);mapCells[32*512+33+i]=c;
  put<double>(type+0x2C0,i?100.0:0.0);
  input->actors[1+(i?6:2)]=actor(victim,false);
  input->actors[1+(i?6:2)].cost=i?10:1000;
 }
 const auto st=typeOf(p,2);put<double>(st+0x2C8,100.0);
 input->actors[0]=actor(p,true);auto&task=nativeOrders[0];
 task.mode=planner::MagnetronMove;task.global=false;task.enhancedAcquisition=false;
 *batched=*input;zeroCounts();collectCombatProbes(*batched,true);
 const uint32_t magProof=planner::RetailCandidate|planner::MagneticCandidate;
 check(batched->actors[0].combatCount==2&&batched->combatCount==2,
       "magnetic acquisition publishes both admitted ring candidates");
 check(batched->combat[0].target==get<uint32_t>(q+0x10)&&
       batched->combat[1].target==get<uint32_t>(q2+0x10),
       "magnetic proof preserves native traversal order");
 for(int i=0;i<2;++i)check((batched->combat[i].flags&magProof)==magProof&&
    batched->combat[i].retailScore>0,"magnetic proof contains accepted native threat score");
 check(batched->combat[0].retailScore!=batched->combat[1].retailScore,
       "magnetic capture uses native threat facts, not cost only");
 check(!nativeCalls,"raw magnetic collector must not call native weapon or threat selection");
 // The production final admission now reads checked ownership and life
 // facts, rather than trusting the fixture's boolean nativeEnemy stub.
 lastHouse=0xA10000;const uint32_t enemy=0xA20000,country=0xA30000;
 put<uint32_t>(p+0x21C,lastHouse);put<uint32_t>(q+0x21C,enemy);put<uint32_t>(q2+0x21C,enemy);
 put<uint32_t>(enemy+0x34,country);put<int>(enemy+0x30,1);
 put<int>(lastHouse+0x5600,-1);put<uint32_t>(lastHouse+0x5788,0);
 auto liveProbe=liveRetailAcquisitionProbe(p,q,lastHouse,RetailProbeNativeMove,false,true);
 check((liveProbe.flags&magProof)==magProof,"magnetic live probe accepts same ground vehicle");
 put<uint32_t>(enemy+0x34,0xC00000);
 check((liveRetailAcquisitionProbe(p,q,lastHouse,RetailProbeNativeMove,false,true).flags&planner::ProbeUnknown)!=0,
       "unreadable target country cannot be evidence for automatic release");
 put<uint32_t>(enemy+0x34,country);
 put<int>(q+0xAC,23);*batched=*input;collectCombatProbes(*batched,true);
 check(batched->combatCount==1&&batched->combat[0].target==get<uint32_t>(q2+0x10),
       "magnetic scan excludes NoThreat mission");
 check(!(liveRetailAcquisitionProbe(p,q,lastHouse,RetailProbeNativeMove,false,true).flags&magProof),
       "magnetic live probe independently rejects NoThreat mission");
 put<int>(q+0xAC,5);put<bool>(typeOf(q,2)+0xD97,true);
 check(!(liveRetailAcquisitionProbe(p,q,lastHouse,RetailProbeNativeMove,false,true).flags&magProof),
       "organic vehicle cannot get magnetic proof");
 put<bool>(typeOf(q,2)+0xD97,false);put<bool>(q+0x134,true);
 check(!(liveRetailAcquisitionProbe(p,q,lastHouse,RetailProbeNativeMove,false,true).flags&magProof),
       "airborne vehicle cannot get magnetic proof");
 put<bool>(q+0x134,false);put<uint32_t>(p+0x2B4,q2);
 input->actors[0]=actor(p,true);task.global=true;task.stance=unitmodes::AreaGuardStance;
 runtimeDirectActions=true;zoneAnswer=1;
 *batched=*input;collectCombatProbes(*batched,true);
 check(batched->combatCount>=1,"magnetic AreaGuard finds a legal target in its native area");
 for(int n=0;n<batched->combatCount;++n)check((batched->combat[n].flags&planner::InNativeArea)!=0,"magnetic AreaGuard admitted a target outside its area");
 put<uint32_t>(p+0x2B4,0);input->actors[0].target=0;
 *batched=*input;collectCombatProbes(*batched,true);
 check(batched->combatCount>=1,"magnetic AreaGuard incorrectly requires a preselected native target");
 zoneDifferent=true;zoneCalls=0;*batched=*input;collectCombatProbes(*batched,true);
 check(!batched->combatCount,"magnetic AreaGuard must respect movement-zone admission");
 std::puts("PASS magnetic Runtime sampling: ordered proof, shared threat gates, ground-only and bounded AreaGuard");
}
'''.replace("@RAW@", raw).replace("@COLLECTOR@", collector).replace("@LEGACY@", legacy)
with tempfile.TemporaryDirectory(prefix="combat-probe-sampling-") as tmp:
    cpp, exe = Path(tmp) / "test.cpp", Path(tmp) / "test"
    cpp.write_text(code)
    subprocess.run(["g++", "-std=c++17", "-O2", "-I", str(root), str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
