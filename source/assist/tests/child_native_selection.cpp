#include "../source/additional_settings.h"
#include "../source/protocol.h"
#include "../source/type_hotkey.h"
#include "../source/unit_task_arbiter.h"
#include "../source/execution_proof.h"
#include "../source/weapon_policy.h"
#include "../../shared/source/command_cursor_hint.h"
#include "../../shared/source/native_viewport_projection.h"
#include "../../external_reader/source/main_viewport.h"
#include <cassert>
#include <cstring>
#include <map>
#include <memory>
#include <vector>

using namespace assist;
using DWORD=uint32_t;
struct POINT {int x,y;};
struct RECT {int left,top,right,bottom;};
struct Vec {uint32_t vt,items;int capacity;uint32_t flags;int count,step;};
constexpr int VK_LBUTTON=1,VK_RBUTTON=2,VK_SHIFT=16,VK_CONTROL=17,VK_MENU=18;
constexpr uint32_t house=0x20000,parent=0x30000,plane=0x40000,planeType=0x50000;
constexpr uint32_t enemy=0x60000,secondEnemy=0x70000,regular=0x80000,cell=0x90000;
constexpr uint32_t selectionItems=0xA0000,tactical=0xB0000,options=0xC0000,enemyHouse=0xD0000;
constexpr uint32_t planeID=11,enemyID=23,destination=6005;
constexpr DWORD pid=77;
static const auto storage=std::make_unique<Shared>();
static auto* const sh=storage.get();
static auto* const shared=sh;
static AdditionalSettings extra;
static Snapshot snap{};
static uint32_t match=8,lastHouse=house,now=1000;
static int frame=50;
static POINT screen{150,165};
static uint32_t clicked=0,pointerCell=0,pointerTarget=0,pointerTargetID=0;
static int pointerGroundZ=0;
static bool rosterReady=true,candidateReady=false,localRosterReady=false;
static std::map<uint32_t,uint8_t> memory;
static std::map<uint32_t,uint32_t> roster;
static executionproof::LocalPair localExecutionPair;

