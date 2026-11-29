#include "../source/command_gateway.h"
#include <cassert>
using namespace assist::gateway;
int main(){
 MissionObserver<4> t; int expired=0,cancelledCount=0,observedCount=0;
 auto report=[&](const Receipt &r){
  if(r.phase==Phase::Expired)++expired;
  if(r.phase==Phase::Cancelled)++cancelledCount;
  if(r.phase==Phase::Observed)++observedCount;
 };
 auto sample=[](uint32_t){return MissionState{true,5,5,0};};
 uint32_t a=t.record(11,555,0,2,5,100,{true,5,5,0});
 uint32_t b=t.record(11,556,0,2,5,100,{true,5,5,0});
 assert(a&&b&&a!=b);
 t.clear();
 t.record(11,100,0,2,5,100,{true,5,5,0});
 assert(t.pollWithReceipts(11,306,101,sample,report)==0);
 assert(expired==0&&t.pending());
 assert(t.pollWithReceipts(11,310,5101,sample,report)==0);
 assert(expired==1&&cancelledCount==0&&!t.pending());
 t.record(11,101,0,2,306,102,{true,5,5,0});
 t.pollWithReceipts(12,307,103,sample,report);
 assert(cancelledCount==1&&!t.pending());
 t.record(12,102,0,2,308,104,{true,5,5,0});
 auto observe=[](uint32_t){return MissionState{true,2,5,0};};
 assert(t.pollWithReceipts(12,309,105,observe,report)==1);
 assert(observedCount==1&&!t.pending());
 // A one-ticket queue previously read the same live fields 32 times.
 int reads=0;
 auto unchanged=[&](uint32_t){++reads;return MissionState{true,5,5,0};};
 t.record(12,103,0,2,309,106,{true,5,5,0});
 assert(t.poll(12,310,107,unchanged)==0&&reads==1);
 // Do not suppress a second callback: missing evidence must remain retryable.
 reads=0;auto missing=[&](uint32_t){++reads;return MissionState{};};
 assert(t.poll(12,310,107,missing)==0&&reads==1&&t.pending());
 assert(t.poll(12,310,107,observe)==1&&!t.pending());
 // Visit each original ticket at most once even if a wrap followed by
 // swap-erase moves a previously visited row back into the scan.
 t.clear();
 for(uint32_t id=1;id<=4;++id)t.record(12,id,0,2,309,106,{true,5,5,0});
 int visits[5]{};
 auto mixed=[&](uint32_t id){++visits[id];return MissionState{true,id==1?2:5,5,0};};
 t.head=2;assert(t.poll(12,310,107,mixed)==1&&t.count==3);
 for(int i=1;i<=4;++i)assert(visits[i]==1);
 // Epoch rollover and budgeted scans keep the same behavior.
 t.pollEpoch=UINT32_MAX;reads=0;assert(t.poll(12,310,108,unchanged,1)==0&&reads==1);
 // Repeated actor IDs across different tickets share successful evidence.
 // Missing evidence is retried, including within the current poll.
 t.clear();reads=0;
 for(int i=0;i<4;++i)t.record(12,44,0,2,309,106,{true,5,5,0});
 MissionPollSamples<> batch;
 auto sometimes=[&](uint32_t){++reads;return reads==1?MissionState{}:MissionState{true,2,5,0};};
 assert(t.poll(12,310,108,[&](uint32_t id){return batch.sample(id,sometimes);})==3);
 assert(reads==2&&t.count==1);
 MissionPollSamples<> retry;
 assert(t.poll(12,310,108,[&](uint32_t id){return retry.sample(id,sometimes);})==1&&reads==3&&!t.pending());
 // A hash collision may cause another read, never another actor's result.
 MissionPollSamples<1> collision;
 auto keyed=[](uint32_t id){return MissionState{true,int(id),-1,0};};
 assert(collision.sample(5,keyed).mission==5&&collision.sample(8,keyed).mission==8&&collision.sample(5,keyed).mission==5);
}
