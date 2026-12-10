#pragma once
#include "game_view.h"
#include "projection.h"
#include "../../assist/source/cooperative_plan.h"
#include "../../assist/source/cooperative_capture_identity.h"
#include "cooperative_damage.h"
#include <unordered_map>
#include <unordered_set>
namespace external {
struct CooperativeRoster {
 const uint32_t* pointers=nullptr;
 int count=0;
 uint32_t(*resolve)(uint32_t)=nullptr;
};
template<class Read,class Quotas> assist::cooperative::Input cooperativeInput(Read read,const assist::cooperative::Request&r,Quotas quota,assist::cooperative::CapturedIdentities*identities=nullptr,const CooperativeRoster&roster={}){
 using namespace assist;cooperative::Input out;out.mode=r.mode;out.clicked=r.target;out.centerX=r.cameraX;out.centerY=r.cameraY;out.radiusCells=cooperative::radiusCells(r.airRadiusCells);out.coveragePercent=cooperative::damagePercent(r.airDamagePercent);if(!cooperative::valid(r))return out;
 GameView<Read> game(read);uint32_t house=game.template get<uint32_t>(0xA83D4C);int frame=game.template get<int>(0xA8ED84,-1);
 if(house<0x10000||frame<0||!game.template get<uint8_t>(0xA8E9A0))return out;
 const bool native=roster.pointers&&roster.resolve;
 const auto decoded=native?std::vector<uint32_t>{}:game.vec(0xA8EC78);
 const uint32_t* all=native?roster.pointers:decoded.data();
 const size_t count=native?size_t(roster.count):decoded.size();
 std::unordered_map<uint32_t,uint32_t> byID;
 if(!native){
  byID.reserve(count);
  for(uint32_t p:decoded){const auto id=game.template get<uint32_t>(p+0x10);if(id)byID.emplace(id,p);}
 }
 const auto resolve=[&](uint32_t id){
  if(native)return roster.resolve(id);
  const auto found=byID.find(id);return found==byID.end()?0u:found->second;
 };
 const uint32_t clicked=resolve(r.target);
 if(!clicked||game.type(clicked,game.kind(clicked))!=r.type||(cooperative::damageMode(r.mode)&&r.centerObject!=clicked))return out;
 const bool enter=r.mode==cooperative::Enter;
 // All phases below read the same frame or continuous native observation.
 // Compute occupancy once per destination, including the clicked transport.
 std::unordered_map<uint32_t,EntryCapacity> capacities;
 const auto capacityFor=[&](uint32_t p)->const EntryCapacity&{
  auto [at,inserted]=capacities.try_emplace(p);
  if(inserted)at->second=game.capacity(p);
  return at->second;
 };
 const EntryCapacity* clickedCapacity=nullptr;
 // Freeze the screen bounds at click time, before the user scrolls again.
 Projection projection;projection.width=r.viewWidth;projection.height=r.viewHeight;projection.cameraX=r.cameraX;projection.cameraY=r.cameraY;projection.zScale=game.template get<double>(0xB0CD48,0.0866025403784);
 std::vector<uint32_t> sources,targets;std::vector<planner::Actor> sourceCombat,targetCombat;
 for(int i=0;i<r.count;++i){uint32_t p=resolve(r.sources[i].id);if(!p)continue;int k=game.kind(p);uint32_t t=game.type(p,k);
  if(!game.live(p)||game.template get<uint32_t>(p+0x21C)!=house||game.template get<uint8_t>(p+0x1C8)||game.template get<uint32_t>(p+0x11C)||!t)continue;
  planner::Actor combat{};
  if(enter){
   if(k!=1&&k!=2)continue;
   if(!clickedCapacity)clickedCapacity=&capacityFor(clicked);
   if(!game.entryCompatible(p,clicked,house,clickedCapacity))continue;
  }
  else{
   combat=game.combat(p,frame,true);
   if(!((k==0||k==2)&&(combat.flags&planner::Airborne))||(combat.flags&(planner::Manipulated|planner::TemporalTarget)))continue;
  }
  int slots=enter?game.entrySlots(p,*clickedCapacity):1;
  uint32_t destination=enter?game.entryDestination(p):0;
  uint32_t reserved=destination&&capacityFor(destination).singleVehicle&&game.radioLinked(destination,p)?game.template get<uint32_t>(destination+0x10):0;
  out.units.push_back({r.sources[i],t,game.template get<int>(p+0x9C),game.template get<int>(p+0xA0),slots,reserved});sources.push_back(p);sourceCombat.push_back(combat);
 }
 if(sources.empty())return out;
 struct Candidate {uint32_t pointer,id;int64_t distance;};std::vector<Candidate> candidates;
 const int clickedKind=game.kind(clicked);
 for(size_t n=0;n<count;++n){uint32_t p=all[n];if(!game.live(p))continue;int k=game.kind(p);uint32_t t=game.type(p,k);
  if(enter){if(t!=r.type||k!=clickedKind||!capacityFor(p).maximum)continue;}
  else if(!game.enemy(p,house))continue;
  if(r.mode==cooperative::AirSingle){if(p!=clicked)continue;}
  else if(r.mode==cooperative::AirDamage){auto combat=game.combat(p,frame,false);
   if(k!=2||(combat.flags&(planner::Airborne|planner::Manipulated))||cooperative::distance(r.cameraX,r.cameraY,combat.x,combat.y)>int64_t(cooperative::radiusCells(r.airRadiusCells)*256)*(cooperative::radiusCells(r.airRadiusCells)*256))continue;
  }else {int sx,sy;if(!project(projection,game.template get<int>(p+0x9C),game.template get<int>(p+0xA0),game.template get<int>(p+0xA4),sx,sy)||sx<0||sy<0||sx>=projection.width||sy>=projection.height)continue;}
  candidates.push_back({p,game.template get<uint32_t>(p+0x10),cooperative::distance(out.units[0].x,out.units[0].y,game.template get<int>(p+0x9C),game.template get<int>(p+0xA0))});
 }
 // A busy screen is bounded without depending on engine vector ordering.
 // Freeze every key once: reading moving units inside std::sort both repeats
 // process reads and can violate the comparator's strict ordering contract.
 std::sort(candidates.begin(),candidates.end(),[&](const Candidate&a,const Candidate&b){const bool ac=a.pointer==clicked,bc=b.pointer==clicked;if(ac!=bc)return ac;return a.distance!=b.distance?a.distance<b.distance:a.id<b.id;});
 std::unordered_map<uint32_t,int> incoming;
 std::unordered_set<uint32_t> selectedSources(sources.begin(),sources.end());
 std::unordered_set<uint32_t> candidateTargets;
 if(enter){
  const size_t limit=std::min(candidates.size(),size_t(cooperative::MaxTargets));
  candidateTargets.reserve(limit);
  for(size_t i=0;i<limit;++i)candidateTargets.insert(candidates[i].pointer);
 }
 if(enter)for(size_t n=0;n<count;++n){const uint32_t q=all[n];if(!game.live(q)||game.template get<uint32_t>(q+0x21C)!=house||game.template get<uint32_t>(q+0x11C)||selectedSources.count(q))continue;
  uint32_t target=game.entryDestination(q);
  if(!candidateTargets.count(target))continue;
  // Single-vehicle facilities count actual radio contacts in used already.
  const auto& capacity=capacityFor(target);
  if(capacity.singleVehicle&&game.radioLinked(target,q))continue;
  int slots=game.entrySlots(q,capacity);
  if(slots)incoming[target]+=slots;
 }
 std::unordered_map<uint32_t,cooperative::Quota> quotas;
 std::vector<const EntryCapacity*> targetCapacities;
 for(const auto&candidate:candidates){uint32_t p=candidate.pointer;if(targets.size()>=cooperative::MaxTargets)break;int k=game.kind(p);uint32_t t=game.type(p,k);cooperative::Target target{};target.id=candidate.id;target.type=t;target.x=game.template get<int>(p+0x9C);target.y=game.template get<int>(p+0xA0);
  auto [quotaEntry,inserted]=quotas.try_emplace(t);
  if(inserted)quotaEntry->second=quota(t);
  target.quota=quotaEntry->second;
  if(enter){const auto& c=capacityFor(p);target.used=c.used;target.free=std::max(0,c.maximum-c.used);
   target.free=std::max(0,target.free-incoming[p]);
   targetCapacities.push_back(&c);
  }
  auto combat=game.combat(p,frame,false);target.hp=game.template get<int>(p+0x6C);target.kind=k;target.enemy=game.enemy(p,house);target.airborne=(combat.flags&planner::Airborne)!=0;
  out.targets.push_back(target);targets.push_back(p);targetCombat.push_back(combat);
 }
 out.compatible.resize(sources.size()*targets.size());
 if(cooperative::damageMode(r.mode))out.expectedDamage.resize(sources.size()*targets.size());
 for(size_t i=0;i<sources.size();++i)for(size_t j=0;j<targets.size();++j){size_t at=i*targets.size()+j;
  if(enter){
   // Every source in this matrix already passed compatibility with clicked.
   out.compatible[at]=targets[j]==clicked||game.entryCompatible(sources[i],targets[j],house,targetCapacities[j]);
  }else out.compatible[at]=planner::compatibleTarget(sourceCombat[i],targetCombat[j],false);
  if(cooperative::damageMode(r.mode)){auto estimate=cooperativedamage::estimate(game,sources[i],targets[j],sourceCombat[i],targetCombat[j]);out.expectedDamage[at]=estimate.damage;out.compatible[at]=out.compatible[at]&&cooperative::validDamage(estimate.damage);}
 }
 // House changes invalidate this whole read; commands will also be checked late.
 if(house!=game.template get<uint32_t>(0xA83D4C))return cooperative::Input{};
 if(identities){
  identities->mode=r.mode;identities->house=house;
  identities->actors.reserve(sources.size());identities->targets.reserve(targets.size());
  for(size_t i=0;i<sources.size();++i)identities->actors.push_back({out.units[i].source.id,sources[i],out.units[i].source.token});
  for(size_t i=0;i<targets.size();++i)identities->targets.push_back({out.targets[i].id,targets[i]});
 }
 return out;
}
}
