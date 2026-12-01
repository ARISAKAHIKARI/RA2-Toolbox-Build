#pragma once
// Included after pointerLocation, nativeMission and the game-thread roster.
// No Selectable edits, mission-field writes, native receiver calls or hooks.
#include "child_control_policy.h"
static childcontrol::Identity childSelection{};
static childcontrol::Lease childControl;
static void resetChildControl(){childSelection={};childControl.clear();}
static bool childControlPending(){return childControl.active();}
static bool childControlEnabled(){
 if(!sh||!sh->foreground||sh->stop||!readonly::commands(sh)||privateOutActive())return false;
 const long seq=sh->pointerPolicySeq;MemoryBarrier();
 const auto policy=sh->pointerPolicy;MemoryBarrier();
 return !(seq&1)&&seq==sh->pointerPolicySeq&&policy.match==match&&
  policy.enabled&&(policy.bindings.enabled&pointerinput::ChildControlEnabled);
}
static childcontrol::Identity childControlIdentity(uint32_t house,uint32_t id){
 using K=childcontrol::Kind;
 const uint32_t p=worldByID(id);
 if(!p||!own(p,house))return {};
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
static void childControlTick(uint32_t house,int frame,bool ready){
 using namespace childcontrol;
 if(!childControlEnabled()||!eventdelivery::mayQueue(snap.session)||snap.chat||
    (childSelection.valid()&&(childSelection.match!=match||childSelection.house!=house))){
  resetChildControl();return;
 }
 if(!childControl.active())return;
 Observation o{};
 o.sessionAllowed=true;o.network=eventdelivery::isMultiplayer(snap.session);
 o.available=ready&&commandRosterReady()&&simulationReady();
 if(o.available){
  o.identity=childControlIdentity(house,childControl.actor.id);
  o.eligible=o.identity.valid();
  if(o.eligible){
   const uint32_t p=o.identity.pointer;
   o.hasAmmo=o.identity.kind==Kind::Slave||get<int>(p+0x2FC)!=0;
   const int mission=get<int>(p+0xAC),queued=get<int>(p+0xB4);
   if(childControl.intent==Intent::Attack){
    const uint32_t target=worldByID(childControl.target);
    o.targetValid=target&&target==childControl.targetPointer&&live(target)&&!own(target,house);
    o.matching=(mission==1||queued==1)&&get<uint32_t>(p+0x2B4)==target;
   }else{
    const int x=int(childControl.target%1000),y=int(childControl.target/1000);
    const uint32_t cell=readMapCell(x,y);
    o.targetValid=cell!=0;
    o.matching=(mission==2||queued==2)&&get<uint32_t>(p+0x5A4)==cell;
    const int px=get<int>(p+0x9C)/256,py=get<int>(p+0xA0)/256;
    o.arrived=px==x&&py==y;
   }
  }
 }
 const auto action=childControl.observe(o,frame);
 if(action==Decision::Release){childControl.clear();return;}
 if(action!=Decision::Submit)return;
 const bool attack=childControl.intent==Intent::Attack;
 if(nativeMission(house,childControl.actor.id,attack?1:2,
      attack?childControl.target:0,attack?0:childControl.target,attack?0:11,0,0,
      taskarbiter::Owner::Generic,nullptr,-1,OrderAuthority::Local,false,false,true))
  childControl.submitted(frame);
}
static bool childControlPointerOperation(int operation){
 return operation==pointerinput::ChildPick||operation==pointerinput::ChildOrder;
}
static int childControlPointer(const pointerinput::Intent&i,int frame,DWORD now){
 if(!childControlEnabled()||!eventdelivery::mayQueue(snap.session)||!simulationReady()||
    i.match!=match||i.house!=lastHouse||i.inputSerial!=sh->pointer.cancelSerial||
    i.count!=0||!pointerinput::clickFresh(i.operation,i.bindings,false,false,i.tick,now,i.frame,frame))
  return -7;
 if(!commandRosterReady()||!pointerLocation(i))return -4;
 if(i.operation==pointerinput::ChildPick){
  auto next=childControlIdentity(lastHouse,pointerTargetID);
  resetChildControl();
  if(!next.valid()||next.pointer!=pointerTarget)return -4;
  childSelection=next;sh->pointer.resolvedTarget=next.id;return 1;
 }
 const auto identity=childControlIdentity(lastHouse,childSelection.id);
 if(!identity.valid()||!childSelection.same(identity)){resetChildControl();return -4;}
 const bool attack=pointerTarget&&live(pointerTarget)&&!own(pointerTarget,lastHouse);
 const uint32_t target=attack?pointerTargetID:pointerCell;
 if(!childControl.begin(identity,attack?childcontrol::Intent::Attack:childcontrol::Intent::Move,
    target,attack?pointerTarget:0,frame))return -4;
 childControlTick(lastHouse,frame,true);
 sh->pointer.resolvedTarget=childSelection.id;
 return 1; // accepted into the experimental lease, not proof of execution
}
