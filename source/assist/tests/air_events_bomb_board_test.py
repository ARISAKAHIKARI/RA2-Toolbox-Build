"""Execute production native-air input and bomb boarding against controlled boundaries.
No Windows message loop, game physics or multiplayer peer is simulated.
"""
from pathlib import Path
import argparse, subprocess, tempfile
from mo_orders_bridge_test import source as mo_source

def source():
    text=mo_source().split('int main(){',1)[0]
    text=text.replace('static bool runtimeDirectActions=true;', 'static bool runtimeDirectActions=false;')
    text=text.replace('#include "constructor_adapter.h"', '#include "constructor_adapter.h"\n#include "air_path_policy.h"\n#include "air_path_events.h"')
    text=text.replace('static bool validateMoSubmission(const intent::EventOrder&,bool=true);','static bool validateMoSubmission(const intent::EventOrder&,bool=true);\nstatic bool validateDirectAirSubmission(const intent::EventOrder&);\nstatic bool validateBombBoardSubmission(const intent::EventOrder&,bool=true);\nstatic void(*beforeSubmit)()=nullptr;')
    text=text.replace('static int kind(uint32_t p){return worldObjects.contains(p)?1:0;}', 'static std::map<uint32_t,int> kinds;static int kind(uint32_t p){return kinds.count(p)?kinds[p]:1;}')
    # mo_source already exposes a richer Vec with native roster coordinates.
    # Preserve its layout while adding the "all actors" view for bomb scanning.
    old='struct Vec{int count=0;uint32_t items=0;};static Vec vec(uint32_t p){assert(p==0xA8ECB8);constexpr uint32_t items=0x110000;for(size_t i=0;i<selected.size();++i)put(items+uint32_t(i)*4,selected[i]);return {int(selected.size()),items};}'
    new='struct Vec{int count=0;uint32_t items=0;bool all=false;};static Vec vec(uint32_t p){constexpr uint32_t items=0x110000;const auto&list=p==0xA8EC78?actors:selected;for(size_t i=0;i<list.size();++i)put(items+uint32_t(i)*4,list[i]);return {int(list.size()),items,p==0xA8EC78};}'
    assert old in text
    text=text.replace(old,new)
    old_item='static uint32_t item(Vec,int n){return selected.at(n);}'
    assert old_item in text
    text=text.replace(old_item,'static uint32_t item(Vec v,int n){return v.all?actors.at(n):selected.at(n);}')
    text=text.replace('volatile long moOrdersPreviewSeq=0;', 'volatile long airEventSeq=0;airevents::Report airEventReport;volatile long airPreviewSeq=0;airevents::Preview airPreview;uint32_t flags=0,nativeAirNetwork=0,bombBoardEnabled=0,bombBoardRangeCells=8,bombBoardActive=0,bombBoardIssued=0,bombBoardWaiting=0;volatile long moOrdersPreviewSeq=0;')
    text=text.replace('Formation,Generic}', 'Formation,Generic,BombBoard}')
    text=text.replace('if(!validateMoSubmission(o)||constructors::admit(o)', 'if(beforeSubmit)beforeSubmit();if(!validateDirectAirSubmission(o)||!validateBombBoardSubmission(o)||!validateMoSubmission(o)||constructors::admit(o)')
    text=text.replace('static int outgoingRoom(){return 256-int(commands.size());}', 'static int queueRoom=256;static int outgoingRoom(){return queueRoom-int(commands.size());}')
    start=text.index('static struct EntryView')
    end=text.index('#include "cooperative_types.h"',start)
    text=text[:start]+r'''
static struct EntryView{
 bool entryCompatible(uint32_t,uint32_t target,uint32_t,const external::EntryCapacity* =nullptr){return kind(target)==2;}
 external::EntryCapacity capacity(uint32_t target){return {0,get<int>(typeOf(target,2)+0x5E0),get<int>(target+0x114)};}
 int entrySlots(uint32_t,const external::EntryCapacity&){return 1;}
 uint32_t entryDestination(uint32_t p){return get<uint32_t>(p+0x5A4);}
}clickView;
''' + text[end:]
    start=text.index('static int entryReserved(')
    end=text.index('\n',start)
    text=text[:start]+r'''
static int fixtureAutoPendingSeats(uint32_t,uint32_t);
static int entryReserved(uint32_t target,uint32_t ignore,uint32_t,bool* =nullptr,const external::EntryCapacity* =nullptr){
 int n=0;
 for(int i=0;i<entryReservationCount;++i){auto&r=entryReservations[i];if(r.id!=ignore&&r.target==get<uint32_t>(target+0x10))n+=r.slots;}
 return n+fixtureAutoPendingSeats(target,ignore);
}
''' + text[end:]
    text=text.replace('static bool pointerLocation(const pointerinput::Intent&p){', 'static uint32_t fixtureAirHover=0;static bool pointerLocation(const pointerinput::Intent&p){')
    text=text.replace('pointerTarget=pointerTargetID=0;pointerGroundZ=0;return true;', 'pointerTarget=fixtureAirHover;pointerTargetID=fixtureAirHover?get<uint32_t>(fixtureAirHover+0x10):0;pointerGroundZ=0;return true;')
    text+=r'''
static bool readLiveWorld(uint32_t p,void*out,size_t n){return read(p,out,n);}
constexpr uint32_t NativeAirWaypoints=0x80000000u;
static unsigned fixtureWaypointAction=5;
extern "C" int GuardedWaypointAction(unsigned,unsigned,unsigned,int,int,unsigned*out){*out=fixtureWaypointAction;return 1;}
#include "air_path_events_bridge.h"
struct SampleReadScope{static bool available;explicit operator bool()const{return available;}bool complete()const{return available;}};bool SampleReadScope::available=true;
static bool sampleRoster(uint32_t at,Vec&v){v=vec(at);return true;}
static uint32_t incomingVehicle(uint32_t p){return get<uint32_t>(p+0x5A4);}
static int fixtureAutoPendingSeats(uint32_t target,uint32_t ignore){int n=0;for(int i=0;i<loadLedger.count;++i){auto&r=loadLedger.records[i];if(r.id!=ignore&&r.vehicle==target&&incomingVehicle(r.object)!=target)n+=r.slots;}return n;}
static bool loadQueryFailed=false;static std::set<uint32_t> illegal;
static bool canEnter(uint32_t,uint32_t target){return !illegal.count(target);}
#include "object_index.h"
#define ASSIST_FIXTURE_ROSTER_READER
#include "tactical_frame_read.h"
#undef ASSIST_FIXTURE_ROSTER_READER
#include "bomb_board_bridge.h"
static unsigned nativeExits=0;
static bool airMessage(UINT m,unsigned vk=0,int x=100,int y=100){
 MSG msg;msg.message=m;msg.wParam=vk;msg.lParam=MAKELPARAM(x,y);
 if(!directair::forwardPlanningRelease(&msg)&&directair::message(&msg))return true;
 check(msg.message==m&&msg.wParam==vk&&msg.lParam==MAKELPARAM(x,y));
 if((m==WM_KEYUP||m==WM_SYSKEYUP)&&get<bool>(0xAC4CF4)){
  put(0xAC4CF4,false);++nativeExits;
 }
 return false;
}
static void keyTable(){
 put(0x87F680,0x200000u);put(0x87F684,1u);put(0x87F688,1u);put(0x200000,uint32_t('Z'));put(0x200004,0x210000u);put(0x210000,0x220000u);put(0x220004,0x600000u);
 const uint8_t getName[]={0xB8,0,0,0x90,0,0xC3};std::memcpy(memory.data()+0x600000,getName,6);std::memcpy(memory.data()+0x900000,"PlanningMode",13);
}
static void airBegin(){begin();directair::reset();directair::planning={};beforeSubmit=nullptr;events.clear();posted=0;nativeExits=0;queueRoom=256;sh->moFeatures=0;sh->flags=NativeAirWaypoints;kinds.clear();kinds[actors[0]]=0;put<uint32_t>(actors[0],0x7E22A4);put<uint8_t>(actors[0]+0x74,1);put<uint8_t>(actors[0]+0x90,1);held['Z']=true;keyTable();put(0x7E22A4+0x70,0x600000u);put(0x7E22A4+0x74,0x600000u);fixtureWaypointAction=5;fixtureAirHover=0;put(0xAC4CF4,true);}
static void airStep(bool indexed=true){++snap.frame;put(0xA8ED84,snap.frame);clockValue+=30;sh->heartbeat=clockValue;directair::tick(lastHouse,snap.frame,clockValue,indexed);}
static uint32_t unit(unsigned id,int k,int x,int y){uint32_t p=0x10000+id*0x1000,t=0x500000+id*0x2000;actors.push_back(p);kinds[p]=k;put(p+0x10,id);put(p+0x21C,lastHouse);put(p+0x6C,100);put(p+0x6C4,t);put(p+0x9C,x*256);put(p+0xA0,y*256);if(k==2)put(t+0x5E0,1);return p;}
static void bombBegin(){begin();bombboard::reset();directair::reset();directair::planning={};beforeSubmit=nullptr;kinds.clear();actors.clear();selected.clear();events.clear();commands.clear();illegal.clear();entryReservationIndex.invalidate();entryReservationCount=0;loadLedger.clear();queueRoom=256;SampleReadScope::available=true;runtimeDirectActions=false;sh->bombBoardEnabled=1;}
static void bombStep(){++snap.frame;put(0xA8ED84,snap.frame);clockValue+=30;sh->heartbeat=clockValue;bombboard::tick(lastHouse,snap.frame);}
int main(){
 airBegin();uint32_t checkedId=0;const auto checkedActor=actors[0];
 check(directair::aircraftStateReason(checkedActor,checkedId)==airevents::InputFailure::None);
 put<uint32_t>(checkedActor+0x11C,0x500000);check(directair::aircraftStateReason(checkedActor,checkedId)==airevents::InputFailure::ActorTransported);
 put<uint32_t>(checkedActor+0x11C,0);put<uint8_t>(checkedActor+0x81,1);check(directair::aircraftStateReason(checkedActor,checkedId)==airevents::InputFailure::ActorOffMap);
 put<uint8_t>(checkedActor+0x81,0);put<uint32_t>(checkedActor,0);check(directair::aircraftStateReason(checkedActor,checkedId)==airevents::InputFailure::ActorType);
 // If vanilla does not enter PlanningMode, the first held-key click captures
 // the independent editor. The
 // explicit commit is held until the two append events materialize in the graph.
 airBegin();put(0xAC4CF4,false);put(0x87F7E8+0x11B3,true);put(actors[0]+0x514,0u);put(0xAC4C78+4,0u);put(0xAC4C78+8,0);put(0xAC4C78+16,0);
 check(!airMessage(WM_KEYDOWN,'Z')&&!directAirPending());
 check(airMessage(WM_LBUTTONDOWN)&&airMessage(WM_LBUTTONUP));
 airStep();check(events.size()==1&&events[0].appendWaypoint&&events[0].c==30030&&held['Z']);check(sh->airPreview.active&&sh->airPreview.count==1&&sh->airPreview.points[0].x==30*256+128);
 // No extra node or commit while Z stays down, even during a pause.
 for(int n=0;n<110;++n)airStep();
 check(events.size()==1&&directAirPending());
 check(airMessage(WM_LBUTTONDOWN,0,160,100)&&airMessage(WM_LBUTTONUP,0,160,100));
 airStep();check(events.size()==2&&events[1].appendWaypoint&&events[1].c==30032&&held['Z']);
 held['Z']=false;check(!airMessage(WM_KEYUP,'Z')&&nativeExits==0);
 airStep();airStep();check(events.size()==2&&posted==0&&!sh->airPreview.active&&sh->airEventReport.status==airevents::WaitingGraph);
 moRouteCount=2;for(int n=0;n<2;++n){moRoute[n].x=int(directair::orders[n].destination%1000);moRoute[n].y=int(directair::orders[n].destination/1000);}graph();
 airStep();airStep();check(events.size()==3&&events.back().eventKind==vanilla::EventType::PlanCommit&&!directAirPending()&&posted==0&&!sh->airPreview.active);
 // A modifier pressed after Z does not leak the click to the original UI.
 airBegin();put(0xAC4CF4,false);put(actors[0]+0x514,0u);put(0xAC4C78+4,0u);put(0xAC4C78+8,0);put(0xAC4C78+16,0);
 check(!airMessage(WM_KEYDOWN,'Z'));held[17]=true;
 check(airMessage(WM_LBUTTONDOWN)&&airMessage(WM_LBUTTONUP));airStep();
 check(events.size()==1&&events[0].appendWaypoint&&events[0].mission==1&&events[0].b==30030&&events[0].tagB==11&&!events[0].c);
 // A ground-attack tail cannot accept a later Move. Refusal keeps the route.
 held[17]=false;check(airMessage(WM_LBUTTONDOWN,0,160,100)&&airMessage(WM_LBUTTONUP,0,160,100));check(directair::pointCount==1&&directAirPending());
 // First Z on a newer frame and with a brief Host pause still owns input.
 // Submission waits for strict readiness without reinterpreting the click.
 airBegin();put(0xAC4CF4,false);put(actors[0]+0x514,0u);put(0xAC4C78+4,0u);put(0xAC4C78+8,0);put(0xAC4C78+16,0);
 sh->heartbeat=clockValue-250;put(0xA8ED84,snap.frame+1);
 check(!airMessage(WM_KEYDOWN,'Z')&&!directAirPending());
 check(airMessage(WM_LBUTTONDOWN)&&airMessage(WM_LBUTTONUP));check(directair::pointCount==1&&events.empty());
 directair::tick(lastHouse,snap.frame,clockValue);check(events.empty()&&directAirPending());
 airStep();check(events.size()==1&&events[0].mission==2);
 // Object attack retains its own target tag; a refused action preserves route.
 airBegin();put(0xAC4CF4,false);put(actors[0]+0x514,0u);put(0xAC4C78+4,0u);put(0xAC4C78+8,0);put(0xAC4C78+16,0);
 check(!airMessage(WM_KEYDOWN,'Z'));uint32_t victim=unit(901,2,30,30);fixtureAirHover=victim;
 check(airMessage(WM_LBUTTONDOWN)&&airMessage(WM_LBUTTONUP));airStep();
 check(events.size()==1&&events[0].mission==1&&events[0].b==901&&events[0].tagB==0x34&&!events[0].c);
 fixtureWaypointAction=7;check(airMessage(WM_LBUTTONDOWN)&&airMessage(WM_LBUTTONUP));check(directair::pointCount==1&&directAirPending());
 // Closing an existing path is a PlanConnect, never a third Move.
 airBegin();put(0xAC4CF4,false);put(actors[0]+0x514,0u);put(0xAC4C78+4,0u);put(0xAC4C78+8,0);put(0xAC4C78+16,0);
 check(!airMessage(WM_KEYDOWN,'Z'));check(airMessage(WM_LBUTTONDOWN)&&airMessage(WM_LBUTTONUP));airStep();
 check(airMessage(WM_LBUTTONDOWN,0,160,100)&&airMessage(WM_LBUTTONUP,0,160,100));airStep();
 check(airMessage(WM_LBUTTONDOWN)&&airMessage(WM_LBUTTONUP));check(directair::pointCount==2&&directair::loopStart==0);
 moRouteCount=2;for(int n=0;n<2;++n){moRoute[n].x=int(directair::orders[n].destination%1000);moRoute[n].y=int(directair::orders[n].destination/1000);}graph();
 airStep();airStep();check(events.size()==3&&events.back().eventKind==vanilla::EventType::PlanConnect);
 held['Z']=false;check(!airMessage(WM_KEYUP,'Z')&&nativeExits==0);graph(true);airStep();airStep();check(events.size()==4&&events.back().eventKind==vanilla::EventType::PlanCommit&&!directAirPending());
 // Native mode entry belongs to the game. Once the real editor is active,
 // each intercepted click appends a native node, no Host duplicate preview,
 // and the original key-up goes directly to the game once the queue is complete.
 airBegin();put(0xAC4CF4,false);
 check(!airMessage(WM_KEYDOWN,'Z')&&!directAirPending());
 put(0xAC4CF4,true);put(0x87F7E8+0x11B3,false); // original key handler's effect
 check(airMessage(WM_LBUTTONDOWN)&&airMessage(WM_LBUTTONUP));airStep();
 check(events.size()==1&&events[0].appendWaypoint&&directair::planning.native&&!directair::localKey&&!sh->airPreview.active);
 check(airMessage(WM_LBUTTONDOWN,0,160,100)&&airMessage(WM_LBUTTONUP,0,160,100));airStep();
 check(events.size()==2&&events[1].appendWaypoint&&!sh->airPreview.active&&posted==0);
 // The retrieved message is authoritative even if the key-state sample still says down.
 check(!airMessage(WM_KEYUP,'Z')&&nativeExits==1&&!get<bool>(0xAC4CF4));held['Z']=false;airStep();
 check(events.size()==2&&posted==0&&!directAirPending());
 // Losing the indexed roster after a click cannot strand a real release.
 airBegin();check(airMessage(WM_LBUTTONDOWN)&&airMessage(WM_LBUTTONUP));airStep();
 held['Z']=false;check(!airMessage(WM_KEYUP,'Z')&&nativeExits==1);airStep(false);
 check(events.size()==1&&posted==0&&!directAirPending());
 // The key can be released before the mouse button. Do not append a late point.
 airBegin();check(airMessage(WM_LBUTTONDOWN));held['Z']=false;
 check(!airMessage(WM_KEYUP,'Z')&&nativeExits==1&&!airMessage(WM_LBUTTONUP));airStep(false);
 check(events.empty()&&posted==0&&!directAirPending());
 // Activation after the first click transfers ownership back to the game.
 airBegin();put(0xAC4CF4,false);put(actors[0]+0x514,0u);put(0xAC4C78+4,0u);put(0xAC4C78+8,0);put(0xAC4C78+16,0);
 check(airMessage(WM_LBUTTONDOWN)&&airMessage(WM_LBUTTONUP));airStep();
 check(events.size()==1&&directair::localKey);
 put(0xAC4CF4,true);
 held['Z']=false;check(!airMessage(WM_KEYUP,'Z')&&nativeExits==1&&!get<bool>(0xAC4CF4));airStep();
 check(events.size()==1&&posted==0&&!directAirPending());
 // Null, unmapped and freed selections must be rejected without raw pointer dereferences.
 airBegin();selected[0]=0;check(!airMessage(WM_LBUTTONDOWN)&&!directAirPending());
 check(sh->airEventReport.status==airevents::Invalid&&sh->airEventReport.rejected==uint32_t(airevents::InputFailure::ActorIdentity));
 airBegin();selected[0]=0xFFFFFFF0u;check(!airMessage(WM_LBUTTONDOWN)&&!directAirPending());
 check(sh->airEventReport.rejected==uint32_t(airevents::InputFailure::ActorIdentity));
 airBegin();check(airMessage(WM_LBUTTONDOWN));check(airMessage(WM_LBUTTONUP));
 held['Z']=false;check(airMessage(WM_KEYUP,'Z'));failAt=actors[0];airStep();
 check(!directAirPending()&&events.empty());
 for(int session:{0,5,3,4}){
  airBegin();put(0xA8B238,session);snap.session=session;
  check(airMessage(WM_LBUTTONDOWN));check(airMessage(WM_LBUTTONUP));check(airMessage(WM_LBUTTONDOWN,0,160,100));check(airMessage(WM_LBUTTONUP,0,160,100));
  check(directair::pointCount==2&&events.empty());held['Z']=false;check(airMessage(WM_KEYUP,'Z')&&posted==0);
  queueRoom=0;airStep();check(events.empty()&&posted==0&&directAirPending());queueRoom=256;
  airStep();check(events.size()==1&&events[0].appendWaypoint&&events[0].mission==2&&events[0].c==30030&&posted==0);
  airStep();check(events.size()==2&&events[1].appendWaypoint&&events[1].c==30032&&posted==1&&!directAirPending());
  check(sh->airEventReport.status==airevents::Released&&sh->airEventReport.points==2&&sh->airEventReport.accepted==2&&feedbacks==2);
  airStep();check(events.size()==2&&posted==1); // no synthetic Commit and no arrival resend
 }
 // Current selection capture must not wait for the indexed world roster.
 // MO patrol already captures player input without its command roster gate.
 airBegin();rosterChecks=0;check(airMessage(WM_LBUTTONDOWN));check(airMessage(WM_LBUTTONUP));check(rosterChecks==0);
 held['Z']=false;check(airMessage(WM_KEYUP,'Z'));
 queueRoom=0;for(int i=0;i<85;++i)airStep(false);
 check(events.empty()&&posted==1&&!directAirPending()&&sh->airEventReport.status==airevents::Partial);
 // The timeout also recovers after a first node queued but the tail stalls.
 airBegin();check(airMessage(WM_LBUTTONDOWN));check(airMessage(WM_LBUTTONUP));
 check(airMessage(WM_LBUTTONDOWN,0,160,100));check(airMessage(WM_LBUTTONUP,0,160,100));
 held['Z']=false;check(airMessage(WM_KEYUP,'Z'));
 queueRoom=1;airStep();check(events.size()==1&&posted==0);
 queueRoom=0;for(int i=0;i<85;++i)airStep();
 check(events.size()==1&&posted==1&&!directAirPending()&&sh->airEventReport.status==airevents::Partial);
 airBegin();check(airMessage(WM_LBUTTONDOWN));check(airMessage(WM_LBUTTONUP));beforeSubmit=[](){++manualVersions.tokens[get<uint32_t>(actors[0]+0x10)];beforeSubmit=nullptr;};airStep();check(events.empty());airStep();check(!directAirPending());
 airBegin();airMessage(WM_LBUTTONDOWN);airMessage(WM_LBUTTONUP);held['Z']=false;airMessage(WM_KEYUP,'Z');++match;airStep();check(posted==0&&events.empty());
 airBegin();put<uint32_t>(actors[0],0x7F5C70);check(!airMessage(WM_LBUTTONDOWN)&&!directAirPending()&&events.empty());
 airBegin();airMessage(WM_LBUTTONDOWN);airMessage(WM_LBUTTONUP);airMessage(WM_KEYDOWN,VK_ESCAPE);check(events.empty()&&!directAirPending());
 airBegin();held['Z']=false;held['S']=true;put(0x200000,uint32_t('S'));airMessage(WM_LBUTTONDOWN);airMessage(WM_LBUTTONUP);airMessage(WM_KEYDOWN,'S');check(directAirPending());held['S']=false;check(airMessage(WM_KEYUP,'S'));airStep();check(events.size()==1&&posted==1);
 // Nearest legal vehicle; full and incompatible vehicles cannot absorb seats.
 bombBegin();uint32_t p=unit(1,1,20,20),near=unit(2,2,21,20),far=unit(3,2,24,20);put(p+0x38,0x700000u);illegal.insert(near);bombStep();check(events.size()==1&&events[0].mission==7&&events[0].c==3&&!events[0].appendWaypoint&&entryReservationCount==1&&sh->bombBoardIssued==1);bombStep();check(events.size()==1);
 bombBegin();p=unit(1,1,20,20);near=unit(2,2,21,20);far=unit(3,2,24,20);put(p+0x38,0x700000u);put(near+0x114,1);bombStep();check(events.size()==1&&events[0].c==3);
 // Two bombed infantry cannot overbook a one-seat transport.
 bombBegin();p=unit(1,1,20,20);uint32_t q=unit(4,1,20,21);near=unit(2,2,21,20);put(p+0x38,0x700000u);put(q+0x38,0x710000u);bombStep();check(events.size()==1&&entryReservationCount==1);
 // Existing AutoBoard holds its seat before its event reaches the receiver.
 bombBegin();p=unit(1,1,20,20);q=unit(4,1,20,21);near=unit(2,2,21,20);put(p+0x38,0x700000u);check(loadLedger.add(loading::Reservation{q,4,near,2,1,snap.frame}));bombStep();check(events.empty());loadLedger.clear();bombStep();check(events.size()==1);
 // No target, radius limit, then a newly available vehicle; token change
 // latches manual ownership for this bomb even if it later stays idle.
 bombBegin();p=unit(1,1,20,20);near=unit(2,2,30,20);put(p+0x38,0x700000u);bombStep();check(events.empty());put(near+0x9C,21*256);++manualVersions.tokens[1];bombStep();check(events.empty()&&bombboard::jobs[0].cancelled);put(p+0x38,0x720000u);bombStep();check(events.size()==1);
 bombBegin();p=unit(1,1,20,20);near=unit(2,2,21,20);put(p+0x38,0x700000u);SampleReadScope::available=false;bombStep();check(events.empty()&&bombboard::jobs.empty());SampleReadScope::available=true;bombStep();check(events.size()==1);
 // Native collection works without graph pages. A failed live field read
 // retains the complete prior projection, then recovers on the same frame.
 bombBegin();p=unit(1,1,20,20);near=unit(2,2,21,20);
 for(uint32_t actor:{p,near}){put(actor,uint32_t(actor==p?0x7EB058:0x7F5C70));put(actor+0x74,uint8_t(1));put(actor+0x90,uint8_t(1));}
 put(p+0x38,0x700000u);runtimeDirectActions=true;SampleReadScope::available=false;
 check(bombboard::collect()&&bombboard::armed.size()==1&&bombboard::vehicles.size()==1);
 failAt=p+0x38;check(!bombboard::collect()&&bombboard::armed.size()==1);
 failAt=0;put(p+0x38,0u);check(bombboard::collect()&&bombboard::armed.empty());
 // A proven non-candidate does not require dynamic status reads; a
 // candidate still needs all the original checked evidence.
 failAt=p+0x6C;check(bombboard::collect()&&bombboard::armed.empty());
 put(p+0x38,0x700000u);check(!bombboard::collect()&&bombboard::armed.empty());failAt=0;
 // Final queue guard rechecks a bomb removed across an external callback.
 bombBegin();p=unit(1,1,20,20);near=unit(2,2,21,20);put(p+0x38,0x700000u);beforeSubmit=[](){put(actors[0]+0x38,0u);beforeSubmit=nullptr;};bombStep();check(events.empty()&&!entryReservationCount);bombStep();check(bombboard::jobs.empty());
 bombBegin();p=unit(1,1,20,20);near=unit(2,2,21,20);put(p+0x38,0x700000u);queueRoom=0;bombStep();check(events.empty());queueRoom=256;bombStep();check(events.size()==1);sh->bombBoardEnabled=0;bombStep();check(bombboard::jobs.empty());
 // A transient unavailable sample/pause retains manual cancellation for
 // this bomb; resuming cannot recapture its current token as a new job.
 bombBegin();p=unit(1,1,20,20);near=unit(2,2,30,20);put(p+0x38,0x700000u);bombStep();++manualVersions.tokens[1];bombStep();check(bombboard::jobs[0].cancelled);SampleReadScope::available=false;bombStep();SampleReadScope::available=true;put(near+0x9C,21*256);bombStep();check(events.empty()&&bombboard::jobs[0].cancelled);
 bombBegin();p=unit(1,1,20,20);near=unit(2,2,21,20);put(p+0x38,0x700000u);put(near+0x6C4,0u);bombStep();check(events.empty());
 std::cout<<"PASS "<<checks<<" native-air and bomb boarding checks; no real game or network peer\n";
}
'''
    return text

def run(out):
    out.mkdir(parents=True,exist_ok=True);cpp=out/'air-events-bomb-board.cpp';exe=out/'air-events-bomb-board'
    cpp.write_text(source())
    subprocess.run(['g++','-std=c++17','-O2','-UNDEBUG','-I'+str(Path(__file__).resolve().parents[1]/'source'),str(cpp),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=30)
if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--out',type=Path);args=parser.parse_args()
    if args.out:run(args.out)
    else:
        with tempfile.TemporaryDirectory() as tmp:run(Path(tmp))
