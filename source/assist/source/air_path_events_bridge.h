#pragma once
#include "native_planning_input_bridge.h"
// Native waypoint input without CanUseWaypoint/arrival patches. Capture only
// an aircraft-only selection; leave mixed groups native. Typed clicks use the native action query.
namespace directair {
static constexpr uint32_t PlanningActive=0xAC4CF4;
struct Actor {uint32_t pointer=0,id=0,token=0;};
static Actor actors[airevents::MaxActors];static unsigned count=0,pointCount=0,nodeAt=0,actorAt=0;
static mopatrol::NodeOrder orders[airevents::MaxPoints];
static uint32_t targetPointers[airevents::MaxPoints]{};
static int loopStart=-1;static unsigned connectAt=0;static bool connecting=false;
extern "C" int GuardedWaypointAction(unsigned,unsigned,unsigned,int,int,unsigned*);
static uint32_t epoch=0,house=0,started=0,button=0,accepted=0;
static uint32_t lastProgress=0,releasedAt=0;
static bool down=false,submitting=false,committing=false;static NativePlanningInput planning;
using InputFailure=airevents::InputFailure;
// Prefer the actual native editor. A local gesture is a fallback only when
// the original planning key did not open it.
static unsigned localKey=0;static bool localReleased=false,localReady=false;
static DWORD graphProbeAt=0,previewAt=0;
static airevents::Preview preview{};static unsigned graphFailure=0,lastGraphFailure=0;
static bool enabled(){return sh&&airpathpolicy::direct(get<int>(0xA8B238),(sh->flags&NativeAirWaypoints)!=0,sh->nativeAirNetwork);}
static bool pending(){return down||count||planning.active;}
static void publishPreview(bool clear=false){
 if(!sh)return;
 preview.match=match;preview.tick=sampleClock(sh);
 // Refresh the lead aircraft anchor for presentation, without changing any
 // appended native node or scanning the whole selection.
 if(!clear&&count){uint32_t id=0;int32_t xyz[3]{};
  if(readLiveWorld(actors[0].pointer+0x10,&id,4)&&id==actors[0].id&&readLiveWorld(actors[0].pointer+0x9C,xyz,sizeof xyz)){
   preview.startX=xyz[0];preview.startY=xyz[1];preview.startZ=xyz[2];}}
 // Do not paint a duplicate Host route over the native planning graph.
 // The independent editor retains its fallback preview.
 preview.count=clear?0:pointCount;preview.active=!clear&&count&&pointCount&&localKey&&!localReleased;preview.loopStart=clear?-1:loopStart;
 InterlockedIncrement(&sh->airPreviewSeq);MemoryBarrier();sh->airPreview=preview;MemoryBarrier();InterlockedIncrement(&sh->airPreviewSeq);
 previewAt=preview.tick;
}
static void report(int status,unsigned rejected=0){
 if(!sh)return;InterlockedIncrement(&sh->airEventSeq);MemoryBarrier();
 sh->airEventReport={match,status,pointCount,accepted,rejected};MemoryBarrier();InterlockedIncrement(&sh->airEventSeq);notifyHost();
}
static void reject(InputFailure reason){report(airevents::Invalid,uint32_t(reason));}
static void reset(int status=airevents::Cancelled,InputFailure reason=InputFailure::None){
 if(count||down)report(accepted?airevents::Partial:status,uint32_t(reason));
 if(preview.active||pointCount)publishPreview(true);preview={};previewAt=0;graphFailure=lastGraphFailure=0;
 down=submitting=false;count=pointCount=nodeAt=actorAt=button=accepted=0;lastProgress=releasedAt=graphProbeAt=0;localKey=0;localReleased=localReady=committing=false;loopStart=-1;connectAt=0;connecting=false;planning.reset();
}
// The selection is a current game-thread input fact. Its world-index page
// can lag the input frame; never dereference a captured pointer until a guarded
// live read proves the complete identity/mission fields are still readable.
static InputFailure aircraftStateReason(uint32_t p,uint32_t&id){
 uint8_t raw[0x220]{};id=0;if(p<0x10000||uint64_t(p)+sizeof raw>0x80000000ull)return InputFailure::ActorIdentity;
 if(!readLiveWorld(p,raw,sizeof raw)){
  // Fall back only to the fields that authorize this action.
  if(!readLiveWorld(p,raw,4)||!readLiveWorld(p+0x10,raw+0x10,4)||
     !readLiveWorld(p+0x6C,raw+0x6C,4)||!readLiveWorld(p+0x74,raw+0x74,1)||
     !readLiveWorld(p+0x81,raw+0x81,1)||!readLiveWorld(p+0x90,raw+0x90,1)||
     !readLiveWorld(p+0x11C,raw+0x11C,4)||!readLiveWorld(p+0x21C,raw+0x21C,4))return InputFailure::ActorUnreadable;
 }
 uint32_t vtable=0,owner=0,carrier=0;int32_t health=0;uint8_t active=0,limbo=0,alive=0;
 memcpy(&vtable,raw,sizeof vtable);memcpy(&id,raw+0x10,sizeof id);
 memcpy(&health,raw+0x6C,sizeof health);memcpy(&active,raw+0x74,sizeof active);
 memcpy(&limbo,raw+0x81,sizeof limbo);memcpy(&alive,raw+0x90,sizeof alive);
 memcpy(&carrier,raw+0x11C,sizeof carrier);memcpy(&owner,raw+0x21C,sizeof owner);
 if(!id)return InputFailure::ActorIdentity;
 if(vtable!=0x7E22A4)return InputFailure::ActorType;
 if(owner!=lastHouse)return InputFailure::ActorOwner;
 if(health<=0||!alive)return InputFailure::ActorDead;
 if(carrier)return InputFailure::ActorTransported;
 if(!active||limbo)return InputFailure::ActorOffMap;
 return InputFailure::None;
}
static bool aircraftState(uint32_t p,uint32_t&id){return aircraftStateReason(p,id)==InputFailure::None;}
static bool valid(const Actor&a){
 uint32_t id=0;return aircraftState(a.pointer,id)&&id==a.id&&manualVersions.get(id)==a.token;
}
static bool targetCurrent(unsigned index){
 const auto&o=orders[index];
 if(o.targetTag!=0x34)return true;
 uint32_t p=targetPointers[index],id=0;
 return p&&worldObjects.contains(p)&&readLiveWorld(p+0x10,&id,4)&&id==o.target&&live(p)&&worldByID(id)==p;
}
// Native MouseOverObject / MouseOverCell choose Attack, Move or refusal.
// Only encode known MegaMission actions; never reinterpret a rejected attack
// as a move. All aircraft must agree on this shared node payload.
static bool typedClick(uint32_t cell,uint32_t hover,mopatrol::NodeOrder&out){
 uint32_t target=0;
 if(hover&&(!worldObjects.contains(hover)||!readLiveWorld(hover+0x10,&target,4)||!target||!live(hover)))return false;
 bool force=(GetKeyState(17)&0x8000)!=0;
 // Preserve the established ordinary terrain-click path.
 if(!hover&&!force){out=mopatrol::NodeOrder::move(cell);return true;}
 for(unsigned i=0;i<count;++i){
  const auto&a=actors[i];uint32_t table=0,method=0;unsigned action=0;
  if(!valid(a)||!readLiveWorld(a.pointer,&table,4)||table!=0x7E22A4||
     !readLiveWorld(table+(hover?0x74:0x70),&method,4)||method<0x10000||
     !GuardedWaypointAction(method,a.pointer,hover,int(cell%1000),int(cell/1000),&action))return false;
  // YRpp Action::Attack=5. The real virtual call owns legality and modifiers.
  if(action!=5)return false;
 }
 out=mopatrol::NodeOrder::attack(hover?target:cell,hover!=0);return true;
}
static bool graphRoute(unsigned i,bool closed,bool allowPromoted=false){
 const auto&a=actors[i];mopatrol::Path found;
 auto reader=[](uint32_t at,void*out,size_t n){return read(at,out,n);};
 const int start=closed?loopStart:-1;
 if(mopatrol::routeOrders(reader,house,{a.pointer,a.id},orders,int(pointCount),found,start,nullptr,&graphFailure))return true;
 if(!closed&&!allowPromoted)return false;
 // Native PlanConnect may promote the Move suffix to AttackMove; it must
 // preserve every other payload. Vera20k planning_promote_patrol (639CB0).
 mopatrol::NodeOrder promoted[airevents::MaxPoints];std::copy_n(orders,pointCount,promoted);
 for(unsigned n=unsigned(loopStart);n<pointCount;++n)if(promoted[n].mission==2)promoted[n].mission=29;
 return mopatrol::routeOrders(reader,house,{a.pointer,a.id},promoted,int(pointCount),found,start,nullptr,&graphFailure);
}
static bool localGraph(bool initial){
 graphFailure=0;uint8_t editor=0;if(!read(PlanningActive,&editor,1)||editor!=(localKey?0:1)||!count){graphFailure=1;return false;}
 mopatrol::Actor cohort[airevents::MaxActors];
 auto reader=[](uint32_t at,void*out,size_t n){return read(at,out,n);};
 for(unsigned i=0;i<count;++i){const auto&a=actors[i];if(!valid(a)){graphFailure=2;return false;}cohort[i]={a.pointer,a.id};}
 if(initial){if(mopatrol::empty(reader,house,cohort,int(count)))return true;graphFailure=3;return false;}
 if(!pointCount||nodeAt!=pointCount){graphFailure=4;return false;}
 for(unsigned i=0;i<count;++i)if(!graphRoute(i,loopStart>=0&&i<connectAt,loopStart>=0&&connectAt>0))return false;
 if(!mopatrol::exclusive(reader,house,cohort,int(count))){graphFailure=5;return false;}graphFailure=0;return true;
}
static bool graphReady(bool initial){
 if(localGraph(initial)){lastGraphFailure=0;return true;}
 if(graphFailure!=lastGraphFailure){lastGraphFailure=graphFailure;report(airevents::WaitingGraph,graphFailure);}
 return false;
}
static bool validate(const intent::EventOrder&o){
 if(connecting){
  if(!enabled()||epoch!=match||house!=lastHouse||!moOrdersContext()||loopStart<0||connectAt>=count||nodeAt!=pointCount)return false;
  const auto&a=actors[connectAt];
  return valid(a)&&graphRoute(connectAt,false,connectAt>0)&&o.domain==vanilla::Domain::Waypoints&&
   o.eventKind==vanilla::EventType::PlanConnect&&o.player==get<int>(house+0x30)&&uint32_t(o.a)==a.id&&
   o.tagA==0x34&&uint32_t(o.b)==orders[loopStart].destination&&o.tagB==11;
 }
 if(committing)return enabled()&&epoch==match&&house==lastHouse&&moOrdersContext()&&localKey&&localReleased&&
  o.domain==vanilla::Domain::NoOptions&&o.eventKind==vanilla::EventType::PlanCommit&&o.player==get<int>(house+0x30)&&localGraph(false);
 if(!submitting)return true;
 return enabled()&&epoch==match&&house==lastHouse&&moOrdersContext()&&actorAt<count&&nodeAt<pointCount&&valid(actors[actorAt])&&targetCurrent(nodeAt)&&
  o.domain==vanilla::Domain::MegaMission&&o.appendWaypoint&&o.player==get<int>(lastHouse+0x30)&&uint32_t(o.a)==actors[actorAt].id&&
  o.tagA==0x34&&orders[nodeAt].matches(o.mission,uint32_t(o.b),o.tagB,uint32_t(o.c),o.tagC,uint32_t(o.d),o.nearestTag);
}
static unsigned selectedAircraftPointers(uint32_t(&pointers)[airevents::MaxActors]){
 const Vec list=vec(0xA8ECB8);
 if(list.count<=0||list.count>int(airevents::MaxActors)||
    !readLiveWorld(list.items,pointers,size_t(list.count)*sizeof pointers[0]))return 0;
 return unsigned(list.count);
}
static bool sameSelection(){
 uint32_t selected[airevents::MaxActors]{},captured[airevents::MaxActors]{};
 if(selectedAircraftPointers(selected)!=count||!count)return false;
 for(unsigned i=0;i<count;++i){
  if(!valid(actors[i]))return false;
  captured[i]=actors[i].pointer;
 }
 if(std::equal(selected,selected+count,captured))return true;
 std::sort(selected,selected+count);std::sort(captured,captured+count);
 return std::equal(selected,selected+count,captured);
}
static bool held(){
 uint8_t keys[256]{};for(unsigned k=0;k<256;++k)keys[k]=(GetKeyState(int(k))&0x8000)!=0;
 auto bindings=nativekeys::load([](uint32_t at,void*out,size_t n){return read(at,out,n);});
 return bindings.heldWithExtraModifiers(nativekeys::Planning,keys);
}
static unsigned planningPrimary(unsigned pressed=0){
 uint8_t keys[256]{};for(unsigned k=0;k<256;++k)keys[k]=(GetKeyState(int(k))&0x8000)!=0;
 if(pressed&&pressed<256)keys[pressed]=1;
 auto bindings=nativekeys::load([](uint32_t at,void*out,size_t n){return read(at,out,n);});
 for(auto binding:bindings.keys[nativekeys::Planning])if(binding&&(!pressed||(binding&255)==pressed)&&
  (pressed?planning.nativeHeld(keys,binding):nativekeys::Bindings::matchesWithExtraModifiers(binding,keys)))return binding&255;
 return 0;
}
static InputFailure capture(MSG*msg,unsigned independentKey){
 uint32_t selected[airevents::MaxActors]{},ids[airevents::MaxActors]{};
 const unsigned selectedCount=selectedAircraftPointers(selected);
 if(!selectedCount)return InputFailure::Selection;
 for(unsigned i=0;i<selectedCount;++i){
  if(const auto reason=aircraftStateReason(selected[i],ids[i]);reason!=InputFailure::None)return reason;
  if(!manualVersions.trackable(ids[i]))return InputFailure::ManualToken;
 }
 uint8_t editor=0;
 if(!read(PlanningActive,&editor,1)||editor!=(independentKey?0:1)||!planning.capture(msg,true,PlanningActive))
  return InputFailure::Editor;
 if(!independentKey&&!planning.native){planning.reset();return InputFailure::Key;}
 if(independentKey)planning.native=false;
 localKey=independentKey;localReleased=localReady=false;graphProbeAt=0;
 epoch=match;house=lastHouse;started=lastProgress=sampleClock(sh);releasedAt=0;pointCount=nodeAt=actorAt=accepted=0;
 count=selectedCount;preview={};lastGraphFailure=0;
 int32_t xyz[3]{};if(readLiveWorld(selected[0]+0x9C,xyz,sizeof xyz)){preview.startX=xyz[0];preview.startY=xyz[1];preview.startZ=xyz[2];}
 for(unsigned i=0;i<count;++i){const uint32_t p=selected[i];if(!localKey)cancelNative(p,false);actors[i]={p,ids[i],manualVersions.get(ids[i])};}
 return InputFailure::None;
}
static void releaseLocal(DWORD now){
 if(localReleased)return;
 localReleased=true;releasedAt=now;down=false;
 if(!pointCount){reset();return;}
 publishPreview(true);report(airevents::Released);
}
static bool forwardPlanningRelease(const MSG*msg){
 if(!count||planning.draining||!(msg->message==WM_KEYUP||msg->message==WM_SYSKEYUP)||
    msg->hwnd!=planning.window||!planning.sameContext())return false;
 const unsigned vk=unsigned(msg->wParam)&255;
 if(localKey?vk!=localKey:!planning.primary[vk])return false;
 uint8_t editor=0;
 const bool known=read(PlanningActive,&editor,1)&&editor<=1;
 if(localKey){
  if(known&&!editor){releaseLocal(sampleClock(sh));return true;}
  if(known){localKey=0;localReleased=false;planning.native=true;publishPreview(true);}
 }
 if(planning.physicalHeld(vk))return false;
 const bool ready=nodeAt==pointCount&&(loopStart<0||connectAt==count);
 if(known&&editor&&(planning.count||!ready))return false;
 // The real key-down reached the game. Hand the matching release straight
 // through when the queue is complete, even if the roster missed this frame.
 // Only a known active editor with append work remaining needs deferral.
 if(ready&&pointCount){report(airevents::Released);count=0;}
 down=false;planning={};reset();return true;
}
static bool message(MSG*msg){
 auto swallow=[&](){msg->message=WM_NULL;msg->wParam=msg->lParam=0;return true;};
 if(!localKey&&planning.message(msg,count||down)){
  if(!planning.physicalHeld())down=false;
  return true;
 }
 if(planning.draining)return false;
 const auto edge=moorders::gestureMouseEdge(msg->message,uintptr_t(msg->wParam));
 const bool keyDown=msg->message==WM_KEYDOWN||msg->message==WM_SYSKEYDOWN;
 const unsigned vk=unsigned(msg->wParam)&255;
 if(localKey&&vk==localKey&&keyDown&&(msg->lParam&(1u<<30)))return false;
 // Let the real planning-key down reach the game's UI, even for aircraft.
 // Native mode entry and aircraft click admission are separate boundaries.
 // Capture on the first mouse down, after the game has had its own key edge.
 // If mode entry really failed, the existing independent path is still
 // available, with exactly one explicit commit on the real key release.
 if(count&&edge.down&&edge.button!=4&&edge.button!=6){reset();return false;}
 if(count&&keyDown&&(msg->wParam==VK_ESCAPE||((msg->wParam=='S'||msg->wParam=='D'||msg->wParam=='X')&&!planning.primary[unsigned(msg->wParam)&255]))){reset();return false;}
 if(pending()&&(!enabled()||!moOrdersContext(true)||epoch!=match||house!=lastHouse)){reset();return false;}
 if(down&&edge.up&&edge.button==button){
  down=false;int x=0,y=0,px=0,py=0,z=0;uint32_t hover=0;
  if(!sameSelection()){reset(airevents::Invalid,InputFailure::Selection);return swallow();}
  if(!moOrdersContext(true)){reject(InputFailure::Context);return swallow();}
  if(!formationPoint(msg,x,y,px,py,nullptr,&hover,&z)){reject(InputFailure::Viewport);return swallow();}
  const uint32_t cell=uint32_t(y/256*1000+x/256);
  if(loopStart>=0){report(airevents::Recorded);return swallow();}
  // Closing a captured ground Move node takes precedence over another Move.
  // A force-attack click remains an attack, not a duplicate or loop.
  if(!hover&&!(GetKeyState(17)&0x8000)){
   for(unsigned n=0;n+1<pointCount;++n)if(orders[n].matches(2,0,0,cell,11,cell,11)){
    loopStart=int(n);started=sampleClock(sh);publishPreview();report(airevents::Recorded);return swallow();
   }
  }
  mopatrol::NodeOrder order;
  if(!typedClick(cell,hover,order)){reject(InputFailure::Action);return swallow();}
  if(pointCount&&orders[pointCount-1].matches(order.mission,order.target,order.targetTag,order.destination,order.destinationTag,order.nearest,order.nearestTag)){report(airevents::Recorded);return swallow();}
  // Retail 638CE0: a ground Attack is continual and may not have a successor.
  if(pointCount&&orders[pointCount-1].mission==1&&orders[pointCount-1].targetTag==11){reject(InputFailure::AttackTail);return swallow();}
  if(pointCount>=airevents::NativePoints){report(airevents::Full,count);return swallow();}
  targetPointers[pointCount]=hover;preview.points[pointCount]={x,y,z,order.mission==1?(order.targetTag==11?2:1):0};orders[pointCount++]=order;started=sampleClock(sh);publishPreview();report(airevents::Recorded);return swallow();
 }
 // Once the actual planning key is owned, Ctrl/Shift changes must not
 // disqualify the key chord or leak its paired click to vanilla.
 const bool editing=count?(localKey?!localReleased:planning.physicalHeld()):held();
 if(!edge.down||(edge.button!=4&&edge.button!=6)||!enabled()||localReleased||!editing)return false;
 if(!moOrdersContext(true)||moOrdersPending()||formationView.active){
  // An already-owned gesture must not leak into vanilla on a busy frame.
  if(count){reject(InputFailure::Context);return swallow();}
  return false;
 }
 int x=0,y=0,px=0,py=0;uint32_t hover=0;
 if(!count&&!formationPoint(msg,x,y,px,py,nullptr,&hover))return false;
 // Unlike the patrol gesture, this used to leak the click to vanilla UI
 // whenever the world index missed the exact input frame. Capture the
 // physical selection now; defer indexed command admission until Runtime tick.
 if(count){
  if(!sameSelection()){reject(InputFailure::Selection);return swallow();}
 }else{
  uint8_t editor=0;
  if(!read(PlanningActive,&editor,1)||editor>1){reject(InputFailure::Editor);return false;}
  const unsigned key=editor?0:planningPrimary();
  if(!editor&&!key){reject(InputFailure::Key);return false;}
  if(const auto failure=capture(msg,key);failure!=InputFailure::None){reject(failure);return false;}
 }
 down=true;button=edge.button;return swallow();
}
static bool finishNativeRelease(uint32_t currentHouse){
 if(localKey||!planning.count||nodeAt!=pointCount||(loopStart>=0&&connectAt!=count))return false;
 for(unsigned i=0;i<count;++i)if(!valid(actors[i])){reset();return true;}
 // The append queue is already ordered. Let native UI enqueue its one
 // House-wide PlanCommit, even if the indexed roster has since gone stale.
 if(!planning.finish(currentHouse))return false;
 report(airevents::Released);count=0;reset();return true;
}
static void tick(uint32_t currentHouse,int frame,DWORD now,bool indexed=true){
 if(planning.draining){planning.reset();return;}
 if(!pending())return;
 if(!enabled()||epoch!=match||house!=currentHouse||!moOrdersContext(true)){reset();return;}
 if(localKey&&!localReleased&&!(GetKeyState(int(localKey))&0x8000)){
  releaseLocal(now);if(!pending())return;
 }
 if(DWORD(now-started)>30000&&!localReleased){reset();return;}
 // Keep the original Z key-up owned only while append packets are making
 // progress. Failure to materialize a node must never strand native editor.
 if(planning.count&&!planning.physicalHeld()){
  if(!releasedAt)releasedAt=now;
  down=false; // A click held past release must not hold the native editor open.
  if(!pointCount){reset();return;}
  if(finishNativeRelease(currentHouse))return;
  // Also recover a completed node queue whose final native commit/replay
  // cannot be posted; no pending input may own the real Z-up indefinitely.
  if(DWORD(now-releasedAt)>2500||(DWORD(now-lastProgress)>1200&&DWORD(now-releasedAt)>750)){
   reset(airevents::Partial);return;
  }
 }
 if(localKey&&localReleased&&DWORD(now-releasedAt)>3000&&DWORD(now-lastProgress)>3000){reset(airevents::Partial);return;}
 if(!indexed||!moOrdersContext())return;
 if(localKey&&!localReleased&&pointCount&&DWORD(now-previewAt)>=100)publishPreview();
 if(localKey){
  // Each completed click can append its node on the next admitted tick.
  // The key release closes the route, not the append queue. Waiting between
  // clicks is not a stalled delivery, and a late release gets its own grace.
  if(!pointCount){if(localReleased&&!down)reset();return;}
  if(!localReady){
   if(!sameSelection()){reset();return;}
   if(graphProbeAt&&DWORD(now-graphProbeAt)<50)return;
   graphProbeAt=now;if(!graphReady(true))return;
   for(unsigned i=0;i<count;++i){auto&a=actors[i];cancelNative(a.pointer,false);a.token=manualVersions.get(a.id);}
   localReady=true;lastProgress=now;
  }
 }
 // Validate each actor only at its own native submission boundary. Re-reading
 // every selected object on every fast game frame multiplies RPM traffic by
 // selection size; key-up and final commit still validate the whole cohort.
 while(nodeAt<pointCount&&outgoingRoom()>0){
  auto&a=actors[actorAt];const auto&order=orders[nodeAt];
  if(!targetCurrent(nodeAt)){reset(airevents::Invalid,InputFailure::Target);return;}
  bool sent=false;runtimeunwind::run([&]{submitting=true;sent=nativeMission(currentHouse,a.id,order.mission,order.target,order.destination,order.destinationTag,order.nearest,order.nearestTag,taskarbiter::Owner::Generic,nullptr,order.targetTag,OrderAuthority::Local,true);},[&]{submitting=false;});
  if(!sent){if(!valid(a)){reset();return;}break;}
  lastProgress=now;++accepted;if(!actorAt)inputFeedback(a.pointer,0,false); // once per clicked node, never on arrival
  if(++actorAt==count){actorAt=0;++nodeAt;}report(airevents::Sending);
 }
 if(loopStart>=0&&nodeAt==pointCount&&connectAt<count){
  if(!outgoingRoom()||(graphProbeAt&&DWORD(now-graphProbeAt)<50))return;
  graphProbeAt=now;if(!graphReady(false))return;
  const auto&a=actors[connectAt];
  actorFrameArbiter.begin(match,frame);
  if(!actorFrameArbiter.canIssue(a.id,a.token)||!actorLeaseArbiter.canIssue(match,frame,a.id,a.pointer,a.token,taskarbiter::Owner::Generic))return;
  intent::EventOrder connect{};connect.domain=vanilla::Domain::Waypoints;connect.player=get<int>(house+0x30);
  connect.eventKind=vanilla::EventType::PlanConnect;connect.a=a.id;connect.tagA=0x34;connect.b=orders[loopStart].destination;connect.tagB=11;
  bool sent=false;runtimeunwind::run([&]{connecting=moAirConnect=true;sent=submitConstructed(connect);},[&]{connecting=moAirConnect=false;});
  if(sent){actorFrameArbiter.record(a.id,a.token,taskarbiter::Owner::Generic);++connectAt;++accepted;lastProgress=now;report(airevents::Sending);}
  return;
 }
 if(loopStart>=0){
  if(connectAt!=count)return;
  if(localKey?!localReleased:planning.physicalHeld())return;
 }
 if(localKey&&localReleased&&!down&&nodeAt==pointCount){
  // Like native ground patrol, verify that every appended event actually
  // materialized. House-wide Commit is never sent for a rejected/foreign graph.
  if(!outgoingRoom()||(graphProbeAt&&DWORD(now-graphProbeAt)<50))return;
  graphProbeAt=now;
  // A missing or mismatched graph is a waiting observation, not a command
  // rejection. Revalidate again at both real native submission boundaries.
  if(!graphReady(false))return;
  intent::EventOrder commit{};commit.domain=vanilla::Domain::NoOptions;commit.player=get<int>(house+0x30);commit.eventKind=vanilla::EventType::PlanCommit;
  bool sent=false;runtimeunwind::run([&]{committing=true;sent=submitConstructed(commit);},[&]{committing=false;});
  if(!sent)return;
  report(airevents::Committed);count=pointCount=nodeAt=actorAt=button=accepted=0;reset();return;
 }
 if(!down&&planning.count&&!planning.physicalHeld())finishNativeRelease(currentHouse);
}
}
static bool validateDirectAirSubmission(const intent::EventOrder&o){return directair::validate(o);}
static void resetDirectAir(){directair::reset();}
static bool directAirPending(){return directair::pending();}
