#pragma once
#include <cstdint>
namespace assist { namespace airevents {
enum Status : int32_t { Idle=0, Recorded=1, Sending=2, Committed=3,
 WaitingGraph=4, Released=5, Invalid=-4, Cancelled=-7, Full=-8, Partial=-16 };
enum class InputFailure : uint32_t { None, Selection, Actor, ManualToken, Editor, Key, Context, Viewport, Action, AttackTail, Target, ActorUnreadable, ActorType, ActorOwner, ActorDead, ActorOffMap, ActorTransported, ActorIdentity };
inline const wchar_t* inputFailureName(uint32_t value){
 constexpr const wchar_t*names[]={L"unknown",L"selection",L"aircraft-state",L"manual-token",L"editor-capture",L"planning-key",
  L"context",L"viewport",L"native-action",L"attack-tail",L"target",L"aircraft-unreadable",L"aircraft-type",L"aircraft-owner",L"aircraft-dead",L"aircraft-off-map",L"aircraft-transported",L"aircraft-identity"};
 return value<sizeof names/sizeof names[0]?names[value]:L"unknown";
}
struct Report {uint32_t match=0;int32_t status=0;uint32_t points=0,accepted=0,rejected=0;};
constexpr unsigned MaxActors=1024,MaxPoints=64,NativePoints=16;
// Presentation only; no pointer, event authority or second route scheduler.
struct Point {int32_t x=0,y=0,z=0,kind=0;};
struct Preview {uint32_t match=0,tick=0,count=0,active=0;int32_t loopStart=-1,startX=0,startY=0,startZ=0;Point points[NativePoints]{};};
static_assert(sizeof(Preview)==288,"Aircraft preview wire ABI");
}}
