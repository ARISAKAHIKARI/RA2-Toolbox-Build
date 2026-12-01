#pragma once
// Included after pointerLocation, nativeMission and the game-thread roster.
// No Selectable edits, mission-field writes, native receiver calls or hooks.
#include "child_control_policy.h"
static childcontrol::Selection childSelection;
static childcontrol::Tasks childTasks;
static uint32_t childMatch=0,childHouse=0;
static bool childVoicePending=false;static DWORD childSelectionChecked=0;static bool childSelectionCheckValid=false;
static typekeys::TypeSet childTypeSeeds;static DWORD childTypeSeedAt=0;static bool childTypeSeeded=false;
static void resetChildControl(){childSelection.clear();childTasks.clear();childMatch=childHouse=0;childVoicePending=false;childTypeSeeds.clear();childTypeSeeded=false;childSelectionCheckValid=false;}
static bool childControlPending(){return childTasks.count!=0;}
static bool childControlEnabled(bool* stable=nullptr){
 if(stable)*stable=true;
 if(!sh||!sh->foreground||sh->stop||!readonly::commands(sh)||privateOutActive())return false;
 const long seq=sh->pointerPolicySeq;MemoryBarrier();
 const auto policy=sh->pointerPolicy;MemoryBarrier();
 if((seq&1)||seq!=sh->pointerPolicySeq){if(stable)*stable=false;return false;}
 return policy.match==match&&
  policy.enabled&&(policy.bindings.enabled&pointerinput::ChildControlEnabled);
}
static childcontrol::Identity childControlIdentity(uint32_t house,uint32_t id){
 using K=childcontrol::Kind;
 const uint32_t p=worldByID(id);
 if(!p||!own(p,house)||get<uint32_t>(p+0x10)!=id)return {};
 const int k=kind(p);
 if(k!=0&&k!=1)return {};
 const uint32_t type=typeOf(p,k);
 char name[24]{};
 if(!type||!readLiveWorld(type+0x24,name,23))return {};
 K child=K::None;
 if(k==0&&get<bool>(type+0xD54)){
  if(!strcmp(name,"HORNET"))child=K::CarrierAircraft;
  else if(!strcmp(name,"ASW"))child=K::AntiSubAircraft;
 }else if(k==1&&!strcmp(name,"SLAV"))child=K::Slave;
 if(child==K::None)return {};
 const uint32_t parent=get<uint32_t>(p+(k==0?0x2D4:0x2DC));
 if(!parent||!worldObjects.contains(parent)||!own(parent,house))return {};
 const uint32_t parentID=get<uint32_t>(parent+0x10);
 if(!parentID||worldByID(parentID)!=parent)return {};
 return {match,house,id,p,parent,parentID,manualVersions.get(id),child};
}
// Validate only the existing cohort against an admitted roster. Keep a
// returning/docked child selected if its identity and lifetime still match;
// it cannot receive a new order until it is active on the map.
static void childRefreshSelection(uint32_t house){
 childSelection.refresh([&](const childcontrol::Identity& previous){
  auto current=childControlIdentity(house,previous.id);
  if(!current.valid()||!current.sameSelection(previous))return childcontrol::Identity{};
  int hp=0;uint8_t alive=0;
  if(!readLiveWorld(current.pointer+0x6C,&hp,4)||!readLiveWorld(current.pointer+0x90,&alive,1))return previous;
  return hp>0&&alive?current:childcontrol::Identity{};
 });
}
static void childControlTick(uint32_t house,int frame,bool ready){
 using namespace childcontrol;
 bool stable=true;const bool enabled=childControlEnabled(&stable);if(!stable)return;
 if(!enabled||!eventdelivery::mayQueue(snap.session)||snap.chat||
    (childMatch&&(childMatch!=match||childHouse!=house))){
  resetChildControl();return;
 }
 if(!ready||!commandRosterReady()||!simulationReady())return;
 const DWORD now=sampleClock(sh);
 // Opportunistic: never request a full index solely to maintain selection.
 if(childSelection.count&&(!childSelectionCheckValid||DWORD(now-childSelectionChecked)>=250)){
  childSelectionChecked=now;childSelectionCheckValid=true;childRefreshSelection(house);
 }
 if(!childTasks.count)return;
 childTasks.service(frame,[&](int index,Lease& lease){
  Observation o{};o.sessionAllowed=true;o.network=eventdelivery::isMultiplayer(snap.session);o.available=true;
  o.identity=childControlIdentity(house,lease.actor.id);o.eligible=o.identity.valid()&&live(o.identity.pointer);
  uint32_t target=0;
  if(o.eligible){
   const uint32_t p=o.identity.pointer;
   o.hasAmmo=o.identity.kind==Kind::Slave||get<int>(p+0x2FC)!=0;
   const int mission=get<int>(p+0xAC),queued=get<int>(p+0xB4);
   if(lease.intent==Intent::Attack){
    target=worldByID(lease.target);
    o.targetValid=target&&target==lease.targetPointer&&live(target)&&nativeEnemy(target,house);
    o.matching=(mission==1||queued==1)&&get<uint32_t>(p+0x2B4)==target;
   }else{
    const int x=int(lease.target%1000),y=int(lease.target/1000);
    const uint32_t cell=readMapCell(x,y);
    o.targetValid=cell!=0;
    o.matching=(mission==2||queued==2)&&get<uint32_t>(p+0x5A4)==cell;
    o.arrived=get<int>(p+0x9C)/256==x&&get<int>(p+0xA0)/256==y;
   }
  }
  const auto action=lease.observe(o,frame);
  if(action==Decision::Release){childTasks.release(index);return false;}
  if(action!=Decision::Submit)return false;
  if(!outgoingRoom())return true;
  const bool attack=lease.intent==Intent::Attack;
  if(nativeMission(house,lease.actor.id,attack?1:2,
      attack?lease.target:0,attack?0:lease.target,attack?0:11,0,0,
      taskarbiter::Owner::Generic,nullptr,-1,OrderAuthority::Local,false,false,true)){
   lease.submitted(frame);
   if(childVoicePending&&lease.sends==1){for(int n=0;n<childSelection.count;++n)if(childSelection.items[n].id==lease.actor.id){childVoicePending=false;inputFeedback(lease.actor.pointer,target,false);break;}}
  }
  return true;
 });
}
// Visual query only: native point resolution does not need the world index.
static long childCursorSeen=-1;
static uint32_t childCursorSeenMatch=0;
static bool childCursorPending(){
 return sh&&sh->foreground&&!(sh->childCursorPointSeq&1)&&
  (childCursorSeenMatch!=match||childCursorSeen!=sh->childCursorPointSeq);
}
static void childCursorPreview(uint32_t house,int frame,DWORD now){
 if(!childCursorPending())return;
 const long seq=sh->childCursorPointSeq;MemoryBarrier();const auto p=sh->childCursorPoint;MemoryBarrier();
 if(seq!=sh->childCursorPointSeq)return;
 childCursorSeen=seq;childCursorSeenMatch=match;int definition=-1;
 nativeviewportprojection::Transform view{};uint8_t tools[5]{};
 int nativeCount=-1;
 if(childControlEnabled()&&nativeReady()&&simulationReady()&&!snap.chat&&p.match==match&&p.house==house&&
    p.frame>=0&&frame>=p.frame&&DWORD(now-p.tick)<=100&&nativeViewTransform(view)&&p.generation==view.generation&&
    readLiveWorld(0xA8ECB8+16,&nativeCount,4)&&nativeCount==0&&
    readLiveWorld(0x87F7E8+0x11B0,tools,sizeof tools)&&!tools[0]&&!tools[1]&&!tools[2]&&!tools[3]&&!tools[4]){
  pointerinput::Intent i{};i.x=p.x;i.y=p.y;i.width=p.width;i.height=p.height;i.cameraX=p.cameraX;i.cameraY=p.cameraY;
  const auto oldCell=pointerCell,oldTarget=pointerTarget,oldID=pointerTargetID;const int oldZ=pointerGroundZ;
  if(pointerLocation(i,nullptr,false)){
   const uint32_t hit=pointerTarget;bool child=false,active=false;
   if(hit&&own(hit,house)&&live(hit)){
    const int k=kind(hit);const uint32_t t=typeOf(hit,k);char id[24]{};
    if((k==0||k==1)&&t&&readLiveWorld(t+0x24,id,23)){
     const uint32_t parent=get<uint32_t>(hit+(k==0?0x2D4:0x2DC));
     // Only the exact native object hit is used for preview. The real click
     // independently verifies the child and parent identities against the roster.
     child=parent>=0x10000&&((k==0&&get<bool>(t+0xD54)&&(!strcmp(id,"HORNET")||!strcmp(id,"ASW")))||(k==1&&!strcmp(id,"SLAV")));
    }
   }
   if(childMatch==match&&childHouse==house)for(int n=0;n<childSelection.count&&!active;++n){
    const auto&a=childSelection.items[n];uint32_t uid=0,owner=0;int hp=0;uint8_t onMap=0,limbo=1,alive=0;
    active=readLiveWorld(a.pointer+0x10,&uid,4)&&uid==a.id&&readLiveWorld(a.pointer+0x21C,&owner,4)&&owner==house&&
     readLiveWorld(a.pointer+0x6C,&hp,4)&&hp>0&&readLiveWorld(a.pointer+0x74,&onMap,1)&&onMap&&
     readLiveWorld(a.pointer+0x81,&limbo,1)&&!limbo&&readLiveWorld(a.pointer+0x90,&alive,1)&&alive;
   }
   if(child)definition=17;else if(active&&!hit)definition=18;else if(active&&hit&&nativeEnemy(hit,house))definition=20;
  }
  pointerCell=oldCell;pointerTarget=oldTarget;pointerTargetID=oldID;pointerGroundZ=oldZ;
 }
 InterlockedIncrement(&sh->childCursorHintSeq);sh->childCursorHintPoint=p;sh->childCursorHintDefinition=definition;
 MemoryBarrier();InterlockedIncrement(&sh->childCursorHintSeq);
}
static bool childControlPointerOperation(int operation){
 return pointerinput::childSelectionOperation(operation)||operation==pointerinput::ChildOrder;
}
static int childPublishSelection(const childcontrol::Selection&next){
 childSelection=next;childMatch=match;childHouse=lastHouse;childSelectionCheckValid=false;
 for(int n=0;n<next.count;++n){sh->pointer.sourceTokens[n]=next.items[n].id;sh->pointer.sourceTokens[childcontrol::Capacity+n]=next.items[n].pointer;}
 return next.count;
}
static childcontrol::Selection childCurrentSelection(){
 childcontrol::Selection current;
 if(childMatch==match&&childHouse==lastHouse){childRefreshSelection(lastHouse);current=childSelection;}
 return current;
}
static int childSelectType(const pointerinput::Intent&i,DWORD now){
 using namespace childcontrol;
 if(childMatch!=match||childHouse!=lastHouse||!childSelection.count)return -4;
 const bool global=(i.bindings&pointerinput::ChildTypeGlobal)!=0;
 const uint32_t tactical=get<uint32_t>(0x887324);
 if(!global&&(!tactical||!nativeDependencyReady(0x6D2140)||i.cameraX!=get<int>(tactical+0xB0)||i.cameraY!=get<int>(tactical+0xB4)))return -4;
 if(!global||!childTypeSeeded||DWORD(now-childTypeSeedAt)>keygesture::Window+150){
  childTypeSeeds.clear();const auto current=childCurrentSelection();
  for(int n=0;n<current.count;++n){const auto p=current.items[n].pointer;childTypeSeeds.add(typeOf(p,kind(p)));}
  childTypeSeedAt=now;childTypeSeeded=true;
 }
 Selection next;const auto all=vec(0xA8EC78);
 for(int n=0;n<all.count&&next.count<childcontrol::Capacity;++n){const uint32_t p=item(all,n);if(!p||!worldObjects.contains(p)||!own(p,lastHouse)||!live(p))continue;
  const int k=kind(p);if((k!=0&&k!=1)||!childTypeSeeds.contains(typeOf(p,k)))continue;
  const auto a=childControlIdentity(lastHouse,get<uint32_t>(p+0x10));if(!a.valid())continue;
  if(!global){POINT pt{};if(!call<bool>(0x6D2140,tactical,(const void*)(p+0x9C),&pt))continue;}
  next.add(a);
 }
 if(!global&&(get<uint32_t>(0x887324)!=tactical||i.cameraX!=get<int>(tactical+0xB0)||i.cameraY!=get<int>(tactical+0xB4)))return -4;
 if(!next.count)return -4;
 return childPublishSelection(next);
}
static int childRegisterOrder(int frame,bool attack,bool nativeFollow=false);
static int childControlBox(const pointerinput::Intent&i,int frame){
 using namespace childcontrol;
 static_assert(childcontrol::Capacity==pointerinput::ChildSelectionCapacity,"selection ABI capacity");
 nativeviewportprojection::Transform view{};
 const uint32_t tactical=get<uint32_t>(0x887324);
 if(!tactical||!nativeViewTransform(view)||!nativeDependencyReady(0x6D2140)||
    i.width!=get<int>(0x8A00A4)||i.height!=get<int>(0x8A00A8)||
    i.cameraX!=get<int>(tactical+0xB0)||i.cameraY!=get<int>(tactical+0xB4))return -4;
 const int x0=i.operation==pointerinput::ChildBox?int(i.sources[0].id):i.x;
 const int y0=i.operation==pointerinput::ChildBox?int(i.sources[0].pointer):i.y;
 if(!nativeviewportprojection::contains(view.physical,x0,y0)||!nativeviewportprojection::contains(view.physical,i.x,i.y)||
    nativeSidebarUIHit(x0,y0)||nativeSidebarUIHit(i.x,i.y))return -4;
 const int l=x0<i.x?x0:i.x,r=x0>i.x?x0:i.x,t=y0<i.y?y0:i.y,b=y0>i.y?y0:i.y;
 const bool click=r-l<=5&&b-t<=5;
 const bool ordinary=(i.bindings&pointerinput::ChildNativeClick)!=0;
 // No selection/order is derived from a build placement or an invalid hit.
 if(ordinary){uint8_t tools[5]{};if(!readLiveWorld(0x87F7E8+0x11B0,tools,sizeof tools)||tools[0]||tools[1]||tools[2]||tools[3]||tools[4])return -4;}
 if(ordinary&&click&&!pointerLocation(i))return -4;
 const uint32_t hit=ordinary&&click?pointerTarget:0;
 Selection next;int best=INT32_MAX;
 // Native Techno roster is scanned once per explicit box release, not per frame.
 if(ordinary&&click&&hit){
  // ProcessClickCoords already identified an object. Respect that exact hit,
  // rather than scanning every child and guessing from overlapping anchors.
  if(own(hit,lastHouse)&&live(hit)){
   auto a=childControlIdentity(lastHouse,get<uint32_t>(hit+0x10));
   if(a.valid()&&a.pointer==hit)next.add(a);
  }
 }else{
 const auto all=vec(0xA8EC78);
 for(int n=0;n<all.count;++n){
  const uint32_t p=item(all,n);
  if(!p||!worldObjects.contains(p)||!own(p,lastHouse)||!live(p))continue;
  const int k=kind(p);if(k!=0&&k!=1)continue;
  auto a=childControlIdentity(lastHouse,get<uint32_t>(p+0x10));if(!a.valid())continue;
  POINT pt{};if(!call<bool>(0x6D2140,tactical,(const void*)(p+0x9C),&pt))continue;
  int x=view.logical.x+pt.x,y=view.logical.y+pt.y;
  if(!nativeviewportprojection::viewToScreen(view,x,y)||!nativeviewportprojection::contains(view.physical,x,y))continue;
  if(click){
   int dx=x-i.x,dy=y-i.y;if(dx<-14||dx>14||dy<-14||dy>14)continue;
   int distance=dx*dx+dy*dy;if(distance>=best)continue;
   best=distance;next.clear();next.add(a);
  }else if(x>=l&&x<=r&&y>=t&&y<=b)next.add(a);
 }
 }
 if(!nativeViewTransformUnchanged(view)||get<uint32_t>(0x887324)!=tactical||
    i.cameraX!=get<int>(tactical+0xB0)||i.cameraY!=get<int>(tactical+0xB4))return -4;
 if(ordinary&&click){
  const bool ownHit=hit&&own(hit,lastHouse),enemyHit=hit&&live(hit)&&nativeEnemy(hit,lastHouse);
  // Prefer the actual native object hit over an overlapping approximate air anchor.
  const bool childHit=next.count&&(!hit||hit==next.items[0].pointer);
  const bool selected=childMatch==match&&childHouse==lastHouse&&childCurrentSelection().count;
  const auto action=clickAction(childHit,ownHit,enemyHit,!hit,selected,(i.bindings&pointerinput::Shift)!=0);
  if(action==ClickAction::Move||action==ClickAction::Attack)return childRegisterOrder(frame,action==ClickAction::Attack,true);
  if(action==ClickAction::Ignore)return -4;
  if(action==ClickAction::Clear)next.clear();
 }
 childTypeSeeded=false;
 if(i.bindings&pointerinput::Shift){auto current=childCurrentSelection();current.merge(next,click);return childPublishSelection(current);}
 return childPublishSelection(next);
}
static int childControlPointer(const pointerinput::Intent&i,int frame,DWORD now){
 using namespace childcontrol;
 if(!childControlEnabled()||!eventdelivery::mayQueue(snap.session)||!simulationReady()||
    i.match!=match||i.house!=lastHouse||i.inputSerial!=sh->pointer.cancelSerial||
    i.count!=0||!pointerinput::clickFresh(i.operation,i.bindings,false,false,i.tick,now,i.frame,frame))
  return -7;
 if(i.operation==pointerinput::ChildClear){
  nativeviewportprojection::Transform view{};
  if(!nativeViewTransform(view)||!nativeviewportprojection::contains(view.physical,i.x,i.y)||nativeSidebarUIHit(i.x,i.y))return -4;
  childTypeSeeded=false;return childPublishSelection(Selection{});
 }
 if(!commandRosterReady())return -4;
 if(i.operation==pointerinput::ChildType)return childSelectType(i,now);
 if(i.operation==pointerinput::ChildBox||i.operation==pointerinput::ChildPick)return childControlBox(i,frame);
 if(!pointerLocation(i)||childMatch!=match||childHouse!=lastHouse)return -4;
 if(pointerTarget&&(!live(pointerTarget)||!nativeEnemy(pointerTarget,lastHouse)))return -4;
 return childRegisterOrder(frame,pointerTarget!=0);
}
static int childRegisterOrder(int frame,bool attack,bool nativeFollow){
 using namespace childcontrol;
 const uint32_t target=attack?pointerTargetID:pointerCell;
 if(!target||(attack&&(!pointerTarget||!live(pointerTarget)||!nativeEnemy(pointerTarget,lastHouse))))return -4;
 int accepted=0;
 childRefreshSelection(lastHouse);
 for(int n=0;n<childSelection.count;++n){
  const auto a=childSelection.items[n];
  if(!live(a.pointer))continue;
  const int lead=nativeLeadFrames(nativeFollow,get<bool>(a.pointer+0x83));
  if(childTasks.begin(a,attack?Intent::Attack:Intent::Move,target,attack?pointerTarget:0,frame,lead))sh->pointer.sourceTokens[2+accepted++]=a.id;
 }
 if(!accepted)return -4;
 sh->pointer.resolvedCell=attack?0:pointerCell;sh->pointer.resolvedTarget=attack?pointerTargetID:0;
 sh->pointer.sourceTokens[0]=attack?pointerTarget:readMapCell(int(pointerCell%1000),int(pointerCell/1000));
 sh->pointer.sourceTokens[1]=attack?pointerTargetID:0;
 childVoicePending=true;
 // The ordinary tick services the group once, after mailbox acknowledgement.
 return accepted;
}
