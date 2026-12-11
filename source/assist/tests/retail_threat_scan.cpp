#include "../source/target_selection_engine.h"
#include "../source/retail_threat_facts.h"
#include "../source/combat_retarget_policy.h"
#include <cassert>
#include <cstring>
#include <vector>
using namespace assist::targetselection;
using namespace assist::targetselection::retail;
int main(){
 assert(sourceForIntent(false,false,false)==Source::AdvancedAttackMove);
 assert(sourceForIntent(true,false,false)==Source::Attack);
 assert(sourceForIntent(true,true,false)==Source::Guard);
 assert(sourceForIntent(true,false,true)==Source::AreaGuard);
 assert(priorityFor(sourceForIntent(false,false,false),1)==PriorityId::Effectiveness);
 assert(priorityFor(sourceForIntent(true,false,false),1)==PriorityId::Native);
 assert(priorityFor(sourceForIntent(true,true,false),0)==PriorityId::Native);
 auto none=[](unsigned){return Offer{true,0};};
 auto air=[](unsigned){return Offer{true,1};};
 auto cell=[](int x,int y){return Offer{true,uint32_t(x==12&&y==10?2:x==18&&y==10?3:0)};};
 auto eval=[](uint32_t id){return Evaluation{retail::Threat::Accepted,id==3?500:100};};
 ScanSpec s;s.x=s.y=10;s.bound=12;s.air=true;s.airCount=1;
 auto r=scan(s,air,none,cell,eval);
 assert(r.complete&&r.earlyStop&&r.rings==4&&r.winner==1); // air wins tie
 s.disableEarlyStop=true;r=scan(s,air,none,cell,eval);
 assert(r.complete&&!r.earlyStop&&r.winner==3&&r.rings==12);
 s.airOnly=true;assert(scan(s,air,none,cell,eval).winner==1);
 s.airOnly=false;s.flat=true;s.flatCount=2;
 auto flat=[](unsigned i){return Offer{true,i+2};};
 assert(scan(s,air,flat,cell,eval).winner==3);
 s.flat=false;s.disableEarlyStop=false;
 auto gap=[](int x,int y){return Offer{x!=10||y!=10,0};};
 r=scan(s,air,none,gap,eval);assert(!r.complete&&executableWinner(r)==0);
 auto unknown=[](uint32_t){return Evaluation{};};
 assert(!scan(s,air,none,cell,unknown).complete);
 // A read failure is not a zero ThreatPosed or a safe type.
 constexpr uint32_t base=0x10000;std::vector<uint8_t> bytes(0x674);
 double weights[6]={10,20,30,40,50,60};
 std::memcpy(bytes.data()+0x2c0,weights,sizeof weights);
 int32_t posed=15;std::memcpy(bytes.data()+0x670,&posed,4);bytes[0x231]=1;
 auto read=[&](uint32_t a,void* p,size_t n){
  if(a<base||size_t(a-base)+n>bytes.size())return false;
  std::memcpy(p,bytes.data()+a-base,n);return true;
 };
 auto type=readTypeFacts(read,base);assert(type.coefficientsKnown&&type.coefficients.distance==60);
 assert(type.specialThreat==10&&type.legal&&type.threatPosedKnown&&type.threatPosed==15);
 auto bad=readTypeFacts([](uint32_t,void*,size_t){return false;},base);
 assert(!bad.legalKnown&&!bad.threatPosedKnown&&!bad.coefficientsKnown);
 LiveThreatFacts f;f.type=&type;f.building=true;assert(!liveThreatPosed(f).known);
 f.occupancyKnown=true;f.occupants=2;assert(!liveThreatPosed(f).known);
 f.perOccupantKnown=true;f.perOccupant=4;assert(liveThreatPosed(f).value==8);
 f.occupants=0;f.bunkerKnown=true;f.bunkerPresent=true;assert(!liveThreatPosed(f).known);
 f.bunkerType=&type;assert(liveThreatPosed(f).value==15);
 Gates scoreGates{};for(unsigned i=0;i<unsigned(Check::Count);++i)scoreGates.set(static_cast<Check>(i),Gate::Pass);
 // Native disguise admission remains independent from all score options.
 for(unsigned bits=0;bits<8;++bits){
  const bool disguised=bits&1,detector=bits&2,includeDisguised=bits&4;
  const bool pass=!disguised||detector||includeDisguised;
  auto gates=scoreGates;gates.set(Check::Disguise,disguiseGate(disguised,detector,includeDisguised));
  assert(eligibility(gates)==(pass?retail::Threat::Accepted:retail::Threat::Rejected));
 }
 // Missing disguise facts are irrelevant only when one independent pass is known.
 assert(disguiseGate(Gate::Unknown,Gate::Unknown,true)==Gate::Pass);
 assert(disguiseGate(Gate::Unknown,Gate::Pass,false)==Gate::Pass);
 assert(disguiseGate(Gate::Fail,Gate::Unknown,false)==Gate::Pass);
 assert(disguiseGate(Gate::Pass,Gate::Unknown,false)==Gate::Unknown);
 assert(disguiseGate(Gate::Unknown,Gate::Fail,false)==Gate::Unknown);
 assert(disguiseGate(Gate::Pass,Gate::Fail,false)==Gate::Fail);
 // A source/target role must not fetch the other role's scoring fields.
 auto sourceScore=readTypeFacts(read,base,false,false,false,TypeFactPart::SourceScore);
 assert(sourceScore.coefficientsKnown&&sourceScore.coefficients.distance==60&&!sourceScore.specialKnown&&!sourceScore.legalKnown);
 auto targetScore=readTypeFacts(read,base,false,false,false,TypeFactPart::TargetScore);
 assert(targetScore.specialKnown&&targetScore.specialThreat==10&&targetScore.strengthKnown&&!targetScore.coefficientsKnown&&!targetScore.legalKnown);
 auto targetAdmission=readTypeFacts(read,base,false,true,false,TypeFactPart::TargetAdmission);
 assert(targetAdmission.legalKnown&&targetAdmission.threatPosedKnown&&!targetAdmission.coefficientsKnown&&!targetAdmission.specialKnown);
 // Direct Runtime aborts on unknown, while the sealed/reference path may
 // collect the rest of an already-incomplete ring's missing-page demands.
 ScanSpec incomplete;incomplete.x=incomplete.y=10;incomplete.bound=2;
 unsigned cellReads=0;
 auto missingCell=[&](int,int){++cellReads;return Offer{false,0};};
 incomplete.abortOnIncomplete=true;
 assert(!scan(incomplete,none,none,missingCell,eval).complete&&cellReads==1);
 incomplete.abortOnIncomplete=false;cellReads=0;
 assert(!scan(incomplete,none,none,missingCell,eval).complete&&cellReads==2);
 Coefficients scoreCoefficients{};scoreCoefficients.targetEffectiveness=-200;
 ScoreFacts scoreFacts{};scoreFacts.complete=true;scoreFacts.standardCombatModifiers=true;
 scoreFacts.targetWeapon=true;scoreFacts.targetVerses=1.0;scoreFacts.strength=1000;
 auto normalB=evaluate(scoreGates,scoreCoefficients,scoreFacts);
 assert(normalB.threat==retail::Threat::Accepted&&normalB.score==99800);
 scoreFacts.removeUnattackedTargetBPenalty=true;
 auto removedB=evaluate(scoreGates,scoreCoefficients,scoreFacts);
 assert(removedB.threat==retail::Threat::Accepted&&removedB.score==100000);
 scoreFacts.targetAttackingSource=true;
 auto attackingUs=evaluate(scoreGates,scoreCoefficients,scoreFacts);
 assert(attackingUs.threat==retail::Threat::Accepted&&attackingUs.score==100200);
 // A custom positive coefficient is not a penalty. The option must not
 // erase its positive contribution or modify the attacking-source branch.
 scoreCoefficients.targetEffectiveness=200;
 scoreFacts.targetAttackingSource=false;
 assert(evaluate(scoreGates,scoreCoefficients,scoreFacts).score==100200);
 scoreFacts.targetAttackingSource=true;
 assert(evaluate(scoreGates,scoreCoefficients,scoreFacts).score==99800);
 OwnershipFacts o;o.identityKnown=o.revisionKnown=o.hasTarget=true;
 assert(classifyOwnership(o)==Ownership::Unknown);
 o.nativeAutomaticEvidence=true;assert(classifyOwnership(o)==Ownership::NativeAutomatic);
 assert(canRetarget(classifyOwnership(o),true,1,2,assist::targetselection::Threat::Accepted,true,false));
 assert(!canRetarget(classifyOwnership(o),false,1,2,assist::targetselection::Threat::Accepted,true,false));
 assert(!canRetarget(classifyOwnership(o),true,1,2,assist::targetselection::Threat::Accepted,true,true));
 o.manualActive=true;o.toolAutomaticEvidence=true;
 assert(classifyOwnership(o)==Ownership::Manual);
 assert(!canRetarget(classifyOwnership(o),true,1,2,assist::targetselection::Threat::Accepted,true,false));
 o.manualActive=false;o.otherTask=true;assert(classifyOwnership(o)==Ownership::OtherTask);
 o.otherTask=false;o.revisionKnown=false;assert(classifyOwnership(o)==Ownership::Unknown);
 // Same facts, different priority: ordinary Guard cannot select a custom
 // high-value unit, while AdvancedAttackMove can after the threat gate.
 ScanSpec spec;spec.x=spec.y=10;spec.bound=12;spec.air=true;spec.airCount=1;
 auto evidence=[](uint32_t id){
  CandidateEvidence c;c.complete=c.legal=c.inWeaponRange=c.inNativeArea=c.inRoute=true;
  c.threat={retail::Threat::Accepted,id==3?500:100};
  c.rank={true,id==2?1000.0:100.0,id==3?10.0:1.0,false,100,id};return c;
 };
 auto roster=[](unsigned i){return Offer{true,i+1};};
 auto native=selectAutomatic(Source::Guard,0,spec,3,air,none,cell,roster,evidence);
 assert(native.complete&&native.winner==1&&native.priority==PriorityId::Native);
 auto value=selectAutomatic(Source::AdvancedAttackMove,0,spec,3,air,none,cell,roster,evidence);
 assert(value.complete&&value.winner==2&&value.priority==PriorityId::Value);
 auto efficiency=selectAutomatic(Source::AdvancedAttackMove,1,spec,3,air,none,cell,roster,evidence);
 assert(efficiency.complete&&efficiency.winner==3);
 auto rejected=[&](uint32_t id){auto c=evidence(id);if(id==2)c.threat={retail::Threat::Rejected,0};return c;};
 assert(selectAutomatic(Source::AdvancedAttackMove,0,spec,3,air,none,cell,roster,rejected).winner!=2);
 auto missing=[&](uint32_t id){auto c=evidence(id);if(id==2)c.complete=false;return c;};
 assert(!selectAutomatic(Source::AdvancedAttackMove,0,spec,3,air,none,cell,roster,missing).complete);
 // Production follows the same air/ring traversal and early-stop boundaries
 // with either comparator. Full precision and in-range priority must survive
 // the change from candidate collection to the planner.
 auto ordered=[&](uint32_t id){auto c=evidence(id);c.rank.value=id==2?0.0000001:0.0;return c;};
 auto orderedValue=selectOrderedAutomatic(Source::AdvancedAttackMove,0,spec,air,none,cell,ordered);
 assert(orderedValue.complete&&orderedValue.earlyStop&&orderedValue.winner==2);
 // The production caller derives the scan termination flag from packed common options.
 for(unsigned bits=0;bits<4;++bits){
  const auto opts=packScanOptions(1,(bits&1)!=0,(bits&2)!=0);
  auto configured=spec;configured.disableEarlyStop=disableEarlyStop(opts);
  auto pick=selectOrderedAutomatic(Source::Guard,opts,configured,air,none,cell,evidence);
  assert(pick.complete&&pick.priority==PriorityId::Native);
  assert(pick.earlyStop==!bool(bits&2));
  assert(pick.winner==((bits&2)?3u:1u));
  auto adv=selectOrderedAutomatic(Source::AdvancedAttackMove,opts,configured,air,none,cell,evidence);
  assert(adv.complete&&adv.priority==PriorityId::Effectiveness);
  assert(adv.winner==((bits&2)?3u:1u));
 }

 auto zero=[&](uint32_t id){auto c=evidence(id);c.rank.value=0;return c;};
 assert(selectOrderedAutomatic(Source::AdvancedAttackMove,0,spec,air,none,cell,zero).winner==1);
 auto rangeFirst=[&](uint32_t id){auto c=evidence(id);c.inWeaponRange=id==2;c.rank.value=id==1?1e12:1.;return c;};
 assert(selectOrderedAutomatic(Source::AdvancedAttackMove,0,spec,air,none,cell,rangeFirst).winner==2);
 assert(selectOrderedAutomatic(Source::Attack,0,spec,air,none,cell,rangeFirst).winner==1);
 assert(selectOrderedAutomatic(Source::Attack,1,spec,air,none,cell,ordered).winner==1);
 assert(selectOrderedAutomatic(Source::AdvancedAttackMove,999,spec,air,none,cell,ordered).winner==1);
 auto preciseEfficiency=[&](uint32_t id){auto c=evidence(id);c.rank.effectiveness=id==2?1.00000001:1.0;return c;};
 assert(selectOrderedAutomatic(Source::AdvancedAttackMove,1,spec,air,none,cell,preciseEfficiency).winner==2);
 assert(!selectOrderedAutomatic(Source::AdvancedAttackMove,0,spec,air,none,cell,missing).complete);
 assert(canApplySelection(value,Ownership::NativeAutomatic,1,true,assist::targetselection::Threat::Accepted,false));
 assert(!canApplySelection(value,Ownership::Manual,1,true,assist::targetselection::Threat::Accepted,false));
 assert(!canApplySelection(value,Ownership::NativeAutomatic,1,true,assist::targetselection::Threat::Unknown,false));
}
