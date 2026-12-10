#pragma once
// Included after pointerLocation, nativeMission and the game-thread roster.
// No Selectable edits, mission-field writes, native receiver calls or hooks.
#include "child_control_policy.h"
static childcontrol::Tasks childTasks;
static uint32_t childMatch=0,childHouse=0;
static struct {
 offlinetools::Hint hint{};
 uint32_t cell=0;
} childAttackHover;
static int childReject(childcontrol::InputReject reason,int result=-4){
 sh->pointer.sourceTokens[0]=uint32_t(reason);
 return result;
}
static bool childVoicePending=false;
static typekeys::TypeSet childTypeSeeds;static DWORD childTypeSeedAt=0;static bool childTypeSeeded=false;
static void resetChildControl(){childTasks.clear();childMatch=childHouse=0;childVoicePending=false;childTypeSeeds.clear();childTypeSeeded=false;childAttackHover={};}
static bool childControlPending(){return childTasks.count!=0;}
static bool childControlEnabled(bool* stable=nullptr,bool taskOnly=false){
 if(stable)*stable=true;
 if(!sh||sh->stop||!readonly::commands(sh)||privateOutActive()||(!taskOnly&&!sh->foreground))return false;
 const long seq=sh->pointerPolicySeq;MemoryBarrier();
 const auto policy=sh->pointerPolicy;MemoryBarrier();
 if((seq&1)||seq!=sh->pointerPolicySeq){if(stable)*stable=false;return false;}
 if(taskOnly&&!policy.match){if(stable)*stable=false;return false;}
 return policy.match==match&&
  (taskOnly||policy.enabled)&&(policy.bindings.enabled&pointerinput::ChildControlEnabled);
}
static childcontrol::Identity childIdentify(uint32_t house,uint32_t p,uint32_t expectedID,bool visualOnly){
 using K=childcontrol::Kind;
 uint32_t vt=0,id=0,type=0,parent=0,parentID=0;
 if(!readLiveWorld(p,&vt,sizeof vt))return {};
 const int k=vt==0x7E22A4u?0:vt==0x7EB058u?1:-1;
 if(k!=0&&k!=1)return {};
 if(!readLiveWorld(p+0x10,&id,sizeof id)||!id||(expectedID&&expectedID!=id)||!own(p,house)||
    !readLiveWorld(p+(k==0?0x6C4:0x6C0),&type,sizeof type)||type<0x10000)return {};
 char name[24]{};
 if(!readLiveWorld(type+0x24,name,23))return {};
 K child=K::None;
 if(k==0){
  uint8_t spawned=0;
  if(!readLiveWorld(type+0xD54,&spawned,sizeof spawned)||!spawned)return {};
  if(!strcmp(name,"HORNET"))child=K::CarrierAircraft;
  else if(!strcmp(name,"ASW"))child=K::AntiSubAircraft;
 }else if(k==1&&!strcmp(name,"SLAV"))child=K::Slave;
 if(child==K::None)return {};
 if(!readLiveWorld(p+(k==0?0x2D4:0x2DC),&parent,sizeof parent)||!own(parent,house)||
    !readLiveWorld(parent+0x10,&parentID,sizeof parentID)||!parentID||
    (!visualOnly&&worldByID(parentID)!=parent))return {};
 return {match,house,id,p,parent,parentID,manualVersions.get(id),child};
}
static childcontrol::Identity childControlIdentity(uint32_t house,uint32_t id){
 return childIdentify(house,worldByID(id),id,false);
}
// Checked identity admission shared by selection refresh and task service.
// A missing observation does not authorize a new event.
static childcontrol::Observation childObserveIdentity(uint32_t house,const childcontrol::Identity& previous,uint32_t& type,bool visualOnly=false){
 using namespace childcontrol;
 Observation o{};o.available=true;type=0;
  // Read the current roster identity and status separately. A failed read
  // is unknown, never proof of death or a successfully executed order.
  // Hover is presentation-only and must not depend on the command roster.
  // The saved pointer is revalidated by UID, type, owner and parent below.
  if(previous.match!=match||previous.house!=house)return o;
  const uint32_t p=visualOnly?previous.pointer:worldObjects.byId(previous.id);
  uint32_t uid=0,owner=0,parent=0,parentID=0,parentOwner=0,vt=0;
  int hp=0,parentHP=0;uint8_t onMap=0,limbo=0,alive=0,parentAlive=0;
  const bool slave=previous.kind==Kind::Slave;
  if(!p){o.available=false;}
  else if(p==previous.pointer){
   if(!readLiveWorld(p+0x10,&uid,4)||!readLiveWorld(p+0x21C,&owner,4)||
      !readLiveWorld(p+0x6C,&hp,4)||!readLiveWorld(p+0x74,&onMap,1)||
      !readLiveWorld(p+0x81,&limbo,1)||!readLiveWorld(p+0x90,&alive,1)||
      !readLiveWorld(p,&vt,4)||!readLiveWorld(p+(slave?0x6C0:0x6C4),&type,4)||
      !readLiveWorld(p+(slave?0x2DC:0x2D4),&parent,4))o.available=false;
   else if(uid==previous.id&&owner==house&&hp>0&&alive&&!parent){
    // A spawned child can briefly detach while the parent changes its state.
    // No event is authorized until the original relation is observable again.
    o.available=false;
   }
   else if(uid==previous.id&&owner==house&&hp>0&&alive&&
           vt==(slave?0x7EB058u:0x7E22A4u)&&parent==previous.parent&&
           parent>=0x10000&&type>=0x10000){
    if(!visualOnly&&!worldObjects.byId(previous.parentId)){o.available=false;return o;}
    if(!visualOnly&&worldObjects.byId(previous.parentId)!=parent)return o;
    char name[24]{};uint8_t spawned=0;
    if(!readLiveWorld(parent+0x10,&parentID,4)||!readLiveWorld(parent+0x21C,&parentOwner,4)||
       !readLiveWorld(parent+0x6C,&parentHP,4)||!readLiveWorld(parent+0x90,&parentAlive,1)||
       !readLiveWorld(type+0x24,name,23)||(!slave&&!readLiveWorld(type+0xD54,&spawned,1)))o.available=false;
    else if(parentID==previous.parentId&&parentOwner==house&&parentHP>0&&parentAlive&&
       (slave?!strcmp(name,"SLAV"):spawned&&!strcmp(name,previous.kind==Kind::CarrierAircraft?"HORNET":"ASW"))){
     o.identity=previous;o.identity.manual=manualVersions.get(uid);
     o.temporarilyInactive=!onMap||limbo;o.eligible=!o.temporarilyInactive;
    }
   }
  }

 return o;
}
// Bounded transition diagnostics in the existing receipt ring (no game-thread file IO).
static void childTrace(const childcontrol::Lease&l,uint8_t code,int frame,int mission=-1,int queued=-1,unsigned detail=0){
 if(!sh)return;
 // Attack lifecycle is always recorded; keep Move diagnostics opt-in.
 if(l.intent!=childcontrol::Intent::Attack&&!(sh->debugVisible&featurediag::LogBit))return;
 gateway::Receipt receipt{};
 receipt.serial=missionObserver.allocateSerial();receipt.match=match;receipt.unit=l.actor.id;receipt.target=l.target;
 receipt.phase=gateway::Phase::Idle;receipt.queuedAt=uint32_t(frame);receipt.observedAt=uint32_t(l.sends);
 recordReceipt(receipt);
 auto& entry=snap.recentReceipts[(snap.receiptWrite-1)%RecentReceiptCapacity];
 entry.flags=code;entry.phase=uint8_t(mission+1);entry.owner=uint8_t(queued+1);
 entry.observedAt=uint32_t(l.sends)&0xffffu;entry.observedAt|=(uint32_t(detail)&0xffffu)<<16;
}
// Range is a delivery hint, not attack admission. An unknown weapon range
// leaves the native Attack path intact; never declare a visible enemy invalid
// solely because it is outside the child's current firing range.
static void childTraceState(childcontrol::Lease&l,uint8_t code,int frame,int mission,int queued,unsigned detail=0){
 if(l.diagnosticState==code&&frame-l.diagnosticFrame<90)return;
 l.diagnosticState=code;l.diagnosticFrame=frame;childTrace(l,code,frame,mission,queued,detail);
}
enum class ChildWeaponStatus { Unknown, Denied, Allowed };
static ChildWeaponStatus childAttackFacts(uint32_t p,uint32_t type,uint32_t target,planner::Actor&a,planner::Actor&b){
 if(!p||!type||!target)return ChildWeaponStatus::Unknown;
 const int sk=kind(p),tk=kind(target);
 const uint32_t targetType=tk<0?0:typeOf(target,tk);
 if(sk<0||!targetType)return ChildWeaponStatus::Unknown;
 uint32_t transporter=0;int cloak=0;
 if(!readLiveWorld(target+0x11C,&transporter,4)||!readLiveWorld(target+0x220,&cloak,4))return ChildWeaponStatus::Unknown;
 rawCombatInfo(p,type,sk,a,true,true);
 rawCombatInfo(target,targetType,tk,b,false);
 if(transporter)b.flags|=planner::Transported;
 if(cloak)b.flags|=planner::Cloaked;
 return planner::compatibleTarget(a,b,false,true)?ChildWeaponStatus::Allowed:ChildWeaponStatus::Denied;
}
static ChildWeaponStatus childAttackCompatibility(uint32_t p,uint32_t type,uint32_t target){
 planner::Actor a{},b{};return childAttackFacts(p,type,target,a,b);
}
static bool childAttackRange(uint32_t p,uint32_t target,const planner::Actor&a,const planner::Actor&b,uint32_t&cell){
 cell=0;
 int32_t source[2]{},dest[2]{};
 if(!readLiveWorld(p+0x9C,source,sizeof source)||!readLiveWorld(target+0x9C,dest,sizeof dest))return false;
 const auto&w=a.weapons[planner::weaponIndex(a,b)];
 if(planner::unlimitedSpawnRange(w))return true;
 if(!planner::validWeaponRange(w))return false;
 const int64_t range=int64_t(w.range)+((b.flags&planner::Airborne)?a.airRangeBonus:0);
 if(range<=0||range>=65536)return false;
 const int64_t dx=int64_t(source[0])-dest[0],dy=int64_t(source[1])-dest[1];
 if(dx*dx+dy*dy<=range*range)return true;
 const int x=dest[0]/256,y=dest[1]/256;
 if(x<=0||x>=512||y<=0||y>=512||!readMapCell(x,y))return false;
 cell=uint32_t(y*1000+x);return true;
}
// A missing roster entry cannot authorize a command. The saved pointer may
// establish a terminal identity mismatch/death, but never positive admission.
static void childObserveTarget(uint32_t house,const childcontrol::Lease& lease,childcontrol::Observation& o,uint32_t& target,bool local=false){
 target=local?(localRosterProves(lease.targetPointer)?lease.targetPointer:0):worldObjects.byId(lease.target);
 o.targetAvailable=false;
 if(target&&target!=lease.targetPointer){o.targetAvailable=true;o.targetValid=false;return;}
 const uint32_t p=target?target:lease.targetPointer;
 uint32_t uid=0;int hp=0;uint8_t alive=0,onMap=0,limbo=0;
 if(!p||!readLiveWorld(p+0x10,&uid,4)||!readLiveWorld(p+0x6C,&hp,4)||!readLiveWorld(p+0x90,&alive,1))return;
 if(uid!=lease.target||hp<=0||!alive){o.targetAvailable=true;o.targetValid=false;return;}
 if(!target||!readLiveWorld(p+0x74,&onMap,1)||!readLiveWorld(p+0x81,&limbo,1)||!onMap||limbo)return;
 o.targetAvailable=true;o.targetValid=nativeEnemy(p,house);
}
static void childControlTick(uint32_t house,int frame,bool ready){
 using namespace childcontrol;
 bool stable=true;const bool enabled=childControlEnabled(&stable,true);if(!stable)return;
 if(childMatch&&(childMatch!=match||childHouse!=house)){resetChildControl();return;}
 // A temporary command/foreground restriction is suspension, not a new
 // selection. Only a coherent explicit feature-off policy retires it.
 if(!enabled){
  const long seq=sh->pointerPolicySeq;MemoryBarrier();const auto policy=sh->pointerPolicy;MemoryBarrier();
  if(!(seq&1)&&seq==sh->pointerPolicySeq&&policy.match==match&&!(policy.bindings.enabled&pointerinput::ChildControlEnabled))resetChildControl();
  return;
 }
 const bool strict=ready&&commandRosterReady();
 const bool localCandidate=!strict&&childTasks.count&&eventdelivery::isSingleplayer(snap.session);
 if(!eventdelivery::mayQueue(snap.session)||(!strict&&!localCandidate)||!simulationReady()||!sh->foreground||snap.chat)return;
 if(!childTasks.count)return;
 childTasks.service(frame,[&](int index,Lease& lease){
  // This is continuation of an existing child lease, not new selection or
  // target discovery. The local roster must include child and
  // parent; missing membership suspends the task rather than retiring it.
  if(localCandidate&&(!localRosterProves(lease.actor.pointer)||!localRosterProves(lease.actor.parent)))return false;
  uint32_t type=0;
  // Saved pointer observation checks UID, class, owner and parent positively.
  // The local membership proof above substitutes only the roster dependency.
  Observation o=childObserveIdentity(house,lease.actor,type,localCandidate);
  o.sessionAllowed=true;
  const uint32_t p=o.identity.pointer;
  const bool slave=lease.actor.kind==Kind::Slave;
  uint32_t target=0;int mission=-1,queued=-1;
  if(o.available&&o.identity.valid()&&lease.intent==Intent::Attack)childObserveTarget(house,lease,o,target,localCandidate);
  if(o.available&&o.eligible){
   if(!readLiveWorld(p+0xAC,&mission,4)||!readLiveWorld(p+0xB4,&queued,4))o.available=false;
   else if(lease.intent==Intent::Attack){
    int ammo=0,maximum=0;uint32_t currentTarget=0;
    if(!readLiveWorld(p+0x2B4,&currentTarget,4)||
       (!slave&&(!readLiveWorld(p+0x2FC,&ammo,4)||!readLiveWorld(type+0x684,&maximum,4))))o.available=false;
    else {
     o.hasAmmo=slave||maximum<0||ammo>0;
     o.executingAttack=mission==1&&currentTarget==target&&target;
     if(o.targetAvailable&&o.targetValid&&o.hasAmmo){
      uint32_t candidate=0;
      planner::Actor source{},victim{};
      const auto weapon=childAttackFacts(p,type,target,source,victim);
      if(weapon==ChildWeaponStatus::Unknown)o.available=false;
      else if(weapon==ChildWeaponStatus::Denied)o.targetValid=false;
      else if(childAttackRange(p,target,source,victim,candidate))
       o.pursuitCell=stablePursuitCell(lease.pursuitCell,candidate,lease.pursuitCellAt,frame);
      else o.pursuitCell=lease.pursuitCell;
     }
     if(!o.available||!o.targetAvailable||!o.targetValid||!o.hasAmmo){ /* no delivery observation */ }
     else if(o.pursuitCell){
      const uint32_t cell=readMapCell(int(o.pursuitCell%1000),int(o.pursuitCell/1000));
      uint32_t dest=0;
      if(!cell||!readLiveWorld(p+0x5A4,&dest,4))o.available=false;
      else{
       o.matching=missionMatches(mission,queued,2,dest==cell);
       o.pending=missionPending(mission,queued,2,dest==cell);
      }
     }else{
      o.matching=missionMatches(mission,queued,1,currentTarget==target&&target);
      o.pending=missionPending(mission,queued,1,currentTarget==target&&target);
     }
    }
   }else{
    const int x=int(lease.target%1000),y=int(lease.target/1000);
    const uint32_t cell=readMapCell(x,y);
    uint32_t dest=0;int32_t xy[2]{};
    if(!cell||!readLiveWorld(p+0x5A4,&dest,4)||!readLiveWorld(p+0x9C,xy,sizeof xy))o.available=false;
    else{
     o.matching=missionMatches(mission,queued,2,dest==cell);
     o.pending=missionPending(mission,queued,2,dest==cell);
     o.arrived=xy[0]/256==x&&xy[1]/256==y;
    }
   }
  }
  const bool previouslyMatched=lease.matchedSinceSend;
  const uint32_t previousPursuit=lease.pursuitCell;
  const auto action=lease.observe(o,frame);
  if(action==Decision::Release){childTrace(lease,uint8_t(0x80u+uint8_t(lease.reason)),frame,mission,queued);childTasks.release(index);return false;}
  if(lease.pursuitCell!=previousPursuit)childTrace(lease,lease.pursuitCell?0x73:0x74,frame);
  if(lease.matchedSinceSend&&!previouslyMatched)childTraceState(lease,0x72,frame,mission,queued);
  if(action!=Decision::Submit){
   const uint8_t state=!o.available?0x78:o.temporarilyInactive?0x79:lease.intent==Intent::Attack&&!o.hasAmmo?0x77:!o.targetAvailable?0x78:(o.matching||o.executingAttack)?0x72:o.pending?0x76:0x75;
   childTraceState(lease,state,frame,mission,queued);return false;
  }
  if(!outgoingRoom()){childTraceState(lease,0x7a,frame,mission,queued);return true;}
  const bool attack=lease.intent==Intent::Attack&&!lease.pursuitCell;
  const uint32_t destination=lease.pursuitCell?lease.pursuitCell:lease.target;
  const int priorError=snap.lastSubmitError;
  const executionproof::Ticket proof{match,house,0,{lease.actor.id,lease.actor.pointer,lease.actor.manual},
    {attack?lease.target:0,attack?lease.targetPointer:0},{}};
  // Limit candidate-backed submission to the captured actor and the object
  // involved in this event. Parent membership was checked just above.
  const executionproof::LocalPair pair{{lease.actor.id,lease.actor.pointer},
    {attack?lease.target:lease.actor.parentId,attack?lease.targetPointer:lease.actor.parent}};
  executionproof::LocalPairScope scope(localExecutionPair,localCandidate?pair:executionproof::LocalPair{});
  if(nativeMission(house,lease.actor.id,attack?1:2,
      attack?lease.target:0,attack?0:destination,attack?0:11,0,0,
      taskarbiter::Owner::Generic,nullptr,-1,OrderAuthority::Local,false,false,true,localCandidate?&proof:nullptr)){
   const bool first=lease.sends==0;lease.submitted();
   if(first)childTrace(lease,0x71,frame,mission,queued);
   else childTraceState(lease,0x7c,frame,mission,queued);
   lease.diagnosticState=0x7c;
   if(childVoicePending&&lease.sends==1&&!lease.nativeClick){childVoicePending=false;inputFeedback(lease.actor.pointer,target,false);}
  }else childTraceState(lease,0x7b,frame,mission,queued,snap.lastSubmitError!=priorError?unsigned(snap.lastSubmitError):0u);
  return true;
 });
}
// Cursor and click share checked actor identity. Ammo is a delivery
// condition, not an admission condition for a new explicit attack.
enum class ChildAdmission { Unknown, Denied, Allowed };
static ChildAdmission childOrderAdmission(const childcontrol::Observation&o,bool attack){
 if(!o.available)return ChildAdmission::Unknown;
 if(!o.identity.valid())return ChildAdmission::Denied;
 // Docked aircraft can accept a replacement target; the task will wait
 // for an eligible, armed observation before emitting any event.
 if(!o.eligible&&!(attack&&o.temporarilyInactive&&o.identity.kind!=childcontrol::Kind::Slave))return ChildAdmission::Denied;
 return ChildAdmission::Allowed;
}
// A selection cohort is a temporary read of native CurrentObjects, never a
// persistent second selection. Task leases remain independent of deselection.
static childcontrol::Selection childCurrentSelection(bool* pure=nullptr){
 childcontrol::Selection current;Vec native{};
 if(pure)*pure=false;
 uint32_t selected[pointerinput::MaxSources];
 if(!readLiveWorld(0xA8ECB8,&native,sizeof native)||native.count<=0||native.count>pointerinput::MaxSources||native.count>native.capacity||
    !readLiveWorld(native.items,selected,size_t(native.count)*sizeof selected[0]))return current;
 for(int n=0;n<native.count;++n){
  const auto actor=childIdentify(lastHouse,selected[n],0,false);
  if(actor.valid()&&worldByID(actor.id)==actor.pointer)current.add(actor);
 }
 if(pure)*pure=current.count==native.count;
 return current;
}
static ChildAdmission childNativeCursorAdmission(uint32_t house,const Vec&selection,bool attack,uint32_t target=0){
 uint32_t selected[pointerinput::MaxSources];
 if(selection.count<=0||selection.count>pointerinput::MaxSources||selection.count>selection.capacity||
    !readLiveWorld(selection.items,selected,size_t(selection.count)*sizeof selected[0]))return ChildAdmission::Unknown;
 bool unknown=false;
 for(int n=0;n<selection.count;++n){
  const auto actor=childIdentify(house,selected[n],0,true);
  if(!actor.valid())continue;
  uint32_t type=0;
  const auto observation=childObserveIdentity(house,actor,type,true);
  const auto admission=childOrderAdmission(observation,attack);
  if(admission==ChildAdmission::Allowed){
   if(!attack||!target)return admission;
   const auto weapon=childAttackCompatibility(actor.pointer,type,target);
   if(weapon==ChildWeaponStatus::Allowed)return admission;
   unknown|=weapon==ChildWeaponStatus::Unknown;
  }
  unknown|=admission==ChildAdmission::Unknown;
 }
 return unknown?ChildAdmission::Unknown:ChildAdmission::Denied;
}
static bool childVisibleCellTarget(uint32_t packed,uint32_t house,bool visualOnly,uint32_t& found,
                                   uint32_t preferred=0,uint32_t preferredId=0);
