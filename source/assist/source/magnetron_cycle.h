#pragma once
#include <algorithm>
#include <cstdint>
namespace assist { namespace magnetcycle {
enum class Attachment {Free, Own, Unavailable};
// Keep failed observations distinct from a confirmed non-positive height.
// Encoded in the existing signed liftHeight field: no wire-layout change.
constexpr int LiftReadUnknown=-1,LiftDependencyUnknown=-2,LiftIdentityUnknown=-3;
inline bool mayRotate(uint32_t ownLift,int height){return !ownLift||height>0;}
enum class LiftWait { Waiting, Confirmed, Expired };
// Expiration retires only the pending-shot bookkeeping, NEVER the height gate.
inline LiftWait liftWait(int height,int frame,int sent,int timeout){
 if(height>0)return LiftWait::Confirmed;
 return frame>=sent&&frame-sent>=timeout?LiftWait::Expired:LiftWait::Waiting;
}
// ownLift is a reciprocal native locomotor link, not the attack target.
inline Attachment attachment(uint32_t target,uint32_t ownLift,bool manipulated){
 if(target&&ownLift==target)return Attachment::Own;
 return manipulated?Attachment::Unavailable:Attachment::Free;
}
// Local planning policy only.  Never modifies a weapon, timer or game mission.
inline bool shotObserved(int frame, int sentFrame, int readyRemaining,
                         int rearmStart, int shotStart, bool liftedOrManipulated) {
 if(frame<=sentFrame)return false;
 // A nonzero cooldown may have preceded the order. It is NOT evidence that
 // this order fired. Require a fresh rearm timestamp or a lift/manipulation.
 (void)readyRemaining;
 return (rearmStart!=shotStart && rearmStart>=sentFrame && rearmStart<=frame) || liftedOrManipulated;
}
inline int avoidUntil(int frame,int rearmDuration){
 // At least one full cycle, bounded so an idle target can eventually be retried.
 return frame+std::clamp(rearmDuration,30,120);
}
// Fall back if a native command was consumed without visible fire.  This is
// a retry bound, not an invented shot: it must not mark a target as fired.
inline bool shotStalled(int frame,int sentFrame,int timeout=45){return frame>=sentFrame&&frame-sentFrame>=timeout;}
} }
