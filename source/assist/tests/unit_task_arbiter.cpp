#include "../source/unit_task_arbiter.h"
#include <cassert>
#include <memory>
#include <vector>
using namespace assist::taskarbiter;
int main(){
 FrameArbiter<2> a;a.begin(3,120);
 assert(a.canIssue(10,1));assert(a.record(10,1,Owner::AutoLoad));
 assert(!a.canIssue(10,1));assert(!a.canIssue(10,2));
 assert(a.record(11,0,Owner::Ore));assert(!a.canIssue(12,0));
 a.begin(3,121);assert(a.canIssue(10,1));
 assert(a.record(10,2,Owner::Unload));a.begin(4,121);
 assert(a.canIssue(10,2));a.clear();assert(a.canIssue(10,0));
 // Manual native input replaces its earlier automatic claim even when full.
 FrameArbiter<2> native;native.begin(7,200);
 assert(native.record(14,0,Owner::Ore)&&native.record(15,0,Owner::Unload));
 assert(native.replaceExisting(14,4,Owner::Generic));
 assert(native.actors[native.find(14)].manualVersion==4);
 assert(!native.replaceExisting(100,4,Owner::Generic)&&!native.record(16,0,Owner::Ore));
 // Indexed duplicate admission in a full 8192-unit command cohort.
 auto full=std::make_unique<FrameArbiter<8192>>();
 full->begin(42,100);
 for(uint32_t id=1;id<=8192;++id)assert(full->record(id,0,Owner::Ore));
 for(uint32_t id=1;id<=8192;++id)
  assert(full->find(id)>=0&&!full->canIssue(id,0)&&!full->record(id,1,Owner::Combat));
 assert(full->count==8192&&!full->record(8193,0,Owner::Ore));
 assert(full->replaceExisting(4096,19,Owner::Generic));
 assert(full->actors[full->find(4096)].manualVersion==19);
 full->begin(42,101);
 assert(full->count==0&&full->canIssue(4096,20));
 assert(full->record(8193,0,Owner::Combat)&&!full->canIssue(8193,0));
 // Also prove the rare 32-bit generation wrap invalidates every prior key.
 full->generation=UINT32_MAX;full->begin(43,101);
 assert(full->record(8194,0,Owner::Combat)&&!full->canIssue(8194,0));
 // Deliberate hash collisions must not alias another actor or skip an entry.
 FrameArbiter<8> collisions;collisions.begin(44,1);
 std::vector<uint32_t> keys;
 for(uint32_t id=1;id<200000&&keys.size()<8;++id)
  if(FrameArbiter<8>::hash(id)==0)keys.push_back(id);
 assert(keys.size()==8);
 for(uint32_t id:keys)assert(collisions.record(id,0,Owner::Ore));
 for(uint32_t id:keys)assert(collisions.find(id)>=0&&!collisions.canIssue(id,1));
 collisions.begin(44,2);
 for(uint32_t id:keys)assert(collisions.record(id,1,Owner::Generic));
 DefenseAttackHistory history;
 history.record(42,20,0x10000,7,90,0x20000);
 assert(history.owns(42,20,0x10000,7,90,0x20000));
 assert(!history.owns(42,20,0x10000,8,90,0x20000));
 assert(!history.owns(43,20,0x10000,7,90,0x20000));
 assert(!history.owns(42,20,0x10000,7,91,0x20000));
 assert(!history.owns(42,20,0x10000,7,90,0x21000));
 LeaseArbiter<4> defense;Lease replaced;
 assert(defense.record(42,100,20,0x10000,0,Owner::Combat,1));
 assert(defense.record(42,101,20,0x10000,0,Owner::AntiTheftDefense,2,&replaced));
 assert(replaced.owner==Owner::Combat);
 assert(!defense.canIssue(42,102,20,0x10000,0,Owner::Combat));
 assert(defense.canIssue(42,102,20,0x10000,1,Owner::Combat));
 defense.release(42,20,2);assert(defense.canIssue(42,102,20,0x10000,0,Owner::Combat));
 LeaseArbiter<4> leases;Lease superseded;
 assert(leases.record(42,100,20,0x10000,0,Owner::Scatter,40));
 assert(leases.record(42,101,20,0x10000,0,Owner::Unload,41,&superseded));
 assert(superseded.owner==Owner::Scatter&&superseded.serial==40);
 assert(!leases.canIssue(42,102,20,0x10000,0,Owner::Scatter));
 assert(leases.record(42,100,21,0x11000,0,Owner::Dodge,42));
 assert(!leases.canIssue(42,101,21,0x11000,0,Owner::Unload));
 assert(leases.canIssue(42,102,20,0x10000,1,Owner::Scatter));
 // No roster observation: do not infer disappearance from missing data.
 LeaseArbiter<4> metadata;
 assert(metadata.record(42,100,1,0x10000,0,Owner::AutoLoad,1));
 assert(metadata.record(42,140,2,0x11000,0,Owner::AutoLoad,2));
 assert(metadata.record(42,140,3,0x12000,0,Owner::Combat,3));
 metadata.sweepMetadata(42,146,[](uint32_t actor){return actor==2?1u:0u;});
 assert(metadata.count==1&&metadata.find(3)>=0);
 assert(!metadata.canIssue(42,146,3,0x12000,0,Owner::AutoLoad));
 metadata.sweepMetadata(42,147,[](uint32_t){return 0u;});
 assert(metadata.count==1);
 metadata.sweepMetadata(43,148,[](uint32_t){return 0u;});
 assert(metadata.count==0);

}
