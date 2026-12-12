#pragma once
#include "protocol.h"
#include "target_selection_policy.h"
#include "planner_provenance.h"
#include "native_orders.h"
#include "ore_queue.h"
#include "business_effects.h"
#include "planner_index.h"
#include "weapon_policy.h"
#include "magnetron_cycle.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
namespace assist { namespace planner {
// Controller-only snapshot -> orders. No game callback, pointer write or RNG.
class Planner {
 struct Advanced {
  uint32_t token=0,cell=0,target=0,mode=0,skipTarget=0;int sent=-100000,shotStart=-1,observedStart=-1,skipUntil=0,observedX=0,observedY=0,attackProgress=0,progressX=0,progressY=0,lastFireStamp=-1,moveFailures=0;
  uint32_t scannedAt=0,pursuit=0,moveCell=0;int stance=unitmodes::Mixed;bool scanned=false;
  bool attacking=false,stopped=false,pendingShot=false,retryShot=false,urgent=true,global=false,enhancedAcquisition=false;nativeorders::Progress progress;
  nativeorders::Continuation continuation{};
  uint32_t pointer=0,type=0;bool areaAnchor=false,areaManaged=false,areaReturning=false;
 };
 struct OreJob {
  uint32_t id,refinery,token,waitCell=0;int stage=ore::Waiting,sent=-100000,x=0,y=0,progressFrame=0,repaths=0,dockAttempts=0;
  double initialCargo=0;bool dockingObserved=false,bypassUsed=false,priority=false,suspended=false,resumePending=false;int readySince=-1;
 };
 struct OreTurn {
  uint32_t winner=0,displaced=0,winnerToken=0,displacedToken=0;int started=0,sent=-100000,attempts=0;
  bool releaseAccepted=false,released=false;
 };
 std::unordered_map<uint32_t,OreTurn> oreTurns_;
 uint32_t match_=0,inputSerial_=0,flags_=0;int frame_=-1,cursor_=0;
 std::array<int,6> stepOptions_{};
 std::unordered_map<uint32_t,Advanced> advanced_;
 struct Drop {uint32_t victim,token;int sent;};std::unordered_map<uint32_t,Drop> drops_;bool dropEnabled_=false,dropObserved_=false;uint32_t magnetronModes_=3;
 std::unordered_map<uint32_t,uint32_t> defenseSent_;int defenseCursor_=0;
 ActorLookup actors_;EnemyGrid enemies_;std::vector<const Actor*> refineries_,trucks_;
 std::unordered_map<uint32_t,const Refinery*> areas_;
 std::unordered_set<uint32_t> oreIDs_,waitingCells_;
 std::vector<OreJob> ore_;
 const Actor* actor(uint32_t id)const{return actors_.find(id);}
 static bool positionValid(const Actor& a){return a.x>=-1048576&&a.x<=1048576&&a.y>=-1048576&&a.y<=1048576;}
 static bool truck(const Actor* a){return a&&positionValid(*a)&&(a->flags&Own)&&(a->flags&Harvester)&&!(a->flags&(Disabled|Transported))&&(!(a->flags&(Limbo|OffMap))||(a->flags&Unloading));}
 static double load(const Actor& a){return ore::storageAmount(a.storage);}
 static bool full(const Actor& a){return a.storageLimit>0&&load(a)>=a.storageLimit;}
 static bool compatible(const Actor& a,const Actor& refinery){for(uint32_t type:a.dockTypes)if(type&&type==refinery.type)return true;return false;}
 static bool refineryValid(const Actor* r){return r&&(r->flags&Own)&&r->kind==3&&positionValid(*r)&&!(r->flags&(Disabled|Limbo|OffMap));}
 static bool occupied(const Actor& refinery,uint32_t self){for(uint32_t id:refinery.radioIDs)if(id&&id!=self)return true;return false;}
 OreJob* oreJob(uint32_t id){for(auto&j:ore_)if(j.id==id)return &j;return nullptr;}
 static bool linked(const Actor&r,uint32_t id){for(uint32_t p:r.radioIDs)if(p==id)return true;return false;}
 int64_t dockDistance(const Actor&a,const Actor&r)const{
  auto i=areas_.find(r.id);if(i==areas_.end())return INT64_MAX;
  return ore::dockDistance(a.x,a.y,r.x,r.y,i->second->dockStyleB!=0);
 }
 static uint32_t rangeMoveCell(const Actor&a,const Actor&t,bool tooClose){
  int x=t.x/256,y=t.y/256;
  if(tooClose){double dx=double(a.x)-t.x,dy=double(a.y)-t.y,d=std::sqrt(dx*dx+dy*dy);
   if(d<1){dx=1;dy=0;d=1;}x=int(a.x+dx*384/d)/256;y=int(a.y+dy*384/d)/256;
  }
  return x>0&&x<512&&y>0&&y<512?uint32_t(y*1000+x):0;
 }
 static bool completeCombatCoverage(const World&w,const Actor&a){
  if(a.combatFirst<0||a.combatCount<0||a.combatFirst>w.combatCount||
     a.combatCount>w.combatCount-a.combatFirst)return false;
  // A producer must publish atomically. Defensively treat any explicitly
  // unknown probe in a claimed-complete slice as an incomplete source, not
  // an empty result or permission to choose a different positive candidate.
  for(int n=0;n<a.combatCount;++n)if(w.combat[a.combatFirst+n].flags&ProbeUnknown)return false;
  return true;
 }
 static bool magneticProof(const CombatProbe&p){
  return !(p.flags&ProbeUnknown)&&(p.flags&(RetailCandidate|MagneticCandidate))==(RetailCandidate|MagneticCandidate)&&p.retailScore>0;
 }
 static const CombatProbe* magneticProbeFor(const World&w,const Actor&a,uint32_t id){
  if(!id||!completeCombatCoverage(w,a))return nullptr;
  for(int n=0;n<a.combatCount;++n){const auto&p=w.combat[a.combatFirst+n];if(p.target==id&&magneticProof(p))return &p;}
  return nullptr;
 }
 static bool attackMadeProgress(const Actor&a,Advanced&task,int frame){
  int64_t dx=int64_t(a.x)-task.progressX,dy=int64_t(a.y)-task.progressY;
  if(dx*dx+dy*dy<16*16)return false;task.attackProgress=frame;task.progressX=a.x;task.progressY=a.y;return true;
 }
 static bool add(std::vector<Order>& out,Order order){if(out.size()>=MaxOrders)return false;out.push_back(order);return true;}
 std::vector<Order> merge(const std::vector<Order>& combat,const std::vector<Order>& ore){
  std::vector<Order> result;result.reserve(MaxOrders);size_t c=0,o=0;
  // Interleave both families before the bounded native event allowance runs
  // out. Per-item masks acknowledge successful and rejected orders separately.
  while(result.size()<MaxOrders&&(c<combat.size()||o<ore.size())){
   if(o<ore.size()){
    const auto&order=ore[o++];result.push_back(order);
    // A candidate omitted by the final batch has no delivery or receipt.
    // Charge its bounded retry budget only once it is actually returned.
    if(order.purpose==OreYield){auto it=oreTurns_.find(order.refinery);
     if(it!=oreTurns_.end()&&it->second.displaced==order.unit&&it->second.displacedToken==order.token){
      ++it->second.attempts;it->second.sent=frame_;++oreYieldAttempts;
     }
    }
   }
   if(c<combat.size()&&result.size()<MaxOrders)result.push_back(combat[c++]);
  }return result;
 }
 const Actor* returningRefinery(const Actor& a)const{
  if(load(a)<=0)return nullptr;
  for(const Actor* r:refineries_)if(refineryValid(r)&&compatible(a,*r)&&linked(*r,a.id))return r;
  const Actor* r=actor(a.destination);
  return refineryValid(r)&&compatible(a,*r)&&(ore::automaticMission(a.mission)||a.mission==7||(a.flags&Unloading))?r:nullptr;
 }
 const Actor* nearest(const Actor& a)const{
  const Actor* best=nullptr;int64_t distance=INT64_MAX;
  for(const Actor* candidate:refineries_){if(!refineryValid(candidate)||!compatible(a,*candidate))continue;
   int64_t dx=int64_t(a.x)-candidate->x,dy=int64_t(a.y)-candidate->y,d=dx*dx+dy*dy;
   if(d<distance||(d==distance&&(!best||candidate->id<best->id))){distance=d;best=candidate;}
  }return best;
 }
 const WaitingCell* sample(const OreJob& job,uint32_t cell)const{
  auto i=areas_.find(job.refinery);if(i==areas_.end())return nullptr;
  const auto&r=*i->second;for(int n=0;n<r.count;++n)if(r.waiting[n].cell==cell)return &r.waiting[n];return nullptr;
 }
 uint32_t waitingCell(const OreJob& job)const{
  auto i=areas_.find(job.refinery);if(i==areas_.end())return 0;const auto&r=*i->second;
  for(int n=0;n<r.count;++n){const auto&cell=r.waiting[n];
   // Native Move decides pathability. Never call the game's pathfinder or radio
   // decision routines on only one peer. Occupied foundations/water/rock excluded.
   if(cell.cell&&cell.cell!=job.waitCell&&!cell.occupation&&cell.land!=2&&cell.land!=7&&!waitingCells_.count(cell.cell))return cell.cell;
  }return 0;
 }
// One bounded pursuit/return policy for ordinary and magnetic AreaGuard.
 // Callers preserve their respective receipt and weapon commitments first.
 void stepAreaGuard(const World&w,const Actor&a,Advanced&task,std::vector<Order>&out,int scanHz,int pathTimeout,bool mag){
  const int purpose=mag?MagnetronOrder:CombatOrder;
  if(task.continuation.awaiting()||a.queued!=-1)return;
  if(mag&&a.liftTarget){
   if(magnetcycle::mayRotate(a.liftTarget,a.liftHeight)&&!task.pendingShot&&
      (!task.stopped||w.frame-task.sent>=12)&&w.frame>task.sent)
    add(out,{a.id,task.token,0,0,11,0,purpose});
   return;
  }
  if(!completeCombatCoverage(w,a))return;
  if(!mag&&a.target&&(a.flags&(BurstFiring|SustainedFire)))return;
  const Actor*best=nullptr;int32_t score=0;bool ready=false;
  for(int n=0;n<a.combatCount;++n){
   const auto&p=w.combat[a.combatFirst+n];const Actor*t=actor(p.target);++targetChecks;
   if((p.flags&(RetailCandidate|InNativeArea|InAcquisitionRange))!=(RetailCandidate|InNativeArea|InAcquisitionRange)||
      (p.flags&ProbeUnknown)||!t||!positionValid(*t)||!(t->flags&Enemy)||
      (t->flags&(Protected|Transported|Limbo|OffMap))||
      ((t->flags&Cloaked)&&!(p.flags&DetectedASWTarget)))continue;
   if(mag&&(!magneticProof(p)||t->kind!=2||(t->flags&(Airborne|Manipulated|Organic))))continue;
   if(targetselection::retailReplaceWinner(p.retailScore,score)){
    best=t;score=p.retailScore;ready=(p.flags&InWeaponRange)!=0;
   }
  }
  if(best&&a.target&&a.target!=best->id&&task.scanned&&!task.urgent&&
     !task.continuation.renew()&&scanHz>0&&
     uint32_t(w.tick-task.scannedAt)<uint32_t(1000/std::clamp(scanHz,10,60)))return;
  task.scanned=true;task.scannedAt=w.tick;task.urgent=false;
  const bool atAnchor=a.x/256==int(task.cell%1000)&&a.y/256==int(task.cell/1000);
  const bool returning=task.areaManaged&&task.areaReturning;
  if(best){
   // Same positively observed target: leave the native approach/attack
   // alone. Magnetic in-range acquisition still needs an Attack event.
   if(a.target==best->id&&(a.mission==1||(!returning&&a.mission==2)||
      (a.mission==11&&(!mag||!ready)))){
    task.target=best->id;task.progress.combat(a.x,a.y,w.frame);return;
   }
   if(task.stopped&&mag&&w.frame-task.sent<12)return;
   if(w.frame-task.sent>=2)add(out,{a.id,task.token,best->id,0,1,0,purpose});
   return;
  }
  // Native, untouched patrol remains responsible for its own return.
  // Only a toolbox-accepted pursuit has to restore the saved center.
  if(!task.areaManaged)return;
  if(atAnchor){
   if(a.mission==11&&!a.target&&!a.destination&&!a.destinationCell){task.areaManaged=task.areaReturning=false;return;}
   if(w.frame-task.sent>=2&&(!task.stopped||w.frame-task.sent>=12))
    add(out,{a.id,task.token,0,0,11,0,purpose});
   return;
  }
  const bool observed=a.mission==2&&a.destinationCell==task.cell;
  if(returning){
   task.progress.update(a.x,a.y,w.frame,a.mission,int(task.cell%1000)*256+128,
       int(task.cell/1000)*256+128,std::clamp(pathTimeout,30,900));
   if(observed&&!task.progress.hold)return;
   // A blocked original cell is not arrival. Reattempt slowly rather than
   // establish a new center or emit a Move every frame.
   if(observed&&w.frame-task.sent<std::max(120,pathTimeout))return;
  }
  if(w.frame-task.sent>=2)add(out,{a.id,task.token,0,task.cell,2,11,purpose});
 }
#include "advanced_decision.h"
public:
 uint32_t oreBypasses=0,oreYieldAttempts=0,oreTurnTimeouts=0;
 uint32_t oreDelivered=0,oreUnverified=0,magnetShots=0,magnetUnverified=0;
 int queued=0,docking=0,issued=0,yielded=0;uint32_t targetChecks=0;
 bool hasJobs()const{return !ore_.empty()||!advanced_.empty();}
 std::vector<uint32_t> stoppedUnits()const{std::vector<uint32_t> ids;for(const auto&entry:advanced_)if(entry.second.stopped)ids.push_back(entry.first);return ids;}
 uint32_t trackingFlags()const{uint32_t f=ore_.empty()?0:AutoOreReturn;for(const auto&i:advanced_)f|=i.second.mode==MagnetronMove?MagnetronInput:AdvancedInput;return f;}
 void reset(){drops_.clear();dropEnabled_=dropObserved_=false;magnetronModes_=3;defenseSent_.clear();defenseCursor_=0;advanced_.clear();actors_.clear();enemies_.clear();refineries_.clear();trucks_.clear();areas_.clear();ore_.clear();oreTurns_.clear();oreIDs_.clear();waitingCells_.clear();match_=inputSerial_=0;frame_=-1;cursor_=0;queued=docking=issued=yielded=0;oreDelivered=oreUnverified=magnetShots=magnetUnverified=0;oreBypasses=oreYieldAttempts=oreTurnTimeouts=0;}
 void accepted(const Order& order,int frame){
  if(order.purpose==MagnetronDropOrder){drops_[order.unit]={order.refinery,order.token,frame};auto it=advanced_.find(order.unit);if(it!=advanced_.end()){auto&t=it->second;t.pendingShot=t.retryShot=t.attacking=false;t.target=0;t.sent=frame;t.continuation={};}return;}
  if(order.purpose==1||order.purpose==3){auto it=advanced_.find(order.unit);if(it==advanced_.end()||it->second.token!=order.token)return;auto&task=it->second;
   const bool sameLeg=order.mission==2&&task.continuation.mission==2&&
    task.moveCell==order.destination&&task.pursuit==order.pursuit;
   task.continuation.submitted(order.mission,order.target,order.destination,frame);
   task.sent=frame;task.attacking=order.mission==1;task.target=order.target;task.stopped=order.mission==5||order.mission==11;
   task.pendingShot=order.mission==1;task.retryShot=false;task.shotStart=task.observedStart;task.urgent=false;
   if(order.mission==1){task.attackProgress=frame;task.progressX=task.observedX;task.progressY=task.observedY;task.lastFireStamp=task.observedStart;}
   task.pursuit=order.pursuit;task.moveCell=order.destination;
   if(task.areaAnchor&&(order.mission==1||order.mission==2||order.mission==11)){
    task.areaManaged=true;task.areaReturning=order.mission==2&&order.destination==task.cell;
   }
   if(order.mission==2&&!sameLeg){task.progress={};task.progress.begin(task.observedX,task.observedY,frame);task.moveFailures=0;}
  }else for(size_t i=0;i<ore_.size();++i)if(ore_[i].id==order.unit&&ore_[i].token==order.token){
   // An acknowledgement computed before defense began cannot advance its
   // frozen queue entry. Runtime admission also rejects stale ore commands.
   if(ore_[i].suspended)break;
   if(order.purpose==2){ore_.erase(ore_.begin()+i);break;}
   auto&job=ore_[i];job.sent=frame;job.resumePending=false;
   if(order.purpose==OreYield){auto t=oreTurns_.find(job.refinery);if(t!=oreTurns_.end()&&t->second.displaced==job.id)t->second.releaseAccepted=true;job.stage=ore::Approaching;job.progressFrame=frame;break;}
   if(order.mission==7){if(job.stage!=ore::Docking)job.progressFrame=frame;job.stage=ore::Docking;job.waitCell=0;++job.dockAttempts;++issued;}else job.stage=ore::Approaching;break;
  }
 }
 void invalidateInput(){frame_=-1;}
 void expired(const Order&order){
  if(order.purpose==DefenseOrder)defenseSent_.erase(order.unit);
  if(order.purpose==1||order.purpose==3){auto it=advanced_.find(order.unit);if(it!=advanced_.end()&&it->second.token==order.token)it->second.urgent=true;}
  // Permit a fresh snapshot in the same simulation frame after a pause.
  invalidateInput();
 }
 void rejected(const Order&order,int frame){
  if(order.purpose!=1&&order.purpose!=3)return;auto it=advanced_.find(order.unit);if(it==advanced_.end()||it->second.token!=order.token)return;auto&t=it->second;
  t.urgent=true;
  // Ordinary combat is based on current native range facts. A rejected old
  // Move/Attack may simply mean the target or weapon changed in transit.
  // Re-evaluate next world without blacklisting an in-range enemy or counting
  // the superseded Move as a path failure. Progress still bounds real stalls.
  if(order.purpose==CombatOrder){t.pendingShot=false;return;}
  if(order.mission==1){if(t.target==order.target)t.pendingShot=false;}
  else if(order.mission==2&&++t.moveFailures>=2){t.progress.hold=true;t.stopped=false;}
 }
 // Callers with an already validated immutable world can avoid the entire
 // duplicate step, including timing and status traversal. Expired receipts
 // invalidate frame_ as before; options are part of the computation identity.
 bool alreadyProcessed(const World&world,uint32_t flags,int veteran,int elite,int pathTimeout,int scanHz=0,int targetPriority=0,int rangeCells=2,bool autoDrop=false,uint32_t magnetronModes=3,bool observeDrop=false)const{
  return frame_>=0&&world.match==match_&&world.frame==frame_&&world.inputSerial==inputSerial_&&
   flags==flags_&&dropEnabled_==autoDrop&&magnetronModes_==magnetronModes&&dropObserved_==(observeDrop||autoDrop)&&
   stepOptions_==std::array<int,6>{veteran,elite,pathTimeout,scanHz,targetPriority,rangeCells};
 }
 std::vector<Order> step(const World& world,uint32_t flags,int veteran,int elite,int pathTimeout,int scanHz=0,int targetPriority=0,int rangeCells=2,bool autoDrop=false,uint32_t magnetronModes=3,bool observeDrop=false){
  const int rangePadding=std::clamp(rangeCells,0,30)*256;
  if(!validWorld(world)){reset();return {};}
  if(world.match!=match_){reset();match_=world.match;}
  observeDrop|=autoDrop;
  // An unchanged callback must not allocate order buffers or rebuild actor
  // indices. Keep the existing receipt invalidation (expired sets frame_=-1).
  if(alreadyProcessed(world,flags,veteran,elite,pathTimeout,scanHz,targetPriority,rangeCells,autoDrop,magnetronModes,observeDrop))return {};
  std::vector<Order> combat,out;combat.reserve(16);out.reserve(MaxOrders);
  auto finishBatch=[&](std::vector<Order> orders){
   // Carry the exact source-snapshot identity through asynchronous planning.
   // Host does not dereference these raw numbers. The final native gateway
   // must reject any changed/missing identity; it cannot rebind to a new UID.
   for(auto&o:orders){
    stampProvenance(o,[&](uint32_t id){return actor(id);});
    if(o.purpose==DefenseOrder)defenseSent_[o.unit]=world.tick;
   }
   return orders;
  };
  stepOptions_={veteran,elite,pathTimeout,scanHz,targetPriority,rangeCells};
  frame_=world.frame;inputSerial_=world.inputSerial;flags_=flags;dropEnabled_=autoDrop;magnetronModes_=magnetronModes;dropObserved_=observeDrop;queued=docking=yielded=0;targetChecks=0;
  actors_.clear();enemies_.clear();refineries_.clear();trucks_.clear();areas_.clear();
  bool useOre=(flags&AutoOreReturn)||!ore_.empty(),useCombat=(flags&(AdvancedInput|MagnetronInput))&&world.intentCount;
  for(int i=0;i<world.count;++i){const auto&a=world.actors[i];if(!a.id)continue;actors_.add(a);
   if(useOre){if(a.kind==3&&(a.flags&Own))refineries_.push_back(&a);if(truck(&a))trucks_.push_back(&a);}
  }
  for(int i=0;i<world.refineryCount;++i)areas_[world.refineries[i].id]=&world.refineries[i];
  std::unordered_set<uint32_t> dropping;
  for(auto it=drops_.begin();it!=drops_.end();){const Actor*a=actor(it->first);if(!autoDrop||!a||a->manualVersion!=it->second.token||a->liftTarget!=it->second.victim)it=drops_.erase(it);else ++it;}
  if(observeDrop)for(int n=0;n<world.count;++n){const auto&a=world.actors[n];if(!(a.flags&Own)||!a.liftTarget||(a.flags&(Disabled|Limbo|OffMap|Transported)))continue;
   auto pending=drops_.find(a.id);if(pending!=drops_.end()){dropping.insert(a.id);if(world.frame-pending->second.sent<30)continue;}
   if(!(a.flags&DropHazard))continue;
   dropping.insert(a.id);if(autoDrop)add(combat,{a.id,a.manualVersion,0,0,13,0,MagnetronDropOrder,a.liftTarget});
  }
  std::unordered_set<uint32_t> defensePriority;
   if(flags&AntiTheft){
   for(auto it=defenseSent_.begin();it!=defenseSent_.end();)if(!actor(it->first))it=defenseSent_.erase(it);else ++it;
   for(int n=0;n<world.count;++n){const auto&e=world.actors[n];if(positionValid(e)&&(e.flags&Enemy)&&!(e.flags&(Cloaked|Transported|Limbo|OffMap|Protected)))enemies_.add(n,e);}
   int visited=0,checked=0,sent=0;
   for(;visited<world.count&&checked<128&&sent<6;++visited){int n=(defenseCursor_+visited)%world.count;const auto&a=world.actors[n];
    if(!(a.flags&PointDefense)||!(a.flags&Own)||!positionValid(a)||(a.flags&(Disabled|Limbo|OffMap|Transported)))continue;++checked;
    const Actor* current=actor(a.target);
    // A stale or unreachable target pointer is not an effective defense.
    // Keep a valid shot; otherwise let a nearer, eligible infiltrator replace it.
    if(defenseRetainsTarget(a,current)){defensePriority.insert(a.id);continue;}
     auto pending=defenseSent_.find(a.id);
     const bool cooling=pending!=defenseSent_.end()&&uint32_t(world.tick-pending->second)<350;
    // Raw rosters can contain duplicate actors. Candidate deduplication must
    // not depend on starting the delivery cooldown before final selection.
    if(std::any_of(combat.begin(),combat.end(),[&](const Order&o){return o.purpose==DefenseOrder&&o.unit==a.id;}))continue;
    const Actor* best=nullptr;int64_t bestDistance=INT64_MAX;
    enemies_.nearby(a.x,a.y,a.range,[&](int index){const auto&t=world.actors[index];if(!(t.flags&Saboteur))return;
     int64_t dx=int64_t(a.x)-t.x,dy=int64_t(a.y)-t.y,d=dx*dx+dy*dy;if(!canTarget(a,t,d,false))return;
     if(d<bestDistance||(d==bestDistance&&(!best||t.id<best->id))){best=&t;bestDistance=d;}
    });
    if(best){defensePriority.insert(a.id);
      if(!cooling&&add(combat,{a.id,a.manualVersion,best->id,0,1,0,DefenseOrder,0}))++sent;
     }
   }if(world.count)defenseCursor_=(defenseCursor_+visited)%world.count;
  }else defenseSent_.clear();

  std::unordered_set<uint32_t> active,suspended;
  if(useCombat){
   for(int i=0;i<world.intentCount;++i){const auto&intent=world.intents[i];const Actor* a=actor(intent.id);if(!intent.id||intent.mode>MagnetronMove||intent.cell%1000<=0||intent.cell%1000>=512||intent.cell/1000<=0||intent.cell/1000>=512)continue;bool mag=intent.mode==MagnetronMove;
    const bool global=(intent.global&IntentGlobal)!=0;
    const int stance=global?intentStance(intent.global):int(unitmodes::Mixed);
    const bool areaAnchor=global&&stance==unitmodes::AreaGuardStance&&(intent.global&IntentAreaAnchor)!=0;
    const bool enhanced=!mag||(intent.global&IntentEnhancedAcquisition)!=0;
    if(!(flags&(mag?MagnetronInput:AdvancedInput))||(mag&&!(magnetronModes&(global?2u:1u))))continue;
    if(global&&!unitmodes::automaticAcquisitionStance(stance))continue;
    if(a&&(!(a->flags&Own)||a->manualVersion!=intent.token))continue;
    if((intent.global&IntentSuspended)||!a||((flags&AntiTheft)&&(defensePriority.count(intent.id)||defenseRetainsTarget(*a,actor(a->target))))||a->combatFirst==UnknownCommandObservation||!positionValid(*a)||(a->flags&(Disabled|Transported|Limbo|OffMap|Manipulated|HarvesterDefending))||(mag&&!magnetron(*a))){
     // The Runtime intent is still authoritative. Preserve its existing
     // calculation state, but never generate an order from missing data.
     // Removal of the intent, a new token or changed mode still retires it.
     auto previous=advanced_.find(intent.id);
     if(previous!=advanced_.end()){
      const auto&t=previous->second;
      if(t.token==intent.token&&t.cell==intent.cell&&t.mode==intent.mode&&t.global==global&&
         t.stance==stance&&t.enhancedAcquisition==enhanced&&t.areaAnchor==areaAnchor)suspended.insert(intent.id);
     }
     continue;
    }
    active.insert(intent.id);auto&task=advanced_[intent.id];
    if(task.token!=intent.token||task.cell!=intent.cell||task.mode!=intent.mode||task.global!=global||task.stance!=stance||task.enhancedAcquisition!=enhanced||task.areaAnchor!=areaAnchor||
       (task.pointer&&task.pointer!=a->sourcePointer)||(task.type&&task.type!=a->type)){
     task={};task.token=intent.token;task.cell=intent.cell;task.mode=intent.mode;task.global=global;task.stance=stance;task.enhancedAcquisition=enhanced;task.moveCell=global?0:intent.cell;task.progress.begin(a->x,a->y,world.frame);
    }
    task.pointer=a->sourcePointer;task.type=a->type;
    task.areaAnchor=areaAnchor;
    if(areaAnchor){
     if(intent.global&IntentAreaManaged)task.areaManaged=true;
     // Runtime is the durable return owner. A newly selected calculation
     // backend must not enqueue another Move just because its private
     // continuation and progress counters start empty.
     if((intent.global&IntentAreaReturning)&&!task.areaReturning){
      task.areaManaged=task.areaReturning=true;task.moveCell=task.cell;task.sent=world.frame;
      task.progress={};task.progress.begin(a->x,a->y,world.frame);
      if(a->mission!=2&&a->destinationCell!=task.cell&&
         (a->x/256!=int(task.cell%1000)||a->y/256!=int(task.cell/1000)))
       task.continuation.submitted(2,0,task.cell,world.frame);
     }
     if(!(intent.global&IntentAreaManaged)&&a->mission==11&&a->queued==-1&&
        !a->target&&!a->destination&&!a->destinationCell&&
        a->x/256==int(task.cell%1000)&&a->y/256==int(task.cell/1000))
      task.areaManaged=task.areaReturning=false;
    }
    if(global&&mag&&!areaAnchor)task.progress.hold=true;
    task.observedStart=a->rearmStart;task.observedX=a->x;task.observedY=a->y;
    const bool renewed=task.continuation.observe(world.frame,a->mission,a->queued,a->target,a->destinationCell);
    if(renewed){
     task.urgent=true;
     if(!mag){task.pendingShot=false;task.retryShot=false;}
     else if(!a->liftTarget&&task.pendingShot){
      // Loss after a positive native receipt is an interruption, not a
      // failed magnetic shot. Keep normal mechanical timeout accounting.
      if(!task.continuation.seen)++magnetUnverified;
      task.pendingShot=false;task.retryShot=!task.continuation.seen;
     }
    }
    // A matching Attack is received even if a native approach destination
    // remains. Magnetic shot/attachment completion is still independent.
    if(!mag&&task.continuation.held())task.pendingShot=false;
    if(mag&&task.pendingShot){const Actor* t=actor(task.target);
     const auto attachment=magnetcycle::attachment(task.target,a->liftTarget,t&&(t->flags&Manipulated));
     if(attachment==magnetcycle::Attachment::Own){
      const auto wait=magnetcycle::liftWait(a->liftHeight,world.frame,task.sent,std::clamp(pathTimeout,45,900));
      if(wait==magnetcycle::LiftWait::Confirmed){++magnetShots;task.pendingShot=false;task.urgent=true;}
      else if(wait==magnetcycle::LiftWait::Expired){++magnetUnverified;task.pendingShot=false;task.urgent=true;}
      // The independent mayRotate gate below still blocks every release/attack until height is positive.
     }else if(attachment==magnetcycle::Attachment::Unavailable){
      // Another controller is not our shot. Rotate before altitude changes.
      task.pendingShot=false;task.urgent=true;task.continuation={};
     }else if(!task.continuation.awaiting()){
      attackMadeProgress(*a,task,world.frame);
      int64_t tx=t?int64_t(a->x)-t->x:0,ty=t?int64_t(a->y)-t->y:0;
      const auto*proof=magneticProbeFor(world,*a,task.target);
      // The pending command may lie outside a completed scan's early-stop
      // rings. Geometry fallback only measures its progress, never admits
      // another attack. A published proof takes precedence (e.g. detection).
      const bool reachable=t&&(t->flags&Enemy)&&(proof?(proof->flags&InAcquisitionRange)!=0:
       magneticAcquisition(*a,*t,tx*tx+ty*ty,rangePadding));
      const bool inRange=reachable&&(proof?(proof->flags&InWeaponRange)!=0:canTarget(*a,*t,tx*tx+ty*ty,true));
      const bool sameTarget=a->target==task.target;
      // A matching Attack can wait through the previous shot's rearm. The
      // stalled-shot budget starts after that observed cooldown, not at send.
      if(inRange&&sameTarget&&(a->mission==1||a->queued==1)&&
         a->rearmStart>=0&&a->rearmStart<=world.frame&&cooldown(*a,world.frame)>0)
       task.attackProgress=world.frame;
      const bool targetUnobserved=!t&&sameTarget;
      const bool guardOutOfRange=task.global&&task.stance==unitmodes::GuardStance&&t&&(!reachable||!inRange);
      const bool stalledRange=reachable&&!inRange&&world.frame-task.attackProgress>=24;
      if(guardOutOfRange||stalledRange){task.pendingShot=false;task.retryShot=false;task.urgent=true;}
      else if((!reachable&&!targetUnobserved)||
         magnetcycle::shotStalled(world.frame,task.attackProgress,std::clamp(pathTimeout,45,900))||
         (!sameTarget&&world.frame-task.sent>=12)){
       ++magnetUnverified;task.pendingShot=false;task.retryShot=true;task.urgent=true;
      }
     }
    }
   }
   int count=world.intentCount,sent=0;std::vector<int> work;work.reserve(128);uint8_t scheduled[MaxIntents]{};
   // New clicks and explicit rejected orders precede the round-robin cursor.
   // A new task at the end of a large selection need not wait a whole cycle.
   for(int i=0;i<count&&work.size()<128;++i){auto t=advanced_.find(world.intents[i].id);if(t!=advanced_.end()&&active.count(t->first)&&t->second.urgent){work.push_back(i);scheduled[i]=1;}}
   int traversed=0;for(;traversed<count&&work.size()<128;++traversed){int i=(cursor_+traversed)%count;if(!scheduled[i])work.push_back(i);}
   if(count)cursor_=(cursor_+traversed)%count;
   for(int i:work){const auto&intent=world.intents[i];auto it=advanced_.find(intent.id);const Actor* a=actor(intent.id);
    if(!a||it==advanced_.end()||!active.count(intent.id)||dropping.count(intent.id))continue;auto&task=it->second;bool mag=task.mode==MagnetronMove;int purpose=mag?3:1;
    if(!mag){stepAdvanced(world,*a,task,combat,veteran,elite,pathTimeout,scanHz,targetPriority);continue;}
    if(task.continuation.awaiting()&&!a->liftTarget){
     task.urgent=false;if(task.continuation.mission==1)task.progress.combat(a->x,a->y,world.frame);continue;
    }
    if(!task.areaAnchor){task.urgent=false;task.scanned=true;task.scannedAt=world.tick;}
    const Actor* current=task.attacking?actor(task.target):nullptr;if(current&&!positionValid(*current))current=nullptr;
    if(task.global&&task.stance==unitmodes::GuardStance&&task.attacking&&a->target&&!current){task.progress.combat(a->x,a->y,world.frame);continue;}
    const auto acquisitionSource=targetselection::sourceForIntent(task.global,
     task.stance==unitmodes::GuardStance,task.stance==unitmodes::AreaGuardStance,task.enhancedAcquisition);
    const auto priority=targetselection::priorityFor(acquisitionSource,uint32_t(targetPriority));
    const bool coverage=completeCombatCoverage(world,*a);
    // Don't continuously reset a shot waiting for its native event/animation.
    // A reload timer is ammo replenishment, not the weapon's rearm timer.
    // Once a shot/lift is observed, the next native Attack must be allowed to
    // release the beam even while its rearm timer is running or suspended.
    // Native execution still owns ROF; this never edits a weapon or timer.
    if(!magnetcycle::mayRotate(a->liftTarget,a->liftHeight)||task.pendingShot){task.progress.combat(a->x,a->y,world.frame);continue;}
    if(task.areaAnchor){stepAreaGuard(world,*a,task,combat,scanHz,pathTimeout,true);continue;}
    // AreaGuard scans the original native area for the same ranked winner
    // as other automatic stances. Keep the native approach/release lane;
    // a fresh in-range winner may replace a positively automatic target.
    if(task.global&&task.stance==unitmodes::AreaGuardStance){
     if(task.stopped&&(a->liftTarget||a->target||a->mission==1)&&world.frame-task.sent<12){task.progress.combat(a->x,a->y,world.frame);continue;}
     if(a->liftTarget){
      if(task.stopped&&world.frame-task.sent>=12)task.stopped=false;
      if(!task.stopped&&sent<MaxOrders&&world.frame>task.sent&&add(combat,{a->id,task.token,0,0,11,0,purpose})){++sent;task.stopped=true;}
      continue;
     }
     const bool nativeAttack=a->mission==1||a->queued==1;
     if(!coverage){task.progress.combat(a->x,a->y,world.frame);continue;}
     const Actor* areaWinner=nullptr;int32_t areaScore=0;bool winnerReady=false;
     for(int n=0;n<a->combatCount;++n){
      const auto&probe=world.combat[a->combatFirst+n];const Actor*t=actor(probe.target);++targetChecks;
      if(!magneticProof(probe)||!(probe.flags&InNativeArea)||!t||!positionValid(*t)||t->kind!=2||
         !(t->flags&Enemy)||t->flags&(Airborne|Manipulated|Organic|Protected|Transported|Limbo|OffMap)||
         ((t->flags&Cloaked)&&!(probe.flags&DetectedASWTarget)))continue;
      if(targetselection::retailReplaceWinner(probe.retailScore,areaScore)){
       areaWinner=t;areaScore=probe.retailScore;winnerReady=(probe.flags&InWeaponRange)!=0;
      }
     }
     // Never cancel an event still queued or a native approach. No new Move
     // is issued here, and the mechanical gate above preserves an active lift.
     if(areaWinner&&winnerReady&&areaWinner->id!=a->target&&a->queued==-1&&a->mission!=2&&
        !a->destination&&!a->destinationCell&&
        (!task.stopped||world.frame-task.sent>=12)&&sent<MaxOrders&&world.frame>task.sent){
      if(add(combat,{a->id,task.token,areaWinner->id,0,1,0,purpose}))++sent;
      task.progress.combat(a->x,a->y,world.frame);continue;
     }
     const Actor*nativeTarget=actor(a->target);
     if(a->target&&!nativeTarget){task.progress.combat(a->x,a->y,world.frame);continue;} // An unpublished target page is not proof the native target disappeared.
     const auto*proof=nativeTarget?magneticProbeFor(world,*a,nativeTarget->id):nullptr;
     if(!nativeTarget||!positionValid(*nativeTarget)||!(nativeTarget->flags&Enemy)||
        (!proof&&!compatibleTarget(*a,*nativeTarget,true))){
      if(task.stopped&&nativeAttack&&world.frame-task.sent>=12)task.stopped=false;
      if((task.attacking||nativeAttack)&&!task.stopped&&sent<MaxOrders&&world.frame>task.sent&&add(combat,{a->id,task.token,0,0,11,0,purpose})){++sent;task.stopped=true;}
      else{task.target=0;task.attacking=false;}
      task.progress.combat(a->x,a->y,world.frame);continue;
     }
     task.target=nativeTarget->id;
     int64_t dx=int64_t(a->x)-nativeTarget->x,dy=int64_t(a->y)-nativeTarget->y;
     const bool inRange=proof?(proof->flags&InWeaponRange)!=0:canTarget(*a,*nativeTarget,dx*dx+dy*dy,true);
     if(!inRange){
      // Native Area Guard owns the approach. If our prior in-range Attack
      // became a pursuit, restore Area Guard rather than chase past its area.
      if(task.stopped&&nativeAttack&&world.frame-task.sent>=12)task.stopped=false;
      if((task.attacking||nativeAttack)&&!task.stopped&&sent<MaxOrders&&world.frame>task.sent&&add(combat,{a->id,task.token,0,0,11,0,purpose})){++sent;task.stopped=true;}
      else task.attacking=false;
      task.progress.combat(a->x,a->y,world.frame);continue;
     }
     if(nativeAttack){task.attacking=true;task.stopped=false;task.progress.combat(a->x,a->y,world.frame);continue;}
     if(a->mission==2||a->queued==2){task.attacking=false;task.stopped=false;task.progress.combat(a->x,a->y,world.frame);continue;}
     // Avoid replacing a just-restored Area Guard mission before the native
     // mission has had a short chance to reacquire/approach its target.
     if(task.stopped&&world.frame-task.sent<12){task.progress.combat(a->x,a->y,world.frame);continue;}
     if(!proof||!(proof->flags&InWeaponRange)||!(proof->flags&InNativeArea)){
      task.progress.combat(a->x,a->y,world.frame);continue;
     }
     task.stopped=false;
     // Only the proven native Area Guard target, and only inside weapon
     // range, may be converted into an Attack event. Movement remains native.
     if(sent<MaxOrders&&world.frame>task.sent&&add(combat,{a->id,task.token,nativeTarget->id,0,1,0,purpose}))++sent;
     task.progress.combat(a->x,a->y,world.frame);continue;
    }
    // An accepted Idle may be queued several frames ahead of the observation.
    // Do not immediately replace it with the same still-active Attack.
    if(task.stopped&&(a->liftTarget||a->target||a->mission==1)&&world.frame-task.sent<12)continue;
    if(!coverage){
     // An unknown scan never means "no threat". A positively observed raised
     // attachment may still complete its independent release operation.
     if(a->liftTarget&&(!task.stopped||world.frame-task.sent>=12)&&
        sent<MaxOrders&&world.frame>task.sent&&add(combat,{a->id,task.token,0,0,5,0,purpose}))++sent;
     task.progress.combat(a->x,a->y,world.frame);continue;
    }
    const Actor* best=nullptr;targetselection::CandidateRank bestRank{};
    int32_t bestRetailScore=0;bool rangeTarget=false,bestInRange=false,bestStalled=false,bestTooClose=false;
    for(int n=0;n<a->combatCount;++n){
     const auto&probe=world.combat[a->combatFirst+n];const Actor*enemy=actor(probe.target);++targetChecks;
     if(!magneticProof(probe)||!enemy||!positionValid(*enemy)||enemy->kind!=2||
        !(enemy->flags&Enemy)||enemy->flags&(Airborne|Manipulated|Organic|Protected|Transported|Limbo|OffMap)||
        ((enemy->flags&Cloaked)&&!(probe.flags&DetectedASWTarget)))continue;
     const bool inRange=(probe.flags&InWeaponRange)!=0;
     if(!targetselection::admitted(acquisitionSource,true,targetselection::Threat::Accepted,inRange,
        (probe.flags&InNativeArea)!=0,(probe.flags&InAcquisitionRange)!=0))continue;
     rangeTarget=true;if(enemy->id==a->liftTarget)continue;
     const bool stalled=task.retryShot&&enemy->id==task.target;
     const targetselection::CandidateRank rank{inRange,nativeorders::value(enemy->cost,enemy->veterancy,veteran,elite),
      double(probe.effectiveness),enemy->id==a->target,0,enemy->id,(probe.flags&MindControlDeprioritized)!=0};
     if(targetselection::customPriority(priority)&&!std::isfinite(targetselection::primaryScore(priority,rank)))continue;
     // Stalled-shot exclusion is a mechanical retry, not a targeting
     // strategy. Within each eligible class keep the common comparator and
     // native first-on-tie traversal order. Use the stalled target only if no
     // other admitted candidate exists.
     const bool better=!best||(bestStalled!=stalled?!stalled:
       targetselection::customPriority(priority)?targetselection::preferCustom(priority,rank,bestRank):
        targetselection::retailReplaceWinner(probe.retailScore,bestRetailScore));
     if(better){
      best=enemy;bestRank=rank;bestRetailScore=probe.retailScore;
      bestInRange=inRange;bestStalled=stalled;bestTooClose=(probe.flags&NeedsReposition)!=0;
     }
    }
    if(task.global&&task.stance==unitmodes::GuardStance&&!task.attacking&&!task.retryShot&&best&&bestInRange&&a->target==best->id&&(a->mission==1||a->queued==1)){
     task.attacking=true;task.target=best->id;task.pendingShot=false;task.stopped=false;task.progress.combat(a->x,a->y,world.frame);continue;
    }
    if(best){task.progress.combat(a->x,a->y,world.frame);
     // Let normal Attack pursue first; a turret target is not movement.
     bool continueMove=task.pursuit==best->id&&!task.attacking;
     bool stalled=task.attacking&&task.target==best->id&&world.frame-task.attackProgress>=24;
     if(!bestInRange&&(continueMove||stalled)){
      if(task.global&&task.stance==unitmodes::GuardStance){
       if(sent<MaxOrders&&world.frame>task.sent&&add(combat,{a->id,task.token,0,0,5,0,purpose}))++sent;
       continue;
      }
      uint32_t destination=rangeMoveCell(*a,*best,bestTooClose);bool pending=continueMove&&!task.continuation.renew()&&world.frame-task.sent<12;
      bool moving=continueMove&&a->mission==2&&a->destinationCell==task.moveCell;
      int64_t dx=int64_t(a->x)-(int(task.moveCell%1000)*256+128),dy=int64_t(a->y)-(int(task.moveCell/1000)*256+128);
      bool arrived=dx*dx+dy*dy<=128*128;
      if(destination&&!pending&&(!moving||arrived)&&world.frame>task.sent)add(combat,{a->id,task.token,0,destination,2,11,purpose,0,best->id});
      continue;
     }
     if(bestStalled&&a->target==best->id&&a->mission==1&&!a->liftTarget){
      if(sent<MaxOrders&&add(combat,{a->id,task.token,0,0,5,0,purpose}))++sent;
      continue;
     }
     bool attack=task.retryShot||!task.attacking||task.target!=best->id||((a->target!=best->id||a->mission!=1)&&(task.continuation.renew()||world.frame-task.sent>=12));
     if(sent<MaxOrders&&world.frame>task.sent&&attack&&add(combat,{a->id,task.token,best->id,0,1,0,purpose}))++sent;
     continue;
    }
    // Guard never chases: if its target leaves weapon range, cancel the old
    // Attack/Move and restore native Guard. Area Guard is handled above by the
    // native area-limited target and Attack stance owns unrestricted pursuit.
    if(task.global&&task.stance==unitmodes::GuardStance&&!best){
     if(task.stopped&&(task.attacking||a->mission==1||a->mission==2||a->queued==2||a->liftTarget)&&world.frame-task.sent>=12)task.stopped=false;
     if(!task.stopped&&(task.attacking||task.pursuit||task.moveCell||a->mission==2||a->queued==2||a->liftTarget)){
      if(sent<MaxOrders&&world.frame>task.sent&&add(combat,{a->id,task.token,0,0,5,0,purpose})){++sent;task.stopped=true;}
     }
     continue;
    }
    // Release a real attachment even during an explicit route. A stationary
    // rotation keeps scanning until an eligible target is available.
    // Attack mission alone is not proof of a live beam.
    if(task.progress.hold||a->liftTarget){
     const bool activeBeam=a->liftTarget||a->target;
     if(task.attacking||(activeBeam&&(!task.stopped||a->liftTarget)&&world.frame-task.sent>=12)){
      if(sent<MaxOrders&&add(combat,{a->id,task.token,0,0,5,0,purpose}))++sent;
     }else if(!activeBeam)task.stopped=true;
     continue;
    }
    if(rangeTarget){task.progress.combat(a->x,a->y,world.frame);continue;}
    // Sticky (6) permanently blocks Unit::ReadyToNextMission. Ordinary
    // Guard stays interruptible by both native clicks and future automation.
    const bool returning=task.attacking||task.moveCell!=task.cell||task.pursuit;
    if(returning){task.progress={};task.progress.begin(a->x,a->y,world.frame);}
    task.progress.update(a->x,a->y,world.frame,a->mission,int(task.cell%1000)*256+128,int(task.cell/1000)*256+128,std::clamp(pathTimeout,30,900));
    if(task.progress.hold){
     if(!task.stopped&&sent<MaxOrders&&add(combat,{a->id,task.token,0,0,5,0,purpose}))++sent;
     continue;
    }
    // The original Move or our restored Move may be overwritten even with
    // no enemy remaining. Continue toward the explicit anchor, not Guard.
    const bool routeObserved=a->mission==2&&a->destinationCell==task.cell;
    const bool pending=!returning&&!task.continuation.renew()&&world.frame-task.sent<12;
    if(!routeObserved&&!pending&&a->queued==-1&&sent<MaxOrders&&
       add(combat,{a->id,task.token,0,task.cell,2,11,purpose}))++sent;
   }
  }
  for(auto i=advanced_.begin();i!=advanced_.end();)if(!active.count(i->first)&&!suspended.count(i->first))i=advanced_.erase(i);else ++i;
  if(!useOre)return finishBatch(std::move(combat));
  for(auto i=ore_.begin();i!=ore_.end();){const Actor*a=actor(i->id),*refinery=actor(i->refinery);
   // A disappearing/invalid miner is NOT evidence that it unloaded.
   double cargo=a?load(*a):-1;bool defending=a&&(a->flags&HarvesterDefending);
   if(!truck(a)||cargo<=0||a->manualVersion!=i->token||(!defending&&((a->flags&OrePaused)||active.count(a->id)))){
    if(a&&cargo<=0){auto status=effects::cargo(i->initialCargo,cargo,i->dockingObserved||(a->flags&Unloading));
     if(status==effects::Cargo::Delivered)++oreDelivered;
     else ++oreUnverified;}
    i=ore_.erase(i);continue;
   }
   // Keep this exact vector entry, refinery and waiting-cell reservation.
   // Generated Attack/Move missions and elapsed defense time must not erase,
   // reorder, time out or reacquire a miner under the same manual token.
   if(defending){i->suspended=true;i->readySince=-1;++i;continue;}
   if(i->suspended){
    i->suspended=false;i->resumePending=true;i->stage=ore::Waiting;
    i->x=a->x;i->y=a->y;i->progressFrame=world.frame;i->sent=-100000;
    i->repaths=i->dockAttempts=0;i->readySince=-1;
   }
   if(a->flags&Unloading){i->dockingObserved=true;i->stage=ore::Docking;i->waitCell=0;}
   if(!refineryValid(refinery)||!compatible(*a,*refinery)){
    const Actor* replacement=nearest(*a);uint32_t id=replacement?replacement->id:0;
    if(i->refinery!=id){i->refinery=id;i->stage=ore::Waiting;i->waitCell=0;i->repaths=i->dockAttempts=0;i->progressFrame=world.frame;i->sent=-100000;i->bypassUsed=i->priority=false;i->readySince=-1;}
   }++i;
  }
  if(!(flags&AutoOreReturn)){
   oreTurns_.clear();
   for(auto i=ore_.begin();i!=ore_.end();){if(i->suspended){++queued;++i;continue;}if(i->stage==ore::Docking||i->stage==ore::Yielding||!i->refinery){i=ore_.erase(i);continue;}
    if(add(out,{i->id,i->token,0,i->refinery,7,0x34,2,i->refinery}))++i;else break;
   }return finishBatch(merge(combat,out));
  }
  oreIDs_.clear();for(const auto&job:ore_)oreIDs_.insert(job.id);
  std::vector<const Actor*> newTrucks;
  for(const auto*a:trucks_)if(!(a->flags&(OrePaused|HarvesterDefending))&&!active.count(a->id)&&!oreIDs_.count(a->id)&&(returningRefinery(*a)||(load(*a)>0&&a->mission==12)
    ||(full(*a)&&ore::returnStage(a->mission,a->queued))))newTrucks.push_back(a);
  std::sort(newTrucks.begin(),newTrucks.end(),[](auto*a,auto*b){return a->id<b->id;});
  for(const auto*a:newTrucks){if(ore_.size()>=ore::MaxJobs)break;const Actor* refinery=returningRefinery(*a);if(!refinery)refinery=nearest(*a);if(!refinery)continue;
   OreJob job{a->id,refinery->id,a->manualVersion};job.x=a->x;job.y=a->y;job.progressFrame=world.frame;job.initialCargo=load(*a);job.dockingObserved=(a->flags&Unloading)!=0;
   if(a->flags&Unloading)job.stage=ore::Docking;ore_.push_back(job);
  }
  // A stalled native Enter must not reserve this dock forever. Yield only
  // our reservation; retain the game's existing task and never pull a truck
  // out of an observed radio handshake or active unloading.
  for(auto&job:ore_){const Actor*a=actor(job.id),*r=actor(job.refinery);if(job.suspended||!a||!r)continue;
   bool moved=std::abs(int64_t(a->x)-job.x)+std::abs(int64_t(a->y)-job.y)>=32;
   if(moved){job.x=a->x;job.y=a->y;job.progressFrame=world.frame;if(job.stage==ore::Yielding)job.stage=ore::Docking;}
   bool linked=false;for(uint32_t id:r->radioIDs)if(id==job.id)linked=true;
   if((a->flags&Unloading)||linked){job.dockingObserved=true;job.stage=ore::Docking;job.progressFrame=world.frame;}
   else if(job.stage==ore::Docking&&ore::yieldStalledDock(dockDistance(*a,*r)<=ore::NearDockCells,
   a->mission==7||a->queued==7,linked,(a->flags&Unloading)!=0,
   world.frame-job.sent,world.frame-job.progressFrame)){job.stage=ore::Yielding;job.waitCell=0;}
  }
  // Arrival is physical, never inferred from an accepted OutList event.
  for(auto&job:ore_){if(job.suspended)continue;const Actor*a=actor(job.id),*r=actor(job.refinery);
   if(a&&r&&dockDistance(*a,*r)<=ore::NearDockCells){if(job.readySince<0)job.readySince=world.frame;}else job.readySince=-1;
  }
  // End a turn on completion, cancellation, refinery change or bounded failure.
  // A linked/unloading unit is still protected by native occupancy afterwards.
  for(auto it=oreTurns_.begin();it!=oreTurns_.end();){auto&t=it->second;auto*w=oreJob(t.winner),*d=oreJob(t.displaced);const Actor*a=actor(t.winner),*b=actor(t.displaced),*r=actor(it->first);
   bool invalid=!w||!d||w->refinery!=it->first||d->refinery!=it->first||!refineryValid(r)||!a||!b||w->token!=t.winnerToken||d->token!=t.displacedToken;
   bool suspended=(w&&w->suspended)||(d&&d->suspended);
   bool timeout=!suspended&&world.frame-t.started>=(t.released?ore::TurnTimeoutFrames:ore::YieldTimeoutFrames);
   bool cancel=!invalid&&((!t.released&&((b->flags&Unloading)||dockDistance(*b,*r)<=ore::FarDockCells||w->readySince<0))||w->stage==ore::Yielding);
   if(invalid||suspended||timeout||cancel){
    if(timeout)++oreTurnTimeouts;
    if(d&&!d->suspended&&d->refinery==it->first&&t.releaseAccepted&&b&&r&&!(b->flags&Unloading)&&!linked(*r,d->id))d->stage=ore::Waiting;
    it=oreTurns_.erase(it);continue;
   }
   // Admission is not execution: wait for both the native Move to be observed
   // and the old radio reservation to disappear before issuing the new Enter.
   if(t.releaseAccepted&&!t.released&&!linked(*r,d->id)&&b->destination!=r->id&&b->mission==2){t.released=true;d->stage=ore::Approaching;w->progressFrame=world.frame;}
   ++it;
  }
  waitingCells_.clear();for(const auto&job:ore_)if(job.waitCell&&job.stage!=ore::Docking)waitingCells_.insert(job.waitCell);
  std::unordered_map<uint32_t,uint32_t> heads;
  auto rank=[&](const OreJob&j){const Actor*a=actor(j.id),*r=actor(j.refinery);
   if(a&&r&&((a->flags&Unloading)||linked(*r,j.id)))return 0;
   if(j.stage==ore::Docking)return 1;return j.priority?2:3;
  };
  for(const auto&job:ore_){if(job.suspended||job.stage==ore::Yielding)continue;auto h=heads.find(job.refinery);
   if(h==heads.end()||rank(job)<rank(*oreJob(h->second)))heads[job.refinery]=job.id;
  }
  // One bypass per load cycle. The displaced FIFO owner gets the next turn;
  // the winner is also non-preemptible. No repeated proximity-based swapping.
  for(auto&headJob:ore_){if(headJob.suspended)continue;uint32_t refineryID=headJob.refinery;if(heads[refineryID]!=headJob.id||oreTurns_.count(refineryID))continue;auto*d=&headJob;const Actor*b=actor(d->id),*r=actor(refineryID);
   if(!b||!r||d->bypassUsed||(b->flags&Unloading)||dockDistance(*b,*r)<=ore::FarDockCells||occupied(*r,d->id))continue;
   OreJob*w=nullptr;
   for(auto&j:ore_)if(!j.suspended&&j.refinery==refineryID&&j.id!=d->id&&j.readySince>=0&&j.stage!=ore::Yielding){const Actor*a=actor(j.id);
    if(a&&!(a->flags&Unloading)&&(!w||j.readySince<w->readySince))w=&j;
   }
   if(!w)continue;
   uint32_t cell=waitingCell(*d);if(!cell)continue; // No safe native Move, no takeover.
   if(d->waitCell)waitingCells_.erase(d->waitCell);d->waitCell=cell;waitingCells_.insert(cell);
   d->bypassUsed=d->priority=w->bypassUsed=true;++oreBypasses;oreTurns_[refineryID]={w->id,d->id,w->token,d->token,world.frame};
  }
  // Submit releases before regular waiting moves so a large queue cannot
  // consume the entire order budget. Retrying is bounded even on rejection.
  for(auto&job:ore_){if(job.suspended)continue;auto it=oreTurns_.find(job.refinery);if(it==oreTurns_.end()||it->second.displaced!=job.id)continue;auto&t=it->second;
   if(t.released||t.attempts>=ore::MaxDockAttempts||world.frame-t.sent<ore::YieldRetryFrames)continue;
   // Repeated actors must not reserve a second release or waiting cell for
   // the same turn while its first candidate awaits final batch selection.
   if(std::any_of(out.begin(),out.end(),[&](const Order&o){return o.purpose==OreYield&&o.refinery==job.refinery;}))continue;
   const auto*c=sample(job,job.waitCell);if(!c||c->occupation||c->land==2||c->land==7){waitingCells_.erase(job.waitCell);job.waitCell=waitingCell(job);if(job.waitCell)waitingCells_.insert(job.waitCell);}
   if(job.waitCell)add(out,{job.id,job.token,0,job.waitCell,2,11,OreYield,job.refinery});
  }
  for(auto&job:ore_){const Actor* a=actor(job.id),*refinery=actor(job.refinery);if(job.suspended||!a||!refinery){++queued;continue;}
   auto turn=oreTurns_.find(job.refinery);
   if(turn!=oreTurns_.end()){
    const auto&t=turn->second;
    if(job.id==t.displaced||(!t.released&&job.id==t.winner)){++queued;continue;}
   }
   if(job.stage==ore::Yielding){++queued;++yielded;continue;}
   bool first=turn!=oreTurns_.end()?turn->second.winner==job.id:heads[job.refinery]==job.id;
   bool busy=occupied(*refinery,job.id);
   if(job.stage==ore::Docking){++docking;
    if(first&&ore::retryDockEnter(dockDistance(*a,*refinery)<=ore::NearDockCells,
   a->mission==7||a->queued==7,busy,(a->flags&Unloading)!=0,
   job.resumePending,a->destination!=job.refinery,world.frame-job.sent,job.dockAttempts))
    add(out,{job.id,job.token,0,job.refinery,7,0x34,0,job.refinery});
    continue;
   }
   // Adopt a game-side Enter already underway, or a miner physically at
   // the unloading slot, rather than issuing a second Enter on the same turn.
   if(first&&!busy){
    const bool nearDock=dockDistance(*a,*refinery)<=ore::NearDockCells;
    if((a->mission==7||a->queued==7)||(nearDock&&job.dockAttempts>0)){
     job.stage=ore::Docking;job.dockingObserved|=(a->flags&Unloading)!=0;
     ++docking;continue;
    }
    if(add(out,{job.id,job.token,0,job.refinery,7,0x34,0,job.refinery}))++docking;else ++queued;
    continue;
   }
   ++queued;
   if(job.stage==ore::Waiting&&job.waitCell){const auto*c=sample(job,job.waitCell);
    if(!c||c->occupation||c->land==2||c->land==7){waitingCells_.erase(job.waitCell);job.waitCell=0;}
   }
   if(std::abs(a->x-job.x)+std::abs(a->y-job.y)>=32){job.x=a->x;job.y=a->y;job.progressFrame=world.frame;}
   if(job.stage==ore::Approaching){
    uint32_t here=uint32_t((a->y/256)*1000+a->x/256);if(here==job.waitCell)continue;
    const auto*cell=sample(job,job.waitCell);bool blocked=!cell||cell->occupation||cell->land==2||cell->land==7;
    if(world.frame-job.sent<30||(!blocked&&world.frame-job.progressFrame<90)||job.repaths>=3)continue;
    uint32_t replacement=waitingCell(job);if(!replacement)continue;
    waitingCells_.erase(job.waitCell);job.waitCell=replacement;waitingCells_.insert(replacement);job.stage=ore::Waiting;job.progressFrame=world.frame;++job.repaths;
   }
   if(!job.waitCell){job.waitCell=waitingCell(job);if(job.waitCell)waitingCells_.insert(job.waitCell);}
   if(job.waitCell)add(out,{job.id,job.token,0,job.waitCell,2,11,0,job.refinery});
  }
  return finishBatch(merge(combat,out));
 }
};
}}