static bool readLiveWorld(uint32_t address,void* output,size_t size){
 auto* bytes=static_cast<uint8_t*>(output);
 for(size_t n=0;n<size;++n){
  auto entry=memory.find(address+uint32_t(n));
  if(entry==memory.end())return false;
  bytes[n]=entry->second;
 }
 return true;
}
template<class T>static T get(uint32_t address){
 T value{};
 assert(readLiveWorld(address,&value,sizeof value));
 return value;
}
template<class T>static void put(uint32_t address,T value){
 const auto* bytes=reinterpret_cast<const uint8_t*>(&value);
 for(size_t n=0;n<sizeof value;++n)memory[address+uint32_t(n)]=bytes[n];
}
static uint32_t worldByID(uint32_t id){
 const auto entry=roster.find(id);
 if(localExecutionPair.active()&&!rosterReady)return localExecutionPair.pointer(id);
 return (rosterReady||candidateReady)&&entry!=roster.end()?entry->second:0;
}
static struct {
 uint32_t byId(uint32_t id) const {return worldByID(id);}
 bool contains(uint32_t p) const {return worldByID(get<uint32_t>(p+0x10))==p;}
} worldObjects;
static struct {uint32_t get(uint32_t) const {return 2;}} manualVersions;
static Vec vec(uint32_t address){return get<Vec>(address);}
static uint32_t item(Vec list,int index){return get<uint32_t>(list.items+uint32_t(index)*4);}
static bool live(uint32_t p){return p&&get<int>(p+0x6C)>0&&get<uint8_t>(p+0x74)&&!get<uint8_t>(p+0x81)&&get<uint8_t>(p+0x90);}
static bool own(uint32_t p,uint32_t owner){return live(p)&&get<uint32_t>(p+0x21C)==owner;}
static int kind(uint32_t p){
 const auto vt=get<uint32_t>(p);
 return vt==0x7E22A4?0:vt==0x7F5C70?2:-1;
}
static uint32_t typeOf(uint32_t p,int){return get<uint32_t>(p+0x6C4);}
static bool nativeEnemy(uint32_t p,uint32_t owner){return live(p)&&get<uint32_t>(p+0x21C)!=owner;}
static uint32_t readMapCell(int x,int y){return x==5&&y==6?cell:0;}
static void rawCombatInfo(uint32_t p,uint32_t,int k,planner::Actor&a,bool attacker,bool=false){
 a.kind=k;a.armor=0;
 if(get<uint8_t>(p+0x134))a.flags|=planner::Airborne;
 if(attacker){auto&w=a.weapons[0];w.range=3*256;w.armorMask=w.selectMask=1;w.flags=planner::GroundWeapon;}
}
template<class R,class... Args>static R call(uint32_t,uint32_t,Args...){return R{};}
static void MemoryBarrier(){}
static void InterlockedIncrement(volatile long* seq){++*seq;}
static bool privateOutActive(){return false;}
static bool nativeReady(){return true;}
static bool simulationReady(){return true;}
static bool commandRosterReady(){return rosterReady;}
static bool candidateRosterReady(){return candidateReady;}
static bool localRosterProves(uint32_t pointer){if(!localRosterReady&&!candidateReady)return false;for(const auto&row:roster)if(row.second==pointer)return true;return false;}
static bool nativeSidebarUIHit(int x,int){return x>=640;}
static bool nativeDependencyReady(uint32_t){return true;}
static bool nativeViewTransform(nativeviewportprojection::Transform& view){
 view={{0,0,640,560},{0,0,640,560},7,false};
 return true;
}
static bool nativeViewTransformUnchanged(const nativeviewportprojection::Transform&){return true;}
static DWORD sampleClock(Shared*){return now;}
static bool pointerLocation(const pointerinput::Intent&,bool*,bool){
 pointerCell=destination;pointerTarget=clicked;
 pointerTargetID=clicked?get<uint32_t>(clicked+0x10):0;
 return true;
}
namespace featurediag {constexpr uint32_t LogBit=1;}
static struct {uint32_t allocateSerial(){return 1;}} missionObserver;
static void recordReceipt(const gateway::Receipt&){++snap.receiptWrite;}
static bool outgoingRoom(){return true;}
enum class OrderAuthority { Local };
struct Mission {uint32_t id;int mission;uint32_t target,cell;};
static std::vector<Mission> submitted;
static bool nativeMission(uint32_t owner,uint32_t id,int mission,uint32_t target,uint32_t cell,
                          int,int,int,taskarbiter::Owner,void*,int,OrderAuthority,bool,bool,bool,const executionproof::Ticket*proof=nullptr){
 assert(owner==house);
 if(proof){assert(localExecutionPair.active());
  assert(executionproof::verify(*proof,{match,house,now},worldByID,[](uint32_t id){return manualVersions.get(id);},own)==executionproof::Failure::None);}
 submitted.push_back({id,mission,target,cell});
 return true;
}
static int voices=0;
static void inputFeedback(uint32_t,uint32_t,bool){++voices;}
static void unselect(){
 auto v=vec(0xA8ECB8);for(int n=0;n<v.count;++n)put<uint8_t>(item(v,n)+0x83,0);
 v.count=0;put(0xA8ECB8,v);
}
static bool selection(uint32_t p){
 auto v=vec(0xA8ECB8);for(int n=0;n<v.count;++n)if(item(v,n)==p)return true;
 if(v.count>=v.capacity)return false;
 put(v.items+uint32_t(v.count++)*4,p);put(0xA8ECB8,v);put<uint8_t>(p+0x83,1);return true;
}
#include "../source/child_control_bridge.h"

static int game=1;
static DWORD GetTickCount(){return now;}
static uint32_t commandMatch(){return match;}
static bool GetCursorPos(POINT* at){*at=screen;return true;}
static bool GetClientRect(int,RECT* rect){*rect={0,0,800,600};return true;}
static int WindowFromPoint(POINT){return game;}
static void GetWindowThreadProcessId(int,DWORD* owner){*owner=pid;}
static bool ScreenToClient(int,POINT*){return true;}
namespace nativeviewhost {
using Transform=nativeviewportprojection::Transform;
static bool stable(Shared*,const Transform&view){Transform current;return nativeViewTransform(current)&&view==current;}
}
namespace worldframe {
struct ViewportFrame {external::mainview::View view{};external::display::State display{};};
}
static struct {
 bool displayViewport(uint32_t epoch,worldframe::ViewportFrame&out){
  if(epoch!=match)return false;
  out.display.readable=true;out.display.tactical=1;
  out.view.scenario=options;out.view.house=house;out.view.tactical=tactical;out.view.frame=frame;
  out.view.screenW=800;out.view.screenH=600;out.view.width=640;out.view.height=560;
  return nativeViewTransform(out.view.transform);
 }
} externalReader;
#include "../source/child_cursor_host.h"

