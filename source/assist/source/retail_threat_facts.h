#pragma once
#include "retail_threat_model.h"
namespace assist::targetselection::retail {
// Read-only type facts. Optional class-specific fields are requested only for
// the corresponding RTTI class; a failed read remains unknown, never zero.
struct TypeFacts {
 bool coefficientsKnown=false,specialKnown=false,guardRangeKnown=false,
      threatPosedKnown=false,legalKnown=false,insignificantKnown=false,
      strengthKnown=false,vhpScanKnown=false,landTargetingKnown=false,
      invisibleKnown=false,isTrainKnown=false,detectDisguiseKnown=false,
      vehicleThiefKnown=false,engineerKnown=false;
 Coefficients coefficients{};
 double specialThreat=0;
 int32_t guardRange=0,threatPosed=0,strength=0,vhpScan=0,landTargeting=0;
 bool legal=false,insignificant=false,invisibleInGame=false,isTrain=false,
      detectDisguise=false,vehicleThief=false,engineer=false;
};
// Production only requests the facts applicable to the current admission or
// scoring role. Keep All for the reference fixtures and other type readers.
enum class TypeFactPart:uint8_t { All,SourceAdmission,TargetAdmission,SourceScore,TargetScore };
template<class Read> TypeFacts readTypeFacts(Read&& read,uint32_t type,
 bool infantry=false,bool building=false,bool unit=false,TypeFactPart part=TypeFactPart::All,
 bool readDetector=true){
 TypeFacts out{};
 if(type<0x10000||type>UINT32_MAX-0x1702)return out;
 const bool all=part==TypeFactPart::All;
 const bool sourceAdmission=all||part==TypeFactPart::SourceAdmission;
 const bool targetAdmission=all||part==TypeFactPart::TargetAdmission;
 const bool sourceScore=all||part==TypeFactPart::SourceScore;
 const bool targetScore=all||part==TypeFactPart::TargetScore;
 // VERA20k threat_coefficients.rs: Type+2C8..2E8. SpecialThreatValue
 // immediately precedes those five doubles in YRpp TechnoTypeClass.
 if(all){
  double weights[6]{};
  if(read(type+0x2C0,weights,sizeof weights)){
   out.specialKnown=true;out.specialThreat=weights[0];out.coefficientsKnown=true;
   out.coefficients={weights[1],weights[2],weights[3],weights[4],weights[5]};
  }
 }else if(sourceScore){
  double weights[5]{};
  if(read(type+0x2C8,weights,sizeof weights)){
   out.coefficientsKnown=true;
   out.coefficients={weights[0],weights[1],weights[2],weights[3],weights[4]};
  }
 }else if(targetScore)out.specialKnown=read(type+0x2C0,&out.specialThreat,8);
 if(sourceScore){
  out.guardRangeKnown=read(type+0x5B8,&out.guardRange,4);
  out.vhpScanKnown=read(type+0x394,&out.vhpScan,4);
 }
 if(targetScore)out.strengthKnown=read(type+0x68,&out.strength,4);
 if(sourceAdmission)out.landTargetingKnown=read(type+0x604,&out.landTargeting,4);
 if(targetAdmission){
  if(all||building)out.threatPosedKnown=read(type+0x670,&out.threatPosed,4);
  uint8_t flags[2]{};
  if(read(type+0x231,flags,sizeof flags)){
   out.legalKnown=flags[0]<=1;out.legal=flags[0]!=0;
   out.insignificantKnown=flags[1]<=1;out.insignificant=flags[1]!=0;
  }
 }
 uint8_t value=0;
 if(sourceAdmission&&readDetector&&read(type+0xD31,&value,1)){out.detectDisguiseKnown=value<=1;out.detectDisguise=value!=0;}
 if(sourceAdmission&&infantry){
  value=0;if(read(type+0xEC6,&value,1)){out.vehicleThiefKnown=value<=1;out.vehicleThief=value!=0;}
  value=0;if(read(type+0xEC3,&value,1)){out.engineerKnown=value<=1;out.engineer=value!=0;}
 }
 if(targetAdmission&&building){
  value=0;if(read(type+0x1701,&value,1)){out.invisibleKnown=value<=1;out.invisibleInGame=value!=0;}
 }
 if(targetAdmission&&unit){
  value=0;if(read(type+0xC94,&value,1)){out.isTrainKnown=value<=1;out.isTrain=value!=0;}
 }
 return out;
}
struct LiveThreatFacts {
 // Building occupancy and bunker relationship must be established before
 // falling back to the type value. No direct ThreatPosed>0 universal gate.
 bool building=false,occupancyKnown=false,bunkerKnown=false,bunkerPresent=false;
 int32_t occupants=0;bool perOccupantKnown=false;int32_t perOccupant=0;
 const TypeFacts* type=nullptr;const TypeFacts* bunkerType=nullptr;
};
struct ThreatValue {bool known=false;int32_t value=0;};
inline ThreatValue liveThreatPosed(const LiveThreatFacts& f){
 if(!f.type)return {};
 if(f.building){
  if(!f.occupancyKnown||f.occupants<0)return {};
  if(f.occupants>0){
   if(!f.perOccupantKnown)return {};
   const int64_t n=int64_t(f.occupants)*f.perOccupant;
   if(n<INT32_MIN||n>INT32_MAX)return {};
   return {true,int32_t(n)};
  }
  if(!f.bunkerKnown)return {};
  if(f.bunkerPresent){
   if(!f.bunkerType||!f.bunkerType->threatPosedKnown)return {};
   return {true,f.bunkerType->threatPosed};
  }
 }
 return {f.type->threatPosedKnown,f.type->threatPosed};
}
inline void applyTypeFacts(Gates& gates,const TypeFacts& type){
 gates.set(Check::LegalTarget,booleanGate(type.legalKnown,type.legal));
 // Insignificant requires owner, building and mind-control context;
 // knowing the type flag alone cannot settle a positive flag.
 if(type.insignificantKnown&&!type.insignificant)
  gates.set(Check::Insignificant,Gate::Pass);
}
}
