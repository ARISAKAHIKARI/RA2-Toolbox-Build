#pragma once
#include <stdint.h>
namespace unitmodes {
inline bool passiveMagnetronMission(int mission){
 // Automatic acquisition is authorized only by the two native defensive
 // stances. Sleep/None/Sticky/Stop are not implicit search permissions.
 return mission==5||mission==11;
}
inline bool idleMagnetronMissions(int mission,int queued){
 // A native Guard/Area Guard may queue Attack for its own selected target.
 // Manual clicks are excluded by the independent pause/token gate.
 return passiveMagnetronMission(mission)&&(queued==-1||queued==mission||queued==1);
}
// Guard/Area Guard may queue or enter Attack before the next toolbox tick.
// Explicit persistent stance and absence of a manual pause establish that
// this is an automatic acquisition, not a reason to abandon the task.
inline bool magneticStanceAcquisition(int mission,int queued,bool explicitStance,bool paused){
 if(paused)return false;
 if(mission==5||mission==11)return idleMagnetronMissions(mission,queued);
 if((mission==1||mission==2)&&(queued==5||queued==11))return true;
 return explicitStance&&mission==1&&(queued==-1||queued==1);
}

// YRpp Mission enumeration; Vera20k mega_mission.rs confirms that retained
// AttackMove=29 normally executes as current Move or Attack, not current 29.
// Only a verified committed loop is patrol evidence. A token pointer alone
// may survive the previous plan. Manual input owns the transition even while
// the original Guard/Patrol mission is still visible.
inline bool nativeAutomaticSource(int mission,int queued,int retained,bool activeLoop,bool tracked,bool manual=false){
 if(tracked)return true; // explicit toolbox targeting task, with current manual revision
 if(manual||queued==1||queued==29)return false;
 if(mission==25||queued==25)return true;
 if(activeLoop&&(mission==2||mission==1||mission==29))return true;
 if(retained==29||mission==29||mission==1)return false;
 return (mission==5||mission==11)&&(queued==-1||queued==mission);
}
inline bool manualAcquisitionStillActive(int mission,int queued,int retained,bool attached,bool target){
 // A target pointer can remain after Guard resumes. Only a mission or
 // an attachment keeps the manual episode after the input grace period.
 return mission==1||queued==1||mission==29||queued==29||retained==29||attached||
        (target&&(mission==2||queued==2));
}
// The verified native empty-graph representation is zero nodes and three
// unset indices. Nonempty or inconsistent graphs retain native ownership.
inline bool planningPathBlocks(int nodes,int pending,int length,int start){
 return nodes!=0||pending!=-1||length!=-1||start!=-1;
}
inline bool committedPatrol(int nodes,int pending,int length,int start){
 return nodes>0&&nodes<=1024&&pending==-1&&start>=0&&start<nodes&&length>0&&length==nodes-start;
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
