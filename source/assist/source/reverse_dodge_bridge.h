#include "reverse_dodge.h"
#include "reverse_target_index.h"
// Read-only projectile/terrain observation; movement goes through nativeMission.
// Never call Scatter, SetDestination, or alter a projectile on this peer.
struct ReverseShot {uint32_t id=0,pointer=0;int frame=0;bool handled=false;uint32_t tick=0;};
static ReverseShot reverseShots[16384];static uint32_t reverseMatch=0;static bool reverseWasEnabled=false;
static ReverseShot* reverseShotSlot(uint32_t p,uint32_t id,uint32_t now){
 if(!id)return nullptr;
 unsigned slot=(id*2654435761u) & 16383u;
 for(unsigned n=0;n<16384;++n){auto&s=reverseShots[(slot+n)&16383u];
  if((s.id==id&&s.pointer==p)||!s.id||reversedodge::shotExpired(now,s.tick))return &s;
 }return nullptr;
}
static ReverseShot* reverseShot(uint32_t p,int frame,uint32_t now){
 const uint32_t id=get<uint32_t>(p+0x10);auto*s=reverseShotSlot(p,id,now);
 if(s&&(s->id!=id||s->pointer!=p))*s={id,p,frame,false,now};return s;
}
static bool reverseShotHandled(const DodgeThreatRef&ref,uint32_t now){
 // Read-only rejection from the sealed projectile identity. Never create a
 // record or start its retry deadline before candidate collection completes.
 const auto*s=reverseShotSlot(ref.pointer,ref.id,now);
 return s&&s->id==ref.id&&s->pointer==ref.pointer&&s->handled;
}
static bool reverseVector(uint32_t q,reversedodge::Point&delta){
 // BulletClass Velocity E8/F0; SourceCoords 134/138, TargetCoords 140/144.
 if(reversedodge::vector(get<double>(q+0xE8),get<double>(q+0xF0),delta))return true;
 return reversedodge::vector(double(get<int>(q+0x140))-get<int>(q+0x134),
                             double(get<int>(q+0x144))-get<int>(q+0x138),delta);
}
static bool reverseDodgeActor(uint32_t p,uint32_t q,uint32_t house,int frame,DWORD now,reversedodge::Point delta){
 if(!dodgeSource(p,house))return true;
 dodgecompute::Source s{};dodgeObserve(p,house,s);int j=dodgeIndex(s.id);uint32_t shot=get<uint32_t>(q+0x10);
 if(j>=0&&dodgeSeen(dodgeJobs[j],shot))return true;
 // Nearby shots, including later frames, belong to the accepted dodge. Consume
 // them now, not as deferred turns. Suppression does not extend the window.
 if(j>=0&&dodgeJobs[j].reverseAt&&reversedodge::withinMergeWindow(now,dodgeJobs[j].reverseAt)){dodgeRemember(dodgeJobs[j],s,now);return true;}
 if(!outgoingRoom())return false;
 uint32_t cell=reversedodge::destination(get<int>(p+0x9C),get<int>(p+0xA0),delta,[&](int x,int y,int direction){
  uint32_t c=readMapCell(x,y);if(!c)return false;
  vanilla::Cell xy{short(x),short(y)};
  if(!call<bool>(0x578460,0x87F7E8,&xy,1))return false;
  return call<int>(get<uint32_t>(get<uint32_t>(p)+0x1AC),p,c,direction,call<int>(0x5F5F00,p),0,1)==0;
 });
 if(!cell)return true; // No nearby passable cell in the requested direction.
 j=createDodge(s,now);if(j<0)return false;
 uint32_t ticket=0;
 if(!nativeMission(house,s.id,2,0,cell,11,0,0,taskarbiter::Owner::Dodge,&ticket))return false;
 auto&job=dodgeJobs[j];if(job.active)finishDodge(job,true);
 gateway::Receipt receipt{};
 for(int k=0;k<missionObserver.count;++k)if(missionObserver.tickets[k].receipt.serial==ticket){receipt=missionObserver.tickets[k].receipt;break;}
 missionObserver.dismissTicket(match,ticket); // Dodge observer owns this receipt now.
 job.active=true;job.observed=false;job.sentFrame=job.quietFrame=frame;job.sentAt=now;
 job.reverseAt=now;
 job.x=get<int>(p+0x9C);job.y=get<int>(p+0xA0);job.marker=get<bool>(p+0x6B2);job.receipt=receipt;
 dodgeRemember(job,s,now);++sh->dodgeIssued;cancelBurst(s.id);return true;
}
struct ReverseTarget {uint32_t pointer,id,token;};
static ReverseTarget reverseTargets[16384];static int reverseTargetCount;
static uint16_t reverseDodgeRetries[sizeof(dodgeThreatRefs)/sizeof(dodgeThreatRefs[0])];
static int reverseDodgeRetryCount;
static reversedodge::TargetIndex reverseTargetIndex;
struct ReverseTargetStamp {uint32_t epoch=0,serial=0,house=0,config=0,requested=0;bool ready=false,attempted=false;
 bool same(uint32_t h,uint32_t source)const{return attempted&&epoch==match&&serial==source&&house==h&&config==uint32_t(featureConfigRevision)&&requested==uint32_t(sh->featureConfigSeq);}
};
static ReverseTargetStamp reverseTargetStamp;
static bool captureReverseTargetIndex(uint32_t house){
 const auto&key=sampleWorldSource?sampleWorldSource->key:worldFrame.key;
 if(reverseTargetStamp.same(house,key.serial))return reverseTargetStamp.ready;
 reverseTargetStamp={match,key.serial,house,uint32_t(featureConfigRevision),uint32_t(sh->featureConfigSeq),false,true};reverseTargetIndex.clear();
 if(reverseTargetStamp.requested&1u)return false;
 Vec all{};if(!sampleRoster(0xA8EC78,all))return false;
 const auto directory=nativeRosterView(all,NativeRosterGroup::Ground);
 for(int n=0;n<rosterCount(directory,all);++n){
  const uint32_t p=rosterPointer(directory,all,n);
  if(!dodgeSource(p,house,&directory,n))continue;
  const auto* actor=nativeRosterBasic(directory,n,BasicPosition);
  const int x=actor?actor->x:get<int>(p+0x9C),y=actor?actor->y:get<int>(p+0xA0);
  const uint32_t cell=readMapCell(x/256,y/256);
  if(!reverseTargetIndex.add(cell,p,get<uint32_t>(p+0x10)))return false;
 }
 reverseTargetStamp.ready=(runtimeDirectActions||sampleReadComplete)&&reverseTargetStamp.config==uint32_t(featureConfigRevision)&&reverseTargetStamp.requested==uint32_t(sh->featureConfigSeq);return reverseTargetStamp.ready;
}
static bool collectReverseTargets(const DodgeThreatRef&ref,uint32_t house,reversedodge::Point&delta,bool candidateOnly=false){
 const auto collect=[&]()->bool{
 reverseTargetCount=0;
 if(!dodgeThreatCurrent(ref)||!reverseVector(ref.pointer,delta))return true;
 if(worldObjects.contains(ref.target)){
  const uint32_t id=get<uint32_t>(ref.target+0x10);
  reverseTargets[reverseTargetCount++]={ref.target,id,manualVersions.get(id)};
 }
 else {if(!captureReverseTargetIndex(house))return false;
  reverseTargetIndex.visit(ref.target,[&](uint32_t p,uint32_t id){if(dodgeSource(p,house))reverseTargets[reverseTargetCount++]={p,id,manualVersions.get(id)};});
 }
 return true;
 };
 if(runtimeDirectActions&&!candidateOnly)return collect();
 SampleReadScope frameRead(candidateOnly);return frameRead&&collect()&&frameRead.complete();
}
static bool collectReverseDodgeInput(uint32_t house,int frame,DWORD now,bool candidateOnly=false){
 auto&i=dodgeCapture;
 const auto collect=[&]()->bool{
 memset(&i,0,sizeof i);i.match=match;
 i.tick=sampleWorldSource?sampleWorldSource->key.tick:now;
 i.frame=sampleWorldSource?sampleWorldSource->key.frame:frame;
 for(int n=0;n<dodgeCount&&i.count<dodgecompute::MaxSources;++n)if(dodgeJobs[n].active&&(!runtimeDirectActions||worldObjects.byId(dodgeJobs[n].id)==dodgeJobs[n].pointer)&&get<uint32_t>(dodgeJobs[n].pointer+0x10)==dodgeJobs[n].id)dodgeObserve(dodgeJobs[n].pointer,house,i.sources[i.count++]);
 for(int n=0;n<dodgeThreatCount&&i.count<dodgecompute::MaxSources;++n){const auto&ref=dodgeThreatRefs[n];if(ref.projectile||!dodgeSource(ref.target,house))continue;
  bool found=false;for(int k=0;k<i.count;++k)if(i.sources[k].pointer==ref.target)found=true;
  if(!found)dodgeObserve(ref.target,house,i.sources[i.count++]);
 }
 // Never turn a projectile-only failed reverse move into random Scatter.
 for(int n=0;n<i.count;++n)if(!i.sources[n].active){bool crush=false;for(int k=0;k<dodgeThreatCount;++k)if(!dodgeThreatRefs[k].projectile&&dodgeThreatRefs[k].target==i.sources[n].pointer&&dodgeThreatCurrent(dodgeThreatRefs[k])&&dodgeThreat(i.sources[n].pointer,dodgeThreatRefs[k].pointer,house))crush=true;if(!crush)i.sources[n].freshThreat=0;}
 return true;
 };
 if(runtimeDirectActions&&!candidateOnly){if(!collect())return false;}
 else {SampleReadScope frameRead(candidateOnly);if(!frameRead||!collect()||!frameRead.complete())return false;}
 dodgeInput=i;return true;
}
static bool reverseDodgeTick(uint32_t house,int frame,DWORD now,bool candidateOnly=false,bool retriesOnly=false){
 if(retriesOnly&&!outgoingRoom())return false;
 if(reverseMatch!=match||!reverseWasEnabled){memset(reverseShots,0,sizeof reverseShots);reverseMatch=match;}
 reverseWasEnabled=true;
 // Retry only pending candidates from this observation. Current actor,
 // projectile and map-cell checks below still precede every native send.
 if((!retriesOnly&&reverseTargetStamp.ready)||(runtimeDirectActions&&!reverseTargetStamp.ready))
  reverseTargetStamp.attempted=false;
 const bool native=runtimeDirectActions&&!candidateOnly;
 const int count=retriesOnly?reverseDodgeRetryCount:dodgeThreatCount;
 int retryCount=0;
 for(int n=0;n<count;++n){
  const int ordinal=retriesOnly?reverseDodgeRetries[n]:n;
  const auto&ref=dodgeThreatRefs[ordinal];if(!ref.projectile||reverseShotHandled(ref,now))continue;
  const auto retry=[&]{if(native)reverseDodgeRetries[retryCount++]=uint16_t(ordinal);};
  reversedodge::Point delta{};
  if(!collectReverseTargets(ref,house,delta,candidateOnly)){retry();continue;}
  // The sample chose candidates; native path legality and submission retain
  // live identity/target checks after the scope. No roster is reacquired here.
  if(!dodgeThreatCurrent(ref))continue;
  auto*shot=reverseShot(ref.pointer,frame,now);if(!shot||shot->handled)continue;
  if(reversedodge::processingExpired(now,shot->tick)){shot->handled=true;continue;}
  if(!reverseVector(ref.pointer,delta)){shot->handled=true;continue;}
  bool done=true;const uint32_t target=get<uint32_t>(ref.pointer+0x10C);
  if(target!=ref.target)continue;
  // Keep the original pending-shot deadline, but do not run native terrain
  // queries when the common sender has no room to accept a movement event.
  if(reverseTargetCount&&!outgoingRoom()){retry();continue;}
  for(int k=0;k<reverseTargetCount;++k){const auto&candidate=reverseTargets[k];
   if(worldByID(candidate.id)!=candidate.pointer||manualVersions.get(candidate.id)!=candidate.token)continue;
   if(!worldObjects.contains(target)&&target!=readMapCell(get<int>(candidate.pointer+0x9C)/256,get<int>(candidate.pointer+0xA0)/256))continue;
   done=reverseDodgeActor(candidate.pointer,ref.pointer,house,frame,now,delta)&&done;
  }
  shot->handled=done;
  if(!done)retry();
 }
 reverseDodgeRetryCount=retryCount;
 if(!retriesOnly){
  if(!collectReverseDodgeInput(house,frame,now,candidateOnly))return false;
  dispatchDodgeCalculation(house,frame,now,-1,-1,0,candidateOnly);
 }
 sh->dodgeActive=0;for(int n=0;n<dodgeCount;++n)if(dodgeJobs[n].active)++sh->dodgeActive;
 return true;
}
