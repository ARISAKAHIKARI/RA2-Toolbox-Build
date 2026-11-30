#pragma once
#include <stdint.h>
namespace unitmodes {
// YRpp Mission enumeration; Vera20k mega_mission.rs confirms that retained
// AttackMove=29 normally executes as current Move or Attack, not current 29.
inline bool nativeAutomaticSource(int mission,int queued,int retained,bool planned,bool tracked){
 if(tracked||planned)return true;
 if(retained==29||mission==29||queued==29)return false;
 return mission==5||mission==11||mission==25||queued==25;
}
enum class ResumeAction : uint8_t { Wait, Finish, Restore };
inline ResumeAction decideNativeResume(bool released,bool goalValid,bool originalRetained,bool otherRetained,
 bool nativeResumed,bool planned,bool idle,bool reached){
 if(!released)return ResumeAction::Wait;
 if(!goalValid||otherRetained||nativeResumed||planned||reached)return ResumeAction::Finish;
 if(originalRetained||!idle)return ResumeAction::Wait;
 return ResumeAction::Restore;
}
}
