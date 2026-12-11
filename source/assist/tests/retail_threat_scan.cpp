#include "../source/retail_threat_scan.h"
#include "../source/retail_threat_facts.h"
#include "../source/combat_retarget_policy.h"
#include <cassert>
#include <cstring>
#include <vector>
using namespace assist::targetselection;
using namespace assist::targetselection::retail;
int main(){
 auto none=[](unsigned){return Offer{true,0};};
 auto air=[](unsigned){return Offer{true,1};};
 auto cell=[](int x,int y){return Offer{true,uint32_t(x==12&&y==10?2:x==18&&y==10?3:0)};};
 auto eval=[](uint32_t id){return Evaluation{Threat::Accepted,id==3?500:100};};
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
 OwnershipFacts o;o.identityKnown=o.revisionKnown=o.hasTarget=true;
 assert(classifyOwnership(o)==Ownership::Unknown);
 o.nativeAutomaticEvidence=true;assert(classifyOwnership(o)==Ownership::NativeAutomatic);
 assert(canRetarget(classifyOwnership(o),true,1,2,Threat::Accepted,true,false));
 assert(!canRetarget(classifyOwnership(o),false,1,2,Threat::Accepted,true,false));
 assert(!canRetarget(classifyOwnership(o),true,1,2,Threat::Accepted,true,true));
 o.manualActive=true;o.toolAutomaticEvidence=true;
 assert(classifyOwnership(o)==Ownership::Manual);
 assert(!canRetarget(classifyOwnership(o),true,1,2,Threat::Accepted,true,false));
 o.manualActive=false;o.otherTask=true;assert(classifyOwnership(o)==Ownership::OtherTask);
 o.otherTask=false;o.revisionKnown=false;assert(classifyOwnership(o)==Ownership::Unknown);
}
