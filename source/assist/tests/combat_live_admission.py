"""Run the actual automatic combat order admission over synthetic game memory.

This covers the same functions used by Runtime and the delayed planner. It is
not an executable/game/multiplayer test, and no game-side command is issued.
"""
from pathlib import Path
import subprocess
import tempfile
from tactical_frame_sampling import production, function, SRC

here = Path(__file__).resolve().parent
prefix = (here / "tactical_frame_sampling.cpp").read_text().split('#include "tactical_frame_production.h"')[0]
routes, scope, roster, _ = production()
orders = (SRC / "external_orders_bridge.h").read_text()
native = (SRC / "native_orders_bridge.h").read_text()
helpers = "\n".join([
    function(native, "static bool effectiveGlobalOrder("),
    function(orders, "static bool antiTheftCurrentTargetUsable("),
    function(orders, "static bool externalOrderValid("),
])
fixture = r'''
static unsigned checks=0;
static void require(bool ok,const char*why){
 ++checks;if(!ok){std::fprintf(stderr,"FAIL %s\n",why);std::exit(1);}
}
static uint32_t combatType(){
 auto t=alloc();set<bool>(t+0x231,true);set<bool>(t+0xD3A,true);
 set<bool>(t+0xD38,true);set<int>(t+0x684,-1);set<int>(t+0x68,100);
 set<int>(t+0x670,10);return t;
}
static uint32_t combatActor(uint32_t type,uint32_t id,uint32_t house,int x,int y){
 auto p=alloc();set<uint32_t>(p,0x7F5C70);set<uint32_t>(p+0x6C4,type);
 set<uint32_t>(p+0x10,id);set<uint32_t>(p+0x21C,house);
 set<int>(p+0x6C,100);set<int>(p+0x70,100);set<bool>(p+0x74,true);
 set<bool>(p+0x90,true);set<bool>(p+0x3D5,true);set<int>(p+0x9C,x);
 set<int>(p+0xA0,y);set<int>(p+0xAC,5);set<int>(p+0xB4,-1);
 worldObjects.add(p,id);return p;
}
int main(){
 sh=new Shared{};sh->flags=AdvancedInput;sh->advancedRangeCells=4;
 snap.nativeHookStatus=snap.commandStatus=1;snap.match=match;snap.frame=100;
 set<int>(0xA8ED84,100);set<int>(0xA8B238,3);
 const uint32_t enemy=0x30000,country=0x40000;
 set<uint32_t>(enemy+0x34,country);set<int>(enemy+0x30,1);
 set<int>(lastHouse+0x5600,-1);
 const auto st=combatType(),tt=combatType();
 const auto weapon=alloc(),projectile=alloc(),warhead=alloc();
 set<uint32_t>(st+0x898,weapon);set<uint32_t>(weapon+0xA0,projectile);
 set<uint32_t>(weapon+0xAC,warhead);set<int>(weapon+0xB4,1024);
 set<int>(weapon+0x9C,3);set<bool>(projectile+0x2A5,true);
 for(int i=0;i<11;++i)set<double>(warhead+0xA0+8*i,1.);
 const auto p=combatActor(st,20,lastHouse,8192,8192),
            q=combatActor(tt,30,enemy,8704,8192);
 nativeCount=1;auto&task=nativeOrders[0];task.id=20;task.p=p;
 task.mode=planner::OrdinaryMove;
 planner::Order shot{};shot.unit=20;shot.target=30;shot.mission=1;shot.purpose=planner::CombatOrder;
 require(externalOrderValid(shot,lastHouse),"positive in-range accepted threat");
 // The same capture/delivery gate is used in every admitted session.
 set<uint8_t>(q+0x513,1);set<uint8_t>(q+0x41B,1);set<int>(q+0x1EC,1);
 for(int mode:{0,3,4,5}){
  set<int>(0xA8B238,mode);
  sh->advancedPriority=0;set<bool>(st+0xD31,false);
  require(!externalOrderValid(shot,lastHouse),"default: AI-only blink is not a human detector");
  set<bool>(st+0xD31,true);
  require(externalOrderValid(shot,lastHouse),"native detector accepts disguise");
  set<bool>(st+0xD31,false);
  sh->advancedPriority=targetselection::TargetDisguisedUnitsFlag;
  require(externalOrderValid(shot,lastHouse),"explicit disguise preference in an admitted session");
  set<bool>(tt+0x231,false);
  require(!externalOrderValid(shot,lastHouse),"disguise preference cannot bypass LegalTarget");
  set<bool>(tt+0x231,true);set<int>(q+0x220,2);
  require(!externalOrderValid(shot,lastHouse),"disguise preference cannot reveal undetected cloak");
  set<int>(q+0x220,0);set<int>(q+0xAC,23);
  require(!externalOrderValid(shot,lastHouse),"disguise preference cannot bypass NoThreat mission");
  set<int>(q+0xAC,5);
  sh->advancedPriority=0;
  require(!externalOrderValid(shot,lastHouse),"disabling preference revalidates prior candidate");
 }
 set<int>(0xA8B238,3);set<int>(q+0x1EC,0);set<uint8_t>(q+0x513,0);
 require(externalOrderValid(shot,lastHouse),"native disguise ended");
 // Same building, same selected weapon: eligibility is independent of mode.
 set<uint32_t>(q,0x7E3EBC);set<uint32_t>(q+0x520,tt);
 set<uint32_t>(tt+0x898,weapon);set<uint8_t>(q+0x41B,1);
 for(int mode:{0,3,4,5}){
  set<int>(0xA8B238,mode);set<int>(tt+0x670,0);
  require(!externalOrderValid(shot,lastHouse),"armed zero-threat building");
  set<int>(tt+0x670,30);
  require(externalOrderValid(shot,lastHouse),"armed positive-threat building");
  set<uint32_t>(tt+0x898,0);
  require(!externalOrderValid(shot,lastHouse),"unarmed positive-threat building");
  set<uint32_t>(tt+0x898,weapon);
 }
 set<int>(0xA8B238,3);set<int>(tt+0x670,10);
 set<uint32_t>(tt+0x898,0);set<uint32_t>(q,0x7F5C70);
 set<int>(q+0xAC,23);
 require(!externalOrderValid(shot,lastHouse),"NoThreat mission changed after capture");
 set<int>(q+0xAC,5);set<bool>(q+0x3D5,false);
 require(!externalOrderValid(shot,lastHouse),"candidate left playfield after capture");
 set<bool>(q+0x3D5,true);set<bool>(tt+0x231,false);
 require(!externalOrderValid(shot,lastHouse),"LegalTarget changed after capture");
 set<bool>(tt+0x231,true);set<int>(q+0x220,2);
 require(!externalOrderValid(shot,lastHouse),"undetected cloak changed after capture");
 set<int>(q+0x220,0);shot.token=1;
 require(!externalOrderValid(shot,lastHouse),"new manual revision protects the target");
 shot.token=0;
 // A shot which began between planning and enqueue is preserved even when
 // the current object is not the preferred candidate in the new scan.
 const auto old=combatActor(tt,31,enemy,8448,8192);
 set<uint32_t>(p+0x2B4,old);set<int>(p+0x3B8,1);set<int>(p+0xAC,1);
 require(!externalOrderValid(shot,lastHouse),"new native burst cannot be overwritten");
 set<int>(p+0x3B8,0);set<uint32_t>(p+0x2B4,0);set<int>(p+0xAC,5);
 require(externalOrderValid(shot,lastHouse),"retarget after completed burst");
 set<int>(q+0x9C,8192+1536);
 require(!externalOrderValid(shot,lastHouse),"attack may not use acquisition padding as firing range");
 planner::Order move{};move.unit=20;move.mission=2;move.purpose=planner::CombatOrder;
 move.pursuit=30;move.destinationTag=11;move.destination=32*1000+38;
 const uint32_t cells=0x400000,cell=alloc();
 set<uint32_t>(0x87F7E8+316,cells);set<int>(0x87F7E8+320,512*512);
 set<uint32_t>(cells+(32*512+38)*4,cell);
 require(externalOrderValid(move,lastHouse),"live advanced pursuit accepts an admitted out-of-range threat");
 set<int>(q+0xAC,23);
 require(!externalOrderValid(move,lastHouse),"pursuit may not bypass threat eligibility");
 set<int>(q+0xAC,5);sh->advancedRangeCells=0;
 require(!externalOrderValid(move,lastHouse),"pursuit must honor source-specific padding");
 // Exercise the exact same live gate in magnetic mode, including changes
 // between publication and delivery. The prior sample is not permission.
 sh->flags=AdvancedInput|MagnetronInput;sh->magnetronGlobal=1;sh->advancedRangeCells=4;
 task.mode=planner::MagnetronMove;shot.purpose=planner::MagnetronOrder;
 set<bool>(weapon+0x15C,true);set<bool>(warhead+0x15B,true);
 std::memset(weaponCache,0,sizeof weaponCache);
 set<int>(q+0x9C,8704);
 require(externalOrderValid(shot,lastHouse),"magnetic positive in-range ground target");
 set<int>(q+0xAC,23);
 require(!externalOrderValid(shot,lastHouse),"magnetic NoThreat mission changed after capture");
 set<int>(q+0xAC,5);set<bool>(tt+0xD97,true);
 require(!externalOrderValid(shot,lastHouse),"magnetic organic target rejected");
 set<bool>(tt+0xD97,false);set<bool>(q+0x134,true);
 require(!externalOrderValid(shot,lastHouse),"magnetic airborne target rejected");
 set<bool>(q+0x134,false);set<uint32_t>(q+0x2B0,old);
 require(!externalOrderValid(shot,lastHouse),"magnetic attached target rejected");
 set<uint32_t>(q+0x2B0,0);set<bool>(weapon+0x15C,false);set<bool>(warhead+0x15B,false);
 std::memset(weaponCache,0,sizeof weaponCache);
 require(!externalOrderValid(shot,lastHouse),"ordinary weapon cannot authorize a magnetic Attack");
 set<bool>(weapon+0x15C,true);set<bool>(warhead+0x15B,true);
 std::memset(weaponCache,0,sizeof weaponCache);
 set<int>(q+0x9C,8192+1536);move.purpose=planner::MagnetronOrder;
 require(externalOrderValid(shot,lastHouse),"direct magnetic attack may approach an admitted threat");
 require(externalOrderValid(move,lastHouse),"direct magnetic pursuit retains route proof");
 set<int>(q+0xAC,23);
 require(!externalOrderValid(move,lastHouse),"magnetic pursuit cannot bypass NoThreat");
 set<int>(q+0xAC,5);task.global=true;task.stance=unitmodes::GuardStance;
 require(!externalOrderValid(shot,lastHouse)&&!externalOrderValid(move,lastHouse),
         "magnetic Guard never chases out of weapon range");
 set<int>(q+0x9C,8704);
 require(externalOrderValid(shot,lastHouse),"magnetic Guard accepts a valid in-range threat");
 task.manualFirstID=30;task.manualFirstPointer=q;
 require(!externalOrderValid(shot,lastHouse),"manual first magnetic shot protected at delivery");
 task.manualFirstID=task.manualFirstPointer=0;set<uint32_t>(p+0x2B4,old);
 require(!externalOrderValid(shot,lastHouse),"unclassified native target protected at delivery");
 set<uint8_t>(p+0x50C,1);
 require(externalOrderValid(shot,lastHouse),"positively identified native auto target may be replaced");
 // Manually changing a target or route is never part of this automatic gate.
 require(!nativeCalls&&!submissions,"admission must not issue a native command or selector call");
 std::printf("PASS automatic live attack/pursuit admission: %u checks\n",checks);
}
'''
with tempfile.TemporaryDirectory(prefix="combat-live-admission-") as tmp:
    out=Path(tmp)
    (out/"sample_scope_production.h").write_text(scope)
    (out/"native_roster_production.h").write_text(roster)
    cpp=out/"combat-live.cpp"
    cpp.write_text(prefix+"\n"+routes+"\n"+helpers+"\n"+fixture)
    exe=out/"combat-live"
    subprocess.run(["g++","-std=c++17","-O2","-UNDEBUG","-I",str(out),"-I",str(SRC),str(cpp),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
