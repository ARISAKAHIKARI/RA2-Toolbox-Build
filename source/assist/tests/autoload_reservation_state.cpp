// Execute the production four-state boarding observer with controlled live reads.
// No native game process, packet queue, or Windows hook is involved.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <set>
#include "../source/autoload.h"
#include "../source/unit_task_arbiter.h"
using namespace assist;
constexpr uint32_t Passenger=0x20010000, Carrier=0x20020000, Other=0x20030000, House=0x20040000;
static std::unordered_map<uint32_t,uint8_t> bytes;
static std::set<uint32_t> present;
static uint32_t bad=0;
static int allowedPassenger=1,allowedTransport=1;
static int reads=0,checks=0;
template<class T>static void put(uint32_t at,T value){
 const auto*raw=reinterpret_cast<const uint8_t*>(&value);
 for(size_t n=0;n<sizeof value;++n)bytes[at+uint32_t(n)]=raw[n];
}
static bool readBytes(uint32_t at,void*out,size_t n){
 ++reads;
 if(bad&&uint64_t(at)<=bad&&uint64_t(at)+n>bad){memset(out,0xCC,n);return false;}
 auto*dest=static_cast<uint8_t*>(out);
 for(size_t i=0;i<n;++i){auto it=bytes.find(at+uint32_t(i));if(it==bytes.end())return false;dest[i]=it->second;}
 return true;
}
static int allowed(uint32_t p,int kind,bool transport){
 assert((p==Carrier&&transport&&kind==2)||(p==Passenger&&!transport&&(kind==1||kind==2)));
 return transport?allowedTransport:allowedPassenger;
}
static void test(bool ok,const char*description){++checks;if(!ok){std::fprintf(stderr,"FAILED %s\n",description);std::abort();}}
static loading::Reservation make(int kind=1){
 bytes.clear();present={Passenger,Carrier};bad=0;allowedPassenger=allowedTransport=1;reads=0;
 // Native allocations are contiguous; unassigned fields are zero-filled.
 for(uint32_t i=0;i<0x5A8;++i)bytes[Passenger+i]=0;
 for(uint32_t i=0;i<0x220;++i)bytes[Carrier+i]=0;
 put<uint32_t>(Passenger,kind==1?0x7EB058u:0x7F5C70u);
 put<uint32_t>(Carrier,0x7F5C70u);
 put<uint32_t>(Passenger+0x10,11);put<uint32_t>(Carrier+0x10,22);
 put<uint32_t>(Passenger+0x21C,House);put<uint32_t>(Carrier+0x21C,House);
 put<int>(Passenger+0x6C,100);put<int>(Carrier+0x6C,200);
 for(auto p:{Passenger,Carrier}){
  put<uint8_t>(p+0x90,1);put<uint8_t>(p+0x74,1);
  put<uint8_t>(p+0x81,0);put<uint8_t>(p+0x1C8,0);
 }
 put<uint32_t>(Passenger+0x11C,0);put<int>(Passenger+0xAC,2);put<int>(Passenger+0xB4,-1);
 put<uint32_t>(Passenger+0x2B4,0);put<uint32_t>(Passenger+0x5A4,Other);
 put<int>(Passenger+0x9C,1234);put<int>(Passenger+0xA0,5678);
 put<uint32_t>(Passenger+0x500,0);
 loading::Reservation r{Passenger,11,Carrier,22,1,100};r.kind=kind;return r;
}
static loading::ReservationView sample(const loading::Reservation&r,int frame=101){
 return loading::inspectReservation(r,House,frame,readBytes,
  [](uint32_t p){return present.count(p)!=0;},allowed);
}
int main(){
 {loading::Vehicle vehicles[2]{};vehicles[0].object=Carrier;vehicles[0].id=22;vehicles[1].object=Other;vehicles[1].id=33;
  loading::Reservation jobs[5]{};for(auto&job:jobs){job.vehicle=Carrier;job.vehicleID=22;job.pickup=true;}
  jobs[0].meeting=1001;jobs[1].vehicle=Other;jobs[1].vehicleID=33;jobs[2].pickup=false;jobs[3].approachAddress=Other;jobs[4].vehicleID=99;
  const loading::PickupGroups groups(vehicles,2,jobs,5,1);
  test(groups.first[0]==3&&groups.next[3]==-1&&groups.first[1]==1&&groups.next[1]==-1,"rally groups exclude prior, non-pickup and stale carrier identity");
  loading::PickupOccupancy occupied(jobs,5,true);test(occupied.occupied(1001,0)&&occupied.occupied(2002,Other)&&!occupied.occupied(2002,Carrier),"separate meeting and approach reservations");
  occupied.meetings.insert(2002);test(occupied.occupied(2002,Carrier),"later carrier observes earlier reserved meeting");
 }
 test(loading::enterDestination(7,-1,Other,Carrier,0)==Carrier,"active Enter ignores drained queued Move target");
 test(loading::enterDestination(2,7,Carrier,Other,0)==Carrier,"queued Enter prefers queued carrier");
 test(loading::enterDestination(7,-1,Other,0,Carrier)==Carrier,"active Enter can use live target");
 test(loading::enterDestination(2,-1,Carrier,Carrier,0)==0,"Move alone cannot reserve an Enter seat");
 auto r=make();auto v=sample(r);
 test(v.state==loading::ReservationState::Active&&v.x==1234&&v.y==5678&&v.mission.mission==2,"complete source");
 test(v.incoming==0,"no invented Enter destination");
 test(reads<=5,"normal active boarding should use at most five live reads");
 for(uint32_t offset:{0u,0x10u,0x21Cu,0x6Cu,0x90u,0x74u,0x81u,0x1C8u,
       0x11Cu,0xACu,0xB4u,0x2B4u,0x5A4u,0x9Cu,0xA0u}){
  bad=Passenger+offset;v=sample(r);
  test(v.state==loading::ReservationState::Unknown,"unreadable passenger field is unknown");
 }
 for(uint32_t offset:{0u,0x10u,0x21Cu,0x6Cu,0x90u,0x74u,0x81u,0x1C8u}){
  bad=Carrier+offset;v=sample(r);
  test(v.state==loading::ReservationState::Unknown,"unreadable carrier field is unknown");
 }
 bad=0;put<int>(Passenger+0xAC,7);put<int>(Passenger+0xB4,7);
 put<uint32_t>(Passenger+0x500,Carrier);
 v=sample(r);test(v.state==loading::ReservationState::Active&&v.incoming==Carrier,"complete queued Enter");
 bad=Passenger+0x500;v=sample(r);
 test(v.state==loading::ReservationState::Unknown,"missing queued target cannot become absent Enter");
 bad=0;test(!loading::takenOver(r,v.mission,0),"unknown work must not invent a manual takeover");
 v=sample(r);
 test(!loading::takenOver(r,v.mission,v.incoming)&&r.enterObserved,"boarding observation retained");
 test(!loading::takenOver(r,{5,-1,0,0},0),"engine guard after blocked Enter remains retryable");
 test(loading::takenOver(r,{5,-1,Other,0},0),"different native target cancels retry");
 put<uint8_t>(Carrier+0x1C8,1);
 v=sample(r);test(v.state==loading::ReservationState::Unknown&&v.restricted,"temporary unavailable carrier is a known restriction");
 put<uint8_t>(Carrier+0x1C8,0);
 bad=0;put<uint32_t>(Passenger+0x11C,Carrier);present.erase(Passenger);
 v=sample(r);test(v.state==loading::ReservationState::Boarded,"boarded passenger may leave live roster");
 bad=Carrier+0x10;v=sample(r);test(v.state==loading::ReservationState::Unknown,"boarded confirmation needs carrier identity");
 r=make();put<uint32_t>(Passenger+0x10,99);
 test(sample(r).state==loading::ReservationState::Invalid,"source UID change retires old reservation");
 r=make();put<uint32_t>(Carrier+0x10,99);
 test(sample(r).state==loading::ReservationState::Invalid,"carrier UID reuse retires old reservation");
 r=make();put<uint32_t>(Passenger+0x11C,Other);
 test(sample(r).state==loading::ReservationState::Invalid,"passenger boarded other transport");
 r=make();put<uint32_t>(Passenger+0x21C,Other);
 test(sample(r).state==loading::ReservationState::Invalid,"explicitly different owner");
 r=make();present.erase(Passenger);
 test(sample(r).state==loading::ReservationState::Invalid,"complete roster proves disappearance");
 r=make();allowedPassenger=-1;
 test(sample(r).state==loading::ReservationState::Unknown,"filter loading is not explicit exclusion");
 r=make();allowedPassenger=0;
 test(sample(r).state==loading::ReservationState::Invalid,"explicit exclusion can retire");
 r=make(2);
 test(sample(r).state==loading::ReservationState::Active,"vehicle passenger uses passenger filter, not carrier filter");
 r=make();test(sample(r,99).state==loading::ReservationState::Unknown,"older frame cannot retire newer task");
 for(int sequence=26;sequence<=31;++sequence)test(loading::deployedInfantry(sequence)==(sequence>=27&&sequence<=30),"infantry deployment sequence");
 r=make();r.progressAt=1000;r.lastSent=100;test(!loading::boardingStalled(r,12999)&&loading::boardingStalled(r,13000),"retry timestamps do not extend real progress timeout");
 r.pickup=true;r.lastSent=-1;test(!loading::boardingStalled(r,13000),"pickup has independent travel deadline");
 r.meeting=30030;r.meetingAddress=Other;v={};v.x=25*256;v.y=30*256;v.vehicleX=30*256+128;v.vehicleY=30*256+128;
 test(loading::freeToBoardPickup(r,v),"arrived carrier allows passenger to walk remaining distance");
 v.vehicleX=20*256;test(!loading::freeToBoardPickup(r,v),"distant carrier still approaching");
 v.vehicleX=26*256;test(loading::freeToBoardPickup(r,v),"actual nearby carrier does not wait for exact rally");
 r.pickup=true;r.stationaryPickup=false;r.approachAddress=Other;r.enterObserved=true;
 test(!loading::takenOver(r,{2,-1,0,Other},0),"own approach remains owned after an Enter handoff");
 test(!loading::takenOver(r,{5,-1,0,Other},0),"stale own approach destination after guard remains retryable");
 test(loading::takenOver(r,{5,-1,Carrier+4,Other},0),"different combat target still cancels");
 v.transport={2,-1,0,0};v.vehicleX=26*256;
 test(loading::pickupRallyPending(r,v,2000,Other),"nearby moving rally carrier must finish before Enter");
 v.vehicleX=30*256+128;
 test(!loading::pickupRallyPending(r,v,2000,Other),"confirmed arrival permits Enter despite the lingering rally mission");
 v.vehicleX=26*256;
 v.transport={5,-1,0,0};test(!loading::pickupRallyPending(r,v,2000,0),"stopped nearby carrier may board");
 r=make();r.pickup=true;r.meeting=30030;r.meetingAddress=Other;r.meetingAt=r.rallyProgressAt=1000;r.rallyX=10*256;r.rallyY=30*256;
 v={};v.x=30*256;v.y=30*256;v.vehicleX=r.rallyX;v.vehicleY=r.rallyY;v.transport={2,2,0,Other};
 test(loading::pickupRallyPending(r,v,2999,Other)&&!loading::pickupRallyPending(r,v,3000,Other),"queued or executing Move without physical progress must not hold forever");
 v.vehicleX=25*256;loading::observePickupProgress(r,v,3100);test(r.rallyMoved&&r.rallyProgressAt==3100&&loading::pickupRallyPending(r,v,4000,Other),"real movement renews rally progress");
 v.transport={5,-1,0,0};test(loading::pickupHandoff(r,v,4000)&&!loading::pickupRallyPending(r,v,4000,0),"partial paired trip hands off at actual stop");
 r.stationaryPickup=true;test(!loading::pickupHandoff(r,v,4000),"vehicle-only may not drag distant unselected infantry");
 v.vehicleX=27*256;test(loading::pickupHandoff(r,v,4000),"vehicle-only short parking may hand off within four cells");
 r=make();put<int>(Passenger+0xAC,7);put<int>(Passenger+0xB4,-1);put<uint32_t>(Passenger+0x500,Other);put<uint32_t>(Passenger+0x5A4,Carrier);
 test(sample(r).incoming==Carrier,"executing Enter ignores stale queued movement destination");
 test(loading::retryInspectCount(1024,false)==64&&loading::retryInspectCount(1024,true)==4&&loading::retryInspectCount(3,false)==3,"bounded retry traversal");
 r=make();bad=Passenger+0x9C;v=sample(r);test(v.state==loading::ReservationState::Unknown&&!v.restricted,"missing bytes are not a confirmed restriction");
 {loading::Ledger<5> jobs;auto a=make(),b=make();
  a.id=10;a.vehicleID=40;a.manualToken=7;a.vehicleManual=9;a.pickup=true;
  b=a;b.id=11;b.object=Other;
  unsigned rev10=7,rev11=7,rev40=9;
  auto revision=[&](uint32_t id){return id==10?rev10:id==11?rev11:rev40;};
  test(jobs.add(a)&&jobs.add(b),"pickup task reservations acquired");
  taskarbiter::LeaseArbiter<4> events;events.record(1,1,10,a.object,7,taskarbiter::Owner::AutoLoad,5);
  events.release(1,10,5);
  test(jobs.ownsTask(10,a.object,revision)&&jobs.ownsTask(40,a.vehicle,revision),"receipt completion cannot release the task or its pickup carrier");
  test(!taskarbiter::boardingAllows(taskarbiter::Owner::Combat)&&!taskarbiter::boardingAllows(taskarbiter::Owner::Ore)&&
    taskarbiter::boardingMayReplaceOrder(taskarbiter::Owner::Combat)&&taskarbiter::boardingAllows(taskarbiter::Owner::Dodge),"boarding wins ordinary autonomous conflicts, not urgent hazard release");
  rev10=8;test(!jobs.ownsTask(10,a.object,revision)&&jobs.ownsTask(40,a.vehicle,revision),"passenger manual takeover leaves another pickup member");
  jobs.erase(0);test(jobs.ownsTask(40,a.vehicle,revision),"swap-erase retains shared carrier ownership");
  rev40=10;test(!jobs.ownsTask(40,a.vehicle,revision)&&!jobs.ownsTask(11,b.object,revision),"carrier manual takeover invalidates cohort");
  b.pickup=false;b.manualToken=7;jobs.clear();jobs.add(b);
  test(jobs.ownsTask(11,b.object,revision)&&!jobs.ownsTask(40,b.vehicle,revision),"ordinary boarding does not own a driving carrier");
  jobs.clear();test(!jobs.ownsTask(11,b.object,revision),"business terminal retirement releases ownership");
 }
 r=make();present.erase(Passenger);
 test(loading::inspectReservation(r,House,100,readBytes,[](uint32_t p){return present.count(p)!=0;},allowed,false).state==loading::ReservationState::Unknown,
  "incomplete local membership is UNKNOWN, not a reservation cancellation");
 {loading::Ledger<5> indexed;
  auto a=make(),b=make(),c=make();a.id=10;b.id=11;c.id=12;
  a.vehicleID=c.vehicleID=22;b.vehicleID=33;
  indexed.add(a);indexed.add(b);indexed.add(c);
  auto rows=indexed.targetRows(22);
  test(rows.last-rows.first==2&&rows.first[0].row==0&&rows.first[1].row==2,"target index preserves ledger order");
  rows=indexed.targetRows(33);test(rows.last-rows.first==1&&rows.first->row==1,"different carrier has independent membership");
  indexed.records[0].slots=7;
  rows=indexed.targetRows(22);test(indexed.records[rows.first->row].slots==7,"target index never freezes capacity facts");
  indexed.erase(0);
  rows=indexed.targetRows(22);test(rows.last-rows.first==1&&rows.first->row==0&&indexed.records[0].id==12,"swap erase refreshes target index");
  a.vehicleID=33;indexed.add(a);
  rows=indexed.targetRows(33);test(rows.last-rows.first==2&&rows.first[0].row==1&&rows.first[1].row==2,"append refreshes target index");
  test(indexed.targetIndexReady&&indexed.actorIndexReady,"warm indexes survive append and swap erase");
  test(!indexed.contains(99)&&indexed.contains(10)&&indexed.contains(12),"actor index agrees after compaction");
  indexed.erase(1);test(!indexed.contains(11)&&indexed.contains(10),"actor index retires removed row");
  test(!indexed.add(a),"duplicate actor rejected after compaction");
  indexed.clear();rows=indexed.targetRows(33);test(rows.first==rows.last,"clear retires target index");
  test(!indexed.contains(10),"actor index cleared with ledger");
 }
 {struct Entry{uint32_t target,id;int slots;};Entry entries[4]={{22,1,1},{33,2,1},{22,3,2}};
  loading::EntryReservationRows<4> index;
  auto rows=index.range(entries,3,22);
  test(rows.last-rows.first==2&&rows.first[0].row==0&&rows.first[1].row==2,"shared entry index preserves order");
  auto actorRows=index.actorRange(entries,3,3);
  test(actorRows.last-actorRows.first==1&&actorRows.first->row==2,"shared actor index finds exact actor on crowded target");
  entries[0].slots=8;rows=index.range(entries,3,22);
  test(entries[rows.first->row].slots==8,"shared entry facts remain live");
  entries[0]=entries[2];entries[2]={33,4,1};index.invalidate();
  rows=index.range(entries,3,22);test(rows.last-rows.first==1&&entries[rows.first->row].id==3,"same-count replacement invalidates entry index");
  actorRows=index.actorRange(entries,3,3);
  test(actorRows.last-actorRows.first==1&&actorRows.first->row==0,"same-count replacement updates actor row");
  actorRows=index.actorRange(entries,3,1);test(actorRows.first==actorRows.last,"removed actor not retained");
  int count=3;
  test(index.append(entries,count,Entry{22,3,9})&&count==4,"warm entry append accepts duplicate actor");
  rows=index.range(entries,count,22);test(rows.last-rows.first==2,"warm target append preserves both rows");
  actorRows=index.actorRange(entries,count,3);test(actorRows.last-actorRows.first==2,"warm actor append preserves duplicates");
  index.eraseActor(entries,count,3);test(count==2&&entries[0].target==33,"eraseActor removes all matching rows with swap compaction");
  rows=index.range(entries,count,22);test(rows.first==rows.last,"warm target erase retires both rows");
  actorRows=index.actorRange(entries,count,3);test(actorRows.first==actorRows.last,"warm actor erase retires both rows");
  rows=index.range(entries,0,22);test(rows.first==rows.last,"empty entry table has no members");
 }
 {loading::TypeValueCache<int,1> cache;int reads=0,value=0;
  auto reader=[&](uint32_t type){++reads;return int(type);};
  test(cache.get(22,reader)==22&&cache.get(22,reader)==22&&reads==1,"same static type read once per pass");
  test(!cache.lookup(33,value),"colliding type never returns another type's facts");
  test(cache.get(33,reader)==33&&cache.get(22,reader)==22&&reads==3,"collision only evicts cached value");
  loading::TypeValueCache<int,1> nextPass;
  test(nextPass.get(22,reader)==22&&reads==4,"new observation reads type again");
  test(!cache.lookup(0,value),"null type is never cached");
  loading::TypeValueCache<int,2> checked;bool readable=false;value=-1;
  auto checkedReader=[&](uint32_t,int&v){++reads;v=0;return readable;};
  test(!checked.checked(22,value,checkedReader)&&value==-1,"failed local type read leaves output unchanged");
  readable=true;test(checked.checked(22,value,checkedReader)&&value==0&&reads==6,"failed read retries; valid zero cached");
  test(checked.checked(22,value,checkedReader)&&reads==6,"valid zero is reused");
 }
 {loading::ObservationTypeValues<int,2> shared;int reads=0,out=-1;bool ready=false;
  auto reader=[&](uint32_t type,int&value){++reads;if(!ready)return false;value=int(type+reads);return true;};
  test(!shared.read(1,22,out,reader)&&out==-1,"failed type observation is not published");
  ready=true;test(shared.read(1,22,out,reader)&&out==24&&reads==2,"same epoch retries failed field");
  test(shared.read(1,22,out,reader)&&out==24&&reads==2,"second consumer shares checked type fact");
  test(shared.read(2,22,out,reader)&&out==25&&reads==3,"native boundary retires shared type facts");
  test(shared.read(1,22,out,reader)&&out==26&&reads==4,"epoch rewind retires prior facts");
  shared.clear();test(shared.read(1,22,out,reader)&&out==27&&reads==5,"explicit reset retires same-epoch facts");
  test(!shared.read(0,22,out,reader)&&reads==5,"invalid observation does not read or cache");
 }
 {loading::UniqueKeys<1024> keys;
  test(!keys.insert(0)&&!keys.contains(0),"zero UID is not a key");
  for(uint32_t i=1;i<=1024;++i)test(keys.insert(i*8192+7),"unique selection UID");
  for(uint32_t i=1;i<=1024;++i)test(keys.contains(i*8192+7)&&!keys.insert(i*8192+7),"colliding duplicate UID");
  for(uint32_t i=1;i<=1024;++i)test(!keys.contains(i*8192+8),"missing UID does not alias");
 }
 loading::RetryCompletion done;loading::Ledger<4> ledger;
 test(!done.matches(1,100,ledger.revision),"no result before computation");
 done.finish(1,100,ledger.revision,false);test(!done.matches(1,100,ledger.revision),"failed observation can retry in same frame");
 done.finish(1,100,ledger.revision,true);test(done.matches(1,100,ledger.revision),"completed observation is reusable");
 ledger.add(r);test(!done.matches(1,100,ledger.revision),"new reservation in same frame wakes service");
 test(!done.matches(1,101,0),"new frame is independent");
 done.finish(1,100,ledger.revision,true,7,10);
 test(done.matches(1,100,ledger.revision,7,10),"same input and filter publication can reuse");
 test(!done.matches(1,100,ledger.revision,8,10),"same-frame manual input wakes retry");
 test(!done.matches(1,100,ledger.revision,7,12),"same-frame filter publication wakes retry");
 done.finish(1,100,ledger.revision,false,7,10);
 test(!done.matches(1,100,ledger.revision,7,10),"incomplete replacement cannot retain success");
 std::printf("PASS %d production boarding state-machine assertions (no live game)\n",checks);
}
