#pragma once
#include "retail_threat_model.h"
namespace assist::targetselection::retail {
template<class Visit> constexpr void visitRetailRing(int cx,int cy,int ring,Visit visit){
 if(ring<0)return;
 for(int d=-ring;d<=ring;++d){visit(cx+d,cy-ring);visit(cx+d,cy+ring);}
 for(int e=1-ring;e<ring;++e){visit(cx-ring,cy+e);visit(cx+ring,cy+e);}
}
constexpr bool retailEarlyStop(int ring,int scanBound,bool hasWinner,bool disabledByRules=false){
 return !disabledByRules&&hasWinner&&scanBound>0&&(ring==scanBound/4||ring==scanBound/2);
}
constexpr bool retailReplaceWinner(int candidate,int incumbent){return candidate>0&&candidate>incumbent;}
// Capture adapter supplies native-order air/flat rosters and the single
// offered occupant of each cell, not an unordered actor list.
struct Offer {bool known=false;uint32_t id=0;};
struct ScanResult {
 bool complete=true;uint32_t winner=0;int32_t score=0;
 int rings=0;bool earlyStop=false;unsigned evaluated=0;
};
struct ScanSpec {
 int x=0,y=0,bound=0;bool flat=false,air=false,airOnly=false,disableEarlyStop=false;
 unsigned airCount=0,flatCount=0;
 // A direct scan has no reason to read further candidates after its result
 // becomes unusable. Sealed graph callers may still gather page demands in
 // the remainder of the current ring/roster.
 bool abortOnIncomplete=false;
};
// All callbacks read the same immutable generation. Missing earlier
// candidates can change a tie or an early-stop decision: no command may use
// a provisional result. Empty is distinct from unknown.
template<class Air,class Flat,class Cell,class Consider,class HasWinner>
ScanResult scanOrdered(const ScanSpec& spec,Air air,Flat flat,Cell cell,Consider consider,HasWinner hasWinner){
 ScanResult result;
 if(spec.bound<0||spec.bound>512||spec.x<0||spec.x>512||spec.y<0||spec.y>512||
    spec.airCount>16384||spec.flatCount>16384){result.complete=false;return result;}
 auto offer=[&](Offer o){
  if(!o.known){result.complete=false;return;}
  if(!o.id)return;
  ++result.evaluated;
  if(!consider(o.id))result.complete=false;
 };
 const auto keepReading=[&](){return result.complete||!spec.abortOnIncomplete;};
 if(spec.air)for(unsigned i=0;i<spec.airCount&&keepReading();++i)offer(air(i));
 if(!result.complete)return result;
 if(spec.airOnly)return result;
 if(spec.flat){for(unsigned i=0;i<spec.flatCount&&keepReading();++i)offer(flat(i));return result;}
 for(int r=0;r<spec.bound;++r){
  visitRetailRing(spec.x,spec.y,r,[&](int x,int y){if(keepReading())offer(cell(x,y));});
  result.rings=r+1;
  if(!result.complete)return result;
  if(retailEarlyStop(r,spec.bound,hasWinner(),spec.disableEarlyStop)){
   result.earlyStop=true;break;
  }
 }
 return result;
}
template<class Air,class Flat,class Cell,class Evaluate>
ScanResult scan(const ScanSpec& spec,Air air,Flat flat,Cell cell,Evaluate evaluate){
 uint32_t winner=0;int32_t score=0;
 auto result=scanOrdered(spec,air,flat,cell,[&](uint32_t id){
  const Evaluation e=evaluate(id);
  if(e.threat==Threat::Unknown)return false;
  if(e.threat==Threat::Accepted&&retailReplaceWinner(e.score,score)){winner=id;score=e.score;}
  return true;
 },[&]{return winner!=0;});
 result.winner=winner;result.score=score;return result;
}
constexpr uint32_t executableWinner(const ScanResult& r){return r.complete?r.winner:0;}
}
