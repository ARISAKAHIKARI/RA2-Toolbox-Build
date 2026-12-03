"""Actual MO bridge with bounded synthetic world and serialized event gateway.
Reuses the existing formation boundary fixture; never loads or controls a game.
"""
from pathlib import Path
import argparse, ast, json, os, subprocess, tempfile
HERE=Path(__file__).resolve().parent
def source():
    tree=ast.parse((HERE/'formation_quick_bridge_test.py').read_text(encoding='utf-8'))
    text=next(ast.literal_eval(n.value) for n in tree.body if isinstance(n,ast.Assign) and any(isinstance(t,ast.Name) and t.id=='fixture' for t in n.targets))
    text=text[:text.index('int main(){')]
    text=text.replace('using namespace assist;', '#include "constructor_adapter.h"\nusing namespace assist;\nstatic bool validateMoSubmission(const intent::EventOrder&,bool=true);')
    text=text.replace('static bool read(uint32_t p,void*out,size_t n){if(size_t(p)+n>memory.size())return false;',r'''
static uint32_t failAt=0,sampleMissing=0,sampleAddress=0,sampleValue=0;
static bool sampleAvailable=true,sampleActive=false,sampleComplete=true;
static bool read(uint32_t p,void*out,size_t n){
 const uint32_t missing=sampleActive&&sampleMissing?sampleMissing:failAt;
 if(p<0x10000||size_t(p)+n>memory.size()||(missing>=p&&missing<uint64_t(p)+n)){if(sampleActive)sampleComplete=false;return false;}
 if(sampleActive&&p==sampleAddress&&n==sizeof sampleValue){memcpy(out,&sampleValue,n);return true;}
''')
    text=text.replace('template<class T>static T get(uint32_t p){assert(size_t(p)+sizeof(T)<=memory.size());T value{};std::memcpy(&value,memory.data()+p,sizeof value);return value;}',
                      'static bool read(uint32_t,void*,size_t);template<class T>static T get(uint32_t p){T value{};read(p,&value,sizeof value);return value;}')
    text=text.replace('struct Vec{int count=0;};static Vec vec(uint32_t p){assert(p==0xA8ECB8);return {int(selected.size())};}',
                      'struct Vec{int count=0;uint32_t items=0;};static Vec vec(uint32_t p){assert(p==0xA8ECB8);constexpr uint32_t items=0x110000;for(size_t i=0;i<selected.size();++i)put(items+uint32_t(i)*4,selected[i]);return {int(selected.size()),items};}')
    text=text.replace('uint32_t get(uint32_t id){return tokens[id];}', 'bool trackable(uint32_t id){return id!=0;}uint32_t get(uint32_t id){return tokens[id];}')
    text=text.replace('static int kind(uint32_t p){return worldObjects.contains(p)?1:0;}',
                      'static std::map<uint32_t,int> kinds;static int kind(uint32_t p){return kinds.count(p)?kinds[p]:(worldObjects.contains(p)?1:0);}')
    text=text.replace(' selected=actors;resetFormation();', ''' constexpr uint32_t cells=0xB00000;
 put(0x87F924,cells);put(0x87F928,512*512);
 for(int y=10;y<61;++y)for(int x=10;x<61;++x)put(cells+(y*512+x)*4,readMapCell(x,y));
 selected=actors;resetFormation();''')
    text=text.replace('static void cancelNative(uint32_t p)', 'static void cancelNative(uint32_t p,bool=false)')
    text=text.replace('uint32_t moFeatures=0;', 'volatile long moOrdersPreviewSeq=0;moorders::Preview moOrdersPreview;uint32_t moOrderStatus=0,moOrderAccepted=0,moOrderRejected=0;uint32_t moFeatures=0;')
    text=text.replace('enum class Owner{Formation}', 'enum class Owner{Formation,Generic}')
    start=text.index('static bool nativeMission(');end=text.index('static void inputFeedback',start)
    text=text[:start]+r'''
#include "../../shared/source/runtime_seh_scope.h"
// Native SEH is a boundary double here; the production scope adapter and MO
// submission/cleanup callbacks execute unchanged, without simulating faults.
extern "C" void RuntimeScopedCall(void*context,void(*body)(void*),void(*cleanup)(void*)){body(context);cleanup(context);}
enum class OrderAuthority{Local};
static struct {int frame=-1;std::map<uint32_t,int>issued;void begin(uint32_t,int f){if(frame!=f){frame=f;issued.clear();}}bool canIssue(uint32_t id,uint32_t){return !issued.count(id);}void record(uint32_t id,uint32_t,taskarbiter::Owner){issued[id]=1;}}actorFrameArbiter;
static struct {bool allowed=true;bool canIssue(uint32_t,int,uint32_t,uint32_t,uint32_t,taskarbiter::Owner){return allowed;}}actorLeaseArbiter;
static std::vector<intent::EventOrder> events;
static bool submitConstructed(const intent::EventOrder&o){if(!validateMoSubmission(o)||constructors::admit(o)!=constructors::Verdict::Ready)return false;events.push_back(o);return true;}
static bool nativeMission(uint32_t house,uint32_t id,int mission,uint32_t target,uint32_t cell,int targetKind,int extra1=0,int extra2=0,taskarbiter::Owner owner=taskarbiter::Owner::Generic,void*receipt=nullptr,int tag=-1,OrderAuthority=OrderAuthority::Local,bool append=false,bool cooperativeTakeover=false,bool forceConstructed=false){
 actorFrameArbiter.begin(match,snap.frame);if(!actorFrameArbiter.canIssue(id,manualVersions.get(id)))return false;
 auto order=intent::mega(get<int>(house+0x30),id,mission,target,tag>=0?uint8_t(tag):uint8_t(target?0x34:0),cell,uint8_t(targetKind),extra1,uint8_t(extra2));order.appendWaypoint=append;
 if(!submitConstructed(order))return false;actorFrameArbiter.record(id,manualVersions.get(id),owner);commands.push_back({id,cell});return true;
}
''' +text[end:]
    text+=r'''
static bool nativeReady(){return simulationReady();}static bool stickyOwns(uint32_t){return false;}
static bool nativeEnemy(uint32_t p,uint32_t h){return get<uint32_t>(p+0x21C)!=h;}
static bool GuardedEnterAction(uint32_t,uint32_t,uint32_t,unsigned*out){*out=5;return true;}
namespace external {struct EntryCapacity{int occupants=0,maximum=0,used=0;};}
static struct EntryView{
 bool entryCompatible(uint32_t,uint32_t,uint32_t,const external::EntryCapacity* =nullptr){return false;}
 external::EntryCapacity capacity(uint32_t){return {};}
 int entrySlots(uint32_t,const external::EntryCapacity&){return 1;}
 uint32_t entryDestination(uint32_t){return 0;}
}clickView;
#include "cooperative_types.h"
#include "autoload.h"
struct EnterReservation{uint32_t id,target,type,token;DWORD queuedAt;int slots;};
static EnterReservation entryReservations[cooperative::MaxSources];static int entryReservationCount=0;
static loading::EntryReservationRows<cooperative::MaxSources> entryReservationIndex;
static loading::Ledger<> loadLedger;
static int entryReserved(uint32_t,uint32_t,uint32_t,bool* =nullptr,const external::EntryCapacity* =nullptr){return 0;}
static bool IsWindow(HWND h){return h==1;}static int posted=0;static bool PostMessageW(HWND,UINT,WPARAM,LPARAM){++posted;return true;}
struct ObservationReadScope {
 ObservationReadScope(){assert(!sampleActive);sampleActive=sampleAvailable;sampleComplete=sampleActive;}
 ~ObservationReadScope(){sampleActive=false;}
 explicit operator bool()const{return sampleActive;}
 bool complete()const{return sampleComplete;}
};
static bool runtimeDirectActions=true;
static bool sampledRosterAvailable=true;
static uint32_t sampledAreaRevision=0;
static const auto* sampledObjectIndex(){return sampledRosterAvailable?&worldObjects:nullptr;}
static bool areaSampleCovers(uint32_t revision){return sampledAreaRevision==revision;}
static bool readAreaSample(uint32_t at,void*out,size_t bytes){return read(at,out,bytes);}
#include "mo_orders_bridge.h"
static int checks=0;static void check(bool b){++checks;assert(b);}
static void begin(){setup();resetMoOrders();kinds.clear();events.clear();commands.clear();failAt=0;posted=0;actors.resize(1);selected=actors;sh->moFeatures=4;held['Z']=true;actorFrameArbiter.frame=-1;actorLeaseArbiter.allowed=true;moEpoch=match;moHouse=lastHouse;moWaypointSubmitted=false;runtimeDirectActions=sampledRosterAvailable=true;sampledAreaRevision=0;}
static bool messageMo(UINT m,unsigned vk=0){
 if(m==WM_MBUTTONDOWN||m==WM_MBUTTONUP)held[VK_MBUTTON]=m==WM_MBUTTONDOWN;
 MSG msg;msg.message=m;msg.wParam=vk;msg.lParam=MAKELPARAM(100,100);return moOrdersMessage(&msg);
}
static void step(){++snap.frame;put(0xA8ED84,snap.frame);clockValue+=30;shared.heartbeat=clockValue;moOrdersTick(lastHouse,snap.frame,clockValue);}
static void graph(bool closed=false){uint32_t actor=actors[0],token=0x400000;put(actor+0x514,token);put(token,actor);put(token+8,0x410000u);put(token+12,moRouteCount);put(token+20,moRouteCount);put(token+0x8C,0);put(token+0x90,closed?moRouteCount:-1);put(token+0x94,closed?0:-1);
 put(0xAC4C78+4,0x420000u);put(0xAC4C78+8,1);put(0xAC4C78+16,1);put(0x420000,token);
 for(int i=0;i<moRouteCount;++i){uint32_t node=0x430000+i*0x100,member=node+0x40,event=node+0x60;put(0x410000+i*4,node);put(node+4,node+0x30);put(node+8,1);put(node+16,1);put(node+0x30,member);put(member,actor);put(member+4,event);put<uint8_t>(event,4);put(event+7,get<uint32_t>(actor+0x10));put<uint8_t>(event+11,0x34);put<uint8_t>(event+12,closed?29:2);put(event+19,uint32_t(moRoute[i].y*1000+moRoute[i].x));put<uint8_t>(event+23,11);put(event+24,uint32_t(moRoute[i].y*1000+moRoute[i].x));put<uint8_t>(event+28,11);}
}
static void submitRoute(){check(messageMo(WM_MBUTTONDOWN)&&moHolding);check(messageMo(WM_MBUTTONUP)&&moStage==1);for(int i=0;i<4;++i)step();check(moStage==2&&events.size()==4);}
int main(){
 {moorders::PairMissionCache cache(2,2);int queries=0;
  auto query=[&]{return ++queries==1?-1:7;};
  check(cache.resolve(0,0,query)==-1&&queries==1);
  check(cache.resolve(0,0,query)==7&&queries==2);
  check(cache.resolve(0,0,query)==7&&queries==2);
  check(cache.resolve(1,0,query)==7&&queries==3);
  moorders::PairMissionCache next(2,2);check(next.resolve(0,0,query)==7&&queries==4);
 }
 begin();check(messageMo(WM_MBUTTONDOWN)&&moHolding&&!moOrdersNeedWorldSample());
 clockValue+=410;shared.heartbeat=clockValue;
 moOrdersTick(lastHouse,snap.frame,clockValue,false);
 check(moPreview.active&&moPreview.tick==clockValue&&events.empty());
 check(messageMo(WM_MBUTTONUP)&&moStage==1&&!moOrdersNeedWorldSample());
 moOrdersTick(lastHouse,snap.frame,clockValue,false);
 check(moStage==1&&moNodeAt==0&&events.empty());
 moOrdersTick(lastHouse,snap.frame,clockValue,true);
 check(events.size()==1);
 // A host seqlock collision during drag is unavailable policy, not cancel.
 for(int mode:{1,2,4}){begin();held.fill(false);held[mode==1?17:mode==2?16:'Z']=true;sh->moFeatures=mode;
  check(messageMo(WM_MBUTTONDOWN)&&moHolding);++sh->moGesturePolicySeq;
  check(messageMo(WM_MOUSEMOVE)&&moHolding&&moPreview.active);step();check(moHolding&&moPreview.active&&events.empty());
  ++sh->moGesturePolicySeq;put(0xA8ED84,snap.frame+1);check(messageMo(WM_MOUSEMOVE)&&moHolding);put(0xA8ED84,snap.frame);
  sh->moGestures.keys[moorders::gestureIndex(mode)]='G';messageMo(WM_MOUSEMOVE);check(!moHolding&&events.empty());
 }
 begin();submitRoute();graph();step();check(moStage==4&&events.size()==5&&events.back().eventKind==vanilla::EventType::PlanConnect);graph(true);step();check(!moStage&&sh->moOrderStatus==2&&events.size()==6&&events.back().eventKind==vanilla::EventType::PlanCommit&&!moOrdersPending());
 // Every selected actor must begin with a verified empty plan.
 begin();moRouteCount=4;graph();check(messageMo(WM_MBUTTONDOWN)&&!moHolding&&int32_t(sh->moOrderStatus)==-17&&events.empty());
 begin();failAt=actors[0]+0x514;check(messageMo(WM_MBUTTONDOWN)&&!moHolding&&int32_t(sh->moOrderStatus)==-17&&events.empty());
 // Same node count with another destination is not this captured route.
 begin();submitRoute();graph();put(0x430000+0x60+19,25025u);step();check(moStage==2&&events.size()==4);
 // A closed flag alone is insufficient: native mission conversion must match.
 begin();submitRoute();graph();step();graph(true);put<uint8_t>(0x430000+0x60+12,2);step();check(moStage==4&&events.size()==5);put<uint8_t>(0x430000+0x60+12,29);step();check(events.size()==6&&!moStage);
 // Another own actor's pending graph blocks House-wide Commit.
 begin();submitRoute();graph();step();graph(true);put(0xAC4C78+8,2);put(0xAC4C78+16,2);put(0x420004,0x440000u);put(0x440000,0x450000u);put(0x450000+0x514,0x440000u);put(0x450000+0x21C,lastHouse);put(0x440000+0x8C,0);step();check(moStage==4&&events.size()==5);put(0x440000+0x8C,-1);step();check(!moStage&&events.size()==6);
 // Esc stops the remaining tail; no synthetic Commit or raw plan deletion.
 begin();check(messageMo(WM_MBUTTONDOWN));check(messageMo(WM_MBUTTONUP));step();check(events.size()==1);check(messageMo(WM_KEYDOWN,VK_ESCAPE));check(int32_t(sh->moOrderStatus)==-16&&!moOrdersPending()&&events.size()==1);
 // A later manual order invalidates the batch before another event is sent.
 begin();check(messageMo(WM_MBUTTONDOWN));check(messageMo(WM_MBUTTONUP));step();++manualVersions.tokens[get<uint32_t>(actors[0]+0x10)];step();check(int32_t(sh->moOrderStatus)==-16&&events.size()==1&&!moOrdersPending());
 // Directly manufactured PlanConnect is outside the closed runtime scope.
 begin();intent::EventOrder direct{};direct.domain=vanilla::Domain::Waypoints;direct.player=0;direct.eventKind=vanilla::EventType::PlanConnect;direct.a=100;direct.tagA=0x34;direct.b=30030;direct.tagB=11;check(!validateMoSubmission(direct));
 begin();submitRoute();graph();actorLeaseArbiter.allowed=false;step();check(moStage==3&&events.size()==4);actorLeaseArbiter.allowed=true;step();check(moStage==4&&events.size()==5);
 // Both fuzzy and area attacks use the same existing native mission gateway.
 for(int mode:{1,2}){begin();held.fill(false);held[mode==1?17:16]=true;sh->moFeatures=mode;uint32_t target=0x180000;actors.push_back(target);put(target+0x10,900u);put(target+0x21C,lastHouse+0x1000u);put(target+0x6C,100);put(target+0x6C4,0x190000u);put(readMapCell(30,30)+0xE4,target);check(messageMo(WM_MBUTTONDOWN)&&moHolding);check(messageMo(WM_MBUTTONUP)&&moQueueCount==1);step();check(events.size()==1&&events[0].mission==1&&events[0].b==900&&sh->moOrderAccepted==1&&!moOrdersPending());}
 // A sealed target is distinct from the live cell contents, and a missing
 // sampled page leaves the released gesture pending across fast frames.
 begin();held.fill(false);held[17]=true;sh->moFeatures=1;runtimeDirectActions=sampledRosterAvailable=false;
 const uint32_t target=0x180000;actors.push_back(target);put(target+0x10,900u);put(target+0x21C,lastHouse+0x1000u);put(target+0x6C,100);put(target+0x6C4,0x190000u);
 sampleAddress=readMapCell(30,30)+0xE4;put(sampleAddress,0u);sampleValue=target;
 check(messageMo(WM_MBUTTONDOWN)&&moHolding&&moPreviewTargetRetry&&moOrdersNeedWorldSample());
 const auto firstPreview=moPreviewAt;
 step();check(moPreviewTargetRetry&&events.empty());
 sampledAreaRevision=moAreaCellPlan().revision;step();
 check(!moPreviewTargetRetry&&moPreviewAt-firstPreview==60&&events.empty());
 // Holding an already projected area does not consume a graph each frame.
 check(!moOrdersNeedWorldSample());
 moPreviewAt-=80;moSamplePreview(moCurrent);check(moOrdersNeedWorldSample()&&moPreviewGraphWanted);
 step();check(!moPreviewGraphWanted&&!moPreviewTargetRetry&&!moOrdersNeedWorldSample()&&events.empty());
 // The final drag point changes the required cell set even within one frame.
 const int previousFrame=snap.frame;
 moSamplePreview({31,30});
 check(snap.frame==previousFrame&&moAreaCellPlan().revision!=sampledAreaRevision&&!moFindTargets());
 // Release still waits if its own fresh observation is unavailable.
 sampleAvailable=false;
 check(messageMo(WM_MBUTTONUP)&&moWaitingForTargets&&moOrdersNeedWorldSample()&&sh->moOrderStatus==3&&events.empty());
 sampleAvailable=true;sampledAreaRevision=moAreaCellPlan().revision;
 sampleMissing=sampleAddress;step();check(moWaitingForTargets&&events.empty());
 snap.frame+=1900;sampleMissing=0;step();
 check(!moWaitingForTargets&&!moOrdersNeedWorldSample()&&events.size()==1&&events[0].b==900);
 step();check(events.size()==1);
 sampleAddress=0;sampleValue=0;
 begin();held.fill(false);held[17]=true;sh->moFeatures=3;sh->moGestures.keys[1]=17;check(messageMo(WM_MBUTTONDOWN)&&!moHolding&&int32_t(sh->moOrderStatus)==-14&&events.empty());
 // A lost height function affects only the optional outline of an already
 // captured order. It must not manufacture a zero-height contour or discard
 // the captured semantic route; its native event transaction still drains.
 begin();check(messageMo(WM_MBUTTONDOWN));check(messageMo(WM_MBUTTONUP));
 const int capturedRoute=moRouteCount;int beforeHeight=heightQueries;groundCallable=false;
 moUpdateOutline();check(moPreview.nodeCount==0&&moPreview.count==0&&moOutlineDirty);
 check(heightQueries==beforeHeight&&moRouteCount==capturedRoute&&moStage==1);
 for(int n=0;n<4;++n)step();check(moStage==2&&events.size()==4);
 groundCallable=true;moUpdateOutline();check(moPreview.nodeCount>=4&&!moOutlineDirty&&heightQueries>beforeHeight);
 // Non-patrol assignment lines retain their existing world coordinates.
 begin();moMode=int(moorders::Fuzzy);moPreview.count=7;moPreview.nodeCount=4;beforeHeight=heightQueries;groundCallable=false;
 moUpdateOutline();check(moPreview.count==7&&moPreview.nodeCount==0&&heightQueries==beforeHeight&&moOutlineDirty);
 // Aircraft patrol does not wait for an unavailable native PlanningToken
 // or swallow the Z-up. Each waypoint is an ordinary Move; the last loops
 // back to first, and a later manual token cancels the route.
 begin();kinds[actors[0]]=0;
 check(messageMo(WM_MBUTTONDOWN)&&moHolding);
 check(messageMo(WM_MBUTTONUP)&&!moStage&&moFlightCount==1&&moRouteCount>=4);
 check(!moPlanningUI.active&&events.empty());
 held['Z']=false;put<uint8_t>(0x87F7E8+0x11B3,0);
 step();check(events.size()==1&&!events.back().appendWaypoint&&events.back().mission==2);
 const int nodes=moFlights[0].count;
 for(int node=0;node<nodes;++node){
  const auto cell=moFlights[0].cells[node];
  put(actors[0]+0x9C,int(cell%1000)*256+128);
  put(actors[0]+0xA0,int(cell/1000)*256+128);
  step();
  check(moFlights[0].next==(node+1)%nodes);
 }
 check(moFlightCount==1&&events.size()>=size_t(nodes+1));
 ++manualVersions.tokens[get<uint32_t>(actors[0]+0x10)];
 step();check(moFlightCount==0);
 std::cout<<"PASS "<<checks<<" actual MO bridge staged patrol/cancellation/admission checks\n";
}
'''
    text=text.replace('using HWND=uintptr_t','using HWND=void*').replace('HWND hwnd=1','HWND hwnd=reinterpret_cast<HWND>(1)').replace('GetForegroundWindow(){return 1;}','GetForegroundWindow(){return reinterpret_cast<HWND>(1);}').replace('return h==1;','return h==reinterpret_cast<HWND>(1);')
    return text.replace('@LAYOUT_HEADER@',json.dumps(str(HERE.parent/'source/formation.h')))
def run(directory,zig):
    cpp=directory/'mo_orders_bridge.cpp';exe=directory/('mo_orders_bridge.exe' if os.name=='nt' else 'mo_orders_bridge');cpp.write_text(source(),encoding='utf-8')
    compiler=[str(zig),'c++','-target','x86_64-windows-gnu'] if zig else ['g++']
    subprocess.run(compiler+['-std=c++17','-O2','-UNDEBUG','-I'+str(HERE.parent/'source'),str(cpp),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=30)
if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--zig',type=Path);parser.add_argument('--build-dir',type=Path);args=parser.parse_args()
    if args.build_dir:args.build_dir.mkdir(parents=True,exist_ok=True);run(args.build_dir,args.zig)
    else:
        with tempfile.TemporaryDirectory() as tmp:run(Path(tmp),args.zig)