static void actor(uint32_t p,uint32_t id,uint32_t vt,uint32_t owner){
 for(unsigned offset=0;offset<0x700;offset+=4)put(p+offset,0u);
 roster[id]=p;
 put(p,vt);put(p+0x10,id);put(p+0x21C,owner);put(p+0x6C,100);
 put<uint8_t>(p+0x74,1);put<uint8_t>(p+0x90,1);put(p+0xB4,-1);
}
static void selectNative(int count){
 put(selectionItems,regular);put(selectionItems+4,plane);
 put<uint8_t>(regular+0x83,count>=1);put<uint8_t>(plane+0x83,count>=2);
 put(0xA8ECB8,Vec{0,selectionItems,2,0,count,0});
}
static commandcursor::Mode hover(uint32_t target){
 clicked=target;
 uint8_t keys[256]{};
 now+=40; ++screen.x;
 commandcursor::clear();
 serviceChildCursor(keys);
 childCursorPreview(house,frame,now);
 if(!serviceChildCursor(keys))commandcursor::clear();
 return commandcursor::read(pid,now).mode;
}
static int order(uint32_t target,bool native,uint32_t pointer=plane){
 clicked=target;
 sh->pointer.resolvedCell=sh->pointer.resolvedTarget=0;
 pointerinput::Intent intent{};
 intent.match=match;intent.house=house;intent.tick=now;intent.frame=frame;
 sh->pointerViewportGeneration=7;
 intent.operation=pointerinput::ChildBox;intent.bindings=pointerinput::ChildNativeClick;
 intent.x=screen.x;intent.y=screen.y;intent.width=800;intent.height=600;
 intent.sources[0]={uint32_t(intent.x),uint32_t(intent.y)};
 if(native){intent.count=2;intent.sources[0]={15,regular};intent.sources[1]={planeID,pointer};}
 return childControlPointer(intent,frame,now);
}
static void dispatch(){
 const size_t before=submitted.size();
 childControlTick(house,frame,true);
 assert(submitted.size()==before+1);
 childControlTick(house,frame++,true);
 assert(submitted.size()==before+1);
}
int main(){
 actor(parent,10,0x7F5C70,house);actor(plane,planeID,0x7E22A4,house);
 actor(regular,15,0x7F5C70,house);actor(enemy,enemyID,0x7F5C70,enemyHouse);
 actor(secondEnemy,24,0x7F5C70,enemyHouse);
 put(plane+0x2D4,parent);put(plane+0x6C4,planeType);put(plane+0x2FC,1);
 put(enemy+0x6C4,planeType);put(enemy+0x9C,5*256+128);put(enemy+0xA0,6*256+128);
 put(plane+0x9C,4*256+128);put(plane+0xA0,6*256+128);
 const char typeName[23]="HORNET";
 for(unsigned n=0;n<sizeof typeName;++n)put<uint8_t>(planeType+0x24+n,typeName[n]);
 put<uint8_t>(planeType+0xD54,1);put(planeType+0x684,1);
 put(0xA83D4C,house);put(0xA8ED84,frame);put(0x887324,tactical);
 put(tactical+0xB0,0);put(tactical+0xB4,0);put(0x8A00A4,800);put(0x8A00A8,600);
 put(0xA8B230,options);put<uint8_t>(options+1,0);put<uint8_t>(cell+0x12C,0x10);
 put<uint64_t>(cell+0xE4,0);put(0xA8EC78,Vec{});
 put(0x87F7E8+0x11B0,0u);put<uint8_t>(0x87F7E8+0x11B4,0);
 put(selectionItems,regular);put(selectionItems+4,plane);
 sh->foreground=1;sh->pointerPolicy.match=match;sh->pointerPolicy.enabled=1;
 sh->pointerPolicy.bindings.enabled=pointerinput::ChildControlEnabled;
 extra.childControlExperiment=true;
 selectNative(2);

 // Preview does not need a world roster or the Toolbox selection.
 rosterReady=false;
 assert(hover(enemy)==commandcursor::ChildAttack);
 assert(commandcursor::matchesChild(commandcursor::read(pid,now),21,screen.x,screen.y));
 assert(hover(0)==commandcursor::ChildMove);
 rosterReady=true;
 selectNative(0); // The native release cleared the engine selection.
 assert(order(enemy,true)==1&&sh->pointer.resolvedTarget==enemyID);
 dispatch();
 assert(submitted.back().id==planeID&&submitted.back().mission==1&&submitted.back().target==enemyID);
 assert(childCurrentSelection().count==0&&voices==0);
 assert(order(0,true)==1&&sh->pointer.resolvedCell==destination);
 dispatch();
 assert(submitted.back().id==planeID&&submitted.back().mission==2&&submitted.back().cell==destination);
 assert(childCurrentSelection().count==0&&voices==0);

 selectNative(2);
 put(cell+0xE4,enemy);
 assert(hover(0)==commandcursor::ChildAttack);
 assert(order(0,true)==1&&sh->pointer.resolvedTarget==enemyID);
 put(cell+0xE8,secondEnemy);
 assert(hover(enemy)==commandcursor::ChildAttack);
 assert(order(0,true)==1&&sh->pointer.resolvedTarget==enemyID);
 childAttackHover={};
 assert(hover(0)==commandcursor::None);
 assert(order(0,true)<0&&sh->pointer.resolvedCell==0);
 put<uint64_t>(cell+0xE4,0);
 childTasks.clear();
 assert(order(enemy,true,regular)<=0&&childTasks.count==0);

 selectNative(1); // A regular native selection cannot acquire a child lease.
 assert(hover(enemy)==commandcursor::None);
 assert(order(enemy,false)<=0&&childTasks.count==0);
 assert(order(plane,false)==1&&childCurrentSelection().count==1);
 assert(get<uint8_t>(plane+0x83)&&!get<uint8_t>(regular+0x83));
 assert(vec(0xA8ECB8).count==1&&item(vec(0xA8ECB8),0)==plane);
 assert(hover(enemy)==commandcursor::ChildAttack);
 pointerinput::Intent point{};point.match=match;point.house=house;point.frame=frame;point.tick=now;point.x=screen.x;point.y=screen.y;
 // A pure native selection owns the attack before vanilla can select the enemy.
 // Registration must not touch the Host's live mailbox or CurrentObjects.
 clicked=enemy;const auto oldTarget=sh->pointer.resolvedTarget;
 assert(childNativeAttackAt(point,frame)&&childVoicePending);
 assert(sh->pointer.resolvedTarget==oldTarget&&vec(0xA8ECB8).count==1&&item(vec(0xA8ECB8),0)==plane);
 assert(!get<uint8_t>(enemy+0x83));
 // Ground-only child must neither advertise nor register a new attack on a flyer.
 put<uint8_t>(enemy+0x134,1);assert(hover(enemy)!=commandcursor::ChildAttack);
 clicked=enemy;assert(!childNativeAttackAt(point,frame));
 childControlTick(house,frame++,true);assert(!childTasks.count); // target became airborne
 put<uint8_t>(enemy+0x134,0);assert(hover(enemy)==commandcursor::ChildAttack);
 clicked=0;assert(!childNativeAttackAt(point,frame)); // native ground/drag remains native
 clicked=enemy;selectNative(2);assert(!childNativeAttackAt(point,frame)); // mixed selection remains native
 selectNative(0);assert(selection(plane));
 // An out-of-range enemy still gets Attack feedback and a target lease.
 // Reaching weapon range changes the delivery phase without another click.
 put(plane+0x9C,1*256+128);
 assert(hover(enemy)==commandcursor::ChildAttack);
 clicked=enemy;assert(childNativeAttackAt(point,frame));
 dispatch();
 assert(submitted.back().mission==2&&submitted.back().cell==destination);
 put(plane+0x9C,4*256+128);
 dispatch();
 assert(submitted.back().mission==1&&submitted.back().target==enemyID);
 put(plane+0xAC,1);put(plane+0x2B4,enemy);put(plane+0xB4,2);
 const auto count=submitted.size();
 childControlTick(house,frame++,true);
 assert(submitted.size()==count&&childTasks.count==1);
 // Native deselection leaves the running order intact, and a later native
 // selection can reuse it without rebuilding a shadow cohort.
 unselect();assert(!childCurrentSelection().count&&childTasks.count==1);
 assert(selection(plane));assert(childCurrentSelection().count==1&&childTasks.count==1);
 // A fresh explicit child lease may continue from a sealed candidate when
 // the exact global roster is unavailable. No new selection is admitted.
 childTasks.clear();put(plane+0xAC,0);put(plane+0xB4,-1);put(plane+0x2B4,0u);
 assert(order(enemy,true)==1);++frame;
 rosterReady=false;candidateReady=false;localRosterReady=true;const auto beforeCandidate=submitted.size();
 roster.erase(10);childControlTick(house,frame++,false);
 assert(submitted.size()==beforeCandidate&&childTasks.count==1);
 roster[10]=parent;childControlTick(house,frame++,false);
 assert(submitted.size()==beforeCandidate+1&&submitted.back().target==enemyID&&childTasks.count==1&&!localExecutionPair.active());
 rosterReady=true;candidateReady=false;localRosterReady=false;
 std::puts("PASS native selection ownership, synchronous pure-child attack, native mixed/ground fallthrough and persistent task after deselection");

}
