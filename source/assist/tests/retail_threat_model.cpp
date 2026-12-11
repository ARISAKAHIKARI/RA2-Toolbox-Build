#include "../source/retail_threat_model.h"
#include <cassert>
using namespace assist::targetselection;
using namespace assist::targetselection::retail;
int main(){
 Gates g{};
 assert(eligibility(g)==Threat::Unknown);
 g.set(Check::LegalTarget,Gate::Fail);assert(eligibility(g)==Threat::Rejected);
 g.facts.fill(Gate::Pass);
 assert(passiveVerses(true,.02)==Gate::Fail&&passiveVerses(true,.02001)==Gate::Pass);
 assert(passiveVerses(false,1)==Gate::Unknown);
 assert(humanBuildingGate(true,true,false,Gate::Pass,Gate::Fail)==Gate::Fail);
 assert(humanBuildingGate(true,true,false,Gate::Fail,Gate::Pass)==Gate::Fail);
 assert(humanBuildingGate(true,true,false,Gate::Unknown,Gate::Pass)==Gate::Unknown);
 assert(humanBuildingGate(true,false,false,Gate::Fail,Gate::Fail)==Gate::Pass);
 assert(humanBuildingGate(true,true,true,Gate::Fail,Gate::Fail)==Gate::Pass);
 Coefficients c{100,-50,10,20,-10};
 ScoreFacts f;f.complete=f.standardCombatModifiers=true;f.sourceWeapon=f.targetWeapon=true;
 f.sourceVerses=1;f.targetVerses=.5;f.targetSpecialThreat=3;f.healthRatio=.5;
 f.distanceLeptons=10*256;f.weaponRangeLeptons=5*256;
 auto v=evaluate(g,c,f);assert(v.threat==Threat::Accepted&&v.score==100065);
 assert(evaluate(g,c,f,0).score==100090);
 assert(evaluate(g,c,f,100).score==100115);
 assert(evaluate(g,c,f,-500).score==99965);
 assert(evaluate(g,c,f,500).score==100215);
 assert(evaluate(g,c,f,999).score==100215);
 f.targetWeapon=false;assert(evaluate(g,c,f,500).score==100090);f.targetWeapon=true;
 f.targetAttackingSource=true;assert(evaluate(g,c,f).score==100115);
 for(int k:{-500,0,100,500})assert(evaluate(g,c,f,k).score==100115);
 for(int k:{-500,-101,-100,0,1,100,500})for(bool full:{false,true})for(bool continuous:{false,true}){
  const auto d=unpackThreatOptions(packThreatOptions({k,full,continuous}));
  assert(d.unengaged100==k&&d.fullRings==full&&d.continuous==continuous);
  int parsed=0;assert(parseUnengaged100(formatUnengaged100(k).c_str(),parsed)&&parsed==k);
 }
 int parsed=0;assert(!parseUnengaged100(L"5.01",parsed)&&!parseUnengaged100(L"-1.001",parsed));
 f.currentEnemyHouse=true;f.enemyHouseBonus=30;assert(evaluate(g,c,f).score==100145);
 f.reference=Reference::ExplicitCoordinate;assert(evaluate(g,c,f).score==74645);
 f.reference=Reference::Object;f.vhp=Vhp::Normal;f.strength=100;f.estimatedHealth=50;assert(evaluate(g,c,f).score==200290);
 f.estimatedHealth=0;assert(evaluate(g,c,f).score==50072);
 f.vhp=Vhp::Strong;assert(evaluate(g,c,f).threat==Threat::Rejected);
 f.vhp=Vhp::None;f.complete=false;assert(evaluate(g,c,f).threat==Threat::Unknown);
 f.complete=true;f.standardCombatModifiers=false;assert(evaluate(g,c,f).threat==Threat::Unknown);
 f.standardCombatModifiers=true;g.set(Check::FireLegalWithoutRange,Gate::Fail);assert(evaluate(g,c,f).threat==Threat::Rejected);
 g.set(Check::FireLegalWithoutRange,Gate::Unknown);assert(evaluate(g,c,f).threat==Threat::Unknown);
}
