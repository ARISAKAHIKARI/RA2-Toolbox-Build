#pragma once
#include "target_selection_policy.h"
namespace assist::targetselection {
enum class Ownership:uint8_t { Unknown,Idle,NativeAutomatic,ToolAutomatic,Manual,OtherTask };
struct OwnershipFacts {
 bool identityKnown=false,revisionKnown=false,manualActive=false,otherTask=false;
 bool hasTarget=false,nativeAutomaticEvidence=false,toolAutomaticEvidence=false;
};
constexpr Ownership classifyOwnership(const OwnershipFacts& f){
 if(!f.identityKnown||!f.revisionKnown)return Ownership::Unknown;
 if(f.manualActive)return Ownership::Manual;
 if(f.otherTask)return Ownership::OtherTask;
 if(!f.hasTarget)return Ownership::Idle;
 if(f.toolAutomaticEvidence)return Ownership::ToolAutomatic;
 if(f.nativeAutomaticEvidence)return Ownership::NativeAutomatic;
 return Ownership::Unknown;
}
// Do not switch on an incomplete scan or simply because the current
// target differs. The winning strategy must have completed its evaluation.
constexpr bool canRetarget(Ownership owner,bool scanComplete,uint32_t current,uint32_t winner,
 Threat threat,bool legal,bool commitmentActive){
 return scanComplete&&winner&&winner!=current&&threat==Threat::Accepted&&legal&&!commitmentActive&&
  (owner==Ownership::Idle||owner==Ownership::NativeAutomatic||owner==Ownership::ToolAutomatic);
}
}
