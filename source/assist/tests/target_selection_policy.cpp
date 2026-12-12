#include "../source/target_selection_policy.h"
#include <cassert>
#include <initializer_list>
#include <vector>
#include <utility>
using namespace assist::targetselection;
int main(){
 assert(sourceForIntent(false,false,false,false)==Source::NativeAttackMove);
 assert(sourceForIntent(false,false,false,true)==Source::AdvancedAttackMove);
 assert(sourceForIntent(true,false,false,true)==Source::Attack);
 assert(sourceForIntent(true,true,false,true)==Source::Guard);
 assert(sourceForIntent(true,false,true,true)==Source::AreaGuard);
 for(auto source:{Source::Guard,Source::AreaGuard,Source::Attack,Source::NativeAttackMove,Source::AdvancedAttackMove}){
  assert(policy(source).threatRequired);
  assert(!admitted(source,true,Threat::Unknown,true,true,true));
  assert(!admitted(source,true,Threat::Rejected,true,true,true));
  assert(!admitted(source,false,Threat::Accepted,true,true,true));
  assert(admitted(source,true,Threat::Accepted,true,true,true));
  assert(!canRank(source,true,Threat::Rejected));
  assert(canRank(source,true,Threat::Accepted));
  assert(canRank(source,false,Threat::Accepted)==(source==Source::AdvancedAttackMove));
  assert((policy(source).ranking==Ranking::Custom)==(source==Source::AdvancedAttackMove));
 }
 assert(!policy(Source::Guard).mayPursue);
 assert(!admitted(Source::Guard,true,Threat::Accepted,false,true,true));
 assert(admitted(Source::AreaGuard,true,Threat::Accepted,false,true,true));
 assert(!admitted(Source::AreaGuard,true,Threat::Accepted,true,false,true));
 for(auto source:{Source::NativeAttackMove,Source::AdvancedAttackMove}){
  assert(!admitted(source,true,Threat::Accepted,true,true,false));
  assert(policy(source).mayPursue);
 }
 for(auto source:{Source::ManualObject,Source::ManualGround}){
  assert(admitted(source,true,Threat::Unknown,false,false,false));
  assert(admitted(source,true,Threat::Rejected,false,false,false));
  assert(!admitted(source,false,Threat::Accepted,true,true,true));
  assert(policy(source).ranking==Ranking::ExplicitTarget);
 }
 for(auto source:{Source::Guard,Source::AreaGuard,Source::Attack,Source::NativeAttackMove}){
  for(uint32_t id:{0u,1u,2u,999u}){
   assert(priorityFor(source,id)==PriorityId::Native);
   assert(!canRank(source,false,Threat::Accepted,static_cast<PriorityId>(id)));
  }
 }
 assert(priorityFor(Source::AdvancedAttackMove,0)==PriorityId::Value);
 assert(priorityFor(Source::AdvancedAttackMove,1)==PriorityId::Effectiveness);
 assert(priorityFor(Source::AdvancedAttackMove,999)==PriorityId::Native);
 assert(priorityFor(Source::AdvancedAttackMove,RemoveUnattackedTargetBPenaltyFlag|1u)==PriorityId::Effectiveness);
 assert(priorityFor(Source::Attack,RemoveUnattackedTargetBPenaltyFlag|1u)==PriorityId::Native);
 assert(removeUnattackedTargetBPenalty(RemoveUnattackedTargetBPenaltyFlag));
 assert(!removeUnattackedTargetBPenalty(0));
 // All six options retain independent bits and do not affect ranking IDs.
 for(unsigned bits=0;bits<64;++bits){
  const auto opts=packScanOptions(1,bool(bits&1),bool(bits&2),bool(bits&4),bool(bits&8),bool(bits&16),bool(bits&32));
  assert(targetDisguisedUnitsEnabled(opts)==bool(bits&16));
  assert(deprioritizeMindControlledEnabled(opts)==bool(bits&32));
  assert(removeUnattackedTargetBPenalty(opts)==bool(bits&1));
  assert(disableEarlyStop(opts)==bool(bits&2));
  assert(movingAcquisitionEnabled(opts)==bool(bits&4));
  assert(expandedMovingAcquisitionEnabled(opts)==((bits&12)==12));
  assert(priorityFor(Source::AdvancedAttackMove,opts)==PriorityId::Effectiveness);
  assert(priorityFor(Source::Guard,opts)==PriorityId::Native);
 }
 assert((CommonScanOptions&TargetDisguisedUnitsFlag)!=0);
 assert((CommonScanOptions&DeprioritizeMindControlledFlag)!=0);
 assert(!deprioritizeMindControlledEnabled(packScanOptions(DeprioritizeMindControlledFlag|1u,false,false)));
 assert(!targetDisguisedUnitsEnabled(packScanOptions(TargetDisguisedUnitsFlag|1u,false,false)));
 for(unsigned bits=0;bits<4;++bits){
  const auto opts=packScanOptions(1,true,true,bool(bits&1),bool(bits&2));
  assert(movingAcquisitionEnabled(opts)==bool(bits&1));
  assert(expandedMovingAcquisitionEnabled(opts)==(bits==3));
  assert(priorityFor(Source::OpportunityMove,opts)==PriorityId::Native);
  assert(priorityFor(Source::AdvancedAttackMove,opts)==PriorityId::Effectiveness);
  assert(!policy(Source::OpportunityMove).mayPursue);
  assert(!admitted(Source::OpportunityMove,true,Threat::Accepted,false,true,true));
  assert(admitted(Source::OpportunityMove,true,Threat::Accepted,true,false,false));
 }

 for(unsigned bits=0;bits<4;++bits){
  const auto options=packScanOptions(1,(bits&1)!=0,(bits&2)!=0);
  assert(removeUnattackedTargetBPenalty(options)==bool(bits&1));
  assert(disableEarlyStop(options)==bool(bits&2));
  assert(priorityFor(Source::AdvancedAttackMove,options)==PriorityId::Effectiveness);
  assert(priorityFor(Source::Guard,options)==PriorityId::Native);
  MovingAcquisitionOptions move{bool(bits&1),bool(bits&2)};
  assert(move.effectiveExpansion()==(bits==3));
  assert(move.permits(true,false)==bool(bits&1));
  assert(move.permits(false,false)==(bits==3));
  assert(!move.permits(true,true)&&!move.permits(false,true));
 }

 assert(!canRank(Source::AdvancedAttackMove,false,Threat::Accepted,PriorityId::Native));
 assert(!canRank(Source::AdvancedAttackMove,false,Threat::Unknown,PriorityId::Value));
 assert(!canRank(Source::AdvancedAttackMove,false,Threat::Rejected,PriorityId::Effectiveness));
 const CandidateRank cheap{true,100,0.9,false,20,1},expensive{true,200,0.5,false,30,2};
 assert(preferCustom(PriorityId::Value,expensive,cheap));
 assert(preferCustom(PriorityId::Effectiveness,cheap,expensive));
 assert(!preferCustom(PriorityId::Native,cheap,expensive));
 auto outside=expensive;outside.inRange=false;
 assert(preferCustom(PriorityId::Value,cheap,outside));
 auto same=cheap;same.current=true;
 assert(!preferCustom(PriorityId::Value,same,cheap)); // equal custom score keeps first native scan candidate
 auto demoted=expensive;demoted.deprioritized=true;
 for(auto id:{PriorityId::Value,PriorityId::Effectiveness}){
  assert(!preferCustom(id,outside,demoted));
  assert(preferCustom(id,demoted,outside));
  assert(preferCustom(id,cheap,demoted));
  assert(!preferCustom(id,demoted,cheap));
  auto another=demoted;another.value+=1000;
  assert(!preferCustom(id,another,demoted)&&!preferCustom(id,demoted,another));
  another.inRange=false;
  assert(preferCustom(id,demoted,another));
 }
 std::vector<std::pair<int,int>> cells;
 visitRetailRing(0,0,2,[&](int x,int y){cells.emplace_back(x,y);});
 const std::vector<std::pair<int,int>> expected={{-2,-2},{-2,2},{-1,-2},{-1,2},{0,-2},{0,2},{1,-2},{1,2},{2,-2},{2,2},{-2,-1},{2,-1},{-2,0},{2,0},{-2,1},{2,1}};
 assert(cells==expected);
 cells.clear();visitRetailRing(0,0,0,[&](int x,int y){cells.emplace_back(x,y);});assert(cells.size()==2&&cells[0]==cells[1]);
 assert(retailEarlyStop(3,12,true)&&retailEarlyStop(6,12,true));
 assert(!retailEarlyStop(4,12,true)&&!retailEarlyStop(3,12,false)&&!retailEarlyStop(3,12,true,true));
 assert(retailReplaceWinner(1,-1)&&retailReplaceWinner(101,100));
 assert(!retailReplaceWinner(100,100)&&!retailReplaceWinner(0,-1));
}
