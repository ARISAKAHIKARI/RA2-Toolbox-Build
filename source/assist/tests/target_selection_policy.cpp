#include "../source/target_selection_policy.h"
#include <cassert>
#include <initializer_list>
using namespace assist::targetselection;
int main(){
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
}