// Use the same visible, unambiguous native cell fallback for hover and click.
static bool childResolveHit(uint32_t house,bool allowRecovery,bool visualOnly=false,const pointerinput::Intent*click=nullptr){
 if(!allowRecovery)return true;
 if(pointerTarget&&kind(pointerTarget)>=0){
  // A native Techno hit stays authoritative. A stale hit cannot become Move.
  return live(pointerTarget)&&(visualOnly||worldByID(pointerTargetID)==pointerTarget);
 }
 uint32_t recovered=0,id=0,preferred=0,preferredId=0;
 if(click&&pointerCell==childAttackHover.cell){
  offlinetools::Point point{};
  point.match=click->match;point.house=click->house;point.tick=click->tick;point.frame=click->frame;
  point.generation=sh->pointerViewportGeneration;point.x=click->x;point.y=click->y;
  point.width=click->width;point.height=click->height;point.cameraX=click->cameraX;point.cameraY=click->cameraY;
  if(offlinetools::usable(childAttackHover.hint,point,sampleClock(sh))){
   preferred=childAttackHover.hint.pointer;preferredId=childAttackHover.hint.id;
  }
 }
 if(!childVisibleCellTarget(pointerCell,house,visualOnly,recovered,preferred,preferredId)||
    (!recovered&&preferred))return false;
 if(recovered&&(!readLiveWorld(recovered+0x10,&id,sizeof id)||!id||
     (!visualOnly&&worldByID(id)!=recovered)))return false;
 pointerTarget=recovered;pointerTargetID=id;
 return true;
}
static bool childEnemyHit(uint32_t house){return pointerTarget&&pointerTargetID&&nativeEnemy(pointerTarget,house);}
// Visual query only: no full roster rebuild or command submission for hover.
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
 Vec nativeSelection{};
 if(childControlEnabled()&&eventdelivery::mayQueue(snap.session)&&nativeReady()&&simulationReady()&&!snap.chat&&p.match==match&&p.house==house&&
    p.frame>=0&&frame>=p.frame&&DWORD(now-p.tick)<=100&&nativeViewTransform(view)&&p.generation==view.generation&&
    readLiveWorld(0xA8ECB8,&nativeSelection,sizeof nativeSelection)&&nativeSelection.count>=0&&
    readLiveWorld(0x87F7E8+0x11B0,tools,sizeof tools)&&!tools[0]&&!tools[1]&&!tools[2]&&!tools[3]&&!tools[4]){
  pointerinput::Intent i{};i.x=p.x;i.y=p.y;i.width=p.width;i.height=p.height;i.cameraX=p.cameraX;i.cameraY=p.cameraY;
  const auto oldCell=pointerCell,oldTarget=pointerTarget,oldID=pointerTargetID;const int oldZ=pointerGroundZ;
  const auto native=childNativeCursorAdmission(house,nativeSelection,true);
  const bool selected=native==ChildAdmission::Allowed;
  if((!nativeSelection.count||selected)&&pointerLocation(i,nullptr,false)&&childResolveHit(house,selected,true)){
   const uint32_t hit=pointerTarget;
   const bool enemyHit=childEnemyHit(house);
   const auto child=childIdentify(house,hit,pointerTargetID,true);
   const auto nativeAdmission=enemyHit?childNativeCursorAdmission(house,nativeSelection,true,hit):childNativeCursorAdmission(house,nativeSelection,false);
   const auto admission=nativeAdmission;
   const auto action=childcontrol::clickAction(child.valid(),false,enemyHit,!hit,admission==ChildAdmission::Allowed,false);
   definition=childcontrol::cursorDefinition(action,selected,enemyHit||!hit,admission==ChildAdmission::Denied);
   if(action==childcontrol::ClickAction::Attack)childAttackHover={{p,pointerTarget,pointerTargetID},pointerCell};
   else if(childAttackHover.cell==pointerCell&&offlinetools::samePoint(childAttackHover.hint.point,p))childAttackHover={};
  }
  pointerCell=oldCell;pointerTarget=oldTarget;pointerTargetID=oldID;pointerGroundZ=oldZ;
 }
 InterlockedIncrement(&sh->childCursorHintSeq);sh->childCursorHintPoint=p;sh->childCursorHintDefinition=definition;
 MemoryBarrier();InterlockedIncrement(&sh->childCursorHintSeq);
}
static bool childControlPointerOperation(int operation){
 return pointerinput::childSelectionOperation(operation)||operation==pointerinput::ChildOrder;
}
// Selection is committed only through the established native selection API.
// The game owns CurrentObjects, Selected flags, native bars and model redraw.
// A rejected native selection stays rejected; never simulate it in the Host.
static int childPublishSelection(const childcontrol::Selection&next,bool replace=false){
 if(!next.count)return 0;
 if(!nativeDependencyReady(0x6FBFA0)||(replace&&!nativeDependencyReady(0x48DC90)))return -12;
 if(replace)unselect();
 int accepted=0;
 for(int n=0;n<next.count;++n){const auto&a=next.items[n];
  if(worldByID(a.id)!=a.pointer||!own(a.pointer,lastHouse))continue;
  uint8_t selected=0;if(!readLiveWorld(a.pointer+0x83,&selected,1))continue;
  if(selected||selection(a.pointer))++accepted;
 }
 return accepted?accepted:-4;
}
static int childSelectType(const pointerinput::Intent&i,DWORD now){
 using namespace childcontrol;
 const auto current=childCurrentSelection();if(!current.count)return -4;
 const bool global=(i.bindings&pointerinput::ChildTypeGlobal)!=0;
 const uint32_t tactical=get<uint32_t>(0x887324);
 if(!global&&(!tactical||!nativeDependencyReady(0x6D2140)||i.cameraX!=get<int>(tactical+0xB0)||i.cameraY!=get<int>(tactical+0xB4)))return -4;
 if(!global||!childTypeSeeded||DWORD(now-childTypeSeedAt)>keygesture::Window+150){
  childTypeSeeds.clear();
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
 return childPublishSelection(next,true);
}
// For a tactical hover or explicit left click, recover an unambiguous enemy on the
// native resolved cell. Never enumerate hidden actors or choose a nearby unit.
// Same native visibility tests as watch_focus; cloaked/limbo actors excluded.
static bool childVisibleCellTarget(uint32_t packed,uint32_t house,bool visualOnly,uint32_t& found,
                                   uint32_t preferred,uint32_t preferredId){
 found=0;uint32_t confirmed=0;bool ambiguous=false;
 const int x=int(packed%1000),y=int(packed/1000);
 const uint32_t cell=readMapCell(x,y);
 uint32_t options=0;uint8_t option=0,shroud=0,fog=0;
 if(!cell||!readLiveWorld(0xA8B230,&options,4)||options<0x10000||
    !readLiveWorld(options+1,&option,1)||!readLiveWorld(cell+0x12C,&shroud,1))return false;
 if((shroud&0x18)!=0x10)return true;
 if(option&0x10){
  if(!readLiveWorld(cell+0x140,&fog,1))return false;
  if((fog&3)!=1)return true;
 }
 uint32_t chains[2]{};
 // CellClass FirstObject/AltObject: bridge and ground content must both
 // be considered. Non-Techno content may precede a valid actor.
 if(!readLiveWorld(cell+0xE4,chains,sizeof chains))return false;
 for(uint32_t p:chains){
  unsigned n=0;
  for(;p&&n<64;++n){
   if(p<0x10000)return false;
   uint32_t next=0;
   if(!readLiveWorld(p+0x30,&next,4)||next==p)return false;
   const int k=kind(p);
   if(k>=0&&live(p)&&get<int>(p+0x220)==0&&nativeEnemy(p,house)){
    // Cell visibility and uncloaked life are the visibility gates. The
    // native actor selection/action flag is not an independent attack gate.
    if(!visualOnly&&!worldObjects.contains(p))return false;
    ambiguous|=found&&found!=p;
    found=p;
    if(p==preferred){uint32_t id=0;if(readLiveWorld(p+0x10,&id,4)&&id==preferredId)confirmed=p;}
   }
   p=next;
  }
  if(p)return false;
 }
 if(ambiguous){found=confirmed;return confirmed!=0;}
 return true;
}
static int childRegisterOrder(const childcontrol::Selection& actors,int frame,bool attack,bool nativeFollow,bool capturedNative=false,bool mailbox=true);
static int childControlBox(const pointerinput::Intent&i,int frame){
 using namespace childcontrol;
 static_assert(childcontrol::Capacity==pointerinput::ChildSelectionCapacity,"selection ABI capacity");
 nativeviewportprojection::Transform view{};
 const uint32_t tactical=get<uint32_t>(0x887324);
 if(!tactical||!nativeViewTransform(view)||!nativeDependencyReady(0x6D2140)||
    i.width!=get<int>(0x8A00A4)||i.height!=get<int>(0x8A00A8)||
    i.cameraX!=get<int>(tactical+0xB0)||i.cameraY!=get<int>(tactical+0xB4))return childReject(InputReject::Viewport);
 const bool capturedNative=pointerinput::childNativeSelectionClick(i);
 const bool rectangle=i.operation==pointerinput::ChildBox&&!capturedNative;
 const int x0=rectangle?int(i.sources[0].id):i.x;
 const int y0=rectangle?int(i.sources[0].pointer):i.y;
 if(!nativeviewportprojection::contains(view.physical,x0,y0)||!nativeviewportprojection::contains(view.physical,i.x,i.y)||
    nativeSidebarUIHit(x0,y0)||nativeSidebarUIHit(i.x,i.y))return childReject(InputReject::Viewport);
 const int l=x0<i.x?x0:i.x,r=x0>i.x?x0:i.x,t=y0<i.y?y0:i.y,b=y0>i.y?y0:i.y;
 const bool click=r-l<=5&&b-t<=5;
 const bool ordinary=(i.bindings&pointerinput::ChildNativeClick)!=0;
 const bool shift=(i.bindings&pointerinput::Shift)!=0;
 // No selection/order is derived from a build placement or an invalid hit.
 if(ordinary){uint8_t tools[5]{};if(!readLiveWorld(0x87F7E8+0x11B0,tools,sizeof tools)||tools[0]||tools[1]||tools[2]||tools[3]||tools[4])return childReject(InputReject::NativeTool);}
 Selection nativeChildren;
 if(capturedNative){
  for(int n=0;n<i.count&&nativeChildren.count<childcontrol::Capacity;++n){
   const auto actor=childControlIdentity(lastHouse,i.sources[n].id);
   if(actor.pointer==i.sources[n].pointer)nativeChildren.add(actor);
  }
 }
 const bool useNative=nativeChildren.count>0;
 const bool hasChildren=useNative;
 if(ordinary&&click&&(!pointerLocation(i,nullptr,false)||!childResolveHit(lastHouse,!shift&&hasChildren,false,&i)))return childReject(InputReject::Hit);
 const uint32_t hit=ordinary&&click&&pointerTarget&&kind(pointerTarget)>=0?pointerTarget:0;
 Selection next;int best=INT32_MAX;
 // Native Techno roster is scanned once per explicit box release, not per frame.
 if(ordinary&&click&&hit){
  // ProcessClickCoords already identified an object. Respect that exact hit,
  // rather than scanning every child and guessing from overlapping anchors.
  if(own(hit,lastHouse)&&live(hit)){
   auto a=childControlIdentity(lastHouse,get<uint32_t>(hit+0x10));
   if(a.valid()&&a.pointer==hit)next.add(a);
  }
 }else if(!ordinary||!click||!hasChildren||shift){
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
    i.cameraX!=get<int>(tactical+0xB0)||i.cameraY!=get<int>(tactical+0xB4))return childReject(InputReject::Viewport);
 if(ordinary&&click){
  const bool ownHit=hit&&own(hit,lastHouse),enemyHit=childEnemyHit(lastHouse);
  // Prefer the actual native object hit over an overlapping approximate air anchor.
  const bool childHit=next.count&&(!hit||hit==next.items[0].pointer);
  const bool selected=useNative;
  uint8_t nativeSelected=0;
  const bool selectedFriendly=ownHit&&readLiveWorld(hit+0x83,&nativeSelected,1)&&nativeSelected;
  const auto action=clickAction(childHit,selectedFriendly,enemyHit,!hit,selected,shift);
  if(action==ClickAction::Move||action==ClickAction::Attack){
   // A pure-child attack is owned by the synchronous native message route.
   // A post-release Host observation must not replace that lease or emit
   // another order from the changed native selection.
   const auto&blocked=sh->suppressedClick;
   if(action==ClickAction::Attack&&blocked.match==i.match&&blocked.physical==6&&
      blocked.x==i.x&&blocked.y==i.y&&DWORD(sampleClock(sh)-blocked.tick)<=150)return 0;
   return childRegisterOrder(nativeChildren,frame,action==ClickAction::Attack,true,true);
  }
  if(action==ClickAction::Ignore)return childReject(InputReject::NoOrder);
  if(action==ClickAction::Clear)next.clear();
 }
 childTypeSeeded=false;
 // Shift-click toggle is already owned by the original engine. Do not
 // re-add a child it just removed. Box releases can add native-selectable
 // children missed by the original ground rectangle, without clearing peers.
 if((i.bindings&pointerinput::Shift)&&click)return 0;
 if(ordinary&&click&&next.count){
  uint8_t already=0;if(!readLiveWorld(next.items[0].pointer+0x83,&already,1))return -4;
  return childPublishSelection(next,!already);
 }
 return childPublishSelection(next);
}
static int childControlPointer(const pointerinput::Intent&i,int frame,DWORD now){
 using namespace childcontrol;
 if(!childControlEnabled()||!eventdelivery::mayQueue(snap.session)||!simulationReady()||
    i.match!=match||i.house!=lastHouse||i.inputSerial!=sh->pointer.cancelSerial||
    (i.count!=0&&!pointerinput::childNativeSelectionClick(i))||
    !pointerinput::clickFresh(i.operation,i.bindings,false,false,i.tick,now,i.frame,frame))
  return childReject(InputReject::Policy,-7);
 if(i.operation==pointerinput::ChildClear){
  nativeviewportprojection::Transform view{};
  if(!nativeViewTransform(view)||!nativeviewportprojection::contains(view.physical,i.x,i.y)||nativeSidebarUIHit(i.x,i.y))return -4;
  childTypeSeeded=false;return 0; // Native right release already owns deselection.
 }
 if(!commandRosterReady())return childReject(InputReject::Roster);
 if(i.operation==pointerinput::ChildType)return childSelectType(i,now);
 if(i.operation==pointerinput::ChildBox||i.operation==pointerinput::ChildPick)return childControlBox(i,frame);
 const auto current=childCurrentSelection();if(!current.count)return childReject(InputReject::Actors);
 if(!pointerLocation(i,nullptr,false)||!childResolveHit(lastHouse,true,false,&i))return childReject(InputReject::Hit);
 if(pointerTarget&&!childEnemyHit(lastHouse))return childReject(InputReject::Target);
 return childRegisterOrder(current,frame,pointerTarget!=0,false);
}
static int childRegisterOrder(const childcontrol::Selection& actors,int frame,bool attack,bool nativeFollow,bool capturedNative,bool mailbox){
 using namespace childcontrol;
 const uint32_t target=attack?pointerTargetID:pointerCell;
 if(!target||(attack&&(!childEnemyHit(lastHouse)||worldByID(target)!=pointerTarget)))return mailbox?childReject(InputReject::Target):-4;
 int accepted=0;
 for(int n=0;n<actors.count;++n){
  uint32_t type=0;const auto o=childObserveIdentity(lastHouse,actors.items[n],type);
  if(childOrderAdmission(o,attack)!=ChildAdmission::Allowed)continue;
  const auto a=o.identity;
  if(attack&&childAttackCompatibility(a.pointer,type,pointerTarget)!=ChildWeaponStatus::Allowed)continue;
  // Only a native-selected child can have received the original click.
  // Recognize its executing mission immediately when it already matches.
  uint8_t nativeSelected=0;
  const bool selected=capturedNative||(nativeFollow&&readLiveWorld(a.pointer+0x83,&nativeSelected,1)&&nativeSelected!=0);
  const bool nativeClick=nativeFollow&&selected;
  if(childTasks.begin(a,attack?Intent::Attack:Intent::Move,target,attack?pointerTarget:0,frame,nativeClick)){
   if(mailbox)sh->pointer.sourceTokens[2+accepted]=a.id;++accepted;
   for(auto&lease:childTasks.slots)if(lease.active()&&lease.actor.id==a.id){childTrace(lease,0x70,frame,-1,-1,unsigned(nativeClick));break;}
  }
 }
 if(!accepted)return mailbox?childReject(InputReject::Actors):-4;
 if(mailbox){
  sh->pointer.resolvedCell=attack?0:pointerCell;sh->pointer.resolvedTarget=attack?pointerTargetID:0;
  sh->pointer.sourceTokens[0]=attack?pointerTarget:readMapCell(int(pointerCell%1000),int(pointerCell/1000));
  sh->pointer.sourceTokens[1]=attack?pointerTargetID:0;
 }
 childMatch=match;childHouse=lastHouse;
 childVoicePending=!capturedNative;
 // The ordinary tick services the group once, after mailbox acknowledgement.
 return accepted;
}

// Invoked by the existing Runtime message filter before the original left
// DOWN can turn a legitimate enemy click into native target selection.
// No Host mailbox write, no native selection mutation, no new code detour.
static bool childNativeAttackAt(const pointerinput::Intent&point,int frame){
 if(!childControlEnabled()||!eventdelivery::mayQueue(snap.session)||!nativeReady()||!commandRosterReady()||!simulationReady()||snap.chat)return false;
 uint8_t tools[5]{};if(!readLiveWorld(0x87F7E8+0x11B0,tools,sizeof tools)||tools[0]||tools[1]||tools[2]||tools[3]||tools[4])return false;
 bool pure=false;const auto actors=childCurrentSelection(&pure);
 if(!pure||!actors.count)return false; // Never swallow ordinary units' orders in a mixed selection.
 const auto oldCell=pointerCell,oldTarget=pointerTarget,oldID=pointerTargetID;const int oldZ=pointerGroundZ;
 const bool location=pointerLocation(point,nullptr,false)&&childResolveHit(lastHouse,true,false,&point)&&childEnemyHit(lastHouse);
 const int accepted=location?childRegisterOrder(actors,frame,true,false,false,false):0;
 pointerCell=oldCell;pointerTarget=oldTarget;pointerTargetID=oldID;pointerGroundZ=oldZ;
 return accepted>0;
}
// Preserve the original T / double-T workflow for a pure child cohort, using
// the actual native selection as the type seed. Mixed/ordinary T stays native.
static bool childNativeTypeKey(DWORD now){
 if(!childControlEnabled()||!nativeReady()||!commandRosterReady()||!eventdelivery::mayQueue(snap.session))return false;
 bool pure=false;const auto current=childCurrentSelection(&pure);if(!pure||!current.count)return false;
 const uint32_t tactical=get<uint32_t>(0x887324);if(!tactical)return false;
 pointerinput::Intent i{};i.cameraX=get<int>(tactical+0xB0);i.cameraY=get<int>(tactical+0xB4);
 i.bindings=childTypeSeeded&&DWORD(now-childTypeSeedAt)<=keygesture::Window?uint32_t(pointerinput::ChildTypeGlobal):0;
 return childSelectType(i,now)>0;
}
